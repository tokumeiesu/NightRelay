#pragma once
#include "CoreMinimal.h"

// Simulated intersection time. The lens shader in generate.py uses the same
// game clock, including pause. Neither state nor timing is a live feed.
namespace NRSignal {
struct FApproach {
    FVector Middle,Face;
    double Half;
    bool Alternate;
};
inline bool Second(const FVector& Axis){
    return FMath::Abs(Axis.Y)>FMath::Abs(Axis.X);
}
struct FPlan {
    TArray<FApproach> Approaches;
    void Reset(){Approaches.Reset();}
    void Add(const FVector& Mid,const FVector& Face,const FVector& Post){
        if(!Face.IsNearlyZero()&&!Mid.ContainsNaN()){
            const auto Cross=FVector::CrossProduct(FVector::UpVector,Face);
            const double Half=FMath::Clamp(FMath::Abs(Cross|(Post-Mid))-32.,190.,1620.);
            Approaches.Add({Mid,Face,Half,Second(Face)});
        }
    }
    // Distance in metres until a car's front bumper reaches the setback.
    // Never apply a red light to a crossing flyover or another carriageway.
    double Limit(const FVector& Position,const FVector& Forward,double Speed,double Time,double Top)const{
        double Limit=Top;
        for(const auto& Approach:Approaches){
            const auto V=Approach.Middle-Position;
            if(FMath::Abs(V.Z)>215.||V.SizeSquared2D()>FMath::Square(7300.)||
                (Forward|Approach.Face)>-.852)continue;
            const auto Side=FVector::CrossProduct(FVector::UpVector,Approach.Face);
            if(FMath::Abs(V|Side)>Approach.Half)continue;
            const double Gap=(-(V|Approach.Face)-411.)*.01;
            if(Gap<-.86||Gap>68.)continue;
            const double T=FMath::Fmod(Time+(Approach.Alternate?32.:0.),64.);
            if(T<26.|| (T<29.&&Gap<Speed*.43+Speed*Speed*.16))continue;
            Limit=FMath::Min(Limit,FMath::Sqrt(5.1*FMath::Max(0.,Gap-.04)));
        }
        return Limit;
    }
};
}
