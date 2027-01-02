// Time is local to the wielder. No global time dilation, camera actors or
// delayed delegates survive a possession, travel or equipment change.
namespace NRActionCamera {
inline double Zoom(int32 I){return I==0?3.:I==1?6.:10.;}
inline FVector Projectile(const NRCombat::FFollow& S){
    const double T=FMath::Clamp(S.Clock/S.Flight,0.,1.);
    return FMath::Lerp(S.A,S.B,T*(1.14-.14*T));
}
}
void ANRCharacter::InterruptSequence(){
    if(Action.Follow.Active()){
        Action.Follow.CancelView=true;
        if(!Action.Follow.Fired)FollowShot(float(Action.Follow.Flight+.01));
        Action.Follow=NRCombat::FFollow{};
    }
    Action.LensReturn=0.;Action.Optic=0.;Action.Hold=0.;
}
void ANRCharacter::ClearAction(bool Hard){
    Action.Exchange=NRCombat::FExchange{};SwapDelay=0.f;
    if(Hard)Action.Follow=NRCombat::FFollow{};
    InterruptSequence();
    ReleaseControls();PoseDelay=0.f;Loading=Raise=Recoil=0.f;
    const int32 Earned=Action.XP;
    if(Hard){
        Action=NRCombat::FState{};Action.XP=Earned;
        FlashTime=Confirm=0.f;Flash->SetVisibility(false);Effects->SetVisibility(false);
        HotFX->SetVisibility(false);ActionFX->SetVisibility(false);
    }else{
        Action.Slash=NRCombat::FSlash{};Action.Cover=NRCombat::FCover{};
        Action.Duel=NRCombat::FDuel{};Action.Focus.Reset();Action.Trail.Reset();Action.Aim=Action.Flow=Action.Lock=Action.Stability=0.;
        Action.Bolt=10.;Action.SpentCase=INDEX_NONE;Action.ReloadLatched=false;Action.bPendingPress=false;Action.SinceShot=10.;Action.Counter=0.;Action.Heavy=0.;Action.Wave=NRCombat::FGroundWave{};
    }
}
void ANRCharacter::StopForPanel(){
    ReleaseControls();InterruptSequence();Action.ReloadLatched=false;Action.bPendingPress=false;Action.Aim=0.;Action.Focus.Reset();
    Action.Duel=NRCombat::FDuel{};Action.Counter=0.;Action.Cover.Stuck=false;Action.Slash=NRCombat::FSlash{};Action.Flow=0.;Action.Trail.Reset();
    if(IsPlayerControlled())GetCharacterMovement()->bOrientRotationToMovement=!InFirstPerson();
}
void ANRCharacter::ResolveContact(ANRCharacter* Other,const FHitResult& Hit,FVector Dir,float Power,double Factor){
    if(!Other){
        const bool Broke=NRImpact::Apply(GetWorld(),Hit,Dir,Power);
        HitFeedback(Hit,Dir,Broke?2:0);
        if(!bNPCPreview){Action.HitWorld=true;Action.HitPulse=.11;}
        return;
    }
    if(Other==this||Other->Inventory.health<=0||Other->IsTransitManaged()||Other->IsHidden()||
        (bNPCPreview&&Opponent.Get()!=Other))return;
    const bool Opposing=Other->bPolicePreview;
    const float Received=UGameplayStatics::ApplyPointDamage(Other,float(Power*Factor),Dir,Hit,Controller,this,UDamageType::StaticClass());
    if(Received<=0){if(Other->Action.GuardFlash>0.)HitFeedback(Hit,Dir,3);return;}
    HitFeedback(Hit,Dir,1);
    if(bNPCPreview)return;
    Confirm=.19f;Action.HitPulse=.24;Action.HitWorld=false;
    const bool Weak=Factor>1.65;
    const bool KO=Other->Inventory.health<=0.;
    Action.LastVictim=Other;Action.Down=KO;Action.Weak=Weak;
    Action.HitDistance=FVector::Dist(GetActorLocation(),Hit.ImpactPoint)*.01;
    if(IsMelee()){Action.Slash.Pause=KO?.079:.046;Action.Chain=1.12;Action.HitCount++;}
    if(KO&&Opposing){
        Action.Award=(Weak?100:65)+(IsMelee()?FMath::Min(4,Action.HitCount)*10:0);
        Action.XP=FMath::Min(99999999,Action.XP+Action.Award);Action.ScoreTime=1.83;
        ActionAudio(8);
    }
}
void ANRCharacter::FollowShot(float D){
    auto& Fly=Action.Follow;if(!Fly.Active())return;
    auto* Target=Fly.Victim.Get();
    const FVector Start=NRActionCamera::Projectile(Fly);
    Fly.Clock+=D;
    if(!Fly.Fired){
        // Keep the recorded local contact on a moving opponent. Stop on any
        // newly occluding wall and suppress stale contacts after streaming.
        const bool Valid=Target&&!Target->IsHidden()&&Target->Gear().health>0&&!Target->IsTransitManaged()
            &&FVector::DistSquared(Target->GetActorLocation()+Fly.Offset,Fly.Hit.ImpactPoint)<FMath::Square(660.);
        if(Valid)Fly.B=Target->GetActorLocation()+Fly.Offset;
        const FVector End=NRActionCamera::Projectile(Fly);
        FHitResult Stop;
        FCollisionQueryParams Query(SCENE_QUERY_STAT(NRFollowRound),true,this);
        if(Target)Query.AddIgnoredActor(Target);
        const bool Obstructed=GetWorld()->LineTraceSingleByChannel(Stop,Start,End,ECC_Visibility,Query);
        if(Obstructed||NRImpact::Trace(GetWorld(),Start,End,Stop)){
            Fly.B=Stop.ImpactPoint;Fly.Fired=true;Fly.Clock=Fly.Flight;
            ResolveContact(Cast<ANRCharacter>(Stop.GetActor()),Stop,(End-Start).GetSafeNormal(),float(Fly.Power),1.);
        }else if(Fly.Clock>=Fly.Flight){
            Fly.Fired=true;
            if(Valid){
                Fly.Hit.Location=Fly.Hit.ImpactPoint=Fly.B;
                ResolveContact(Target,Fly.Hit,(Fly.B-Fly.A).GetSafeNormal(),float(Fly.Power),Fly.Factor);
            }
        }
        if(Fly.Fired){Action.Thump=.29;Action.SinceShot=.09;ActionAudio(4);}
    }
    if(Fly.Clock>Fly.Flight+.66){Fly=NRCombat::FFollow{};Action.Hold=0.;Action.LensReturn=.28;}
}

#include "NRDuel.inl"
void ANRCharacter::StartAttack(){
    if(!IsMelee()||(!bNPCPreview&&(!IsPlayerControlled()||MenuActive()))||Action.Follow.Active())return;
    if(!bNPCPreview){
        auto* Game=GetWorld()->GetAuthGameMode<ANRGameMode>();
        if(Game&&(Game->IsMapBusy()||Game->IsEarthPreview()))return;
    }
    if(SwapDelay>0){Action.bPendingPress=true;return;}
    auto& S=Action.Slash;
    if(S.Active()){
        if(S.Step<3&&S.Recover<=0.&&S.Frame>S.LastPress+2.5){S.Queued=1.;S.LastPress=S.Frame;}
        return;
    }
    const bool Riposte=Action.Counter>0.;
    if((!bNPCPreview&&Stamina<8.f)||!GetCharacterMovement()->IsMovingOnGround())return;
    S=NRCombat::FSlash{};S.Frame=Riposte?7.:0.;S.EndFrame=24.;S.LastPress=S.Frame;
    S.Speed=(Gun==NRAction::Baton?1.42:1.)*(Riposte?1.18:1.);
    S.Yaw=bNPCPreview?GetActorRotation().Yaw:GetControlRotation().Yaw;
    if(bNPCPreview){
        if(auto* Target=Opponent.Get())Target->Action.Duel.Remember(this);
    }else if(Riposte){
        if(const auto* Rival=Action.Duel.Redirect.Get()){
            const auto Delta=Rival->GetActorLocation()-GetActorLocation();
            const double Turn=FRotator::NormalizeAxis(Delta.Rotation().Yaw-S.Yaw);
            if(!Rival->IsHidden()&&Rival->Inventory.health>0.&&Delta.SizeSquared()<205.*205.&&FMath::Abs(Turn)<65.)
                S.Yaw+=FMath::Clamp(Turn,-29.,29.);
        }
        Action.Duel.Redirect.Reset();
    }
    S.bHeldChain=bTrigger;S.LastX=NRCombatMotion::Advance(S.Frame);
    Action.Charged=Riposte;Action.Counter=0.;Action.Hold=0.;Action.Cover.Stuck=false;Action.Trail.Reset();
    bSprinting=false;PoseDelay=0;GetCharacterMovement()->StopMovementImmediately();
    SetActorRotation(FRotator(0,S.Yaw,0));
    if(!bNPCPreview){Stamina-=8.f;AlertTime=FMath::Max(AlertTime,3.f);}
    ActionAudio(0);
}
void ANRCharacter::BladeTest(FVector A,FVector B,int32 Strike){
    auto& S=Action.Slash;
    const bool Fresh=Strike!=S.LastHit;
    if(Fresh){S.Hit.Reset();S.HitParts.Reset();S.LastHit=Strike;ActionAudio(Strike==4?6:1);}
    FCollisionQueryParams Q(SCENE_QUERY_STAT(NRBladeSweep),true,this);
    const FVector Pivot=GetActorLocation()+FVector(0.,0.,24.-NRCombatMotion::Strike(S.Frame,S.Recover,0.,Gun).Low);
    FHitResult Hit;
    bool Impact=GetWorld()->LineTraceSingleByChannel(Hit,Pivot,A,ECC_Visibility,Q);
    if(!Impact)Impact=NRImpact::Trace(GetWorld(),Pivot,A,Hit);
    if(!Impact){
        const float Radius=Gun==NRAction::Baton?5.6f:4.3f;
        const auto Shape=FCollisionShape::MakeSphere(Radius);
        auto TestSpan=[&](FVector Start,FVector End){
            FHitResult Part;
            bool Found=GetWorld()->SweepSingleByChannel(Part,Start,End,FQuat::Identity,ECC_Visibility,Shape,Q);
            Found=NRImpact::Trace(GetWorld(),Start,End,Part)||Found;
            if(Found)Hit=Part;
            return Found;
        };
        // Fill the strip swept between angled samples from grip to tip.
        // Ignore discontinuities (root teleport or a fresh striking cut).
        const double Gap=FMath::Max(FVector::Dist(S.LastTip,B),FVector::Dist(S.LastBase,A));
        const int32 Slices=Fresh||Gap>75.?1:FMath::Clamp(FMath::CeilToInt(Gap/(1.65*Radius)),1,10);
        for(int32 I=1;I<=Slices&&!Impact;++I){
            const double T=double(I)/Slices;
            Impact=TestSpan(FMath::Lerp(S.LastBase,A,T),FMath::Lerp(S.LastTip,B,T));
        }
    }
    FVector End=B;
    if(Impact){
        End=Hit.ImpactPoint;
        auto* Other=Cast<ANRCharacter>(Hit.GetActor());
        auto* Part=Hit.GetComponent();
        const bool First=Other?!S.Hit.Contains(Other):Part&&!S.HitParts.Contains(Part);
        if(First){
            if(Other)S.Hit.Add(Other);else S.HitParts.Add(Part);
            FVector Dir=((B-S.LastTip).GetSafeNormal()*.65+GetActorForwardVector()*.6).GetSafeNormal();
            if(Dir.IsNearlyZero())Dir=GetActorForwardVector();
            const double Power=(bNPCPreview?12.5:NRAction::Guns[Gun].damage)*
                (Strike==4?2.8:Strike==2?1.24:Strike==3?.9:1.)*(Action.Charged?1.56:1.);
            ResolveContact(Other,Hit,Dir,float(Power),1.);
            ActionAudio(Other?7:5);
        }
    }
    if(!bNPCPreview||Action.Trail.Num()<24){
        if(Fresh)Action.Trail.Reset();
        Action.Trail.Add(NRCombat::FTrailPoint{A,End,Action.Seconds});
        if(Action.Trail.Num()>52)Action.Trail.RemoveAt(0);
    }
    S.LastBase=A;S.LastTip=B;
}
#include "NRGroundWave.inl"
void ANRCharacter::StepAttack(float D){
    auto& S=Action.Slash;
    if(!S.Active())return;
    if(!IsMelee()||(!bNPCPreview&&MenuActive())){S=NRCombat::FSlash{};return;}
    if(S.Pause>0.){S.Pause=FMath::Max(0.,S.Pause-D);return;}
    if(S.bDeflected&&S.Recover<=0.)S.Recover=.0001;
    if(S.Recover>0.){
        S.Recover=FMath::Min(1.,S.Recover+D*(Gun==NRAction::Saber?3.65:5.1));
        if(S.Recover>=1.){S=NRCombat::FSlash{};Action.Charged=false;PoseDelay=0;}
        return;
    }
    // Sample each active sweep at least four times per reference frame.
    // A dropped render frame cannot jump past a 6-frame hit window.
    double Frames=FMath::Min(double(D),.35)*S.Speed*24.;
    const double H=(1.+.05*(CharHeightPreset-2))*(1.+.01*FaceShape.Genome.X[102]),W=1.+.05*(CharBuildPreset-2);
    const double Half=GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
    const FVector Facing=FRotator(0.,S.Yaw,0.).Vector();
    const bool LongBlade=Gun==NRAction::Saber;
    FCollisionQueryParams FloorQ(SCENE_QUERY_STAT(NRFootAdvance),true,this);
    SetActorRotation(FRotator(0.,S.Yaw,0.));
    while(Frames>1.e-5&&S.Pause<=0.){
        const double Before=S.Frame;
        const double Dt=FMath::Min(Frames,NRCombatMotion::StrikeAt(S.Frame)>=0?.22:.5);
        S.Frame=FMath::Min(S.EndFrame,S.Frame+Dt);Frames-=Dt;
        const double F=S.Frame;Action.LastFrame=F;
        if(S.Step==3&&Before<100.&&F>=100.&&GetCharacterMovement()->IsMovingOnGround()){
            const double G=FMath::Abs(GetCharacterMovement()->GetGravityZ());
            const double Speed=FMath::Clamp(G*.462,285.,485.);
            LaunchCharacter(FVector(0.,0.,Speed),false,true);
        }
        const double X=NRCombatMotion::Advance(F);
        if(X>S.LastX){
            const double Offset=(X-S.LastX)*(LongBlade?1.:.63);
            const FVector Start=GetActorLocation();
            FVector Next=Start+Facing*Offset;
            const bool Air=GetCharacterMovement()->IsFalling();
            bool Floor=Air;
            if(!Air){
                FHitResult Ground;
                Floor=GetWorld()->LineTraceSingleByChannel(Ground,Next+FVector(0.,0.,9.),Next-FVector(0.,0.,Half+31.),ECC_Visibility,FloorQ)
                    &&Ground.ImpactNormal.Z>.68&&FMath::Abs(Ground.ImpactPoint.Z+Half-Start.Z)<33.;
                if(Floor)Next.Z+=FMath::Clamp(Ground.ImpactPoint.Z+Half+2.-Start.Z,-Offset,Offset);
            }
            if(Floor){FHitResult Stop;SetActorLocation(Next,true,&Stop);}
        }
        S.LastX=X;
        const int32 Strike=NRCombatMotion::StrikeAt(F);
        const auto Swing=NRCombatMotion::Strike(F,0.,0.,Gun);
        FVector Grip=NRCombatMotion::StrikeOrigin(Swing,Half)+Swing.Grip;
        Grip.Z=(Grip.Z+Half)*H-Half;Grip.Y*=W;
        const auto Pose=GetActorTransform();
        const auto At=Pose.TransformPosition(Grip);
        const auto Dir=Pose.TransformVectorNoScale(Swing.Q.GetForwardVector());
        const auto A=At+Dir*10.,B=At+Dir*NRWeaponKit::Muzzle(Gun)+Pose.TransformVectorNoScale(Swing.Q.RotateVector({0.,0.,LongBlade?4.1:0.}));
        if(Strike>=0)BladeTest(A,B,Strike);
        else{S.LastBase=A;S.LastTip=B;}
        if(Before<123.&&F>=123.){
            FHitResult Floor;
            const FVector Center=GetActorLocation()+Facing*67.;
            FCollisionObjectQueryParams GroundTypes;
            GroundTypes.AddObjectTypesToQuery(ECC_WorldStatic);
            GroundTypes.AddObjectTypesToQuery(ECC_WorldDynamic);
            const bool Ground=GetWorld()->LineTraceSingleByObjectType(Floor,Center+FVector(0,0,58),Center-FVector(0,0,Half+96.),GroundTypes,FloorQ);
            S.bGrounded=Ground&&Floor.ImpactNormal.Z>.48;
            if(S.bGrounded){
                Action.Heavy=.87;Action.Thump=.36;Action.Slam=Floor.ImpactPoint;Action.Up=Floor.ImpactNormal;
                Action.Wave.Begin(S);
                HitFeedback(Floor,-Floor.ImpactNormal,4);ActionAudio(6);
            }
        }
        if(Before<173.&&F>=173.&&LongBlade)ActionAudio(1);
        if(F>=S.EndFrame){
            const float Cost=S.Step==2?25.f:9.f;
            if(bNPCPreview&&S.Step==0&&!S.bDeflected&&bInRange&&Opponent.IsValid()&&
                Response<=0.&&((uint32(PersonSeed)+uint32(Action.Seconds*2.))%3u)==0){
                auto* Rival=Opponent.Get();
                const auto Offset=Rival->GetActorLocation()-GetActorLocation();
                if(Rival->Inventory.health>0.&&Offset.SizeSquared()<156.*156.&&
                    FVector::DotProduct(Offset.GetSafeNormal2D(),Facing)>.74)S.Queued=1.;
            }
            if(S.Step<(LongBlade?3:2)&&(S.Queued>0.||(bTrigger&&S.bHeldChain))&&Stamina>=Cost){
                S.Step++;Stamina-=Cost;S.Queued=0.;S.LastPress=F;
                S.EndFrame=S.Step==1?45.:S.Step==2?59.:194.;
                if(S.Step==3)ActionAudio(9);
            }else S.Recover=.0001;
            if(S.Recover>0.)break;
        }
    }
    PoseDelay=0.;
}

void ANRCharacter::ToggleCover(){
    auto& C=Action.Cover;
    if(C.Stuck){C.Stuck=false;return;}
    if(MenuActive()||!Armed()||IsMelee()||Action.Follow.Active()||!GetCharacterMovement()->IsMovingOnGround())return;
    const FVector Origin=GetActorLocation();
    const double Yaw=GetControlRotation().Yaw;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(NRWallBrace),true,this);
    double Best=1.e6;
    for(double Angle:{0.,-28.,28.,-60.,60.}){
        const FVector Axis=FRotator(0.,Yaw+Angle,0.).Vector();
        for(double Z:{-23.,12.}){
            const FVector At=Origin+FVector(0.,0.,Z);
            FHitResult Hit;
            if(!GetWorld()->LineTraceSingleByChannel(Hit,At,At+Axis*127.,ECC_Visibility,Query)
               ||FMath::Abs(Hit.ImpactNormal.Z)>.32||!Hit.GetComponent()||Cast<APawn>(Hit.GetActor()))continue;
            const double Score=Hit.Distance+FMath::Abs(Angle)*.36;
            if(Score>=Best)continue;
            Best=Score;C.Point=Hit.ImpactPoint;C.Normal=Hit.ImpactNormal.GetSafeNormal2D();C.Wall=Hit.GetComponent();
        }
    }
    if(Best>500.)return;
    C.Stuck=true;C.Sign=Shoulder;C.Refresh=0.;C.Exposed=false;
    bSprinting=false;GetCharacterMovement()->StopMovementImmediately();
    const double Distance=FVector::DotProduct(Origin-C.Point,C.Normal);
    FHitResult Block;SetActorLocation(Origin+C.Normal*(48.-Distance),true,&Block);
    UpdateCover(0.f);
}
void ANRCharacter::UpdateCover(float D){
    auto& C=Action.Cover;
    if(!C.Stuck&&C.Stance<=0.&&C.Lean<=0.)return;
    if(C.Stuck&&(!C.Wall.IsValid()||!Armed()||IsMelee()||MenuActive()||GetCharacterMovement()->IsFalling()||bSprinting))C.Stuck=false;
    C.Refresh-=D;
    if(C.Stuck&&C.Refresh<=0.){
        C.Refresh=.07;
        const FVector P=GetActorLocation();
        const FVector Right=FVector::CrossProduct(-C.Normal,FVector::UpVector)*-1.;
        FCollisionQueryParams Query(SCENE_QUERY_STAT(NREdgePeek),true,this);
        auto CastWall=[&](double Offset,double Height,FHitResult& Hit){
            const FVector At=P+Right*Offset+FVector(0.,0.,Height);
            return GetWorld()->LineTraceSingleByChannel(Hit,At,At-C.Normal*88.,ECC_Visibility,Query)
                &&!Cast<APawn>(Hit.GetActor())&&FVector::DotProduct(Hit.ImpactNormal,C.Normal)>.69;
        };
        FHitResult Low,High,Edge;
        if(!CastWall(0.,-23.,Low)&&!CastWall(0.,7.,Low))C.Stuck=false;
        else{
            C.Point=Low.ImpactPoint;C.Normal=Low.ImpactNormal.GetSafeNormal2D();C.Wall=Low.GetComponent();
            C.Low=!CastWall(0.,45.,High);
            bool Clear=!CastWall(34.*C.Sign,41.,Edge);
            if(!Clear&&!C.Low&&!CastWall(-34.*C.Sign,41.,Edge)){C.Sign=-C.Sign;Clear=true;}
            C.Exposed=Clear||C.Low;
        }
    }
    C.Stance=FMath::FInterpConstantTo(C.Stance,C.Stuck?1.:0.,D,4.);
    C.Lean=FMath::FInterpConstantTo(C.Lean,C.Stuck&&C.Exposed&&(bAiming||bTrigger||Action.SinceShot<.26)?1.:0.,D,5.3);
}
void ANRCharacter::ZoomWeapon(int32 Dir){
    if(Gun==NRAction::Marksman&&bAiming&&!Action.Follow.Active()){
        Action.Zoom=FMath::Clamp(Action.Zoom+Dir,0,2);ActionAudio(3);
    }
}
void ANRCharacter::WeaponTurn(float Value){
    if(MenuActive()||Action.Follow.Camera()||Action.Slash.Active())return;
    const double Gain=FMath::Lerp(1.-.3*Action.Aim,.94/NRActionCamera::Zoom(Action.Zoom),Action.Optic);
    AddControllerYawInput(float(Value*Gain));
}
void ANRCharacter::WeaponPitch(float Value){
    if(MenuActive()||Action.Follow.Camera()||Action.Slash.Active())return;
    const double Gain=FMath::Lerp(1.-.3*Action.Aim,.94/NRActionCamera::Zoom(Action.Zoom),Action.Optic);
    AddControllerPitchInput(float(Value*Gain));
}
void ANRCharacter::UpdateAim(float D){
    const bool Weapon=Armed()&&!IsMelee();
    const bool Ready=Weapon&&bAiming&&Loading<=0&&SwapDelay<=0&&!Action.Follow.Active()&&!MenuActive();
    Action.Hold=Action.bAimHeld&&Loading<=0&&!Action.Follow.Active()?Action.Hold+D:0.;
    Action.Aim=FMath::FInterpConstantTo(Action.Aim,Ready?1.:0.,D,Ready?3.7:5.);
    const bool Magnify=Ready&&Gun==NRAction::Marksman&&Action.Hold>.28&&Action.LensReturn<=0.&&Action.SinceShot>.52&&Action.Bolt>=NRCombat::CycleEnd(Gun);
    Action.Optic=FMath::FInterpConstantTo(Action.Optic,Magnify?1.:0.,D,Magnify?2.6:5.);
    Action.Stability=FMath::FInterpConstantTo(Action.Stability,Ready&&GetVelocity().Size2D()<22.?1.:0.,D,Ready?1.35:4.);
    Action.FocusPoll-=D;
    if(!Weapon||MenuActive()||Action.Follow.Active()||!Controller){
        Action.Focus.Reset();Action.Range=Action.Lock=0.;return;
    }
    if(Action.FocusPoll<=0.){
        Action.FocusPoll=Ready?.04:.096;
        if(auto* PC=Cast<APlayerController>(Controller)){
            FVector View;FRotator Look;PC->GetPlayerViewPoint(View,Look);
            const double Distance=NRAction::Guns[Gun].reach;
            FShotQuery Ray(this,Distance);
            FHitResult At;double Multiplier=1.;
            const bool Contact=Ray.Trace(View,View+Look.Vector()*Distance,At,Multiplier);
            auto* Focus=Contact?Cast<ANRCharacter>(At.GetActor()):nullptr;
            if(Action.Focus.Get()!=Focus)Action.Lock=0.;
            Action.Focus=Focus&&Focus->bPolicePreview?Focus:nullptr;
            Action.Range=Contact?FVector::Dist(At.ImpactPoint,GetActorLocation())*.01:0.;
        }
    }
    Action.Lock=FMath::FInterpConstantTo(Action.Lock,Action.Focus.IsValid()?1.:0.,D,5.6);
}
void ANRCharacter::UpdateAction(float D){
    Action.Seconds+=D;Action.SinceShot+=D;
    auto Count=[D](double& Value){Value=FMath::Max(0.,Value-D);};
    const bool WaveLive=Action.Heavy>0.;
    Count(Action.Warn);Count(Action.Thump);Count(Action.Heavy);Count(Action.Counter);Count(Action.HitPulse);
    Count(Action.GuardFlash);Count(Action.ScoreTime);Count(Action.Chain);Count(Action.LensReturn);Count(Action.Empty);
    if(Action.Chain<=0.&&!Action.Slash.Active())Action.HitCount=0;
    if(WaveLive){
        if(!MenuActive()&&Inventory.health>0.)StepGroundWave(.87-Action.Heavy);
        else Action.Heavy=0.;
        if(Action.Heavy<=0.)Action.Wave=NRCombat::FGroundWave{};
    }
    Action.Flinch=FMath::FInterpTo(Action.Flinch,0.,D,7.6);
    if(Inventory.health<=0.)return;
    if(!bNPCPreview){
        if(MenuActive()||!Armed()){
            if(Action.Slash.Active()||Action.Follow.Active()||Action.Optic>0.||InCover())StopForPanel();
        }
        FollowShot(D);UpdateCover(D);UpdateAim(D);UpdateDuel();
    }
    if(IsMelee()||Action.Slash.Active()){
        const bool Block=IsMelee()&&SwapDelay<=0&&bAiming&&!Action.Slash.Active()&&Stamina>1.f;
        Action.Slash.Guard=FMath::FInterpConstantTo(Action.Slash.Guard,Block?1.:0.,D,7.);
        StepAttack(D);
    }
    if(!bNPCPreview)Action.Flow=FMath::FInterpConstantTo(Action.Flow,Action.Slash.Active()?1.:0.,D,3.2);
}

bool ANRCharacter::TrackCamera(float D,FMinimalViewInfo& Out){
    if(bNPCPreview||bTransitManaged||MenuActive())return false;
    using V=FVector;
    auto& A=Action;
    const V Origin=GetActorLocation();
    const FRotator Look=GetControlRotation();
    FCollisionQueryParams Q(SCENE_QUERY_STAT(NRActionCameraClearance),false,this);
    auto Clear=[&](V Center,V Position,double Radius){
        FHitResult Obstacle;
        if(GetWorld()->SweepSingleByChannel(Obstacle,Center,Position,FQuat::Identity,ECC_Camera,FCollisionShape::MakeSphere(float(Radius)),Q)){
            if(Obstacle.bStartPenetrating)return Center;
            return Obstacle.Location+Obstacle.ImpactNormal*2.;
        }
        return Position;
    };
    auto Blend=[&](V Eye,V At,double Fov,double Alpha,double Roll=0.){
        const auto Delta=At-Eye;
        if(Delta.SizeSquared()<.1||Alpha<=0.)return;
        auto Rot=Delta.Rotation();Rot.Roll=Roll;
        Out.Location=FMath::Lerp(Out.Location,Eye,Alpha);
        Out.Rotation=FQuat::Slerp(Out.Rotation.Quaternion(),Rot.Quaternion(),Alpha).Rotator();
        Out.FOV=float(FMath::Lerp(double(Out.FOV),Fov,Alpha));
    };
    if(Inventory.health<=0.){
        if(bSwimming)return false;
        // Ground framing follows the same leading shoulder and landing
        // direction as the rig. Return to the normal arm before respawn.
        const auto& Hit=A.Reaction;
        const double Clock=DownTime;
        const double Down=NRTrack::Ease(Clock,.11,.83);
        const double Settle=NRTrack::Ease(Clock,.78,3.8);
        const double Fade=NRTrack::Ease(Clock,0.,.43)*(1.-NRTrack::Ease(Clock,5.,5.97));
        const V Axis=GetActorQuat().RotateVector(Hit.Landing);
        const double Hip=-GetCapsuleComponent()->GetScaledCapsuleHalfHeight()+20.;
        const V At=Origin+Axis*(27.*Down*Hit.Room)+V(0.,0.,FMath::Lerp(27.,Hip+.43*Hit.ShoulderZ,Down));
        const double Bearing=Look.Yaw+Hit.Side*(24.*Down+14.*Settle);
        const V Desired=At-FRotator(0.,Bearing,0.).Vector()*(248.-51.*Down+56.*Settle)
            +V(0.,0.,66.+Down*31.+142.*Settle);
        const V Pivot=Origin+V(0.,0.,FMath::Lerp(24.,Hip+21.,Down));
        Blend(Clear(Pivot,Desired,9.),At,64.-9.*Down+8.*Settle,Fade,Hit.Side*Down*(1.-Settle)*3.1);
        Out.Location=Clear(Pivot,Out.Location,7.);
        return true;
    }
    if(A.Follow.Camera()){
        const auto& S=A.Follow;
        const V P=NRActionCamera::Projectile(S);
        const V Dir=(S.B-S.A).GetSafeNormal();
        const auto Local=Dir.Rotation().Quaternion();
        const double T=FMath::Clamp(S.Clock/S.Flight,0.,1.);
        const double End=NRTrack::Ease(T,.77,1.);
        if(S.Victim.IsValid())Q.AddIgnoredActor(S.Victim.Get());
        const V Offset=Local.RotateVector(V(-53.-End*202.,-7.-End*83.,6.+End*56.));
        const V Target=Clear(P-Dir*3.,P+Offset,4.);
        Blend(Target,P+Dir*FMath::Lerp(32.,4.,End),34.+End*18.,1.,2.2*FMath::Sin(T*PI*2.));
        if(S.Fired&&S.Clock>S.Flight+.50){
            // A cut back to the shoulder avoids flying through the entire
            // travelled distance when the target is hundreds of metres away.
            Out.Location=Clear(Origin+V(0,0,42),Origin+FRotator(0.,Look.Yaw,0.).RotateVector({-131.,53.*Shoulder,65.}),10.);
            Out.Rotation=Look;Out.FOV=float(60.+8.*NRTrack::Ease(S.Clock-S.Flight,.5,.66));
        }
        return true;
    }
    if(A.Flow>0.&&IsMelee()){
        // Full two-person frame, an orbit towards the eyes as the shoulders
        // coil, pull back for the jump, then settle at knee height on impact.
        struct FCameraKey{double F,Yaw,Distance,Z,Ahead,Level,Fov,Roll;};
        static constexpr FCameraKey Keys[]={
            {0,12,335,92,62,18,72,0},{9,42,303,68,58,12,69,-2},
            {15,68,280,43,68,25,68,2},{26,61,313,47,75,19,70,0},
            {38,77,278,35,67,23,67,-3},{53,85,263,32,75,18,64,2},
            {59,96,259,35,65,26,63,0},{67,133,130,44,13,49,52,-4},
            {76,152,84,54,5,52,44,-5},{87,177,79,46,3,45,42,2},
            {93,203,110,38,8,42,48,3},{99,246,245,37,56,29,61,4},
            {107,274,320,-12,73,-16,72,1},{115,284,340,-26,78,-37,69,0},
            {121,291,274,46,70,-7,67,-2},{124,297,231,12,69,-29,72,3},
            {133,309,286,6,66,-26,74,0},{151,321,312,13,52,-12,71,0},
            {172,333,279,65,44,29,61,1},{194,360,338,75,72,25,76,0}
        };
        const auto& S=A.Slash;
        const double Frame=S.Active()?S.Frame:A.LastFrame;
        auto At=[&](double FCameraKey::*Field){return NRTrack::At(Keys,Frame,Field);};
        const FRotator Angle(0.,S.Active()?S.Yaw:Look.Yaw,0.);
        V Center=Origin+Angle.Vector()*At(&FCameraKey::Ahead)+V(0,0,At(&FCameraKey::Level));
        // Keep a reacting target in the two-shot. During the tight
        // wind-up remove the bias to keep the blade and face centred.
        if(const auto* Opp=A.LastVictim.Get();Opp&&A.Chain>0.&&!Opp->IsHidden()){
            const auto Relative=Opp->GetActorLocation()-Origin;
            const auto Target=Origin+Relative*.45+V(0.,0.,At(&FCameraKey::Level)-Opp->Fall*32.);
            if(Relative.SizeSquared()<278.*278.&&FVector::DotProduct(Relative,Angle.Vector())>0.){
                const double Close=NRTrack::Ease(Frame,55.,68.)*(1.-NRTrack::Ease(Frame,93.,107.));
                Center+=((Target-Center)*((1.-Close)*NRTrack::Ease(A.Chain,0.,.32))).GetClampedToMaxSize(36.);
            }
        }
        const V Pivot=Origin+V(0,0,FMath::Clamp(At(&FCameraKey::Level),-20.,54.));
        const V Eye=Center-FRotator(0.,Angle.Yaw+At(&FCameraKey::Yaw)*Shoulder,0.).Vector()*At(&FCameraKey::Distance)
            +V(0,0,At(&FCameraKey::Z)-At(&FCameraKey::Level));
        const double Amount=NRTrack::Ease(A.Flow,0.,1.);
        Blend(Clear(Pivot,Eye,9.),Center,At(&FCameraKey::Fov),Amount,At(&FCameraKey::Roll)*Shoulder);
        Out.Location=Clear(Pivot,Out.Location,8.);
    }else if(Armed()&&!IsMelee()){
        const auto& C=A.Cover;
        const double Hip=C.Stance*(C.Low?48.:15.)*(1.-C.Lean*(C.Low?1.:.45));
        const double Side=(C.Low?8.:29.)*C.Lean*C.Sign;
        const V Offset=GetActorQuat().RotateVector({0.,Side,-Hip});
        const V Pivot=Origin+V(0.,0.,39.-Hip);
        const auto XY=FRotator(0,Look.Yaw,0);
        const auto CamSide=C.Stance>.1?C.Sign:Shoulder;
        const V ShoulderEye=Origin+Offset+XY.RotateVector({0.,(42.+9.*A.Aim)*CamSide,54.+9.*A.Aim})-
            Look.Vector()*(Gun==0?132.:148.);
        if(InFirstPerson()){
            if(C.Stance>0.)Out.Location=Clear(Pivot,Out.Location+Offset,5.);
        }else{
            const double ShoulderBlend=FMath::Max(A.Aim,C.Stance*.68);
            const auto Eye=Clear(Pivot,ShoulderEye,9.);
            const double Reduce=FMath::Clamp((V::Dist(Eye,Pivot)-27.)/62.,0.,1.);
            Blend(Eye,Eye+Look.Vector()*9200.,Gun==0?61.:56.,ShoulderBlend*Reduce,C.Lean*C.Sign*2.);
        }
        if(A.Optic>0.){
            const double Alpha=NRTrack::Ease(A.Optic,0.,1.);
            const V Lens=Clear(Pivot,Origin+GetActorQuat().RotateVector(HeadViewOffset())+Offset+Look.Vector()*11.,5.);
            const double Fov=FMath::RadiansToDegrees(2.*FMath::Atan(FMath::Tan(FMath::DegreesToRadians(40.))/NRActionCamera::Zoom(A.Zoom)));
            Blend(Lens,Lens+Look.Vector()*17000.,Fov,Alpha);
        }
        Out.Rotation.Pitch+=Recoil*(Gun==3?.49:.22)*(1.-.8*A.Optic);
        Out.Rotation.Roll+=Recoil*.31;
    }
    if(A.Thump>0.)Out.Rotation.Pitch+=A.Thump*FMath::Sin(A.Thump*84.)*4.8;
    if(A.Flinch>.01)Out.Rotation.Roll+=FMath::Sin(A.YawDamage)*A.Flinch*2.4;
    return true;
}
