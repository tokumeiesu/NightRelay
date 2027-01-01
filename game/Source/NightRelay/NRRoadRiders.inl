// A local terrain update can cut or fill several metres. Remember who was
// physically on the old terrain rather than snapping every object in XY.
// This also distinguishes a bridge, arcade, platform or shopping floor.
void ANRGameMode::SnapshotRoadRiders(TArray<NRFormation::FRider>& Out,const TSet<FIntPoint>* Changed) const{
    using NRFormation::ERider;
    if(!GetWorld()||RegionSize<=0.||GridN<2||TerrainTiles.IsEmpty())return;
    const double Span=RegionSize*100.,Step=Span/(GridN-1);
    const auto* PC=GetWorld()->GetFirstPlayerController();
    APawn* Player=PC?static_cast<APawn*>(PC->GetPawn()):nullptr;
    TSet<AActor*> Seen;
    auto Sample=[&](AActor* Actor,ERider Kind){
        if(!IsValid(Actor)||Actor->GetAttachParentActor()||Seen.Contains(Actor))return;
        const auto P=Actor->GetActorLocation();
        if(P.ContainsNaN()||FMath::Max(FMath::Abs(P.X),FMath::Abs(P.Y))>=Span*.5)return;
        const FIntPoint Cell(FMath::FloorToInt((P.Y+Span*.5)/Step),FMath::FloorToInt((Span*.5-P.X)/Step));
        if(Changed&&!Changed->Contains(Cell))return;
        const double Ground=GroundHeight(P.X,P.Y),Offset=P.Z-Ground;
        if(!FMath::IsFinite(Offset))return;
        switch(Kind){
        case ERider::Character:{
            auto* C=Cast<ACharacter>(Actor);
            if(!C||!C->GetCharacterMovement()->IsMovingOnGround()||
               FMath::Abs(Offset-C->GetSimpleCollisionHalfHeight())>32.)return;
            break;
        }
        case ERider::Driver:{
            const auto* Car=Cast<ANRPlayerRoadPawn>(Actor);
            if(!Car||FMath::Abs(Car->EstimatedContactPoint().Z-Ground)>52.)return;
            break;
        }
        case ERider::Parked:
        case ERider::StreetCar:
            if(FMath::Abs(Offset-64.*Actor->GetActorScale3D().Z)>25.)return;
            break;
        case ERider::SimulatedCar:
            if(Offset< -12.||Offset>125.||FMath::Abs(Actor->GetVelocity().Z)>260.+Actor->GetVelocity().Size2D()*.21)return;
            break;
        }
        const FVector Base(P.X,P.Y,Ground);
        FHitResult Hit;
        const FCollisionQueryParams Query(SCENE_QUERY_STAT(NRGroundHandoff),true,Actor);
        if(!GetWorld()->LineTraceSingleByChannel(Hit,Base+FVector::UpVector*76.,Base-FVector::UpVector*64.,ECC_Visibility,Query))return;
        if(!Hit.GetComponent()||FMath::Abs(Hit.ImpactPoint.Z-Ground)>12.)return;
        bool WasTerrain=false;
        for(const auto& Piece:TerrainTiles)if(Piece.Value.Get()==Hit.GetComponent()){WasTerrain=true;break;}
        if(!WasTerrain)return;
        Seen.Add(Actor);Out.Add({Actor,Offset,Kind});
    };
    if(Changed){
        if(auto* C=Cast<ANRCharacter>(Player)){
            if(!C->IsTransitManaged())Sample(C,ERider::Character);
        }else if(Cast<ACharacter>(Player))Sample(Player,ERider::Character);
        else if(Cast<ANRPlayerRoadPawn>(Player))Sample(Player,ERider::Driver);
        ActionRoad.VisitVehicles([&](APawn* Car){Sample(Car,ERider::SimulatedCar);});
        PedestrianRuntime.VisitOnFoot([&](ANRCharacter* C){Sample(C,ERider::Character);});
    }
    TrafficRuntime.VisitVehicles([&](AActor* Car,bool Simulated){
        if(Car!=Player)Sample(Car,Simulated?ERider::SimulatedCar:ERider::StreetCar);
    });
    if(ParkedFleet)for(const auto& Pair:ParkedFleet->Cars)Sample(Pair.Value.Actor.Get(),ERider::Parked);
}
void ANRGameMode::RefitRoadRiders(const TArray<NRFormation::FRider>& Before,bool bRegionChanged){
    using NRFormation::ERider;
    auto Fit=[this](FVector P,FVector Forward){
        // Average over a wheel footprint. This stays stable on seams and
        // does not rotate vehicles to individual fine terrain faces.
        const double DX=GroundHeight(P.X-92.,P.Y)-GroundHeight(P.X+92.,P.Y);
        const double DY=GroundHeight(P.X,P.Y-92.)-GroundHeight(P.X,P.Y+92.);
        const auto N=FVector(DX,DY,184.).GetSafeNormal();
        return FRotationMatrix::MakeFromZX(N,Forward.GetSafeNormal2D()).ToQuat();
    };
    for(const auto& Entry:Before){
        auto* Actor=Entry.Actor.Get();
        if(!Actor||Actor->GetAttachParentActor())continue;
        auto P=Actor->GetActorLocation();
        if(FMath::Max(FMath::Abs(P.X),FMath::Abs(P.Y))>=RegionSize*50.-100.)continue;
        const double Z=GroundHeight(P.X,P.Y)+Entry.Offset,DZ=Z-P.Z;
        if(!FMath::IsFinite(DZ))continue;
        if(Entry.Kind==ERider::Driver){
            if(auto* Car=Cast<ANRPlayerRoadPawn>(Actor))Car->FollowRoadCorrection(DZ);
            continue;
        }
        P.Z=Z;
        if(Entry.Kind==ERider::StreetCar||Entry.Kind==ERider::Parked){
            const auto Pose=Fit(P,Actor->GetActorForwardVector());
            Actor->SetActorLocationAndRotation(P,Pose,false,nullptr,ETeleportType::TeleportPhysics);
        }else if(FMath::Abs(DZ)>.05)
            Actor->SetActorLocation(P,false,nullptr,ETeleportType::TeleportPhysics);
        if(auto* C=Cast<ACharacter>(Actor))C->GetCharacterMovement()->bForceNextFloorCheck=true;
    }
    if(!bRegionChanged&&ParkedFleet&&RoadFormation&&RoadFormation->Next){
        const auto& S=*RoadFormation->Source;
        for(auto& B:ParkedFleet->Candidates){
            const FIntPoint K(FMath::FloorToInt((B.Ground.Y+S.Extent)/S.Step),FMath::FloorToInt((S.Extent-B.Ground.X)/S.Step));
            if(!RoadFormation->Next->Result.Changed.Contains(K))continue;
            B.Ground.Z=GroundHeight(B.Ground.X,B.Ground.Y);
            B.Pose=Fit(B.Ground,B.Pose.GetAxisX());
        }
    }
}
