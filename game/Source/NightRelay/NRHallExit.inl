// Part of FHall. A tap queues the current doorway. Hold Backspace for
// an explicit return to the outside of the building from any storey.
double RequestedUntil=0.,CheckNext=0.,Pushing=0.,ReturnHeld=0.;
bool AtPlatform=false,ReturnSent=false;
TOptional<FVector> Arrival;
static bool InReach(FShop& Door,const ANRCharacter* C){
    if(!Door.Actor.IsValid())return false;
    const FVector P=Door.Local(C->GetActorLocation());
    return P.X> -166.&&P.X<=18.&&FMath::Abs(P.Y)<Door.Door*.5+28.&&
        FMath::Abs(P.Z-C->GetSimpleCollisionHalfHeight())<83.;
}
FShop* DoorFromRoom(const ANRCharacter* C){
    if(!Inside||Lift.Occupied)return nullptr;
    if(InReach(TrackDoor,C))return &TrackDoor;
    if(InReach(Entrance,C))return &Entrance;
    return nullptr;
}
void AskOut(ANRCharacter* C,FShop& Door,double Time){
    RequestedUntil=Time+1.66;AtPlatform=&Door==&TrackDoor;CheckNext=0.;
    Door.PullShut=Door.ManualClose=false;
    if(Door.Slide<.95&&!Door.Opening)PushDoor(Door,Door.Local(C->GetActorLocation()),Time,false);
    Door.HoldUntil=FMath::Max(Door.HoldUntil,RequestedUntil+.5);
}
bool LandOutside(ANRCharacter* C,FShop& Door,double Time,bool Recovery){
    const double Half=C->GetSimpleCollisionHalfHeight(),Radius=C->GetSimpleCollisionRadius();
    const auto Across=FVector::CrossProduct(FVector::UpVector,Door.Out);
    auto* World=C->GetWorld();
    FCollisionQueryParams Q(SCENE_QUERY_STAT(NRHallLanding),true,C);
    const auto Capsule=FCollisionShape::MakeCapsule(Radius+1.,Half+1.);
    const auto Waist=FCollisionShape::MakeCapsule(Radius*.91,Half*.63);
    const auto Height=FVector(0.,0.,1.);
    auto Try=[&](FVector Probe,bool Remembered){
        FHitResult FloorHit;
        if(!World->LineTraceSingleByChannel(FloorHit,Probe+Height*69.,Probe-Height*189.,ECC_Pawn,Q)||
           FloorHit.bStartPenetrating||FloorHit.ImpactNormal.Z<.72||Cast<APawn>(FloorHit.GetActor())||
           !FloorHit.GetComponent()||FloorHit.GetComponent()->GetCollisionObjectType()==ECC_Vehicle)return false;
        if(FMath::Abs(FloorHit.ImpactPoint.Z-Probe.Z)>115.)return false;
        const auto Stand=FloorHit.ImpactPoint+Height*(Half+5.);
        auto InsideTest=Plan.Local(Stand);InsideTest.Z=0.;
        if(Plan.Contains(InsideTest)||World->OverlapBlockingTestByChannel(Stand,FQuat::Identity,ECC_Pawn,Capsule,Q))return false;
        // Check support under both shoes to avoid balancing on a sign or a rail.
        for(double Shift:{-1.,1.}){
            const auto Sole=FloorHit.ImpactPoint+Across*(Shift*Radius*.47);
            FHitResult Support;
            if(!World->LineTraceSingleByChannel(Support,Sole+Height*17.,Sole-Height*24.,ECC_Pawn,Q)||
                Support.ImpactNormal.Z<.65||Cast<APawn>(Support.GetActor()))return false;
        }
        if(!Remembered){
            const auto Apron=Door.Start+Door.Out*(Radius+28.)+Height*(Half+12.);
            FHitResult Block;
            if(World->SweepSingleByChannel(Block,Stand,Apron,FQuat::Identity,ECC_Pawn,Waist,Q))return false;
        }
        auto* M=C->GetCharacterMovement();
        C->SetBase(static_cast<UPrimitiveComponent*>(nullptr));C->ReleaseHandle();C->ReleaseControls();
        M->StopMovementImmediately();M->ClearAccumulatedForces();
        if(!C->SetActorLocation(Stand,false,nullptr,ETeleportType::TeleportPhysics))return false;
        C->SetActorRotation(Door.Out.Rotation());
        M->SetMovementMode(MOVE_Walking);M->bForceNextFloorCheck=true;
        Door.HoldUntil=Time+1.36;Inside=Lift.Occupied=false;Lift.Due=0.;
        RequestedUntil=Pushing=0.;return true;
    };
    if(Recovery&&Arrival.IsSet()&&Try(Arrival.GetValue(),true))return true;
    for(double Run:{106.,159.,223.,297.,382.,488.}){
        if(!Recovery&&Run>300.)break;
        for(double Lateral:{0.,-45.,45.,-93.,93.,-161.,161.}){
            if(FMath::Abs(Lateral)>Run*.65)continue;
            if(Try(Door.Start+Door.Out*Run+Across*Lateral,false))return true;
        }
    }
    return false;
}
void StepExit(ANRCharacter* C,double Time,double Dt,bool Available){
    auto* PC=Cast<APlayerController>(C->GetController());
    const auto* Hud=PC?Cast<ANRHUD>(PC->GetHUD()):nullptr;
    if(!Available||!PC||C->Gear().health<=0.||C->Swinging()||
        (Hud&&(Hud->IsMapOpen()||Hud->IsPhoneOpen()||Hud->IsMenuOpen()||Hud->IsEquipmentOpen()))){
        RequestedUntil=ReturnHeld=Pushing=0.;return;
    }
    const double Half=C->GetSimpleCollisionHalfHeight();
    const auto Pos=C->GetActorLocation();
    if(!Inside&&!Lift.Occupied){
        const auto Outer=Entrance.Local(Pos);
        if(Outer.X>91.&&Outer.X<480.&&FMath::Abs(Outer.Y)<Entrance.Door*.5+113.&&
            FMath::Abs(Outer.Z-Half)<113.&&C->GetCharacterMovement()->IsMovingOnGround()){
            Arrival=Pos-FVector(0,0,Half+2.);
        }
        ReturnHeld=RequestedUntil=Pushing=0.;ReturnSent=false;
        return;
    }
    const bool ReturnKey=PC->IsInputKeyDown(EKeys::BackSpace);
    ReturnHeld=ReturnKey?ReturnHeld+FMath::Clamp(Dt,0.,.1):0.;
    if(!ReturnKey)ReturnSent=false;
    if(ReturnHeld>=.92&&!ReturnSent){
        ReturnSent=true;
        if(!LandOutside(C,Entrance,Time,true))
            PC->ClientMessage(TEXT("玄関の外に立てる場所がありません。M で地図を開き、移動先を選んでください"));
        return;
    }
    auto* Door=DoorFromRoom(C);
    if(!Door){RequestedUntil=Pushing=0.;return;}
    const auto Position=Door->Local(Pos);
    const bool Pressing=Position.X>-105.&&FMath::Abs(Position.Y)<Door->Door*.5&&
        (C->GetLastMovementInputVector()|Door->Out)>.44&&C->GetVelocity().SizeSquared2D()<18.*18.;
    Pushing=Pressing?Pushing+Dt:0.;
    if(Pushing>.42&&RequestedUntil<Time)AskOut(C,*Door,Time);
    if(RequestedUntil<=Time||AtPlatform!=(Door==&TrackDoor)||Door->Slide<.93||Time<CheckNext)return;
    CheckNext=Time+.19;
    if(LandOutside(C,*Door,Time,false))return;
    if(Time+.2>=RequestedUntil)PC->ClientMessage(TEXT("出口が塞がれています。Backspace 長押しで玄関前に戻れます"));
}
