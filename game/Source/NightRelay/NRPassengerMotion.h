#pragma once
#include "CoreMinimal.h"

// Each pose is relative to the carriage the passenger entered, including
// the last car of a train. No absolute camera points survive a tile rebase.
struct FNRPassengerMotion {
    bool Ready=false,Moving=false,Outward=false;
    double Side=1.,Walk=0.,Beat=0.,Rail=0.,Clock=0.,Footfall=0.,Door=0.,Wall=0.,Landing=0.;
    bool Aligned=false;
    double PrevYaw=0.;
    double EyeWeight=0.,FirstYaw=0.,FirstPitch=0.,FirstRoll=0.,Fov=82.,Duck=0.;
    FVector BoomPoint=FVector::ZeroVector;
    FVector LastOrigin=FVector::ZeroVector,PreviousSpeed=FVector::ZeroVector;
    FVector Lean=FVector::ZeroVector;
    int32 Samples=0;
    void Travel(const FTransform& Parent,double Delta){
        if(Delta<=.00001)return;
        const FVector Location=Parent.GetLocation();
        const FVector Speed=(Location-LastOrigin)/Delta;
        LastOrigin=Location;
        if(Moving||Delta>.19||Speed.Size2D()>18000.){
            Samples=0;Lean=FVector::ZeroVector;return;
        }
        if(Samples>=2){
            // Keep centrifugal and braking response small. Streaming
            // teleports and boarding steps never become impulses.
            const FVector Force=Parent.InverseTransformVectorNoScale((PreviousSpeed-Speed)/Delta);
            const FVector Goal=FVector(Force.X*.003,Force.Y*.004,0.).GetClampedToMaxSize(1.);
            Lean=FMath::VInterpTo(Lean,Goal,Delta,4.);
        }
        Samples=FMath::Min(2,Samples+1);PreviousSpeed=Speed;
    }
    void Update(double DoorX,double Width,double Sign,double StepZ,double Phase,double Approach,
        double SinceStart,double Total,bool Exit,bool Active,double Stride,FVector Seat){
        Ready=true;Moving=Active;Outward=Exit;Side=Sign;
        Door=DoorX;Wall=Width;Landing=StepZ;Walk=Approach;Clock=SinceStart;
        Beat=Phase-Approach;
        auto Ease=[&](double Begin,double End){return FMath::SmoothStep(Begin,End,Beat);};
        const double Ramp=FMath::SmoothStep(0.,FMath::Min(.36,Approach),Exit?Total-Clock:Clock);
        EyeWeight=Ramp*Ease(-.65,.01);
        Rail=Ease(-.17,.24)*(1.-Ease(.55,.98));
        Footfall=Stride;
        // Lower the forehead at the top step, rotate into the aisle, then
        // incline the torso before loading the seat. Use the reverse beat on exit.
        Duck=.32*Rail+.39*Ease(1.45,1.87)*(1.-Ease(1.90,2.37));
        FirstPitch=(-6.-13.*Rail-9.*Ease(1.08,1.63))*(1.-Ease(1.75,2.36));
        FirstYaw=Sign*((Exit?13.:-13.)*Rail-19.*Ease(.71,1.09)*(1.-Ease(1.15,1.48)));
        FirstRoll=Sign*((Exit?1.:-1.)*2.2*Rail+1.45*Footfall);
        Fov=86.-7.*Rail-4.*Ease(1.08,2.33);
        // Keep the camera inside the clear width of the portal as it crosses
        // the wall. Pull it down below the header before turning into the aisle.
        const double PlatformZ=FMath::Clamp(StepZ+171.,157.,245.);
        const FVector Outside(DoorX+22.,Sign*(Width+212.),PlatformZ);
        const FVector AtStep(DoorX+16.,Sign*(Width+104.),244.);
        const FVector Through(DoorX+23.,Sign*(Width-25.),250.);
        const FVector Inside(DoorX+30.,Sign*13.,238.);
        const FVector NextToSeat(Seat.X-51.,Seat.Y*.08,222.);
        BoomPoint=FMath::Lerp(Outside,AtStep,Ease(-.10,.5));
        BoomPoint=FMath::Lerp(BoomPoint,Through,Ease(.50,1.13));
        BoomPoint=FMath::Lerp(BoomPoint,Inside,Ease(1.13,1.60));
        // Arc around the shoulder via the aisle, never through the passenger.
        const double Sit=Ease(1.60,2.39);
        BoomPoint=FMath::Lerp(BoomPoint,NextToSeat,Sit);
        BoomPoint.Y-=FMath::Sign(Seat.Y)*34.*FMath::Sin(UE_DOUBLE_PI*Sit);
    }
};
