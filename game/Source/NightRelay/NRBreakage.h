#pragma once
#include "CoreMinimal.h"
#include "Engine/HitResult.h"
class ANRGameMode;
class APawn;
class UPrimitiveComponent;
class UInstancedStaticMeshComponent;
struct FPrimitiveInstanceId;
struct FNRImpactScene;

namespace NRImpact {
enum class EPart:uint8 { Street,Light,Glass,Barrier,Trunk,Facade,Wall,Interior,Door,Prop,Parked,Plant,Sign };
void Register(UPrimitiveComponent* Component,EPart Kind,int32 Section=0);
bool HasBreak(UPrimitiveComponent* Component,int32 Slot);
void BeforeOpenings(UPrimitiveComponent* Component);
void Resection(UPrimitiveComponent* Component);
void RetirePlant(UInstancedStaticMeshComponent* Mesh,FPrimitiveInstanceId Id,int32 Index);
int32 Plant(UInstancedStaticMeshComponent* Mesh,FPrimitiveInstanceId Id,FVector P,FVector Size,bool Tree);
void Tick(ANRGameMode* Game,APawn* Observer,float Delta);
bool Trace(UWorld* World,FVector Start,FVector End,FHitResult& Hit);
bool Apply(UWorld* World,const FHitResult& Hit,const FVector& Direction,float Energy,bool Vehicle=false);
void Bumper(AActor* Vehicle,FVector From,FVector To,FQuat Heading,FVector HalfExtent,double SpeedMeters);
bool Missing(UWorld* W,const FVector& P,EPart Kind);
}
