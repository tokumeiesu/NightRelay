namespace NRHitMotion {
using V=FVector;
using R=NRCombat::FReaction;
inline void Capture(R& Out,ANRCharacter* Person,const FDamageEvent& Event,AActor* Source,
                    double Applied,double Clock,bool Down){
    const auto Origin=Person->GetActorLocation();
    auto Axis=Source?Origin-Source->GetActorLocation():-Person->GetActorForwardVector();
    V Wound=Origin+V(0,0,17.);
    if(Event.IsOfType(FPointDamageEvent::ClassID)){
        const auto& Contact=static_cast<const FPointDamageEvent&>(Event);
        if(!Contact.ShotDirection.IsNearlyZero())Axis=Contact.ShotDirection;
        if(Contact.HitInfo.GetActor()==Person)Wound=Contact.HitInfo.ImpactPoint;
    }
    const auto Local=Person->GetActorQuat().UnrotateVector(Wound-Origin);
    const double Half=Person->GetSimpleCollisionHalfHeight();
    const double Height=(Local.Z+Half)/FMath::Max(1.,Half*2.);
    auto Away=Person->GetActorQuat().UnrotateVector(Axis).GetSafeNormal2D();
    if(Away.IsNearlyZero())Away=V(-1.,0.,0.);
    const double Carry=FMath::Clamp(1.-(Clock-Out.At)*6.,0.,1.);
    Out.Force=FMath::Clamp(Applied/42.+.36*Carry*Out.Force,.14,1.26);
    Out.At=Clock;Out.Push=Out.Landing=Away;
    Out.Side=FMath::Abs(Local.Y)>1.?(Local.Y<0.?-1.:1.):(Away.Y>0.?-1.:1.);
    Out.Leg=1.-NRTrack::Ease(Height,.28,.54);
    Out.Head=NRTrack::Ease(Height,.74,.91);
    Out.Chest=FMath::Clamp(1.-Out.Leg-Out.Head,0.,1.);
    if(!Down)return;
    const auto Foot=Origin-V(0.,0.,Half);
    const auto Yaw=Person->GetActorQuat();
    FCollisionQueryParams Query(SCENE_QUERY_STAT(NRImpactLanding),true,Person);
    FCollisionObjectQueryParams Type;Type.AddObjectTypesToQuery(ECC_WorldStatic);
    Type.AddObjectTypesToQuery(ECC_WorldDynamic);
    double Grade=-1.e6;
    for(const double Turn:{0.,42.,-42.,83.,-83.,141.,-141.,180.}){
        const auto D=Away.RotateAngleAxis(Turn,V::UpVector);
        const V Dir=Yaw.RotateVector(D);
        const auto Pivot=Foot+V(0.,0.,48.);
        FHitResult SideHit;
        const bool Near=Person->GetWorld()->SweepSingleByObjectType(SideHit,Pivot,Pivot+Dir*97.,
            FQuat::Identity,Type,FCollisionShape::MakeSphere(17.f),Query);
        const double Room=Near?FMath::Clamp(double(SideHit.Time),0.,1.):1.;
        double Ahead=0.,Behind=0.;
        auto Floor=[&](V P,double& HeightZ){
            FHitResult Hit;
            if(!Person->GetWorld()->LineTraceSingleByObjectType(Hit,P+V(0.,0.,44.),P-V(0.,0.,51.),Type,Query)||
               Hit.ImpactNormal.Z<.59)return false;
            HeightZ=Hit.ImpactPoint.Z-Foot.Z;return true;
        };
        const bool A=Floor(Foot+Dir*82.*Room,Ahead),B=Floor(Foot-Dir*58.,Behind);
        const double Score=Room*100.-FMath::Abs(Turn)*.20-(A?0.:68.)-(B?0.:36.)-
            .64*(FMath::Abs(Ahead)+FMath::Abs(Behind));
        if(Score>Grade){
            Grade=Score;Out.Landing=D;Out.Room=Room;
            Out.ShoulderZ=FMath::Clamp(Ahead,-23.,26.);Out.BootZ=FMath::Clamp(Behind,-29.,31.);
        }
        if(Grade>=96.)break;
    }
}
struct FResponse {
    V Offset=V::ZeroVector,Step=V::ZeroVector;
    FQuat Tilt=FQuat::Identity,Chest=FQuat::Identity,Look=FQuat::Identity;
    double Brace=0.,Knee=0.,Down=0.,Foot=0.,Roll=0.;
};
inline FResponse Pose(const R& Hit,double Seconds,double DownTime,bool Defeated,double Wet){
    FResponse P;
    const double F=(Seconds-Hit.At)*24.;
    if(!Defeated&&(F<0.||F>16.))return P;
    // Chest leads. The chin catches up two frames later and the supporting
    // foot takes the weight after the shoulders have started to recoil.
    static constexpr NRTrack::FStep Contact[]={{0,.18},{1.5,1.},{3.7,.68},{6.5,-.09},{10.,.035},{13.,0.}};
    static constexpr NRTrack::FStep Chin[]={{0,-.12},{1.,-.25},{3.,1.},{5.6,.36},{8.2,-.13},{12.,0.}};
    static constexpr NRTrack::FStep Buckle[]={{0,0.},{2.,.26},{5.,1.},{7.8,.79},{10.5,.26},{15.,0.}};
    const double Scale=Hit.Force*(1.-.83*Wet);
    const double B=NRTrack::Value(Contact,F)*Scale;
    const double H=NRTrack::Value(Chin,F)*Scale;
    const double K=NRTrack::Value(Buckle,F)*Scale;
    P.Offset=Hit.Push*(4.6*B+3.4*K)-V(0.,0.,K*(3.+12.5*Hit.Leg));
    P.Step=Hit.Push*(K*(5.+9.*Hit.Leg));
    P.Chest=FRotator(-B*Hit.Push.X*(9.+4.*Hit.Chest),B*(Hit.Side*12.+5.*Hit.Push.Y),
        9.*B*Hit.Push.Y-3.*K*Hit.Side).Quaternion();
    P.Look=FRotator(-H*Hit.Push.X*(7.+13.*Hit.Head),H*Hit.Side*(7.+13.*Hit.Head),
        H*Hit.Push.Y*13.).Quaternion();
    if(!Defeated)return P;
    struct FKey{double F,Knee,Tip,Floor,Travel,Arm,Extend,Roll;};
    static constexpr FKey Keys[]={
        {0,0,0,0,0,0,0,0},{2,.09,.04,0,2.,.06,0,2.},
        {4,.38,.11,.032,4.8,.22,.02,3.},{7,.95,.18,.09,7.,.47,.08,8.},
        {9,1.,.25,.16,9.,.64,.18,13.},{12,.86,.42,.38,13.,.86,.34,17.},
        {16,.47,.76,.79,16.,1.,.61,10.},{19,.16,.98,1.,17.,1.,.84,5.},
        {21,.07,.94,.97,16.,.98,.93,7.},{25,0.,1.,1.,16.,1.,1.,4.},
        {32,0.,1.,1.,16.,1.,1.,4.}
    };
    auto At=[&](double FKey::* Field){return NRTrack::At(Keys,DownTime*24.,Field);};
    const auto Axis=Hit.Landing;
    const double Extend=FMath::Clamp(Hit.Room/.8,.45,1.);
    P.Down=At(&FKey::Floor);P.Knee=At(&FKey::Knee);
    P.Foot=At(&FKey::Extend);P.Brace=At(&FKey::Arm);P.Roll=At(&FKey::Roll)*Hit.Side;
    P.Offset+=Axis*(At(&FKey::Travel)*Hit.Room);
    const double DZ=FMath::Clamp((Hit.ShoulderZ-2.)/69.+(1.-Extend),-.34,.69);
    const V End=(Axis*FMath::Sqrt(1.-DZ*DZ)+V(0.,0.,DZ)).GetSafeNormal();
    const FQuat FallAxis=FQuat::FindBetweenNormals(V::UpVector,End);
    P.Tilt=FQuat::Slerp(FQuat::Identity,FallAxis,At(&FKey::Tip))*FRotator(0.,P.Roll,0.).Quaternion();
    P.Chest=P.Chest*FRotator(-9.*P.Knee,Hit.Side*5.*P.Knee,2.*P.Knee).Quaternion();
    P.Look=P.Look*FRotator(-8.*P.Brace,Hit.Side*27.*P.Down,0.).Quaternion();
    return P;
}
}
