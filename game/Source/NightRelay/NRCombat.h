#pragma once
#include "CoreMinimal.h"
#include "NRActionMath.h"
#include "Engine/HitResult.h"
class ANRCharacter;

namespace NRCombat {
// Shared event times for the rig, shell effects, trigger and sight return.
inline double CycleEnd(int32 Gun){return Gun==NRAction::Marksman?.88:Gun==NRAction::Shotgun?.5:0.;}
inline double EjectAt(int32 Gun){return Gun==NRAction::Marksman?.406:Gun==NRAction::Shotgun?.246:.024;}
inline double LoadFrames(int32 Gun,int32 Count){return Gun==NRAction::Shotgun?18.+7.*FMath::Clamp(Count,1,6):60.;}
inline double LoadSeconds(int32 Gun,int32 Count){return NRAction::Guns[Gun].load*LoadFrames(Gun,Count)/60.;}
inline double ShellFrame(int32 Gun,int32 Count,double Remaining){
    return LoadFrames(Gun,Count)-60.*Remaining/FMath::Max(.01,NRAction::Guns[Gun].load);
}
inline const TCHAR* Name(int32 K){
    switch(K){
    case NRAction::Carbine:return TEXT("CARBINE");
    case NRAction::Shotgun:return TEXT("SHOTGUN");
    case NRAction::Marksman:return TEXT("PRECISION");
    case NRAction::Saber:return TEXT("ARC SABER");
    case NRAction::Baton:return TEXT("BATON");
    default:return TEXT("PISTOL");
    }
}
inline const TCHAR* Label(int32 K){
    switch(K){
    case NRAction::Carbine:return TEXT("カービン");
    case NRAction::Shotgun:return TEXT("ショットガン");
    case NRAction::Marksman:return TEXT("狙撃銃");
    case NRAction::Saber:return TEXT("光刃剣");
    case NRAction::Baton:return TEXT("警棒");
    default:return TEXT("ハンドガン");
    }
}
// Both HUD and hit sampling reference the original 24 Hz contact cuts.
inline constexpr double CutStart[]={10.5,34.,49.,96.,118.};
inline constexpr double CutEnd[]={17.2,41.,56.,103.,125.5};
inline constexpr double ParryTime=.31,RaiseGuard=.48/7.;
struct FDuel {
    TWeakObjectPtr<ANRCharacter> Incoming[4],Redirect;
    double Yaw=0.,ETA=-1.,Duration=0.;
    void Remember(ANRCharacter* Who);
};
struct FSlash {
    double Frame=-1.,Speed=1.,Yaw=0.,Queued=0.,Guard=0.,Pause=0.,Dodge=0.,LastPress=0.;
    double LastX=0.,LastLift=0.,LastY=0.,Recover=0.,EndFrame=0.;
    int32 Step=0,LastHit=-1;
    bool bHeldChain=false,bGrounded=true,bDeflected=false;
    FVector LastBase=FVector::ZeroVector,LastTip=FVector::ZeroVector;
    TSet<TWeakObjectPtr<AActor>> Hit;
    TSet<TWeakObjectPtr<UPrimitiveComponent>> HitParts;
    bool Active()const{return Frame>=0.;}
};
// The two coloured fronts use one terrain profile. The trailing gold
// reflection cannot damage a second time. Profile storage exists only
// while an actual impact is propagating.
struct FGroundWave {
    static constexpr int32 Sectors=40,Steps=6;
    static constexpr double Outer=267.,Step=Outer/Steps;
    struct FRay {
        double Z[Steps+1]={};
        double End=Outer;
        double Level(double R)const{
            const double U=FMath::Clamp(R/Step,0.,double(Steps));
            const int32 J=FMath::Min(Steps-1,int32(U));
            return FMath::Lerp(Z[J],Z[J+1],U-J);
        }
    };
    TArray<FRay> Front;
    TSet<TWeakObjectPtr<AActor>> Struck;
    TSet<FIntVector> Broken;
    int32 Built=0;
    double Advanced=0.;
    static double Radius(double Age,int32 Band=0){
        const double U=FMath::Clamp((Age-Band*.112)/.72,0.,1.);
        return (1.-FMath::Square(1.-U))*(Band?203.:Outer);
    }
    static FVector Ray(int32 Id){
        const double T=Id*(2.*PI/Sectors);
        return FVector(FMath::Cos(T),FMath::Sin(T),0.);
    }
    void Begin(const FSlash& Strike){
        Struck=Strike.Hit;Front.Reset();Front.SetNum(Sectors);Broken.Reset();Built=0;Advanced=0.;
    }
    FVector Rim(int32 Id,double R)const{
        const int32 N=Id%Sectors;
        if(!Front.IsValidIndex(N))return FVector::ZeroVector;
        const auto& Sample=Front[N];
        const double D=FMath::Min(R,Sample.End);
        return Ray(N)*D+FVector(0,0,Sample.Level(D));
    }
};
struct FTrailPoint {
    FVector A,B;
    double Born;
};
struct FBrass {
    FVector P,V;
    FRotator R;
    double Life;
    bool bBounce;
    int32 Weapon=NRAction::Pistol;
};
struct FSpentMag {
    FVector P=FVector::ZeroVector,V=FVector::ZeroVector;
    FQuat Q=FQuat::Identity;
    int32 Type=0,Bounces=0;
    double Life=6.;
};
struct FSpark {
    FVector P,V;
    FLinearColor Ink;
    double Life,Time;
    int32 Style;
};
struct FFollow {
    FVector A=FVector::ZeroVector,B=FVector::ZeroVector,Normal=FVector::UpVector;
    FHitResult Hit;
    FVector Offset=FVector::ZeroVector;
    double Factor=1.;
    TWeakObjectPtr<ANRCharacter> Victim;
    double Clock=-1.,Flight=1.35,Power=0.;
    bool Fired=false,CancelView=false;
    bool Active()const{return Clock>=0.;}
    bool Camera()const{return Active()&&!CancelView;}
};
struct FCover {
    TWeakObjectPtr<UPrimitiveComponent> Wall;
    FVector Point=FVector::ZeroVector,Normal=FVector::ForwardVector;
    double Stance=0.,Lean=0.,Sign=1.,Refresh=0.;
    bool Low=false,Stuck=false,Exposed=false;
};
// The requested slot changes immediately. The rig keeps the previous mesh
// until the hand reaches its carry point, then switches while the fingers open.
struct FExchange {
    int32 From=INDEX_NONE,To=INDEX_NONE;
    double Now=0.,Release=0.,Take=0.,End=0.;
    FTransform Start=FTransform::Identity;
    FVector Palms[2]={FVector::ZeroVector,FVector::ZeroVector};
    FVector Axes[2]={FVector::ForwardVector,FVector::ForwardVector};
    bool Captured=false;
    static double Travel(int32 K){
        if(K==INDEX_NONE)return 0.;
        if(K==NRAction::Pistol||K==NRAction::Baton)return 6.;
        return K==NRAction::Marksman?10.:K==NRAction::Saber?9.:8.;
    }
    void Begin(int32 Old,int32 Next){
        From=Old;To=Next;Now=0.;
        Release=Travel(From)*.83;
        Take=Release+((From==INDEX_NONE||To==INDEX_NONE)?2.75:3.);
        End=Take+Travel(To);
    }
    bool Active()const{return End>Now;}
    bool Lowering()const{return From>=0&&Now<Release+(Take-Release)*.5;}
    int32 Item()const{return Lowering()?From:To>=0?To:From;}
    bool Display()const{return !Active()||(From>=0&&Now<Release)||(To>=0&&Now>=Take);}
    double Fraction()const{return End>0.?FMath::Clamp(Now/End,0.,1.):1.;}
};
struct FReaction {
    // Local impulse, shoulder that leads, and floor samples at the
    // predicted shoulder/boot positions. Updated once per contact.
    FVector Push=FVector(-1.,0.,0.);
    FVector Landing=FVector(-1.,0.,0.);
    double At=-10.,Force=0.,Side=1.,Chest=0.,Leg=0.,Head=0.;
    double ShoulderZ=0.,BootZ=0.,Room=1.;
};
struct FState {
    FReaction Reaction;
    FDuel Duel;
    FExchange Exchange;
    FGroundWave Wave;
    FVector Slam=FVector::ZeroVector,Up=FVector::UpVector;
    FSlash Slash;
    FFollow Follow;
    FCover Cover;
    TWeakObjectPtr<ANRCharacter> Focus,LastVictim;
    TArray<FTrailPoint> Trail;
    struct FMark {
        TWeakObjectPtr<UPrimitiveComponent> Parent;
        FVector Point,Normal;
        double Born;
    };
    TArray<FMark> Marks;
    TArray<FBrass> Cases;
    TArray<FSpentMag> Loose;
    bool Dropped=false;
    TArray<FSpark> Sparks;
    double Seconds=0.,Aim=0.,Optic=0.,Range=0.,FocusPoll=0.,Lock=0.,Stability=0.;
    double KickBack=0.,ReturnT=0.,Parry=0.,Counter=0.,Empty=0.,HoldReload=0.;
    double LastFrame=0.;
    double Bolt=10.,SinceShot=10.,Hold=0.,LastReload=0.,Flow=0.,Still=0.;
    double Warn=0.,Incoming=0.,Flinch=0.,YawDamage=0.,ScoreTime=0.,GuardFlash=0.,HitPulse=0.;
    double Thump=0.,HitDistance=0.,Heavy=0.,Linger=0.,LensReturn=0.,Chain=0.;
    int32 ReloadPhase=0,SpentCase=INDEX_NONE;
    int32 Zoom=1,XP=0,Award=0,HitCount=0;
    bool Weak=false,Down=false,Charged=false,Seeking=false,ReloadLatched=false,HitWorld=false;
    bool bAimHeld=false,bPendingPress=false,bFrameFX=false;
    bool Cinematic()const{return Follow.Camera()||(Slash.Active()&&Slash.Step>=3&&Slash.Frame>=59.&&Slash.Frame<=147.);}
};
}
