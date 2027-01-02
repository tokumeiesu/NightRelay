// Publish the bed, water renderer and swim broad phase in the same game-thread
// handoff. A superseded collision cook can never put an older water sheet back.
void ANRGameMode::CommitWater(int32 Section,UProceduralMeshComponent* Mesh){
    TSharedPtr<FWaterBuild> Ready;
    StagedWater.RemoveAndCopyValue(Mesh,Ready);
    for(auto It=StagedWater.CreateIterator();It;++It)if(!It.Key().IsValid())It.RemoveCurrent();
    if(auto* Old=WaterVisualActors.Find(Section)){
        if(IsValid(Old->Get()))Old->Get()->Destroy();
        WaterVisualActors.Remove(Section);
    }
    WaterPatches.RemoveAll([](const FWaterPatch& A){
        return !A.Component.IsValid()||!IsValid(A.Component->GetOwner());
    });
    AppliedWater.Remove(Section);
    if(!Ready)return;
    AppliedWater.Add(Section,Ready->Stamp);
    if(Ready->Surface.ProcIndexBuffer.IsEmpty())return;
    auto* M=MakeMesh(GetWorld());
    if(!M){AppliedWater.Remove(Section);return;}
    M->SetCanEverAffectNavigation(false);M->SetCastShadow(false);
    M->ComponentTags.Add(TEXT("NRWaterVisual"));
    M->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    M->SetProcMeshSection(0,Ready->Surface);
    if(!Ready->Bed.ProcIndexBuffer.IsEmpty()){
        M->SetProcMeshSection(1,Ready->Bed);
        if(SurfaceMaterial)M->SetMaterial(1,SurfaceMaterial);
    }
    static TWeakObjectPtr<UMaterialInterface> Material;
    if(!Material.IsValid())Material=NamedMaterial(TEXT("M_Water"));
    if(Material.IsValid())M->SetMaterial(0,Material.Get());
    else if(SurfaceMaterial)M->SetMaterial(0,SurfaceMaterial);
    Ready->Lookup.Component=M;Ready->Lookup.Slot=0;
    WaterPatches.Add(MoveTemp(Ready->Lookup));
    WaterVisualActors.Add(Section,M->GetOwner());
}
void ANRGameMode::UpdateWaterVisual(){
    const double Now=FPlatformTime::Seconds();
    if(bEarthPreview||!HasTerrain()||CenterX<0||TileWidth<1||Now<WaterVisualNext)return;
    if(RoadFormation&&RoadFormation->bCollect)return;
    WaterVisualNext=Now+2.5;
    const auto* PC=GetWorld()->GetFirstPlayerController();
    const FVector Pos=PC&&PC->GetPawn()?PC->GetPawn()->GetActorLocation():StartPosition;
    const FVector2D Velocity=DriveStreamVelocity();
    const double Half=RegionSize*50./TileWidth;
    TArray<NRWaterStream::Rank,TInlineAllocator<25>> Queue;
    for(const auto& Pair:TerrainTiles){
        const int32 Section=Pair.Key;
        if(!Pair.Value||TerrainBakePending(Section,!FarTerrain.Contains(Section)))continue;
        const auto Center=TileCenter(Section);
        Queue.Add(NRWaterStream::rank(Pos.X,Pos.Y,Velocity.X,Velocity.Y,Center.X,Center.Y,Half,Section));
    }
    Queue.Sort(NRWaterStream::first);
    const FString Dir=FPaths::Combine(WorldDir(),TEXT("water-visual-v1"));
    for(const auto& Entry:Queue){
        const int32 Section=Entry.section;
        const int32 TX=(CenterX+Section%TileWidth-TileWidth/2+16384)%16384,TY=CenterY+Section/TileWidth-TileWidth/2;
        const FString File=FPaths::Combine(Dir,FString::Printf(TEXT("14-%d-%d.json"),TX,TY));
        const auto Stat=IFileManager::Get().GetStatData(*File);
        if(!Stat.bIsValid||Stat.FileSize<=0||Stat.FileSize>=4*1024*1024)continue;
        if(const auto* Applied=AppliedWater.Find(Section))if(*Applied==Stat.ModificationTime)continue;
        RequestTerrainBake(Section,!FarTerrain.Contains(Section),true);
        WaterVisualNext=Now+.34;
        break;
    }
}
