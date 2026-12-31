#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "NRRailCouplerComponent.generated.h"
class UPrimitiveComponent;class UPhysicsConstraintComponent;
// For independently simulated rail bodies, not for timetable-driven kinematic previews.
UCLASS(ClassGroup=(NightRelay),meta=(BlueprintSpawnableComponent))
class NIGHTRELAY_API UNRRailCouplerComponent : public UActorComponent {
    GENERATED_BODY()
public:
    UFUNCTION(BlueprintCallable,Category="Rail") bool ConnectRailBodies(UPrimitiveComponent* Leading,UPrimitiveComponent* Following,FVector LeadingAnchor,FVector FollowingAnchor);
    UFUNCTION(BlueprintCallable,Category="Rail") void DisconnectRailBodies();
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:
    UPROPERTY() TObjectPtr<UPhysicsConstraintComponent> Coupling;
};
