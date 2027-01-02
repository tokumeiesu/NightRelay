namespace NRCombatMotion {
using V=FVector;
// Motion study of clip 4. Grip and free hand are solved relative to the
// pelvis. F is the frame at 24 fps. Positive yaw follows the right-hand arc.
struct FKey {
    double F,X,Y,Z,P,Yaw,Bank,Chest,Tilt,Drop,Stride,Lift,Two;
};
inline constexpr FKey Sequence[]={
//  grip          blade                torso       legs         support
 {  0,-12,50,  5,-148, -15,  8,  32, -2,  4,  6, 0,0},
 {  5,-15,51,  4,-152, -20, 12,  34, -4,  6, 11, 0,0},
 {  9,-22,47, 12,-168, -32,  7,  42,-21, 20, 32,19,0},
 { 11, 13,37, -2, -92, -17, 10,  22,-16, 21, 39,12,0},
 { 13, 44,18, 20, -11,  -2,  0, -17,-12, 12, 41, 1,0},
 { 15, 42, 9, 68,  48,   0,  0, -29,  2,  8, 38, 0,0},
 { 18, 15, 4, 81, 108,  10,-15, -46,  8,  9, 40, 0,0},
 { 21, -5,24, 66, 142, -10,-43,  -9, -6, 12, 39, 0,0},
 { 25,-12,39, 39, 174, -36,-78,  41,-17, 19, 26,12,0},
 { 29,-12,48, 34, 180, -53,-86,  55, -5,  6,  8, 2,0},
 { 32,-15,51, 30, 182, -47,-92,  56, -7,  7, 14, 0,0},
 { 34, -3,58, 27, 178, -66,-90,  49, -8,  8, 21, 1,0},
 { 38, 54, 7, 34, 178,-180,-88, -20,-11, 14, 36, 0,0},
 { 41, 26,-35,37, 177,-265,-89, -65, -6, 13, 34, 0,0},
 { 44, -7,-31,36, 176,-307,-90, -72,-12, 12, 29, 0,0},
 { 48,  2,-38,41, 184,-292,-83, -69, -5,  6, 20, 6,0},
 { 51, 42,-26,36, 179,-217,-85, -45,-12, 15, 35, 1,0},
 { 53, 55, 4, 33, 177,-180,-87, -23,-11, 13, 36, 0,0},
 { 56, 51,12, 34, 181,-170,-88, -16, -8, 14, 35, 0,0},
 { 59, 45,21, 34, 184,-151,-78, -10, -6, 13, 30, 0,0},
 { 63, 20,44, 23, 185, -93,-55,  31, -2,  4, 17, 0,0},
 { 68,-14,52, 45, 177, -20,-78,  62,-10, 11, 25, 0,0},
 { 74,-22,46, 50, 176, -17,-88,  69, -6, 14, 30, 0,0},
 { 87,-22,44, 47, 181, -22,-83,  66, -9, 15, 31, 0,0},
 { 92,-24,39, 44, 199, -19,-75,  69,-16, 21, 35, 0,0},
 { 96, 24,45, 11, 174,-101,-63,  29,-20, 23, 32, 0,0},
 { 99, 47, 9, 33, 177,-177,-29, -16,-16, 18, 31, 7,.7},
 {103, 31, 2, 79,  86,-180,  0,  -9,  4,  0, 24,34,1},
 {106, 17, 1, 95,  30,-180,  2,  -8,  6,  0, 19,44,1},
 {111, -4, 1, 97,   7,-180,  1,  -6,  9,  1, 14,47,1},
 {116, -4, 2, 96,   5,-180,  1,  -4,  8,  2, 15,45,1},
 {119, 20, 4, 91,  58,-180,  0,  -7,  1,  6, 23,39,1},
 {121, 46, 5, 63, 142,-180,  0, -11,-13, 15, 32,15,1},
 {123, 47, 5, 27, 202,-180,  1, -15,-27, 32, 39, 0,1},
 {126, 37, 6, 16, 211,-180,  5, -17,-29, 42, 43, 0,1},
 {137, 37, 6, 19, 204,-180,  9, -17,-22, 39, 42, 0,.65},
 {148, 38,10, 22, 203,-180, 19, -11,-17, 36, 38, 0,.1},
 {155, 34,12, 38, 218,-180, 48,  -9,-13, 20, 28, 2,0},
 {164, 19,24, 64, 225,-225, 61,  23,  2,  3, 10, 0,0},
 {171, 17,32, 65, 219,-242, 70,  32,  4,  2,  7, 0,0},
 {176, 28, 7, 38, 226,-199, 40, -17, -3,  2,  6, 0,0},
 {184,  8,24, 12, 244,-150, 23,  -7,  1,  1,  5, 0,0},
 {194,-12,50,  5, 212, -15,  8,  32, -2,  4,  6, 0,0}
};
struct FPose {
    V Grip=V::ZeroVector,Free=V::ZeroVector;
    FQuat Q=FQuat::Identity;
    double Twist=0.,Pitch=0.,Low=0.,Stride=0.,Lift=0.,Join=0.;
};
inline FPose Strike(double F,double Recovery,double Block,int32 Kind){
    auto K=[&](double FKey::*Field){return NRTrack::At(Sequence,F,Field);};
    const bool Short=Kind==NRAction::Baton;
    const double Guard=NRTrack::Ease(Block,0.,1.);
    const auto Pre=Short?V(26.,26.,18.):V(-12.,50.,5.);
    const auto Rest=FMath::Lerp(Pre,V(35.,-7.,43.),Guard);
    const auto Idle=FQuat::Slerp((Short?FRotator(66.,28.,-32.):FRotator(-148.,-15.,8.)).Quaternion(),
        FRotator(46.,69.,-52.).Quaternion(),Guard);
    const double Peak=F<0.?0.:(1.-Recovery)*(Short?NRTrack::Ease(F,1.,8.):1.);
    FPose P;
    P.Twist=FMath::Lerp((Short?7.:32.)-Guard*48.,K(&FKey::Chest),Peak);
    P.Pitch=FMath::Lerp(-3.-Guard*8.,K(&FKey::Tilt),Peak);
    P.Low=FMath::Lerp(3.+Guard*9.,K(&FKey::Drop),Peak);
    P.Stride=FMath::Lerp(6.+Guard*16.,K(&FKey::Stride),Peak);
    P.Lift=K(&FKey::Lift)*Peak;P.Join=FMath::Lerp(Guard*.95,K(&FKey::Two),Peak);
    P.Grip=FMath::Lerp(Rest,V(K(&FKey::X),K(&FKey::Y),K(&FKey::Z)),Peak);
    P.Q=FQuat::Slerp(Idle,FRotator(K(&FKey::P),K(&FKey::Yaw),K(&FKey::Bank)).Quaternion(),Peak);
    const auto Brace=V(23.,-42.,16.)+V(14.,29.,31.)*NRTrack::Window(F,60.,69.,93.,100.);
    P.Free=FMath::Lerp(Brace,P.Grip-P.Q.GetForwardVector()*9.,P.Join);
    return P;
}
inline V StrikeOrigin(const FPose& Pose,double Half){return V(0.,0.,89.-Pose.Low-Half);}
inline double Advance(double F){
    static constexpr NRTrack::FStep Vals[]={{0,0},{5,0},{11,47},{16,83},{23,85},{30,99},{38,119},
        {45,120},{54,141},{63,142},{90,142},{101,170},{115,211},{124,236},{194,236}};
    return NRTrack::Value(Vals,F);
}
inline int32 StrikeAt(double F){
    for(int32 I=0;I<UE_ARRAY_COUNT(NRCombat::CutStart);++I)
        if(F>=NRCombat::CutStart[I]&&F<NRCombat::CutEnd[I])return I;
    return INDEX_NONE;
}
}
namespace NRCombatMotion {
struct FHold {
    V Grip=V::ZeroVector,Left=V::ZeroVector,LeftDir=V::ForwardVector;
    FQuat Q=FQuat::Identity;
    FTransform Feed=FTransform::Identity,Slide=FTransform::Identity;
    V Right=V::ZeroVector,RightDir=V::ForwardVector;
    double Curl=.78,RightCurl=.83,Lean=0.,Arm=1.;
    bool FeedVisible=true;
};
// Shoulder, palm, moving magazine and bolt are a single cycle. Clip 1
// raises the barrel first, drops the support hand, seats, racks and lowers.
inline FHold Firearm(int32 K,double Aim,double Raise,double Recoil,double Draw,double Loading,
                     bool Eyes,V Head,V Stock,double Cover,double Side,double Agility,double Bolt,double LastShot,int32 Count){
    const bool Pistol=K==0,Shotgun=K==2,Precision=K==3;
    const double Phase=Loading>0.?NRCombat::ShellFrame(K,Count,Loading):0.;
    const double F=FMath::Clamp(60.*Phase/NRCombat::LoadFrames(K,Count),0.,60.);
    const double Lift=NRTrack::Window(F,0.,13.,48.,60.);
    const double Bank=NRTrack::Window(F,1.,12.,41.,58.);
    const double Rack=Pistol||K==NRAction::Carbine?NRTrack::Window(F,39.,47.,52.,57.):0.;
    const double Point=FMath::Clamp(Raise*(1.-Bank),0.,1.);
    const double Cycle=NRTrack::Window(LastShot,0.,.032,.043,.095);
    const double Pump=Shotgun?NRTrack::Window(Bolt,.15,.279,.31,.49):0.;
    const double Manual=Precision?FMath::Max(NRTrack::Window(Bolt,.072,.21,.755,.88),NRTrack::Window(F,36.,41.,55.,59.)):0.;
    const double Unlock=Precision?FMath::Max(NRTrack::Window(Bolt,.20,.296,.666,.76),NRTrack::Window(F,41.,44.,52.,55.)):0.;
    const double BoltBack=Precision?FMath::Max(NRTrack::Window(Bolt,.29,.438,.506,.67),NRTrack::Window(F,44.,48.,49.,52.)):0.;
    const double Walk=FMath::Sin(LastShot*1.6)*Agility;
    const double Down=1.-Point;
    const double AimPitch=Aim*(Eyes?1.:Point);
    const double Pitch=FMath::Lerp(AimPitch-(Eyes?16.:Pistol?55.:31.)*Down,
        Pistol?17.:Shotgun?13.:29.,Lift)+Recoil*(Pistol?4.85:3.1)+Cycle*1.1-Draw*34.+Walk*1.25-Manual*4.8-Pump*2.1;
    const double Yaw=-2.2*Point+(Pistol?7.:15.)*Bank+(Pistol?13.:-21.)*Down*(1.-Bank)-11.*Side*Cover;
    const auto Q=FRotator(Pitch,Yaw,(Pistol?27.:37.)*Bank+5.*Down+Cover*Side*16.-2.4*Recoil).Quaternion();
    FHold Gun;Gun.Q=Q;
    V Origin;
    if(Eyes){
        Origin=Head+FRotator(Aim,0.,0.).RotateVector({(Pistol?41.:30.)-Recoil*2.25-Draw*7.,
            (Pistol?13.:15.)-Point*(Pistol?10.8:12.6)-4.*Bank,-17.-5.3*Bank-Draw*9.+(Pistol?7.8:2.)*Point});
    }else{
        const V Ready=Stock+Q.RotateVector({(Pistol?46.:29.)-Recoil*2.4,-6.,-4.2});
        const V Rest=Pistol?V(17.,26.,2.):V(22.,11.,18.);
        Origin=FMath::Lerp(Rest,Ready,Point);
        Origin=FMath::Lerp(Origin,V(21.,10.,20.),Bank);
        Origin.Z+=Agility*1.7-Draw*7.;
    }
    Origin+=V(-1.5,2.1,-3.7)*Manual;
    Gun.Grip=Origin;
    const auto Bone=[&](V P){return Origin+Q.RotateVector(P);};
    V Fore=Pistol?V(2.7,-3.4,-2.4):V(27.-9.*Pump,-2.22,1.);
    const double Unseat=NRTrack::Window(F,13.,21.,29.,37.);
    const double Fetch=NRTrack::Window(F,19.,24.,27.,32.);
    const double Index=NRTrack::Window(F,6.,13.,36.,42.);
    const double Withdraw=NRTrack::Window(F,44.,49.,50.,54.);
    // Rotate around the bore, then translate the entire bolt and its handle.
    const FQuat LiftBolt(V::ForwardVector,Unlock*.93);
    const V Pivot(0.,0.,7.52);
    const double SlideX=Precision?-8.7*BoltBack:Shotgun?-9.*Pump:-(Pistol?3.3:2.)*Cycle-Withdraw*4.5;
    Gun.Slide=FTransform(LiftBolt,Pivot-LiftBolt.RotateVector(Pivot)+V(SlideX,0.,0.));
    const V Knob=Gun.Slide.TransformPosition({2.,6.54,7.8});
    const V TriggerAim=Q.RotateVector({.63,-.22,.75}).GetSafeNormal();
    const V ControlAim=Q.RotateVector({.48,-.73,.41+.24*Unlock}).GetSafeNormal();
    Gun.RightDir=FMath::Lerp(TriggerAim,ControlAim,Manual).GetSafeNormal();
    const V Arc=Q.RotateVector({2.,4.8,2.4})*(Manual*(1.-Manual)*4.);
    Gun.Right=FMath::Lerp(Bone({-4.18,1.63,-4.95}),Bone(Knob)-ControlAim*7.35,Manual)+Arc;
    Gun.RightCurl=.83-.42*Manual*(1.-Manual)*4.+.12*Unlock;
    Gun.FeedVisible=F<22.||F>27.;
    const V Detach((-5.-9.*Fetch)*Unseat,-8.*Unseat,(-19.-4.*Fetch)*Unseat);
    const FQuat Cant=FRotator(-14.*Unseat,4.*Unseat,18.*Unseat).Quaternion();
    Gun.Feed=FTransform(Cant,Detach);
    const auto Magazine=(Pistol?V(.21,-.91,-6.7):V(12.6,-1.7,Precision?-1.9:-6.6));
    V Palm=FMath::Lerp(Bone(Fore),Bone(Cant.RotateVector(Magazine)+Detach),Index);
    double ShellGrip=0.;
    if(Shotgun){
        const double Last=5.+Count*7.;
        const double Stroke=FMath::Fmod(FMath::Max(Phase-5.,0.),7.);
        const double Seat=NRTrack::Window(Stroke,0.,5.42,5.85,7.);
        const double Feed=NRTrack::Window(Phase,0.,5.,Last,Last+8.);
        const V Port(5.+7.2*Seat,-5.4*(1.-Seat),-15.+17.*Seat);
        Gun.FeedVisible=Phase>=5.&&Phase<Last&&Stroke<5.85;
        Gun.Feed=FTransform(FRotator(49.+41.*Seat,0.,0.).Quaternion(),Port);
        Palm=FMath::Lerp(Bone(Fore),Bone(Port+V(-2.4,-.7,-.84)),Feed);
        ShellGrip=Feed*(.44+.38*Seat);
    }
    Palm=FMath::Lerp(Palm,Bone(V((Pistol?1.8:15.3)-4.5*Withdraw,-1.9,Pistol?10.1:12.5)),Rack);
    Gun.LeftDir=Q.RotateVector(FMath::Lerp(Pistol?V(.74,.32,.53):V(.87,.33,.2),V(.28,.72,-.59),Rack)).GetSafeNormal();
    Gun.Left=Palm-Gun.LeftDir*7.2;
    Gun.Arm=Pistol?FMath::Max(Lift,NRTrack::Ease(Raise,.04,.69)):1.;
    Gun.Curl=Shotgun?.83-ShellGrip*.56:.83-.38*Fetch-.17*Rack;Gun.Lean=Lift;
    return Gun;
}
}

// Shared 24 fps transfer. The release and grasp anchors also work when the
// player reverses a switch, including mid-reload and while leaning.
namespace NRCombatMotion {
struct FHandOff {
    double Carry=0.,Open=0.,Reach=1.,Support=1.,Look=0.,Arc=0.;
    bool Out=false;
    V Dock=V::ZeroVector;
    FQuat Angle=FQuat::Identity;
    explicit FHandOff(const NRCombat::FExchange& M,int32 K,bool Enabled){
        if(!Enabled||!M.Active()||K<0)return;
        Out=M.Lowering()||M.To<0;
        const bool Blade=NRAction::Blade(K);
        const bool Belt=Blade||K==NRAction::Pistol;
        const double T=M.Now;
        const double U=Out?NRTrack::Ease(T,0.,M.Release):1.-NRTrack::Ease(T,M.Take,M.End);
        Carry=U;
        Support=1.-NRTrack::Ease(U,.12,.72);
        Open=NRTrack::Window(T,M.Release-.78,M.Release+.65,M.Take-.78,M.Take+.65);
        if(M.From<0){Reach=NRTrack::Ease(T,0.,M.Take);Open=1.-NRTrack::Ease(T,M.Take-.9,M.Take+.73);}
        if(M.To<0){Reach=1.-NRTrack::Ease(T,M.Release,M.End);Open=NRTrack::Ease(T,M.Release-.8,M.Release+.53);}
        Look=NRTrack::Window(T,0.,FMath::Max(.9,M.Release),M.Take,M.End+.001)*Reach;
        Arc=4.*U*(1.-U);
        Dock=Belt?V(4.,27.,1.2):V(15.,27.,16.);
        if(Blade)Dock+=V(-4.,3.,6.);
        const FRotator CarryAngle=K==NRAction::Saber?FRotator(-151.,-11.,9.):
            K==NRAction::Baton?FRotator(-112.,-4.,0.):Belt?FRotator(-85.,9.,8.):FRotator(-69.,16.,38.);
        Angle=CarryAngle.Quaternion();
    }
    void Place(const NRCombat::FExchange& M,V& P,FQuat& Q)const{
        if(Out&&M.Captured){P=M.Start.GetLocation();Q=M.Start.GetRotation();}
        P=FMath::Lerp(P,Dock,Carry)+V(6.4,5.7,6.2)*Arc;
        Q=FQuat::Slerp(Q,Angle,Carry);
    }
};
}
