// The action clock pauses only the manual mechanism during the projectile
// shot. It does not freeze character movement, world time or other shots.
void ANRCharacter::CycleWeapon(float D){
    auto& A=Action;
    if(A.Bolt>=9.)return;
    if(!Armed()||IsMelee()||Inventory.health<=0.){
        A.Bolt=10.;A.SpentCase=INDEX_NONE;A.ReloadLatched=false;return;
    }
    if(Gun==NRAction::Marksman&&A.Follow.Camera()&&
       (!A.Follow.Fired||A.Follow.Clock<A.Follow.Flight+.5))return;
    const double Before=A.Bolt;
    A.Bolt+=D;
    const bool Long=Gun==NRAction::Marksman;
    const double End=NRCombat::CycleEnd(Gun);
    if(End>0.&&Before<(Long?.207:.148)&&A.Bolt>=(Long?.207:.148))ActionAudio(2);
    if(A.SpentCase!=INDEX_NONE&&A.Bolt>=NRCombat::EjectAt(A.SpentCase)){
        const int32 Type=A.SpentCase;A.SpentCase=INDEX_NONE;
        if(Type==Gun&&Rig&&(!bNPCPreview||FVector::DistSquared(GetActorLocation(),TargetPoint)<FMath::Square(3100.))){
            const auto& Socket=Rig->Pose[FNRHumanRig::Receiver];
            const auto Basis=GetActorTransform().TransformRotation(Socket.GetRotation());
            const FVector Port=GetActorTransform().TransformPosition(Socket.TransformPosition(
                {Type==NRAction::Pistol?3.:Long?.6:4.,3.18,8.18}));
            const double Scale=Long?.74:Type==NRAction::Shotgun?.81:1.;
            const auto Velocity=GetVelocity()+Basis.RotateVector(
                FVector(FMath::FRandRange(-105.f,24.f),FMath::FRandRange(175.f,286.f),FMath::FRandRange(112.f,196.f))*Scale);
            if(A.Cases.Num()>=18)A.Cases.RemoveAt(0);
            A.Cases.Add(NRCombat::FBrass{Port,Velocity,Basis.Rotator(),1.65,false,Type});
        }
        if(End>0.)ActionAudio(3);
    }
    if(End>0.&&Before<End-.073&&A.Bolt>=End-.073)ActionAudio(4);
    if(A.Bolt>=End&&A.ReloadLatched&&!A.Follow.Active()){
        A.ReloadLatched=false;ReloadGear();
    }
}
