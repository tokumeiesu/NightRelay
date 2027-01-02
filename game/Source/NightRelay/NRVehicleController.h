#pragma once
#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "NRActionMath.h"
#include "NRShopLedger.h"
#include "Camera/PlayerCameraManager.h"
#include "NRVehicleController.generated.h"
class ANRCharacter;
class ANRTransportPawn;
struct FNRDrivingView;
struct FNRDriverEntry;
struct FNRSeatReadout {
    float Kmh=0.f,Revs=0.f,Opacity=1.f;
    bool Live=false,Drive=false,Reverse=false,Open=false,Approach=false;
    int32 Lamp=-1,Wiper=-1;
};
namespace NRPanel {struct FVehicleOverlay;}
class USpringArmComponent;
class UCameraComponent;
UCLASS()
class NIGHTRELAY_API ANRViewManager : public APlayerCameraManager {
    GENERATED_BODY()
protected:
    virtual void UpdateViewTargetInternal(FTViewTarget& OutVT,float DeltaTime) override;
};
UCLASS()
class NIGHTRELAY_API ANRVehicleController : public APlayerController {
    GENERATED_BODY()
public:
    ANRVehicleController();
    void MountedView(FTViewTarget& View,float D);
    virtual void UpdateHiddenComponents(const FVector& CameraLocation,TSet<FPrimitiveComponentId>& Hidden) override;
    bool DriverEyes()const{return bFirstView;}
    void ChangePerspective();
    virtual void SetupInputComponent() override;
    virtual bool InputKey(const FInputKeyEventArgs& Params) override;
    virtual void UpdateRotation(float DeltaTime) override;
    void PrepareForPanel();
    void MenuSave(){SaveGameState();}
    void MenuLoad(){LoadGameState();}
    bool SaveExists()const;
    FString SaveStamp()const;
    virtual void PlayerTick(float DeltaSeconds) override;
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    void SaveProfileOnExit();
    void OnLocalRegionChange();
    ANRCharacter* ReleaseForTravel();
    bool AtCarDoor()const{return Entry.IsValid();}
    bool SeatReadout(FNRSeatReadout& Info)const;
    ANRCharacter* GameplayCharacter() const;
    bool IsDrivingRoadVehicle() const {return InVehicle();}
    FString RoadDrivingStatus() const;
#if !UE_BUILD_SHIPPING
    bool AdoptVisitQAVehicle(APawn* NewCar);
    void ToggleVisitQASeat(){InteractVehicle();}
#endif
private:
    UPROPERTY() TObjectPtr<APawn> TestVehicle;
    UPROPERTY() TObjectPtr<ANRCharacter> Driver;
    UPROPERTY() TObjectPtr<USpringArmComponent> VehicleBoom;
    UPROPERTY() TObjectPtr<UCameraComponent> VehicleCamera;
    UPROPERTY() TObjectPtr<ANRTransportPawn> Craft;
    float CraftForward=0,CraftRight=0,CraftPitch=0,CraftYaw=0;
    void SpawnHelicopter(); void EquipBlaster(); void ReloadBlaster(); void ChangeOutfit(); void SaveGameState(); void LoadGameState(); void PollLoad(); bool bPendingLoad=false; double LoadDeadline=0; NRAction::Snapshot PendingLoad;
    TOptional<FNRShopLedger> PendingBag;
    TOptional<NRAction::Snapshot> LastSaveAnchor;
    int32 ProfileSlot=0,LastProfileSeconds=-1;
    bool bProfileSession=false,bExitSaveDone=false,bAutomaticSaveBlocked=false;
    double NextProfileSave=0.,NextProfileAnchor=0.,NextProfilePrefsRead=0.;
    bool CaptureSaveAnchor();
    bool WriteProfileCheckpoint(const TCHAR* Kind,bool AllowFallback);
    void TickProfileCheckpoint();
#if !UE_BUILD_SHIPPING
    void TickProfileSaveQA();
#endif
    void SpawnAircraft();void SpawnBoat();void SpawnCraft(bool Boat);bool InteractCraft();void CraftPitchInput(float V);void CraftYawInput(float V);void Equipment();void Waypoint();void ScenicView();void EquipHands();void EquipTorch();void UseEquipment();void Heal();void TimeTrial();void FacilityUse();
    bool InCraft() const;
    bool bReverse=false,bHandbrake=false,bFirstView=false;
    bool bCurrentBus=false;
    int32 SelectedCar=0;
    void NextCar();void OperateService();
    TSharedPtr<FNRDrivingView> DrivingView;
    TSharedPtr<FNRDriverEntry> Entry;
    TSharedPtr<NRPanel::FVehicleOverlay> ExternalPort;
    bool BeginDriverMove(ANRCharacter* C,APawn* Vehicle,bool Leaving);
    bool bBeforeDrive=false,bEntryEyes=true,bSeatWrap=false,bTrackedControls=false;
    void BoardView(APawn* V,const FVector& Eye,double Frame,float D,bool Bus);
    void ClearBoardView();
    void StepDriverMove(float Dt);
    bool DriverMoveView(FMinimalViewInfo& Out)const;
    void CancelDriverMove();
    void UpdatePerspective(float D);
    float PedalAxis=0.;
    bool SpawnOptionalChaos(ANRCharacter* Character,bool Bus);
    void VehiclePedals(float Value);
    void OpenSessionMenu();
    bool InVehicle() const;
    bool MapOpen() const;
    void SpawnTestVehicle();void SpawnBus();void SpawnRoadVehicle(bool Bus);void InteractVehicle();void ToggleReverse();void ToggleWipers();void SoundHorn();void HandbrakeOn();void HandbrakeOff();
    void Drive(float Value);void Steer(float Value);void VehicleMap();void VehicleMapWarp();void VehicleMapDetailWarp();void VehicleMapPress();void VehicleMapRelease();void VehicleMapZoomIn();void VehicleMapZoomOut();
};
