// Late map deliveries can modify both sides of a page boundary. Build
// against a temporary read-through height view and switch the complete
// group only when the terrain, collision and dependent paving are ready.
#include "NRRoadRiders.inl"
namespace NRFormation {
inline void DropPrepared(const TWeakObjectPtr<UProceduralMeshComponent>& Entry){
    if(auto* Mesh=Entry.Get())if(auto* Actor=Mesh->GetOwner())Actor->Destroy();
}
inline bool CrossesChange(const FPaving& Batch,const FResult& Result,const FSurvey& Map){
    const double Half=Map.Extent;
    for(const auto& Item:Batch.Roads){
        const auto& B=Item.Bounds;
        const int32 Left=FMath::Max(0,FMath::FloorToInt((B.Min.Y+Half)/Map.Step));
        const int32 Right=FMath::Min(Map.Grid-2,FMath::FloorToInt((B.Max.Y+Half)/Map.Step));
        const int32 Top=FMath::Max(0,FMath::FloorToInt((Half-B.Max.X)/Map.Step));
        const int32 Bottom=FMath::Min(Map.Grid-2,FMath::FloorToInt((Half-B.Min.X)/Map.Step));
        for(int32 Y=Top;Y<=Bottom;++Y)for(int32 X=Left;X<=Right;++X)
            if(Result.Changed.Contains(FIntPoint(X,Y)))return true;
    }
    return false;
}
}
void ANRGameMode::BeginRoadPublication(int32 Section,NRFormation::FResult&& Result){
    auto& State=*RoadFormation;
    State.Installed.RemoveAll([](const auto& B){return !B.Mesh.IsValid();});
    State.Next=MakeUnique<NRFormation::FPublication>();
    auto& Stage=*State.Next;Stage.Delivery=Section;
    Stage.Result=MoveTemp(Result);
    for(const int32 SectionOwner:Stage.Result.Owners)if(TerrainTiles.Contains(SectionOwner))Stage.TerrainQueue.Add(SectionOwner);
}
void ANRGameMode::CancelRoadPublication(){
    if(FormationWork){FormationWork->Drop();FormationWork.Reset();}
    if(!RoadFormation||!RoadFormation->Next)return;
    auto& State=*RoadFormation;
    for(const auto& Pair:State.Next->Surfaces)NRFormation::DropPrepared(Pair.To);
    for(const auto& Pair:State.Next->Paving)NRFormation::DropPrepared(Pair.To);
    NRFormation::DropPrepared(State.Prepared);
    State.Prepared.Reset();State.Next.Reset();State.bCollect=false;
}
void ANRGameMode::SwapRoadSamples(NRFormation::FResult& Result){
    // Each member of Changed lives on exactly one side of the swap, or
    // on both sides if it already had a graded predecessor. No float copies.
    for(const FIntPoint K:Result.Changed){
        auto* Incoming=Result.Cells.Find(K);
        auto* Current=LocalRoadGrade.Find(K);
        if(Incoming&&Current){Swap(*Current,*Incoming);continue;}
        if(Incoming){
            LocalRoadGrade.Add(K,MoveTemp(*Incoming));Result.Cells.Remove(K);
        }else if(Current){
            Result.Cells.Add(K,MoveTemp(*Current));LocalRoadGrade.Remove(K);
        }
    }
}
void ANRGameMode::PrepareRoadPublication(){
    using namespace NRRoadRuntime;
    auto& State=*RoadFormation;auto& Stage=*State.Next;
    auto Retry=[&](){
        State.Pending.AddUnique(Stage.Delivery);
        CancelRoadPublication();
    };
    // An LOD promotion, a river cut or a completed portal can have
    // replaced a mesh since the previous frame. Rebuild just that member.
    for(int32 I=Stage.Surfaces.Num()-1;I>=0;--I){
        const auto& Pair=Stage.Surfaces[I];
        if(Pair.To.IsValid()&&Pair.From.Get()==TerrainTiles.FindRef(Pair.Section).Get()&&
           Pair.Near!=FarTerrain.Contains(Pair.Section))continue;
        NRFormation::DropPrepared(Pair.To);
        Stage.Surfaces.RemoveAtSwap(I,1,EAllowShrinking::No);
    }
    if(FormationWork){
        if(!FormationWork->Ready(*this))return;
        auto& Job=*FormationWork;
        if(Job.Staged.IsValid()&&Job.Original.IsValid()&&Job.bNear!=FarTerrain.Contains(Job.Section)){
            Stage.Surfaces.Add({Job.Original,Job.Staged,Job.Section,Job.bNear,Job.bCarved});
        }else Job.Drop();
        FormationWork.Reset();
        return;
    }
    for(const int32 SectionOwner:Stage.Result.Owners){
        if(!TerrainTiles.Contains(SectionOwner)||Stage.TerrainQueue.Contains(SectionOwner))continue;
        if(!Stage.Surfaces.ContainsByPredicate([&](const auto& P){return P.Section==SectionOwner;}))
            Stage.TerrainQueue.Add(SectionOwner);
    }
    if(!Stage.TerrainQueue.IsEmpty()){
        const int32 Section=Stage.TerrainQueue.Pop(EAllowShrinking::No);
        auto* Existing=TerrainTiles.FindRef(Section).Get();
        if(!IsValid(Existing))return;
        const bool Near=!FarTerrain.Contains(Section);
        if(!ValidTerrainRequest(Section)){Retry();return;}
        // Overlay only changed samples in the immutable worker view. Live
        // actors continue to use the old grade until the whole group commits.
        FormationWork=MakeShared<FTerrainWork>(*this,Section,Near,&Stage.Result);
        return;
    }
    // Replay only visible ground batches intersecting a changed cell.
    // The deck and tunnel components are never part of this list.
    const auto Deadline=FPlatformTime::Seconds()+.0014;
    bool Swapped=false,Failed=false;
    const int32 FirstBatch=Stage.NextPaving;
    while(Stage.NextPaving<State.Installed.Num()){
        if(Stage.NextPaving!=FirstBatch&&FPlatformTime::Seconds()>Deadline)break;
        const auto& Batch=State.Installed[Stage.NextPaving++];
        if(!Batch.Mesh.IsValid()||!NRFormation::CrossesChange(Batch,Stage.Result,*State.Source))continue;
        const auto* Tile=ObjectTiles.Find(Batch.Owner);
        if(!Tile||!Tile->RoadVisuals.Contains(Batch.Mesh))continue;
        if(!Swapped){SwapRoadSamples(Stage.Result);Swapped=true;}
        FBatch Pieces;
#if !UE_BUILD_SHIPPING
        Pieces.bContactAudit=FApp::IsUnattended()&&FParse::Param(FCommandLine::Get(),TEXT("NRCityPavingCrossfall"))&&
            !FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_SAVE_DIR")).IsEmpty()&&
            !FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_WORLD_DIR")).IsEmpty();
#endif
        auto Height=[&](FVector2D XY){return GroundHeight(XY.X,XY.Y);};
        for(const auto& Saved:Batch.Roads){
            FSpan Road;
            if(!Road.Read(Saved.Row.Pin())||Road.Deck||Road.Tube||CorridorGraph.OwnsRow(Road.SourceKey))continue;
            FDeck Builder{Road,Pieces,Height};
            Builder.bLocalGroundDetail=!Road.Foot&&!Road.Sidewalk;
            Builder.Corridors=&CorridorGraph;
            Builder.bNoMedianOrange=DividedMedianNoOrange.Contains(Road.SourceKey);
            Builder.MedianSide=DividedMedianSide.FindRef(Saved.Row.Pin().Get());
            const int32 Asphalt=Pieces.Asphalt.I.Num(),Concrete=Pieces.Concrete.I.Num(),Paint=Pieces.Paint.I.Num();
            Builder.Surface(Saved.Steps,Saved.Columns);
            if(!Road.Steps&&State.Source->Step>=185.){
                NRImprint::Drape(Pieces.Asphalt,Asphalt,GridN,RegionSize*100.,LocalRoadGrade,Height,&TransportGrade);
                NRImprint::Drape(Pieces.Concrete,Concrete,GridN,RegionSize*100.,LocalRoadGrade,Height,&TransportGrade);
                if(Pieces.Paint.I.Num()>Paint)NRImprint::Drape(Pieces.Paint,Paint,GridN,RegionSize*100.,LocalRoadGrade,Height,&TransportGrade);
            }
#if !UE_BUILD_SHIPPING
            Pieces.NoteContact(Road,TEXT("running-surface"),Asphalt,Pieces.Asphalt.I.Num(),Pieces.AsphaltRuns);
#endif
            if(Road.Foot)Builder.Treads();
        }
        if(!Pieces.Count())continue;
        Pieces.ConformGround(CorridorGraph);
        if(!Pieces.HasFaces())continue;
        auto* Mesh=Pieces.Publish(GetWorld(),SurfaceMaterial,true,CityAsphaltMaterial.Get());
        if(!Mesh){Failed=true;break;}
        Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);Mesh->SetVisibility(false);
        Mesh->ComponentTags.AddUnique(TEXT("NRDriveTerrain"));
        if(!Pieces.Asphalt.I.IsEmpty())Mesh->ComponentTags.Add(TEXT("NRGroundPaving"));
        Stage.Paving.Add({Batch.Mesh,Mesh,Batch.Owner,false});
    }
    if(Swapped)SwapRoadSamples(Stage.Result);
    if(Failed){Retry();return;}
    if(Stage.NextPaving>=State.Installed.Num())PublishRoadFormation();
}
void ANRGameMode::PublishRoadFormation(){
    auto& State=*RoadFormation;auto& Stage=*State.Next;
    TArray<NRFormation::FRider> Riders;
    SnapshotRoadRiders(Riders,&Stage.Result.Changed);
    // Read current materials at publication; a higher-resolution image
    // may have arrived since this group began cooking.
    SwapRoadSamples(Stage.Result);
    if(!Stage.Result.Bridges.IsEmpty())FlatBridgeDatums=Stage.Result.Bridges;
    for(const int32 SectionOwner:Stage.Result.Owners)GradedSections.Add(SectionOwner);
    for(const auto& Pair:Stage.Surfaces){
        auto* From=Pair.From.Get();auto* To=Pair.To.Get();
        if(!From||!To)continue;
        To->SetMaterial(0,From->GetMaterial(0));
        if(PendingPhotoMesh.Get()==From&&PendingPhoto.Section==Pair.Section)PendingPhotoMesh=To;
        const auto Profile=From->GetCollisionEnabled();
        From->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        if(Pair.Near)To->SetCollisionEnabled(Profile);
        To->SetVisibility(true);
        if(Pair.bCarved)RiverBedsApplied.Add(Pair.Section);else RiverBedsApplied.Remove(Pair.Section);
        CommitOpenHeights(Pair.Section,To);
        TerrainTiles.Add(Pair.Section,To);
        NRFormation::DropPrepared(Pair.From);
    }
    TMap<TWeakObjectPtr<UProceduralMeshComponent>,TWeakObjectPtr<UProceduralMeshComponent>> Replaced;
    for(const auto& Pair:Stage.Paving){
        auto* Tile=ObjectTiles.Find(Pair.Section);
        const int32 Index=Tile?Tile->RoadVisuals.IndexOfByKey(Pair.From):INDEX_NONE;
        if(Index==INDEX_NONE||!Pair.From.IsValid()||!Pair.To.IsValid()){
            NRFormation::DropPrepared(Pair.To);continue;
        }
        Pair.From->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Pair.To->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);Pair.To->SetVisibility(true);
        Tile->RoadVisuals[Index]=Pair.To;
        Replaced.Add(Pair.From,Pair.To);
    }
    if(!Replaced.IsEmpty())for(auto& Copy:State.Installed)
        if(const auto* NewMesh=Replaced.Find(Copy.Mesh))Copy.Mesh=*NewMesh;
    for(const auto& Pair:Replaced)NRFormation::DropPrepared(Pair.Key);
    // Surface batches that are still hidden were sampled on the previous
    // field. Restart only those which cross this terrain publication.
    for(auto& Pair:ObjectTiles){
        auto& T=Pair.Value;
        if(!T.Replacement||!T.RoadStaged)continue;
        if(Stage.Result.Owners.Contains(Pair.Key)||T.Replacement->Replay.ContainsByPredicate(
            [&](const NRFormation::FPaving& B){return NRFormation::CrossesChange(B,Stage.Result,*State.Source);})){
            RestartRoadReplacement(T);
        }
    }
    RefitRoadRiders(Riders,false);
    if(Stage.Result.Owners.Contains(NearPhotoVisibleSection)&&NearPhotoMesh.IsValid()){
        NearPhotoMesh->GetOwner()->Destroy();NearPhotoMesh.Reset();
        NearPhotoVisible=FIntPoint(-1,-1);NearPhotoVisibleSection=INDEX_NONE;
        NearPhotoId.Reset();NearPhotoCredit.Reset();NextNearPhoto=0.;NearPhotoCheckAt=0.;
    }
    if(!Stage.Surfaces.IsEmpty()||!Replaced.IsEmpty()){
        ++GroundMeshRevision;++PavingGeneration;PavingPublishedAt=FPlatformTime::Seconds();
        FixtureDeckChanged=PavingPublishedAt;
        for(const auto& Pair:Stage.Surfaces)InvalidateCompositeSection(Pair.Section,true);
    }
    State.Next.Reset();
    Viaducts.Dirty=true;
}
