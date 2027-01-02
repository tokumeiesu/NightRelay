#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "NRGameplayState.h"
#include "NRActionMath.h"
#include "NRCombat.h"
#include "NRFacilityPolicy.h"
#include "NRAvatar.h"
#include "NRPassengerMotion.h"
#include "NRCharacter.generated.h"
struct FNRHumanRig;
class UProceduralMeshComponent;
class UPointLightComponent;
class UMaterialInstanceDynamic;
class USpringArmComponent;
class UCameraComponent;
class UStaticMeshComponent;
class USpotLightComponent; class USkeletalMesh; class USkeletalMeshComponent; class UMaterialInterface; class UAnimSequence;
UCLASS()
class NIGHTRELAY_API ANRCharacter : public ACharacter {
    GENERATED_BODY()
public:
    ANRCharacter();
    virtual void SetupPlayerInputComponent(UInputComponent* Input) override;
    virtual void Tick(float DeltaSeconds) override;
    virtual void BeginPlay() override;
    virtual float TakeDamage(float DamageAmount,struct FDamageEvent const& DamageEvent,AController* EventInstigator,AActor* DamageCauser) override;
    virtual void CalcCamera(float DeltaTime,FMinimalViewInfo& OutResult) override;
    bool InFirstPerson()const{return bFirstView&&!bNPCPreview&&(!bTransitManaged||(!DrivingSeat&&(RideLens.Ready||SeatBlend>.99f)))&&Inventory.health>0.;}
    // Points are world-space, including motion of the handle since the last frame.
    void ReachHandle(const FVector& WorldHandle,const FVector& PalmNormal,float Weight,float Latch,int32 Hand=-1);
    bool HandlingDoor()const{return ContactWeight>.005f;}
    void SetRidePose(float Seated,bool Driver,const FVector& Velocity=FVector::ZeroVector,float Duck=0.f,float Steering=0.f);
    FNRPassengerMotion& PassengerMotion(){return RideLens;}
    void PlantFoot(int32 Index,FVector Ankle,double Influence){
        Feet[Index&1]=Ankle;FootBlend[Index&1]=FMath::Clamp(Influence,0.,1.);
        PoseDelay=0.f;
    }
    void ReleaseHandle(){ContactWeight=FingerGrip=0.f;ContactTTL=0.f;PoseDelay=0.f;}
    void CabinArms(bool Active){
        if(bCabinArms!=Active){bCabinArms=Active;PoseDelay=0.f;}
        if(!Active)for(auto& Hand:CabinHand)Hand.Weight=0.;
    }
    void PalmTarget(int32 Index,const FVector& Point,const FVector& Direction,double Weight,double Curl){
        auto& Hand=CabinHand[Index&1];Hand.Point=Point;Hand.Dir=Direction.GetSafeNormal();
        Hand.Weight=FMath::Clamp(Weight,0.,1.);Hand.Curl=FMath::Clamp(Curl,0.,1.);PoseDelay=0.f;
    }
    bool HasCabinArms()const{return bCabinArms&&DrivingSeat&&!IsHidden();}
    bool InSeat()const{return SeatBlend>.98f;}
    void SetFirstView(bool Active);
    void ChangeShoulder(){if(!MenuActive())Shoulder=-Shoulder;}
    bool Swinging()const{return bHoldingLine;}
    bool IsGliding()const{return bGliding;}
    void ToggleGlider();
    void StopGlider();
    void ReleaseControls(){bTrigger=false;bAiming=false;Action.bAimHeld=false;Action.bPendingPress=false;Action.Slash.Queued=0.;Action.Slash.bHeldChain=false;bSprinting=false;bReeling=false;StopJumping();}
    bool HasLineTarget()const{return bHasTarget;}
    const FVector& LinePoint()const{return Anchor;}
    void DropLine();
    void ResetTravelPose(){
        DropLine();ReleaseControls();ClearAction(true);ReleaseHandle();SetTransitManaged(false);
        bSwimming=false;SwimWeight=WaterOffset=WaterDelay=GripPose=0.f;
        bHasSafeGround=false;SafeGround=FVector::ZeroVector;
        RecoveryDelay=LastVz=GroundDip=StepBob=0.f;
    }
    void WorkCounter(FLinearColor Colour,uint32 Seed);
    void AcknowledgeSale(){if(bCounterStaff){ReceiptTime=1.65f;ReactToDeal();}}
    void SetNPCPreview(); void SetPolicePreview(); bool IsPolicePreview() const{return bPolicePreview;}
    const NRGameplay::Inventory& Gear() const{return Inventory;}
    void ApplyAppearance(int32 Face,int32 Outfit);
    void ApplyAppearanceFull(int32 Face,int32 Outfit,int32 HeightPreset,int32 BuildPreset,int32 SkinPreset,int32 HairPreset,int32 ClothPreset);
    void SetFace(const FNRFaceShape& Shape){FaceShape=Shape;PoseDelay=0.f;}
    const FNRFaceShape& GetFace()const{return FaceShape;}
    bool HasUserCharacterModel()const{return Body.Bound.IsValid();}
    void SpeakFor(float Duration){
        if(Conversation<=0.f&&Duration>.15f)NRGnm::VoiceSample(this,FMath::RoundToInt(FaceShape.Genome.X[FNRGenome::Voice]),false);
        Conversation=FMath::Max(Conversation,Duration);
    }
    void ReactToDeal(){Delighted=1.8f;SpeakFor(.8f);}
    virtual void PossessedBy(AController* NewController) override;
    void Equip(int32 Slot); void SwitchGear(int32 Slot,int32 Which); void ReloadGear(); void CycleOutfit(); void ApplyOutfit(int32 Index); int32 Outfit() const{return OutfitIndex;} const NRAction::Combat& CombatState() const{return Mags[Gun];} NRAction::Snapshot Snapshot() const; bool Restore(const NRAction::Snapshot& S); void UseGear(); void UseMedkit();
    int32 DrinkCount()const{return Drinks;}
    int32 MealCount()const{return Meals;}
    void RestoreFood(int32 DrinkCountIn,int32 MealCountIn){Drinks=FMath::Clamp(DrinkCountIn,0,9);Meals=FMath::Clamp(MealCountIn,0,9);}
    bool BuySupply(NRFacility::Wallet& Wallet,int32 Kind,int32 Price);
    int32 UseSupply(int32 Only=0);
    int32 ActiveGun()const{return Gun;}
    const NRAction::Combat& MagazineAt(int32 Index)const{return Mags[FMath::Clamp(Index,0,int32(NRAction::WeaponCount)-1)];}
    void GearWeapon(int32 Which){
        if(Which>=0&&Which<NRAction::WeaponCount&&!bTransitManaged&&!bSwimming&&Inventory.health>0.){
            if(Gun==Which&&Inventory.equipped==2)return;
            SwitchGear(2,Which);
        }
    }
    bool UseVirtualService(NRFacility::Wallet& Wallet,NRFacility::Role ServiceRole,double Now,double Distance);
    const NRGameplay::Wanted& Heat() const{return Wanted;}
    void ReportIncident(double Points){Wanted.Incident(Points);} void ObservePolice(){Wanted.since=0;} void ResolveArrest(){Wanted=NRGameplay::Wanted{};}
    bool IsTransitManaged() const{return bTransitManaged;}
    void SetTransitManaged(bool Active){
        bTransitManaged=Active;
        if(Active){ReleaseControls();ClearAction(true);}
        else {RideLens=FNRPassengerMotion{};CabinArms(false);SetRidePose(0.f,false);ReleaseHandle();}
    }
    void SelectGun(int32 Type);
    void NextGun();
    void CycleLoadout(){if(!bTransitManaged&&!bSwimming&&Inventory.health>0){GearWeapon((Gun+1)%NRAction::WeaponCount);}}
    const TCHAR* GunName()const{return NRCombat::Name(Gun);}
    bool IsArmed()const{return Armed();}
    bool IsMelee()const{return Armed()&&NRAction::Blade(Gun);}
    bool InCover()const{return Action.Cover.Stuck;}
    const NRCombat::FState& ActionState()const{return Action;}
    float LoadProgress()const{return Loading>0?float(FMath::Clamp(1.-Loading/FMath::Max(.01,NRCombat::LoadSeconds(Gun,ShellCount)),0.,1.)):0.f;}
    void ToggleCover();
    void InterruptSequence();
    void StopForPanel();
    float ReloadTime()const{return Loading;}
    float SpreadPixels()const;
    float HitTime()const{return Confirm;}
    float HurtTime()const{return Hurt;}
    bool InWater()const{return bSwimming;}
    bool IsThreat()const{return AlertTime>0.f;}
    void Engage(ANRCharacter* Other,bool Visible);
    void Alarm(const FVector& Origin);
    bool RecoverMagazine(ANRCharacter* Player);
    bool FleeDirection(FVector& Dir)const;
    bool IsShoulderView() const {return bAiming;}
    void RestAtHome(){if(Inventory.health>0){Inventory.health=100;Stamina=100;}}
    float GetStamina() const { return Stamina; }
private:
    UPROPERTY() TObjectPtr<USpringArmComponent> Boom;
    UPROPERTY() TObjectPtr<UCameraComponent> Camera;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> Figure;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> Effects;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> Wake;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> Cable;
    TWeakObjectPtr<UPrimitiveComponent> AnchorSurface;
    FVector Anchor=FVector::ZeroVector,LocalAnchor=FVector::ZeroVector;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> GliderWing;
    bool bFirstView=false,bHoldingLine=false,bHasTarget=false,bReeling=false,bGliding=false;
    float GliderBoostCd=0.f;
    double Shoulder=1.,Cord=0.,HangTime=0.,SeekDelay=0.;
    FVector ContactPoint=FVector::ZeroVector,ContactNormal=FVector::ForwardVector,StepVelocity=FVector::ZeroVector;
    float SeatBlend=0,EntryDuck=0,SteeringTurn=0,ContactWeight=0,FingerGrip=0,ContactTTL=0;
    int32 ContactSide=1;
    FVector Feet[2]={FVector::ZeroVector,FVector::ZeroVector};
    double FootBlend[2]{};
    struct FPalmTarget {
        FVector Point=FVector::ZeroVector,Dir=FVector::ForwardVector;
        double Weight=0.,Curl=0.;
    };
    FPalmTarget CabinHand[2];
    FNRPassengerMotion RideLens;
    bool PassengerCamera(FMinimalViewInfo& Out);
    bool DrivingSeat=false,bCabinArms=false;
    float StepBob=0,GripPose=0,GroundDip=0,LastVz=0;
    void CastLine();
    void WindOn(){bReeling=true;}
    void WindOff(){bReeling=false;}
    void UpdateLine(float D);
    void DrawLineCable();
    bool FindAnchor(FVector& Spot,UPrimitiveComponent*& Surface)const;
    FVector HeadViewOffset()const;
    UPROPERTY() TObjectPtr<UPointLightComponent> Flash;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> Apparel;
    float WetCloth=0,LastWetCloth=0;
    UPROPERTY() TObjectPtr<USpotLightComponent> Torch;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> HeldObject;
    FNRFaceShape FaceShape;
    FNRBodyInstance Body;
    float Conversation=0.f,Delighted=0.f;
    int32 CharHeightPreset=2,CharBuildPreset=2,CharSkinPreset=1,CharHairPreset=0,CharClothPreset=0;
    void RandomizeNPCFromSeed(uint32 Seed,bool Police);
    TSharedPtr<FNRHumanRig> Rig;
    int32 OutfitIndex=0,Gun=0,PersonSeed=0;
    float HumanPhase=0,PoseClock=0,PoseDelay=0,Raise=0,Recoil=0,Stagger=0,Fall=0;
    NRAction::Combat Mags[NRAction::WeaponCount]={{12,48,0.},{30,120,0.},{6,30,0.},{5,25,0.},{0,0,0.},{0,0,0.}};
    NRCombat::FState Action;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> SlidePart;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> MagazinePart;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> ActionFX;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> HotFX;
    struct FShotQuery;
    void ClearAction(bool Hard);
    void UpdateAction(float D);
    void UpdateCover(float D);
    void UpdateAim(float D);
    void StartAttack();
    void StepAttack(float D); void UpdateDuel();
    void StepGroundWave(double Age);
    void BladeTest(FVector A,FVector B,int32 Strike);
    void ResolveContact(ANRCharacter* Other,const FHitResult& Hit,FVector Dir,float Power,double Factor);
    void HitFeedback(const FHitResult& Hit,FVector Dir,int32 Kind);
    void FollowShot(float D);
    bool TrackCamera(float D,FMinimalViewInfo& Out);
    void ActionAudio(int32 EventType);
    void DrawActionFX(float D);
    void ZoomWeapon(int32 Dir);
    void WeaponTurn(float Value);
    void WeaponPitch(float Value);
    void Precision(){SelectGun(NRAction::Marksman);}
    void Saber(){SelectGun(NRAction::Saber);}
    void Baton(){SelectGun(NRAction::Baton);}
    int32 ShellCount=0,Inserted=0;
    float Loading=0,SwapDelay=0,FlashTime=0,Confirm=0,Hurt=0,AlertTime=0,Fear=0;
    float BurstGap=0,Response=0,DownTime=0,RecoveryDelay=0;
    FVector SafeGround=FVector::ZeroVector;
    bool bHasSafeGround=false,bRecovered=false;
    int32 BurstCount=0;
    bool bTrigger=false,bSwimming=false,bInRange=false;
    float SwimWeight=0,Stroke=0,SwimClock=0,WaterOffset=0,WaterDelay=0;
    FVector Danger=FVector::ZeroVector,TargetPoint=FVector::ZeroVector;
    TWeakObjectPtr<ANRCharacter> Opponent;
    void UpdateHuman(float D);
    void UpdateWater(float D);
    void WaterTrail(double Z,float Speed);
    bool Armed()const;
    bool CanShoot()const;
    bool MenuActive()const;
    void PullTrigger();
    void ReleaseTrigger(){bTrigger=false;Action.Slash.bHeldChain=false;}
    void Carbine(){SelectGun(1);}
    void Shotgun(){SelectGun(2);}
    void FireShot();
    void TickCombat(float D);
    void CycleWeapon(float D);
    void ShotFX(const FVector& Start,const FVector& End,const FVector& Direction,bool Impact);
    void GunSound(bool Reload);
    NRGameplay::Inventory Inventory; NRGameplay::Wanted Wanted;
    int32 Drinks=0,Meals=0;
    float Stamina=100.f;
    bool bNPCPreview=false,bTransitManaged=false,bPolicePreview=false;
    bool bCounterStaff=false;
    float ReceiptTime=0.,GuestYaw=0.;
    FLinearColor Apron=FLinearColor::White;
    bool bSprinting=false, bAiming=false;
    void Forward(float V); void Right(float V); void TurnRate(float V); void LookRate(float V);
    void ToggleMap(); void TogglePointer(); void SelectMapCenter(); void MapClick(); void MapPress(); void MapRelease(); void MapWarp(); void MapDetailWarp(); void MapNorth(float V); void MapEast(float V); void MapZoomIn(); void MapZoomOut(); void MapZoomRate(float V);
    void SprintOn(); void SprintOff(); void AimOn(); void AimOff();
};
