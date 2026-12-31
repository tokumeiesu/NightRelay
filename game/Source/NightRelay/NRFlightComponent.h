#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "NRFlightComponent.generated.h"
// Attach to a rigged aircraft with a simulated primitive root. Off until explicitly enabled.
UCLASS(ClassGroup=(NightRelay),meta=(BlueprintSpawnableComponent))
class NIGHTRELAY_API UNRFlightComponent : public UActorComponent {
    GENERATED_BODY()
public:
    UNRFlightComponent();
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Flight") bool bFlightEnabled=false;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Flight") float Throttle=0;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Flight") float WingAreaM2=16.2f;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Flight") float ThrustNewtons=2600.f;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Flight") float AirDensity=1.225f;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Flight") FVector WindMetersPerSecond=FVector::ZeroVector;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Flight") float WingspanM=10.5f;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Flight") FVector FlightControls=FVector::ZeroVector;
    UFUNCTION(BlueprintCallable,Category="Flight") void SetFlightControls(float InThrottle,float Roll,float Pitch,float Yaw);
    virtual void TickComponent(float DeltaTime,ELevelTick TickType,FActorComponentTickFunction* ThisTickFunction) override;
};
