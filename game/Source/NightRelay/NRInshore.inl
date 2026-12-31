// Game-only launch on the committed water mesh. This route never sets
// bWaterVerified and never supplies heights to surveyed hydrodynamics.
void ANRTransportPawn::ConfigureInshore(double WaterZ){
    bInshore=true;bMarine=true;bHelicopter=false;
    Flight->bFlightEnabled=false;Marine->bWaterVerified=false;
    Hull->SetSimulatePhysics(false);
    Hull->SetBoxExtent(FVector(303.,86.,41.));Hull->SetCollisionProfileName(TEXT("Pawn"));
    SetActorLocation(FVector(GetActorLocation().X,GetActorLocation().Y,WaterZ+70.),false,nullptr,ETeleportType::TeleportPhysics);
    BuildCraft();
}
void ANRTransportPawn::UpdateInshore(double D){
    D=FMath::Clamp(D,0.,.12);
    if(D<=0.)return;
    auto* GM=GetWorld()->GetAuthGameMode<ANRGameMode>();
    const bool Coast=bBrake||bPaused||!IsPlayerControlled();
    double Requested=Coast?0.:ForwardAxis*(ForwardAxis>=0.?1230.:380.);
    const double Response=bBrake?480.:Requested*WaterCourseSpeed<0.?335.:Requested==0.?95.:197.;
    WaterCourseSpeed=FMath::FInterpConstantTo(WaterCourseSpeed,Requested,D,Response);
    const double SpeedRatio=FMath::Clamp(WaterCourseSpeed/760.,-1.,1.);
    WheelRate=FMath::FInterpTo(WheelRate,Coast?0.:RightAxis*27.*SpeedRatio,D,3.3);
    const FVector Before=GetActorLocation();
    const double Heading=GetActorRotation().Yaw;
    const FRotator Target(0.,Heading+D*WheelRate,0.);
    FVector Proposed=Before+Target.Vector()*WaterCourseSpeed*D;
    double Surface=0.;
    if(!GM||!GM->CheckHullWater(Proposed,Target.Yaw,Surface)||FMath::Abs(Surface+70.-Before.Z)>51.){
        WaterCourseSpeed=0.;WheelRate=0.;WakeVelocity=FVector::ZeroVector;
        if(Spray)Spray->ClearAllMeshSections();return;
    }
    Proposed.Z=FMath::FInterpTo(Before.Z,Surface+70.,D,10.);
    FHitResult Hit;
    SetActorLocationAndRotation(Proposed,Target,true,&Hit);
    if(Hit.bBlockingHit)WaterCourseSpeed=0.;
    WakeVelocity=(GetActorLocation()-Before)/D;
    const double Now=GetWorld()->GetTimeSeconds();
    VisualRoll=FMath::FInterpTo(VisualRoll,WheelRate*.162+.9*FMath::Sin(Now*1.2),D,6.);
    if(Airframe){
        Airframe->SetRelativeLocation(FVector(0,0,-64.+FMath::Sin(Now*2.24)*2.2));
        Airframe->SetRelativeRotation(FRotator(1.37*SpeedRatio+.48*FMath::Cos(Now*1.55),0.,VisualRoll));
    }
    WakeTrail(D,Surface);
}
void ANRTransportPawn::WakeTrail(double D,double Surface){
    SprayClock-=D;if(!Spray||SprayClock>0.)return;SprayClock=.042;
    using namespace NRHardware;
    const double Speed=FVector::DotProduct(GetVelocity(),GetActorForwardVector());
    if(Speed<43.){if(Spray->GetNumSections())Spray->ClearAllMeshSections();return;}
    const double Intensity=FMath::Clamp(Speed/825.,.095,1.);
    const double Clock=GetWorld()->GetTimeSeconds(),Height=Surface-GetActorLocation().Z;
    FParts Foam;
    auto* GM=GetWorld()->GetAuthGameMode<ANRGameMode>();
    for(double S:{-1.,1.}){
        for(int k=0;k<28;k++){
            double Age=FMath::Frac(k/28.+Clock*(.57+.48*Intensity));
            const double Trail=Age*(289.+Intensity*1150.);
            const double Y=S*(79.+Trail*.26+FMath::Sin(5.3*k+Clock)*17.)+WheelRate*Age*Age*5.;
            const double X=105.-Trail;
            P At(X,Y,Height+2.);
            if(bInshore&&Trail>420.&&GM){
                auto W=GetActorTransform().TransformPosition(At);double WZ=0.;bool Wide=false;
                if(!GM->SwimSurface(W,WZ,Wide))continue;
                At.Z=WZ-GetActorLocation().Z+2.;
            }
            const P J(14.+22.*Intensity,-S*8.,0),K(4,S*(3.+Intensity*5.)*(1.-Age),0);
            const C Tint=Matte(C(.26f,.48f,.52f)*(float)(.65+.45*(1.-Age)));
            if(S>0)Foam.Quad(At-J-K,At+J-K,At+J+K,At-J+K,Tint);
            else Foam.Quad(At-J+K,At+J+K,At+J-K,At-J-K,Tint);
        }
    }
    Foam.Set(Spray);
}
