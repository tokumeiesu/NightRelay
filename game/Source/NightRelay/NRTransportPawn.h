#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "NRActionMath.h"
#include "NRTransportPawn.generated.h"
class UProceduralMeshComponent;class UBoxComponent;class UStaticMeshComponent;class USpringArmComponent;class UCameraComponent;class UNRFlightComponent;class UNRMarineComponent;
UCLASS()
class NIGHTRELAY_API ANRTransportPawn : public APawn {
    GENERATED_BODY()
public:
    ANRTransportPawn();
    void Configure(bool bBoat,double WaterZ=0,const TArray<FVector2D>& WaterArea=TArray<FVector2D>());
    void ConfigureInshore(double WaterZ);
    bool IsInshore()const{return bInshore;}
    double PilotZ()const{return bInshore?43.:125.;}
    void ConfigureHelicopter(); bool IsHelicopter()const{return bHelicopter;}
    bool IsBoat() const{return bMarine;}
    void SetInput(float Forward,float Right,float Pitch,float Yaw,bool Brake,bool Paused);
    bool CanExit() const;
    FString Status() const;
    virtual FVector GetVelocity() const override;
    virtual void Tick(float DeltaSeconds) override;
private:
    UPROPERTY() TObjectPtr<UBoxComponent> Hull;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Visual;
    UPROPERTY() TObjectPtr<USpringArmComponent> Boom;
    UPROPERTY() TObjectPtr<UCameraComponent> Camera;
    UPROPERTY() TObjectPtr<UNRFlightComponent> Flight;
    UPROPERTY() TObjectPtr<UNRMarineComponent> Marine;
    TArray<FVector2D> VerifiedWater;
    NRAction::Rotor Rotor; bool bHelicopter=false; UPROPERTY() TObjectPtr<UProceduralMeshComponent> RotorVisual;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> SecondaryRotor;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> Spray;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> Airframe;
    bool bInshore=false;
    double WaterCourseSpeed=0.,WheelRate=0.,VisualRoll=0.,SprayClock=0.,RotorPhase=0.;
    FVector WakeVelocity=FVector::ZeroVector;
    void BuildCraft();
    void UpdateInshore(double D);
    void WakeTrail(double D,double Surface);
    bool bMarine=false,bGrounded=false,bBrake=true,bPaused=false;float ForwardAxis=0,RightAxis=0,PitchAxis=0,YawAxis=0,ThrottleValue=0;
};
