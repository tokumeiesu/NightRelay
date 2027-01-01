void Detach(bool Restore){
    Manual=Emergency=false;ResetAlighting();Throttle=0.f;
    if(auto* C=Rider.Get()){
        C->SetTransitManaged(false);C->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
        if(Restore)C->SetActorLocation(LastBoard,false,nullptr,ETeleportType::TeleportPhysics);
        C->SetActorRotation(FRotator(0,C->GetActorRotation().Yaw,0));
        C->SetActorEnableCollision(true);C->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
    }
    Crossing=FCrossing{};Riding.Empty();Rider.Reset();
}
void ReleasePassenger(){
    if(auto* C=Passenger.Get()){
        C->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);C->SetTransitManaged(false);
        C->SetActorEnableCollision(true);C->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
    }
    OtherCrossing=FCrossing{};Passenger.Reset();PassengerPhase=0;ActivePlan=FTransfer();
}
bool PassengerBoard(ANRCharacter* C,FVisual* V,const FString& Stop){
    if(!C||!V||V->Stop!=Stop||IsHeld(*V)||!C->GetCharacterMovement()->IsMovingOnGround())return false;
    auto* A=V->Actor.Get();double Side=0.,D=0.;
    if(!IsAtSide(*V,A,C->GetActorLocation(),Side,D)||D>390.)return false;
    return BeginPassage(C,A,*V,OtherCrossing,Side,false,true);
}
void TickPassenger(UWorld* W,const TArray<ANRCharacter*>& Walkers,double Now){
    if(!Passenger.IsValid()){
        OtherCrossing=FCrossing{};PassengerPhase=0;
        if(Plan.First.IsEmpty()||Now>=Plan.Expires)return;
        for(auto* C:Walkers)if(C&&!C->IsTransitManaged()&&PassengerBoard(C,Visuals.Find(Plan.First),Plan.Origin)){
            Passenger=C;PassengerPhase=1;ActivePlan=Plan;break;
        }
        return;
    }
    auto* C=Passenger.Get();
    if(PassengerPhase==2){
        if(Now>=ActivePlan.Expires){ReleasePassenger();return;}
        if(PassengerBoard(C,Visuals.Find(ActivePlan.Second),ActivePlan.Transfer))PassengerPhase=3;
        return;
    }
    const FString& Id=PassengerPhase==1?ActivePlan.First:ActivePlan.Second;
    const FString& Stop=PassengerPhase==1?ActivePlan.Transfer:ActivePlan.Destination;
    auto* V=Visuals.Find(Id);
    if(!V||!OtherCrossing.Coach.IsValid()){ReleasePassenger();return;}
    if(OtherCrossing.Active){
        if(AdvancePassage(C,*V,OtherCrossing,FMath::Clamp(double(W->GetDeltaSeconds()),0.,.1))&&OtherCrossing.Leaving){
            if(PassengerPhase==1&&!V->Interrupted&&Now<ActivePlan.Expires){
                PassengerPhase=2;OtherCrossing=FCrossing{};C->SetTransitManaged(true);C->GetCharacterMovement()->StopMovementImmediately();
            }else ReleasePassenger();
        }
    }else if(!IsHeld(*V)&&((V->Dropoff&&V->Stop==Stop)||V->Interrupted))TryAlight(C,*V,OtherCrossing,true);
}
