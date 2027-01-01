#pragma once
#include "CoreMinimal.h"

// This is the actual stripe lattice, in centimetres. The pose check and
// diagram use these corners, including skewed and sloped end bays.
struct FNRPaintedBay {
    FIntPoint Key;
    FVector A,B,C,D;
    bool Inferred=false;
    FVector Centre()const{return (A+B+C+D)*.25;}
};

struct FNRBayGuide {
    bool Shown=false,Within=false,NearMarkedStop=false,Backing=false,Estimated=false,AtStop=false;
    FIntPoint Locked=FIntPoint::ZeroValue;
    FVector2D Side=FVector2D::ZeroVector,Axis=FVector2D::ZeroVector;
    FVector2D Corners[4];
    double HalfWidth=87.,HalfLength=192.,Offset=0.,CentreGap=DBL_MAX;
    double Left=0.,Right=0.,Front=0.,Rear=0.,Degrees=0.,Bend=0.,StoppedSince=0.,LastSeen=0.;
    bool Settled(double Now)const{return Within&&StoppedSince>0.&&Now-StoppedSince>=.38;}
    void Hide(){Shown=Within=NearMarkedStop=AtStop=false;StoppedSince=LastSeen=0.;Locked=FIntPoint::ZeroValue;}
    void Fit(const FNRPaintedBay& Bay,const FVector& Location,FVector2D Drive,FVector2D Across,
             FVector Extents,double Steering,bool Reverse,double Speed,double Time){
        const bool Changed=Locked!=Bay.Key||!Shown;
        Shown=true;Locked=Bay.Key;LastSeen=Time;Backing=Reverse;
        Bend=Steering;
        HalfWidth=Extents.Y;HalfLength=Extents.X;
        auto Relative=[&](const FVector& X){
            const auto D=FVector2D(X-Location);
            return FVector2D(D|Across,D|Drive);
        };
        Corners[0]=Relative(Bay.A);Corners[1]=Relative(Bay.B);
        Corners[2]=Relative(Bay.C);Corners[3]=Relative(Bay.D);
        const auto Centroid=Relative(Bay.Centre());
        CentreGap=Centroid.Size();
        Axis=(Corners[3]+Corners[2]-Corners[0]-Corners[1]).GetSafeNormal();
        if(Axis.Y<0.)Axis*=-1.;
        Side={Axis.Y,-Axis.X};
        Offset=Centroid|Side;
        Degrees=FMath::RadiansToDegrees(FMath::Atan2(Axis.X,Axis.Y));
        // Distances from the oriented chassis support points to all four
        // painted lines. The same formula works for nose-in and reverse.
        Left=Right=Front=Rear=DBL_MAX;
        for(int32 I=0;I<4;++I){
            const FVector2D E=(Corners[(I+1)%4]-Corners[I]).GetSafeNormal();
            FVector2D In(-E.Y,E.X);
            if(((Centroid-Corners[I])|In)<0.)In*=-1.;
            const double Space=-(Corners[I]|In)-FMath::Abs(In.X)*HalfWidth-FMath::Abs(In.Y)*HalfLength;
            if(I==1||I==3){
                if((In|Side)>0.)Left=Space;else Right=Space;
            }else if((In|Axis)>0.)Rear=Space;else Front=Space;
        }
        Within=FMath::Min(Left,Right)>=-1.5&&FMath::Min(Front,Rear)>=-3.&&FMath::Abs(Degrees)<=12.;
        if(Changed||!Within||Speed>25.)StoppedSince=0.;
        if(Within&&Speed<=25.&&StoppedSince<=0.)StoppedSince=Time;
    }
};
