// The source DEM and the local earthwork survey stay immutable. The final
// cross sections stamp a sparse, disposable sub-grid shared by the terrain
// skin, the photo overlay, physics and every GroundHeight query.
void ANRGameMode::FCitySurvey::FormTransportTerrain() {
    if (GridN<2 || TileGrid<2 || Heights.Num()!=GridN*GridN || RegionSize<=0.) return;
    TransportSections.Reset();
    const double Span=RegionSize*100., Half=Span*.5, Step=Span/(GridN-1);
    const int32 N=Step>2360.?16:Step>1100.?8:4;
    const double Shoulder=FMath::Clamp(Step/N*1.36,125.,380.);
    constexpr double Feather=1140.;
    struct FJob {
        FIntPoint Key;
        NRFormation::FCell Patch;
        int32 Cut=0,Fill=0;
    };
    TSet<FIntPoint> Keys;
    for (const auto& S:CorridorGraph.SurfaceZones) {
        if (S.bOverWater) continue;
        const double Reach=S.HalfWidth+Shoulder+Feather;
        const int32 X0=FMath::Max(0,FMath::FloorToInt32((Half+FMath::Min(S.A.Y,S.B.Y)-Reach)/Step));
        const int32 X1=FMath::Min(GridN-2,FMath::FloorToInt32((Half+FMath::Max(S.A.Y,S.B.Y)+Reach)/Step));
        const int32 Y0=FMath::Max(0,FMath::FloorToInt32((Half-FMath::Max(S.A.X,S.B.X)-Reach)/Step));
        const int32 Y1=FMath::Min(GridN-2,FMath::FloorToInt32((Half-FMath::Min(S.A.X,S.B.X)+Reach)/Step));
        for (int32 Y=Y0;Y<=Y1;++Y) for (int32 X=X0;X<=X1;++X) Keys.Add(FIntPoint(X,Y));
    }
    TArray<FJob> Jobs;
    Jobs.Reserve(Keys.Num());
    for (const auto& Key:Keys) {
        auto& Job=Jobs.AddDefaulted_GetRef();
        Job.Key=Key;
        const auto* Underlying=LocalRoadGrade.Find(Key);
        Job.Patch.N=FMath::Max(N,Underlying?Underlying->N:1);
    }
    ParallelFor(Jobs.Num(),[&](int32 I) {
        auto& Job=Jobs[I];
        auto& Patch=Job.Patch;
        const int32 Div=Patch.N;
        const auto Key=Job.Key;
        Patch.Z.SetNumUninitialized((Div+1)*(Div+1));
        for (int32 Y=0;Y<=Div;++Y) for (int32 X=0;X<=Div;++X) {
            const double North=Half-(Key.Y+double(Y)/Div)*Step;
            const double East=(Key.X+double(X)/Div)*Step-Half;
            const double Raw=BaseGroundHeight(North,East);
            double Target=Raw;
            // Retain a clean boundary with the next uninstantiated map window.
            const double Fade=FMath::Clamp((Half-FMath::Max(FMath::Abs(North),FMath::Abs(East)))/Step,0.,1.);
            if (Fade>0. && CorridorGraph.SampleSurfaceConform(FVector2D(North,East),Raw,8.,Feather,Target,true,Shoulder)) {
                Target=FMath::Lerp(Raw,Target,Fade*Fade*(3.-2.*Fade));
                Job.Cut+=Target<Raw-.2;
                Job.Fill+=Target>Raw+.2;
            }
            Patch.Z[Y*(Div+1)+X]=float(Target);
        }
        // Smooth patches need only a fraction of the source lattice. Use
        // the identical diagonal, with at most 8 mm of simplification.
        Patch.Downsample(Patch.Partition(.8));
        Patch.FarN=Patch.Partition(3.);
    });
    CorridorGraph.CarvedVertices=CorridorGraph.RaisedVertices=0;
    NRFormation::FCells Next;
    Next.Reserve(Jobs.Num());
    for (auto& Job:Jobs) {
        if (!Job.Cut && !Job.Fill) continue;
        CorridorGraph.CarvedVertices+=Job.Cut;
        CorridorGraph.RaisedVertices+=Job.Fill;
        const int32 Section=(Job.Key.Y/(TileGrid-1))*TileWidth+Job.Key.X/(TileGrid-1);
        TransportSections.Add(Section);
        Next.Add(Job.Key,MoveTemp(Job.Patch));
    }
    TransportGrade=MoveTemp(Next);
    for(const auto& Pair:TransportGrade){
        const int32 Section=(Pair.Key.Y/(TileGrid-1))*TileWidth+Pair.Key.X/(TileGrid-1);
        const auto& Samples=Pair.Value.Z;
        const uint32 Digest=FCrc::MemCrc32(Samples.GetData(),Samples.Num()*sizeof(float));
        Fingerprints.FindOrAdd(Section)^=HashCombineFast(GetTypeHash(Pair.Key),Digest);
    }
}
void ANRGameMode::ApplyTransportTerrain(TSet<int32> Refresh) {
    // A bridge may be the only approach at a portal. Resolve all absolute
    // deck elevations on the finished ground before opening any terrain.
    Viaducts.Dirty=true;
    PrepareViaducts();
    BuildTransportTunnels();
    if(TileWidth>0&&RegionSize>0.&&!CorridorGraph.Railway.Cuts.IsEmpty()){
        const double Span=RegionSize*100./TileWidth,Half=RegionSize*50.;
        auto CellIndex=[&](double X){return FMath::Clamp(FMath::FloorToInt((X+Half)/Span),0,TileWidth-1);};
        for(const auto& Cut:CorridorGraph.Railway.Cuts){
            const int32 X0=CellIndex(Cut.top),X1=CellIndex(Cut.bottom);
            const int32 Y0=CellIndex(-Cut.right),Y1=CellIndex(-Cut.left);
            for(int32 Y=Y0;Y<=Y1;++Y)for(int32 X=X0;X<=X1;++X){
                const int32 Section=Y*TileWidth+X;
                BoreCuts.FindOrAdd(Section).Add(Cut);TransportSections.Add(Section);
            }
        }
    }
    for(const auto& Cut:BoreCuts)Refresh.Add(Cut.Key);
    if (Refresh.IsEmpty()) return;
    // Rebuild the union, including any formerly occupied cells on a moved road.
    if (Refresh.Contains(NearPhotoVisibleSection)) {
        if (NearPhotoMesh.IsValid()) if (auto* PhotoActor=NearPhotoMesh->GetOwner()) PhotoActor->Destroy();
        NearPhotoMesh.Reset();
        NearPhotoVisible=FIntPoint(-1,-1);
        NearPhotoVisibleSection=INDEX_NONE;
        NearPhotoId.Reset();
        NextNearPhoto=0.;
        NearPhotoCheckAt=0.;
    }
    for (int32 Section:Refresh) {
        if (!TerrainTiles.Contains(Section)&&!TerrainBakePending(Section,false)) continue;
        const bool Far=TerrainTiles.Contains(Section)?FarTerrain.Contains(Section):!TerrainBakePending(Section,true);
        RequestTerrainBake(Section,!Far,true);
    }
    ++GroundMeshRevision;
    ++PavingGeneration;
    PavingPublishedAt=FixtureDeckChanged=FPlatformTime::Seconds();
    UE_LOG(LogTemp,Display,TEXT("NightRelay transport terrain | %d adjusted cells | %d sections | source preserved"),
           TransportGrade.Num(),TransportSections.Num());
}
