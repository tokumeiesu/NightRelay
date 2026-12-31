// One active graph, one replacement at most. Only the game thread registers
// components. Source changes invalidate the draft, never live collision.
void ANRGameMode::CancelCorridorWork(){
    if(CorridorWork){
        auto& W=*CorridorWork;
        W.Survey->Cancelled.store(true);
        // A pending worker never owns actors. Upload begins after Get().
        if(!W.Job.IsValid())W.Survey->CorridorGraph.DestroyMeshes();
        CorridorWork.Reset();
    }
    ++CorridorInputRevision;bSurveyReady=false;NextSurveyAt=RetryCorridorAfter=0.;
}
bool ANRGameMode::BuildCorridorGraph(){
    if(NRCorridorBuild::CVarCorridorV2.GetValueOnGameThread()==0){
        CancelCorridorWork();CorridorGraph.Reset();return true;
    }
    if(bSurveyReady){bSurveyReady=false;return true;}
    if(ObjectTiles.IsEmpty()||TileWidth<1||RegionSize<10.||!GetWorld())return false;
    if(CorridorWork||FPlatformTime::Seconds()<NextSurveyAt)return false;
    if(CorridorGraph.bBuilt&&RoadFormation&&
       (RoadFormation->Next||RoadFormation->Job.IsValid()||!RoadFormation->Pending.IsEmpty()))return false;
    CorridorWork=MakeShared<FCorridorWork>(*this);
    return false;
}
void ANRGameMode::PumpCorridorWork(){
    if(!CorridorWork||!GetWorld())return;
    auto& W=*CorridorWork;auto& Build=*W.Survey;
    const double Now=FPlatformTime::Seconds();
    const bool Changed=W.Revision!=CorridorInputRevision;
    if(W.Job.IsValid()){
        if(Changed)Build.Cancelled.store(true);
        if(!W.Job.IsReady())return;
        const bool OK=W.Job.Get();W.Job=TFuture<bool>();
        if(!OK||Changed){
            CorridorWork.Reset();NextSurveyAt=Now+.25;return;
        }
        W.Started=Now;
    }
    if(Changed){
        Build.CorridorGraph.DestroyMeshes();
        CorridorWork.Reset();NextSurveyAt=Now+.25;return;
    }
    auto Abandon=[&](){
        Build.CorridorGraph.DestroyMeshes();CorridorWork.Reset();
        NextSurveyAt=FPlatformTime::Seconds()+2.;
    };
    int32 Uploaded=0;
    const int32 VertexBudget=FMath::RoundToInt(FMath::Lerp(80000.,34000.,Pacing.Pressure));
    const double UploadUntil=Now+Pacing.Slice(.002,.00063);
    while(W.Upload<Build.Chunks.Num()&&Uploaded<VertexBudget){
        auto& Chunk=Build.Chunks[W.Upload++];
        if(Chunk.Data.ProcIndexBuffer.IsEmpty())continue;
        auto* Holder=GetWorld()->SpawnActor<AActor>();
        if(!Holder){Abandon();return;}
        auto* Mesh=NewObject<UProceduralMeshComponent>(Holder);
        Holder->SetRootComponent(Mesh);Holder->AddInstanceComponent(Mesh);
        Mesh->SetCanEverAffectNavigation(false);Mesh->SetCastShadow(Chunk.Surface!=4);
        Mesh->SetCollisionProfileName(TEXT("BlockAll"));Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Mesh->bUseComplexAsSimpleCollision=true;Mesh->bUseAsyncCooking=Chunk.Data.bEnableCollision;
        Mesh->SetVisibility(false);Mesh->ComponentTags.Add(TEXT("NRCorridorMesh"));
        Mesh->ComponentTags.Add(TEXT("NRRoadDraft"));Mesh->ComponentTags.Add(TEXT("NRRoadDeck"));
        UMaterialInterface* Material=nullptr;
        if(Chunk.Surface==0){
            Mesh->ComponentTags.Add(TEXT("NRPhysicalPavement"));
            Material=CityAsphaltMaterial.Get();
            if(!Material)Material=NamedMaterial(TEXT("M_NRAsphalt"));
        }else Material=NamedMaterial(Chunk.Surface==4?TEXT("M_NRPortrait"):TEXT("M_NRStreetKit"));
        Mesh->SetMaterial(0,Material?Material:SurfaceMaterial.Get());
        Mesh->RegisterComponent();
        Mesh->SetProcMeshSection(0,Chunk.Data);
        if(Chunk.Data.bEnableCollision)W.Physics.Add(Mesh);
        Build.CorridorGraph.Meshes.Add(Mesh);
        TrafficRuntime.LaneDecks().Publish(Mesh,Chunk.Lanes);
        TrafficRuntime.LaneDecks().PublishParapets(Mesh,Chunk.Rails);
        Uploaded+=Chunk.Data.ProcVertexBuffer.Num();
        Chunk=FCitySurvey::FChunk{};
        if(FPlatformTime::Seconds()>=UploadUntil)break;
    }
    if(Uploaded||W.Upload<Build.Chunks.Num())return;
    for(const auto& Entry:W.Physics){
        auto* M=Entry.Get();
        if(!M||!M->ProcMeshBodySetup){
            if(!M||Now-W.Started>45.)Abandon();
            return;
        }
    }
    if(RoadFormation&&RoadFormation->Next)return;
    TSet<int32> Refresh;
    for(const auto& Pair:TransportFingerprints)
        if(!Build.Fingerprints.Contains(Pair.Key)||Build.Fingerprints.FindRef(Pair.Key)!=Pair.Value)Refresh.Add(Pair.Key);
    for(const auto& Pair:Build.Fingerprints)
        if(!TransportFingerprints.Contains(Pair.Key)||TransportFingerprints.FindRef(Pair.Key)!=Pair.Value)Refresh.Add(Pair.Key);
    for(const auto& Cut:BoreCuts)Refresh.Add(Cut.Key);
    TransportFingerprints=MoveTemp(Build.Fingerprints);
    TArray<NRFormation::FRider> Riders;SnapshotRoadRiders(Riders,nullptr);
    for(const auto& Entry:W.Physics)Entry->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
    for(const auto& Entry:Build.CorridorGraph.Meshes)if(auto* M=Entry.Get()){
        M->ComponentTags.Remove(TEXT("NRRoadDraft"));M->SetVisibility(true);
    }
    auto Old=MoveTemp(CorridorGraph);
    CorridorGraph=MoveTemp(Build.CorridorGraph);
    TransportGrade=MoveTemp(Build.TransportGrade);
    TransportSections=MoveTemp(Build.TransportSections);
    ++MapStructureSerial;
    ApplyTransportTerrain(MoveTemp(Refresh));
    IndexClearanceDecks({});
    for(const auto& Axis:Build.RailLimits)if(!Axis.bBridge)
        ReserveStreet(Axis.A,Axis.B,Axis.HalfGauge+116.,37.);
    Old.DestroyMeshes();
    RefitRoadRiders(Riders,false);
    // Discard numeric indexes and the previous surface off the game thread.
    // Mesh owners have already been detached on the game thread.
    Async(EAsyncExecution::ThreadPool,[Retired=MoveTemp(Old),Done=W.Survey]()mutable{
        Retired.OwnedRows.Empty();Done.Reset();
    });
    CorridorWork.Reset();bSurveyReady=true;RetryCorridorAfter=0.;
    UE_LOG(LogTemp,Display,TEXT("NightRelay road network committed | revision=%u sections=%d"),
        CorridorGraph.LayoutRevision,CorridorGraph.Meshes.Num());
}

// The fixture importer and the road importer can finish in either order.
// A slow neighbour may contain the other half of the viaduct. Poll tiny
// receipts off-thread even when the camera hasn't moved between pages.
void ANRGameMode::RefreshRailInputs(double Now){
    if(CenterX<0||CenterY<0||TileWidth<=0||TileWidth>64||!GroundGameplayReady())return;
    if(!bDeckWindowIndexed||CorridorWork||!CorridorGraph.bBuilt||bEarthLanding)return;
    const FIntPoint Center(CenterX,CenterY);
    if(RailReceipts.IsValid()){
        if(!RailReceipts.IsReady())return;
        const auto Found=RailReceipts.Get();RailReceipts=TFuture<TMap<FIntPoint,FString>>();
        if(RailReceiptCenter!=Center||RailReceiptSpan!=TileWidth){RailPollAt=RailRebuildAt=0.;return;}
        bool Changed=false;
        for(const auto& Entry:Found){
            const auto* Old=CorridorGraph.TramTiles.Find(Entry.Key);
            if(!Old||Old->Receipt!=Entry.Value){Changed=true;break;}
        }
        if(!Changed)return;
        // Do not invalidate a moving car, an occupied cabin or a train picking up
        // passengers halfway through a station stop.
        if(Now<RailRebuildAt||TransitScene.IsRiding()||InsideBuilding()||IsMapBusy())return;
        RoadFixtureStamp=FDateTime();RoadFixtureRecheckAt=0.;bRoadFixtureHasFocus=false;
        bDeckWindowIndexed=false;bSurveyReady=false;Viaducts.Dirty=true;
        ++CorridorInputRevision;
        NextSurveyAt=Now+.35;RetryCorridorAfter=NextSurveyAt;
        RailRebuildAt=Now+13.;
        return;
    }
    if(Now<RailPollAt&&RailReceiptCenter==Center&&RailReceiptSpan==TileWidth)return;
    RailReceiptCenter=Center;RailReceiptSpan=TileWidth;RailPollAt=Now+5.5;
    const auto Root=FPaths::Combine(WorldDir(),TEXT("road-fixtures-v1"));
    RailReceipts=Async(EAsyncExecution::ThreadPool,[Center,Span=TileWidth,Root]{
        TMap<FIntPoint,FString> Result;
        auto& FS=IFileManager::Get();
        for(int32 Y=0;Y<Span;++Y)for(int32 X=0;X<Span;++X){
            const FIntPoint K((Center.X+X-Span/2+16384)%16384,Center.Y+Y-Span/2);
            const auto File=FPaths::Combine(Root,FString::Printf(TEXT("14-%d-%d.json.sha256"),K.X,K.Y));
            const int64 Size=FS.FileSize(*File);FString Receipt;
            if(Size<64||Size>128||!FFileHelper::LoadFileToString(Receipt,*File))continue;
            Receipt.TrimStartAndEndInline();
            if(NRStreetPages::IsDigest(Receipt))Result.Add(K,MoveTemp(Receipt));
        }
        return Result;
    });
}
