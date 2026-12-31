#pragma once
#include "CoreMinimal.h"

// Compact, unpossessed vehicles use the same coachwork as the drivable fleet.
struct FNRStreetCar{
    TWeakObjectPtr<USceneComponent> Wheels[4];
    TWeakObjectPtr<USceneComponent> Stops,Flashers[2];
    double Angle=0.,WheelYaw=0.,IndicatorUntil=0.,BrakeUntil=0.;
    int32 Hand=0;
    void Build(AActor* Owner,USceneComponent* Base,uint32 Seed);
    static bool Parked(AActor* Owner,USceneComponent* Base,uint32 Seed);
    void Roll(double Metres,double Speed,double Bend,bool Brake,double Seconds,double Dt);
};
