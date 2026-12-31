bool Interact(APlayerController* PC){
    auto* C=PC?Cast<ANRCharacter>(PC->GetPawn()):nullptr;
    if(!C)return false;
    if(IsRiding()){
        auto* V=Visuals.Find(Riding);
        if(!V||!Crossing.Coach.IsValid()){Detach(true);return true;}
        if(Crossing.Active)return true;
        if(WaitAtDoor>0.&&RequestStop){ResetAlighting();return true;}
        if(V->Interrupted||(V->Dropoff&&!V->Closing)){
            if(TryAlight(C,*V,Crossing,false)){ResetAlighting();Manual=false;Throttle=0.f;return true;}
            if(!V->Interrupted){
                RequestStop=true;RetryAt=0.;WaitAtDoor=5.5;Manual=false;Throttle=0.f;return true;
            }
            PC->ClientMessage(TEXT("降車口に十分な空間がありません"));
            return true;
        }
        RequestStop=!RequestStop;
        PC->ClientMessage(RequestStop?TEXT("次の降車可能な停留所で降ります"):TEXT("降車予約を取り消しました"));
        return true;
    }
    if(C->IsTransitManaged()||C->InWater()||C->Swinging()||!C->GetCharacterMovement()->IsMovingOnGround())return false;
    AActor* Chosen=nullptr;FString Key;double Best=485.,Sign=1.;
    const FVector Here=C->GetActorLocation();
    for(auto& Pair:Visuals){
        auto& V=Pair.Value;
        if(IsHeld(V))continue;
        for(auto* A:{V.Actor.Get(),V.TailActor.Get()}){
            double Side=0.,D=0.;
            if(!IsAtSide(V,A,Here,Side,D)||D>=Best)continue;
            auto Wait=DoorAt(V,A,Side,56.);Wait.Z=Here.Z;
            if(!ApproachClear(C,A,Wait))continue;
            Best=D;Chosen=A;Key=Pair.Key;Sign=Side;
        }
    }
    if(!Chosen)return false;
    if(!BeginPassage(C,Chosen,Visuals.FindChecked(Key),Crossing,Sign,false,false))return false;
    LastBoard=Here;Rider=C;Riding=Key;ResetAlighting();
    PC->ClientMessage(TEXT("乗車中　E で降車予約　X で視点を切替"));return true;
}
