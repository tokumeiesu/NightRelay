#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "NRRailBogieComponent.generated.h"
// For independent physics rail bodies. The source must resolve the track position and tangent.
UCLASS(ClassGroup=(NightRelay),meta=(BlueprintSpawnableComponent))
class NIGHTRELAY_API UNRRailBogieComponent: public UActorComponent {
    GENERATED_BODY()
public:
    UNRRailBogieComponent();
    UFUNCTION(BlueprintCallable,Category="Rail") bool SetVerifiedRailContacts(FVector Front,FVector Rear,FVector Tangent);
    virtual void TickComponent(float DeltaTime,ELevelTick TickType,FActorComponentTickFunction* ThisTickFunction) override;
private:
    FVector RailFront=FVector::ZeroVector,RailRear=FVector::ZeroVector,RailTangent=FVector::ZeroVector;double ValidUntil=0;
};
