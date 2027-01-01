// Upgrading a live map section must not remove a driveable floor while
// the replacement is waiting for terrain, a tile budget, or its last span.
// Only the old visual list participates in traces, paint and street queries.
void ANRGameMode::FRoadReplacement::Discard(){
    for(const auto& Piece:Pieces)if(auto* Mesh=Piece.Mesh.Get()){
        if(auto* MeshOwner=Mesh->GetOwner())MeshOwner->Destroy();
    }
    Pieces.Reset();Replay.Reset();Cuts.Reset();RetryAt=0.;Failed=false;
}
void ANRGameMode::BeginRoadReplacement(FObjectTile& Tile,const TArray<TSharedPtr<FJsonValue>>& Rows,bool NeedsTunnel){
    if(!Tile.Replacement&&Tile.RoadVisuals.ContainsByPredicate([](const auto& M){return M.IsValid();})){
        Tile.Replacement=MakeShared<FRoadReplacement>();
        auto& State=*Tile.Replacement;
        State.VisibleRows=MoveTemp(Tile.Roads);
        State.VisibleDecks=MoveTemp(Tile.PreparedDeckRows);
        State.VisibleCursor=Tile.RoadCursor;
        State.Staged=Tile.RoadStaged;
    }
    if(Tile.Replacement){
        auto& State=*Tile.Replacement;
        State.Discard();State.Incoming=Rows;State.NeedsTunnel=NeedsTunnel;
    }else Tile.RoadVisuals.Reset();
    Tile.Roads=Rows;Tile.RoadStaged=false;Tile.WalkCoverage.Reset();Tile.RoadCursor=0;
}
void ANRGameMode::RestartRoadReplacement(FObjectTile& Tile){
    if(!Tile.Replacement||!Tile.RoadStaged)return;
    auto& Pending=*Tile.Replacement;Pending.Discard();
    Tile.Roads=Pending.Incoming;Tile.WalkCoverage.Reset();Tile.RoadCursor=0;Tile.RoadStaged=false;
    Tile.PreparedDeckRows.Reset();
}
void ANRGameMode::TickRoadReplacements(){
    if(!GetWorld()||bEarthPreview||!HasTerrain()||CorridorWork||!bDeckWindowIndexed||(RoadFormation&&RoadFormation->Next))return;
    const double Now=FPlatformTime::Seconds();
    for(auto& Pair:ObjectTiles){
        auto& T=Pair.Value;
        if(!T.Replacement||!T.RoadStaged||WaitingForFormation(Pair.Key)||Now<T.Replacement->RetryAt)continue;
        if(T.RoadCursor<T.Roads.Num()&&!T.Replacement->Failed)continue;
        if(!TerrainTiles.Contains(Pair.Key)||FarTerrain.Contains(Pair.Key))continue;
        if(InstallRoadReplacement(Pair.Key,T))break;
    }
}
bool ANRGameMode::InstallRoadReplacement(int32 Section,FObjectTile& Tile){
    auto& Next=*Tile.Replacement;
    const double Now=FPlatformTime::Seconds();
    bool HasRoad=false,HasDeck=false,Missing=false;
    for(const auto& Part:Next.Pieces){
        const auto* Mesh=Part.Mesh.Get();
        if(!Mesh){Missing=true;break;}
        HasRoad|=Mesh->ComponentHasTag(TEXT("NRGroundPaving"));
        HasDeck|=Mesh->ComponentHasTag(TEXT("NRRoadDeck"));
    }
    bool OldRoad=false,OldDeck=false;
    for(const auto& Weak:Tile.RoadVisuals)if(const auto* Mesh=Weak.Get()){
        OldRoad|=Mesh->ComponentHasTag(TEXT("NRGroundPaving"));
        OldDeck|=Mesh->ComponentHasTag(TEXT("NRRoadDeck"));
    }
    // A full corridor rebuild can adopt every row that previously lived
    // in this tile. Require an actual surface in that section before
    // accepting the hand-over, not merely ownership of an input pointer.
    bool OnGraph=false;
    if(CorridorGraph.bBuilt&&!CorridorGraph.Meshes.IsEmpty())for(const auto& Row:Tile.Roads){
        if(BoreApproaches.Contains(Row.Get())){HasDeck=true;OnGraph=true;continue;}
        if(!CorridorGraph.OwnsRow(Row.Get()))continue;
        NRRoadRuntime::FSpan Span;
        if(!Span.Read(Row))continue;
        double Z=0.,Gap=0.;
        const auto P=(Span.A+Span.B)*.5;
        const auto* Deck=Span.Deck?CorridorGraph.RaisedPaving.Find(1+FMath::Max(0,Span.Grade)):nullptr;
        if(!(Deck?Deck:&CorridorGraph.Paved)->Sample(P,42.,Z,Gap)&&
           (Span.Deck||BoreFloors.IsEmpty()))continue;
        OnGraph=true;
        if(Span.Deck)HasDeck=true;else HasRoad=true;
        if(HasDeck&&HasRoad)break;
    }
    if(!OnGraph&&BoreCuts.Contains(Section)&&!BoreFloors.IsEmpty()){
        for(const auto& Row:Tile.Roads){
            bool Tunnel=false;
            if(Row.IsValid()&&Row->Type==EJson::Object&&Row->AsObject().IsValid()&&
               Row->AsObject()->TryGetBoolField(TEXT("tunnel"),Tunnel)&&Tunnel){
                OnGraph=HasDeck=true;break;
            }
        }
    }
    if(Next.Failed||Missing||(Next.Pieces.IsEmpty()&&!OnGraph)||(OldRoad&&!HasRoad)||(OldDeck&&!HasDeck)||
       (Next.NeedsTunnel&&Next.Cuts.IsEmpty())){
        // Reject a partial replacement without destroying the live layer.
        Next.Discard();Tile.Roads=MoveTemp(Next.VisibleRows);
        Tile.PreparedDeckRows=MoveTemp(Next.VisibleDecks);
        Tile.RoadStaged=Next.Staged;Tile.RoadCursor=Next.VisibleCursor;
        Tile.Replacement.Reset();
        QueueRoadFormation(Section,Tile.Buildings);
        Viaducts.Dirty=true;bDeckWindowIndexed=false;bSurveyReady=false;++CorridorInputRevision;
        DeckWindowCells.Reset();DeckWindowSeams.Reset();DeckWindowRampRoutes.Reset();DividedMedianSide.Reset();
        SceneRetry.Add(Section,Now+18.);
        return true;
    }
    // A delayed swap may have become unsafe after the request was issued.
    // Keep the live deck while the player, traffic or a pedestrian stands on
    // it. Do not block a replacement for a car passing on the road below.
    auto Occupies=[&](const AActor* Subject){
        if(!IsValid(Subject))return false;
        const auto P=Subject->GetActorLocation();
        for(const auto& Cut:Next.Cuts){
            // The bounding box of a diagonal approach can contain a whole
            // frontage road. Measure to the four actual cut edges instead.
            constexpr double Margin=1200.;
            if(!Cut.overlaps(P.X-Margin,P.Y-Margin,P.X+Margin,P.Y+Margin))continue;
            const FVector2D XY(P);
            bool Inside=true;
            for(int32 I=0;I<4;++I){
                const auto& U=Cut.p[I];const auto& V=Cut.p[(I+1)%4];
                const FVector2D D(V.x-U.x,V.y-U.y),Offset=XY-FVector2D(U.x,U.y);
                Inside&=D.X*Offset.Y>=D.Y*Offset.X;
                const double T=FMath::Clamp(FVector2D::DotProduct(Offset,D)/FMath::Max(1.e-8,D.SizeSquared()),0.,1.);
                if((Offset-D*T).SizeSquared()<=Margin*Margin)return true;
            }
            if(Inside)return true;
        }
        if(!OldDeck)return false;
        const auto High=P+FVector(0.,0.,24.),Low=P-FVector(0.,0.,174.);
        FCollisionQueryParams Params(SCENE_QUERY_STAT(NRHoldDeck),true,Subject);
        for(const auto& Live:Tile.RoadVisuals)if(auto* M=Live.Get()){
            if(!M->ComponentHasTag(TEXT("NRRoadDeck"))||
               !M->Bounds.GetBox().ExpandBy(200.).IsInsideOrOn(P))continue;
            FHitResult H;
            if(M->LineTraceComponent(H,High,Low,Params)&&H.ImpactNormal.Z>.68)return true;
        }
        return false;
    };
    if(OldDeck||!Next.Cuts.IsEmpty()){
        const auto* PC=GetWorld()->GetFirstPlayerController();
        bool Wait=PC&&Occupies(PC->GetPawn());
        TrafficRuntime.VisitVehicles([&](AActor* A,bool){if(!Wait)Wait=Occupies(A);});
        PedestrianRuntime.VisitOnFoot([&](ANRCharacter* A){if(!Wait)Wait=Occupies(A);});
        ActionRoad.VisitVehicles([&](APawn* A){if(!Wait)Wait=Occupies(A);});
        if(Wait){Next.RetryAt=Now+.35;return false;}
    }
    if(!Next.Cuts.IsEmpty()){
        // Enable the underpass before cutting the approaching ground.
        for(const auto& Part:Next.Pieces)if(Part.Physical)
            Part.Mesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
        auto PreviousCuts=MoveTemp(Tile.RampCuts);
        Tile.RampCuts=Next.Cuts;
        if(!AddTerrainTile(Section,true,true)){
            Tile.RampCuts=MoveTemp(PreviousCuts);
            for(const auto& Part:Next.Pieces)if(Part.Physical)
                Part.Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Next.RetryAt=Now+.45;return false;
        }
        if(NearPhotoVisibleSection==Section&&NearPhotoMesh.IsValid()){
            NearPhotoMesh->GetOwner()->Destroy();NearPhotoMesh.Reset();
            NearPhotoId.Reset();NearPhotoVisibleSection=INDEX_NONE;NearPhotoVisible=FIntPoint(-1,-1);NextNearPhoto=0.;
        }
    }
    for(const auto& Weak:Tile.RoadVisuals)if(auto* Old=Weak.Get()){
        Old->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Old->SetVisibility(false);
        if(auto* MeshOwner=Old->GetOwner())MeshOwner->Destroy();
    }
    Tile.RoadVisuals.Reset(Next.Pieces.Num());
    for(auto& Part:Next.Pieces){
        auto* Mesh=Part.Mesh.Get();
        if(Part.Physical)Mesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
        Mesh->SetVisibility(true);
        if(!Part.Lanes.IsEmpty())TrafficRuntime.LaneDecks().Publish(Mesh,Part.Lanes);
        Tile.RoadVisuals.Add(Mesh);
    }
    if(RoadFormation){
        RoadFormation->Installed.RemoveAll([](const auto& Entry){return !Entry.Mesh.IsValid();});
        RoadFormation->Installed.Append(MoveTemp(Next.Replay));
    }
    Tile.Replacement.Reset();Tile.bReflowCity=true;++PavingGeneration;
    FixtureDeckChanged=PavingPublishedAt=Now;
    InvalidateCompositeSection(Section,true);
    return true;
}
