#pragma once
#include "CoreMinimal.h"
class ANRGameMode;
class APawn;
namespace NRWeather {
void SetMode(int32 Mode);
void Tick(ANRGameMode* Game,APawn* Pawn,float Delta);
float Exposure(const UWorld* World,const FVector& Point);
float Intensity(const ANRGameMode* Game);
float Moisture(const UWorld* World);
}
