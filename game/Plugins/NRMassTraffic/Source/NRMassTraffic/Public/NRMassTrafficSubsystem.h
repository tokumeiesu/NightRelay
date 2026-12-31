#pragma once
#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "MassEntityTypes.h"
#if __has_include("Mass/EntityHandle.h")
#include "Mass/EntityHandle.h"
#else
#include "MassEntityHandle.h"
#endif
#include "NRMassTrafficSubsystem.generated.h"
USTRUCT()
struct FNRMassRoadAgent : public FMassFragment {
    GENERATED_BODY()
    double Distance=0, Speed=0;
    bool Physical=false;
};
// Non-owning handoff key is invalidated when the graph is replaced.
struct FNRMassVehicleTicket {FMassEntityHandle Entity;uint64 Generation=0;int32 Link=INDEX_NONE;double Distance=0,Speed=0,Length=0,Limit=0;TArray<FVector2D> Shape;};
UCLASS()
class NRMASSTRAFFIC_API UNRMassTrafficSubsystem : public UTickableWorldSubsystem {
    GENERATED_BODY()
public:
    void SetGraph(const FString& Path);
    void Candidates(const FString& Path,const FVector2D& LatLon,TArray<FNRMassVehicleTicket>& Out);
    bool Claim(const FNRMassVehicleTicket& Ticket);
    bool UpdatePhysical(const FNRMassVehicleTicket& Ticket,double Distance,double Speed,bool Release);
    virtual void Tick(float DeltaTime) override;
    virtual TStatId GetStatId() const override {RETURN_QUICK_DECLARE_CYCLE_STAT(UNRMassTrafficSubsystem,STATGROUP_Tickables);}
    virtual void Deinitialize() override;
private:
    struct FLink {double Length=0,Limit=0; TArray<FMassEntityHandle> Agents;TArray<FVector2D> Shape;};
    TArray<FLink> Links; FString Requested,Active; FDateTime ActiveStamp; double Accumulator=0,NextLoad=0;uint64 Generation=1;
    void ResetAgents(); bool Load(const FString& Path);
};
