#pragma once
#include "CoreMinimal.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Engine/TextureRenderTarget2D.h"

// The visual lifetime of a vehicle does not belong to a short traffic link.
// Include the entire vehicle and a turning margin in both the main view and
// the active rear camera, even when a street is temporarily occluded.
struct FNRTrafficSight {
    struct FLens {
        FVector Eye,Forward,Right,Up;
        double Horizontal,Vertical;
        bool Contains(const FVector& P)const{
            const auto D=P-Eye;
            const double Ahead=D|Forward;
            constexpr double Margin=455.;
            return Ahead>-Margin&&FMath::Abs(D|Right)<FMath::Max(0.,Ahead)*Horizontal+Margin*(1.+Horizontal)
                &&FMath::Abs(D|Up)<FMath::Max(0.,Ahead)*Vertical+Margin*(1.+Vertical);
        }
    };
    struct FHistory {
        struct FFrame {double Time;TArray<FLens,TInlineAllocator<3>> Seen;};
        TArray<FFrame> Frames;
        void Reset(){Frames.Reset();}
        void Capture(double Now,const TArray<FLens,TInlineAllocator<3>>& Views){
            Frames.RemoveAll([&](const FFrame& F){return Now-F.Time>1.65||F.Time>Now;});
            if(!Views.IsEmpty()&&(Frames.IsEmpty()||Now-Frames.Last().Time>.14))
                Frames.Add(FFrame{Now,Views});
        }
        bool Recent(const FVector& Position)const{
            for(const auto& Frame:Frames)for(const auto& View:Frame.Seen)if(View.Contains(Position))return true;
            return false;
        }
    };
    TArray<FLens,TInlineAllocator<3>> Views;
    const FHistory* Previous=nullptr;
    FVector Driver=FVector::ZeroVector,Travel=FVector::ZeroVector;
    void Add(FVector Eye,FRotator Facing,double Fov,double Aspect){
        const FRotationMatrix Basis(Facing);
        const double H=FMath::Tan(FMath::DegreesToRadians(FMath::Clamp(Fov*.5+9.,32.,85.)));
        Views.Add(FLens{Eye,Basis.GetUnitAxis(EAxis::X),Basis.GetUnitAxis(EAxis::Y),Basis.GetUnitAxis(EAxis::Z),H,H/FMath::Max(.6,Aspect)+.12});
    }
    explicit FNRTrafficSight(UWorld* W,APawn* Pawn,FHistory* History=nullptr):Previous(History),Driver(Pawn->GetActorLocation()){
        Travel=Pawn->GetVelocity();
        auto* PC=W->GetFirstPlayerController();if(!PC||!PC->PlayerCameraManager)return;
        int32 Width=0,Height=0;PC->GetViewportSize(Width,Height);
        if(!Width||!Height)return;
        FVector Camera;FRotator Angle;PC->GetPlayerViewPoint(Camera,Angle);
        const double Fov=PC->PlayerCameraManager->GetFOVAngle();
        Add(Camera,Angle,Fov,double(Width)/Height);
        TInlineComponentArray<USceneCaptureComponent2D*> Captures(Pawn);
        for(const auto* Capture:Captures)if(Capture&&Capture->IsRegistered()&&Capture->TextureTarget&&Capture->IsVisible())
            Add(Capture->GetComponentLocation(),Capture->GetComponentRotation(),Capture->FOVAngle,
                double(Capture->TextureTarget->SizeX)/FMath::Max(1,Capture->TextureTarget->SizeY));
        if(History)History->Capture(W->GetTimeSeconds(),Views);
    }
    bool Visible(const FVector& P)const{
        for(const auto& Lens:Views)if(Lens.Contains(P))return true;
        return Views.IsEmpty();
    }
    bool CanEnter(const FVector& P)const{
        const double Radius=2340.+FMath::Min(2250.,Travel.Size2D()*.52);
        return FVector::DistSquared2D(Driver,P)>FMath::Square(Radius)&&!Visible(P)&&
               (!Previous||!Previous->Recent(P));
    }
    struct FLifetime{
        double HiddenFor=0.,Pursuit=0.,Memory=0.;
        FVector LastDriver=FVector::ZeroVector;
        bool HasDriver=false;
        void OnMove(){HasDriver=false;HiddenFor=0.;}
        bool Retire(const FNRTrafficSight& Sight,const AActor& Car,bool Finished,double Dt){
            const FVector P=Car.GetActorLocation();
            const double Distance=FVector::DistSquared2D(Sight.Driver,P);
            const double Step=FMath::Clamp(Dt,0.,.35);
            const auto Relative=(P-Sight.Driver).GetSafeNormal2D();
            const bool InView=Sight.Visible(P);
            // Kinematic vehicles (and some non-physics players) do not report
            // component velocity. Use the driver's own frame displacement too.
            FVector Motion=Sight.Travel;
            if(HasDriver&&Step>.0001&&Motion.SizeSquared2D()<22500.){
                const auto Delta=Sight.Driver-LastDriver;
                if(Delta.SizeSquared2D()<FMath::Square(8400.*Step+50.))Motion=Delta/Step;
            }
            LastDriver=Sight.Driver;HasDriver=true;
            const double Speed=Motion.Size2D();
            const bool Following=Distance<FMath::Square(16800.)&&Speed>126.&&
                (Motion.GetSafeNormal2D()|Relative)>.57&&(Car.GetActorForwardVector()|Relative)>.18;
            // Seeing the same vehicle ahead for a sustained interval protects it
            // across short detours, blind corners, stop lines and cell changes.
            Pursuit=FMath::Clamp(Pursuit+(Following?(InView?Step:Step*.2):-Step*.65),0.,4.);
            if(Pursuit>=1.45&&Following)Memory=24.;
            else Memory=FMath::Max(0.,Memory-Step);
            if(InView||Distance<FMath::Square(5800.)||Car.WasRecentlyRendered(.45f)||
               (Memory>0.&&Distance<FMath::Square(48000.))){
                HiddenFor=0.;return false;
            }
            HiddenFor+=Step;
            return (Distance>FMath::Square(20100.)&&HiddenFor>4.5)||
                   (Finished&&Distance>FMath::Square(7600.)&&HiddenFor>11.);
        }
    };
};
