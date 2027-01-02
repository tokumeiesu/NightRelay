#include "Camera/CameraTypes.h"
#include "Components/PrimitiveComponent.h"
#include "NRLineMath.h"
void ANRCharacter::SetFirstView(bool Active){
    if(bFirstView==Active)return;
    bFirstView=Active;PoseDelay=0;UpdateHuman(0);
}
FVector ANRCharacter::HeadViewOffset()const{
    const double Z=bSwimming?WaterOffset+26.:GetCapsuleComponent()->GetScaledCapsuleHalfHeight()-15.5-GroundDip-41.*SeatBlend-26.*EntryDuck+8.05*(CharHeightPreset-2);
    return FVector(9.,.73*StepBob*FMath::Sin(HumanPhase),Z+StepBob*1.1*FMath::Cos(2.*HumanPhase)+
        (bSwimming?1.1*FMath::Cos(2.*Stroke):.22*FMath::Sin(GetWorld()->GetTimeSeconds()*2.3)));
}
bool ANRCharacter::PassengerCamera(FMinimalViewInfo& Out){
    const auto& L=RideLens;
    auto* Coach=GetAttachParentActor();
    if(!L.Ready||!Coach||!bTransitManaged||DrivingSeat||Inventory.health<=0.)return false;
    const auto Frame=Coach->GetActorTransform();
    const auto Here=GetActorLocation();
    auto Look=GetControlRotation();
    const double W=L.EyeWeight;
    if(InFirstPerson()){
        const double Gait=FMath::Clamp(StepVelocity.Size2D()/174.,0.,1.)*(1.-SeatBlend);
        FVector Head=HeadViewOffset();
        Head+=L.Lean*(1.6*SeatBlend);Head.X+=L.Duck*16.;Head.Y+=Gait*FMath::Sin(HumanPhase)*1.2;
        Head.Z+=L.Footfall*1.8+Gait*FMath::Cos(HumanPhase*2.)*1.6;
        FVector P=Frame.InverseTransformPosition(GetActorTransform().TransformPosition(Head));
        if(FMath::Abs(P.Y)<L.Wall+23.)P.Z=FMath::Min(P.Z,269.);
        // When passing the frame, keep even the tallest head inside the
        // empty centre of the opening, leaving the grab poles visible.
        if(FMath::Abs(FMath::Abs(P.Y)-L.Wall)<33.&&FMath::Abs(P.X-L.Door)<68.)
            P.X=FMath::Clamp(P.X,L.Door-42.,L.Door+42.);
        Out.Location=Frame.TransformPosition(P);
        Look.Yaw+=W*L.FirstYaw;
        Look.Pitch=FMath::Clamp(FRotator::NormalizeAxis(Look.Pitch)+W*L.FirstPitch,-78.,76.);
        Look.Roll=L.FirstRoll*W+L.Lean.Y*.65*SeatBlend;
        Out.Rotation=Look;Out.FOV=float(FMath::Lerp(double(Camera->FieldOfView),L.Fov,W));
        return true;
    }
    if(W<=.001)return true;
    const FVector Eye=Frame.TransformPosition(L.BoomPoint);
    const FVector FocusPoint=Here+FVector(0,0,35.-41.*SeatBlend-L.Duck*17.)+GetActorForwardVector()*(14.+SeatBlend*28.);
    FCollisionQueryParams Ray(SCENE_QUERY_STAT(NRPassengerBoom),false,this);
    Ray.AddIgnoredActor(Coach);
    FHitResult Obstruction;
    auto Position=FMath::Lerp(Out.Location,Eye,W);
    if(GetWorld()->SweepSingleByChannel(Obstruction,FocusPoint,Position,FQuat::Identity,ECC_Camera,
        FCollisionShape::MakeSphere(6.f),Ray)&&!Obstruction.bStartPenetrating)
        Position=Obstruction.Location+Obstruction.ImpactNormal*1.;
    const auto Rotation=(FocusPoint-Position).Rotation();
    Out.Location=Position;
    Out.Rotation=FQuat::Slerp(Out.Rotation.Quaternion(),Rotation.Quaternion(),W).Rotator();
    Out.FOV=float(FMath::Lerp(double(Out.FOV),78.-L.Rail*4.+SeatBlend*4.,W));
    return true;
}
void ANRCharacter::CalcCamera(float D,FMinimalViewInfo& Out){
    Super::CalcCamera(D,Out);
    if(!IsPlayerControlled()||PassengerCamera(Out))return;
    if(!InFirstPerson()){TrackCamera(D,Out);return;}
    Out.Location=GetActorTransform().TransformPosition(HeadViewOffset());
    Out.Rotation=GetControlRotation();
    Out.Rotation.Roll=.31*StepBob*FMath::Sin(HumanPhase)+(bSwimming?1.87*FMath::Sin(Stroke):0.);
    Out.FOV=Camera->FieldOfView;
    TrackCamera(D,Out);
}
bool ANRCharacter::FindAnchor(FVector& Spot,UPrimitiveComponent*& Surface)const{
    auto* PC=Cast<APlayerController>(Controller);if(!PC||!GetWorld())return false;
    FVector View;FRotator Look;PC->GetPlayerViewPoint(View,Look);
    const FVector Here=GetActorLocation()+FVector(0,0,36);
    FCollisionQueryParams Query(SCENE_QUERY_STAT(NRLineAnchor),true,this);
    // Prefer the centre ray. Fan up toward an eave when the reticle is on
    // the street. Never attach to the sky, a crowd member or loose physics.
    for(const auto Bias:{FVector2D(0,0),FVector2D(11,0),FVector2D(22,-7),FVector2D(22,7),
                          FVector2D(32,0),FVector2D(34,-19),FVector2D(34,19),FVector2D(52,0)}){
        const auto Dir=FRotator(FMath::Clamp(double(FRotator::NormalizeAxis(Look.Pitch))+Bias.X,-68.,78.),
            Look.Yaw+Bias.Y,0).Vector();
        FHitResult Hit;if(!GetWorld()->LineTraceSingleByChannel(Hit,View,View+Dir*9100.,ECC_Visibility,Query))continue;
        auto* Obj=Hit.GetComponent();
        if(!Obj||Cast<APawn>(Hit.GetActor())||Obj->IsSimulatingPhysics()||
           Obj->ComponentHasTag(TEXT("NRWaterVisual"))||Hit.ImpactPoint.Z<Here.Z+270.||
           !NRLineMath::Usable(FVector::Distance(Here,Hit.ImpactPoint)))continue;
        const auto P=Hit.ImpactPoint+Hit.ImpactNormal*5.;
        FHitResult Occlusion;
        if(GetWorld()->LineTraceSingleByChannel(Occlusion,Here,P,ECC_Visibility,Query)&&
           FVector::DistSquared(Occlusion.ImpactPoint,P)>38.*38.)continue;
        Spot=P;Surface=Obj;return true;
    }
    return false;
}
void ANRCharacter::CastLine(){
    auto* GM=GetWorld()->GetAuthGameMode<ANRGameMode>();
    if(!IsPlayerControlled()||bTransitManaged||bSwimming||MenuActive()||bHoldingLine||Inventory.health<=0||
       Stamina<10||GetCharacterMovement()->MovementMode==MOVE_None||(GM&&(GM->InShop()||GM->AtHome()||GM->InsideBuilding())))return;
    UPrimitiveComponent* Target=nullptr;
    if(!FindAnchor(Anchor,Target)){SeekDelay=0;bHasTarget=false;return;}
    AnchorSurface=Target;LocalAnchor=Target->GetComponentTransform().InverseTransformPosition(Anchor);
    auto* M=GetCharacterMovement();const bool Launch=M->IsMovingOnGround();
    const FVector To=Anchor-GetActorLocation();
    Cord=FMath::Max(218.,To.Size()-28.);HangTime=0;bHoldingLine=bHasTarget=true;
    bTrigger=false;Loading=0;bAiming=false;Stamina-=5.f;PoseDelay=0;
    M->SetMovementMode(MOVE_Falling);
    M->Velocity+=To.GetSafeNormal()*(Launch?550.:148.);
    if(Launch)M->Velocity.Z=FMath::Max(607.,M->Velocity.Z);
    M->Velocity=M->Velocity.GetClampedToMaxSize(3160.);
}
void ANRCharacter::DropLine(){
    if(bHoldingLine){Cable->ClearAllMeshSections();PoseDelay=0;}
    bHoldingLine=false;bHasTarget=false;AnchorSurface.Reset();
}
void ANRCharacter::UpdateLine(float D){
    GripPose=FMath::FInterpTo(GripPose,bHoldingLine?1.f:0.f,D,15.f);
    if(!IsPlayerControlled()||bTransitManaged||MenuActive()||bSwimming||Stamina<.1f||
        IsHidden()||Inventory.health<=0||GetCharacterMovement()->MovementMode==MOVE_None){
        DropLine();return;
    }
    SeekDelay-=D;
    if(!bHoldingLine){
        if(SeekDelay<=0.){
            SeekDelay=.12;UPrimitiveComponent* Candidate=nullptr;
            bHasTarget=(Inventory.equipped==0||GetCharacterMovement()->IsFalling())&&FindAnchor(Anchor,Candidate);
        }
        return;
    }
    auto* Surface=AnchorSurface.Get();
    if(!Surface||!IsValid(Surface->GetOwner())||!Surface->IsCollisionEnabled()){DropLine();return;}
    Anchor=Surface->GetComponentTransform().TransformPosition(LocalAnchor);
    const FVector Here=GetActorLocation(),Radial=Here-Anchor;
    const double Distance=Radial.Size(),Dt=FMath::Clamp(double(D),0.,.08);
    auto* Move=GetCharacterMovement();HangTime+=Dt;
    if(!NRLineMath::Tethered(Distance,Cord)||HangTime>16.||(HangTime>.47&&Move->IsMovingOnGround())){DropLine();return;}
    FHitResult Obstacle;FCollisionQueryParams Q(SCENE_QUERY_STAT(NRLinePath),true,this);
    if(GetWorld()->LineTraceSingleByChannel(Obstacle,Here+FVector(0,0,24),Anchor,ECC_Visibility,Q)&&
        FVector::DistSquared(Obstacle.ImpactPoint,Anchor)>52.*52.){DropLine();return;}
    const FVector Out=Radial/Distance;
    const auto Input=GetLastMovementInputVector().GetClampedToMaxSize(1.);
    const auto Tangent=Input-Out*FVector::DotProduct(Input,Out);
    Cord=NRLineMath::Length(Cord,Distance,bReeling||bSprinting,Dt);
    const double NormalSpeed=FVector::DotProduct(Move->Velocity,Out);
    const double Impulse=NRLineMath::InwardSpeed(Distance,Cord,NormalSpeed,Dt);
    Move->Velocity+=Tangent*(Dt*1000.)-Out*Impulse;
    // Enforce the unilateral length constraint using a swept move. Do not
    // teleport past a building in a slow frame or zero out the tangent.
    if(Distance>Cord+4.){
        FHitResult Contact;
        SetActorLocation(Here-Out*FMath::Min(Distance-Cord,210.*Dt+31.),true,&Contact,ETeleportType::TeleportPhysics);
        if(Contact.bBlockingHit){DropLine();return;}
    }
    Move->Velocity=Move->Velocity.GetClampedToMaxSize(3220.);
}
void ANRCharacter::DrawLineCable(){
    if(!Rig)return;
    const FVector Hand=Rig->Pose[FNRHumanRig::LPalm].TransformPosition({0,0,6});
    const FVector End=GetActorTransform().InverseTransformPosition(Anchor);
    const FVector Axis=(End-Hand).GetSafeNormal();
    FVector Side,Up;Axis.FindBestAxisVectors(Side,Up);
    const double Sag=FMath::Clamp((Cord-FVector::Dist(Hand,End))*.22,0.,60.);
    TArray<FVector> V,N;TArray<FVector2D> UV;TArray<FLinearColor> Tint;TArray<int32> Indices;TArray<FProcMeshTangent> Tangent;
    for(int I=0;I<=10;I++){
        const double K=I*.1;
        const FVector P=FMath::Lerp(Hand,End,K)-FVector(0,0,4.*K*(1.-K)*Sag);
        for(int J=0;J<=6;J++){
            const double A=J*UE_DOUBLE_PI/3.;
            const auto R=Side*FMath::Cos(A)+Up*FMath::Sin(A);
            const int B=V.Add(P+R*(I==10?2.15:.51));
            N.Add(R);UV.Emplace(K,J/6.);Tint.Add(I==10?FLinearColor(.27f,.93f,.86f):FLinearColor(.48f,.57f,.61f));Tangent.Emplace(Axis,false);
            if(J&&I)Indices.Append({B-8,B,B-7,B-8,B-1,B,B-8,B-7,B,B-8,B,B-1});
        }
    }
    if(Cable->GetNumSections()==0||!Cable->GetProcMeshSection(0)||Cable->GetProcMeshSection(0)->ProcVertexBuffer.Num()!=V.Num())
        Cable->CreateMeshSection_LinearColor(0,V,Indices,N,UV,Tint,Tangent,false,false);
    else Cable->UpdateMeshSection_LinearColor(0,V,N,UV,Tint,Tangent,false);
}
