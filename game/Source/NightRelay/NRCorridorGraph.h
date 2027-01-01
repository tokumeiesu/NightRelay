#pragma once
#include "CoreMinimal.h"
#include "ProceduralMeshComponent.h"
#include "NRTransportRail.h"
#include "NRRailNetwork.h"
#include "NRBorePlan.h"
#include "NRDriveSpace.h"
#include "NRStreetPavement.inl"

class FJsonValue;

// Continuous Route-Corridor Graph (NRCorridorGraph).
// Groups fragmented a->b road segments into unbroken route chains (preserving
// route names like 国道206号 while absorbing bridge-named spans such as 下大橋/本大橋),
// classifies N-way parallel adjacency & intersections per station, eliminates 3rd
// inner parapets and double orange lines, welds embedded tramways flush onto
// every bridge deck, and emits shared-vertex mesh + collision components.
namespace NRCorridorGraph {

struct FPin {
    FVector2D Pos = FVector2D::ZeroVector;
    double Z = 0.0;
    bool bFoot = false;
};

struct FRailCover {
    FVector2D A = FVector2D::ZeroVector;
    FVector2D B = FVector2D::ZeroVector;
    FVector2D Dir = FVector2D(1.0, 0.0);
    double HalfWidth = 200.0;
    double Length = 0.0;
};

struct FSurfaceConformZone {
    FVector2D A = FVector2D::ZeroVector;
    FVector2D B = FVector2D::ZeroVector;
    FVector2D Dir = FVector2D(1.0, 0.0);
    double HalfWidth = 300.0;
    double Length = 0.0;
    double ZA = 0.0;
    double ZB = 0.0;
    bool bOverWater = false;
};

struct FRiverMaskReach {
    double North = 0.0;
    double South = 0.0;
    double LeftN = 0.0;
    double RightN = 0.0;
    double LeftS = 0.0;
    double RightS = 0.0;
};

struct FJunctionHub {
    FVector2D Center = FVector2D::ZeroVector;
    double Radius = 420.0;
    double Z = 0.0;
    int32 PrimaryRank = 0;
    double PrimaryWidthM = 6.0;
    double PrimaryHalfW = 300.0;
    FVector2D PrimaryDir = FVector2D(1.0, 0.0);
    FVector2D PrimaryAnchor = FVector2D::ZeroVector;
    bool bHasPrimaryAnchor = false;
    FVector2D PrimaryOrigin() const { return bHasPrimaryAnchor ? PrimaryAnchor : Center; }
};

struct FCorridorStation {
    double S = 0.0;
    FVector2D Pos = FVector2D::ZeroVector;
    FVector2D Dir = FVector2D(1.0, 0.0);
    FVector2D Right = FVector2D(0.0, 1.0);
    double Z = 0.0;
    double TerrainZ = 0.0;
    double WaterZ = -1.0e9;
    bool bOverWater = false;
    bool bMappedBridge = false;
    bool bNeedsSubstructure = false;
    bool bBridgeRail = false;
    bool bAtJunction = false;
    bool bNode = false;
    double HalfW = 300.;
    double LeftSidewalkW = 0., RightSidewalkW = 0.;
    double WalkHint[2]={0.,0.};
    // The run ending here may have a junction opening on only one side.
    double WalkStart[2]={0.,0.},WalkEnd[2]={1.,1.};
    double WalkWidth[2]={0.,0.};
    bool BreakRail[2]={false,false};
    bool bSuppressOuter[2] = {false,false};
    int32 SegLanes = 0;
    // A section becomes a single cross section even when there are two source
    // axes. Width and markings belong to sub-bands of that same surface.
    double OuterBandCm[2] = {0.,0.};
    int32 OuterLanes[2] = {0,0};
    bool bTram = false;
    int32 Seam = INDEX_NONE;
    int32 FlatGroup = INDEX_NONE;
    double MinimumZ = -1.e9;
    bool bLanding = false;
    double MarkDistance = 1.e9;
    FVector2D Edge(int32 Side) const { return Pos + Right * (Side ? HalfW : -HalfW); }
    double MedianCm() const { return FMath::Max(0., HalfW*2.-OuterBandCm[0]-OuterBandCm[1]); }

};

struct FPolyline {
    TArray<FVector2D> Pts;
    bool bFoot = false;
};

struct FState {
    TSet<const FJsonValue*> OwnedRows;
    // Rows crossing an inferred tunnel are adopted only when every gap is
    // bridged by the final colliding bore or by regular pavement.
    struct FMissingSpan { const FJsonValue* Row=nullptr; FVector2D A,B; int32 Samples=0; };
    TArray<FMissingSpan> AwaitingFloors;
    std::vector<NRBore::Path> Bores;
    TMap<FIntPoint, TArray<FPin, TInlineAllocator<4>>> EndPins;
    TArray<FRailCover> RailCovers;
    TMap<FIntPoint, TArray<int32, TInlineAllocator<4>>> RailCoverCells;
    NRStreets::FPavement Paved;
    // Never cut an underpass out of the ground road or imprint an elevated
    // deck into terrain because it happens to share XY coordinates.
    TMap<int32,NRStreets::FPavement> RaisedPaving;
    NRDriveSpace::FNetwork Driving;
    TMap<FString,NRTransportRail::FTrackPlan> TrackPlans;
    NRTransportRail::FNetwork Railway;
    TArray<NRDriveSpace::FIntersection> Intersections;
    TMap<FIntPoint,TArray<int32>> IntersectionCells;
    struct FWalkStrip {
        FVector InA,InB,OutA,OutB;
        double U0=0.,U1=0.;
        bool Plant=false,Bridge=false;
    };
    TArray<FWalkStrip> Sidewalks;
    TMap<FIntPoint,TArray<int32>> SidewalkBins;
    void AddWalk(const FWalkStrip& W){
        if(Sidewalks.Num()>=420000||W.InA.ContainsNaN()||W.InB.ContainsNaN()||
            W.OutA.ContainsNaN()||W.OutB.ContainsNaN())return;
        FBox2D Box(ForceInit);
        for(const auto& P:{W.InA,W.InB,W.OutA,W.OutB})Box+=FVector2D(P);
        if(Box.GetSize().GetMax()>24000.||Box.GetCenter().GetAbs().GetMax()>1.e8)return;
        const int32 I=Sidewalks.Add(W);
        const FVector2D Margin(100.,100.);
        const auto Lo=NRDriveSpace::FNetwork::Cell(Box.Min-Margin);
        const auto Hi=NRDriveSpace::FNetwork::Cell(Box.Max+Margin);
        for(int32 X=Lo.X;X<=Hi.X;++X)for(int32 Y=Lo.Y;Y<=Hi.Y;++Y)
            SidewalkBins.FindOrAdd(FIntPoint(X,Y)).Add(I);
    }
    // Query the two drawn triangles, including their mitered ends. A
    // projection onto just the inside edge loses the fan at outside bends
    // and returns a phantom floor on the opposite side of tight corners.
    struct FWalkHit {
        int32 Index=INDEX_NONE;
        double T=0.,Across=0.,Z=0.;
    };
    bool SampleWalk(FVector2D XY,double Expected,FWalkHit& Out,double Padding=0.,bool GroundOnly=false)const{
        if(XY.ContainsNaN()||!FMath::IsFinite(Expected))return false;
        const auto* List=SidewalkBins.Find(NRDriveSpace::FNetwork::Cell(XY));
        if(!List)return false;
        double Best=1.e12;
        for(int32 Index:*List){
            if(!Sidewalks.IsValidIndex(Index))continue;
            const auto& W=Sidewalks[Index];
            if(GroundOnly&&W.Bridge)continue;
            const FVector2D PA(W.InA),PB(W.InB),PC(W.OutB),PE(W.OutA);
            const auto Diagonal=PC-PA;
            auto HitTriangle=[&](FVector2D B,double H,bool Inside){
                const auto L=B-PA;
                const double Det=FVector2D::CrossProduct(L,Diagonal);
                if(FMath::Abs(Det)<.1)return;
                const auto AP=XY-PA;
                const double U=FVector2D::CrossProduct(AP,Diagonal)/Det;
                const double V=FVector2D::CrossProduct(L,AP)/Det;
                const double R=1.-U-V,Area=FMath::Abs(Det);
                const double Distance=FMath::Max3(-U*Area/FMath::Max(.1,Diagonal.Size()),
                    -V*Area/FMath::Max(.1,L.Size()),-R*Area/FMath::Max(.1,(PC-B).Size()));
                if(Distance>Padding+.04)return;
                const double Z=W.InA.Z*R+H*U+W.OutB.Z*V;
                const double DZ=FMath::Abs(Expected-Z);
                const double Rank=DZ+FMath::Max(0.,Distance)*20.;
                if((!GroundOnly&&DZ>=165.)||Rank>=Best)return;
                Best=Rank;
                Out={Index,FMath::Clamp(Inside?U+V:V,0.,1.),FMath::Clamp(Inside?V:U+V,0.,1.),Z};
            };
            HitTriangle(PB,W.InB.Z,true);
            HitTriangle(PE,W.OutA.Z,false);
        }
        return Best<1.e11;
    }
    bool WalkAt(FVector2D XY,double Expected,double& Floor,double Padding=0.)const{
        FWalkHit Hit;
        if(!SampleWalk(XY,Expected,Hit,Padding))return false;
        Floor=Hit.Z;
        return true;
    }
    bool MappedWalkBlocked(const FVector& A,const FVector& B,const FVector& C,const FVector& D)const{
        const int32 Steps=FMath::Clamp(FMath::CeilToInt(FVector::Dist2D(A,B)/80.),2,48);
        for(int32 I=0;I<=Steps;++I){
            const double T=FMath::Clamp(double(I)/Steps,.02,.98);
            const FVector Left=FMath::Lerp(A,B,T),Right=FMath::Lerp(D,C,T);
            const int32 N=FMath::Clamp(FMath::CeilToInt(FVector::Dist2D(Left,Right)/85.),2,16);
            for(int32 J=0;J<=N;++J){
                const auto P=FMath::Lerp(Left,Right,double(J)/N);
                double Z=0.;
                if(Driving.InMedian(FVector2D(P),P.Z,9.)||Driving.Occupied(FVector2D(P),P.Z,9.)||WalkAt(FVector2D(P),P.Z,Z,6.))return true;
            }
        }
        return false;
    }
    TArray<FSurfaceConformZone> SurfaceZones;
    TMap<FIntPoint, TArray<int32, TInlineAllocator<6>>> SurfaceZoneCells;
    TArray<FRiverMaskReach> RiverReaches;
    TArray<int32> RiverMaskBuckets[128];
    TArray<FJunctionHub> JunctionHubs;
    TMap<FIntPoint, TArray<int32, TInlineAllocator<4>>> JunctionHubCells;
    double RiverExtentCm = 1.0;
    int32 CarvedVertices = 0;
    int32 RaisedVertices = 0;
    TArray<TWeakObjectPtr<UProceduralMeshComponent>> Meshes;
    TMap<FIntPoint, NRTransportRail::FSourceTile> TramTiles;
    TArray<FPolyline> LoadedTrams;
    TArray<FPolyline> LoadedFootways;
    bool bBuilt = false;
    int32 ChainCount = 0;
    int32 PromotedCount = 0;
    int32 PairedCount = 0;
    int32 AbsorbedBridgeNames = 0;
    int32 BakedTramSegs = 0;
    int32 SuppressedInnerWalls = 0;
    int32 JunctionStations = 0;
    int32 JunctionHubCount = 0;
    int32 WeldedFootbridges = 0;
    int32 FusedTwinCount = 0;
    int32 GapSlabsEmitted = 0;
    int32 SidewalkCuts = 0;
    int32 WetViolations = 0;
    double MaxSlope = 0.0;

    void DestroyMeshes() {
        for (const auto& W : Meshes) {
            if (auto* C = W.Get()) {
                if (AActor* Owner = C->GetOwner()) {
                    Owner->Destroy();
                } else {
                    C->DestroyComponent();
                }
            }
        }
        Meshes.Reset();
    }

    uint32 LayoutRevision=0;
    void Reset() {
        ++LayoutRevision;
        DestroyMeshes();
        OwnedRows.Reset();AwaitingFloors.Reset();
        Bores.clear();
        EndPins.Reset();
        RailCovers.Reset();
        RailCoverCells.Reset();
        Paved=NRStreets::FPavement{};RaisedPaving.Reset();
        TrackPlans.Reset();Railway={};Driving.Clear();Intersections.Reset();IntersectionCells.Reset();Sidewalks.Reset();SidewalkBins.Reset();
        SurfaceZones.Reset();
        SurfaceZoneCells.Reset();
        RiverReaches.Reset();
        for (int32 BI = 0; BI < 128; ++BI) RiverMaskBuckets[BI].Reset();
        JunctionHubs.Reset();
        JunctionHubCells.Reset();
        bBuilt = false;
        ChainCount = 0;
        PromotedCount = 0;
        PairedCount = 0;
        AbsorbedBridgeNames = 0;
        BakedTramSegs = 0;
        SuppressedInnerWalls = 0;
        JunctionStations = 0;
        JunctionHubCount = 0;
        WeldedFootbridges = 0;
        FusedTwinCount = 0;
        GapSlabsEmitted = 0;
        SidewalkCuts = 0;
        WetViolations = 0;
        MaxSlope = 0.0;
    }

    void ResetAll() {
        Reset();
        CarvedVertices = 0;
        RaisedVertices = 0;
        TramTiles.Reset();
        LoadedTrams.Reset();
        LoadedFootways.Reset();
    }

    bool OwnsRow(const FJsonValue* Row) const {
        return Row && OwnedRows.Contains(Row);
    }

    bool FindEndPin(const FVector2D& Pt, bool bFootOnly, double& OutZ) const {
        if (EndPins.IsEmpty()) return false;
        const FIntPoint Base(FMath::FloorToInt(Pt.X / 2500.0), FMath::FloorToInt(Pt.Y / 2500.0));
        double BestD2 = 75.0 * 75.0;
        bool bFound = false;
        for (int32 DY = -1; DY <= 1; ++DY) {
            for (int32 DX = -1; DX <= 1; ++DX) {
                const auto* List = EndPins.Find(FIntPoint(Base.X + DX, Base.Y + DY));
                if (!List) continue;
                for (const auto& Pin : *List) {
                    if (Pin.bFoot != bFootOnly) continue;
                    const double D2 = FVector2D::DistSquared(Pt, Pin.Pos);
                    if (D2 < BestD2) {
                        BestD2 = D2;
                        OutZ = Pin.Z;
                        bFound = true;
                    }
                }
            }
        }
        return bFound;
    }

    void RegisterRailCover(const FVector2D& A, const FVector2D& B, double HalfWidth) {
        const FVector2D D = B - A;
        const double Len = D.Size();
        if (Len < 10.0) return;
        const int32 Id = RailCovers.Add({A, B, D / Len, HalfWidth, Len});
        const int32 CellSize = 3000;
        const int32 X0 = FMath::FloorToInt((FMath::Min(A.X, B.X) - HalfWidth) / CellSize);
        const int32 X1 = FMath::FloorToInt((FMath::Max(A.X, B.X) + HalfWidth) / CellSize);
        const int32 Y0 = FMath::FloorToInt((FMath::Min(A.Y, B.Y) - HalfWidth) / CellSize);
        const int32 Y1 = FMath::FloorToInt((FMath::Max(A.Y, B.Y) + HalfWidth) / CellSize);
        if ((X1 - X0 + 1) * (Y1 - Y0 + 1) > 256) return;
        for (int32 Y = Y0; Y <= Y1; ++Y) {
            for (int32 X = X0; X <= X1; ++X) {
                RailCoverCells.FindOrAdd(FIntPoint(X, Y)).Add(Id);
            }
        }
    }

    bool RailNear(const FVector2D& P,double Radius) const {
        const FIntPoint Key(FMath::FloorToInt32(P.X/3000.),FMath::FloorToInt32(P.Y/3000.));
        for(int32 Y=-1;Y<=1;++Y) for(int32 X=-1;X<=1;++X)
            if (const auto* Ids=RailCoverCells.Find(Key+FIntPoint(X,Y))) for(int32 Id:*Ids) {
                const auto& S=RailCovers[Id];
                const double T=FMath::Clamp((P-S.A)|S.Dir,0.,S.Length);
                if ((S.A+S.Dir*T-P).SizeSquared()<=Radius*Radius) return true;
            }
        return false;
    }

    bool CoversRail(const FVector2D& A,const FVector2D& B,const FVector2D& Dir) const {
        if (RailCovers.IsEmpty()) return false;
        const int32 Count=FMath::Clamp(FMath::CeilToInt32((B-A).Size()/90.),1,80);
        for (int32 K=0;K<Count;++K) {
            const auto P=FMath::Lerp(A,B,(K+.5)/Count);
            const auto* List=RailCoverCells.Find(FIntPoint(FMath::FloorToInt32(P.X/3000.),FMath::FloorToInt32(P.Y/3000.)));
            if (!List) return false;
            bool Found=false;
            for (int32 Id:*List) {
                const auto& S=RailCovers[Id];
                if (FMath::Abs(Dir|S.Dir)<.91) continue;
                const double Along=(P-S.A)|S.Dir;
                if (Along>=-8. && Along<=S.Length+8. &&
                    FMath::Abs(FVector2D::CrossProduct(S.Dir,P-S.A))<=S.HalfWidth) { Found=true; break; }
            }
            if (!Found) return false;
        }
        return true;
    }

    bool SampleDeckSurface(const FVector2D& Pt,const FVector2D&,double Margin,double& OutZ) const {
        double Gap=0.;
        return Paved.Sample(Pt,Margin,OutZ,Gap);
    }

    void SetRiverMask(const TArray<FRiverMaskReach>& InReaches, double InExtentCm) {
        RiverReaches = InReaches;
        RiverExtentCm = FMath::Max(1.0, InExtentCm);
        for (int32 BI = 0; BI < 128; ++BI) RiverMaskBuckets[BI].Reset();
        auto Bucket = [&](double North) {
            return FMath::Clamp(FMath::FloorToInt((RiverExtentCm - North) / (2.0 * RiverExtentCm) * 128.0), 0, 127);
        };
        for (int32 CI = 0; CI < RiverReaches.Num(); ++CI) {
            const auto& C = RiverReaches[CI];
            const int32 B0 = Bucket(C.North + 200.0);
            const int32 B1 = Bucket(C.South - 200.0);
            for (int32 BI = FMath::Min(B0, B1); BI <= FMath::Max(B0, B1); ++BI) {
                RiverMaskBuckets[BI].Add(CI);
            }
        }
    }

    bool IsOverWater(const FVector2D& Pt, double MarginCm = 0.0) const {
        if (RiverReaches.IsEmpty()) return false;
        const int32 BI = FMath::Clamp(FMath::FloorToInt((RiverExtentCm - Pt.X) / (2.0 * RiverExtentCm) * 128.0), 0, 127);
        for (int32 CI : RiverMaskBuckets[BI]) {
            const auto& C = RiverReaches[CI];
            if (Pt.X > C.North + MarginCm || Pt.X < C.South - MarginCm) continue;
            const double V = FMath::Clamp((C.North - Pt.X) / FMath::Max(1.0, C.North - C.South), 0.0, 1.0);
            if (Pt.Y >= FMath::Lerp(C.LeftN, C.LeftS, V) - MarginCm && Pt.Y <= FMath::Lerp(C.RightN, C.RightS, V) + MarginCm) return true;
        }
        return false;
    }

    void RegisterSurfaceZone(const FVector2D& A, const FVector2D& B, double HalfWidth, double ZA, double ZB, bool bOverWater) {
        const FVector2D D = B - A;
        const double Len = D.Size();
        if (Len < 10.0) return;
        const int32 Id = SurfaceZones.Add({A, B, D / Len, HalfWidth, Len, ZA, ZB, bOverWater});
        if (bOverWater) return;
        const double Pad = HalfWidth + 1530.;
        const int32 CellSize = 1200;
        const int32 X0 = FMath::FloorToInt((FMath::Min(A.X, B.X) - Pad) / CellSize);
        const int32 X1 = FMath::FloorToInt((FMath::Max(A.X, B.X) + Pad) / CellSize);
        const int32 Y0 = FMath::FloorToInt((FMath::Min(A.Y, B.Y) - Pad) / CellSize);
        const int32 Y1 = FMath::FloorToInt((FMath::Max(A.Y, B.Y) + Pad) / CellSize);
        if ((X1 - X0 + 1) * (Y1 - Y0 + 1) > 64) return;
        for (int32 Y = Y0; Y <= Y1; ++Y) {
            for (int32 X = X0; X <= X1; ++X) {
                SurfaceZoneCells.FindOrAdd(FIntPoint(X, Y)).Add(Id);
            }
        }
    }

    // Use the same triangles as the lane surface first. Beyond the edge use a
    // finite strip with a longitudinal falloff, so a distant uphill station can
    // never pull down an entire cross section. Every zone is already indexed
    // with its full shoulder and feather; reading neighbouring bins duplicates it.
    bool SampleSurfaceConform(const FVector2D& Pt,double CurrentZ,double DropCm,double FeatherCm,
                              double& OutZ,bool bSkipWater=true,double ExtraPadCm=120.) const {
        const auto* List=SurfaceZoneCells.Find(FIntPoint(FMath::FloorToInt32(Pt.X/1200.),FMath::FloorToInt32(Pt.Y/1200.)));
        if (!List || (bSkipWater && IsOverWater(Pt))) return false;
        double Sum=0.,Weights=0.,Influence=0.;
        double Surface=0., Gap=0.;
        if (Paved.Sample(Pt,0.,Surface,Gap,true)) {OutZ=Surface-DropCm;return true;}
        FWalkHit Walk;
        if(SampleWalk(Pt,CurrentZ,Walk,0.,true)&&Walk.Z<CurrentZ+205.){
            OutZ=Walk.Z-DropCm-5.;return true;
        }
        for (int32 Id:*List) {
            const auto& S=SurfaceZones[Id];
            if (S.bOverWater) continue;
            const auto D=Pt-S.A;
            const double U=D|S.Dir;
            const double T=FMath::Clamp(U/S.Length,0.,1.);
            const double End=FMath::Abs(U-T*S.Length);
            const double Across=FMath::Abs(FVector2D::CrossProduct(S.Dir,D));
            const double Lateral=FMath::Max(0.,Across-S.HalfWidth);
            if (End>FeatherCm+ExtraPadCm || Lateral>FeatherCm+ExtraPadCm) continue;
            const double Range=FMath::Sqrt(Lateral*Lateral+End*End);
            const double Distance=FMath::Max(0.,Range-ExtraPadCm);
            if (Distance>=FeatherCm) continue;
            const double Z=FMath::Lerp(S.ZA,S.ZB,T)-DropCm;
            const double F=Distance/FeatherCm;
            const double Falloff=1.-F*F*(3.-2.*F);
            const double W=Falloff/(1.+FMath::Square(End/62.)+FMath::Square(Lateral/200.));
            Sum+=W*Z; Weights+=W;
            Influence=FMath::Max(Influence,Falloff);

        }
        if (Weights<=1.e-8) return false;
        OutZ=FMath::Lerp(CurrentZ,Sum/Weights,Influence);
        return true;
    }

    bool TileHasSurfaceZones(const FVector2D& Center, double HalfSpan) const {
        if (SurfaceZones.IsEmpty()) return false;
        const FBox2D Box(Center - FVector2D(HalfSpan + 450.0, HalfSpan + 450.0), Center + FVector2D(HalfSpan + 450.0, HalfSpan + 450.0));
        for (const auto& S : SurfaceZones) {
            if (S.bOverWater) continue;
            FBox2D SegBox(ForceInit);
            SegBox += S.A;
            SegBox += S.B;
            if (Box.Intersect(SegBox.ExpandBy(S.HalfWidth + 450.0))) return true;
        }
        return false;
    }

    void RegisterJunctionHub(const FJunctionHub& Hub) {
        const int32 Id = JunctionHubs.Add(Hub);
        const int32 CellSize = 3200;
        const double Pad = Hub.Radius + 600.0;
        const int32 X0 = FMath::FloorToInt((Hub.Center.X - Pad) / CellSize);
        const int32 X1 = FMath::FloorToInt((Hub.Center.X + Pad) / CellSize);
        const int32 Y0 = FMath::FloorToInt((Hub.Center.Y - Pad) / CellSize);
        const int32 Y1 = FMath::FloorToInt((Hub.Center.Y + Pad) / CellSize);
        if ((X1 - X0 + 1) * (Y1 - Y0 + 1) > 64) return;
        for (int32 Y = Y0; Y <= Y1; ++Y) {
            for (int32 X = X0; X <= X1; ++X) {
                JunctionHubCells.FindOrAdd(FIntPoint(X, Y)).Add(Id);
            }
        }
    }

    bool SampleJunctionHub(const FVector2D& Pt, FJunctionHub& OutHub, double ExtraPad = 0.0) const {
        if (JunctionHubs.IsEmpty()) return false;
        const int32 CellSize = 3200;
        const FIntPoint Base(FMath::FloorToInt(Pt.X / CellSize), FMath::FloorToInt(Pt.Y / CellSize));
        double BestScore = 1.0e18;
        bool bFound = false;
        for (int32 DY = -1; DY <= 1; ++DY) {
            for (int32 DX = -1; DX <= 1; ++DX) {
                const auto* List = JunctionHubCells.Find(FIntPoint(Base.X + DX, Base.Y + DY));
                if (!List) continue;
                for (int32 Id : *List) {
                    const auto& H = JunctionHubs[Id];
                    const double D = FVector2D::Distance(Pt, H.Center);
                    if (D <= H.Radius + ExtraPad && D < BestScore) {
                        BestScore = D;
                        OutHub = H;
                        bFound = true;
                    }
                }
            }
        }
        return bFound;
    }

    void AddPin(const FVector2D& Pt, double Z, bool bFoot) {
        const FIntPoint Key(FMath::FloorToInt(Pt.X / 2500.0), FMath::FloorToInt(Pt.Y / 2500.0));
        EndPins.FindOrAdd(Key).Add({Pt, Z, bFoot});
    }
};

} // namespace NRCorridorGraph
