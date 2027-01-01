#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "NRRoadCarMath.h"
#include "NRPlayerRoadPawn.generated.h"
struct FNRCarPort;
class UProceduralMeshComponent;
class UBoxComponent;
class USceneComponent;
class USpringArmComponent;
class UCameraComponent;
class UStaticMeshComponent;
class UStaticMesh;
class UMaterialInterface;
class USpotLightComponent;
class UPointLightComponent;

UCLASS()
class NIGHTRELAY_API ANRPlayerRoadPawn : public APawn {
    GENERATED_BODY()
public:
    ANRPlayerRoadPawn();
    virtual void Tick(float DeltaSeconds) override;
    virtual void BeginPlay() override;
    virtual FVector GetVelocity() const override {return MotionVelocity;}
    void SetDrivingInput(double Throttle,double Turn,bool Reverse,bool Handbrake,bool Menu);
    static bool SupportedSpawn(UWorld* World,FVector At,double Yaw,const AActor* Driver,int32 ExpectedGrade,FTransform& Out,bool PreferFit=false);
    static bool SupportedRunout(UWorld* World,const FTransform& Start,const AActor* Driver,int32 ExpectedGrade);
    void Park();
    void CycleLighting(){LightSetting=(LightSetting+1)%4;}
    int32 LightingMode()const{return LightSetting;}
    void SetModelKey(const FString& Key);
    FString ModelKey()const{return ActiveModelKey;}
    void CycleWipers(){bSelectedWipers=true;WiperMode=(WiperMode+1)%3;}
    void WakeWipers(float Rain){if(!bSelectedWipers)WiperMode=Rain>.7f?2:Rain>.09f?1:0;}
    double WiperStroke()const{return WiperProgress;}
    int32 WiperSetting()const{return WiperMode;}
    void SetDoorOpen(bool bOpen,bool bPlaySound=true);
    bool HasAccessDoor()const;
    bool SlidingDoor()const{return BodyStyle()==5;}
    FVector AccessGrip(float Opening,bool Inside=false,float Pull=0.f)const;
    FVector AccessSeat(double Half)const;
    FTransform CabinFrame()const;
    void SetAccessPose(float Fraction,float Pull,bool Managed);
    bool CanOpenFrom(const AActor* Person)const;
    bool IsDoorOpen()const{return DoorTarget>0.5f||DoorAngle>8.f;}
    float DoorOpenFraction()const{return FMath::Clamp(DoorAngle/58.f,0.f,1.f);}
    void SoundHorn();
    float SpeedKmh()const{return float(FMath::Abs(State.speed)*3.6);}
    float EstimatedRpm()const{return float(FMath::Clamp(850.+FMath::Abs(State.speed)*165.,800.,6800.));}
    bool IsReversing()const{return Controls.reversing;}
    bool HasUserCarModel()const{return bUserCarVisual;}
    bool BrakeLamp()const{return Controls.handbrake||Controls.throttle<-.12||Controls.menu;}
    bool BackupLamp()const{return Controls.reversing;}
    USceneComponent* LampMount()const{return BodyRig.Get();}
    void SetTrim(int32 Index);
    int32 BodyStyle()const{return int32(Trim);}
    float SteerFraction()const{return float(State.steer);}
    static const TCHAR* TrimName(int32 Index);
    FVector EstimatedContactPoint() const;
    void CompleteRoadWarp(const FTransform& Landing);
    void RebaseToRoad(const FVector& GroundEstimate,bool KeepMotion=false);
    void FollowRoadCorrection(double DeltaCM);
#if !UE_BUILD_SHIPPING
    static bool DrivingQASpawn(UWorld* World,FVector At,double Yaw,FTransform& Out);
    NRRoadCar::Profile DriverProfile() const{return Profile;}
    bool bDrivingQA=false;
    double QATurn=0.,QAThrottle=0.;
    int32 MissingSupport=0,HeightStops=0,SweepStops=0;
    double LargestWheelHeightCm=0.;
    int32 QATerrainFits=0;
    FString QALastBlock;
    bool StepTunnelDriveQA(double Steer=0.,double Throttle=.36);
#endif
    bool CanExit() const{return NRRoadCar::CanExit(State.speed);}
    bool CanChangeGear() const{return NRRoadCar::CanChangeGear(State.speed);}
    FString DrivingStatus() const;
    static bool FindSpawn(UWorld* World,const FVector& At,double Yaw,const AActor* Driver,FTransform& Spawn);
private:
    UPROPERTY() TObjectPtr<UBoxComponent> Chassis;
    UPROPERTY() TObjectPtr<USceneComponent> BodyRig;
    UPROPERTY() TObjectPtr<USpringArmComponent> Boom;
    UPROPERTY() TObjectPtr<UCameraComponent> Chase;
    UPROPERTY() TArray<TObjectPtr<USceneComponent>> WheelSteer;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> WheelMesh;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> AccentMesh;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> DarkMesh;
    NRRoadCar::Trim Trim=NRRoadCar::Trim::Coupe;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> TouringBody;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> RunningLights;
    UPROPERTY() TArray<TObjectPtr<UProceduralMeshComponent>> TouringWheels;
    UPROPERTY() TObjectPtr<USceneComponent> SportsRoot;
    UPROPERTY() TObjectPtr<USceneComponent> UserCarRoot;
    UPROPERTY() TObjectPtr<USceneComponent> DoorPivotFL;
    UPROPERTY() TObjectPtr<USceneComponent> WiperPivotL;
    UPROPERTY() TObjectPtr<USceneComponent> WiperPivotR;
    UPROPERTY() TObjectPtr<USceneComponent> SteerPivot;
    UPROPERTY() TObjectPtr<USpotLightComponent> HeadSpotL;
    UPROPERTY() TObjectPtr<USpotLightComponent> HeadSpotR;
    UPROPERTY() TObjectPtr<UPointLightComponent> TailGlowL;
    UPROPERTY() TObjectPtr<UPointLightComponent> TailGlowR;
    int32 LightSetting=3,WiperMode=0; // 0=OFF, 1=LOW, 2=HIGH, 3=AUTO
    float DoorTarget=0.f,DoorAngle=0.f,DoorCloseAt=0.f;
    bool bSelectedWipers=false;
    float WiperPhase=-1.5707963f,WiperProgress=0.f;
    double LastWiperSoundAt=0.,LastHornAt=0.,LastSkidSoundAt=0.;
    FString ActiveModelKey=TEXT("Kaorax");
    FVector HeadLampOffset=FVector(168.,56.,-6.);
    FVector TailLampOffset=FVector(-168.,56.,-4.);
    TSharedPtr<FNRCarPort> OriginalPort,TouringPort;
    FNRCarPort* CurrentPort()const;
    void PrepareTouringPort(double Top,double Belt);
    bool PrepareOriginalPort(USceneComponent* Root,const FBox& LeftDoor);
    bool bAccessManaged=false;
    FBox FactoryDoor=FBox(ForceInit);
    bool bUserCarVisual=false;
    bool LoadUserCarVisual();
    void UpdateArticulation(double Dt);
    void UpdateHeadlamps();
    bool bAlternateBody=false,bLitBrake=false,bLitReverse=false;
    void UpdateRunningLights(bool Brake,bool Reverse);
    NRRoadCar::Profile Profile=NRRoadCar::Profile::Standard;
    NRRoadCar::State State;
    NRRoadCar::Input Controls;
    FVector MotionVelocity=FVector::ZeroVector;
    double WheelPhase=0.;
    double SupportGrace=0.;
    bool bContact=false,bBlocked=false,bRebasePending=false,bGroundFitted=false;
    bool RestoreSportVisual();
    bool bOriginalSportVisual=false;
    UStaticMeshComponent* Part(const TCHAR* Name,USceneComponent* Parent,UStaticMesh* Mesh,
        const FVector& Offset,const FVector& Scale);
    void Advance(double Dt);
};
