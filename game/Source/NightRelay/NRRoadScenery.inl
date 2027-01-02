// Draw-only streetscape. All routes, published levels and intersection breaks
// are source geometry. Width, finish, planting and lighting are art direction.
// Keep this local to the player so a large road window never creates an actor
// per object. The live mesh remains visible until the next batch is complete.
namespace NRStreets {
using NRRoadRuntime::FSpan;
using NRRoadRuntime::Panel;
using NRRoadRuntime::Beam;
using NRRoadRuntime::Up;
constexpr double Range=24400.,Scope=Range+4000.,Cell=3200.;
inline FIntPoint CellOf(FVector2D V){
    return {FMath::FloorToInt32(V.X/Cell),FMath::FloorToInt32(V.Y/Cell)};
}
inline double TAlong(FVector2D P,FVector2D A,FVector2D B){
    return FMath::Clamp(FVector2D::DotProduct(P-A,B-A)/FMath::Max(.01,(B-A).SizeSquared()),0.,1.);
}
inline double Distance(FVector2D P,FVector2D A,FVector2D B){
    return (P-FMath::Lerp(A,B,TAlong(P,A,B))).Size();
}

template<typename Fn> inline void Cells(FVector2D A,FVector2D B,double Margin,Fn&& Visit){
    const FIntPoint L=CellOf({FMath::Min(A.X,B.X)-Margin,FMath::Min(A.Y,B.Y)-Margin});
    const FIntPoint H=CellOf({FMath::Max(A.X,B.X)+Margin,FMath::Max(A.Y,B.Y)+Margin});
    for(int32 X=L.X;X<=H.X;++X)for(int32 Y=L.Y;Y<=H.Y;++Y)Visit(FIntPoint(X,Y));
}
const FLinearColor Slab(.214f,.209f,.194f,1.0f),Granite(.278f,.271f,.253f),
    Reveal(.078f,.075f,.071f),Alloy(.205f,.224f,.239f,.8f),Powder(.047f,.060f,.066f,.8f),
    Reflector(.75f,.525f,.172f,.8f),Seal(.038f,.042f,.046f);
inline void Post(FNRMeshData& D,FVector P,double Radius,double Height,double Taper,FLinearColor Tint,int32 Sides=8){
    // Shared edge normals on the trimmed steel tubes.
    const int32 K=D.V.Num();
    for(int32 I=0;I<=Sides;++I){
        const double A=2.*UE_DOUBLE_PI*I/Sides;
        const FVector N(FMath::Cos(A),FMath::Sin(A),0.),T(-N.Y,N.X,0.);
        D.Vertex(P+N*Radius,N,{Radius*A*.01,0.},Tint,T);
        D.Vertex(P+N*(Radius*Taper)+Up*Height,N,{Radius*A*.01,Height*.01},Tint,T);
        if(I){const int32 B=K+(I-1)*2;D.I.Append({B,B+1,B+2,B+2,B+1,B+3});}
    }
    for(int32 I=2;I<Sides;++I)D.I.Append({K+1,K+I*2+1,K+I*2-1});
}
#include "NRStreetBoundary.inl"
inline void Bollard(FNRMeshData& D,const FVector& P){
    Post(D,P,11.5,5.,.92,Alloy);
    Post(D,P+Up*5.,7.8,51.,.91,Powder);
    Post(D,P+Up*56.,7.3,6.,1.,Reflector);
    Post(D,P+Up*62.,7.3,8.,.83,Powder);
    Post(D,P+Up*70.,6.3,2.,.88,Alloy);
}
inline void Light(FNRMeshData& D,FNRMeshData& Glow,FVector P,FVector Out,bool Express){
    const FVector S=FVector::CrossProduct(Up,Out);
    const double H=Express?812.:567.;
    Post(D,P,12.,38.,.87,Powder);
    Post(D,P+Up*38.,8.,H-38.,.52,Alloy);
    Post(D,P+Up*(H-28.),5.6,25.,1.,Powder);
    const auto Pole=P+Up*(H-10.);
    const FVector Head=Pole-Out*(Express?152.:93.)+Up*18.;
    Beam(D,Head,Pole,S*3.6,6.,Alloy,true);
    Beam(D,Head-Out*40.,Head+Out*21.,S*13.,8.,Powder,true);
    Beam(D,Head-Out*34.-Up*3.,Head+Out*14.-Up*3.,S*10.,3.,Alloy,true);
    const auto Base=Head-Out*10.-Up*3.35;
    const int32 K=Glow.V.Num();
    for(int32 J=0;J<4;++J){
        const double X=(J==1||J==2)?1.:0.,Y=J>=2?1.:0.;
        Glow.Vertex(Base+Out*((X-.5)*41.)+S*((Y-.5)*16.),-Up,{X,Y},
            Express?FLinearColor(.77f,.882f,1.f):FLinearColor(1.f,.78f,.505f),Out);
        Glow.Aux.Add({513.,0.});
    }
    Glow.I.Append({K,K+1,K+2,K,K+2,K+3});
}
inline void SoundScreen(FNRMeshData& D,FVector A,FVector B,FVector Out,int32 Side,double Top){
    // Horizontal, profiled acoustic cassettes mounted outside the crash rail.
    const auto P=A+Out*9.,Q=B+Out*9.;
    const double Base=62.;
    const auto Skin=FLinearColor(.237f,.257f,.265f,.8f);
    Panel(D,P+Up*Base,Q+Up*Base,Q+Up*Top,P+Up*Top,Skin,Side<0);
    Panel(D,P+Up*Base+Out*7.,Q+Up*Base+Out*7.,Q+Up*Top+Out*7.,P+Up*Top+Out*7.,Alloy,Side>0);
    for(double H=Base+16.;H<Top-3.;H+=16.){
        const auto Ridge=Up*H-Out*1.7;
        Panel(D,P+Ridge,Q+Ridge,Q+Ridge+Up*1.8,P+Ridge+Up*1.8,Powder,Side<0);
    }
    const FVector Right=Out*double(Side);
    Beam(D,P+Up*Top+Out*3.,Q+Up*Top+Out*3.,Right*6.,4.,Alloy);
    const int32 Sections=FMath::Max(1,FMath::CeilToInt(FVector::Dist2D(A,B)/336.));
    const auto T=(B-A).GetSafeNormal2D();
    for(int32 I=0;I<Sections;++I){
        const auto Foot=FMath::Lerp(P,Q,double(I)/Sections)+Up*Base+Out*3.5;
        Beam(D,Foot-T*4.,Foot+T*4.,Right*8.,Top-Base,Alloy,true);
    }
}
inline void Paving(FNRMeshData& D,FVector A,FVector B,FVector C,FVector E,int32 Side,double U0,double U1,double W,bool Guided){
    NRRoadRuntime::WalkFinish(D,A,B,C,E,Side,U0,U1,W,Guided);
}
inline void Drain(FNRMeshData& D,FVector P,const FVector& T,const FVector& S){
    const FVector A=P-T*28.,B=P+T*28.;
    Panel(D,A-S*8.,B-S*8.,B+S*8.,A+S*8.,Seal);
    for(int32 I=0;I<9;++I){
        const auto I0=A+T*(1.+6.6*I)+Up*.37;
        Panel(D,I0-S*8.,I0+T*2.-S*8.,I0+T*2.+S*8.,I0+S*8.,Alloy);
    }
}
} // namespace NRStreets

#include "NRStreetFlow.inl"

struct ANRGameMode::FStreetScenery {
    NRStreetFlow::FState Flow;
    TArray<NRStreetFlow::FNotice> CommittedNotices;
    double LayoutStarted=0.;
    uint32 NoticeRevision=0,LayoutRevision=0,ClaimRevision=0,PendingSignature=0;
    TArray<FVector> CommittedOpenings,WarningPads,CommittedPads;
    using FSpan=NRRoadRuntime::FSpan;
    struct FIndex {
        TWeakPtr<FJsonValue> First,Last;
        int32 Count=0,Next=0;
        TMap<FIntPoint,TArray<int32>> Cells;
    };
    struct FJob {
        FSpan Road;
        int32 Section=0,Row=0;
        double Distance=0.;
    };
    enum class EObstacle : uint8 { Building,Way,Deck,Tree,Fixture,Walk,Curb,Private,Traffic,Green,Water,Crossing,Track };
    struct FObstacle {
        FVector2D A,B;
        double Radius;
        EObstacle Kind;
        int32 Section,Row;
        bool Parking=false,Express=false,Tram=false,bLowDeck=false;
    };
    struct FExposure {bool Blocked=false,Walk=false,Curb=false,Fixture=false,Above=false,Tree=false,LowBridge=false;};
    TMap<int32,FIndex> Catalog;
    TArray<FJob> Jobs;
    TArray<FObstacle> Shapes;
    TMap<FIntPoint,TArray<int32>> Spatial;
    // Keep a complete snapshot during the time-sliced rebuild. The fixture
    // renderer must never test a partially indexed junction.
    NRStreets::FPavement Pavement,PendingPavement;
    TWeakObjectPtr<UProceduralMeshComponent> RailLive;
    FNRMeshData PendingRail;
    TSet<FString> PendingEmbeddedIds;
    bool bHasPendingRail=false;
    TArray<TWeakObjectPtr<UProceduralMeshComponent>> Sources;
    TArray<FObstacle> Sites;
    TMap<FIntPoint,TArray<int32>> SiteCells;
    FVector2D SiteOrigin=FVector2D::ZeroVector;
    uint32 Published=0;
    TArray<TArray<FVector2D>> Parcels,PublishedParcels;
    struct FLotWork{int32 Row;double Dist;};
    TArray<FLotWork> Surfaces;
    struct FPlotSource{FVector2D Center,Out;double Half=0.,Distance=0.;};
    TArray<FPlotSource> PlotSources;
    struct FForecourt {
        FVector2D Center,Out;
        double Left=0.,Right=0.,Back=0.,Face=0.,Lane=0.,Drive=0.,Opening=0.;
        bool Parallel=false,Shop=false;
        int32 FirstParcel=0,EndParcel=0;
    };
    TArray<FForecourt> Forecourts;
    int32 WalkColumn=0,CourtIndex=0;
    TArray<TPair<FVector2D,FVector2D>> ShopPaths;
    TArray<FRoadFixtureRow> PlotRows;
    TArray<FVector2D> MappedBays;
    TArray<FNRParkedFleet::FBay> AvailableBays;
    TArray<FNRPaintedBay> PaintCandidates,DisplayBays;
    TArray<TPair<FVector2D,FVector2D>> ReserveAisles;
    TArray<TPair<FVector2D,FVector2D>> DrivewayBreaks;
    struct FGateway{FVector2D A,B;double Half;};
    TArray<FGateway> Gateways;
    int32 ApproximateBays=0;
    TArray<NROpenings::FBay> Doors;
    struct FPlotEdge{FVector2D A,B,N;int32 Plot;};
    TArray<FPlotEdge> Edges;
    TMap<FIntPoint,TArray<int32>> EdgeCells;
    FNRMeshData Yard,Finishes,WirePanels;
    int32 BoundaryPart=0;
    TArray<int32> Rivers,Dams;
    FNRMeshData DamBody;
    int32 DamCursor=0,DamPiece=0;
    double DamCrest=0.;
    FNRMeshData Stream,Divider;
    TArray<FIntPoint> HouseRows;
    TArray<TSharedPtr<FJsonValue>> Trees;
    TArray<FIntPoint> TreeKeys;
    TArray<FVector> Placed;
    TWeakObjectPtr<UProceduralMeshComponent> Live,Staging;
    TFuture<TArray<FProcMeshSection>> Packing;
    TArray<FProcMeshSection> Layers;
    int32 LayerCursor=0;
    FNRMeshData Mesh,Light,SolidTrunks,Promenade,Furniture,Footways,Skirts;
    FNRPlanting Plants;
    TArray<int32> WalkJobs;
    TArray<FVector> KerbOpenings;
    FVector2D Origin=FVector2D::ZeroVector;
    int32 Phase=0,Cursor=0,Piece=0;
    uint32 Signature=0, FixturePage=0;
    double Refresh=0.,PublishedAt=-1.e9;
    void Add(FVector2D A,FVector2D B,double Radius,EObstacle Kind,int32 Section=-1,int32 Row=-1,bool Parking=false,bool Express=false,bool Tram=false,bool bLowDeck=false){
        if(NRStreets::Distance(Origin,A,B)>NRStreets::Scope+Radius&&Kind!=EObstacle::Building&&Section!=-2)return;
        const int32 Id=Shapes.Add(FObstacle{A,B,Radius,Kind,Section,Row,Parking,Express,Tram,bLowDeck});
        NRStreets::Cells(A,B,Radius+320.,[&](FIntPoint K){
            if((FVector2D(K.X,K.Y)*NRStreets::Cell-Origin).SizeSquared()<=FMath::Square(NRStreets::Scope+2.*NRStreets::Cell))
                Spatial.FindOrAdd(K).Add(Id);
        });
    }
    bool ContainsParcel(const FObstacle& O,FVector2D P,double Margin)const{
        if(!Parcels.IsValidIndex(O.Row)||!FBox2D(O.A,O.B).ExpandBy(Margin).IsInsideOrOn(P))return false;
        const auto& Ring=Parcels[O.Row];bool Inside=false;
        for(int32 I=1;I<Ring.Num();++I){
            const auto A=Ring[I-1],B=Ring[I];
            if(NRStreets::Distance(P,A,B)<=Margin)return true;
            if((A.Y>P.Y)!=(B.Y>P.Y)&&P.X<A.X+(B.X-A.X)*(P.Y-A.Y)/(B.Y-A.Y))Inside=!Inside;
        }
        return Inside;
    }
    bool InBuilding(const FObstacle& O,FVector2D P,double Margin)const{
        if(O.Kind!=EObstacle::Building)return false;
        if(O.Section==-3)return ContainsParcel(O,P,Margin);
        return FBox2D(O.A,O.B).ExpandBy(Margin).IsInsideOrOn(P);
    }
    FExposure Sample(const FJob& Job,FVector2D P,double Radius)const{
        FExposure X;
        const auto* List=Spatial.Find(NRStreets::CellOf(P));
        if(!List)return X;
        for(const int32 I:*List){
            const auto& O=Shapes[I];
            if(O.Section==Job.Section&&O.Row==Job.Row)continue;
            if(O.Kind==EObstacle::Building){
                if(InBuilding(O,P,Radius)){X.Blocked=true;break;}
                continue;
            }
            if(O.Section==-2){
                if(O.Kind==EObstacle::Private&&ContainsParcel(O,P,Radius)){X.Blocked=true;return X;}
                continue;
            }
            const double D=NRStreets::Distance(P,O.A,O.B);
            if(D>=Radius+O.Radius)continue;
            switch(O.Kind){
            case EObstacle::Private:case EObstacle::Water:X.Blocked=true;return X;
            case EObstacle::Walk:X.Walk=true;break;
            case EObstacle::Tree:X.Tree=true;break;
            case EObstacle::Track:if(O.Tram){X.Blocked=true;return X;}X.Fixture=true;break;
            case EObstacle::Crossing:case EObstacle::Fixture:X.Fixture=true;break;
            case EObstacle::Curb:X.Curb=true;break;
            case EObstacle::Deck:X.Above=true;if(O.bLowDeck&&D<O.Radius+Radius*.62)X.LowBridge=true;break;
            case EObstacle::Way:
                // The adjoining piece of this road may also be close to a shared end.
                if(D<O.Radius+Radius*.62){X.Blocked=true;return X;}break;
            default:break;
            }
        }
        return X;
    }
    bool ClearSite(FVector P,double Separation)const{
        for(const auto& Other:Placed)if(FMath::Abs(P.Z-Other.Z)<330.&&FVector::DistSquared2D(P,Other)<Separation*Separation)return false;
        return true;
    }
};


void ANRGameMode::PublishEmbeddedStreetRail(bool bDeferred){
    if(!StreetScenery.IsValid()||!SurfaceMaterial)return;
    auto& Street=*StreetScenery;
    const auto& Asphalt=Street.Pavement;
    FNRMeshData Rail;
    TSet<FString> EmbeddedIds;
    const FVector Up(0.,0.,1.);
    int32 Count=0;
    for (const auto& Row:RoadFixtureRows) {
        if(CorridorGraph.TrackPlans.Contains(Row.Id))continue;
        if ((Row.Kind!=NRRoadFixture::Kind::TramFlush && !Row.bStreetRail) ||
            Row.bRailSegregated || Row.Grade || Row.Shape.Num()<2) continue;
        bool Complete=true;
        for (int32 J=1;J<Row.Shape.Num();++J) {
            FVector A,B;
            if (!LocalPosition(Row.Shape[J-1],A) || !LocalPosition(Row.Shape[J],B) ||
                FVector2D::DistSquared(FVector2D((A+B)*.5),Street.SiteOrigin)>FMath::Square(NRStreets::Scope-300.)) {
                Complete=false; break;
            }
            const FVector2D P(A),Q(B),Dir=(Q-P).GetSafeNormal();
            if (CorridorGraph.CoversRail(P,Q,Dir)) continue;
            const double L=(Q-P).Size();
            if (L<3. || L>3200. || Count>=2400) { Complete=false; break; }
            const FVector2D Right(-Dir.Y,Dir.X);
            const auto Joint=[&](FVector2D V){return (V|Right)>.82?V:Right;};
            NRTransportRail::FAxis Axis{P,Q,Dir,Joint(Row.RailA),Joint(Row.RailB),L,
                FMath::Clamp(double(Row.GaugeM)*50.,30.,90.),true,Row.bWire,false};
            if (!NRCorridorBuild::EmbeddedTrack(Asphalt,Rail,Axis,Row.WireHeight>0.?Row.WireHeight*100.:525.)) {
                Complete=false; break;
            }
            ++Count;
        }
        if (Complete) EmbeddedIds.Add(Row.Id);
    }

    if(bDeferred){
        Street.PendingRail=MoveTemp(Rail);
        Street.PendingEmbeddedIds=MoveTemp(EmbeddedIds);
        Street.bHasPendingRail=true;
        return;
    }
    if(Rail.I.IsEmpty())return;
    if(auto* Mesh=MakeMesh(GetWorld())){
        Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);Mesh->SetCastShadow(false);
        Mesh->SetCanEverAffectNavigation(false);
        Rail.Section(Mesh,0,false);Mesh->SetMaterial(0,SurfaceMaterial);
        if(auto* Previous=Street.RailLive.Get())if(auto* PreviousActor=Previous->GetOwner())PreviousActor->Destroy();
        Street.RailLive=Mesh;RoadEmbeddedRailIds=MoveTemp(EmbeddedIds);
        UE_LOG(LogTemp,Display,TEXT("NightRelay embedded tram pavement publication | late spans %d"),Count);
    }
}
void ANRGameMode::ClearStreetScenery(){
    if(StreetScenery.IsValid()){
        if(auto* M=StreetScenery->Staging.Get())if(auto* A=M->GetOwner())A->Destroy();
        if(auto* M=StreetScenery->Live.Get())if(auto* A=M->GetOwner())A->Destroy();
        if(auto* RailPart=StreetScenery->RailLive.Get())if(auto* A=RailPart->GetOwner())A->Destroy();
        StreetScenery.Reset();RoadEmbeddedRailIds.Reset();
    }
}
void ANRGameMode::RegisterStreetWalk(const FVector& A,const FVector& B,double Half){
    if(StreetWalkEpoch!=RegionEpoch){StreetWalkCells.Reset();StreetWalkEpoch=RegionEpoch;StreetWalkRevision=0;}
    const FStreetWalk Walk{FVector2D(A),FVector2D(B),Half};
    StreetWalkCells.FindOrAdd(NRStreets::CellOf((Walk.A+Walk.B)*.5)).Add(Walk);
    ++StreetWalkRevision;
}

void ANRGameMode::TickStreetScenery(const FVector& Focus){
    using FActiveStreets=FStreetScenery;
    using EStop=FActiveStreets::EObstacle;
    using namespace NRStreets;
    if(!HasTerrain()||TileWidth<1||bEarthPreview||bTunnelLocalGeo||bObservedFullScene||!SurfaceMaterial){
        if(ParkedFleet)ParkedFleet->Clear();
        ClearStreetScenery();return;
    }
    const double Now=FPlatformTime::Seconds();
    if(!StreetScenery.IsValid())StreetScenery=MakeShared<FActiveStreets>();
    auto& S=*StreetScenery;
    if(!ParkedFleet)ParkedFleet=MakeShared<FNRParkedFleet>();
    if(auto* Controller=GetWorld()->GetFirstPlayerController())ParkedFleet->Tick(GetWorld(),Controller->GetPawn(),Now);
    const bool NewLayout=S.LayoutRevision!=CorridorGraph.LayoutRevision;
    const bool NewClaims=S.ClaimRevision!=PaintReferenceSerial&&!bPaintPagePending;
    if(S.FixturePage!=RoadFixturePageSerial||NewLayout||NewClaims){
        // Never resume a walk or junction cursor against the next graph. A
        // changed street can occupy the very same numeric slot. Snapshot
        // crossing reservations only after the incoming page is complete.
        if(auto* Old=S.Staging.Get())if(auto* A=Old->GetOwner())A->Destroy();
        S.Staging.Reset();S.Layers.Reset();S.Packing=TFuture<TArray<FProcMeshSection>>();S.LayerCursor=0;
        S.LayoutRevision=CorridorGraph.LayoutRevision;
        if(!bPaintPagePending)S.ClaimRevision=PaintReferenceSerial;
        S.bHasPendingRail=false;S.PendingEmbeddedIds.Reset();S.PendingRail=FNRMeshData{};
        // River indices and obstacle cursors point into the previous page.
        // Leave the published actor visible and discard only its unfinished successor.
        S.FixturePage=RoadFixturePageSerial;S.Phase=S.Cursor=S.Piece=0;
        S.Rivers.Reset();S.Refresh=0.;S.PublishedAt=-1.e9;
    }
    if(S.Phase==70){PublishStreetLayers(Focus,Now);return;}
    if(S.Phase==0&&Now<S.Refresh)return;
    const FVector2D Here(Focus);
    if(S.Phase&&FVector2D::DistSquared(Here,S.Origin)>FMath::Square(14000.))S.Phase=0;
    if(!S.Phase)S.Refresh=Now+.22;
    const double Limit=Now+(ContextFrameMs>27. ? .00036 : .00068);
    const double Bound=RegionSize*50./TileWidth+Scope;
    // Only re-run StreetScenery when actual road/terrain/walk/fixture topology changes.
    // Do NOT tear down and rebuild sidewalks & tram rails whenever a building door, photo or context arrives.
    uint32 Signature=HashCombineFast(GetTypeHash(StreetWalkRevision/96),GetTypeHash(RoadFixtureStamp.GetTicks()));
    Signature=HashCombineFast(Signature,GetTypeHash(RoadFixtureRows.Num()));
    Signature=HashCombineFast(Signature,RoadFixturePageSerial);
    Signature=HashCombineFast(Signature,S.ClaimRevision);
    Signature=HashCombineFast(Signature,S.LayoutRevision);
    Signature=HashCombineFast(Signature,GetTypeHash(MapStructureSerial));
    Signature=HashCombineFast(Signature,GetTypeHash(GroundMeshRevision));
    Signature=HashCombineFast(Signature,GetTypeHash(PavingGeneration));
    TArray<int32,TInlineAllocator<9>> Sections;
    if(S.Phase<=1){
        for(const auto& Pair:ObjectTiles){
            const auto Delta=TileCenter(Pair.Key)-Here;
            if(!Pair.Value.HasStagedRoads()||Pair.Value.RoadsInUse().IsEmpty()||!TerrainTiles.Contains(Pair.Key)||
                FarTerrain.Contains(Pair.Key)||FMath::Max(FMath::Abs(Delta.X),FMath::Abs(Delta.Y))>Bound)continue;
            Sections.Add(Pair.Key);
            const auto& Tile=Pair.Value;
            Signature=HashCombineFast(Signature,GetTypeHash(Pair.Key));
            Signature=HashCombineFast(Signature,GetTypeHash(Tile.RoadsInUse().Num()));
            // Ignore Tile.Buildings.Num() and intermediate batch counts so building streaming never thrashes sidewalks/rails.
            Signature=HashCombineFast(Signature,PointerHash(Tile.RoadsInUse()[0].Get()));
        }
        if(!S.Phase&&S.Signature==Signature&&FVector2D::DistSquared(Here,S.Origin)<FMath::Square(5000.))return;
        if(!S.Phase&&S.Signature!=Signature&&FVector2D::DistSquared(Here,S.Origin)<FMath::Square(5000.)&&Now<S.PublishedAt+5.5)return;
        if(!S.Phase){
            S.Phase=1;S.Origin=Here;S.Cursor=S.Piece=0;S.LayoutStarted=Now;
            S.Doors.Reset();S.Surfaces.Reset();S.Yard=FNRMeshData{};S.Finishes=FNRMeshData{};S.WirePanels=FNRMeshData{};S.BoundaryPart=0;
            if(CityStudio.IsValid())for(const auto& Wall:CityStudio->Openings.Walls)
                for(const auto& Door:Wall.Value.Bays)if(Door.Key.IsValid())S.Doors.Add(Door.Value);
            S.Forecourts.Reset();S.ShopPaths.Reset();S.WalkColumn=S.CourtIndex=0;
            S.PlotSources.Reset();S.PlotRows.Reset();S.DrivewayBreaks.Reset();S.Gateways.Reset();S.MappedBays.Reset();S.ApproximateBays=0;
            S.AvailableBays.Reset();S.PaintCandidates.Reset();S.ReserveAisles.Reset();
            for(const auto& Access:MappedParkingVisits()){
                FVector A,B;
                for(int32 N=1;N<Access.Path.Num();++N){
                    if(LocalPosition(Access.Path[N-1],A)&&LocalPosition(Access.Path[N],B)&&
                       Distance(Here,FVector2D(A),FVector2D(B))<Scope+2600.)
                        S.ReserveAisles.Emplace(FVector2D(A),FVector2D(B));
                }
            }
            if(CityStudio)for(const auto& Wall:CityStudio->Openings.Walls)for(const auto& Door:Wall.Value.Bays){
                const auto& Bay=Door.Value;
                if(!Door.Key.IsValid()||!Door.Key->ActorHasTag(TEXT("NRRetailForecourt"))||Bay.Half<332.)continue;
                const double D=(FVector2D(Bay.Center)-Here).Size();
                if(D<16400.)S.PlotSources.Add({FVector2D(Bay.Center),FVector2D(Bay.Out),Bay.Half,D});
            }
            for(const auto& Site:Facilities){
                if(Site.Role!=TEXT("parking")||Site.Category.Contains(TEXT("garage"))||
                   Site.Name.Contains(TEXT("地下"))||Site.Name.Contains(TEXT("立体"))||Site.Name.Contains(TEXT("garage")))continue;
                FVector At;if(!LocalPosition(Site.Geo,At))continue;
                const double D=(FVector2D(At)-Here).Size();
                if(D<18100.)S.PlotSources.Add({FVector2D(At),FVector2D::ZeroVector,0.,D});
            }
            S.PlotSources.Sort([](const auto& A,const auto& B){
                return (A.Half==0.)!=(B.Half==0.)?A.Half==0.:A.Distance<B.Distance;
            });
            S.Edges.Reset();S.EdgeCells.Reset();
            S.DamCursor=S.DamPiece=0;S.Dams.Reset();S.DamBody=FNRMeshData{};
            S.Parcels.Reset();S.Rivers.Reset();S.Stream=FNRMeshData{};S.Divider=FNRMeshData{};
            S.Jobs.Reset();S.Placed.Reset();S.Shapes.Reset();S.HouseRows.Reset();S.Spatial.Reset();
            S.Flow.Reset();S.Plants.Items.Reset();S.Promenade=FNRMeshData{};S.WalkJobs.Reset();S.KerbOpenings.Reset();S.WarningPads.Reset();
            S.Trees.Reset();S.TreeKeys.Reset();S.Mesh=FNRMeshData{};S.Footways=FNRMeshData{};S.Skirts=FNRMeshData{};S.Light=FNRMeshData{};S.SolidTrunks=FNRMeshData{};S.Furniture=FNRMeshData{};
        }
        // Only index centre-line positions once. Read the complete road record
        // when it is inside the player's active halo, after it is published.
        for(const int32 Section:Sections){
            const auto& Rows=ObjectTiles.FindChecked(Section).RoadsInUse();
            auto& Idx=S.Catalog.FindOrAdd(Section);
            if(Idx.Count!=Rows.Num()||Idx.First.Pin()!=Rows[0]||Idx.Last.Pin()!=Rows.Last()){
                Idx=FActiveStreets::FIndex{};Idx.Count=Rows.Num();Idx.First=Rows[0];Idx.Last=Rows.Last();
            }
            while(Idx.Next<Rows.Num()){
                if((Idx.Next&31)==0&&FPlatformTime::Seconds()>Limit)return;
                const int32 J=Idx.Next++;const auto& Source=Rows[J];
                const TSharedPtr<FJsonObject>* O=nullptr;
                if(!Source.IsValid()||!Source->TryGetObject(O)||!O||!O->IsValid())continue;
                const auto* A=(*O)->Values.Find(TEXT("a"));const auto* B=(*O)->Values.Find(TEXT("b"));
                FVector2D P,Q;
                if(!A||!B||!Point(*A,P)||!Point(*B,Q))continue;
                const int32 N=FMath::Clamp(FMath::CeilToInt((Q-P).Size()/Cell),1,180);
                FIntPoint Previous(INDEX_NONE,INDEX_NONE);
                for(int32 I=0;I<=N;++I){
                    const auto Key=CellOf(FMath::Lerp(P,Q,double(I)/N));
                    if(I==0||Previous!=Key)Idx.Cells.FindOrAdd(Key).Add(J);
                    Previous=Key;
                }
            }
        }
        S.PendingSignature=Signature;
        for(int32 Section:Sections){
            const auto& Tile=ObjectTiles.FindChecked(Section);
            const auto& Idx=S.Catalog.FindChecked(Section);
            TSet<int32> Seen;
            Cells(S.Origin,S.Origin,Scope+Cell,[&](FIntPoint Key){
                if(const auto* Found=Idx.Cells.Find(Key))for(const int32 Row:*Found){
                    if(Seen.Contains(Row))continue;Seen.Add(Row);
                    S.Jobs.Add(FActiveStreets::FJob{FSpan{},Section,Row,0.});
                }
            });
            const auto L=FIntPoint(FMath::FloorToInt((S.Origin.X-Scope)/8000.)-1,FMath::FloorToInt((S.Origin.Y-Scope)/8000.)-1);
            const auto H=FIntPoint(FMath::FloorToInt((S.Origin.X+Scope)/8000.)+1,FMath::FloorToInt((S.Origin.Y+Scope)/8000.)+1);
            for(int32 Y=L.Y;Y<=H.Y;++Y)for(int32 X=L.X;X<=H.X;++X){
                if(const auto* Rows=Tile.NearBuildingCells.Find(FIntPoint(X,Y)))for(const auto& B:*Rows){
                    if((FVector2D(B.Anchor)-S.Origin).SizeSquared()<FMath::Square(Scope+7000.))S.HouseRows.Add(FIntPoint(Section,B.Index));
                }
            }
            const auto ReserveCut=[&](const NRRoadTrench::Cut& Cut){
                if(!Cut.daylight)return;
                const FVector2D A(Cut.left,Cut.top),B(Cut.right,Cut.bottom);
                if(A.X>S.Origin.X+Scope||A.Y>S.Origin.Y+Scope||B.X<S.Origin.X-Scope||B.Y<S.Origin.Y-Scope)return;
                S.Add(A,B,0.,EStop::Building);
            };
            for(const auto& Cut:Tile.RampCuts)ReserveCut(Cut);
            if(const auto* Open=BoreCuts.Find(Section))for(const auto& Cut:*Open)ReserveCut(Cut);
        }
        S.Phase=2;S.Cursor=0;
    }
    if(S.Phase==2){
        while(S.Cursor<S.Jobs.Num()){
            if((S.Cursor&7)==0&&FPlatformTime::Seconds()>Limit)return;
            auto& J=S.Jobs[S.Cursor++];
            const auto* Tile=ObjectTiles.Find(J.Section);
            J.Distance=1.e8;
            if(!Tile||!Tile->RoadsInUse().IsValidIndex(J.Row))continue;
            auto& R=J.Road;const auto& Row=Tile->RoadsInUse()[J.Row];
            if(!R.Read(Row))continue;
            R.BindProfile(Viaducts);
            const double D=Distance(S.Origin,R.A,R.B);
            if(D>Scope)continue;
            const bool Elevated=R.Deck&&FMath::Min(R.Rise0,R.Rise1)>330.;
            const bool LowDeck=R.Deck&&R.Grade<=1&&FMath::Max(R.Rise0,R.Rise1)<=650.;
            if(R.Sidewalk&&!R.Deck)S.Add(R.A,R.B,R.Width*50.,EStop::Walk,J.Section,J.Row);
            if(!R.Tube&&!R.Steps&&!R.Foot&&!R.NonMotor&&!R.Sidewalk)
                S.Add(R.A,R.B,R.Width*50.+5.,Elevated?EStop::Deck:EStop::Way,J.Section,J.Row,false,R.Fast,false,LowDeck);
            const bool CutBank=RoadFormation&&GradedSections.Contains(J.Section)&&!R.Deck&&!R.NonMotor&&R.Width>=3.05;
            if(R.Tube||R.Foot||D>Range||(!R.Urban&&!R.Fast&&!CutBank&&R.Width<9.0))continue;
            if(R.Deck?!Tile->DeckInUse(Row.Get()):J.Row>=Tile->VisibleRoadCursor())continue;
            J.Distance=D;
        }
        S.Jobs.RemoveAll([](const FActiveStreets::FJob& J){return J.Distance>Range;});
        S.Jobs.Sort([](const FActiveStreets::FJob& A,const FActiveStreets::FJob& B){return A.Distance<B.Distance;});
        S.Phase=3;S.Cursor=0;
    }
    if(S.Phase==3){
        while(S.Cursor < S.HouseRows.Num()){
            if((S.Cursor&7)==0&&FPlatformTime::Seconds()>Limit)return;
            const auto Key=S.HouseRows[S.Cursor++];
            const auto* Tile=ObjectTiles.Find(Key.X);
            if(!Tile||!Tile->Buildings.IsValidIndex(Key.Y))continue;
            const auto& V=Tile->Buildings[Key.Y];
            const TSharedPtr<FJsonObject>* Row=nullptr;const TArray<TSharedPtr<FJsonValue>>* Ring=nullptr;
            if(!V.IsValid()||!V->TryGetObject(Row)||!Row||!Row->IsValid()||
                !(*Row)->TryGetArrayField(TEXT("ring"),Ring)||!Ring||Ring->Num()>2048)continue;
            FBox2D Box(ForceInit);FVector2D W;TArray<FVector2D,TInlineAllocator<12>> Outline;
            for(const auto& P:*Ring)if(Point(P,W)){Box+=W;Outline.Add(W);}
            if(Outline.Num()<3)continue;
            // Reserve the actual polygon in the street snapshot. The bounding
            // rectangle alone loses diagonal shopfronts and L-shaped yards.
            if(Outline.Num()<=384&&Box.ExpandBy(Scope+1200.).IsInsideOrOn(S.Origin)){
                TArray<FVector2D> Closed;Closed.Reserve(Outline.Num()+1);
                Closed.Append(Outline.GetData(),Outline.Num());
                if(!Outline.Last().Equals(Outline[0],.01))Closed.Add(Outline[0]);
                S.Add(Box.Min,Box.Max,0.,EStop::Building,-3,S.Parcels.Add(MoveTemp(Closed)));
            }else S.Add(Box.Min,Box.Max,0.,EStop::Building);
            if(Outline.Num()>96||!Box.ExpandBy(18100.).IsInsideOrOn(S.Origin))continue;
            double Signed=0.;
            for(int32 I=0;I<Outline.Num();++I)Signed+=FVector2D::CrossProduct(Outline[I],Outline[(I+1)%Outline.Num()]);
            for(int32 I=0;I<Outline.Num();++I){
                const FVector2D A=Outline[I],B=Outline[(I+1)%Outline.Num()],T=(B-A).GetSafeNormal();
                if((A-B).Size()<240.||(A-B).Size()>7900.)continue;
                const auto Normal=FVector2D(T.Y,-T.X)*(Signed>=0.?1.:-1.);
                const int32 Index=S.Edges.Add({A,B,Normal,S.Cursor});
                Cells(A,B,900.,[&](FIntPoint CellKey){S.EdgeCells.FindOrAdd(CellKey).Add(Index);});
            }
        }
        for(const auto& Pair:CompositePatches)for(const auto& Tree:Pair.Value.CanopyRows){
            S.Trees.Add(Tree);S.TreeKeys.Add(Pair.Key);
        }
        S.Phase=4;S.Cursor=0;
    }
    if(S.Phase==4){
        while(S.Cursor<S.Trees.Num()){
            if((S.Cursor&15)==0&&FPlatformTime::Seconds()>Limit)return;
            const auto& Entry=S.Trees[S.Cursor];const auto CellKey=S.TreeKeys[S.Cursor++];
            const TArray<TSharedPtr<FJsonValue>>* Values=nullptr;double X=0.,Y=0.,R=0.;
            if(!Entry.IsValid()||!Entry->TryGetArray(Values)||!Values||Values->Num()<4||
                !(*Values)[0]->TryGetNumber(X)||!(*Values)[1]->TryGetNumber(Y)||!(*Values)[3]->TryGetNumber(R)||
                !NRComposite::Owns(X,Y)||!FMath::IsFinite(R))continue;
            const auto Coord=NRComposite::RegionalXY({CellKey.X,CellKey.Y},X,Y,CenterX,CenterY,RegionSize*100./TileWidth,RegionSize*50.-200.);
            if(Coord.valid)S.Add({Coord.north,Coord.east},{Coord.north,Coord.east},FMath::Clamp(100.*R,100.,550.),EStop::Tree);
        }
        S.Phase=5;S.Cursor=0;
    }
    if(S.Phase==5){
        while(S.Cursor<RoadFixtureRows.Num()){
            if((S.Cursor&7)==0&&FPlatformTime::Seconds()>Limit)return;
            const auto& Row=RoadFixtureRows[S.Cursor++];
            using Kind=NRRoadFixture::Kind;
            if(Row.Kind==Kind::Signal||Row.Kind==Kind::Sign||Row.Kind==Kind::GuideBoard){
                S.Flow.JP|=Row.Country==1||Row.RegionCode==TEXT("JP");
                if(Row.bLeft)S.Flow.Left=true;
                FVector Location;
                if(!Row.Shape.IsEmpty()&&LocalPosition(Row.Shape[0],Location)){
                    const FVector2D P(Location);
                    if(Row.Kind==Kind::Signal)S.Flow.Signals.Add(P);
                    if((Row.Use==TEXT("paint:turn")||Row.Use==TEXT("paint:gore"))&&
                       (P-S.Origin).SizeSquared()<FMath::Square(Range)&&NRRoadFixture::GoodBearing(Row.Bearing)){
                        const auto Dir=NRRoadFixture::Facing(Row.Bearing);
                        S.Flow.Directives.Add({P,FVector2D(Dir.x,Dir.y),Row.Label,Row.MappedHeight*100.,
                           Row.StreetWidth*50.,int32(Row.Lanes),Row.Route==TEXT("one"),Row.bLeft,
                           Row.Use==TEXT("paint:gore")});
                    }
                }
            }
            if(Row.Kind==Kind::StreetContext){
                const bool Dam=Row.Use==TEXT("dam")||Row.Use==TEXT("weir");
                const bool Water=Dam||Row.Use==TEXT("river")||Row.Use==TEXT("reservoir"),Area=Row.Use.EndsWith(TEXT("-area"));
                const EStop Type=Water?EStop::Water:Row.Use==TEXT("traffic")?EStop::Traffic:
                    (Row.Use==TEXT("green")||Row.Use==TEXT("planted-area"))?EStop::Green:EStop::Private;
                FVector P;TArray<FVector2D> Ring;FBox2D Bounds(ForceInit);
                for(const auto& LL:Row.Shape){
                    if(!LocalPosition(LL,P)){Ring.Reset();break;}
                    Ring.Add(FVector2D(P));Bounds+=FVector2D(P);
                }
                if(Ring.Num()<2||!Bounds.ExpandBy(Scope+12000.).IsInsideOrOn(S.Origin))continue;
                if(!Water&&!(Area&&Row.Symbol==TEXT("mask"))){
                    const double Dist=(Bounds.GetClosestPointTo(S.Origin)-S.Origin).Size();
                    if(Dist<Range)S.Surfaces.Add({S.Cursor-1,Dist});
                }
                if(Row.Use==TEXT("parking-entry")||Row.Use==TEXT("parking-public-entry")){
                    if(Ring.Num()==2&&FVector2D::DistSquared(Ring[0],Ring[1])>=FMath::Square(58.)&&
                       FVector2D::DistSquared(Ring[0],Ring[1])<=FMath::Square(1210.)){
                        const auto U=(Ring[1]-Ring[0]).GetSafeNormal();
                        const auto A=Ring[0]-U*95.,B=Ring[1]+U*92.;
                        S.DrivewayBreaks.Emplace(A,B);
                        S.Gateways.Add(FActiveStreets::FGateway{A,B,FMath::Clamp(double(Row.MappedHeight)*50.,160.,380.)});
                    }
                    continue;
                }
                if(Row.Use==TEXT("parking-surface")){
                    if(Ring.Num()==4){
                        Ring.Add(FVector2D(Ring[0]));const int32 Id=S.Parcels.Add(MoveTemp(Ring));
                        S.Add(Bounds.Min,Bounds.Max,0.,EStop::Private,-2,Id,true);
                    }
                    continue;
                }
                if(Area){
                    const int32 Id=S.Parcels.Add(MoveTemp(Ring));
                    S.Add(Bounds.Min,Bounds.Max,0.,Type,-2,Id);
                }else{
                    if(Dam)S.Dams.Add(S.Cursor-1);else if(Water)S.Rivers.Add(S.Cursor-1);
                    for(int32 I=1;I<Ring.Num();++I)
                        S.Add(Ring[I-1],Ring[I],Water?FMath::Clamp(Row.MappedHeight*50.,20.,12000.):Type==EStop::Traffic?0.:
                            Row.StreetWidth>0.f?FMath::Max(10.,50.*Row.StreetWidth):24.,Type);
                }
                continue;
            }
            if(Row.Kind==Kind::ParkingRow){
                FVector Position;
                if(Row.Shape.Num()==4&&LocalPosition(Row.Shape[0],Position)){
                    const double Dist=(FVector2D(Position)-S.Origin).Size();
                    if(Dist<Range+2800.){
                        S.Surfaces.Add({S.Cursor-1,Dist});
                        FVector Other;
                        if(LocalPosition(Row.Shape[2],Other))S.MappedBays.Add(FVector2D((Position+Other)*.5));
                    }
                }
                continue;
            }
            const bool GroundTrack=(Row.Kind==Kind::Railway||Row.Kind==Kind::TramFlush)&&Row.Grade==0;
            const bool Kerb=Row.Kind==Kind::Curb;
            const bool Crossing=Row.Kind==Kind::Tactile||Row.Kind==Kind::LevelCrossing||Row.Kind==Kind::Signal;
            FVector Last;bool Valid=false;
            for(const auto& LL:Row.Shape){
                FVector Q;if(!LocalPosition(LL,Q)){Valid=false;continue;}
                const FVector2D A(Valid?Last:Q),B(Q);
                if((A-B).Size()<72000.)S.Add(A,B,GroundTrack?Row.GaugeM*50.+112.:Kerb?56.:108.,GroundTrack?EStop::Track:Kerb?EStop::Curb:Crossing?EStop::Crossing:EStop::Fixture,-1,-1,false,false,Row.Kind==Kind::TramFlush||Row.bStreetRail);
                Last=Q;Valid=true;
            }
        }
        if(StreetWalkEpoch==RegionEpoch)Cells(S.Origin,S.Origin,Scope,[&](FIntPoint Key){
            if(const auto* Rows=StreetWalkCells.Find(Key))for(const auto& W:*Rows)S.Add(W.A,W.B,W.Half,EStop::Walk);
        });
        S.Sources.Reset();S.PendingPavement=NRStreets::FPavement{};
        for(const auto& Pair:ObjectTiles)for(const auto& W:Pair.Value.RoadVisuals){
            auto* C=W.Get();
            if(!C||(!C->ComponentHasTag(TEXT("NRGroundPaving"))&&!C->ComponentHasTag(TEXT("NRPhysicalPavement"))))continue;
            const auto Bounds=C->Bounds.GetBox();
            if(FBox2D(FVector2D(Bounds.Min),FVector2D(Bounds.Max)).ExpandBy(Scope+700.).IsInsideOrOn(S.Origin))
                S.Sources.Add(W);
        }
        for(const auto& W:CorridorGraph.Meshes) {
            const auto* Mesh=W.Get();
            if(!Mesh || !Mesh->ComponentHasTag(TEXT("NRPhysicalPavement"))) continue;
            const auto Bounds=Mesh->Bounds.GetBox();
            if(FBox2D(FVector2D(Bounds.Min),FVector2D(Bounds.Max)).ExpandBy(Scope+700.).IsInsideOrOn(S.Origin))
                S.Sources.AddUnique(W);
        }
        S.Phase=8;S.Cursor=S.Piece=0;
    }
    #include "NRIndexPaving.inl"
    #include "NRFlowPass.inl"
    #include "NRWalkPlanting.inl"

    // Keep a continuous metre frame across source spans and reversed way order.
    // Secondary decoration follows mapped roadway height, never a second floor.
    auto Terrain=[&](FVector2D V){return GroundHeight(V.X,V.Y);};
    #include "NRStreetMedian.inl"
    #include "NRDamWall.inl"
    #include "NRStreetRiver.inl"
    #include "NRForecourts.inl"
    #include "NRStreetLots.inl"
    #include "NRStreetFrontages.inl"
    #include "NRPlotEdges.inl"
    #include "NRSlopeFurniture.inl"
    NRRoadRuntime::FBatch Scratch;
    while(S.Cursor<S.Jobs.Num()&&(S.Mesh.V.Num()+S.Footways.V.Num()+S.Skirts.V.Num())<155000&&S.Divider.V.Num()<102400){
        if(FPlatformTime::Seconds()>Limit)return;
        const auto& Job=S.Jobs[S.Cursor];const auto& R=Job.Road;
        if(CorridorGraph.OwnsRow(R.SourceKey)){S.Piece=0;++S.Cursor;continue;}
        const FVector Along((R.B-R.A)/R.Length,0.),Right(-Along.Y,Along.X,0.);
        const NRRoadRuntime::FDeck Deck{R,Scratch,Terrain,&Viaducts};
        const int32 Count=FMath::Clamp(FMath::CeilToInt(R.Length/(R.Deck?470.:330.)),1,2000);
        const int32 Piece=S.Piece++;
        if(S.Piece>=Count){S.Piece=0;++S.Cursor;}
        const double T0=double(Piece)/Count,T1=double(Piece+1)/Count;
        const double Run=R.Length/Count;
        const FVector2D Center=FMath::Lerp(R.A,R.B,.5*(T0+T1));
        const double D=(Center-S.Origin).Size();
        if(D>Range||Run<38.)continue;
        const auto A=Deck.Slice(T0),B=Deck.Slice(T1);
        const double U0=FMath::Lerp(R.U0,R.U1,T0),U1=FMath::Lerp(R.U0,R.U1,T1);
        const bool NearFork=(R.Branch0&&T0*R.Length<620.)||(R.Branch1&&(1.-T1)*R.Length<620.);
        for(int32 Side:{-1,1}){
            const double Hand=double(Side);
            const FVector Out=Hand*Right;
            const FVector L=Side<0?A.L:A.R,H=Side<0?B.L:B.R;
            const FVector Mid=(L+H)*.5;
            if(FVector::DotProduct(H-L,Along)<Run*.55||FMath::Abs(H.Z-L.Z)>Run*.20)continue;
            if(Median(Job,L,H,Along,Out,NearFork,D)||(NearFork&&R.Deck))continue;
            auto Station=[&](double Pitch,double Phase,double& F){
                if(!R.HasChain||FMath::Abs(U1-U0)<.01)return false;
                const double P=FMath::Min(U0,U1);
                const double K=FMath::CeilToDouble((P-Phase)/Pitch)*Pitch+Phase;
                if(K>=FMath::Max(U0,U1))return false;
                F=FMath::Clamp((K-U0)/(U1-U0),0.,1.);
                return true;
            };
            const bool Reverse=R.U0>R.U1;
            const bool FarSide=Reverse!=(Side>0);
            const auto* Surround=S.Spatial.Find(CellOf(FVector2D(Mid)));
            bool Developed=false;
            if(Surround)for(int32 N:*Surround)if(S.Shapes[N].Kind==EStop::Building){Developed=true;break;}
            double StationT=0.;
            if(R.Deck){
                if(!R.Fast||R.Foot||R.Width<6.||FMath::Min(R.Rise0,R.Rise1)<285.)continue;
                const auto Free=[&](FVector P){
                    const auto X=S.Sample(Job,FVector2D(P+Out*26.),56.);
                    return !X.Above&&!X.Fixture&&!X.Blocked;
                };
                if(!Free(L)||!Free(Mid)||!Free(H))continue;
                if(Developed)SoundScreen(S.Mesh,L,H,Out,Side,245.);
                if(FarSide&&Station(32.,10.,StationT)){
                    const FVector PostBase=FMath::Lerp(L,H,StationT)-Out*10.+Up*63.;
                    if(S.ClearSite(PostBase,1400.)){
                        Light(S.Furniture,S.Light,PostBase,Out,true);S.Placed.Add(PostBase);
                    }
                }
                continue;
            }
            if(!NearFork)DressBank(Job,L,H,Out,Side,U0,U1,D,Developed);
            // Unified sidewalk rule (bridge = terrain): trunk national roads (国道) and wide arterials
            // ALWAYS receive continuous outer sidewalks on both ground and bridges (motorways excluded).
            // Never place red-brick ground sidewalks on the inner median side of a divided corridor or across tram tracks.
            if(DividedMedianSide.FindRef(R.SourceKey)==Side)continue;
            const double SideHint=R.WalkHint[Side>0?1:0];
            const double LimitW=NRRoadCorridor::FootwayWidth(R.Width,R.Motorway,R.Trunk,R.Avenue,R.Urban||Developed,SideHint);
            if(LimitW<88.)continue;
            const FVector2D J0=FMath::Lerp(R.LeftJoint,R.RightJoint,T0);
            const FVector2D J1=FMath::Lerp(R.LeftJoint,R.RightJoint,T1);
            const FVector N0=FVector(J0,0.)*(Hand/(R.Width*50.)),N1=FVector(J1,0.)*(Hand/(R.Width*50.));
            double W=0.;
            bool KnownWalk=false,KnownCurb=false,Under=false,HasTactile=false;
            for(double Width=0.;Width<LimitW-1.;Width+=32.){
                const double Next=FMath::Min(LimitW,Width+32.);
                bool Stop=false;
                for(double K:{.025,.25,.5,.75,.975}){
                    const FVector At=FMath::Lerp(L+N0*((Width+Next)*.5),H+N1*((Width+Next)*.5),K);
                    const auto State=S.Sample(Job,FVector2D(At),15.);
                    Stop|=State.Blocked||State.LowBridge;
                    if(!Stop&&RoadFormation&&RoadFormation->Source){
                        for(const auto& Ch:RoadFormation->Source->Channels){
                            if(At.X>Ch.North+15.||At.X<Ch.South-15.)continue;
                            const double V=FMath::Clamp((Ch.North-At.X)/FMath::Max(1.,Ch.North-Ch.South),0.,1.);
                            if(At.Y>=FMath::Lerp(Ch.LeftN,Ch.LeftS,V)-15.&&At.Y<=FMath::Lerp(Ch.RightN,Ch.RightS,V)+15.){Stop=true;break;}
                        }
                    }
                    KnownWalk|=State.Walk;KnownCurb|=State.Curb;
                    Under|=State.Above;HasTactile|=State.Fixture;
                }
                if(Stop)break;
                W=Next;
            }
            W=CorridorGraph.Driving.WalkRun(L,H,N0,N1,W,INDEX_NONE,R.SourceKey,R.OneWay);
            if(W<88.)continue;
            FVector E=L+N0*W,F=H+N1*W;
            if(FVector::DotProduct(F-E,Along)<Run*.38)continue;
            // Anchor inner curb edge directly to published asphalt when indexed
            // so sidewalks weld tightly to the road without height drift.
            double PaveL=0.,PaveH=0.,GapL=0.,GapH=0.;
            const double InnerZL=S.Pavement.SampleAt(FVector2D(L),L.Z,126.,24.,PaveL,GapL)&&GapL<18.?PaveL:L.Z;
            const double InnerZH=S.Pavement.SampleAt(FVector2D(H),H.Z,126.,24.,PaveH,GapH)&&GapH<18.?PaveH:H.Z;
            const FVector AnchoredL(L.X,L.Y,InnerZL),AnchoredH(H.X,H.Y,InnerZH);
            const bool Entrance=S.DrivewayBreaks.ContainsByPredicate([&](const auto& Drive){
                return Distance(FVector2D(Mid),Drive.Key,Drive.Value)<170.+Run*.35;
            });
            auto Drop=[&](const FVector& At){
                double Amount=Entrance?1.:0.;
                for(const auto& Access:S.Gateways){
                    const double Gap=Distance(FVector2D(At),Access.A,Access.B)-Access.Half;
                    Amount=FMath::Max(Amount,1.-FMath::Clamp(Gap/65.,0.,1.));
                }
                return Amount;
            };
            const double DropL=Drop(AnchoredL),DropH=Drop(AnchoredH);
            const bool Apron=Entrance||DropL>.01||DropH>.01||Drop(Mid)>.01;
            const double RawEL=Terrain(FVector2D(E)),RawFH=Terrain(FVector2D(F));
            // Keep sidewalk cross-section level with road-edge datum (max +-4cm crossfall, never tilted vertically into carved riverbanks).
            const double WalkBaseL=InnerZL+(Apron?4.0:8.5),WalkBaseH=InnerZH+(Apron?4.0:8.5);
            E.Z=WalkBaseL+FMath::Clamp(RawEL-WalkBaseL,-4.0,4.0);
            F.Z=WalkBaseH+FMath::Clamp(RawFH-WalkBaseH,-4.0,4.0);
            const FVector X=AnchoredL+Up*FMath::Lerp(2.2,.64,DropL),Y=AnchoredH+Up*FMath::Lerp(2.2,.64,DropH);
            if(Apron){
                E.Z-=DropL*3.3;F.Z-=DropH*3.3;
            }
            // Explicit sidewalks lie slightly above the infill and keep
            // their mapped geometry. Do not paint a second guidance strip.
            Paving(S.Footways,X,Y,F,E,Side,U0,U1,W,!HasTactile&&!KnownWalk);
            // Solid vertical concrete retaining skirt grounds sidewalks firmly down to soil/seawall coping.
            const double SkirtBL=FMath::Min(RawEL-30.,E.Z-150.),SkirtBH=FMath::Min(RawFH-30.,F.Z-150.);
            Panel(S.Skirts,FVector(E.X,E.Y,SkirtBL),FVector(F.X,F.Y,SkirtBH),F,E,Granite,Side>0);
            if(NearFork){
                if(!KnownCurb){
                    const auto Lip0=X+Up*1.2,Lip1=Y+Up*1.2;
                    Panel(S.Mesh,X-Up*12.,Y-Up*12.,Lip1,Lip0,Granite,Side<0);
                }
                continue;
            }
            if(Apron){
                if(!KnownCurb){
                    const auto Lip0=X+Up*(.23+2.12*(1.-DropL)),Lip1=Y+Up*(.23+2.12*(1.-DropH));
                    Panel(S.Mesh,Lip0,Lip1,Lip1+Out*17.,Lip0+Out*17.,Granite,Side<0);
                    Panel(S.Mesh,X-Up*14.,Y-Up*14.,Lip1,Lip0,Slab,Side<0);
                    Panel(S.Mesh,Lip0+Out*17.,Lip1+Out*17.,Lip1+Out*19.,Lip0+Out*19.,Seal,Side<0);
                }
                continue;
            }
            if(!KnownCurb){
                const auto Cap=Up*2.35;
                Panel(S.Mesh,X+Cap,Y+Cap,Y+Cap+Out*14.,X+Cap+Out*14.,Granite,Side<0);
                Panel(S.Mesh,X-Up*16.,Y-Up*16.,Y+Cap,X+Cap,Granite,Side<0);
                Panel(S.Mesh,X+Cap+Out*14.,Y+Cap+Out*14.,Y+Cap+Out*16.,X+Cap+Out*16.,Reveal,Side<0);
            }
            if(D<8000.&&Station(19.,FarSide?6.:11.,StationT)){
                const FVector G=FMath::Lerp(L,H,StationT)-Out*9.+Up*1.9;
                Drain(S.Mesh,G,(H-L).GetSafeNormal(),Right);
            }
            const bool HasBed=!KnownWalk&&!KnownCurb&&!Under&&NRRoadRuntime::BedWidth(W)>0.;
            if(HasBed)PlantGroundWalk({X,Y,E,F,U0,U1,true,false});
            if(!R.Avenue||W<158.||Under||D>13500.)continue;
            const double Phase=FarSide?0.:13.25;
            const bool MakeLamp=Station(26.5,Phase+2.,StationT);
            const bool MakeTree=!HasBed&&!MakeLamp&&W>185.&&Station(13.25,Phase+8.,StationT);
            const bool MakePost=!HasBed&&!MakeLamp&&!MakeTree&&D<8200.&&Station(6.625,Phase+5.,StationT);
            if(!MakeLamp&&!MakeTree&&!MakePost)continue;
            const auto Site=FMath::Lerp(L,H,StationT)+Out*(MakeTree?69.:38.);
            const auto Exposure=S.Sample(Job,FVector2D(Site),MakeTree?155.:77.);
            if(Exposure.Blocked||Exposure.Tree||Exposure.Fixture||Exposure.Curb||Exposure.Above||!S.ClearSite(Site,MakeLamp?245.:MakeTree?245.:147.))continue;
            const FVector Base(Site.X,Site.Y,Terrain(FVector2D(Site))+(KnownWalk?2.5:6.));
            S.Placed.Add(Base);
            if(MakeLamp)Light(S.Furniture,S.Light,Base,Out,false);
            else if(MakePost)Bollard(S.Furniture,Base);
            else{
                const double PhaseU=FMath::Lerp(U0,U1,StationT);
                const double V=.5+.5*FMath::Sin(PhaseU*5.213+Phase);
                const double Height=428.+V*203.,Radius=103.+V*44.;
                if(!KnownWalk){
                    const FVector Pit=Base+Up*3.5;
                    Panel(S.Mesh,Pit-Along*55.-Right*44.,Pit+Along*55.-Right*44.,
                          Pit+Along*55.+Right*44.,Pit-Along*55.+Right*44.,Seal);
                }
                AddStreetTree(Base,Height,Radius*2.6,GetTypeHash(PhaseU));
            }
        }
    }
    // Keep standalone map walks where there is no occupied road or integrated pavement.
    // draped tightly to the live graded DEM with solid concrete side skirts.
    if(StreetWalkEpoch==RegionEpoch&&(S.Mesh.V.Num()+S.Footways.V.Num()+S.Skirts.V.Num())<168000){
        int32 WalkCount=0;
        Cells(S.Origin,S.Origin,Range*.85,[&](FIntPoint Key){
            const auto* Rows=StreetWalkCells.Find(Key);if(!Rows)return;
            for(const auto& W:*Rows){
                if(WalkCount>=900||(S.Mesh.V.Num()+S.Footways.V.Num()+S.Skirts.V.Num())>=168000)break;
                const FVector2D Mid=(W.A+W.B)*.5;
                if((Mid-S.Origin).SizeSquared()>FMath::Square(Range*.82))continue;
                bool NearRoad=false;
                if(const auto* List=S.Spatial.Find(CellOf(Mid)))for(int32 Idx:*List){
                    const auto& O=S.Shapes[Idx];
                    if(O.Kind==EStop::Track&&Distance(Mid,O.A,O.B)<O.Radius+W.Half+28.){NearRoad=true;break;}
                }
                if(NearRoad)continue;
                const double Len=(W.B-W.A).Size();if(Len<25.||Len>3200.)continue;
                const FVector2D Dir=(W.B-W.A)/Len,Perp(-Dir.Y,Dir.X);
                const int32 Segs=FMath::Clamp(FMath::CeilToInt(Len/250.),1,12);
                const double U0=FVector2D::DotProduct(W.A,Dir)*.01;
                for(int32 K=0;K<Segs;++K){
                    const double T0=double(K)/Segs,T1=double(K+1)/Segs;
                    const FVector2D A2=FMath::Lerp(W.A,W.B,T0),B2=FMath::Lerp(W.A,W.B,T1);
                    const FVector2D Q0=A2-Perp*W.Half,Q1=B2-Perp*W.Half,Q2=A2+Perp*W.Half,Q3=B2+Perp*W.Half;
                    const double Z0=Terrain(Q0),Z1=Terrain(Q1),Z2=Terrain(Q2),Z3=Terrain(Q3);
                    if(FMath::Abs(Z2-Z0)>W.Half*.40||FMath::Abs(Z3-Z1)>W.Half*.40||FMath::Abs(Z1-Z0)>FMath::Max(60.,Len/Segs*.35))continue;
                    const FVector P0(Q0,Z0+5.),P1(Q1,Z1+5.),P2(Q2,Z2+5.),P3(Q3,Z3+5.);
                    if(CorridorGraph.MappedWalkBlocked(P0,P1,P3,P2))continue;
                    NRRoadRuntime::WalkFinish(S.Footways,P0,P1,P3,P2,1,U0+T0*Len*.01,U0+T1*Len*.01,W.Half*2.,true,false);
                    Panel(S.Mesh,P0-Up*22.,P1-Up*22.,P1,P0,Granite,false);
                    Panel(S.Mesh,P2-Up*22.,P3-Up*22.,P3,P2,Granite,true);
                }
                ++WalkCount;
            }
        });
    }
    // Pack on plain owned buffers. Upload at most one material per frame.
    // An independent component keeps adding a layer from re-cooking all
    // previous colliders and re-uploading the whole street to the GPU.
    TArray<FNRMeshData> Batches;
    // The skirts are closures, not road blocks. Only clip them against
    // resolved lanes, before the snapshot leaves the game thread.
    NRPassage::Trim(S.Skirts,CorridorGraph.Driving);
    Batches.Reserve(15);
    Batches.Add(MoveTemp(S.Mesh));Batches.Add(MoveTemp(S.Light));Batches.Add(MoveTemp(S.Divider));
    Batches.Add(MoveTemp(S.Stream));Batches.Add(MoveTemp(S.Yard));Batches.Add(MoveTemp(S.Finishes));
    Batches.Add(MoveTemp(S.WirePanels));Batches.Add(MoveTemp(S.SolidTrunks));Batches.Add(MoveTemp(S.DamBody));
    Batches.Add(MoveTemp(S.Promenade));Batches.Add(MoveTemp(S.Flow.Paint));Batches.Add(MoveTemp(S.PendingRail));Batches.Add(MoveTemp(S.Furniture));
    Batches.Add(MoveTemp(S.Footways));Batches.Add(MoveTemp(S.Skirts));
    S.LayerCursor=0;S.Phase=70;
    S.Packing=Async(EAsyncExecution::ThreadPool,[Batches=MoveTemp(Batches)]()mutable{
        TArray<FProcMeshSection> Layers;Layers.SetNum(Batches.Num());
        NRSheet::FIndex WalkLayer;
        // A pole, a foot and the player camera must see the very same
        // triangles as the walking surface. Keep ornamental grates,
        // retaining walls and planting out of its contact section.
        NRSheet::Resolve(Batches[13],WalkLayer,1.8);
        NRSheet::Resolve(Batches[0],WalkLayer,.18);
        NRSheet::Resolve(Batches[9],WalkLayer,1.8);
        NRSheet::Resolve(Batches[4],.45);
        NRSheet::Resolve(Batches[10],.12);
        for(int32 Index=0;Index<Batches.Num();++Index){
            FNRMeshData::Pack(MoveTemp(Batches[Index]),Layers[Index],(Index>=6&&Index<=8)||Index==12||Index==13);
            if(Index==7)Layers[Index].bSectionVisible=false;
        }
        return Layers;
    });
}
void ANRGameMode::PublishStreetLayers(const FVector& Focus,double Now){
    auto& S=*StreetScenery;
    if(S.Packing.IsValid()){
        if(!S.Packing.IsReady())return;
        S.Layers=S.Packing.Get();S.Packing=TFuture<TArray<FProcMeshSection>>();
    }
    while(S.LayerCursor<S.Layers.Num()&&S.Layers[S.LayerCursor].ProcIndexBuffer.IsEmpty())++S.LayerCursor;
    if(S.LayerCursor<S.Layers.Num()){
        if(!S.Staging.IsValid()){
            auto* Root=MakeMesh(GetWorld());if(!Root)return;
            Root->SetCanEverAffectNavigation(false);Root->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Root->SetVisibility(false);S.Staging=Root;
        }
        auto* Root=S.Staging.Get();auto* Holder=Root->GetOwner();
        if(!IsValid(Holder)){S.Phase=0;S.Layers.Reset();S.Staging.Reset();return;}
        const int32 Slot=S.LayerCursor++;
        auto& Layer=S.Layers[Slot];auto* Component=NewObject<UProceduralMeshComponent>(Holder);
        Holder->AddInstanceComponent(Component);Component->SetupAttachment(Root);
        Component->SetCanEverAffectNavigation(false);Component->SetVisibility(false);
        Component->SetCollisionProfileName(TEXT("BlockAll"));Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Component->SetCastShadow(Slot!=1&&Slot!=3&&Slot!=10&&Slot!=11);
        if(Layer.bEnableCollision)Component->ComponentTags.Add(TEXT("NRStreetSolid"));
        if(Slot==13)Component->ComponentTags.Add(TEXT("NRStreetWalk"));
        UMaterialInterface* Material=nullptr;
        switch(Slot){
        case 1:Material=CitySignMaterial.Get();break;
        case 3:Material=NamedMaterial(TEXT("M_Water"));break;
        case 4:case 10:Material=CityAsphaltMaterial.Get();break;
        case 6:Material=NamedMaterial(TEXT("M_NRMeshFence"));break;
        case 11:Material=SurfaceMaterial.Get();break;
        default:Material=NamedMaterial(TEXT("M_NRStreetKit"));break;
        }
        Component->SetMaterial(0,Material?Material:SurfaceMaterial.Get());
        Component->RegisterComponent();Component->SetProcMeshSection(0,Layer);
        using NRImpact::EPart;
        if(Slot==1||Slot==6||Slot==7||Slot==12)NRImpact::Register(Component,
            Slot==1?EPart::Light:Slot==6?EPart::Barrier:Slot==7?EPart::Trunk:EPart::Street);
        if(Slot==3)PublishWater(Component,0);
        Layer=FProcMeshSection{};
        return;
    }
    if(auto* Staged=S.Staging.Get()){
        TInlineComponentArray<UProceduralMeshComponent*> Parts;Staged->GetOwner()->GetComponents(Parts);
        for(auto* C:Parts)if(C->ComponentHasTag(TEXT("NRStreetSolid")))C->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
        Staged->SetVisibility(true,true);
        Grove.Submit(Staged->GetOwner(),MoveTemp(S.Plants));
    }
    if(auto* Previous=S.Live.Get())if(auto* A=Previous->GetOwner())A->Destroy();
    S.Live=S.Staging;S.Staging.Reset();S.Layers.Reset();
    if(S.bHasPendingRail){
        if(auto* OldRail=S.RailLive.Get())if(auto* OldActor=OldRail->GetOwner())OldActor->Destroy();
        S.RailLive.Reset();RoadEmbeddedRailIds=MoveTemp(S.PendingEmbeddedIds);
        S.bHasPendingRail=false;
    }
    S.Signature=S.PendingSignature;
    // Sites may have been available a few frames before the concrete.
    // Invalidate their anchors at the atomic swap, not at worker start.
    ++S.Published;
    FixtureDeckChanged=Now;
    bRoadFixtureDirty=true;
    RoadFixtureNextRebuildAt=FMath::Min(RoadFixtureNextRebuildAt,Now);
    ParkedFleet->Commit(S.AvailableBays,Focus,Now);
    Swap(S.DisplayBays,S.PaintCandidates);
    S.Flow.Paint=FNRMeshData{};S.Promenade=FNRMeshData{};S.Mesh=FNRMeshData{};S.Footways=FNRMeshData{};S.Skirts=FNRMeshData{};S.Light=FNRMeshData{};S.SolidTrunks=FNRMeshData{};S.Furniture=FNRMeshData{};S.Stream=FNRMeshData{};S.Divider=FNRMeshData{};S.Phase=0;S.PublishedAt=Now;S.Refresh=Now+.38;
}
