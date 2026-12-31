#pragma once
#include "CoreMinimal.h"
#include "NRActionMath.h"
#include "Engine/HitResult.h"
class ANRCharacter;

namespace NRCombat {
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
struct FSlash {
    double Frame=-1.,Speed=1.,Yaw=0.,Queued=0.,Guard=0.,Pause=0.,Dodge=0.,LastPress=0.;
    double LastX=0.,LastLift=0.,LastY=0.,Recover=0.,EndFrame=0.;
    int32 Step=0,LastHit=-1;
    bool bHeldChain=false,bGrounded=true;
    FVector LastBase=FVector::ZeroVector,LastTip=FVector::ZeroVector;
    TSet<TWeakObjectPtr<AActor>> Hit;
    TSet<TWeakObjectPtr<UPrimitiveComponent>> HitParts;
    bool Active()const{return Frame>=0.;}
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
struct FState {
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
    TArray<FSpark> Sparks;
    double Seconds=0.,Aim=0.,Optic=0.,Range=0.,FocusPoll=0.,Lock=0.,Stability=0.;
    double KickBack=0.,ReturnT=0.,Parry=0.,Counter=0.,Empty=0.,HoldReload=0.;
    double LastFrame=0.;
    double Bolt=0.,SinceShot=10.,Hold=0.,LastReload=0.,Flow=0.,Still=0.;
    double Warn=0.,Incoming=0.,Flinch=0.,YawDamage=0.,ScoreTime=0.,GuardFlash=0.,HitPulse=0.;
    double Thump=0.,HitDistance=0.,Heavy=0.,Linger=0.,LensReturn=0.,Chain=0.;
    int32 ReloadPhase=0;
    int32 Zoom=1,XP=0,Award=0,HitCount=0;
    bool Weak=false,Down=false,Charged=false,Seeking=false,ReloadLatched=false,HitWorld=false;
    bool bAimHeld=false,bPendingPress=false,bFrameFX=false;
    bool Cinematic()const{return Follow.Camera()||(Slash.Active()&&Slash.Step>=3&&Slash.Frame>=59.&&Slash.Frame<=147.);}
};
}
