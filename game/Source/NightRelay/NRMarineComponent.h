#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "NRMarineComponent.generated.h"
// Opt-in gameplay vessel. Caller must establish actual water coverage before enabling.
UCLASS(ClassGroup=(NightRelay),meta=(BlueprintSpawnableComponent))
class NIGHTRELAY_API UNRMarineComponent : public UActorComponent {
    GENERATED_BODY()
public:
    UNRMarineComponent();
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Marine") bool bWaterVerified=false;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Marine") float WaterSurfaceCm=0;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Marine") float WaveAmplitudeM=.08f;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Marine") float WaterDensity=1025.f;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Marine") float DisplacementM3=4;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Marine") float FullDepthM=1;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Marine") float Throttle=0;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Marine") float Rudder=0;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Marine") float MaxThrustNewtons=3000;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Marine") TArray<FVector> FloatOffsets;
    virtual void TickComponent(float DeltaTime,ELevelTick TickType,FActorComponentTickFunction* ThisTickFunction) override;
};
