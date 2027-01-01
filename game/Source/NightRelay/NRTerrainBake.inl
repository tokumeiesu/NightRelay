// A tile job owns a constant survey, one page of sparse grades plus its normal
// halo, and plain clipping primitives. Only AttachTerrain touches the world.
// No worker dereferences the streaming maps or a game object after dispatch.
struct ANRGameMode::FTerrainPacked {
    FProcMeshSection Surface,Support;
    TSharedPtr<NRFormation::FCells> Detail;
    bool bCarved=false;

};
struct ANRGameMode::FTerrainBake {
    int32 GridN,TileGrid,TileWidth,CenterX,CenterY,Section;
    double RegionSize,ReferenceHeight;
    bool bNear,Graded;
    FString WorldDirectory;
    NRFormation::FSource Survey;
    NRFormation::FCells Cells;
    TSharedPtr<NRFormation::FCells> Detail;
    FOpenGrid Relief;
    FVector2D Focus=FVector2D::ZeroVector;
    TArray<double> Datum;
    TArray<NRTunnel::Rect> VerifiedTunnelCuts;
    TArray<NRRoadTrench::Cut> RampCuts,Bores;
    TArray<FRiverRoadSupport> RiverRoadSupports;
    FTerrainBake(const ANRGameMode& GM,int32 Id,bool Near,const NRFormation::FResult* Replacement)
        :GridN(GM.GridN),TileGrid(GM.TileGrid),TileWidth(GM.TileWidth),CenterX(GM.CenterX),CenterY(GM.CenterY),
         Section(Id),RegionSize(GM.RegionSize),ReferenceHeight(GM.ReferenceHeight),bNear(Near),
         Graded(GM.GradedSections.Contains(Id)||GM.TransportSections.Contains(Id)||(Replacement&&Replacement->Owners.Contains(Id))),
         WorldDirectory(WorldDir()),Survey(GM.RoadFormation?GM.RoadFormation->Source:NRFormation::FSource()),
         Datum(GM.CollisionHeights.Num()==GM.Heights.Num()?GM.CollisionHeights:GM.Heights),
         VerifiedTunnelCuts(GM.VerifiedTunnelCuts),RiverRoadSupports(GM.RiverRoadSupports){
        if(!GM.bTunnelLocalGeo)Relief=GM.OpenSurveys.FindRef(Id);
        Focus=GM.ReliefFocus.FindRef(Id);
        if(const auto* PC=GM.GetWorld()->GetFirstPlayerController())if(PC->GetPawn())Focus=FVector2D(PC->GetPawn()->GetActorLocation());
        if(const auto* Objects=GM.ObjectTiles.Find(Id))RampCuts=Objects->RampCuts;
        if(const auto* Cuts=GM.BoreCuts.Find(Id))Bores=*Cuts;
        const int32 Side=TileGrid-1,X0=Id%TileWidth*Side,Y0=Id/TileWidth*Side;
        const int32 Halo=FMath::Max(4,FMath::CeilToInt32(190./(RegionSize*100./(GridN-1)))+2);
        for(int32 Y=FMath::Max(0,Y0-Halo);Y<=FMath::Min(GridN-2,Y0+Side+Halo);++Y)
            for(int32 X=FMath::Max(0,X0-Halo);X<=FMath::Min(GridN-2,X0+Side+Halo);++X){
                const FIntPoint Key(X,Y);
                const auto* Patch=GM.TransportGrade.Find(Key);
                if(!Patch)Patch=Replacement&&Replacement->Changed.Contains(Key)?Replacement->Cells.Find(Key):GM.LocalRoadGrade.Find(Key);
                if(Patch)Cells.Add(Key,*Patch);
            }
    }
    FVector2D TileCenter(int32 Id)const{
        return {(.5-(Id/TileWidth+.5)/TileWidth)*RegionSize*100.,((Id%TileWidth+.5)/TileWidth-.5)*RegionSize*100.};
    }
    const NRFormation::FCell* GroundCell(FIntPoint Key)const{
        if(const auto* Row=Cells.Find(Key))return Row;
        return Detail?Detail->Find(Key):nullptr;
    }
    double GroundHeight(double North,double East,bool=false)const{
        const double U=FMath::Clamp(East/(RegionSize*100.)+.5,0.,1.)*(GridN-1);
        const double V=FMath::Clamp(.5-North/(RegionSize*100.),0.,1.)*(GridN-1);
        const int32 X=FMath::Min(int32(U),GridN-2),Y=FMath::Min(int32(V),GridN-2),I=Y*GridN+X;
        const double A=U-X,B=V-Y;
        if(const auto* Cell=GroundCell({X,Y}))return Cell->At(A,B);
        const double H=Datum[I],R=Datum[I+1],S=Datum[I+GridN],D=Datum[I+GridN+1];
        return ((A+B<=1.?H+(R-H)*A+(S-H)*B:D+(S-D)*(1.-A)+(R-D)*(1.-B))-ReferenceHeight)*100.;
    }
    FVector TerrainVertex(int32 X,int32 Y)const{
        const double North=(.5-double(Y)/(GridN-1))*RegionSize*100.,East=(double(X)/(GridN-1)-.5)*RegionSize*100.;
        return {North,East,GroundHeight(North,East)};
    }
    #include "NROpenRefinement.inl"
    FTerrainPacked Build(bool bWorker=false){
        FTerrainPacked Packed;
        if(bWorker)Packed.Detail=Detail=Refine();
        #include "NRTerrainGeometry.inl"
        FNRMeshData::Pack(MoveTemp(Data),Packed.Surface,bNear&&BridgeSupport.I.IsEmpty());
        FNRMeshData::Pack(MoveTemp(BridgeSupport),Packed.Support,bNear);
        Packed.Support.bSectionVisible=false;
        return Packed;
    }
};
struct ANRGameMode::FTerrainWork {
    int32 Section;
    bool bNear,bDiscard=false,bCarved=false;
    double Started=0.;
    TWeakObjectPtr<UProceduralMeshComponent> Original,Staged;
    TFuture<FTerrainPacked> Future;
    FTerrainWork(ANRGameMode& GM,int32 Id,bool Near,const NRFormation::FResult* Replacement)
        :Section(Id),bNear(Near),Started(FPlatformTime::Seconds()),Original(GM.TerrainTiles.FindRef(Id)){
        Future=Async(EAsyncExecution::ThreadPool,[Job=FTerrainBake(GM,Id,Near,Replacement)]() mutable {return Job.Build(true);});
    }
    void Drop(){
        if(auto* M=Staged.Get())if(auto* A=M->GetOwner())A->Destroy();
        Staged.Reset();
    }
    // A staged component is registered with collision disabled. A non-null
    // body setup is installed by the async completion, never by a trace here.
    bool Ready(ANRGameMode& GM){
        if(Future.IsValid()){
            if(!Future.IsReady())return false;
            auto Output=Future.Get();Future=TFuture<FTerrainPacked>();
            if(!bDiscard&&Original.Get()==GM.TerrainTiles.FindRef(Section).Get()){
                bCarved=Output.bCarved;
                Staged=GM.AttachTerrain(Output,Section,bNear,true);
                Started=FPlatformTime::Seconds();
            }
        }
        if(bDiscard||!Staged.IsValid()||Original.Get()!=GM.TerrainTiles.FindRef(Section).Get()){Drop();return true;}
        if(!bNear||Staged->ProcMeshBodySetup)return true;
        if(FPlatformTime::Seconds()-Started<25.)return false;
        UE_LOG(LogTemp,Warning,TEXT("NightRelay terrain cook incomplete, preserving previous support | %d"),Section);
        Drop();return true;
    }
};
bool ANRGameMode::ValidTerrainRequest(int32 Section)const{
    return GridN>=2&&TileGrid>=2&&TileWidth>0&&Section>=0&&Section<TileWidth*TileWidth&&
        Heights.Num()==GridN*GridN&&RegionSize>0.&&(TileGrid-1)*TileWidth==GridN-1;
}
UProceduralMeshComponent* ANRGameMode::AttachTerrain(FTerrainPacked& Packed,int32 Section,bool bNear,bool bStaged){
    if(!GetWorld()||Packed.Surface.ProcIndexBuffer.IsEmpty())return nullptr;
    auto* Holder=GetWorld()->SpawnActor<AActor>();if(!Holder)return nullptr;
    auto* M=NewObject<UProceduralMeshComponent>(Holder);Holder->SetRootComponent(M);Holder->AddInstanceComponent(M);
    M->SetCanEverAffectNavigation(false);M->SetCastShadow(false);M->SetCollisionProfileName(TEXT("BlockAll"));
    M->ComponentTags.Add(TEXT("NRDriveTerrain"));
    M->SetCollisionEnabled(ECollisionEnabled::NoCollision);M->SetVisibility(!bStaged);M->RegisterComponent();
    M->bUseAsyncCooking=bStaged&&bNear;
    if(Packed.Detail)NewOpenHeights.Add(M,MoveTemp(Packed.Detail));
    M->SetProcMeshSection(0,Packed.Surface);
    if(!Packed.Support.ProcIndexBuffer.IsEmpty())M->SetProcMeshSection(1,Packed.Support);
    if(SurfaceMaterial)M->SetMaterial(0,SurfaceMaterial);
    UE_LOG(LogTemp,Display,TEXT("NightRelay terrain tile built | section %d near=%d verts=%d tris=%d async=%d"),
        Section,int32(bNear),Packed.Surface.ProcVertexBuffer.Num(),Packed.Surface.ProcIndexBuffer.Num()/3,int32(bStaged));
    return M;
}
void ANRGameMode::ClearTerrainBakes(){
    if(TerrainWork)TerrainWork->Drop();
    if(FormationWork)FormationWork->Drop();
    TerrainWork.Reset();FormationWork.Reset();TerrainRequests.Reset();
}
bool ANRGameMode::TerrainBakePending(int32 Section,bool bNear)const{
    if(const auto* Q=TerrainRequests.Find(Section))return !bNear||*Q;
    return TerrainWork&&TerrainWork->Section==Section&&!TerrainWork->bDiscard&&(!bNear||TerrainWork->bNear);
}
void ANRGameMode::RequestTerrainBake(int32 Section,bool bNear,bool bRebuild){
    if(!ValidTerrainRequest(Section))return;
    if(!bRebuild&&TerrainBakePending(Section,bNear))return;
    // Coalesce all invalidations that arrive while the old collider is in use.
    if(TerrainWork&&TerrainWork->Section==Section)TerrainWork->bDiscard=true;
    TerrainRequests.FindOrAdd(Section)|=bNear||(TerrainTiles.Contains(Section)&&!FarTerrain.Contains(Section));
}
void ANRGameMode::PumpTerrainBakes(){
    if(!GetWorld())return;
    if(TerrainWork){
        auto& Job=*TerrainWork;
        if(!Job.Ready(*this))return;
        if(auto* NewMesh=Job.Staged.Get()){
            const bool bWasReady=TerrainTiles.Contains(Job.Section);
            TArray<NRFormation::FRider> Riders;
            if(bWasReady&&Job.bNear)SnapshotRoadRiders(Riders,nullptr);
            InstallTerrain(Job.Section,Job.bNear,NewMesh,Job.bCarved);
            if(bWasReady){
                if(Job.bNear)RefitRoadRiders(Riders,false);
                InvalidateCompositeSection(Job.Section,true);
            }
        }else if(!Job.bDiscard&&!TerrainTiles.Contains(Job.Section)){
            TerrainRequests.FindOrAdd(Job.Section)|=Job.bNear;
        }
        TerrainWork.Reset();return;
    }
    if(TerrainRequests.IsEmpty()||FormationWork)return;
    const auto* PC=GetWorld()->GetFirstPlayerController();
    const auto* P=PC?static_cast<APawn*>(PC->GetPawn()):nullptr;
    const FVector2D Origin=P?FVector2D(P->GetActorLocation()):FVector2D::ZeroVector;
    double Best=DBL_MAX;int32 Next=INDEX_NONE;
    for(const auto& Pair:TerrainRequests){
        const double Rank=(Pair.Value?0.:1.e15)+FVector2D::DistSquared(TileCenter(Pair.Key),Origin);
        if(Rank<Best){Best=Rank;Next=Pair.Key;}
    }
    if(Next==INDEX_NONE)return;
    const bool Near=TerrainRequests.FindRef(Next);TerrainRequests.Remove(Next);
    if(ValidTerrainRequest(Next))TerrainWork=MakeShared<FTerrainWork>(*this,Next,Near,nullptr);
}
