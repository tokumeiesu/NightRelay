#pragma once
#include "CoreMinimal.h"
#include "HAL/PlatformProcess.h"
#include "GameFramework/Pawn.h"
#include "Components/PointLightComponent.h"
class ANRGameMode;class APlayerController;class APawn;class UPointLightComponent;
class FNRActionRoad {
    struct Agent {TWeakObjectPtr<APawn> Car;TArray<FVector> Path;int32 Next=0;double FinishedAt=-1; TWeakObjectPtr<UPointLightComponent> Red,Blue;};
    Agent Police,Racer;FProcHandle Proc;FString Result;double Requested=0,Retry=0,RaceElapsed=0;bool bRace=false;
    void ClearAgent(Agent& A);void StopRequest();bool Spawn(ANRGameMode* GM,Agent& A,const TArray<FVector>& Path,bool IsPolice,double Z);void Drive(ANRGameMode* GM,Agent& A,double Speed,double D);
public:
    void VisitVehicles(TFunctionRef<void(APawn*)> Visit)const{
        if(auto* Car=Police.Car.Get())Visit(Car);
        if(auto* Car=Racer.Car.Get())Visit(Car);
    }
    const APawn* PoliceCar() const {return Police.Car.Get();}
    const APawn* RivalCar() const {return Racer.Car.Get();}
    void Clear();void Tick(ANRGameMode* GM,APlayerController* PC,float D);bool StartRace(ANRGameMode* GM,const TArray<FVector2D>& Points,APawn* Player);void CancelRace();int RaceProgress()const{return Racer.Next;}double RaceFinish()const{return Racer.FinishedAt;}bool HasRacer()const{return bRace&&Racer.Car.IsValid();}bool HasPolice()const{return Police.Car.IsValid();}
};
