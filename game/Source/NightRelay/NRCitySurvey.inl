// This type crosses the worker boundary only while the engine is producing
// plain arrays. No worlds, actors, components or dynamic materials are captured.
struct ANRGameMode::FCitySurvey {
    struct FSheet {TArray<TSharedPtr<FJsonValue>> Roads;};
    struct FChunk {
        FProcMeshSection Data;
        TArray<FNRLaneSupport::FStrip> Lanes;
        TArray<FNRLaneSupport::FParapet> Rails;
        int32 Surface=0;
    };
    TMap<int32,FSheet> ObjectTiles;
    NRFormation::FSource Source;
    NRFormation::FCells LocalRoadGrade,TransportGrade;
    TMap<int32,TSharedPtr<NRFormation::FCells>> OpenHeights;
    TSet<int32> TransportSections;
    TMap<int32,uint32> Fingerprints;
    NRViaduct::FTable Viaducts;
    NRCorridorGraph::FState CorridorGraph;
    TArray<FChunk> Chunks;
    TArray<double> Heights,Ground;
    TArray<NRTransportRail::FAxis> RailLimits;
    int32 GridN,TileGrid,TileWidth,CenterX,CenterY;
    double RegionSize,CenterLat,CenterLon,ReferenceHeight;
    FVector2D TunnelGeoOrigin,TunnelGeoNorth,TunnelGeoEast;
    bool bTunnelLocalGeo;
    FString Directory;
    std::atomic_bool Cancelled{false};
    explicit FCitySurvey(const ANRGameMode& GM)
        :Source(GM.RoadFormation?GM.RoadFormation->Source:NRFormation::FSource()),
         LocalRoadGrade(GM.LocalRoadGrade),OpenHeights(GM.OpenHeights),Viaducts(GM.Viaducts),Heights(GM.Heights),
         Ground(GM.CollisionHeights.Num()==GM.Heights.Num()?GM.CollisionHeights:GM.Heights),
         GridN(GM.GridN),TileGrid(GM.TileGrid),TileWidth(GM.TileWidth),CenterX(GM.CenterX),CenterY(GM.CenterY),
         RegionSize(GM.RegionSize),CenterLat(GM.CenterLat),CenterLon(GM.CenterLon),ReferenceHeight(GM.ReferenceHeight),
         TunnelGeoOrigin(GM.TunnelGeoOrigin),TunnelGeoNorth(GM.TunnelGeoNorth),TunnelGeoEast(GM.TunnelGeoEast),
         bTunnelLocalGeo(GM.bTunnelLocalGeo),Directory(WorldDir()){
        CorridorGraph.LayoutRevision=GM.CorridorGraph.LayoutRevision+1;
        CorridorGraph.TramTiles=GM.CorridorGraph.TramTiles;
        CorridorGraph.LoadedTrams=GM.CorridorGraph.LoadedTrams;
        CorridorGraph.LoadedFootways=GM.CorridorGraph.LoadedFootways;
        // A placement or streaming cursor can reorder the live arrays. Keep
        // strong references to their immutable source rows in this snapshot.
        for(const auto& T:GM.ObjectTiles)ObjectTiles.Add(T.Key,FSheet{T.Value.Roads});
    }
    double BaseGroundHeight(double X,double Y)const{
        if(GridN<2||Ground.Num()!=GridN*GridN)return 0.;
        const double U=FMath::Clamp(Y/(RegionSize*100.)+.5,0.,1.)*(GridN-1);
        const double V=FMath::Clamp(.5-X/(RegionSize*100.),0.,1.)*(GridN-1);
        const int32 I=FMath::Min(int32(U),GridN-2),J=FMath::Min(int32(V),GridN-2),K=J*GridN+I;
        const double A=U-I,B=V-J;
        if(const auto* Patch=LocalRoadGrade.Find({I,J}))return Patch->At(A,B);
        if(!OpenHeights.IsEmpty()&&TileGrid>1){
            const int32 Id=(J/(TileGrid-1))*TileWidth+I/(TileGrid-1);
            if(const auto* Detail=OpenHeights.Find(Id))if(*Detail)if(const auto* Patch=(*Detail)->Find({I,J}))return Patch->At(A,B);
        }
        const double H=Ground[K],R=Ground[K+1],S=Ground[K+GridN],D=Ground[K+GridN+1];
        return ((A+B<=1.?H+(R-H)*A+(S-H)*B:D+(S-D)*(1.-A)+(R-D)*(1.-B))-ReferenceHeight)*100.;
    }
    bool LocalPosition(const FVector2D& Geo,FVector& Out)const{
        if(!FMath::IsFinite(Geo.X)||!FMath::IsFinite(Geo.Y)||FMath::Abs(Geo.X)>85.||FMath::Abs(Geo.Y)>180.||CenterX<0)return false;
        if(bTunnelLocalGeo){
            const double Det=TunnelGeoEast.X*TunnelGeoNorth.Y-TunnelGeoNorth.X*TunnelGeoEast.Y;
            if(FMath::Abs(Det)<1.e-20)return false;
            const auto P=FVector2D(Geo.Y,Geo.X)-TunnelGeoOrigin;
            Out=100.*FVector((-TunnelGeoEast.Y*P.X+TunnelGeoEast.X*P.Y)/Det,(TunnelGeoNorth.Y*P.X-TunnelGeoNorth.X*P.Y)/Det,0.);
        }else{
            const double V=(1.-std::asinh(std::tan(FMath::DegreesToRadians(Geo.X)))/PI)*8192.;
            double DX=(Geo.Y+180.)/360.*16384.-CenterX-.5;DX-=std::round(DX/16384.)*16384.;
            const double Span=RegionSize*100./TileWidth;
            Out=FVector((CenterY+.5-V)*Span,DX*Span,0.);
        }
        return !Out.ContainsNaN()&&FMath::Max(FMath::Abs(Out.X),FMath::Abs(Out.Y))<RegionSize*50.-200.;
    }
    FVector2D TileCenter(int32 Sec)const{
        const double Span=RegionSize*100./TileWidth;
        return {(TileWidth*.5-Sec/TileWidth-.5)*Span,(Sec%TileWidth+.5-TileWidth*.5)*Span};
    }
    NRSheet::FIndex Footprints,PaintFootprints;
    bool bBuildingTrackwork=false;
    void Store(NRRoadRuntime::FBatch& Batch){
        if(Cancelled.load())return;
        NRSheet::Resolve(Batch.Concrete,Footprints,2.4);
        NRSheet::Resolve(Batch.Paint,PaintFootprints,.18);
        if(!bBuildingTrackwork){
            NRPassage::Trim(Batch.Barrier,CorridorGraph.Driving);
            NRPassage::Trim(Batch.Trim,CorridorGraph.Driving);
        }
        auto Layer=[&](FNRMeshData& Mesh,int32 Slot){
            if(Mesh.I.IsEmpty())return;
            auto& C=Chunks.AddDefaulted_GetRef();
            C.Surface=Slot;
            FNRMeshData::Pack(MoveTemp(Mesh),C.Data,Slot<3);
            if(Slot==0){
                C.Lanes=MoveTemp(Batch.DriveStrips);
                C.Rails=MoveTemp(Batch.Parapets);
            }
        };
        Layer(Batch.Asphalt,0);Layer(Batch.Concrete,1);Layer(Batch.Barrier,2);Layer(Batch.Trim,3);Layer(Batch.Paint,4);
    }
    void FormTransportTerrain();
    bool Solve();
};
struct ANRGameMode::FCorridorWork {
    TSharedPtr<FCitySurvey,ESPMode::ThreadSafe> Survey;
    TFuture<bool> Job;
    uint32 Revision=0;
    int32 Upload=0;
    double Started=0.;
    TArray<TWeakObjectPtr<UProceduralMeshComponent>> Physics;
    explicit FCorridorWork(ANRGameMode& GM)
        :Survey(MakeShared<FCitySurvey,ESPMode::ThreadSafe>(GM)),Revision(GM.CorridorInputRevision),Started(FPlatformTime::Seconds()){
        Job=Async(EAsyncExecution::ThreadPool,[Data=Survey](){return Data->Solve();});
    }
};
