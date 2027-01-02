#include "Components/AudioComponent.h"
bool ANRCharacter::MenuActive()const{
    const auto* PC=Cast<APlayerController>(Controller);
    const auto* H=PC?Cast<ANRHUD>(PC->GetHUD()):nullptr;
    return H&&(H->IsMapOpen()||H->IsEquipmentOpen()||H->IsMenuOpen());
}
bool ANRCharacter::Armed()const{
    return Inventory.equipped==2&&!HandlingDoor()&&!bHoldingLine&&!bSwimming&&!bTransitManaged&&Inventory.health>0&&!IsHidden();
}
bool ANRCharacter::CanShoot()const{
    if(!Armed()||IsMelee()||Action.Follow.Active()||Action.Bolt<NRCombat::CycleEnd(Gun)||Loading>0||SwapDelay>0||Mags[Gun].cooldown>0||GetCharacterMovement()->MovementMode==MOVE_None)return false;
    if(bNPCPreview)return bPolicePreview&&bInRange&&Opponent.IsValid();
    if(!IsPlayerControlled()||MenuActive())return false;
    const auto* GM=GetWorld()->GetAuthGameMode<ANRGameMode>();
    return !GM||(!GM->IsMapBusy()&&!GM->IsEarthPreview());
}
void ANRCharacter::Equip(int32 Slot){SwitchGear(Slot,Gun);}
void ANRCharacter::SwitchGear(int32 Slot,int32 Which){
    if(Inventory.health<=0||Which<0||Which>=NRAction::WeaponCount)return;
    const bool DrawAllowed=!HandlingDoor()&&!bHoldingLine&&!bSwimming&&!bTransitManaged&&!IsHidden();
    const auto& Old=Action.Exchange;
    const int32 From=Old.Active()?(Old.Display()?Old.Item():INDEX_NONE):Armed()?Gun:INDEX_NONE;
    const int32 To=Slot==2?Which:INDEX_NONE;
    if(!Inventory.Select(Slot))return;
    const auto Wall=Action.Cover;
    const bool KeepWall=Wall.Stuck&&To>=0&&!NRAction::Blade(To)&&DrawAllowed;
    ClearAction(false);Gun=Which;Loading=0;PoseDelay=0;
    if(KeepWall)Action.Cover=Wall;
    if(!bNPCPreview&&DrawAllowed&&From!=To){
        auto& Move=Action.Exchange;
        Move.Begin(From,To);
        if(From>=0&&Rig&&Rig->Held==From&&Rig->HasContact){
            Move.Captured=true;Move.Start=Rig->LastPose;
            for(int32 I=0;I<2;++I){Move.Palms[I]=Rig->LastHands[I];Move.Axes[I]=Rig->LastAxes[I];}
        }
        SwapDelay=float(Move.End/24.);
    }else SwapDelay=bNPCPreview&&To>=0?.22f:0.f;
    Torch->SetVisibility(Inventory.torch&&!bNPCPreview&&!bSwimming);
}
void ANRCharacter::SelectGun(int32 Type){
    if(Type<0||Type>=NRAction::WeaponCount||Inventory.health<=0||bTransitManaged||MenuActive()||bSwimming)return;
    if(Inventory.equipped==2&&Type==Gun)return;
    SwitchGear(2,Type);
}
void ANRCharacter::NextGun(){SelectGun(Inventory.equipped==2?(Gun+1)%NRAction::WeaponCount:Gun);}
void ANRCharacter::UseGear(){
    if(bNPCPreview||bTransitManaged||bSwimming||Inventory.health<=0||MenuActive())return;
    if(Armed()){if(IsMelee())StartAttack();else FireShot();return;}
    Inventory.ToggleTorch();Torch->SetVisibility(Inventory.torch);
}
void ANRCharacter::PullTrigger(){
    if(!Armed()||MenuActive()||!IsPlayerControlled())return;
    bTrigger=true;
    if(IsMelee()){StartAttack();return;}
    if(Gun==NRAction::Shotgun&&Loading>0&&Mags[Gun].ammo>0&&LoadProgress()>.1){
        Loading=0.;Action.ReloadPhase=0;ActionAudio(3);
    }
    if(SwapDelay>0)Action.ReloadLatched=false;
    if(SwapDelay>0||(!Action.Follow.Active()&&Action.Bolt<NRCombat::CycleEnd(Gun)&&NRCombat::CycleEnd(Gun)-Action.Bolt<.17)){Action.bPendingPress=true;return;}
    FireShot();
}
void ANRCharacter::ReloadGear(){
    if(!Armed()||IsMelee()||Action.Follow.Active()||Loading>0||Mags[Gun].ammo>=NRAction::Guns[Gun].capacity||Mags[Gun].reserve<=0)return;
    if(!bNPCPreview&&MenuActive())return;
    if(SwapDelay>0||Action.Bolt<NRCombat::CycleEnd(Gun)){Action.ReloadLatched=true;Action.bPendingPress=false;return;}
    Action.ReloadLatched=false;
    ShellCount=FMath::Min(NRAction::Guns[Gun].capacity-Mags[Gun].ammo,Mags[Gun].reserve);Inserted=0;
    Loading=float(NRCombat::LoadSeconds(Gun,ShellCount));Action.ReloadPhase=0;Action.Dropped=false;Action.bPendingPress=false;
    Action.Hold=0.;ActionAudio(2);
}
float ANRCharacter::SpreadPixels()const{
    if(IsMelee())return 0;
    return (Gun==2?14.f:Gun==3?2.1f:3.7f)+(bAiming?0.f:5.5f)+Recoil*3.8f+FMath::Min(8.f,float(GetVelocity().Size2D()*.014));
}
void ANRCharacter::GunSound(bool Reload){
    // Short, original per-shot PCM. A mechanical clack, transient, low report
    // and damped early reflections, with no dependency on editor audio assets.
    constexpr int Rate=24000;
    const double Life=Reload?.58:Gun==3?.91:Gun==2?.53:Gun==1?.31:.39;
    auto* Sound=NewObject<USoundWaveProcedural>();
    Sound->NumChannels=1;Sound->SetSampleRate(Rate);Sound->Duration=float(Life);
    TArray<int16> PCM;PCM.SetNumUninitialized(int32(Life*Rate));
    double Bass=0.,Mid=0.;
    const double Freq=Gun==3?61.:Gun==0?154.:Gun==1?119.:83.;
    FRandomStream Noise(FMath::Rand());
    for(int I=0;I<PCM.Num();++I){
        const double T=double(I)/Rate;
        const double N=Noise.FRand()*2.-1.;Bass+=.067*(N-Bass);Mid+=.27*(N-Mid);
        double V=0;
        if(Reload){
            for(double At:{.012,.259,.401,.446})if(T>=At){
                const double U=T-At;
                V+=(.6*N+.34*FMath::Sin(U*9100.))*FMath::Exp(-92.*U);
            }
        }else{
            V=.54*N*FMath::Exp(-T*140.)+Mid*FMath::Exp(-T*30.)+Bass*2.1*FMath::Exp(-T*9.);
            V+=.57*FMath::Sin(2.*PI*Freq*(T*.61+.013*(1.-FMath::Exp(-T*78.))))*FMath::Exp(-T*24.);
            for(double At:{.055,.103,.177})if(T>At)V+=Mid*.32*FMath::Exp(-32.*(T-At));
        }
        PCM[I]=int16(27000.*FMath::Clamp(V,-1.,1.)*FMath::Min(1.,(Life-T)*65.));
    }
    Sound->QueueAudio(reinterpret_cast<const uint8*>(PCM.GetData()),PCM.Num()*sizeof(int16));
    auto* Listener=GetWorld()->GetFirstPlayerController();
    const double Range=Listener&&Listener->GetPawn()?FVector::Dist(GetActorLocation(),Listener->GetPawn()->GetActorLocation()):0;
    const float Volume=float((Reload?.28:.76)/(1.+Range*.00065));
    if(auto* Audio=UGameplayStatics::SpawnSoundAtLocation(this,Sound,GetActorLocation(),FRotator::ZeroRotator,Volume,FMath::FRandRange(.96f,1.045f)))
        Audio->StopDelayed(float(Life+.09));
}
void ANRCharacter::ShotFX(const FVector& Start,const FVector& End,const FVector& Direction,bool Impact){
    FlashTime=.062f;Flash->SetWorldLocation(Start);Flash->SetVisibility(true);
    FNRHumanRig Part;
    const auto WorldToLocal=GetActorTransform().Inverse();
    auto Beam=[&](FVector A,FVector B,double Width,FLinearColor Colour){
        A=WorldToLocal.TransformPosition(A);B=WorldToLocal.TransformPosition(B);
        Part.Block(0,(A+B)*.5,FVector((B-A).Size(),Width,Width),Colour,(B-A).Rotation());
    };
    const FVector Axis=Direction.GetSafeNormal();
    Beam(Start,Start+Axis*(Gun==2?24.:15.),3.9,FLinearColor(1,.61f,.17f));
    for(int I=0;I<5;I++)
        Beam(Start,Start+FMath::VRandCone(Axis,.44f)*FMath::FRandRange(7.f,18.f),1.21,FLinearColor(1,.35f,.06f));
    const double Distance=FVector::Dist(Start,End);
    if(Distance>210.)Beam(End-Axis*FMath::Min(.62*Distance,780.),End,1.13,FLinearColor(1.f,.76f,.36f));
    if(Impact)for(int I=0;I<6;I++)Beam(End,End+FMath::VRandCone(-Axis,1.3f)*FMath::FRandRange(7.f,23.f),.92,FLinearColor(.93f,.57f,.21f));
    Part.Put(0,FVector::ZeroVector);Part.Positions.SetNum(Part.Rest.Num());Part.Normals.SetNum(Part.Rest.Num());
    Part.Tangents.SetNum(Part.Rest.Num());Part.Upload(Effects);
    Effects->SetAbsolute(true,true,true);Effects->SetWorldTransform(GetActorTransform());Effects->SetVisibility(true);
}
// The reticle, optical range display and muzzle sample identical body volumes.
struct ANRCharacter::FShotQuery {
    UWorld* World;
    FCollisionQueryParams Q;
    TArray<ANRCharacter*,TInlineAllocator<16>> People;
    FShotQuery(ANRCharacter* User,double Reach):World(User->GetWorld()),Q(SCENE_QUERY_STAT(NRShoulderShot),true,User){
        for(TActorIterator<ANRCharacter> It(World);It;++It){
            auto* Other=*It;if(Other==User)continue;
            Q.AddIgnoredActor(Other);
            if(Other->Inventory.health>0&&!Other->bTransitManaged&&!Other->IsHidden()&&
                FVector::DistSquared(User->GetActorLocation(),Other->GetActorLocation())<FMath::Square(Reach+650.))People.Add(Other);
        }
    
    }
    bool Trace(const FVector& From,const FVector& To,FHitResult& Hit,double& Factor){
        bool Found=World->LineTraceSingleByChannel(Hit,From,To,ECC_Visibility,Q);
        Found=NRImpact::Trace(World,From,To,Hit)||Found;
        double Best=Found?Hit.Time:1.;
        const auto Delta=To-From;
        if(Delta.IsNearlyZero())return Found;
        for(auto* Other:People){
            if(Other->Inventory.health<=0)continue;
            const auto P=Other->GetActorLocation();
            if(FVector::DistSquared(FMath::ClosestPointOnSegment(P,From,To),P)>205.*205.)continue;
            const auto Xform=Other->GetActorTransform();
            const auto O=Xform.InverseTransformPosition(From);
            const auto D=Xform.InverseTransformVector(Delta);
            auto Volume=[&](const FTransform& Pose,FVector Centre,FVector Extent,double Multiplier){
                const auto A=(Pose.InverseTransformPosition(O)-Centre)/Extent;
                const auto B=Pose.InverseTransformVector(D)/Extent;
                const double C=FVector::DotProduct(A,B),K=B.SizeSquared(),Disc=C*C-K*(A.SizeSquared()-1.);
                if(Disc<0||K<1.e-8)return;
                const double T=(-C-FMath::Sqrt(Disc))/K;
                if(T<0||T>=Best)return;
                Best=T;Factor=Multiplier;Found=true;
                const auto Point=From+Delta*T;
                Hit=FHitResult(Other,Other->GetCapsuleComponent(),Point,-Delta.GetSafeNormal());
                Hit.bBlockingHit=true;Hit.Location=Hit.ImpactPoint=Point;Hit.TraceStart=From;Hit.TraceEnd=To;
                Hit.Time=float(T);Hit.Distance=float(Delta.Size()*T);
            };
            using R=FNRHumanRig;
            if(!Other->Rig||!Other->Figure->IsVisible()){
                Volume(FTransform::Identity,FVector(0,0,6),FVector(21,27,80),1.);
                continue;
            }
            const auto& Poses=Other->Rig->Pose;
            Volume(Poses[R::Skull],{0,0,0},{11.8,10.2,14.3},1.85);
            Volume(Poses[R::Spine],{0,0,32},{14.7,22.3,29.6},1.);
            Volume(Poses[R::Hips],{0,0,2},{13.,18.,13.},.92);
            for(int Side=0;Side<2;Side++){
                const int J=R::LThigh+6*Side;
                Volume(Poses[J],{0,0,20},{10.4,9.1,23.3},.73);
                Volume(Poses[J+1],{0,0,20},{7.8,7.1,23.4},.65);
                Volume(Poses[J+2],{4,0,-1},{14.1,6.2,7.9},.56);
                Volume(Poses[J+3],{0,0,14},{8.2,7.8,19.2},.75);
                Volume(Poses[J+4],{0,0,14},{6.4,6.2,17.5},.62);
                Volume(Poses[J+5],{0,0,5},{4.4,4.9,8.3},.58);
            }
        }
        return Found;
    }
};
void ANRCharacter::FireShot(){
    if(!CanShoot())return;
    auto& Mag=Mags[Gun];const auto& Spec=NRAction::Guns[Gun];
    if(Mag.ammo<=0){if(Mag.reserve>0)ReloadGear();else if(Action.Empty<=0.){ActionAudio(3);Action.Empty=.48;}return;}
    FShotQuery Ray(this,Spec.reach);
    auto Trace=[&](FVector From,FVector To,FHitResult& Hit,double& Factor){return Ray.Trace(From,To,Hit,Factor);};
    const FVector Chest=GetActorLocation()+GetActorQuat().RotateVector({0.,Action.Cover.Sign*Action.Cover.Lean*25.,
        39.-Action.Cover.Stance*(Action.Cover.Low?48.:15.)*(1.-Action.Cover.Lean)});
    FVector Goal=TargetPoint;
    if(!bNPCPreview){
        FVector View;FRotator Look;CastChecked<APlayerController>(Controller)->GetPlayerViewPoint(View,Look);
        Goal=View+Look.Vector()*(Spec.reach+420.);
        FHitResult Focus;double CameraFactor=1.;
        // Resolve the reticle ray first, then independently test the muzzle
        // path. A shoulder camera peeking past a wall can't shoot through it.
        if(Trace(View,Goal,Focus,CameraFactor))Goal=Focus.ImpactPoint;
        SetActorRotation(FRotator(0,Look.Yaw,0));
    }
    if((Goal-Chest).IsNearlyZero())return;
    --Mag.ammo;Mag.cooldown=Spec.interval;Raise=1;PoseDelay=0;Action.SinceShot=0.;Action.Bolt=0.;Action.SpentCase=Gun;UpdateHuman(0);
    const auto& Socket=Rig->Pose[FNRHumanRig::Receiver];
    const FVector Start=GetActorTransform().TransformPosition(Socket.TransformPosition({FNRHumanRig::Barrel(Gun),0,7.42}));
    FHitResult Occlusion;
    double BlockFactor=1.;const bool Blocked=Trace(Chest,Start,Occlusion,BlockFactor);
    const double Range=FVector::Dist(Start,Goal);
    const FVector Aim=FVector::DotProduct(Goal-Start,Goal-Chest)<=0.?(Goal-Chest).GetSafeNormal():(Goal-Start).GetSafeNormal();
    const double Cone=bNPCPreview?.016+FMath::Min(.023,Range*.000005):
        Action.Optic>.80?Spec.cone*(1.-Action.Stability*.80)+GetVelocity().Size2D()*.000006:
        Spec.cone*(bAiming?.58:1.35)+.0023*Recoil+FMath::Min(.011,GetVelocity().Size2D()*.000019)+(Gun==3&&!bAiming?.033:0.);
    if(!bNPCPreview){
        if(AlertTime<=0)ReportIncident(.52);
        AlertTime=11.f;
        for(TActorIterator<ANRCharacter> It(GetWorld());It;++It)
            if(*It!=this&&FVector::DistSquared(It->GetActorLocation(),Chest)<4600.*4600.)It->Alarm(Chest);
    }
    for(int I=0;I<Spec.pellets;++I){
        FHitResult Hit=Occlusion;
        const FVector Dir=FMath::VRandCone(Aim,float(Cone));
        FVector End=Start+Dir*Spec.reach;
        double Multiplier=BlockFactor;const bool Contact=Blocked||Trace(Start,End,Hit,Multiplier);
        if(Contact){
            End=Hit.ImpactPoint;
            auto* Victim=Cast<ANRCharacter>(Hit.GetActor());
            const double Distance=FVector::Dist(Start,End);
            const double Attenuation=1.-.48*FMath::Clamp((Distance/Spec.reach-.26)/.74,0.,1.);
            const float Power=float((bNPCPreview?9.5:Spec.damage)*Attenuation);
            if(!bNPCPreview&&Gun==NRAction::Marksman&&Action.Optic>.8&&!Blocked&&Victim&&
                Victim->bPolicePreview&&Distance>1200.&&Victim->Inventory.health>0){
                auto& Fly=Action.Follow;Fly=NRCombat::FFollow{};
                Fly.Clock=0.;Fly.A=Start;Fly.B=End;Fly.Normal=Hit.ImpactNormal;Fly.Victim=Victim;
                Fly.Offset=End-Victim->GetActorLocation();Fly.Hit=Hit;Fly.Power=Power;Fly.Factor=Multiplier;
                Fly.Flight=FMath::Clamp(.82+Distance/13400.,.97,1.42);
                Action.Optic=0.;Action.LensReturn=0.;bTrigger=false;Action.Hold=0.;
            }else ResolveContact(Victim,Hit,Dir,Power,Multiplier);
        }
        if(!I)ShotFX(Blocked?Chest:Start,Action.Follow.Camera()?Start+Dir*25.:End,Dir,Contact&&!Action.Follow.Camera());
        if(Blocked)break;
    }
    GunSound(false);Recoil=FMath::Min(3.9f,Recoil+float(Spec.kick));
    if(!bNPCPreview&&!Action.Follow.Camera()){
        AddControllerPitchInput(-float(Spec.kick)*(bAiming?.33f:.58f));
        AddControllerYawInput(FMath::FRandRange(-.22f,.22f)*float(Spec.kick));
    }
}

void ANRCharacter::Alarm(const FVector& Origin){
    if(!bNPCPreview||bTransitManaged||Inventory.health<=0||bPolicePreview)return;
    Danger=Origin;Fear=FMath::FRandRange(4.5f,7.7f);
}
bool ANRCharacter::FleeDirection(FVector& Dir)const{
    if(Fear<=0||bPolicePreview)return false;
    Dir=(GetActorLocation()-Danger).GetSafeNormal2D()*1200.;return true;
}
void ANRCharacter::Engage(ANRCharacter* Other,bool Visible){
    const bool Active=Visible&&bPolicePreview&&Other&&Other->IsThreat()&&Other->Gear().health>0
        &&!Other->IsTransitManaged()&&!Other->IsHidden();
    if(Active&&!bInRange){Response=FMath::FRandRange(.72f,1.4f);BurstCount=0;}
    bInRange=Active;Opponent=Active?Other:nullptr;
}
float ANRCharacter::TakeDamage(float Amount,FDamageEvent const& Event,AController* By,AActor* Causer){
    if(bTransitManaged||Inventory.health<=0||IsHidden())return 0;
    if(Causer&&Causer!=this){
        const auto Vector=(Causer->GetActorLocation()-GetActorLocation()).GetSafeNormal2D();
        Action.Incoming=Vector.Rotation().Yaw;
        Action.YawDamage=FMath::DegreesToRadians(FRotator::NormalizeAxis(Action.Incoming-GetActorRotation().Yaw));
        Action.Warn=1.21;Action.Flinch=1.;
        auto* Attacker=Cast<ANRCharacter>(Causer);
        if(IsMelee()&&Attacker&&Attacker->IsMelee()&&Action.Slash.Guard>.48&&
           FVector::DotProduct(GetActorForwardVector(),Vector)>.33&&Stamina>=8.f){
            const bool Perfect=bAiming&&Action.bAimHeld&&Action.Hold<NRCombat::ParryTime;
            Stamina-=Perfect?8.f:16.f;Stamina=FMath::Max(Stamina,0.f);
            Action.GuardFlash=.36;Action.Duel.Duration=Perfect?.64:.25;Action.Flinch=.29;
            Action.Counter=Action.Duel.Duration;Action.Duel.Redirect=Attacker;
            Action.Duel.ETA=-1.;
            ActionAudio(5);
            if(Perfect){
                Attacker->Response=.85f;Attacker->Stagger=1.f;
                Attacker->Action.Slash.Pause=.16;Attacker->Action.Flinch=1.;
                Attacker->Action.Slash.bDeflected=true;Attacker->Action.Slash.Queued=0.;
                Action.Warn=0.;
                return 0.f;
            }
            Amount*=.19f;
        }
    }
    const float Applied=Super::TakeDamage(Amount,Event,By,Causer);
    if(!Inventory.Damage(Applied))return 0;
    NRHitMotion::Capture(Action.Reaction,this,Event,Causer,Applied,Action.Seconds,Inventory.health<=0.);
    if(Inventory.health>0&&bNPCPreview&&Applied>8.f){
        // Let the impact visibly interrupt an aimed burst, not its reload.
        Response=FMath::Max(Response,float(.092+.146*Action.Reaction.Force));
        if(Action.Slash.Active()&&Action.Slash.Step<3)
            Action.Slash.Pause=FMath::Max(Action.Slash.Pause,.064*Action.Reaction.Force);
    }
    if(bNPCPreview&&By&&By->IsPlayerController()){
        if(auto* Shooter=Cast<ANRCharacter>(By->GetPawn()))if(Shooter!=this){
            if(Hurt<=0)Shooter->ReportIncident(bPolicePreview?1.5:.9);
            Alarm(Shooter->GetActorLocation());
        }
    }
    Hurt=.46f;Stagger=1;PoseDelay=0;
    if(Inventory.health<=0){
        ClearAction(false);bAiming=false;bTrigger=false;Loading=0;DownTime=0;Torch->SetVisibility(false);
        GetCharacterMovement()->StopMovementImmediately();GetCharacterMovement()->DisableMovement();
        if(bNPCPreview){SetActorEnableCollision(false);SetLifeSpan(8.f);}
    }
    return Applied;
}
#include "NRWeaponCycle.inl"
void ANRCharacter::TickCombat(float D){
    for(auto& Clip:Mags)Clip.Tick(D);
    auto Dec=[D](float& V){V=FMath::Max(0.f,V-D);};
    Dec(Hurt);Dec(Confirm);Dec(Fear);Dec(AlertTime);Dec(SwapDelay);Dec(BurstGap);Dec(Response);
    Recoil=FMath::FInterpTo(Recoil,0,D,8.f);Stagger=FMath::FInterpTo(Stagger,0,D,8.f);
    if(FlashTime>0){
        Dec(FlashTime);if(!FlashTime){Flash->SetVisibility(false);Effects->SetVisibility(false);}
    }
    auto& Change=Action.Exchange;
    if(Change.Active()){
        const double Prev=Change.Now;
        Change.Now=SwapDelay>0.f?FMath::Max(Prev,Change.End-24.*SwapDelay):Change.End;
        if(Change.From>=0&&Prev<Change.Release&&Change.Now>=Change.Release)ActionAudio(2);
        if(Change.To>=0&&Prev<Change.Take&&Change.Now>=Change.Take)ActionAudio(3);
        if(SwapDelay<=0.f&&Action.ReloadLatched&&Armed()&&!IsMelee()&&!MenuActive())ReloadGear();
    }
    UpdateAction(D);CycleWeapon(D);
    if(Inventory.health<=0){
        DownTime+=D;Fall=FMath::SmoothStep(.22f,.91f,DownTime);
        if(!bNPCPreview&&DownTime>=6.0f&&IsPlayerControlled()){
            if(bHasSafeGround&&FVector::DistSquared(GetActorLocation(),SafeGround)<30000.*30000.)
                TeleportTo(SafeGround+FVector(0,0,8),GetActorRotation());
            Fall=Hurt=AlertTime=DownTime=0;Action.Reaction=NRCombat::FReaction{};Inventory.health=100;ResolveArrest();Equip(0);
            GetCharacterMovement()->SetMovementMode(MOVE_Falling);
        }
        return;
    }
    if(!bNPCPreview){
        Dec(RecoveryDelay);
        if(IsPlayerControlled()&&GetCharacterMovement()->IsMovingOnGround()&&!IsThreat()&&!Wanted.Stars()&&RecoveryDelay<=0){
            SafeGround=GetActorLocation();bHasSafeGround=true;RecoveryDelay=1;
        }
        if(MenuActive()||bSwimming||bTransitManaged||!IsPlayerControlled()){bTrigger=false;bAiming=false;}
    }
    if(!Armed()){Loading=0;bTrigger=false;}
    if(Loading>0){
        Dec(Loading);
        auto& Mag=Mags[Gun];
        const double Frame=NRCombat::ShellFrame(Gun,ShellCount,Loading);
        if(Gun==NRAction::Shotgun){
            const int32 Target=FMath::Min(ShellCount,FMath::FloorToInt(FMath::Max(0.,Frame-3.85)/7.));
            if(Target>Inserted){
                const int32 N=FMath::Min(Target-Inserted,Mag.reserve);
                Inserted+=N;Mag.ammo+=N;Mag.reserve-=N;ActionAudio(3);
            }
        }else{
            if(Frame>=16.&&Action.ReloadPhase<1){ActionAudio(2);Action.ReloadPhase=1;}
            // Keep a partial magazine. Only an empty one becomes debris.
            if(Frame>=22.&&!Action.Dropped&&Mag.ammo==0&&Rig&&Rig->Held==Gun){
                Action.Dropped=true;
                if(!bNPCPreview||FVector::DistSquared(GetActorLocation(),TargetPoint)<FMath::Square(2600.)){
                    const FTransform Seat=HeldObject->GetComponentTransform();
                    const FQuat Tilt=Seat.GetRotation()*FRotator(-14.,4.,18.).Quaternion();
                    NRCombat::FSpentMag Drop;
                    Drop.Type=Gun;Drop.Q=Tilt;
                    Drop.P=Seat.TransformPosition(FVector(-12.,-8.,-22.))+Tilt.RotateVector(NRWeaponKit::MagCentre(Gun));
                    Drop.V=GetVelocity()+Seat.TransformVectorNoScale({-30.,-82.,-89.});
                    if(Action.Loose.Num()>=5)Action.Loose.RemoveAt(0);
                    Action.Loose.Add(Drop);
                }
            }
            if(Frame>=35.&&Action.ReloadPhase<2){ActionAudio(3);Action.ReloadPhase=2;}
            if(Frame>=48.&&Action.ReloadPhase<3){ActionAudio(4);Action.ReloadPhase=3;}
            if(Loading<=0){
                const int32 Count=FMath::Min(NRAction::Guns[Gun].capacity-Mag.ammo,Mag.reserve);
                Mag.ammo+=Count;Mag.reserve-=Count;
            }
        }
    }
    if(bNPCPreview){
        if(!Action.Slash.Active())Stamina=FMath::Min(100.f,Stamina+12.f*D);
        auto* Enemy=Opponent.Get();
        bAiming=bInRange&&Enemy&&Enemy->Gear().health>0&&Enemy->IsThreat()&&Armed();
        if(bAiming){
            TargetPoint=Enemy->GetActorLocation()+FVector(0,0,Enemy->InWater()?Enemy->WaterOffset:14.);
            if(Enemy->Rig&&Enemy->InCover())TargetPoint=Enemy->GetActorTransform().TransformPosition(
                Enemy->Rig->Pose[FNRHumanRig::Spine].TransformPosition({0.,0.,38.}));
            const double Dist=FVector::Dist2D(TargetPoint,GetActorLocation());
            if(!Action.Slash.Active()){
                const int32 Choice=Dist<(IsMelee()?289.:167.)?int32(NRAction::Baton):PersonSeed%3==0?int32(NRAction::Carbine):int32(NRAction::Pistol);
                if(Gun!=Choice){SwitchGear(2,Choice);Response=FMath::Max(Response,.24f);}
            }
            const auto Heading=(TargetPoint-GetActorLocation()).Rotation().Yaw;
            if(!Action.Slash.Active())SetActorRotation(FRotator(0,Heading,0));
            if(IsMelee()){
                bAiming=false;
                if(Dist<166.&&Response<=0&&BurstGap<=0&&!Action.Slash.Active()&&SwapDelay<=0){
                    StartAttack();BurstGap=FMath::FRandRange(1.37f,1.91f);
                }
            }else if(Response<=0&&BurstGap<=0&&CanShoot()){
                FireShot();
                if(++BurstCount>=3){BurstGap=FMath::FRandRange(1.15f,2.3f);BurstCount=0;}
                else BurstGap=FMath::FRandRange(.27f,.48f);
            }
        }
    }else if(Action.bPendingPress&&Armed()&&SwapDelay<=0&&Action.Bolt>=NRCombat::CycleEnd(Gun)&&Mags[Gun].cooldown<=0.&&Loading<=0.&&!MenuActive()){
        Action.bPendingPress=false;if(IsMelee())StartAttack();else FireShot();
    }else if(bTrigger&&NRAction::Guns[Gun].automatic)FireShot();
    const bool Focus=Armed()&&!IsMelee()&&(bAiming||Recoil>.06f||bTrigger||Action.SinceShot<.33||Action.Bolt<NRCombat::CycleEnd(Gun)||Action.Follow.Active());
    const bool FaceView=InFirstPerson()&&!bSwimming&&!bHoldingLine;
    Raise=FMath::FInterpTo(Raise,Focus?1.f:0.f,D,Focus?18.f:5.f);
    if(Action.Slash.Active()||InCover()){
        GetCharacterMovement()->bOrientRotationToMovement=false;
        if(InCover())SetActorRotation(FRotator(0,bAiming?GetControlRotation().Yaw:(-Action.Cover.Normal).Rotation().Yaw,0));
        return;
    }
    const bool Guard=IsMelee()&&bAiming;
    GetCharacterMovement()->bOrientRotationToMovement=!Focus&&!FaceView&&!Guard;
    if((Focus||FaceView||Guard)&&IsPlayerControlled())SetActorRotation(FRotator(0,GetControlRotation().Yaw,0));
}

// One ammunition pickup per downed responder. No changes to mapped shops.
bool ANRCharacter::RecoverMagazine(ANRCharacter* Player){
    if(!bPolicePreview||bRecovered||DownTime<.7f||Inventory.health>0||!Player||
       Player->Inventory.health<=0||Player->IsTransitManaged()||Player->InWater()||
       FVector::DistSquared(GetActorLocation(),Player->GetActorLocation())>173.*173.)return false;
    const int32 K=NRAction::Blade(Player->Gun)?int32(NRAction::Carbine):Player->Gun;
    auto& Clip=Player->Mags[K];const int32 Before=Clip.reserve;
    Clip.reserve=FMath::Max(Before,FMath::Min(NRAction::Guns[K].stock*2,Before+NRAction::Guns[K].capacity));
    if(Clip.reserve==Before)return false;
    bRecovered=true;
    if(auto* PC=Cast<APlayerController>(Player->Controller))
        PC->ClientMessage(FString::Printf(TEXT("%s  +%d"),NRCombat::Name(K),Clip.reserve-Before));
    return true;
}
