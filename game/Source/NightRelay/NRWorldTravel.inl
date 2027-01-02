// Commit travel only when a supported local tile or a readable remote window exists.
ANRCharacter* ANRGameMode::ReleaseForWarp(){
    auto* PC=GetWorld()->GetFirstPlayerController();
    if(!PC)return nullptr;
    auto* VC=Cast<ANRVehicleController>(PC);
    auto* Walker=VC?VC->ReleaseForTravel():Cast<ANRCharacter>(PC->GetPawn());
    if(!IsValid(Walker))return nullptr;
    if(TransitScene.IsRiding())TransitScene.LeaveForTravel();
    Walker->SetBase(static_cast<UPrimitiveComponent*>(nullptr));
    Walker->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
    Walker->ResetTravelPose();
    Walker->SetActorHiddenInGame(false);
    Walker->SetActorEnableCollision(true);
    Walker->SetActorRotation(FRotator(0,Walker->GetActorRotation().Yaw,0));
    auto* Movement=Walker->GetCharacterMovement();
    Movement->StopMovementImmediately();Movement->ClearAccumulatedForces();
    Movement->SetMovementMode(MOVE_Falling);Movement->bForceNextFloorCheck=true;
    if(Retail){Retail->Leave();Retail->Machine.Reset();Retail->Next=0.;}
    CancelFurnishing();
    if(Life)Life->Inside=false;
    if(BuildingVisitState){
        // A local warp retains nearby streaming actors. The lift may
        // continue travelling, but it no longer carries the departing pawn.
        for(const auto& Visit:BuildingVisitState->Near)if(Visit){
            Visit->Inside=Visit->Lift.Occupied=false;
            Visit->Lift.Due=Visit->RequestedUntil=Visit->ReturnHeld=Visit->Pushing=0.;
            Visit->ReturnSent=false;Visit->Arrival.Reset();
        }
        BuildingVisitState->Current.Reset();BuildingVisitState->Prompt.Reset();
    }
    ActionRoad.CancelRace();
    return Walker;
}

FVector ANRGameMode::WarpLanding(ANRCharacter* Walker,FVector At)const{
    const double H=Walker->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
    const double R=Walker->GetCapsuleComponent()->GetScaledCapsuleRadius();
    FCollisionQueryParams Params(SCENE_QUERY_STAT(NRTravelSupport),false,Walker);
    const auto Body=FCollisionShape::MakeCapsule(R+1.,H+1.);
    for(double Radius:{0.,96.,215.,395.,670.,1200.,2100.}){
        const int32 N=Radius==0.?1:Radius<400.?8:16;
        for(int32 Sample=0;Sample<N;++Sample){
            const double A=2.*UE_DOUBLE_PI*Sample/N;
            FVector Point=At+FVector(Radius*FMath::Cos(A),Radius*FMath::Sin(A),0.);
            if(FMath::Max(FMath::Abs(Point.X),FMath::Abs(Point.Y))>=RegionSize*50.-R-5.)continue;
            Point.Z=GroundHeight(Point.X,Point.Y);
            double Deck=0.;if(RoadFloorNear(Point,155.,Deck))Point.Z=Deck;
            FHitResult Hit;
            if(!GetWorld()->LineTraceSingleByChannel(Hit,Point+FVector(0,0,176.),Point-FVector(0,0,195.),ECC_Pawn,Params)||
                Hit.bStartPenetrating||Hit.ImpactNormal.Z<.68||Cast<APawn>(Hit.GetActor())||
                !Hit.GetComponent()||Hit.GetComponent()->GetCollisionObjectType()==ECC_Vehicle||
                (Hit.GetActor()&&Hit.GetActor()->ActorHasTag(TEXT("NRLift"))))continue;
            Point.Z=Hit.ImpactPoint.Z+H+6.;
            if(!GetWorld()->OverlapBlockingTestByChannel(Point,FQuat::Identity,ECC_Pawn,Body,Params))return Point;
        }
    }
    // A streamed terrain section may not have finished cooking yet.
    At.Z=GroundHeight(At.X,At.Y)+H+120.;
    for(int32 Lift=0;Lift<10&&GetWorld()->OverlapBlockingTestByChannel(At,FQuat::Identity,ECC_Pawn,Body,Params);++Lift)
        At.Z+=H;
    return At;
}
