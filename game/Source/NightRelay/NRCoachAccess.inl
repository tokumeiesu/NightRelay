// Passage is always expressed in the particular carriage's axes. A service
// owns both bodies, but only its designated platform side is ever unlocked.
struct FCrossing {
    TWeakObjectPtr<AActor> Coach;
    FVector Outside=FVector::ZeroVector,Seat=FVector::ZeroVector;
    double Side=1.,Facing=0.,Approach=.6,Clock=0.,Landing=0.;
    int32 Steps=0;
    bool Active=false,Leaving=false;
};
FCrossing Crossing,OtherCrossing;
bool RequestStop=false;
double RetryAt=0.,WaitAtDoor=0.;
void ResetAlighting(){
    RequestStop=false;RetryAt=WaitAtDoor=0.;
}
bool HoldForExit(FVisual& V,double Dt){
    if(!RequestStop||WaitAtDoor<=0.||!Rider.IsValid()||Visuals.Find(Riding)!=&V||Crossing.Active)return false;
    WaitAtDoor=FMath::Max(0.,WaitAtDoor-Dt);
    if(WaitAtDoor>0.)return true;
    RetryAt=0.;RequestStop=false;
    if(auto* C=Rider.Get())if(auto* PC=Cast<APlayerController>(C->GetController()))
        PC->ClientMessage(TEXT("降車できる足場が見つかりません。空いたら E でもう一度操作できます"));
    return false;
}
static USceneComponent* DropStep(AActor* Coach,double Side);
bool IsHeld(const FVisual& V)const{
    auto Uses=[&](const FCrossing& Q){return Q.Active&&(Q.Coach==V.Actor||Q.Coach==V.TailActor);};
    return Uses(Crossing)||Uses(OtherCrossing);
}
static FVector DoorAt(const FVisual& V,const AActor* A,double S,double Clear=0.){
    return A->GetActorTransform().TransformPosition({DoorX(V.Mode),S*(DoorY(V.Mode)+Clear),77.});
}
static bool IsAtSide(const FVisual& V,const AActor* A,const FVector& Here,double& Side,double& Distance){
    if(!A||!V.Pickup||V.Interrupted||!V.Stopped||V.Closing)return false;
    const FVector P=A->GetActorTransform().InverseTransformPosition(Here);
    Side=P.Y<0.?-1.:1.;
    if((V.Hand!=0.&&Side!=V.Hand)||FMath::Abs(P.Y)<DoorY(V.Mode)-24.||P.Z<15.||P.Z>251.)return false;
    Distance=FVector::Dist2D(Here,DoorAt(V,A,Side,46.));
    return Distance<485.;
}
void UpdateDoors(FVisual& V,AActor* A){
    if(!A)return;
    const bool Held=IsHeld(V),Open=Held||(V.Stopped&&(V.Pickup||V.Dropoff)&&!V.Closing&&!V.Interrupted);
    const double X=DoorX(V.Mode),Y=DoorY(V.Mode);
    const double Dt=FMath::Clamp(double(A->GetWorld()->GetDeltaSeconds()),0.,.16);
    for(int32 K=0;K<2;K++){
        const double Side=K>0?1.:-1.;
        const bool Use=Open&&(V.Hand==Side||V.Hand==0.);
        V.Aperture[K]=FMath::Clamp(V.Aperture[K]+(Use?1.56:-1.74)*Dt,0.,1.);
    }
    auto Animate=[&](AActor* Coach,TArray<TWeakObjectPtr<USceneComponent>>& Panels){
        if(!Coach){Panels.Reset();return;}
        const bool Init=Panels.Num()!=4||!Panels[0].IsValid()||Panels[0]->GetOwner()!=Coach;
        if(Init){
            Panels.Reset();
            for(double Side:{-1.,1.})for(double Leaf:{-1.,1.})Panels.Add(DoorPanel(Coach,Side,Leaf,V.Mode==TEXT("bus")));
        }
        for(int32 K=0;K<4;++K)if(auto* D=Panels[K].Get()){
            const double Side=K>=2?1.:-1.,Leaf=(K&1)?1.:-1.,Aperture=V.Aperture[K/2];
            const double Slide=FMath::SmoothStep(.12,1.,Aperture),Plug=FMath::SmoothStep(0.,.24,Aperture);
            const FVector At(X+Leaf*(32.5+Slide*67.),Side*(Y+Plug*11.),178.);
            if(Init||!D->GetRelativeLocation().Equals(At,.001))D->SetRelativeLocation(At);
        }
    };
    Animate(A,V.Doors);Animate(V.TailActor.Get(),V.TailDoors);
    const FCrossing* Passage=nullptr;
    for(auto* Move:{&Crossing,&OtherCrossing})if(Move->Active&&Move->Steps>0&&
        (Move->Coach==V.Actor||Move->Coach==V.TailActor)){Passage=Move;break;}
    if(Passage){
        auto* Coach=Passage->Coach.Get();
        if(!Coach)return;
        const double S=Passage->Side,StepOpening=V.Aperture[S>0.?1:0];
        for(int32 J=0;J<2;++J){
            if(auto* Old=V.Steps[J].Get();Old&&(Old->GetOwner()!=Coach||V.StepSide!=S)){
                Old->DestroyComponent();V.Steps[J].Reset();
            }
            if(J>=Passage->Steps){if(auto* B=V.Steps[J].Get())B->SetVisibility(false);continue;}
            if(!V.Steps[J].IsValid())V.Steps[J]=DropStep(Coach,S);
            if(auto* Part=V.Steps[J].Get()){
                V.Extension=FMath::SmoothStep(.04,.82,StepOpening);
                const int32 Rung=Passage->Steps-J;
                const double Depth=NRCoachLayout::Run(Passage->Steps,Rung);
                const double Level=NRCoachLayout::Tread(Passage->Landing,Passage->Steps,Rung);
                Part->SetVisibility(V.Extension>.01);
                Part->SetRelativeLocation({X,S*(Y+Depth-(1.-V.Extension)*62.),Level});
            }
        }
        V.StepSide=S;
    }else if(V.Extension>0.){
        V.Extension=FMath::Max(0.,V.Extension-Dt*2.55);
        for(int32 J=0;J<2;++J)if(auto* Step=V.Steps[J].Get()){
            const auto Old=Step->GetRelativeLocation();
            Step->SetRelativeLocation({Old.X,V.StepSide*(Y+(J+.5)*NRCoachLayout::Depth-(1.-V.Extension)*62.),Old.Z});
            if(V.Extension<.01)Step->SetVisibility(false);
        }
    }
}
static bool PlatformSpace(ANRCharacter* C,AActor* A,const FVisual& V,double Side,FVector& Result){
    const double Half=C->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
    const double Radius=C->GetCapsuleComponent()->GetScaledCapsuleRadius();
    auto* W=C->GetWorld();FCollisionQueryParams Query(SCENE_QUERY_STAT(NRTransitStep),false,C);
    Query.AddIgnoredActor(A);
    const FVector D=DoorAt(V,A,Side);
    for(double Clear:{85.,115.,149.,191.})for(double Forward:{0.,-55.,55.}){
        auto P=DoorAt(V,A,Side,Clear)+A->GetActorForwardVector()*Forward;
        FHitResult Floor;
        if(!W->LineTraceSingleByChannel(Floor,P+FVector(0,0,57.),P-FVector(0,0,136.),ECC_Pawn,Query)||
           Floor.ImpactNormal.Z<.82||IsVehicleOrPerson(Floor.GetActor()))continue;
        if(FMath::Abs(Floor.ImpactPoint.Z-D.Z)>102.)continue;
        P=Floor.ImpactPoint+FVector(0,0,Half+3.);
        if(W->OverlapBlockingTestByChannel(P,FQuat::Identity,ECC_Pawn,FCollisionShape::MakeCapsule(Radius,Half),Query))continue;
        FHitResult Obstacle;
        if(W->SweepSingleByChannel(Obstacle,D+FVector(0,0,Half+10.),P+FVector(0,0,12.),FQuat::Identity,
            ECC_Pawn,FCollisionShape::MakeCapsule(Radius-2.,Half-18.),Query))continue;
        Result=P;return true;
    }
    return false;
}
static bool ApproachClear(ANRCharacter* C,AActor* A,FVector To){
    auto* Capsule=C->GetCapsuleComponent();
    FCollisionQueryParams Params(SCENE_QUERY_STAT(NRTransitApproach),false,C);Params.AddIgnoredActor(A);
    FHitResult H;
    const auto Shape=FCollisionShape::MakeCapsule(Capsule->GetScaledCapsuleRadius()*.92f,Capsule->GetScaledCapsuleHalfHeight()-21.f);
    return !C->GetWorld()->SweepSingleByChannel(H,C->GetActorLocation(),To,FQuat::Identity,ECC_Pawn,Shape,Params);
}
static bool BeginPassage(ANRCharacter* C,AActor* A,FVisual& V,FCrossing& Move,double Side,bool Exit,bool Npc){
    if(!C||!A||C->Gear().health<=0||C->InWater()||C->Swinging()||Move.Active)return false;
    const auto Frame=A->GetActorTransform();
    FVector Outside;
    if(Exit){
        if(!PlatformSpace(C,A,V,Side,Outside))return false;
    }else{
        const auto Threshold=DoorAt(V,A,Side,56.);
        FVector Wait=Threshold;Wait.Z=C->GetActorLocation().Z;
        if(!ApproachClear(C,A,Wait))return false;
        Outside=C->GetActorLocation();
    }
    Move.Active=true;Move.Leaving=Exit;Move.Clock=0.;Move.Side=Side;Move.Coach=A;
    Move.Outside=Frame.InverseTransformPosition(Outside);
    const double Half=C->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
    Move.Landing=Move.Outside.Z-Half-2.;
    if(!Exit){
        FVector AtDoor;
        if(PlatformSpace(C,A,V,Side,AtDoor))Move.Landing=Frame.InverseTransformPosition(AtDoor).Z-Half-3.;
    }
    Move.Steps=FMath::Clamp(FMath::CeilToInt((77.-Move.Landing)/27.)-1,0,2);
    if(!Exit)Move.Seat=NRCoachLayout::Place(V.Mode,Npc?-Side:Side,Half);
    Move.Facing=FRotator::NormalizeAxis(C->GetActorRotation().Yaw-A->GetActorRotation().Yaw);
    Move.Approach=FMath::Clamp(FVector::Dist2D(Outside,DoorAt(V,A,Side,58.))/234.,.18,2.6);
    V.Hand=Side;V.Closing=false;V.Stopped=true;
    C->SetTransitManaged(true);C->GetCharacterMovement()->StopMovementImmediately();
    C->SetBase(static_cast<UPrimitiveComponent*>(nullptr));C->GetCharacterMovement()->DisableMovement();
    C->SetActorEnableCollision(false);
    if(C->GetAttachParentActor()!=A)C->AttachToActor(A,FAttachmentTransformRules::KeepWorldTransform);
    return true;
}
// Aim for the foot of the step, grab the fixed rail, cross the threshold,
// turn along the aisle and lower the hips over a real seat. Alighting is
// the reverse path, except that the last point is a newly cleared landing.
static bool AdvancePassage(ANRCharacter* C,FVisual& V,FCrossing& Move,double Dt){
    auto* A=Move.Coach.Get();if(!Move.Active||!A||!C)return false;
    const auto Frame=A->GetActorTransform();
    const double Half=C->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
    const double X=DoorX(V.Mode),Y=DoorY(V.Mode),S=Move.Side,Floor=77.+Half;
    const double Extra=.32*Move.Steps;
    const double Finish=Move.Approach+2.39+Extra;
    const bool Exit=Move.Leaving;
    const bool Unlocked=V.Aperture[S>0?1:0]>.93;
    const double Wait=Exit?1.39:Move.Approach;
    const double Last=Move.Clock;
    if(Unlocked||Last<Wait)Move.Clock=FMath::Min(Last+Dt,Unlocked?Finish:Wait);
    const double Walk=Move.Approach;
    const double Phase=Exit?Finish-Move.Clock:Move.Clock;
    // Reserve extra time for real differences in platform and floor height.
    const double T=Phase<=Walk?Phase:Phase<Walk+.49+Extra?
        Walk+(Phase-Walk)*.49/(.49+Extra):Phase-Extra;
    const double Rest=Finish-Extra;
    const double Face=Exit?S*90.:-S*90.;
    const FVector Start(X,S*(Y+55.+Move.Steps*6.),Move.Landing+Half+2.),Threshold(X,S*(Y-4.),Floor),Aisle(X,S*9.,Floor);
    const FVector Front(Move.Seat.X+23.,Move.Seat.Y*.22,Floor);
    auto BlendAngle=[](double A0,double A1,double T0){return A0+FRotator::NormalizeAxis(A1-A0)*T0;};
    auto Blend=[&](double A0,double B0){return FMath::SmoothStep(A0,B0,T);};
    FVector P=FMath::Lerp(Move.Outside,Start,Blend(0.,Walk));
    double Yaw=BlendAngle(Exit?Face:Move.Facing,Face,Blend(0.,Walk));
    if(T>=Walk){
        P=FMath::Lerp(Start,Threshold,Blend(Walk,Walk+.49));
        P+=FVector(0,0,6.*FMath::Sin(UE_DOUBLE_PI*Blend(Walk,Walk+.49)));
    }
    if(T>Walk+.49)P=FMath::Lerp(Threshold,Aisle,Blend(Walk+.49,Walk+1.01));
    const double Along=Exit?0.:(S>0.?-180.:180.);
    if(T>Walk+.78)Yaw=BlendAngle(Face,Along,Blend(Walk+.78,Walk+1.21));
    if(T>Walk+1.01)P=FMath::Lerp(Aisle,Front,Blend(Walk+1.01,Walk+1.56));
    if(T>Walk+1.56){
        P=FMath::Lerp(Front,Move.Seat,Blend(Walk+1.56,Rest-.15));
        Yaw=BlendAngle(Along,0.,Blend(Walk+1.56,Rest-.32));
    }
    const FVector New=Frame.TransformPosition(P);
    const FVector Velocity=(New-C->GetActorLocation())/FMath::Max(.001,Dt);
    C->SetActorRelativeLocation(P);C->SetActorRelativeRotation(FRotator(0,Yaw,0));
    const double Seated=Blend(Rest-.48,Rest);
    const double RiserPhase=FMath::Clamp((Phase-Walk)/(.49+Extra),0.,1.);
    const double Stride=FMath::Sin(RiserPhase*(Move.Steps+1.)*2.*UE_DOUBLE_PI);
    auto& Lens=C->PassengerMotion();
    Lens.Update(X,Y,S,Move.Landing,T,Walk,Move.Clock,Finish,Exit,Move.Clock<Finish,Stride,Move.Seat);
    C->SetRidePose(float(Seated),false,Velocity.GetClampedToMaxSize(277.),float(Lens.Duck));
    if(T>Walk-.13&&T<Walk+.91){
        const double Flight=RiserPhase;
        // Foot contacts use precisely the same riser heights and depths as
        // the retractable step assembly. Reverse the path when leaving.
        auto Place=[&](int32 Rung,int32 Index){
            const double Lane=(Index?1.:-1.)*10.*(Exit?-S:S);
            if(Rung<=0)return FVector(X+Lane,Start.Y,Move.Landing+9.);
            if(Rung>Move.Steps)return FVector(X+Lane,S*(Y-20.-(Rung-Move.Steps-1.)*27.),86.);
            return FVector(X+Lane,S*(Y+NRCoachLayout::Run(Move.Steps,Rung)),
                NRCoachLayout::Tread(Move.Landing,Move.Steps,Rung)+9.);
        };
        for(int32 Leg=0;Leg<2;Leg++){
            const int32 First=Leg==0?1:2;
            const double Beat=Flight*(Move.Steps+1.)+FMath::SmoothStep(Walk+.49,Walk+.76,T);
            const int32 K=First+2*FMath::Max(0,FMath::FloorToInt((Beat-(First-1.))*.5));
            const double Alpha=FMath::SmoothStep(K-1.,double(K),Beat);
            auto Shoe=FMath::Lerp(Place(K-2,Leg),Place(K,Leg),Alpha);
            Shoe.Z+=11.*FMath::Sin(Alpha*UE_DOUBLE_PI);
            C->PlantFoot(Leg,Frame.TransformPosition(Shoe),Blend(Walk-.13,Walk+.04)*(1.-Blend(Walk+.62,Walk+.91)));
        }
    }
    const double Grip=Blend(Walk-.12,Walk+.31)*(1.-Blend(Walk+.52,Walk+.83));
    if(Grip>.001){
        const double Resting=FMath::Clamp(Move.Landing+135.,135.,205.);
        const FVector Rail=NRCoachLayout::Rail(V.Mode,S,FMath::Lerp(Resting,202.,RiserPhase));
        C->ReachHandle(Frame.TransformPosition(Rail),A->GetActorForwardVector(),float(Grip),float(Grip),(Exit?S:-S)>0?1:0);
    }else if(T>Walk+1.27&&T<Walk+2.34){
        // Set the aisle hand on the seat edge before transferring the hips.
        // On the way out the same arm presses down to initiate standing.
        const double Brace=Blend(Walk+1.30,Walk+1.83)*(1.-Blend(Walk+2.1,Walk+2.34));
        const double Near=FMath::Sign(Move.Seat.Y);
        const FVector Palm(Move.Seat.X+14.,Move.Seat.Y-Near*17.,NRCoachLayout::Cushion+2.);
        C->ReachHandle(Frame.TransformPosition(Palm),A->GetActorUpVector(),float(Brace),.14f,Near>0.?0:1);
    }else C->ReleaseHandle();
    if(Move.Clock<Finish)return false;
    Move.Active=false;
    if(!Exit){C->SetRidePose(1.f,false);return true;}
    C->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
    C->SetActorRotation(FRotator(0,C->GetActorRotation().Yaw,0));
    C->SetTransitManaged(false);C->SetActorEnableCollision(true);
    C->GetCharacterMovement()->SetMovementMode(MOVE_Walking);return true;
}
bool TryAlight(ANRCharacter* C,FVisual& V,FCrossing& Move,bool Npc){
    auto* A=Move.Coach.Get();
    if(!C||!A||Move.Active||IsHeld(V)||(!V.Dropoff&&!V.Interrupted))return false;
    const double First=V.Hand!=0.?V.Hand:Move.Side;
    for(double Side:{First,-First}){
        if(Side!=First&&!V.Interrupted&&V.Hand!=0.)continue;
        if(BeginPassage(C,A,V,Move,Side,true,Npc))return true;
    }
    return false;
}
void RiderTick(UWorld* W){
    auto* C=Rider.Get();auto* V=Visuals.Find(Riding);
    if(!C){Riding.Reset();Crossing=FCrossing{};RequestStop=Manual=false;return;}
    if(!V||!Crossing.Coach.IsValid()){Detach(true);return;}
    if(Crossing.Active){
        if(AdvancePassage(C,*V,Crossing,FMath::Clamp(double(W->GetDeltaSeconds()),0.,.1))&&Crossing.Leaving){
            Manual=Emergency=RequestStop=false;Throttle=0.f;
            Rider.Reset();Crossing=FCrossing{};Riding.Reset();
        }
        return;
    }
    if(RequestStop&&V->Dropoff&&!V->Closing&&!V->Interrupted&&W->GetTimeSeconds()>=RetryAt){
        if(TryAlight(C,*V,Crossing,false)){ResetAlighting();return;}
        if(WaitAtDoor<=0.)WaitAtDoor=5.5;
        RetryAt=W->GetTimeSeconds()+.27;
    }
}
