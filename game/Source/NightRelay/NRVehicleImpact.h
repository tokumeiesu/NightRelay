#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "NRVehicleImpact.generated.h"

class UPrimitiveComponent;

// Kinematic road cars use their own swept hit. This adapter collects contacts
// from optional wheel rigs, and defers geometry replacement until post-physics.
UCLASS(Transient)
class NIGHTRELAY_API UNRVehicleImpact : public UActorComponent {
    GENERATED_BODY()
public:
    UNRVehicleImpact();
    static void Attach(UPrimitiveComponent* Body,bool Bus=false);
    virtual void TickComponent(float DeltaTime,ELevelTick TickType,FActorComponentTickFunction* ThisTickFunction) override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:
    UFUNCTION()
    void Contact(UPrimitiveComponent* Sender,AActor* Other,UPrimitiveComponent* Body,FVector NormalImpulse,const FHitResult& Hit);
    TWeakObjectPtr<UPrimitiveComponent> Shell;
    FVector Previous=FVector::ZeroVector,Velocity=FVector::ZeroVector,Extent=FVector(212.,91.,65.),LocalCenter=FVector::ZeroVector;
    struct FContact {FHitResult Hit;FVector Direction;float Strength;};
    TArray<FContact> Impacts;
};
