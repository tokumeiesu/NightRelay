// Continuous Route-Corridor Builder & Single-Pass Atomic Mesher.
// Included from NRGameMode.cpp immediately after NRRoadRuntime.inl.
#include "HAL/IConsoleManager.h"
#include "NRTransportProfile.h"
#include "NRTransportTunnelInput.inl"
#include "NRPavementCut.h"

namespace NRCorridorBuild {

static TAutoConsoleVariable<int32> CVarCorridorV2(
    TEXT("nr.CorridorV2"),
    1,
    TEXT("1: Continuous route-corridor engine (NRCorridorGraph) for river/bridge/tram crossings. 0: legacy per-segment path."),
    ECVF_Default);

struct FRawEdge {
    const FJsonValue* RowPtr = nullptr;
    NRRoadRuntime::FSpan Span;
    FString RoadName;
    FString Category;
    FVector2D Dir = FVector2D(1.0, 0.0);
    int32 NodeA = INDEX_NONE;
    int32 NodeB = INDEX_NONE;
    bool bUsed = false;
    bool bOverWater = false;
    bool bHasParallelOppTwin = false;
    bool bTram = false;
    bool bSeparateDeck = false;
    bool bSharedDeck = false;
};

struct FNode {
    FVector2D Pos = FVector2D::ZeroVector;
    TArray<int32, TInlineAllocator<4>> Edges;
};

struct FRiverReach {
    double North = 0.0;
    double South = 0.0;
    double LeftN = 0.0;
    double RightN = 0.0;
    double LeftS = 0.0;
    double RightS = 0.0;
    double WaterZ = 0.0;
};

struct FChainSeg {
    int32 EdgeIdx = INDEX_NONE;
    bool bReversed = false;
};

struct FBuiltChain {
    TArray<FChainSeg> Segs;
    FString RoadName;
    FString Category;
    bool bFast = false;
    bool bMotorway = false;
    bool bTrunk = false;
    bool bAvenue = false;
    bool bFoot = false;
    bool bSidewalk = false;
    bool bNonMotor = false;
    bool bOneWay = false;
    bool bHasBridge = false;
    bool bHasWater = false;
    bool bHasParallelOppTwin = false;
    int32 MaxLanes = 0;
    int32 ModeLanes = 0;
    double MedianWidthM = 6.0;
    int32 AbsorbedBridgeNames = 0;
    TArray<NRCorridorGraph::FCorridorStation> Stations;
    FBox2D Bounds = FBox2D(ForceInit);
    int32 ActiveStart = INDEX_NONE;
    int32 ActiveEnd = INDEX_NONE;
    bool bPromoted = false;
    int32 SourceA = INDEX_NONE, SourceB = INDEX_NONE;
    int32 DeckLayer = 0; // 0 at grade, otherwise an independently solved viaduct
    bool Divided() const { return SourceB != INDEX_NONE; }
    double LeftWalkW = 0.0;
    double RightWalkW = 0.0;
};

inline bool IsSameOrBridgeName(const FString& AName, const FString& BName) {
    if (!AName.IsEmpty() && !BName.IsEmpty()) {
        return AName == BName;
    }
    return true;
}

inline bool ClassCompatible(const FRawEdge& A, const FRawEdge& B) {
    if (A.Span.Foot != B.Span.Foot && A.Span.Sidewalk != B.Span.Sidewalk) return false;
    if (A.Span.NonMotor != B.Span.NonMotor) return false;
    const double MinW = FMath::Min(A.Span.Width, B.Span.Width);
    const double MaxW = FMath::Max(A.Span.Width, B.Span.Width);
    if (MinW < 1.0 || MaxW > MinW * 1.78) return false;
    if (A.Category == B.Category) return true;
    const bool bMajorA = A.Span.Fast || A.Span.Avenue;
    const bool bMajorB = B.Span.Fast || B.Span.Avenue;
    return bMajorA == bMajorB;
}

inline double HermiteSample(double P0, double M0, double P1, double M1, double T) {
    const double T2 = T * T;
    const double T3 = T2 * T;
    const double H00 = 2.0 * T3 - 3.0 * T2 + 1.0;
    const double H10 = T3 - 2.0 * T2 + T;
    const double H01 = -2.0 * T3 + 3.0 * T2;
    const double H11 = T3 - T2;
    return H00 * P0 + H10 * M0 + H01 * P1 + H11 * M1;
}

#include "NRTransportSections.inl"
#include "NRVerticalClearance.inl"
#include "NRTransportSeams.inl"
#include "NRTransportLandform.inl"
#include "NRPavementUnion.inl"
#include "NRTransportSurface.inl"
#include "NRRoadsideJoin.inl"
#include "NRTrackGrade.inl"

inline FVector2D OrientOut(const FVector2D& Dir, bool bFromB) {
    return bFromB ? -Dir : Dir;
}

inline int32 OtherNode(const FRawEdge& E, int32 NodeIdx) {
    return E.NodeA == NodeIdx ? E.NodeB : E.NodeA;
}

} // namespace NRCorridorBuild

#include "NRCitySurvey.inl"
bool ANRGameMode::FCitySurvey::Solve(){
    using namespace NRCorridorBuild;
    const double StartSec = FPlatformTime::Seconds();
    auto SampleGround = [&](const FVector2D& P) { return BaseGroundHeight(P.X, P.Y); };
    const auto RawLand=[&](const FVector2D& P){
        if(GridN<2||Heights.Num()!=GridN*GridN)return SampleGround(P);
        const double U=FMath::Clamp(.5+P.Y/(RegionSize*100.),0.,1.)*(GridN-1);
        const double V=FMath::Clamp(.5-P.X/(RegionSize*100.),0.,1.)*(GridN-1);
        const int32 X=FMath::Min(int32(U),GridN-2),Y=FMath::Min(int32(V),GridN-2),I=Y*GridN+X;
        const double H=FMath::Lerp(FMath::Lerp(Heights[I],Heights[I+1],U-X),
            FMath::Lerp(Heights[I+GridN],Heights[I+GridN+1],U-X),V-Y);
        return (H-ReferenceHeight)*100.;
    };

    // 1. Gather river water polygons (RoadFormation first, then water-visual-v1 fallback so frame 1 works too).
    TArray<FRiverReach> Reaches;
    if (Source && !Source->Channels.IsEmpty()) {
        Reaches.Reserve(Source->Channels.Num());
        for (const auto& Ch : Source->Channels) {
            if (!Ch.bHasWater) continue;
            Reaches.Add({Ch.North, Ch.South, Ch.LeftN, Ch.RightN, Ch.LeftS, Ch.RightS, Ch.WaterZ});
        }
    } else if (CenterX >= 0) {
        const double SpanCm = RegionSize * 100.0 / TileWidth;
        for (int32 Sec = 0; Sec < TileWidth * TileWidth; ++Sec) {
            const int32 TX = (CenterX + Sec % TileWidth - TileWidth / 2 + 16384) % 16384;
            const int32 TY = CenterY + Sec / TileWidth - TileWidth / 2;
            const FString Path = FPaths::Combine(Directory, TEXT("water-visual-v1"), FString::Printf(TEXT("14-%d-%d.json"), TX, TY));
            const int64 Bytes = IFileManager::Get().FileSize(*Path);
            if (Bytes <= 0 || Bytes > 4 * 1024 * 1024) continue;
            FString Doc;
            TSharedPtr<FJsonObject> WaterDoc;
            const TArray<TSharedPtr<FJsonValue>>* Rows = nullptr;
            if (!FFileHelper::LoadFileToString(Doc, *Path) ||
                !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Doc), WaterDoc) || !WaterDoc.IsValid() ||
                !WaterDoc->TryGetArrayField(TEXT("riverSections"), Rows) || !Rows || Rows->Num() > 12500) continue;
            const FVector2D Mid = TileCenter(Sec);
            // Collect reaches and compute stable local bank datum water level from raw DEM samples.
            for (const auto& Token : *Rows) {
                const TArray<TSharedPtr<FJsonValue>>* Vals = nullptr;
                double F[6] = {};
                bool bOk = true;
                if (!Token.IsValid() || !Token->TryGetArray(Vals) || !Vals || Vals->Num() != 6) continue;
                for (int32 J = 0; J < 6; ++J) {
                    bOk &= (*Vals)[J].IsValid() && (*Vals)[J]->TryGetNumber(F[J]) && FMath::IsFinite(F[J]) && F[J] >= 0.0 && F[J] <= 1.0;
                }
                if (!bOk || F[1] <= F[0] || F[3] <= F[2] || F[5] <= F[4]) continue;
                const double North = Mid.X + (0.5 - F[0]) * SpanCm;
                const double South = Mid.X + (0.5 - F[1]) * SpanCm;
                const double LeftN = Mid.Y + (F[2] - 0.5) * SpanCm;
                const double RightN = Mid.Y + (F[3] - 0.5) * SpanCm;
                const double LeftS = Mid.Y + (F[4] - 0.5) * SpanCm;
                const double RightS = Mid.Y + (F[5] - 0.5) * SpanCm;
                const double Z0 = SampleGround(FVector2D(North, (LeftN + RightN) * 0.5));
                const double Z1 = SampleGround(FVector2D(South, (LeftS + RightS) * 0.5));
                const double Bank0 = FMath::Min(SampleGround(FVector2D(North, LeftN - 400.0)), SampleGround(FVector2D(North, RightN + 400.0)));
                const double Bank1 = FMath::Min(SampleGround(FVector2D(South, LeftS - 400.0)), SampleGround(FVector2D(South, RightS + 400.0)));
                const double EstWater = FMath::Min(FMath::Min(Z0, Z1), FMath::Min(Bank0, Bank1) - 60.0);
                Reaches.Add({North, South, LeftN, RightN, LeftS, RightS, EstWater});
            }
        }
    }

    const double ExtentCm = RegionSize * 50.0;
    {
        TArray<NRCorridorGraph::FRiverMaskReach> MaskReaches;
        MaskReaches.Reserve(Reaches.Num());
        for (const auto& C : Reaches) {
            MaskReaches.Add({C.North, C.South, C.LeftN, C.RightN, C.LeftS, C.RightS});
        }
        CorridorGraph.SetRiverMask(MaskReaches, ExtentCm);
    }
    TArray<int32> RiverBuckets[128];
    auto RiverBucket = [&](double North) {
        return FMath::Clamp(FMath::FloorToInt((ExtentCm - North) / FMath::Max(1.0, 2.0 * ExtentCm) * 128.0), 0, 127);
    };
    for (int32 CI = 0; CI < Reaches.Num(); ++CI) {
        const auto& C = Reaches[CI];
        const int32 B0 = RiverBucket(C.North + 200.0);
        const int32 B1 = RiverBucket(C.South - 200.0);
        for (int32 BI = FMath::Min(B0, B1); BI <= FMath::Max(B0, B1); ++BI) {
            RiverBuckets[BI].Add(CI);
        }
    }
    auto SampleWater = [&](const FVector2D& Pt, double& OutWaterZ) -> bool {
        if (Reaches.IsEmpty()) return false;
        for (int32 CI : RiverBuckets[RiverBucket(Pt.X)]) {
            const auto& C = Reaches[CI];
            if (Pt.X > C.North || Pt.X < C.South) continue;
            const double V = FMath::Clamp((C.North - Pt.X) / FMath::Max(1.0, C.North - C.South), 0.0, 1.0);
            if (Pt.Y >= FMath::Lerp(C.LeftN, C.LeftS, V) && Pt.Y <= FMath::Lerp(C.RightN, C.RightS, V)) {
                OutWaterZ = C.WaterZ;
                return true;
            }
        }
        return false;
    };

    // 2. Fallback offline loader for .mobility.json tram/footway polylines if region.json didn't include them yet.
    if (CorridorGraph.LoadedTrams.IsEmpty() && CorridorGraph.LoadedFootways.IsEmpty() && CenterX >= 0) {
        for (int32 Sec = 0; Sec < TileWidth * TileWidth; ++Sec) {
            const int32 TX = (CenterX + Sec % TileWidth - TileWidth / 2 + 16384) % 16384;
            const int32 TY = CenterY + Sec / TileWidth - TileWidth / 2;
            const FString MobPath = FPaths::Combine(Directory, TEXT("overture-vectors-v3"), FString::Printf(TEXT("14-%d-%d.json.mobility.json"), TX, TY));
            const int64 Bytes = IFileManager::Get().FileSize(*MobPath);
            if (Bytes <= 0 || Bytes > 24 * 1024 * 1024) continue;
            FString Doc;
            TSharedPtr<FJsonObject> MobDoc;
            const TArray<TSharedPtr<FJsonValue>>* Links = nullptr;
            if (!FFileHelper::LoadFileToString(Doc, *MobPath) ||
                !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Doc), MobDoc) || !MobDoc.IsValid() ||
                !MobDoc->TryGetArrayField(TEXT("links"), Links) || !Links) continue;
            for (const auto& LV : *Links) {
                const TSharedPtr<FJsonObject>* LO = nullptr;
                const TArray<TSharedPtr<FJsonValue>>* Shape = nullptr;
                if (!LV.IsValid() || !LV->TryGetObject(LO) || !LO || !LO->IsValid()) continue;
                FString Mode, Cls;
                (*LO)->TryGetStringField(TEXT("mode"), Mode);
                (*LO)->TryGetStringField(TEXT("class"), Cls);
                const bool bIsTram = (Mode == TEXT("rail") && Cls == TEXT("tram"));
                const bool bIsFoot = (Mode == TEXT("walk") && (Cls == TEXT("footway") || Cls == TEXT("pedestrian") || Cls == TEXT("path") || Cls == TEXT("cycleway")));
                if (!bIsTram && !bIsFoot) continue;
                if (!(*LO)->TryGetArrayField(TEXT("shape"), Shape) || !Shape || Shape->Num() < 2) continue;
                NRCorridorGraph::FPolyline Poly;
                Poly.bFoot = bIsFoot;
                Poly.Pts.Reserve(Shape->Num());
                for (const auto& QV : *Shape) {
                    const TArray<TSharedPtr<FJsonValue>>* LL = nullptr;
                    double Lon = 0.0, Lat = 0.0;
                    if (!QV.IsValid() || !QV->TryGetArray(LL) || !LL || LL->Num() < 2 ||
                        !(*LL)[0]->TryGetNumber(Lon) || !(*LL)[1]->TryGetNumber(Lat)) continue;
                    FVector Loc;
                    if (LocalPosition(FVector2D(Lat, Lon), Loc)) {
                        if (FMath::Abs(Loc.X) <= ExtentCm + 4000.0 && FMath::Abs(Loc.Y) <= ExtentCm + 4000.0) {
                            Poly.Pts.Add(FVector2D(Loc.X, Loc.Y));
                        }
                    }
                }
                if (Poly.Pts.Num() >= 2) {
                    if (bIsTram) CorridorGraph.LoadedTrams.Add(MoveTemp(Poly));
                    else if (CorridorGraph.LoadedFootways.Num() < 2500) CorridorGraph.LoadedFootways.Add(MoveTemp(Poly));
                }
            }
        }
    }

    if(Cancelled.load())return false;
    // 3. Collect all road edges across ObjectTiles (excluding tunnels, steps, high viaducts Grade >= 2).
    TArray<FRawEdge> Edges;
    TArray<FNode> Nodes;
    TMap<FIntPoint, TArray<int32, TInlineAllocator<4>>> NodeBins;
    auto GetNode = [&](const FVector2D& Pt) -> int32 {
        const FIntPoint Key(FMath::FloorToInt(Pt.X / 28.0), FMath::FloorToInt(Pt.Y / 28.0));
        for (int32 DY = -1; DY <= 1; ++DY) {
            for (int32 DX = -1; DX <= 1; ++DX) {
                if (const auto* List = NodeBins.Find(FIntPoint(Key.X + DX, Key.Y + DY))) {
                    for (int32 NIdx : *List) {
                        if (FVector2D::DistSquared(Nodes[NIdx].Pos, Pt) <= 28.0 * 28.0) return NIdx;
                    }
                }
            }
        }
        const int32 NewIdx = Nodes.AddDefaulted();
        Nodes[NewIdx].Pos = Pt;
        NodeBins.FindOrAdd(Key).Add(NewIdx);
        return NewIdx;
    };

    NRBore::Routes TunnelRoutes;
    int32 LoadedNamedCount = 0;
    TArray<int32> SortedSections;
    ObjectTiles.GetKeys(SortedSections); SortedSections.Sort();
    TMap<FIntVector,int32> AdmittedSpans;
    TArray<TPair<const FJsonValue*,int32>> Aliases;
    for (int32 Section : SortedSections) {
        const auto& Rows=ObjectTiles.FindChecked(Section).Roads;
        for (const auto& Val : Rows) {
            if (!bTunnelLocalGeo && NRTransportTunnel::Collect(Val,TunnelRoutes)) continue;
            NRRoadRuntime::FSpan Sp;
            if (!Sp.Read(Val) || Sp.Tube || Sp.Steps || Sp.Foot || Sp.NonMotor || Sp.Length < 10.0) continue;
            if (Sp.Grade >= 2 && !Sp.Deck) continue;
            const TSharedPtr<FJsonObject>* Obj = nullptr;
            FString RName, Cat;
            if (Val->TryGetObject(Obj) && Obj && Obj->IsValid()) {
                (*Obj)->TryGetStringField(TEXT("roadName"), RName);
                (*Obj)->TryGetStringField(TEXT("class"), Cat);
            }
            if (!RName.IsEmpty()) ++LoadedNamedCount;
            FRawEdge E;
            E.RowPtr = Val.Get();
            E.Span = Sp;
            E.RoadName = MoveTemp(RName);
            E.Category = MoveTemp(Cat);
            E.Dir = (Sp.B - Sp.A) / Sp.Length;
            E.NodeA = GetNode(Sp.A);
            E.NodeB = GetNode(Sp.B);
            if (E.NodeA == E.NodeB) continue;
            if(!Sp.Deck){
                const FIntVector Identity(FMath::Min(E.NodeA,E.NodeB),FMath::Max(E.NodeA,E.NodeB),Sp.Grade);
                if(const auto* Other=AdmittedSpans.Find(Identity)){Aliases.Emplace(Val.Get(),*Other);continue;}
                AdmittedSpans.Add(Identity,Edges.Num());
            }
            // Check river intersection along edge.
            const FVector2D Right(-E.Dir.Y, E.Dir.X);
            const double HalfW = Sp.Width * 50.0;
            const int32 Probes = FMath::Clamp(FMath::CeilToInt(Sp.Length / 400.0), 1, 24);
            for (int32 ProbeIdx = 0; ProbeIdx <= Probes && !E.bOverWater; ++ProbeIdx) {
                const FVector2D Q = FMath::Lerp(Sp.A, Sp.B, double(ProbeIdx) / Probes);
                double WZ = 0.0;
                if (SampleWater(Q, WZ) || SampleWater(Q + Right * HalfW, WZ) || SampleWater(Q - Right * HalfW, WZ)) {
                    E.bOverWater = true;
                }
            }
            const int32 EIdx = Edges.Add(MoveTemp(E));
            Nodes[Edges[EIdx].NodeA].Edges.Add(EIdx);
            Nodes[Edges[EIdx].NodeB].Edges.Add(EIdx);
        }
    }

    // Fallback: if region.json had very few roadName tags (older pre-Phase-1 file), recover names from .traffic.json caches.
    if (LoadedNamedCount < 20 && CenterX >= 0 && !Edges.IsEmpty()) {
        struct FNameSeg { FVector2D A, B, Dir; double Len; FString Name; };
        TArray<FNameSeg> NameSegs;
        TMap<FIntPoint, TArray<int32, TInlineAllocator<6>>> NameBins;
        auto NBin = [](const FVector2D& P) { return FIntPoint(FMath::FloorToInt(P.X / 2400.0), FMath::FloorToInt(P.Y / 2400.0)); };
        for (int32 Sec = 0; Sec < TileWidth * TileWidth; ++Sec) {
            const int32 TX = (CenterX + Sec % TileWidth - TileWidth / 2 + 16384) % 16384;
            const int32 TY = CenterY + Sec / TileWidth - TileWidth / 2;
            const FString TrPath = FPaths::Combine(Directory, TEXT("overture-vectors-v3"), FString::Printf(TEXT("14-%d-%d.json.traffic.json"), TX, TY));
            const int64 Bytes = IFileManager::Get().FileSize(*TrPath);
            if (Bytes <= 0 || Bytes > 24 * 1024 * 1024) continue;
            FString Doc;
            TSharedPtr<FJsonObject> TrDoc;
            const TArray<TSharedPtr<FJsonValue>>* TrEdges = nullptr;
            if (!FFileHelper::LoadFileToString(Doc, *TrPath) ||
                !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Doc), TrDoc) || !TrDoc.IsValid() ||
                !TrDoc->TryGetArrayField(TEXT("edges"), TrEdges) || !TrEdges) continue;
            for (const auto& EV : *TrEdges) {
                const TSharedPtr<FJsonObject>* EO = nullptr;
                FString RN;
                const TArray<TSharedPtr<FJsonValue>>* Shape = nullptr;
                if (!EV.IsValid() || !EV->TryGetObject(EO) || !EO || !EO->IsValid()) continue;
                if (!(*EO)->TryGetStringField(TEXT("roadName"), RN) || RN.IsEmpty()) continue;
                if (!(*EO)->TryGetArrayField(TEXT("shape"), Shape) || !Shape || Shape->Num() < 2) continue;
                FVector PrevLoc = FVector::ZeroVector;
                bool bHasPrev = false;
                for (const auto& QV : *Shape) {
                    const TArray<TSharedPtr<FJsonValue>>* LL = nullptr;
                    double Lon = 0.0, Lat = 0.0;
                    if (!QV.IsValid() || !QV->TryGetArray(LL) || !LL || LL->Num() < 2 ||
                        !(*LL)[0]->TryGetNumber(Lon) || !(*LL)[1]->TryGetNumber(Lat)) { bHasPrev = false; continue; }
                    FVector Loc;
                    if (!LocalPosition(FVector2D(Lat, Lon), Loc)) { bHasPrev = false; continue; }
                    if (bHasPrev) {
                        const FVector2D A(PrevLoc.X, PrevLoc.Y), B(Loc.X, Loc.Y);
                        const double L = FVector2D::Distance(A, B);
                        if (L >= 50.0 && L <= 60000.0) {
                            const int32 SId = NameSegs.Add({A, B, (B - A) / L, L, RN});
                            const int32 Steps = FMath::Clamp(FMath::CeilToInt(L / 2200.0), 1, 16);
                            for (int32 K = 0; K <= Steps; ++K) {
                                NameBins.FindOrAdd(NBin(FMath::Lerp(A, B, double(K) / Steps))).Add(SId);
                            }
                        }
                    }
                    PrevLoc = Loc;
                    bHasPrev = true;
                }
            }
        }
        for (auto& E : Edges) {
            if (!E.RoadName.IsEmpty()) continue;
            const FVector2D Mid = (E.Span.A + E.Span.B) * 0.5;
            const FIntPoint Base = NBin(Mid);
            double BestD2 = 420.0 * 420.0;
            int32 BestId = INDEX_NONE;
            for (int32 DY = -1; DY <= 1; ++DY) {
                for (int32 DX = -1; DX <= 1; ++DX) {
                    const auto* List = NameBins.Find(FIntPoint(Base.X + DX, Base.Y + DY));
                    if (!List) continue;
                    for (int32 SId : *List) {
                        const auto& NS = NameSegs[SId];
                        if (FMath::Abs(FVector2D::DotProduct(E.Dir, NS.Dir)) < 0.82) continue;
                        const double T = FMath::Clamp(FVector2D::DotProduct(Mid - NS.A, NS.Dir) / NS.Len, 0.0, 1.0);
                        const double D2 = FVector2D::DistSquared(Mid, FMath::Lerp(NS.A, NS.B, T));
                        if (D2 < BestD2) { BestD2 = D2; BestId = SId; }
                    }
                }
            }
            if (BestId != INDEX_NONE) E.RoadName = NameSegs[BestId].Name;
        }
    }

    if(Cancelled.load())return false;
    // 4. Chain edges into continuous route corridors (route name match + bridge-name pass-through).
    TArray<FBuiltChain> Chains;
    auto PickNext = [&](int32 CurEdgeIdx, int32 AtNode, const FString& ChainName, int32& OutAbsorbed) -> int32 {
        const auto& Cur = Edges[CurEdgeIdx];
        const FVector2D InDir = (AtNode == Cur.NodeB) ? Cur.Dir : -Cur.Dir;
        const auto& Node = Nodes[AtNode];
        if (Node.Edges.Num() < 2) return INDEX_NONE;
        const bool bHub = Node.Edges.Num() >= 3;

        int32 BestIdx = INDEX_NONE;
        double BestScore = -1.0;
        bool bBestAbsorb = false;
        for (int32 CandIdx : Node.Edges) {
            if (CandIdx == CurEdgeIdx || Edges[CandIdx].bUsed || Edges[CandIdx].bSeparateDeck) continue;
            const auto& Cand = Edges[CandIdx];
            if (Cur.bSharedDeck!=Cand.bSharedDeck || (Cur.bSharedDeck && Cur.Span.Grade!=Cand.Span.Grade) ||
                !ClassCompatible(Cur, Cand)) continue;
            const FVector2D OutDir = (Cand.NodeA == AtNode) ? Cand.Dir : -Cand.Dir;
            const double Align = FVector2D::DotProduct(InDir, OutDir);
            const bool bSameName = !ChainName.IsEmpty() && Cand.RoadName == ChainName;
            const bool bBridgeBridgePass = Cand.Span.Deck || Cand.bOverWater || Cur.Span.Deck || Cur.bOverWater;
            const double MinDot = bHub ? (bSameName ? 0.78 : (bBridgeBridgePass ? 0.87 : 0.94)) : (bBridgeBridgePass ? 0.68 : 0.72);
            if (Align < MinDot) continue;
            // At a multi-way hub, don't chain unnamed non-bridge roads blindly through a crossroad.
            if (bHub && !bSameName && !bBridgeBridgePass) continue;
            double Score = Align + (bSameName ? 0.35 : 0.0) + (bBridgeBridgePass && Align > 0.85 ? 0.15 : 0.0);
            if (Score > BestScore) {
                BestScore = Score;
                BestIdx = CandIdx;
                bBestAbsorb = bBridgeBridgePass && !ChainName.IsEmpty() && !Cand.RoadName.IsEmpty() && Cand.RoadName != ChainName;
            }
        }
        if (bBestAbsorb) ++OutAbsorbed;
        return BestIdx;
    };

    NRTransportRail::FIndex Rails;
    NRTransportRail::Gather(CorridorGraph,Rails,Directory,CenterX,CenterY,TileWidth,
        FVector2D(CenterLat,CenterLon),RegionSize,[&](FVector2D LL,FVector2D& XY) {
            FVector P;
            if (!LocalPosition(LL,P) || P.ContainsNaN() ||
                FMath::Max(FMath::Abs(P.X),FMath::Abs(P.Y))>ExtentCm+4000.) return false;
            XY=FVector2D(P);
            return true;
        });

    ClassifyLayers(Edges,Nodes,Rails);
    LinkElevatedPairs(Edges,Nodes,Rails);
    JoinSurfaceEnds(Edges,Nodes,SampleGround,SampleWater,TunnelRoutes);
    NodeSurfaceCrossings(Edges,Nodes,SampleWater,TunnelRoutes);

    // Flag ALL non-motorway (一般道) opposing/parallel twin edges so they join CorridorGraph and fuse into ONE road surface!
    // Expressways (motorway) remain independent when separated.
    {
        TMap<FIntPoint, TArray<int32, TInlineAllocator<8>>> TwinBins;
        auto TwinCell = [](const FVector2D& P) { return FIntPoint(FMath::FloorToInt(P.X / 3000.0), FMath::FloorToInt(P.Y / 3000.0)); };
        for (int32 EI = 0; EI < Edges.Num(); ++EI) {
            const auto& E = Edges[EI];
            if (E.bSeparateDeck || E.Span.Motorway || E.Span.Foot || E.Span.Sidewalk || E.Span.NonMotor || E.Span.Steps || E.Span.Tube || E.Span.Grade > 1) continue;
            if (!E.Span.Trunk&&!E.Span.Avenue&&!E.Span.OneWay&&!E.bTram&&E.RoadName.IsEmpty())continue;
            const int32 Steps = FMath::Clamp(FMath::CeilToInt(E.Span.Length / 2800.0), 1, 16);
            for (int32 SK = 0; SK <= Steps; ++SK) {
                TwinBins.FindOrAdd(TwinCell(FMath::Lerp(E.Span.A, E.Span.B, double(SK) / Steps))).Add(EI);
            }
        }
        for (int32 EI = 0; EI < Edges.Num(); ++EI) {
            auto& E = Edges[EI];
            if (E.bSeparateDeck || E.Span.Motorway || E.Span.Foot || E.Span.Sidewalk || E.Span.NonMotor || E.Span.Steps || E.Span.Tube || E.Span.Grade > 1) continue;
            if (!E.Span.Trunk&&!E.Span.Avenue&&!E.Span.OneWay&&!E.bTram&&E.RoadName.IsEmpty())continue;
            const FVector2D Mid = (E.Span.A + E.Span.B) * 0.5;
            const FIntPoint Base = TwinCell(Mid);
            const FVector2D Right(-E.Dir.Y, E.Dir.X);
            const double HalfE = E.Span.Width * 50.0;
            for (int32 DY = -1; DY <= 1 && !E.bHasParallelOppTwin; ++DY) {
                for (int32 DX = -1; DX <= 1 && !E.bHasParallelOppTwin; ++DX) {
                    const auto* List = TwinBins.Find(FIntPoint(Base.X + DX, Base.Y + DY));
                    if (!List) continue;
                    for (int32 OJ : *List) {
                        if (OJ == EI) continue;
                        const auto& O = Edges[OJ];
                        if (O.NodeA == E.NodeA || O.NodeA == E.NodeB || O.NodeB == E.NodeA || O.NodeB == E.NodeB) continue;
                        if (FMath::Abs(FVector2D::DotProduct(E.Dir, O.Dir)) < 0.85) continue;
                        if (!E.RoadName.IsEmpty() && !O.RoadName.IsEmpty() && E.RoadName != O.RoadName) continue;
                        if (!NRRoadCorridor::IsCompatiblePair(E.Span.Width, O.Span.Width, E.Span.Fast, O.Span.Fast, E.Span.Avenue, O.Span.Avenue, true)) continue;
                        const double OT = FMath::Clamp(FVector2D::DotProduct(Mid - O.Span.A, O.Dir) / FMath::Max(1.0, O.Span.Length), 0.0, 1.0);
                        const FVector2D Closest = FMath::Lerp(O.Span.A, O.Span.B, OT);
                        if (FMath::Abs(FVector2D::DotProduct(Closest - Mid, E.Dir)) > 480.0) continue;
                        const double Gap = FMath::Abs(FVector2D::DotProduct(Closest - Mid, Right)) - HalfE - O.Span.Width * 50.0;
                        if (Gap < -255. || Gap > 2050.) continue;
                        const bool Same=!E.RoadName.IsEmpty()&&E.RoadName==O.RoadName;
                        if(!E.Span.OneWay&&!O.Span.OneWay&&!E.bOverWater&&!O.bOverWater&&!E.bTram&&!O.bTram&&!(Same&&Gap<310.&&E.Span.Avenue&&O.Span.Avenue))continue;
                        const bool Tram = Rails.Near((Mid+Closest)*.5,FMath::Max(180.,Gap*.5+120.),E.Dir);
                        if(Gap>(Same?910.:535.)&&!Tram)continue;
                        if (E.Span.Deck!=O.Span.Deck && !(E.bOverWater||O.bOverWater)) continue;
                        const double Limit=Tram&&Same?1050.:Same||Tram?630.:300.;
                        if (FMath::Abs(SampleGround(Mid)-SampleGround(Closest))>Limit) continue;
                        E.bHasParallelOppTwin = true;
                        Edges[OJ].bHasParallelOppTwin=true;
                        break;
                    }
                }
            }
        }
    }

    // Prefer starting chains from named national/bridge/water edges so routes claim their continuous spine first.
    TArray<int32> SeedOrder;
    SeedOrder.Reserve(Edges.Num());
    for (int32 I = 0; I < Edges.Num(); ++I) SeedOrder.Add(I);
    SeedOrder.Sort([&](int32 IA, int32 IB) {
        const auto& A = Edges[IA];
        const auto& B = Edges[IB];
        const int32 PA = (A.Span.Deck ? 4 : 0) + (A.bOverWater ? 4 : 0) + (A.bHasParallelOppTwin ? 3 : 0) + (A.Span.Fast ? 2 : 0) + (!A.RoadName.IsEmpty() ? 1 : 0);
        const int32 PB = (B.Span.Deck ? 4 : 0) + (B.bOverWater ? 4 : 0) + (B.bHasParallelOppTwin ? 3 : 0) + (B.Span.Fast ? 2 : 0) + (!B.RoadName.IsEmpty() ? 1 : 0);
        if (PA!=PB) return PA>PB;
        if (A.Span.Length!=B.Span.Length) return A.Span.Length>B.Span.Length;
        if (A.Span.A.X!=B.Span.A.X) return A.Span.A.X<B.Span.A.X;
        if (A.Span.A.Y!=B.Span.A.Y) return A.Span.A.Y<B.Span.A.Y;
        if (A.Span.B.X!=B.Span.B.X) return A.Span.B.X<B.Span.B.X;
        return A.Span.B.Y<B.Span.B.Y;
    });

    for (int32 Seed : SeedOrder) {
        if (Edges[Seed].bUsed || Edges[Seed].bSeparateDeck) continue;
        // Every surface street, including the short link to a bridge or
        // tunnel mouth, participates in the same grade and ownership pass.
        FBuiltChain Chain;
        Edges[Seed].bUsed = true;
        Chain.RoadName = Edges[Seed].RoadName;
        Chain.Category = Edges[Seed].Category;
        if(Edges[Seed].bSharedDeck)Chain.DeckLayer=1+FMath::Max(0,Edges[Seed].Span.Grade);
        TArray<FChainSeg> FwdSegs, BackSegs;
        FwdSegs.Add({Seed, false});

        // Walk forward from NodeB (up to 96 segments so 国道/県道 stay unbroken across dry approaches).
        int32 CurE = Seed;
        int32 CurN = Edges[Seed].NodeB;
        for (int32 Step = 0; Step < 96; ++Step) {
            int32 Absorbed = 0;
            const int32 NextE = PickNext(CurE, CurN, Chain.RoadName, Absorbed);
            if (NextE == INDEX_NONE) break;
            Edges[NextE].bUsed = true;
            if (Chain.RoadName.IsEmpty() && !Edges[NextE].RoadName.IsEmpty()) Chain.RoadName = Edges[NextE].RoadName;
            Chain.AbsorbedBridgeNames += Absorbed;
            const bool bRev = (Edges[NextE].NodeB == CurN);
            FwdSegs.Add({NextE, bRev});
            CurN = OtherNode(Edges[NextE], CurN);
            CurE = NextE;
        }
        // Walk backward from NodeA.
        CurE = Seed;
        CurN = Edges[Seed].NodeA;
        for (int32 Step = 0; Step < 96; ++Step) {
            int32 Absorbed = 0;
            const int32 PrevE = PickNext(CurE, CurN, Chain.RoadName, Absorbed);
            if (PrevE == INDEX_NONE) break;
            Edges[PrevE].bUsed = true;
            if (Chain.RoadName.IsEmpty() && !Edges[PrevE].RoadName.IsEmpty()) Chain.RoadName = Edges[PrevE].RoadName;
            Chain.AbsorbedBridgeNames += Absorbed;
            const bool bRev = (Edges[PrevE].NodeA == CurN);
            BackSegs.Add({PrevE, bRev});
            CurN = OtherNode(Edges[PrevE], CurN);
            CurE = PrevE;
        }
        Chain.Segs.Reserve(BackSegs.Num() + FwdSegs.Num());
        for (int32 I = BackSegs.Num() - 1; I >= 0; --I) Chain.Segs.Add(BackSegs[I]);
        Chain.Segs.Append(FwdSegs);

        // Compute aggregate chain flags.
        TArray<double> Widths;
        TMap<int32, int32> LaneFreq;
        int32 OneWayCnt = 0;
        for (const auto& CS : Chain.Segs) {
            const auto& E = Edges[CS.EdgeIdx];
            Chain.bFast |= E.Span.Fast;
            Chain.bMotorway |= E.Span.Motorway;
            Chain.bTrunk |= E.Span.Trunk;
            Chain.bAvenue |= E.Span.Avenue;
            Chain.bFoot |= E.Span.Foot;
            Chain.bSidewalk |= E.Span.Sidewalk;
            Chain.bNonMotor |= E.Span.NonMotor;
            Chain.bHasBridge |= E.Span.Deck;
            Chain.bHasWater |= E.bOverWater;
            Chain.bHasParallelOppTwin |= E.bHasParallelOppTwin || E.bTram;
            Chain.MaxLanes = FMath::Max(Chain.MaxLanes, E.Span.DeckLanes);
            if (E.Span.DeckLanes >= 1) LaneFreq.FindOrAdd(E.Span.DeckLanes) += 1;
            if (E.Span.OneWay) ++OneWayCnt;
            Widths.Add(E.Span.Width);
        }
        int32 BestLaneCnt = 0;
        for (const auto& LF : LaneFreq) {
            if (LF.Value > BestLaneCnt || (LF.Value == BestLaneCnt && LF.Key < Chain.ModeLanes)) {
                BestLaneCnt = LF.Value;
                Chain.ModeLanes = LF.Key;
            }
        }
        Widths.Sort();
        Chain.MedianWidthM = Widths[Widths.Num() / 2];
        Chain.bOneWay = OneWayCnt * 2 >= Chain.Segs.Num();
        if (Chain.bFoot || Chain.bSidewalk) {
            Chain.bNonMotor = true;
        }
        CorridorGraph.AbsorbedBridgeNames += Chain.AbsorbedBridgeNames;
        Chains.Add(MoveTemp(Chain));
    }
    CorridorGraph.ChainCount = Chains.Num();
    // 5. Resample each chain into uniform continuous Stations (~250 cm pitch), detect dry bank anchors.
    auto SampleChainStations = [&](FBuiltChain& C) {
        const auto& FirstSeg = C.Segs[0];
        const auto& E0 = Edges[FirstSeg.EdgeIdx];
        TArray<FVector2D> Pts;
        TArray<double> HalfWs;
        TArray<bool> IsBr;
        TArray<int32> IsLanes;
        Pts.Add(Nodes[FirstSeg.bReversed?E0.NodeB:E0.NodeA].Pos);
        for (const auto& CS : C.Segs) {
            const auto& E = Edges[CS.EdgeIdx];
            Pts.Add(Nodes[CS.bReversed?E.NodeA:E.NodeB].Pos);
            HalfWs.Add(FMath::Max(60.0, E.Span.Width * 50.0));
            IsBr.Add(E.Span.Deck);
            IsLanes.Add(E.Span.DeckLanes);
        }
        // Cumulative arc length along raw segments.
        TArray<double> CumS;
        CumS.Reserve(Pts.Num());
        CumS.Add(0.0);
        for (int32 I = 1; I < Pts.Num(); ++I) {
            CumS.Add(CumS.Last() + FVector2D::Distance(Pts[I - 1], Pts[I]));
        }
        const double TotalLen = CumS.Last();
        if (TotalLen < 1.) return;

        // Keep every original break point. Never take half an input row and
        // leave the entire row visible in the tile builder.
        C.Stations.Reset();
        C.Bounds=FBox2D(ForceInit);
        for (int32 RawIdx=0; RawIdx<C.Segs.Num(); ++RawIdx) {
            const double SegLen=CumS[RawIdx+1]-CumS[RawIdx];
            if (SegLen<1.) continue;
            const double Pitch=C.bHasParallelOppTwin||IsBr[RawIdx]||C.bHasWater?275.:C.bFast||C.bAvenue?405.:540.;
            const int32 Count=FMath::Clamp(FMath::CeilToInt32(SegLen/Pitch),1,1800);
            for (int32 K=C.Stations.IsEmpty()?0:1; K<=Count; ++K) {
            const double F=double(K)/Count;
            const double S=CumS[RawIdx]+F*SegLen;
            NRCorridorGraph::FCorridorStation St;
            St.S = S;
            St.bNode=K==0||K==Count;
            St.Pos = FMath::Lerp(Pts[RawIdx], Pts[RawIdx + 1], F);
            C.Bounds += St.Pos;
            St.HalfW = HalfWs[RawIdx];
            const auto& SourcePart=C.Segs[RawIdx];
            const auto& SourceRoad=Edges[SourcePart.EdgeIdx].Span;
            St.WalkHint[0]=SourceRoad.WalkHint[SourcePart.bReversed?1:0];
            St.WalkHint[1]=SourceRoad.WalkHint[SourcePart.bReversed?0:1];
            St.bMappedBridge = IsBr[RawIdx]||(K==Count&&IsBr.IsValidIndex(RawIdx+1)&&IsBr[RawIdx+1]);
            St.SegLanes = (IsLanes[RawIdx] >= 1) ? IsLanes[RawIdx] : C.ModeLanes;
            const FVector2D RawDir = (Pts[RawIdx + 1] - Pts[RawIdx]) / SegLen;
            const FVector2D Right(-RawDir.Y, RawDir.X);
            const double TC = SampleGround(St.Pos);
            const double TL = SampleGround(St.Pos - Right * St.HalfW);
            const double TR = SampleGround(St.Pos + Right * St.HalfW);
            // Lateral relief belongs to cut and fill; it is not crossfall.
            St.TerrainZ=(TC*2.+FMath::Clamp(TL,TC-60.,TC+60.)+FMath::Clamp(TR,TC-60.,TC+60.))*.25;
            St.bTram=Rails.Near(St.Pos,St.HalfW+40.,RawDir);
            St.Z = St.TerrainZ + (5.0 + St.HalfW * 0.0032);
            if(C.DeckLayer){
                const double T=SourcePart.bReversed?1.-F:F;
                const double Rise=SourceRoad.OffsetAt(T);
                const double ProfileZ=Viaducts.Level(SourceRoad.SourceKey,T,TC+Rise);
                St.Z=ProfileZ+5.+St.HalfW*.0032;
                St.bLanding=Rise<42.&&((T<=1.e-5&&SourceRoad.PortalA)||(T>=1.-1.e-5&&SourceRoad.PortalB));
                if(!St.bLanding&&Rise>100.)St.MinimumZ=St.Z-(SourceRoad.InferredDeckHeight?45.:8.);
            }
            double WZ = 0.0;
            if (SampleWater(St.Pos, WZ) || SampleWater(St.Pos + Right * St.HalfW, WZ) || SampleWater(St.Pos - Right * St.HalfW, WZ)) {
                St.bOverWater = true;
                St.WaterZ = WZ;
            }
            C.Stations.Add(St);
            }
        }
        if (C.Stations.Num()<2) return;

        // Smooth station tangents & normals (C1 continuous).
        for (int32 I = 0; I < C.Stations.Num(); ++I) {
            const FVector2D Prev = (I > 0) ? (C.Stations[I].Pos - C.Stations[I - 1].Pos).GetSafeNormal() : FVector2D::ZeroVector;
            const FVector2D Next = (I + 1 < C.Stations.Num()) ? (C.Stations[I + 1].Pos - C.Stations[I].Pos).GetSafeNormal() : FVector2D::ZeroVector;
            FVector2D Sum = Prev + Next;
            if (Sum.IsNearlyZero()) Sum = !Next.IsNearlyZero() ? Next : (!Prev.IsNearlyZero() ? Prev : FVector2D(1.0, 0.0));
            C.Stations[I].Dir = Sum.GetSafeNormal();
            C.Stations[I].Right = FVector2D(-C.Stations[I].Dir.Y, C.Stations[I].Dir.X);
        }

        // Recompute smooth tangent vectors cleanly (2-pass unit averaging prevents sharp corner twists).
        for (int32 Pass = 0; Pass < 2; ++Pass) {
            TArray<FVector2D> NextDirs;
            NextDirs.SetNumUninitialized(C.Stations.Num());
            for (int32 I = 0; I < C.Stations.Num(); ++I) {
                const FVector2D D0 = (I > 0) ? C.Stations[I - 1].Dir : C.Stations[I].Dir;
                const FVector2D D1 = C.Stations[I].Dir;
                const FVector2D D2 = (I + 1 < C.Stations.Num()) ? C.Stations[I + 1].Dir : C.Stations[I].Dir;
                NextDirs[I] = (D0 * 0.25 + D1 * 0.5 + D2 * 0.25).GetSafeNormal();
                if (NextDirs[I].IsNearlyZero()) NextDirs[I] = D1;
            }
            for (int32 I = 0; I < C.Stations.Num(); ++I) {
                C.Stations[I].Dir = NextDirs[I];
                C.Stations[I].Right = FVector2D(-NextDirs[I].Y, NextDirs[I].X);
            }
        }
        C.ActiveStart=0;
        C.ActiveEnd=C.Stations.Num()-1;
        C.bPromoted = true;
    };

    for(auto& C:Chains){
        SampleChainStations(C);
        if(C.bPromoted&&!C.DeckLayer)FitShelf(C,Edges,Nodes,RawLand,SampleWater);
    }

    // 7. Solve C1-continuous bank-to-bank elevations for every promoted corridor.
    auto SolveChainElevation = [&](FBuiltChain& C) {
        if (!C.bPromoted || C.DeckLayer) return;
        const double AutoSurf = 5.0 + C.MedianWidthM * 0.16;
        // Build dry/wet flag along Stations.
        const int32 N = C.Stations.Num();
        for (int32 I = 0; I < N; ++I) {
            C.Stations[I].Z = C.Stations[I].TerrainZ + AutoSurf;
        }
        // For every contiguous hazardous span (bOverWater || bMappedBridge), walk outward to verified dry ground anchors.
        for (int32 I = 0; I < N; ) {
            if (!C.Stations[I].bOverWater && !C.Stations[I].bMappedBridge) { ++I; continue; }
            int32 R = I;
            while (R + 1 < N && (C.Stations[R + 1].bOverWater || C.Stations[R + 1].bMappedBridge)) ++R;
            double WZSum = 0.0;
            int32 WZCnt = 0;
            for (int32 K = I; K <= R; ++K) {
                if (C.Stations[K].bOverWater) { WZSum += C.Stations[K].WaterZ; ++WZCnt; }
            }
            const bool bCrossesWater = WZCnt > 0;
            const double AvgWZ = bCrossesWater ? (WZSum / WZCnt) : -1.0e9;

            // Choose dry bank anchors at least 6 m outside water/bridge if available.
            int32 BankA = FMath::Max(0, I - 3);
            int32 BankB = FMath::Min(N - 1, R + 3);
            while (BankA > 0 && C.Stations[BankA].bOverWater) --BankA;
            while (BankB + 1 < N && C.Stations[BankB].bOverWater) ++BankB;

            double ZA = C.Stations[BankA].TerrainZ + AutoSurf;
            double ZB = C.Stations[BankB].TerrainZ + AutoSurf;
            if (bCrossesWater) {
                const double SpanLen = FMath::Max(400.0, C.Stations[BankB].S - C.Stations[BankA].S);
                bool bClamped = false;
                NRRiver::flatBankDatum(AvgWZ, SpanLen, ZA, ZB, bClamped);
                const double MinClear = AvgWZ + (C.bFoot ? 135.0 : 145.0);
                ZA = FMath::Max(ZA, MinClear);
                ZB = FMath::Max(ZB, MinClear);
            }
            // Estimate outer tangent slopes from verified dry approach (clamped safely to +-8%).
            auto SlopeAt = [&](int32 Idx, int32 StepDir) -> double {
                const int32 Other = FMath::Clamp(Idx + StepDir * 4, 0, N - 1);
                if (Other == Idx || C.Stations[Other].bOverWater) return 0.0;
                const double DS = C.Stations[Idx].S - C.Stations[Other].S;
                if (FMath::Abs(DS) < 100.0) return 0.0;
                return FMath::Clamp((C.Stations[Idx].TerrainZ - C.Stations[Other].TerrainZ) / DS, -0.06, 0.06);
            };
            const double SpanS = FMath::Max(100.0, C.Stations[BankB].S - C.Stations[BankA].S);
            const double M0 = SlopeAt(BankA, -1) * SpanS * 0.35;
            const double M1 = SlopeAt(BankB, 1) * SpanS * 0.35;
            for (int32 K = BankA; K <= BankB; ++K) {
                const double T = FMath::Clamp((C.Stations[K].S - C.Stations[BankA].S) / SpanS, 0.0, 1.0);
                double ZVal = HermiteSample(ZA, M0, ZB, M1, T);
                if (bCrossesWater && C.Stations[K].bOverWater) {
                    ZVal = FMath::Max(ZVal, C.Stations[K].WaterZ + (C.bFoot ? 130.0 : 140.0));
                }
                C.Stations[K].Z = ZVal;
            }
            // Smooth 14 m dry approach fade outside BankA / BankB so connection onto untouched terrain has zero kink.
            const double FadeLen = 1400.0;
            for (int32 K = BankA - 1; K >= 0 && C.Stations[BankA].S - C.Stations[K].S <= FadeLen; --K) {
                const double T = FMath::Clamp((C.Stations[BankA].S - C.Stations[K].S) / FadeLen, 0.0, 1.0);
                const double W = 1.0 - T * T * (3.0 - 2.0 * T);
                C.Stations[K].Z = FMath::Lerp(C.Stations[K].TerrainZ + AutoSurf, ZA, W);
            }
            for (int32 K = BankB + 1; K < N && C.Stations[K].S - C.Stations[BankB].S <= FadeLen; ++K) {
                const double T = FMath::Clamp((C.Stations[K].S - C.Stations[BankB].S) / FadeLen, 0.0, 1.0);
                const double W = 1.0 - T * T * (3.0 - 2.0 * T);
                C.Stations[K].Z = FMath::Lerp(C.Stations[K].TerrainZ + AutoSurf, ZB, W);
            }
            I = R + 1;
        }
        // Final toggle: soffit substructure appears where over water or raised > 42 cm;
        // bridge railing (手すり/欄干) is SEPARATE and appears STRICTLY over the actual bridge/water span.
        for (auto& St : C.Stations) {
            St.bNeedsSubstructure = St.bOverWater || (St.Z - St.TerrainZ > 42.0);
            St.bBridgeRail = St.bOverWater || St.bMappedBridge;
        }
    };

    for (auto& C : Chains) SolveChainElevation(C);

    TSet<int32> CandidateRows;
    for (const auto& C:Chains) if (C.bPromoted)
        for (const auto& Seg:C.Segs) CandidateRows.Add(Seg.EdgeIdx);
    TunnelRoutes.splitBranches();
    CorridorGraph.Bores=TunnelRoutes.paths();
    if(!bTunnelLocalGeo&&GridN>1)
        CutMountainRuns(Chains,Edges,Nodes,RawLand,CorridorGraph.Bores);
    int32 SeamCount=0;
    PlanSections(Chains,Rails,CorridorGraph,SeamCount);
    // Stable primary ownership. Never sort by paint attributes, UUIDs
    // or the order in which neighbouring tiles arrived.
    Chains.StableSort([](const FBuiltChain& A,const FBuiltChain& B) {
        const int32 RA=NRRoadCorridor::PriorityRank(A.Category),RB=NRRoadCorridor::PriorityRank(B.Category);
        if (RA!=RB) return RA>RB;
        if (A.Divided()!=B.Divided()) return A.Divided();
        if (A.MedianWidthM!=B.MedianWidthM) return A.MedianWidthM>B.MedianWidthM;
        const auto& P=A.Stations[0].Pos;const auto& Q=B.Stations[0].Pos;
        if (P.X!=Q.X) return P.X<Q.X;
        if (P.Y!=Q.Y) return P.Y<Q.Y;
        return A.Stations.Last().S>B.Stations.Last().S;
    });
    if(Cancelled.load())return false;
    SolveProfiles(Chains,SeamCount,false,CorridorGraph.Bores);

    // A single spatial index serves junctions, side-road openings and shoulders.
    struct FAdjSeg {
        FVector2D A, B, Dir;
        double Length, HalfW, ZA, ZB;
        int32 ChainIdx;
        int32 StationIdx;
        bool bIsCorridor;
        bool bSub;
    };
    TArray<FAdjSeg> AdjSegs;
    TMap<FIntPoint, TArray<int32, TInlineAllocator<8>>> AdjBins;
    auto AdjBin = [](const FVector2D& P) { return FIntPoint(FMath::FloorToInt(P.X / 2800.0), FMath::FloorToInt(P.Y / 2800.0)); };
    auto RegisterAdj = [&](const FAdjSeg& Seg) {
        if (Seg.Length < 10.0) return;
        const int32 Id = AdjSegs.Add(Seg);
        const int32 X0 = FMath::FloorToInt((FMath::Min(Seg.A.X, Seg.B.X) - Seg.HalfW - 400.0) / 2800.0);
        const int32 X1 = FMath::FloorToInt((FMath::Max(Seg.A.X, Seg.B.X) + Seg.HalfW + 400.0) / 2800.0);
        const int32 Y0 = FMath::FloorToInt((FMath::Min(Seg.A.Y, Seg.B.Y) - Seg.HalfW - 400.0) / 2800.0);
        const int32 Y1 = FMath::FloorToInt((FMath::Max(Seg.A.Y, Seg.B.Y) + Seg.HalfW + 400.0) / 2800.0);
        if ((X1 - X0 + 1) * (Y1 - Y0 + 1) > 49) return;
        for (int32 Y = Y0; Y <= Y1; ++Y) {
            for (int32 X = X0; X <= X1; ++X) {
                AdjBins.FindOrAdd(FIntPoint(X, Y)).Add(Id);
            }
        }
    };
    for (int32 CI = 0; CI < Chains.Num(); ++CI) {
        const auto& C = Chains[CI];
        if (!C.bPromoted || C.DeckLayer || C.bFoot || C.bSidewalk || C.ActiveEnd <= C.ActiveStart) continue;
        for (int32 K = C.ActiveStart; K < C.ActiveEnd; ++K) {
            const auto& S0 = C.Stations[K];
            const auto& S1 = C.Stations[K + 1];
            const FVector2D D = S1.Pos - S0.Pos;
            const double L = D.Size();
            if (L < 10.0) continue;
            RegisterAdj({S0.Pos, S1.Pos, D / L, L, 0.5 * (S0.HalfW + S1.HalfW), S0.Z, S1.Z, CI, K, true, S0.bNeedsSubstructure || S1.bNeedsSubstructure});
        }
    }
    // Include non-owned ground/bridge motor roads so intersections & adjacent ramps classify accurately.
    for (const auto& E : Edges) {
        if (E.Span.Foot || E.Span.Sidewalk || E.Span.NonMotor || E.Span.Steps || E.Span.Tube) continue;
        if (E.bUsed) continue; // Already indexed via promoted Chains
        const double AutoS = 5.0 + E.Span.Width * 0.16;
        const double ZA = SampleGround(E.Span.A) + E.Span.Rise0 + AutoS;
        const double ZB = SampleGround(E.Span.B) + E.Span.Rise1 + AutoS;
        RegisterAdj({E.Span.A, E.Span.B, E.Dir, E.Span.Length, E.Span.Width * 50.0, ZA, ZB, INDEX_NONE, INDEX_NONE, false, E.Span.Deck || E.bOverWater});
    }

    for (int32 CI = 0; CI < Chains.Num(); ++CI) {
        auto& C = Chains[CI];
        if (!C.bPromoted || C.DeckLayer || C.bFoot || C.bSidewalk) continue;
        for (int32 K = C.ActiveStart; K <= C.ActiveEnd; ++K) {
            auto& St = C.Stations[K];
            const FIntPoint Base = AdjBin(St.Pos);
            for (int32 DY = -1; DY <= 1; ++DY) {
                for (int32 DX = -1; DX <= 1; ++DX) {
                    const auto* List = AdjBins.Find(FIntPoint(Base.X + DX, Base.Y + DY));
                    if (!List) continue;
                    for (int32 SegId : *List) {
                        const auto& O = AdjSegs[SegId];
                        if (O.bIsCorridor && O.ChainIdx == CI && FMath::Abs(O.StationIdx - K) <= 4) continue;
                        const double T = FMath::Clamp(FVector2D::DotProduct(St.Pos - O.A, O.Dir) / FMath::Max(1.0, O.Length), 0.0, 1.0);
                        const FVector2D Closest = FMath::Lerp(O.A, O.B, T);
                        const double OZ = FMath::Lerp(O.ZA, O.ZB, T);
                        if (FMath::Abs(OZ - St.Z) > 210.0) continue;
                        const double AbsDot = FMath::Abs(FVector2D::DotProduct(St.Dir, O.Dir));
                        const double CenterDist = FVector2D::Distance(St.Pos, Closest);
                        if (AbsDot < 0.70) {
                            // Genuine crossing or T-junction mouth at compatible elevation.
                            if (CenterDist <= St.HalfW + O.HalfW + 340.0) {
                                St.bAtJunction = true;
                            }
                            continue;
                        }
                        // Parallel adjacent carriageway (supports 2, 3, 4+ lanes & staggered slip ramps!).
                        const double AlongOff = FMath::Abs(FVector2D::DotProduct(Closest - St.Pos, St.Dir));
                        if (AlongOff > 520.0) continue;
                        const double Signed = FVector2D::DotProduct(Closest - St.Pos, St.Right);
                        const double Gap = FMath::Abs(Signed) - St.HalfW - O.HalfW;
                        if(Gap< -120.||Gap>(C.bHasParallelOppTwin||St.bTram?1120.:335.)||AbsDot<.87||C.Divided())continue;
                        const int32 SideIdx = (Signed >= 0.0) ? 1 : 0;
                        if (!St.bSuppressOuter[SideIdx]) {
                            St.bSuppressOuter[SideIdx] = true;
                            ++CorridorGraph.SuppressedInnerWalls;
                        }
                    }
                }
            }
        }
        // Open junction mouths cleanly by propagating bAtJunction 1 station outward & dropping flat dry substructures.
        TArray<bool> RawJ;
        RawJ.SetNumZeroed(C.Stations.Num());
        for (int32 K = C.ActiveStart; K <= C.ActiveEnd; ++K) RawJ[K] = C.Stations[K].bAtJunction;
        for (int32 K = C.ActiveStart; K <= C.ActiveEnd; ++K) {
            if ((K > C.ActiveStart && RawJ[K - 1]) || (K < C.ActiveEnd && RawJ[K + 1])) {
                if (FMath::Abs(C.Stations[K].Z - C.Stations[K].TerrainZ) < 150.0) C.Stations[K].bAtJunction = true;
            }
            if (C.Stations[K].bAtJunction) {
                ++CorridorGraph.JunctionStations;
                if (!C.Stations[K].bOverWater && (C.Stations[K].Z - C.Stations[K].TerrainZ < 130.0)) {
                    C.Stations[K].bNeedsSubstructure = false;
                }
            }
        }
    }

    // Collect each junction once, using the physical width of its primary road.
    struct FHubArmInfo {
        FVector2D AwayDir;
        double HalfW;
        int32 Rank;
        bool bOneWay;
        double ArmZ;
        FVector2D Anchor;
        bool bIsFused;
        int32 Source=INDEX_NONE;
    };
    struct FRawHub {
        FVector2D SumPos = FVector2D::ZeroVector;
        int32 Count = 0;
        double Radius = 400.0;
        double Z = 0.0;
        bool bHasCorridorZ = false;
        bool bHasFusedPrimary = false;
        int32 PrimaryRank = -1;
        double PrimaryWidthM = 0.0;
        double PrimaryHalfW = 300.0;
        FVector2D PrimaryDir = FVector2D(1.0, 0.0);
        FVector2D PrimaryAnchor = FVector2D::ZeroVector;
    };
    TArray<FRawHub> RawHubs;
    TMap<FIntPoint, TArray<int32, TInlineAllocator<4>>> RawHubBins;
    auto FindPromotedZNear = [&](const FVector2D& Pt, const FVector2D& Dir, int32& OutRank, double& OutZ, double& OutHalfW, FVector2D& OutAnchor, FVector2D& OutDir, bool& OutIsFused) -> bool {
        double Best=1.e20;
        bool bFound=false;
        const auto* List=AdjBins.Find(AdjBin(Pt));
        if (!List) return false;
        for (int32 Id:*List) {
            const auto& S=AdjSegs[Id];
            if (!S.bIsCorridor || FMath::Abs(S.Dir|Dir)<.70) continue;
            const double T=FMath::Clamp(((Pt-S.A)|S.Dir)/S.Length,0.,1.);
            const auto Anchor=FMath::Lerp(S.A,S.B,T);
            const double D=(Anchor-Pt).Size();
            if (D>S.HalfW+220.) continue;
            const auto& C=Chains[S.ChainIdx];
            const double Score=D/FMath::Max(1.,S.HalfW)-(C.Divided()?1.:0.);
            if (Score>=Best) continue;
            Best=Score;
            OutZ=FMath::Lerp(S.ZA,S.ZB,T);
            OutRank=NRRoadCorridor::PriorityRank(C.Category);
            OutHalfW=S.HalfW;
            OutAnchor=Anchor;
            OutDir=S.Dir;
            OutIsFused=C.Divided();
            bFound=true;
        }
        return bFound;
    };
    for (const auto& Nd : Nodes) {
        if (Nd.Edges.Num() < 3) continue;
        TArray<FHubArmInfo, TInlineAllocator<8>> MotorArms;
        bool bTouchesCorridor = false;
        for (int32 EIdx : Nd.Edges) {
            const auto& E = Edges[EIdx];
            if (E.bSeparateDeck||E.bSharedDeck) continue;
            const FVector2D Away = (E.NodeA == (&Nd - Nodes.GetData())) ? E.Dir : -E.Dir;
            double ArmZ = SampleGround(Nd.Pos) + ((E.NodeA == (&Nd - Nodes.GetData())) ? E.Span.Rise0 : E.Span.Rise1) + 5.0 + E.Span.Width * 0.16;
            int32 ArmRank = NRRoadCorridor::PriorityRank(E.Category);
            double ArmHalfW = E.Span.Width * 50.0;
            FVector2D ArmAnchor = Nd.Pos;
            bool bArmFused = false;
            int32 CorrRank = 0;
            double CorrZ = 0.0, CorrHalfW = 0.0;
            FVector2D CorrAnchor, CorrDir;
            bool bCorrFused = false;
            if (FindPromotedZNear(Nd.Pos, Away, CorrRank, CorrZ, CorrHalfW, CorrAnchor, CorrDir, bCorrFused)) {
                ArmZ = CorrZ;
                ArmRank = FMath::Max(ArmRank, CorrRank);
                if (bCorrFused || CorrHalfW > ArmHalfW) ArmHalfW = CorrHalfW;
                ArmAnchor = CorrAnchor;
                bArmFused = bCorrFused;
                bTouchesCorridor = true;
            }
            MotorArms.Add({Away, ArmHalfW, ArmRank, E.Span.OneWay, ArmZ, ArmAnchor, bArmFused, EIdx});
        }
        if (MotorArms.Num() < 3) continue;
        // Keep acute forks as well as T and four-arm junctions. The old hub
        // mask only retains broad crossings and loses the actual lane axes.
        if(MotorArms.Num()<=16){
            const int32 NodeId=int32(&Nd-Nodes.GetData());
            int32 Seed=0;
            for(int32 K=1;K<MotorArms.Num();++K)
                if(MotorArms[K].Rank>MotorArms[Seed].Rank)Seed=K;
            NRDriveSpace::FIntersection J;
            J.Point=Nd.Pos;J.Z=MotorArms[Seed].ArmZ;
            for(const auto& Leg:MotorArms){
                if(FMath::Abs(Leg.ArmZ-J.Z)>610.||Leg.AwayDir.IsNearlyZero()||!Edges.IsValidIndex(Leg.Source))continue;
                const auto& E=Edges[Leg.Source];const auto& R=E.Span;
                const auto D=Leg.AwayDir.GetSafeNormal();
                const double Offset=Leg.bIsFused?FMath::Clamp((Leg.Anchor-J.Point)|FVector2D(-D.Y,D.X),-Leg.HalfW,Leg.HalfW):0.;
                NRDriveSpace::FArm Arm;
                Arm.Dir=D;Arm.Z=Leg.ArmZ;Arm.Half=Leg.HalfW;Arm.Offset=Offset;
                Arm.Flags=R.TrafficFlags()|(Leg.bIsFused?NRDriveSpace::Paired:0);
                if(Leg.bIsFused)Arm.Flags&=~NRDriveSpace::OneWay;
                Arm.Lanes=Leg.bIsFused?0:R.DeckLanes;
                Arm.In=!R.OneWay||Leg.bIsFused||E.NodeB==NodeId;
                Arm.Out=!R.OneWay||Leg.bIsFused||E.NodeA==NodeId;
                if(auto* Twin=J.Arms.FindByPredicate([&](const auto& X){return (X.Dir|D)>.9848;})){
                    Twin->In|=Arm.In;Twin->Out|=Arm.Out;Twin->Flags|=Arm.Flags;
                    Twin->Half=FMath::Max(Twin->Half,Arm.Half);
                }else J.Arms.Add(Arm);
            }
            if(J.Arms.Num()>=3&&J.Arms.Num()<=8){
                J.Measure();
                const int32 Id=CorridorGraph.Intersections.Add(MoveTemp(J));
                CorridorGraph.IntersectionCells.FindOrAdd(NRDriveSpace::FNetwork::Cell(Nd.Pos)).Add(Id);
            }
        }
        bool bCrosses = false;
        double MaxCrossHalf = 0.0;
        for (int32 AIdx = 0; AIdx < MotorArms.Num(); ++AIdx) {
            for (int32 BIdx = AIdx + 1; BIdx < MotorArms.Num(); ++BIdx) {
                if (FMath::Abs(FVector2D::DotProduct(MotorArms[AIdx].AwayDir, MotorArms[BIdx].AwayDir)) < 0.958 &&
                    FMath::Abs(MotorArms[AIdx].ArmZ - MotorArms[BIdx].ArmZ) <= 610.0) {
                    bCrosses = true;
                    MaxCrossHalf = FMath::Max3(MaxCrossHalf, MotorArms[AIdx].HalfW, MotorArms[BIdx].HalfW);
                }
            }
        }
        if (!bCrosses) continue;
        int32 BestArm = 0;
        for (int32 AI = 1; AI < MotorArms.Num(); ++AI) {
            const bool bBetter =
                (MotorArms[AI].Rank > MotorArms[BestArm].Rank) ||
                (MotorArms[AI].Rank == MotorArms[BestArm].Rank && MotorArms[AI].bIsFused && !MotorArms[BestArm].bIsFused) ||
                (MotorArms[AI].Rank == MotorArms[BestArm].Rank && MotorArms[AI].bIsFused == MotorArms[BestArm].bIsFused && MotorArms[AI].HalfW > MotorArms[BestArm].HalfW);
            if (bBetter) BestArm = AI;
        }
        if (!bTouchesCorridor && MotorArms[BestArm].Rank < 2) continue;
        const double Rad = FMath::Clamp(FMath::Max(MaxCrossHalf, MotorArms[BestArm].HalfW) * 1.08 + 140.0, 380.0, 1800.0);
        // O(1) spatial hash cluster merge within 900 cm — NO 512 cap!
        const FIntPoint HCell(FMath::FloorToInt(Nd.Pos.X / 900.0), FMath::FloorToInt(Nd.Pos.Y / 900.0));
        int32 MergeIdx = INDEX_NONE;
        for (int32 DY = -1; DY <= 1 && MergeIdx == INDEX_NONE; ++DY) {
            for (int32 DX = -1; DX <= 1 && MergeIdx == INDEX_NONE; ++DX) {
                const auto* HList = RawHubBins.Find(FIntPoint(HCell.X + DX, HCell.Y + DY));
                if (!HList) continue;
                for (int32 HI : *HList) {
                    const FVector2D Cent = RawHubs[HI].SumPos / FMath::Max(1, RawHubs[HI].Count);
                    if (FVector2D::DistSquared(Cent, Nd.Pos) <= 900.0 * 900.0 && FMath::Abs(RawHubs[HI].Z - MotorArms[BestArm].ArmZ) <= 180.0) {
                        MergeIdx = HI;
                        break;
                    }
                }
            }
        }
        const auto& BA = MotorArms[BestArm];
        if (MergeIdx == INDEX_NONE) {
            MergeIdx = RawHubs.AddDefaulted();
            auto& H = RawHubs[MergeIdx];
            H.Z = BA.ArmZ;
            H.bHasCorridorZ = bTouchesCorridor;
            H.bHasFusedPrimary = BA.bIsFused;
            H.PrimaryRank = BA.Rank;
            H.PrimaryWidthM = BA.HalfW * 0.02;
            H.PrimaryHalfW = BA.HalfW;
            H.PrimaryDir = BA.AwayDir;
            H.PrimaryAnchor = BA.Anchor;
            H.Radius = Rad;
            RawHubBins.FindOrAdd(HCell).Add(MergeIdx);
        } else {
            auto& H = RawHubs[MergeIdx];
            const bool bTakePrimary =
                (BA.Rank > H.PrimaryRank) ||
                (BA.Rank == H.PrimaryRank && BA.bIsFused && !H.bHasFusedPrimary) ||
                (BA.Rank == H.PrimaryRank && BA.bIsFused == H.bHasFusedPrimary && BA.HalfW > H.PrimaryHalfW);
            if (bTakePrimary) {
                H.PrimaryRank = BA.Rank;
                H.PrimaryWidthM = BA.HalfW * 0.02;
                H.PrimaryHalfW = BA.HalfW;
                H.PrimaryDir = BA.AwayDir;
                H.PrimaryAnchor = BA.Anchor;
                H.bHasFusedPrimary = BA.bIsFused;
                if (bTouchesCorridor || !H.bHasCorridorZ) {
                    H.Z = BA.ArmZ;
                    H.bHasCorridorZ |= bTouchesCorridor;
                }
            } else if (bTouchesCorridor && !H.bHasCorridorZ) {
                H.Z = BA.ArmZ;
                H.bHasCorridorZ = true;
            }
            H.Radius = FMath::Clamp(FMath::Max(H.Radius, Rad + 120.0), 380.0, 1850.0);
        }
        auto& Target = RawHubs[MergeIdx];
        Target.SumPos += Nd.Pos;
        Target.Count += 1;
    }

    // Only mapped crossing geometry owns markings. Junctions shape the street.
    for (const auto& RH : RawHubs) {
        if (RH.Count < 1) continue;
        NRCorridorGraph::FJunctionHub Hub;
        Hub.Center = RH.SumPos / double(RH.Count);
        Hub.Radius = RH.Radius;
        Hub.Z = RH.Z;
        Hub.PrimaryRank = RH.PrimaryRank;
        Hub.PrimaryWidthM = RH.PrimaryWidthM;
        Hub.PrimaryHalfW = RH.PrimaryHalfW;
        Hub.PrimaryDir = RH.PrimaryDir;
        Hub.PrimaryAnchor = RH.PrimaryAnchor;
        Hub.bHasPrimaryAnchor = true;
        CorridorGraph.RegisterJunctionHub(Hub);
        ++CorridorGraph.JunctionHubCount;

    }

    #include "NRJunctionGrade.inl"

    if(Cancelled.load())return false;
    #include "NRWalkPlan.inl"

    // Emit each planned interval once, including its contributing shoulders.
    NRRoadRuntime::FBatch Batch;
    const FVector Up(0.0, 0.0, 1.0);
    const FLinearColor ConcStruct(0.285f, 0.278f, 0.261f, 1.0f);
    const FLinearColor SteelRail(0.34f, 0.38f, 0.40f, 0.8f);

    FStreetEnds OpenEnds;
    int32 Promoted = 0;
    int32 TotalVerts = 0;
    int32 TotalTris = 0;
    int32 MeshChunks = 0;
    auto FlushBatch = [&]() {
        if (Batch.Count() == 0) return;
        TotalVerts += Batch.Count();
        TotalTris += (Batch.Asphalt.I.Num() + Batch.Concrete.I.Num() + Batch.Barrier.I.Num() + Batch.Trim.I.Num()) / 3;
        Store(Batch);++MeshChunks;
        Batch = NRRoadRuntime::FBatch{};
    };
    for (const auto& C : Chains) {
        if (!C.bPromoted || C.ActiveStart == INDEX_NONE || C.ActiveEnd <= C.ActiveStart) continue;
        if(Cancelled.load())return false;
        if (Batch.Count() > 96000) FlushBatch();
        ++Promoted;

        // Register end pins for non-owned joining ground roads so approaches weld at 0.0cm vertical diff.
        if(!C.DeckLayer||C.Stations[C.ActiveStart].bLanding)CorridorGraph.AddPin(C.Stations[C.ActiveStart].Pos, C.Stations[C.ActiveStart].Z, C.bFoot || C.bSidewalk);
        if(!C.DeckLayer||C.Stations[C.ActiveEnd].bLanding)CorridorGraph.AddPin(C.Stations[C.ActiveEnd].Pos, C.Stations[C.ActiveEnd].Z, C.bFoot || C.bSidewalk);

        const int32 ChainRank = NRRoadCorridor::PriorityRank(C.Category);
        auto IsInHubMask = [&](const NRCorridorGraph::FCorridorStation& St) -> bool {
            if(C.DeckLayer)return false;
            NRCorridorGraph::FJunctionHub Hub{};
            if (!CorridorGraph.SampleJunctionHub(St.Pos, Hub, 180.0)) return false;
            const bool bMinor = (ChainRank < Hub.PrimaryRank) || (FMath::Abs(FVector2D::DotProduct(St.Dir, Hub.PrimaryDir)) < 0.65);
            return FVector2D::Distance(St.Pos, Hub.Center) <= Hub.Radius + (bMinor ? 180.0 : 0.0);
        };
        
        const int32 SpanCount = C.ActiveEnd - C.ActiveStart + 1;
        double SupportAt=C.Stations[C.ActiveStart].S+1320.;
        const auto HasEdge=[&](int32 End,int32 Side){
            if(End<=C.ActiveStart||End>C.ActiveEnd||C.DeckLayer)return false;
            const auto& A=C.Stations[End-1];const auto& B=C.Stations[End];
            if(!C.Divided()&&(B.bSuppressOuter[Side]||B.HalfW<175.))return false;
            const double Near=FMath::Min(A.MarkDistance,B.MarkDistance);
            return Near<4100.?Near>=65.:!A.bAtJunction&&!B.bAtJunction&&!IsInHubMask(A)&&!IsInHubMask(B);
        };
        for (int32 LocalI = 1; LocalI < SpanCount; ++LocalI) {
            const auto& Prev = C.Stations[C.ActiveStart + LocalI - 1];
            const auto& St = C.Stations[C.ActiveStart + LocalI];
            FVector P0L(Prev.Pos - Prev.Right * Prev.HalfW, Prev.Z);
            FVector P0R(Prev.Pos + Prev.Right * Prev.HalfW, Prev.Z);
            FVector PosL(St.Pos - St.Right * St.HalfW, St.Z);
            FVector PosR(St.Pos + St.Right * St.HalfW, St.Z);
            EmitPavement(Batch,CorridorGraph,C,Prev,St,P0L,P0R,PosL,PosR,
                !Prev.bAtJunction && !IsInHubMask(Prev),!St.bAtJunction && !IsInHubMask(St));

            const double DS = FMath::Max(1.0, St.S - Prev.S);
            if (!C.bFoot && !C.bSidewalk) {
                CorridorGraph.MaxSlope = FMath::Max(CorridorGraph.MaxSlope, FMath::Abs(St.Z - Prev.Z) / DS);
            }
            if (St.bOverWater && St.Z < St.WaterZ + 120.0) ++CorridorGraph.WetViolations;

            if (!C.bFoot && !C.bSidewalk && !C.bNonMotor) {
                const auto Centre0=(P0L+P0R)*.5, Centre1=(PosL+PosR)*.5;
                const double Half=FMath::Max((P0R-P0L).Size2D(),(PosR-PosL).Size2D())*.5;
                Batch.DriveStrips.Add({Centre0,Centre1,Half,C.DeckLayer?FMath::Max(1,int32(C.DeckLayer)-1):0});
                const bool Span=C.DeckLayer!=0||St.bOverWater||Prev.bOverWater||St.bMappedBridge||Prev.bMappedBridge;
                const double Walk=FMath::Max(FMath::Max(St.LeftSidewalkW,St.RightSidewalkW),
                                              FMath::Max(Prev.LeftSidewalkW,Prev.RightSidewalkW));
                CorridorGraph.RegisterSurfaceZone(FVector2D(Centre0),FVector2D(Centre1),Half+Walk,Centre0.Z,Centre1.Z,Span);
            }

            // Emit continuous sidewalks, curb risers, dry skirts, OR elevated parapets/handrails/soffits.
            const FVector Along3((St.Pos - Prev.Pos).GetSafeNormal(), 0.0);
            const FVector Right3(-Along3.Y, Along3.X, 0.0);
            const double Depth = C.bFoot ? 27.0 : 72.0;
            const bool bSub = St.bNeedsSubstructure || Prev.bNeedsSubstructure;
            const bool bJunc = St.bAtJunction || Prev.bAtJunction;

            if (bSub)
                NRRoadRuntime::Panel(Batch.Trim, P0L - Up * Depth, PosL - Up * Depth, PosR - Up * Depth, P0R - Up * Depth, ConcStruct, true);
            if (bSub && !bJunc) {
                // One crosshead under the combined slab. Keep the ground
                // route and rail clearances open under the flyover.
                if(!C.bFoot&&St.S>=SupportAt&&C.Stations.Last().S-St.S>640.){
                    const double Base=RawLand(St.Pos);
                    const double H=St.Z-Depth-Base;
                    bool Blocked=Rails.Near(St.Pos,232.,FVector2D::ZeroVector);
                    if(St.bTram)Blocked=false;
                    CorridorGraph.Driving.Visit(St.Pos,[&](const NRDriveSpace::FStrip& R){
                        if(R.Inside(St.Pos,233.)&&R.Z(R.T(St.Pos))<St.Z-190.)Blocked=true;
                    });
                    if(H>162.&&!Blocked){
                        const FVector Pier(St.Pos,Base-90.);
                        const auto Side=FVector(St.Right,0.);
                        const double W=FMath::Clamp(St.HalfW*.23,69.,224.);
                        NRRoadRuntime::Beam(Batch.Barrier,Pier-Along3*69.,Pier+Along3*69.,Side*W,H+33.,ConcStruct,true);
                        const FVector Cap=FVector(St.Pos,St.Z-Depth-66.);
                        NRRoadRuntime::Beam(Batch.Trim,Cap-Along3*92.,Cap+Along3*92.,Side*St.HalfW*.75,67.,ConcStruct,true);
                        SupportAt=St.S+2680.;
                    }else if(H<=162.)SupportAt=St.S+760.;
                }else if(!Prev.bNeedsSubstructure)SupportAt=Prev.S+1240.;
            }

            for (int32 SideIdx = 0; SideIdx < 2; ++SideIdx) {
                const int8 SideSign = SideIdx == 0 ? -1 : 1;
                const int32 J=C.ActiveStart+LocalI;
                if(!C.DeckLayer&&HasEdge(J,SideIdx)&&
                   (St.MarkDistance<4050.||Prev.MarkDistance<4050.||IsInHubMask(St)||IsInHubMask(Prev))){
                    const auto Ax=(St.Edge(SideIdx)-Prev.Edge(SideIdx)).GetSafeNormal();
                    auto LineTip=[&](const FSection& End,FVector2D Dir){
                        const double W=C.Divided()?End.OuterBandCm[SideIdx]*.01:End.HalfW*.02;
                        OpenEnds.PaintEnd(FVector(End.Edge(SideIdx),End.Z),Dir,End.Right*double(SideSign),
                                          ShoulderInset(W,C.bFast));
                    };
                    if(!HasEdge(J-1,SideIdx))LineTip(Prev,Ax);
                    if(!HasEdge(J+1,SideIdx))LineTip(St,-Ax);
                }
                if (St.BreakRail[SideIdx]) continue;
                const bool OnBridge=Prev.bBridgeRail||St.bBridgeRail||Prev.bMappedBridge||St.bMappedBridge||
                    St.bOverWater||Prev.bOverWater;
                const double A0=St.WalkStart[SideIdx],A1=St.WalkEnd[SideIdx];
                const FVector RawA=SideIdx==0?P0L:P0R,RawB=SideIdx==0?PosL:PosR;
                const FVector EdgeA=FMath::Lerp(RawA,RawB,A0),EdgeB=FMath::Lerp(RawA,RawB,A1);
                const FVector OutDir=Right3*double(SideSign);
                const double Width=St.WalkWidth[SideIdx];
                double WA=Width,WB=Width;
                if(A0==0.&&Prev.WalkEnd[SideIdx]==1.&&Prev.WalkWidth[SideIdx]>0.)
                    WA=FMath::Min(Width,Prev.WalkWidth[SideIdx]);
                const int32 NextI=C.ActiveStart+LocalI+1;
                if(NextI<=C.ActiveEnd&&A1==1.){
                    const auto& Next=C.Stations[NextI];
                    if(Next.WalkStart[SideIdx]==0.&&Next.WalkWidth[SideIdx]>0.)
                        WB=FMath::Min(Width,Next.WalkWidth[SideIdx]);
                }
                const FVector OuterA=EdgeA+FVector(FMath::Lerp(Prev.Right,St.Right,A0).GetSafeNormal(),0.)*(WA*SideSign);
                const FVector OuterB=EdgeB+FVector(FMath::Lerp(Prev.Right,St.Right,A1).GetSafeNormal(),0.)*(WB*SideSign);
                const double CurbH0=Width<=0.?0.:(A0>0.?2.:12.);
                const double CurbH1=Width<=0.?0.:(A1<1.?2.:12.);
                const FVector TopOutA=OuterA+Up*CurbH0,TopOutB=OuterB+Up*CurbH1;
                if(Width>0.){
                    const FVector TopInA=EdgeA+Up*CurbH0,TopInB=EdgeB+Up*CurbH1;
                    const double U0=FMath::Lerp(Prev.S,St.S,A0)*.01,U1=FMath::Lerp(Prev.S,St.S,A1)*.01;
                    const double PavingW=(WA+WB)*.5;
                    NRRoadRuntime::WalkFinish(Batch.Concrete,TopInA,TopInB,TopOutB,TopOutA,
                        SideSign,U0,U1,PavingW,true);
                    NRRoadRuntime::Panel(Batch.Concrete,EdgeA,EdgeB,TopInB,TopInA,ConcStruct,SideIdx==0);
                    if(A0>0.||LocalI==1||Prev.WalkWidth[SideIdx]<=0.)
                        NRRoadRuntime::Panel(Batch.Concrete,EdgeA,OuterA,TopOutA,TopInA,ConcStruct,SideIdx!=0);
                    if(A1<1.||NextI>C.ActiveEnd||C.Stations[NextI].WalkWidth[SideIdx]<=0.)
                        NRRoadRuntime::Panel(Batch.Concrete,EdgeB,OuterB,TopOutB,TopInB,ConcStruct,SideIdx==0);
                    if(bSub)NRRoadRuntime::Panel(Batch.Trim,EdgeA-Up*Depth,EdgeB-Up*Depth,OuterB-Up*Depth,OuterA-Up*Depth,ConcStruct,SideIdx==0);
                    const bool Plant=!OnBridge&&NRRoadRuntime::BedWidth(FMath::Min(WA,WB))>0.&&
                        !C.bMotorway&&!C.bFoot&&CurbH0>6.&&CurbH1>6.;
                    CorridorGraph.AddWalk({TopInA,TopInB,TopOutA,TopOutB,U0,U1,Plant,OnBridge});
                    if(!OnBridge){
                        const auto WalkAxis=FVector2D(TopInB-TopInA).GetSafeNormal();
                        if(A0>0.||LocalI==1||Prev.WalkWidth[SideIdx]<=0.||Prev.WalkEnd[SideIdx]<1.)
                            OpenEnds.WalkEnd(TopInA,TopOutA,WalkAxis);
                        if(A1<1.||NextI>C.ActiveEnd||C.Stations[NextI].WalkWidth[SideIdx]<=0.||
                           C.Stations[NextI].WalkStart[SideIdx]>0.)
                            OpenEnds.WalkEnd(TopInB,TopOutB,-WalkAxis);
                    }
                }

                if ((OnBridge||bSub)&&(!bJunc||Prev.bOverWater||St.bOverWater)) {
                    NRRoadRuntime::Panel(Batch.Trim, OuterA - Up * Depth, OuterB - Up * Depth, TopOutB, TopOutA, ConcStruct, SideIdx != 0);
                    NRRoadRuntime::Beam(Batch.Barrier, TopOutA - OutDir * 8.0, TopOutB - OutDir * 8.0, Right3 * 10.0, C.bFoot ? 15.0 : 65.0, ConcStruct);
                    if(OnBridge&&!C.bFoot&&Width<=0.)
                        Batch.RememberParapet(TopOutA-OutDir*8.,TopOutB-OutDir*8.,OutDir);
                    NRRoadRuntime::Beam(Batch.Barrier, TopOutA - OutDir * 8.0 + Up * (C.bFoot ? 112.0 : 94.0), TopOutB - OutDir * 8.0 + Up * (C.bFoot ? 112.0 : 94.0), Right3 * 5.0, 6.0, SteelRail);
                } else if (!bJunc||Width>0.) {
                    const double BotA = EdgeA.Z - 58.;
                    const double BotB = EdgeB.Z - 58.;
                    NRRoadRuntime::Panel(Batch.Trim, FVector(OuterA.X, OuterA.Y, BotA), FVector(OuterB.X, OuterB.Y, BotB), TopOutB, TopOutA, ConcStruct, SideIdx != 0);
                }
            }

        }
    }
    OpenEnds.Connect(CorridorGraph,Batch,FlushBatch);
    BakeEmbeddedTracks(Rails,CorridorGraph,Batch,FlushBatch);
    if(Cancelled.load())return false;
    FTrackGrade(CorridorGraph,SampleGround,SampleWater).Build(Batch,FlushBatch);

    // Only committed pavement contributes to corridor formation. A rail,
    // an access road or an elevated deck cannot carve a second valley.
    FlushBatch();
    if(Cancelled.load())return false;
    // Ownership follows tessellation, including the original digitisation
    // direction on a fused dual carriageway. Never let a road at ground
    // level claim a missing viaduct just because their projections coincide.
    const auto Claim=[&](const FJsonValue* Key,const FRawEdge& E){
        const auto& R=E.Span;
        const auto* Sheet=E.bSharedDeck?CorridorGraph.RaisedPaving.Find(1+FMath::Max(R.Grade,0)):&CorridorGraph.Paved;
        if(!Sheet)return;
        const int32 Samples=FMath::Clamp(FMath::CeilToInt(R.Length/185.),1,2704);
        for(int32 K=0;K<Samples;++K){
            double Z=0.,Gap=0.;
            if(Sheet->Sample(FMath::Lerp(R.A,R.B,(K+.5)/Samples),32.,Z,Gap))continue;
            if(!R.Deck&&!CorridorGraph.Bores.empty())
                CorridorGraph.AwaitingFloors.Add({Key,R.A,R.B,Samples});
            return;
        }
        CorridorGraph.OwnedRows.Add(Key);
    };
    for(int32 Id:CandidateRows)Claim(Edges[Id].RowPtr,Edges[Id]);
    for(const auto& Pair:Aliases)if(CandidateRows.Contains(Pair.Value))Claim(Pair.Key,Edges[Pair.Value]);
    CorridorGraph.PromotedCount=Promoted;
    CorridorGraph.bBuilt=true;
    FormTransportTerrain();
    RailLimits=MoveTemp(Rails.Axes);
    const double Ms = (FPlatformTime::Seconds() - StartSec) * 1000.0;
    UE_LOG(LogTemp, Display,
        TEXT("NightRelay CorridorV2 worker | chains=%d | promoted=%d | paired=%d | fused_twins=%d | owned_rows=%d | sup_walls=%d | junc=%d | hubs=%d | welded_foot=%d | gap_slabs=%d | baked_tram_segs=%d | sidewalk_cuts=%d | surf_zones=%d | carved_v=%d | raised_v=%d | max_slope=%.3f | wet_violations=%d | meshes=%d verts=%d tris=%d | ms=%.1f"),
        CorridorGraph.ChainCount, CorridorGraph.PromotedCount, CorridorGraph.PairedCount, CorridorGraph.FusedTwinCount,
        CorridorGraph.OwnedRows.Num(), CorridorGraph.SuppressedInnerWalls, CorridorGraph.JunctionStations,
        CorridorGraph.JunctionHubCount, CorridorGraph.WeldedFootbridges,
        CorridorGraph.GapSlabsEmitted, CorridorGraph.BakedTramSegs, CorridorGraph.SidewalkCuts,
        CorridorGraph.SurfaceZones.Num(),
        CorridorGraph.CarvedVertices, CorridorGraph.RaisedVertices, CorridorGraph.MaxSlope, CorridorGraph.WetViolations, MeshChunks, TotalVerts, TotalTris, Ms);
    return true;
}
