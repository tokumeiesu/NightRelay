// Keep a small, local set of opponents. A swinging NPC calls Remember
// once. Neither the HUD nor character ticks need a world-actor scan.
inline void NRCombat::FDuel::Remember(ANRCharacter* Who){
    if(!Who)return;
    int32 Slot=0;
    double Last=-1.;
    for(int32 I=0;I<4;++I){
        auto* Seen=Incoming[I].Get();
        if(Seen==Who)return;
        if(!Seen||!Seen->ActionState().Slash.Active()){Slot=I;break;}
        const auto& S=Seen->ActionState().Slash;
        const double Remaining=(S.EndFrame-S.Frame)/S.Speed;
        if(Remaining>Last){Slot=I;Last=Remaining;}
    }
    Incoming[Slot]=Who;
}

void ANRCharacter::UpdateDuel(){
    auto& Duel=Action.Duel;
    Duel.ETA=-1.;
    if(Action.Counter<=0.)Duel.Redirect.Reset();
    if(!IsMelee()||MenuActive()||SwapDelay>0.||bSwimming||bTransitManaged||Action.Cinematic())return;
    const FVector Here=GetActorLocation();
    for(auto& Weak:Duel.Incoming){
        auto* Rival=Weak.Get();
        if(!Rival)continue;
        const auto& S=Rival->Action.Slash;
        if(!S.Active()||S.bDeflected||S.Recover>0.||!Rival->IsMelee()||
            Rival->Opponent.Get()!=this||!Rival->bInRange||Rival->IsHidden()){
            Weak.Reset();continue;
        }
        const auto There=Rival->GetActorLocation();
        const auto Delta=There-Here;
        if(Delta.SizeSquared2D()>220.*220.||FMath::Abs(Delta.Z)>83.||
            FVector::DotProduct(-Delta.GetSafeNormal2D(),Rival->GetActorForwardVector())<.42)continue;
        const int32 Cut=FMath::Clamp(S.Step,0,3);
        if(S.Frame>=NRCombat::CutEnd[Cut]||(S.LastHit==Cut&&S.Hit.Contains(this)))continue;
        const double Remaining=S.Pause+FMath::Max(0.,NRCombat::CutStart[Cut]-S.Frame)/(24.*S.Speed);
        if(Remaining>.48||(Duel.ETA>=0.&&Remaining>=Duel.ETA))continue;
        FCollisionQueryParams Gate(SCENE_QUERY_STAT(NRDuelSight),false,this);
        Gate.AddIgnoredActor(Rival);
        const FVector Rise(0.,0.,33.);
        if(GetWorld()->LineTraceTestByChannel(Here+Rise,There+Rise,ECC_Visibility,Gate))continue;
        Duel.ETA=Remaining;
        Duel.Yaw=Delta.Rotation().Yaw;
    }
}
