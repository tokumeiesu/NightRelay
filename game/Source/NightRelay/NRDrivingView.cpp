#include "NRVehicleController.h"
#include "NRCharacter.h"
#include "NRGameMode.h"
#include "NRTransportPawn.h"
#include "NRPlayerRoadPawn.h"
#include "NRHardware.h"
#include "NRActionTracks.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "InputCoreTypes.h"

namespace NRCabin {
enum class EKind { Road,Bus,Rail,Marine,Heli,Plane,Tram };
using namespace NRHardware;
const C Graphite=Hide(C(.019f,.022f,.027f)),Stitch=Matte(C(.26f,.132f,.066f)),
    Piano=Paint(C(.01f,.012f,.015f)),Metal=Alloy(C(.39f,.43f,.46f)),Satin=Alloy(C(.12f,.13f,.141f)),
    Amber=Lit(C(.96f,.30f,.034f)),Ice=Lit(C(.361f,.806f,.859f)),Ivory=Lit(C(.72f,.82f,.89f)),
    Rubber=Matte(C(.008f,.009f,.011f)),Screen=Glaze(C(.009f,.024f,.029f));
inline bool Flying(EKind Type){return Type==EKind::Plane||Type==EKind::Heli;}
P Seat(EKind Type,double Side){
    switch(Type){
        case EKind::Road:return P(-24.,Side*36.,42.);
        case EKind::Bus:return P(379.,Side*48.,152.);
        case EKind::Rail:return P(755.,Side*34.,235.);
        case EKind::Tram:return P(526.,Side*29.,203.);
        case EKind::Marine:return P(33.,Side*33.,125.);
        case EKind::Heli:return P(83.,Side*39.,94.);
        case EKind::Plane:return P(102.,Side*36.,110.);
        default:return P::ZeroVector;
    }
}
void Dial(FParts& Body,P Center,double Radius,bool Right){
    Body.Tube(Center+P(.61,0,0),Center,Radius+.59,Satin,48);
    Body.Tube(Center,Center-P(.3,0,0),Radius,Screen,48);
    Body.Torus(Center,P::ForwardVector,Radius+.39,.17,Metal,48,6);
    constexpr int Count=32;
    for(int J=0;J<=Count;J++){
        const double Angle=FMath::DegreesToRadians(221.-J*262./Count);
        const auto Dir=P(0,FMath::Cos(Angle),FMath::Sin(Angle));
        const auto Pivot=Center-P(.36,0,0);
        Body.Beam(Pivot+Dir*(Radius-.38),Pivot+Dir*(Radius-(J%4?.93:1.74)),.13,.13,Right&&J>=26?Amber:Ivory);
    }
    Body.Tube(Center-P(.44,0,0),Center-P(.78,0,0),.57,Metal);
}
void Hands(FParts& B,double Sign){
    const C Palm=Matte(C(.44f,.211f,.121f)),ShadeSkin=Matte(C(.338f,.145f,.09f)),Nail=Matte(C(.59f,.344f,.244f));
    const double Y=16.1*Sign;
    B.Tube({-4.,Y,-4.5},{-3.1,Y,3.1},3.52,Palm,13,3.44);
    B.Tube({-14.,Sign*17.45,-13.},{-4.,Y,-2.5},4.34,ShadeSkin,14,3.46);
    B.Tube({-22.,Sign*18.6,-21.},{-11.1,Sign*16.8,-9.8},6.35,Hide(C(.034f,.058f,.085f)),16,5.57);
    B.Tube({-13.2,Sign*17.1,-11.8},{-10.6,Sign*16.8,-9.3},5.93,Graphite,18,5.45);
    for(int K=0;K<4;K++){
        const double Z=-3.+K*1.78;
        const P A(-3.2,Y+Sign*2.,Z),D(.61,Y+Sign*2.64,Z+.23),E(2.1,Y+.74*Sign,Z+.29);
        B.Tube(A,D,.96,Palm,9,.89);B.Tube(D,E,.92,Palm,9,.79);
    }
    B.Tube({-4.,Y,1.06},{-3.6,Y-3.*Sign,3.2},1.66,Palm,11,1.54);
    B.Tube({-3.6,Y-3.*Sign,3.2},{-1.38,Y-3.8*Sign,6.04},1.56,Palm,11,1.22);
    B.Cushion({-2.63,Y-4.41*Sign,5.25},{.43,1.49,1.69},.19,Nail,{32,0,0});
}
void Wheel(FParts& B,EKind Type,bool DriverArms){
    if(Type==EKind::Rail||Type==EKind::Tram||Type==EKind::Heli){
        B.Tube({0,0,-12},{0,0,7},1.5,Satin,14);
        B.Tube({0,0,3},{0,0,12},2.41,Graphite,16,2.91);
        B.Box({-2.6,0,9.8},{1.,1.92,2.6},Amber);return;
    }
    if(Type==EKind::Plane){
        for(double S:{-1.,1.}){
            B.Beam({0,0,-2},{0,S*16.,-5},3.31,3.08,Satin);
            B.Tube({0,S*16.,-5},{-2,S*16.,8},2.37,Graphite);Hands(B,S);
        }
    }else{
        B.Torus({},P::ForwardVector,16.6,1.84,Graphite,72,14);
        B.Torus({-.33,0,0},P::ForwardVector,15.06,.18,Stitch,64,5);
        B.Tube({0,-.72,16.61},{0,.72,16.61},1.89,Amber,14);
        for(double S:{-1.,1.}){
            B.Beam({0,3.7*S,1.6},{0,16.*S,-.62},3.5,4.83,Graphite);
            B.Beam({-1.68,3.91*S,-.9},{-1.68,14.*S,-3.},.46,.42,Metal);
            for(int I=0;I<3;I++){
                B.Box({-2.14,(7.45+I*1.91)*S,.25},{.75,1.69,2.1},Piano);
                B.Box({-2.57,(7.45+I*1.91)*S,.26},{.08,.61,.16},Ivory);
            }
            B.Beam({0,3.6*S,-2.61},{0,S*4.1,-15.75},2.8,2.5,Satin);
            if(!DriverArms)Hands(B,S);
        }
    }
    B.Tube({3,0,0},{-2.16,0,0},7.5,Graphite,28,6.64);
    B.Cushion({-2.28,0,0},{2.53,13.84,9.87},1.21,Graphite);
    for(int I=-1;I<=1;I++)B.Beam({-3.61,I*1.05-1.,-.71},{-3.61,I*1.05+1.,.71},.36,.38,Metal);
}
void Dashboard(FParts& B,EKind Type,double Side,FParts& Card,FParts& Selector,FParts& Starter,FParts& Lighting){
    const bool Road=Type==EKind::Road,Flight=Flying(Type);
    const double Y=-Side*36.;
    const C Dash=Type==EKind::Marine?Matte(C(.226f,.166f,.112f)):Graphite;
    B.Cushion({91,Y,-42},{60,178,41},5.4,Dash);
    B.Cushion({91,Y,-20},{56,174,6.5},2.96,Graphite);
    B.Box({62,Y,-26.5},{2.12,165,1.27},Metal);
    Lighting.Box({60.85,Y,-27.6},{.39,162,.24},Ice);
    B.Cushion({76,0,-17.5},{22.64,48.19,22.79},4.06,Graphite);
    B.Cushion({64.67,0,-17.5},{1.82,42.34,17.82},.72,Piano);
    B.Cushion({61.78,0,-8.86},{13.43,46.21,1.79},.86,Graphite,{6,0,0});
    Dial(B,{63.25,-11.63,-16.86},7.36,false);Dial(B,{63.25,11.63,-16.86},7.36,true);
    for(int J=0;J<13;J++){
        Lighting.Box({62.79,(J-6)*.75,-21.6},{.16,.5,.62},J<9?Ice:Graphite);
    }
    for(double S:{-1.,1.}){
        const double At=Y+S*66.21;
        B.Cushion({60.74,At,-24.1},{2.81,14.52,6.67},1.27,Metal);
        B.Box({59.,At,-24.1},{1.03,13.81,5.78},Rubber);
        for(int J=0;J<5;++J)B.Box({58.32,At,-26.+J*.94},{.51,13.81,.25},Satin);
        B.Box({57.83,At,-24.16},{.53,3.66,.74},Metal);
        if(Type!=EKind::Marine){
            B.Beam({99.,Y+S*81.,-22.},{Road?20.:82.,Y+S*67.,Road?21.:40.},6.1,7.13,Graphite);
            B.Beam({95.,Y+S*79.,-22.},{Road?20.:80.,Y+S*63.,Road?21.:40.},1.46,1.64,Satin);
            auto& Panel=S==Side?Card:B;
            Panel.Cushion({2.,Y+S*85.,-47.},{172.,7.21,53.4},2.2,Graphite);
            Panel.Cushion({0,Y+S*80.,-34.},{91.,8.,6.},1.81,Dash);
            Panel.Box({37,Y+S*79.,-25.},{26,3.1,2.19},Metal);
        }
    }
    B.Cushion({59.1,Y,-18.45},{3.12,25.4,15.3},1.49,Piano);
    B.Box({57.43,Y,-18.45},{.21,23.6,13.1},Screen);
    for(int I=0;I<6;++I){
        Lighting.Box({57.01,Y-9.+I*3.45,-23.34},{.19,2.47,.41},I==1?Amber:Ivory);
        B.Box({55.91,Y-9.+I*3.45,-29.34},{2.65,2.86,1.91},Piano);
        Lighting.Box({54.51,Y-9.+I*3.45,-29.34},{.29,1.54,.28},I==2?Amber:Ivory);
    }
    for(double S:{-1.,1.}){
        B.Tube({60.,Y+S*9.,-33.56},{54.,Y+S*9.,-33.56},2.17,Metal,24);
        B.Tube({54.,Y+S*9.,-33.56},{53.,Y+S*9.,-33.56},1.9,Piano,24);
        B.Box({52.83,Y+S*9.,-32.17},{.23,.32,.97},Ivory);
    }
    if(Road||Type==EKind::Bus){
        const P Switch(53.7,-Side*20.,-24.2),Shift(31.,-Side*33.5,-48.);
        B.Cushion(Shift+P(0.,0.,-12.),{61.,20.8,13.},3.,Graphite);
        B.Cushion(Shift+P(0.,0.,-4.9),{16.,14.,2.8},1.2,Piano);
        Selector.Tube(Shift-P(0,0,6.),Shift,4.,Metal,28);
        Selector.Tube(Shift,Shift+P(0,0,2.),3.7,Graphite,28);
        Selector.Torus(Shift+P(0,0,2.),P::UpVector,3.25,.12,Amber,26,6);
        B.Tube(Switch+P(6,0,0),Switch,2.14,Metal,30);
        Starter.Tube(Switch,Switch-P(1.,0,0),1.86,Paint(C(.3f,.012f,.008f)),30);
        Starter.Torus(Switch-P(1.1,0,0),P::ForwardVector,1.55,.17,Lit(C(.99f,.08f,.03f)),28,6);
    }
    if(Flight||Type==EKind::Rail){
        for(int I=0;I<24;I++)B.Box({57.,Y-9.+I*.766,-18.6},{.3,.45,2.81+2.21*FMath::Sin(I*.64)},I%6==0?Amber:Ice);
        for(int I=0;I<6;I++){
            B.Box({51.,Y-9.+I*3.56,-44.},{20.,2.8,2.8},Rubber);
            B.Tube({51.,Y-9.+I*3.56,-44.},{50.,Y-9.+I*3.56,-37.},.59,Metal,10);
            B.Box({50.,Y-9.+I*3.56,-36.},{2.24,2.8,1.8},I==0?Amber:Piano);
        }
    }else{
        for(int I=0;I<8;++I){
            B.Box({57.,Y-10.+I*2.86,-17.52},{.21,.07,9.81},Satin);
            B.Beam({56.96,Y-11.1,-22.+I*1.5},{56.96,Y+10.75,-21.18+I*1.5},.14,.14,Satin);
        }
        Lighting.Beam({56.51,Y,-21.9},{56.51,Y+1.,-17.4},.45,.44,Ice);
        B.Beam({56.51,Y+1.,-17.4},{56.51,Y-3.,-13.4},.45,.44,Ice);
        B.Box({56.21,Y,-20.61},{.21,1.27,1.36},Amber);
    }
    if(Type!=EKind::Marine){
        B.Box({5.,Y,Road?25.:46.},{92,151,8.},Graphite);
        if(Road){
            B.Cushion({42.,Y,14.},{3.4,26.,7.52},1.45,Rubber);
            B.Beam({55.,Y,22.},{43.,Y,17.},2.,2.,Satin);
            B.Cushion({148.,Y,-28.3},{95.,158.,11.2},4.5,Paint(C(.097f,.119f,.141f)),{-3,0,0});
        }
    }
}
}

bool ANRGameMode::RightHandCab()const{
    if(StreetTrafficSide==TEXT("left")||StreetTrafficSide==TEXT("right"))return StreetTrafficSide==TEXT("left");
    int32 Count=0,Left=0;
    for(const auto& Row:RoadFixtureRows){
        if(Row.Kind!=NRRoadFixture::Kind::Sign||Row.RegionCode.IsEmpty())continue;
        Count++;if(Row.bLeft)Left++;
        if(Count>=60)break;
    }
    if(Count>0)return 2*Left>Count;
    return (CenterLat>25.&&CenterLat<46.&&CenterLon>128.&&CenterLon<146.)||
        (CenterLat>50.&&CenterLat<59.&&CenterLon>-8.&&CenterLon<1.9)||
        (CenterLat< -12.&&CenterLat> -46.&&CenterLon>112.&&CenterLon<155.);
}
struct FNRDrivingView {
    using V=FVector;
    using FKit=NRHardware::FParts;
    using Mode=NRCabin::EKind;
    TWeakObjectPtr<AActor> Mount;
    TWeakObjectPtr<UProceduralMeshComponent> Cabin,Wheel,Instruments,Mirror,DoorTrim,Ignition,Lever,LightingBank,GlassSweep;
    TWeakObjectPtr<USceneCaptureComponent2D> Feed;
    Mode Kind=Mode::Road;
    double Side=1.,Yaw=0,Pitch=0,OrbitHold=0,WheelAngle=0,BodyRoll=0,Speed=0,PrevSpeed=0,Accel=0;
    double BoardFrame=101.,SelectorTravel=0.,LastStroke=-1.;
    double MirrorTimer=0,TickDelay=0,CameraRange=0,TravelYaw=0;
    bool bInside=false,bReset=true,bTracked=false,bPanelOn=true,bBoarding=false;
    FTransform SeatFrame()const{
        const AActor* Actor=Mount.Get();
        if(const auto* Car=Cast<ANRPlayerRoadPawn>(Actor))return Car->CabinFrame();
        return Actor?Actor->GetActorTransform():FTransform::Identity;
    }
    void Align(){
        if(Cabin.IsValid()&&Mount.IsValid()){
            const FTransform Offset(FQuat::Identity,Origin);
            Cabin->SetRelativeTransform((Offset*SeatFrame()).GetRelativeTransform(Mount->GetActorTransform()));
        }
    }
    V Origin=V::ZeroVector;
    void Clear(){
        for(auto Component:{DoorTrim,Wheel,Instruments,Mirror,Lever,Ignition,LightingBank,GlassSweep,Cabin})if(Component.IsValid())Component->DestroyComponent();
        if(Feed.IsValid())Feed->DestroyComponent();
        *this=FNRDrivingView();
    }
    void CreateInterior(AActor* Actor){
        using namespace NRCabin;
        FKit Shell,Controls,Instrument,Card,Selector,Starter,Lighting;
        Dashboard(Shell,Kind,Side,Card,Selector,Starter,Lighting);NRCabin::Wheel(Controls,Kind,bTracked);
        auto* Frame=Shell.Attach(Actor,Actor->GetRootComponent(),nullptr,false);
        if(!Frame)return;
        Cabin=Frame;Align();
        if(!Starter.I.IsEmpty())Ignition=Starter.Attach(Actor,Frame,nullptr,false);
        if(!Selector.I.IsEmpty())Lever=Selector.Attach(Actor,Frame,nullptr,false);
        LightingBank=Lighting.Attach(Actor,Frame,nullptr,false);
        if(Kind==Mode::Road&&Cast<ANRPlayerRoadPawn>(Actor))GlassSweep=Instrument.Attach(Actor,Frame,nullptr,false);
        DoorTrim=Card.Attach(Actor,Frame,nullptr,false);
        Wheel=Controls.Attach(Actor,Frame,nullptr,false);
        if(Wheel.IsValid())Wheel->SetRelativeLocation(Kind==Mode::Heli||Kind==Mode::Rail||Kind==Mode::Tram?V(37.,Side*18.,-37.):V(46.,0,-33.1));
        Instruments=Instrument.Attach(Actor,Frame,nullptr,false);
        if(Kind==Mode::Road){
            auto* Reflect=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/NightRelayGenerated/M_NRMirror.M_NRMirror"),nullptr,LOAD_NoWarn);
            if(!Reflect)return;
            auto* RT=NewObject<UTextureRenderTarget2D>(Actor);
            RT->RenderTargetFormat=RTF_RGBA16f;RT->InitAutoFormat(384,100);RT->UpdateResourceImmediate(true);
            auto* M=UMaterialInstanceDynamic::Create(Reflect,Actor);M->SetTextureParameterValue(TEXT("RearView"),RT);
            auto* Capture=NewObject<USceneCaptureComponent2D>(Actor);
            Actor->AddInstanceComponent(Capture);Capture->SetupAttachment(Actor->GetRootComponent());
            Capture->SetRelativeLocation(V(-174,0,56));Capture->SetRelativeRotation(FRotator(-5,180,0));
            Capture->FOVAngle=78.f;Capture->TextureTarget=RT;Capture->bCaptureEveryFrame=false;Capture->bCaptureOnMovement=false;
            Capture->CaptureSource=SCS_SceneColorHDR;Capture->MaxViewDistanceOverride=14600.f;
            Capture->ShowFlags.SetMotionBlur(false);Capture->ShowFlags.SetDynamicShadows(false);
            Capture->ShowFlags.SetScreenSpaceReflections(false);
            Capture->HiddenActors.Add(Actor);Capture->RegisterComponent();Feed=Capture;
            FKit LookingGlass;
            const V Center(40.21,-Side*36.,14.);
            const V Y(0,12.22,0),Z(0,0,3.12);
            // Flip U once. The mirror shows the road behind the vehicle.
            LookingGlass.Quad(Center-Y+Z,Center+Y+Z,Center+Y-Z,Center-Y-Z,C::White,1./24.44,1./6.24);
            for(auto& Tex:LookingGlass.UV)Tex.X=1.-Tex.X;
            Mirror=LookingGlass.Attach(Actor,Frame,M,false);
        }
    }
    void UpdateInstruments(double Turn,bool Reverse,float D){
        using namespace NRCabin;
        if(LightingBank.IsValid()&&LightingBank->IsVisible()!=bPanelOn)LightingBank->SetVisibility(bPanelOn);
        if(Ignition.IsValid())Ignition->SetRelativeLocation(V(bBoarding?1.1*NRTrack::Window(BoardFrame,59.,62.,65.,68.):0.,0.,0.));
        if(Lever.IsValid()){
            SelectorTravel=bBoarding?NRTrack::Ease(BoardFrame,78.,84.):FMath::FInterpTo(SelectorTravel,Reverse?-.63:1.,D,9.);
            Lever->SetRelativeLocation(V(-3.5*SelectorTravel,0.,0.));
        }
        if(GlassSweep.IsValid())if(const auto* Road=Cast<ANRPlayerRoadPawn>(Mount.Get())){
            const double Stroke=Road->WiperStroke();
            if(FMath::Abs(Stroke-LastStroke)>.0005){
                FKit Pair;
                for(double S:{-1.,1.}){
                    const double Angle=(8.+Stroke*72.)*PI/180.;
                    const V Pivot(98.,-36.*Side+S*32.-25.,-14.);
                    const V Axis=V(-.74*FMath::Sin(Angle),FMath::Cos(Angle),.68*FMath::Sin(Angle)).GetSafeNormal();
                    const V Joint=Pivot+Axis*41.;
                    const V Bar=V(-.74*FMath::Sin(Angle-.10),FMath::Cos(Angle-.10),.68*FMath::Sin(Angle-.10)).GetSafeNormal();
                    Pair.Beam(Pivot,Joint,1.24,.89,Rubber);
                    Pair.Beam(Joint-Bar*23.,Joint+Bar*23.,1.,1.3,Graphite);
                    Pair.Beam(Joint-Bar*15.,Joint+Bar*15.,1.42,.47,Satin);
                }
                Pair.Set(GlassSweep.Get());LastStroke=Stroke;
            }
        }
        WheelAngle=FMath::FInterpTo(WheelAngle,FMath::Clamp(Turn,-1.,1.)*87.,D,7.);
        if(Wheel.IsValid())Wheel->SetRelativeRotation(Kind==Mode::Heli||Kind==Mode::Rail||Kind==Mode::Tram?
            FRotator(0,0,-WheelAngle*.18):FRotator(0,0,WheelAngle));
        MirrorTimer-=D;
        if(Feed.IsValid()&&MirrorTimer<=0){
            MirrorTimer=.091;Feed->CaptureSceneDeferred();
        }
        TickDelay-=D;if(!Instruments.IsValid()||TickDelay>0)return;
        TickDelay=.06;
        if(!bPanelOn){Instruments->ClearAllMeshSections();return;}
        const double KM=Speed*.036;
        const double Sweep=bBoarding?NRTrack::Window(BoardFrame,62.,69.,72.,82.):0.;
        const double Revs=.12+.66*FMath::Frac(KM/43.)+FMath::Clamp(Accel*.00011,-.08,.18);
        FKit Panel;
        Panel.Digits({62.35,0,-15.89},FMath::Clamp(FMath::RoundToInt(KM),0,999),3.21f,3,Reverse?Amber:Ivory);
        for(int I=0;I<2;I++){
            const double T=FMath::Lerp(I?Revs:FMath::Clamp(KM/(Kind==Mode::Marine?92.:260.),0.,1.),.92,Sweep);
            const double A=FMath::DegreesToRadians(221.-262.*T);
            V Pivot(62.37,I?11.63:-11.63,-16.86);
            Panel.Beam(Pivot,Pivot+V(0,6.08*FMath::Cos(A),6.08*FMath::Sin(A)),.24,.23,Amber);
        }
        for(int J=0;J<6;J++)
            Panel.Box({62.24,-2.31+J*.91,-20.49},{.25,.7,.29},J<6.*Revs?Ice:Satin);
        Panel.Set(Instruments.Get());
    }
    void Step(ANRVehicleController* PC,AActor* Vehicle,Mode Type,bool UseInterior,float Turn,bool Reverse,float D){
        if(!Vehicle){if(Mount.IsValid()||bInside)Clear();return;}
        if(Vehicle!=Mount.Get()||Kind!=Type){
            Clear();Mount=Vehicle;Kind=Type;
            const auto* GM=Vehicle->GetWorld()->GetAuthGameMode<ANRGameMode>();
            Side=GM&&GM->RightHandCab()?1.:-1.;
            Origin=NRCabin::Seat(Type,Side);
            if(auto* Craft=Cast<ANRTransportPawn>(Vehicle))if(Craft->IsBoat())Origin.Z=Craft->PilotZ();
        }
        Speed=Vehicle->GetVelocity().Size();
        if(Kind==Mode::Rail||Kind==Mode::Tram||Kind==Mode::Bus){
            if(auto* GM=Vehicle->GetWorld()->GetAuthGameMode<ANRGameMode>())
                if(GM->LocalServices().RideActor()==Vehicle)Speed=GM->LocalServices().CurrentSpeed()*100.;
        }
        if(PrevSpeed==0.)PrevSpeed=Speed;
        Accel=FMath::FInterpTo(Accel,FMath::Clamp((Speed-PrevSpeed)/FMath::Max(.01,double(D)),-1700.,1400.),D,7.);
        PrevSpeed=Speed;
        BodyRoll=FMath::FInterpTo(BodyRoll,FMath::Clamp(Speed*.0017*Turn,-3.1,3.1),D,5.);
        if(bInside!=UseInterior){
            bInside=UseInterior;bReset=true;Yaw=Pitch=0;
            if(bInside&&!Cabin.IsValid())CreateInterior(Vehicle);
            if(Cabin.IsValid())Cabin->SetVisibility(bInside,true);
        }
        auto* HUD=Cast<ANRHUD>(PC->GetHUD());
        const bool Menu=HUD&&(HUD->IsMapOpen()||HUD->IsEquipmentOpen());
        if(!Menu&&!bBoarding){
            float X=0,Y=0;PC->GetInputMouseDelta(X,Y);
            if(Kind==Mode::Road||Kind==Mode::Bus){
                X+=PC->GetInputAnalogKeyState(EKeys::Gamepad_RightX)*D*510.f;
                Y-=PC->GetInputAnalogKeyState(EKeys::Gamepad_RightY)*D*370.f;
            }
            if(FMath::Abs(X)+FMath::Abs(Y)>.07){
                Yaw=FRotator::NormalizeAxis(Yaw+X*.21);
                if(bInside)Yaw=FMath::Clamp(Yaw,-107.,107.);
                Pitch=FMath::Clamp(Pitch+Y*.18,-39.,34.);OrbitHold=1.27;
            }else if((OrbitHold-=D)<=0&&Speed>75.){
                Yaw=FMath::FInterpTo(Yaw,0.,D,4.2);Pitch=FMath::FInterpTo(Pitch,0.,D,4.2);
            }
        }
        if(bInside){
            Align();
            UpdateInstruments(Turn,Reverse,D);
            if(bTracked&&!bBoarding)if(auto* C=PC->GameplayCharacter()){
                C->CabinArms(true);
                for(int32 Hand=0;Hand<2;Hand++){
                    const double Y=Hand?1.:-1.;
                    const auto Target=Origin+NRBoard::Grasp(Hand,WheelAngle);
                    const auto Palm=FRotator(0,0,WheelAngle).RotateVector({.96,-Y*.07,.36});
                    C->PalmTarget(Hand,SeatFrame().TransformPosition(Target),SeatFrame().TransformVectorNoScale(Palm),1.,.86);
                }
            }
        }
    }
    void Camera(FMinimalViewInfo& Out,float D){
        auto* Vehicle=Mount.Get();if(!Vehicle)return;
        const auto At=Vehicle->GetActorLocation(),Vel=Vehicle->GetVelocity();
        const auto R=Vehicle->GetActorRotation();
        if(bInside){
            const auto Local=Origin+V(-Accel*.0013,BodyRoll*.41,FMath::Sin(Vehicle->GetWorld()->TimeSeconds*18.)*FMath::Min(.12,Speed*.000052));
            Out.Location=SeatFrame().TransformPosition(Local);
            Out.Rotation=(SeatFrame().GetRotation()*FRotator(Pitch-4.8-Accel*.00047,Yaw,-BodyRoll*.36).Quaternion()).Rotator();
            Out.FOV=88.f+float(FMath::Clamp(Speed*.00072,0.,5.));return;
        }
        const bool Large=Kind==Mode::Bus||Kind==Mode::Rail||Kind==Mode::Tram,Flight=NRCabin::Flying(Kind);
        const double Radius=Kind==Mode::Road?563.:Large?1480.:Flight?1490.:920.;
        const double SpeedAlpha=FMath::Clamp(Speed/4010.,0.,1.);
        const double Heading=R.Yaw+(Speed>300.?FMath::Clamp(FRotator::NormalizeAxis(Vel.Rotation().Yaw-R.Yaw),-12.,12.)*.5:0.);
        if(bReset)TravelYaw=Heading;
        TravelYaw+=FRotator::NormalizeAxis(Heading-TravelYaw)*FMath::Min(1.,D*7.);
        const V Target=At+V(0,0,Kind==Mode::Road?56.:Large?211.:123.);
        const auto View=FRotator(-12.1+Pitch+SpeedAlpha*3.6+(Flight?R.Pitch*.25:0.),TravelYaw+Yaw,-BodyRoll*.43);
        const double Length=Radius*(1.+.11*SpeedAlpha);
        const auto Desired=Target-View.Vector()*Length;
        FCollisionQueryParams Query(SCENE_QUERY_STAT(NRDriverView),false,Vehicle);
        if(auto* Driver=Vehicle->GetWorld()->GetFirstPlayerController())Query.AddIgnoredActor(Driver->GetPawn());
        FHitResult Hit;
        const bool Wall=Vehicle->GetWorld()->SweepSingleByChannel(Hit,Target,Desired,FQuat::Identity,
            ECC_Camera,FCollisionShape::MakeSphere(12.f),Query);
        const double Limit=Wall?FMath::Clamp(double(Hit.Distance)-4.,36.,Length):Length;
        if(bReset||Limit<CameraRange)CameraRange=Limit;else CameraRange=FMath::FInterpTo(CameraRange,Limit,D,5.);
        bReset=false;
        Out.Location=Target-View.Vector()*CameraRange;Out.Rotation=View;
        Out.FOV=float(76.+13.*SpeedAlpha);
    }
};

ANRVehicleController::ANRVehicleController(){PlayerCameraManagerClass=ANRViewManager::StaticClass();}
void ANRVehicleController::ChangePerspective(){
    if(MapOpen())return;
    if(Entry){bEntryEyes=!bEntryEyes;return;}
    bFirstView=!bFirstView;
    if(auto* C=Cast<ANRCharacter>(GetPawn()))C->SetFirstView(bFirstView);
}
void ANRVehicleController::UpdatePerspective(float D){
    using EKind=NRCabin::EKind;
    if(!DrivingView)DrivingView=MakeShared<FNRDrivingView>();
    auto* C=Cast<ANRCharacter>(GetPawn());
    if(C)C->SetFirstView(bFirstView);
    AActor* Platform=nullptr;
    auto Kind=EKind::Road;
    if(InVehicle()){
        Platform=TestVehicle.Get();Kind=bCurrentBus&&!Cast<ANRPlayerRoadPawn>(Platform)?EKind::Bus:EKind::Road;
    }else if(InCraft()){
        Platform=Craft.Get();Kind=Craft->IsBoat()?EKind::Marine:Craft->IsHelicopter()?EKind::Heli:EKind::Plane;
    }
    if(C&&C->IsTransitManaged())if(auto* GM=GetWorld()->GetAuthGameMode<ANRGameMode>()){
        auto& Services=GM->LocalServices();
        if(Services.Operating()){
            Platform=Services.RideActor();const auto Mode=Services.RideType();
            Kind=Mode==TEXT("bus")?EKind::Bus:Mode==TEXT("tram")?EKind::Tram:EKind::Rail;
        }
    }
    const auto* Car=Cast<ANRPlayerRoadPawn>(Platform);
    if(!Platform||DrivingView->Mount.Get()!=Platform)bTrackedControls=false;
    if(Driver&&(!bFirstView||!bTrackedControls))Driver->CabinArms(false);
    DrivingView->bBoarding=false;DrivingView->bPanelOn=true;
    DrivingView->Step(this,Platform,Kind,bFirstView,Car?Car->SteerFraction():CraftRight,bReverse,D);
    if(DrivingView->DoorTrim.IsValid())DrivingView->DoorTrim->SetVisibility(bFirstView);
}
void ANRViewManager::UpdateViewTargetInternal(FTViewTarget& OutVT,float D){
    Super::UpdateViewTargetInternal(OutVT,D);
    if(auto* PC=Cast<ANRVehicleController>(GetOwningPlayerController()))PC->MountedView(OutVT,D);
}
void ANRVehicleController::MountedView(FTViewTarget& View,float D){
    if(Entry&&DriverMoveView(View.POV))return;
    if(DrivingView&&View.Target==GetPawn()&&DrivingView->Mount.IsValid())DrivingView->Camera(View.POV,D);
}
void ANRVehicleController::UpdateHiddenComponents(const FVector& Location,TSet<FPrimitiveComponentId>& Hidden){
    Super::UpdateHiddenComponents(Location,Hidden);
    if((Entry&&!bSeatWrap)||!DrivingView||!DrivingView->bInside||!DrivingView->Cabin.IsValid())return;
    if(Driver&&InVehicle()&&!Driver->HasCabinArms()){
        TInlineComponentArray<UPrimitiveComponent*> RiderParts;Driver->GetComponents(RiderParts);
        for(auto* Part:RiderParts)if(Part)Hidden.Add(Part->GetPrimitiveSceneId());
    }
    if(auto* Actor=DrivingView->Mount.Get()){
        TInlineComponentArray<UPrimitiveComponent*> Items;Actor->GetComponents(Items);
        for(auto* Comp:Items)if(Comp&&Comp!=DrivingView->Cabin.Get()&&Comp!=DrivingView->Mirror.Get()&&
            Comp!=DrivingView->Wheel.Get()&&Comp!=DrivingView->DoorTrim.Get()&&Comp!=DrivingView->Instruments.Get()&&
            Comp!=DrivingView->Lever.Get()&&Comp!=DrivingView->Ignition.Get()&&Comp!=DrivingView->LightingBank.Get()&&
            Comp!=DrivingView->GlassSweep.Get()&&(DrivingView->GlassSweep.IsValid()||!Comp->GetName().Contains(TEXT("Wiper"))))Hidden.Add(Comp->GetPrimitiveSceneId());
    }
}
void ANRVehicleController::ClearBoardView(){
    if(Driver)Driver->CabinArms(false);
    if(DrivingView)DrivingView->Clear();
    bSeatWrap=false;bTrackedControls=false;
}
void ANRVehicleController::BoardView(APawn* Vehicle,const FVector& Eye,double Frame,float D,bool Bus){
    using EKind=NRCabin::EKind;
    if(!DrivingView)DrivingView=MakeShared<FNRDrivingView>();
    auto& Cam=*DrivingView;
    const EKind Type=Bus?EKind::Bus:EKind::Road;
    if(Cam.Mount.Get()!=Vehicle||Cam.Kind!=Type||!Cam.bTracked){
        Cam.Clear();Cam.Mount=Vehicle;Cam.Kind=Type;Cam.bTracked=true;
    }
    bTrackedControls=true;
    Cam.bBoarding=true;Cam.BoardFrame=Frame;Cam.Origin=Eye;Cam.Side=Eye.Y>0.?1.:-1.;
    Cam.Yaw=Cam.Pitch=Cam.OrbitHold=0.;
    if(Cam.bPanelOn!=(Frame>=62.)){
        Cam.bPanelOn=Frame>=62.;Cam.TickDelay=0.;
    }
    bSeatWrap=bEntryEyes&&Frame>=50.;
    Cam.Step(this,Vehicle,Type,bEntryEyes&&Frame>=16.,0.f,false,D);
    if(Cam.DoorTrim.IsValid())Cam.DoorTrim->SetVisibility(bSeatWrap);
}
