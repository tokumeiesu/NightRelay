#include "NRCharacter.h"
#include "NRCompanion.h"
#include "NRBreakage.h"
#include "NRWeather.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Animation/AnimSequence.h"
#include "NRSessionStore.h"
#include "NRGameMode.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "GameFramework/DamageType.h"
#include "CollisionQueryParams.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/DamageEvents.h"
#include "Engine/OverlapResult.h"
#include "Camera/CameraComponent.h"
#include "Components/InputComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Animation/AnimInstance.h"
#include "Misc/ConfigCacheIni.h"
#include "Components/CapsuleComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "UObject/ConstructorHelpers.h"
#include "ProceduralMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Sound/SoundWaveProcedural.h"
#include "EngineUtils.h"
#include "NRHardware.h"
#include "NRActionTracks.h"
#include "NRWeaponKit.inl"
#include "NRCombatMotion.inl"
#include "NRHitMotion.inl"
#include "NRHumanRig.inl"
#include "NRLineTravel.inl"
#include "NRFirearms.inl"
#include "NRCombatAction.inl"
#include "NRCombatEffects.inl"
#include "NRSwimmer.inl"

ANRCharacter::ANRCharacter(){
    PrimaryActorTick.bCanEverTick=true;
    bUseControllerRotationYaw=false;
    GetCharacterMovement()->bOrientRotationToMovement=true;
    GetCharacterMovement()->MaxWalkSpeed=450.f;
    GetCharacterMovement()->MaxAcceleration=1740.f;
    GetCharacterMovement()->BrakingDecelerationWalking=1810.f;
    GetCharacterMovement()->RotationRate=FRotator(0,665,0);
    GetCharacterMovement()->JumpZVelocity=506.f;
    GetCharacterMovement()->AirControl=.42f;
    Boom=CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraBoom"));
    Boom->SetupAttachment(RootComponent); Boom->TargetArmLength=380.f; Boom->SocketOffset=FVector(0,45,65); Boom->bUsePawnControlRotation=true;
    Camera=CreateDefaultSubobject<UCameraComponent>(TEXT("Camera")); Camera->SetupAttachment(Boom,USpringArmComponent::SocketName);
    Torch=CreateDefaultSubobject<USpotLightComponent>(TEXT("EquipmentTorch"));
    Torch->SetupAttachment(Camera);Torch->SetIntensity(3500.f);Torch->SetAttenuationRadius(1800.f);Torch->SetVisibility(false);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> GliderCube(TEXT("/Engine/BasicShapes/Cube.Cube"));
    GliderWing=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("GliderWing"));
    GliderWing->SetupAttachment(RootComponent);
    if(GliderCube.Object)GliderWing->SetStaticMesh(GliderCube.Object);
    GliderWing->SetRelativeLocation(FVector(0.f,0.f,108.f));
    GliderWing->SetRelativeScale3D(FVector(0.95f,2.95f,0.06f));
    GliderWing->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    GliderWing->SetCastShadow(false);
    GliderWing->SetVisibility(false);
    GetCapsuleComponent()->InitCapsuleSize(34.f,84.f);
    GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Visibility,ECR_Block);
    auto Surface=[this](const TCHAR* PartName){
        auto* M=CreateDefaultSubobject<UProceduralMeshComponent>(FName(PartName));
        M->SetupAttachment(RootComponent);M->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        M->SetCanEverAffectNavigation(false);M->SetGenerateOverlapEvents(false);
        return M;
    };
    Figure=Surface(TEXT("CharacterSurface"));Effects=Surface(TEXT("MuzzleTrace"));Wake=Surface(TEXT("SurfaceFoam"));
    HeldObject=Surface(TEXT("CarriedEquipment"));
    SlidePart=Surface(TEXT("ActionMechanism"));SlidePart->SetupAttachment(HeldObject);
    MagazinePart=Surface(TEXT("Feed"));MagazinePart->SetupAttachment(HeldObject);
    HeldObject->SetVisibility(false,true);
    ActionFX=Surface(TEXT("ActionDebris"));HotFX=Surface(TEXT("ActionTrails"));
    for(auto* FX:{ActionFX.Get(),HotFX.Get()}){FX->SetCastShadow(false);FX->SetVisibility(false);FX->SetAbsolute(true,true,true);}
    Cable=Surface(TEXT("TraversalLine"));Cable->SetCastShadow(false);
    Effects->SetCastShadow(false);Wake->SetCastShadow(false);
    Flash=CreateDefaultSubobject<UPointLightComponent>(TEXT("ShotLight"));Flash->SetupAttachment(RootComponent);
    Flash->SetCastShadows(false);Flash->SetAttenuationRadius(285.f);Flash->SetLightColor(FLinearColor(1,.52f,.21f));
    Flash->SetIntensity(2300.f);Flash->SetVisibility(false);
}
void ANRCharacter::BeginPlay(){
    Super::BeginPlay();
    GetMesh()->SetVisibility(false,true);
    GetMesh()->SetComponentTickEnabled(false);
    Figure->SetCastShadow(true);
    auto* Cloth=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/NightRelayGenerated/M_NRPortrait.M_NRPortrait"));
    if(!Cloth)Cloth=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/NightRelayGenerated/M_Surface.M_Surface"));
    auto* Finish=NRHardware::Finish();
    if(Finish)for(auto* Part:{HeldObject.Get(),SlidePart.Get(),MagazinePart.Get(),ActionFX.Get(),HotFX.Get()})Part->SetMaterial(0,Finish);
    if(auto* Arc=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/NightRelayGenerated/M_NRActionLight.M_NRActionLight"),nullptr,LOAD_NoWarn))
        HotFX->SetMaterial(0,Arc);
    if(Finish||Cloth)Apparel=HeldObject->CreateDynamicMaterialInstance(0,Finish?Finish:Cloth);
    auto* Lit=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/NightRelayGenerated/M_NREnamel.M_NREnamel"));
    if(Lit){Effects->SetMaterial(0,Lit);Wake->SetMaterial(0,Lit);Cable->SetMaterial(0,Lit);}
    ApplyOutfit(OutfitIndex);if(IsPlayerControlled())UpdateHuman(0);
}
void ANRCharacter::RandomizeNPCFromSeed(uint32 Seed,bool Police){
    FRandomStream Stream(int32(Seed&0x7fffffffu));
    FaceShape=FNRFaceShape::Citizen(Seed,Police,bCounterStaff);
    CharHeightPreset=Stream.RandRange(1,3);CharBuildPreset=Stream.RandRange(0,4);
    CharSkinPreset=Stream.RandRange(0,2);CharHairPreset=Stream.RandRange(0,2);
    CharClothPreset=Police?0:Stream.RandRange(0,4);
    PoseDelay=0;
}

void ANRCharacter::ApplyAppearance(int32 Face,int32 Outfit){
    ApplyAppearanceFull(Face,Outfit,CharHeightPreset,CharBuildPreset,CharSkinPreset,CharHairPreset,CharClothPreset);
}

void ANRCharacter::ApplyAppearanceFull(int32 Face,int32 Outfit,int32 HeightPreset,int32 BuildPreset,int32 SkinPreset,int32 HairPreset,int32 ClothPreset){
    static constexpr int32 Presets[]={0,17,29,41,52,67};
    PersonSeed=Presets[FMath::Clamp(Face,0,5)];
    CharHeightPreset=FMath::Clamp(HeightPreset,0,4);
    CharBuildPreset=FMath::Clamp(BuildPreset,0,4);
    CharSkinPreset=FMath::Clamp(SkinPreset,0,7);
    CharHairPreset=FMath::Clamp(HairPreset,0,9);
    CharClothPreset=FMath::Clamp(ClothPreset,0,11);
    FaceShape.Model=FMath::Clamp(Face,0,FNRFaceShape::Models-1);
    ApplyOutfit(Outfit);
}
void ANRCharacter::PossessedBy(AController* NewController){
    Super::PossessedBy(NewController);
    if(!Cast<APlayerController>(NewController))return;
    const auto File=NRSession::AppearanceFile(NRSession::ActiveSlot());
    const auto Profile=NRSession::ReadObject(*File,32768);
    if(Profile)ApplyAppearanceFull(
        NRSession::ReadChoice(Profile,TEXT("face"),FNRFaceShape::Models-1),
        NRSession::ReadChoice(Profile,TEXT("outfit"),3),
        Profile->HasField(TEXT("height"))?NRSession::ReadChoice(Profile,TEXT("height"),4):2,
        Profile->HasField(TEXT("build"))?NRSession::ReadChoice(Profile,TEXT("build"),4):2,
        Profile->HasField(TEXT("skin"))?NRSession::ReadChoice(Profile,TEXT("skin"),3):1,
        Profile->HasField(TEXT("hair"))?NRSession::ReadChoice(Profile,TEXT("hair"),4):0,
        Profile->HasField(TEXT("cloth"))?NRSession::ReadChoice(Profile,TEXT("cloth"),4):0);
    if(Profile)SetFace(NRSession::ReadFace(Profile));
}
void ANRCharacter::CycleOutfit(){ApplyOutfit((OutfitIndex+1)%4);}
void ANRCharacter::ApplyOutfit(int32 I){
    OutfitIndex=FMath::Clamp(I,0,3);Rig.Reset();PoseDelay=0;
}
NRAction::Snapshot ANRCharacter::Snapshot()const{NRAction::Snapshot S;S.health=Inventory.health;S.medkits=Inventory.medkits;S.slot=Inventory.equipped;S.heat=Wanted.heat;S.weapon=Gun;S.ammo=Mags[0].ammo;S.reserve=Mags[0].reserve;S.rifle=Mags[1].ammo;S.rifleStock=Mags[1].reserve;S.shells=Mags[2].ammo;S.shellStock=Mags[2].reserve;S.precision=Mags[3].ammo;S.precisionStock=Mags[3].reserve;S.combatXP=Action.XP;S.outfit=OutfitIndex;S.yaw=GetActorRotation().Yaw;return S;}
bool ANRCharacter::Restore(const NRAction::Snapshot& S){if(!S.valid())return false;Inventory.health=S.health;Inventory.medkits=S.medkits;Inventory.torch=false;Equip(S.slot);Wanted.heat=S.heat;Wanted.since=0;Gun=S.weapon;Mags[0]={S.ammo,S.reserve,0};Mags[1]={S.rifle,S.rifleStock,0};Mags[2]={S.shells,S.shellStock,0};Mags[3]={S.precision,S.precisionStock,0};ClearAction(true);Action.XP=S.combatXP;bTrigger=false;SwapDelay=Loading=Fall=AlertTime=Hurt=Recoil=0;ApplyOutfit(S.outfit);SetActorRotation(FRotator(0,S.yaw,0));return true;}

void ANRCharacter::UseMedkit(){Inventory.Heal();}
bool ANRCharacter::UseVirtualService(NRFacility::Wallet& Wallet,NRFacility::Role ServiceRole,double Now,double Distance){return !bNPCPreview&&!bTransitManaged&&GetCharacterMovement()&&Wallet.Trade(ServiceRole,Inventory,Now,Distance,GetCharacterMovement()->IsMovingOnGround());}
void ANRCharacter::SetupPlayerInputComponent(UInputComponent* Input){
    Super::SetupPlayerInputComponent(Input);
    Input->BindAction("ChangeShoulder",IE_Pressed,this,&ANRCharacter::ChangeShoulder);
    Input->BindAction("Grapple",IE_Pressed,this,&ANRCharacter::CastLine);
    Input->BindAction("Grapple",IE_Released,this,&ANRCharacter::DropLine);
    Input->BindAction("Reel",IE_Pressed,this,&ANRCharacter::WindOn).bConsumeInput=false;
    Input->BindAction("Reel",IE_Released,this,&ANRCharacter::WindOff).bConsumeInput=false;
    Input->BindAction("SelectCarbine",IE_Pressed,this,&ANRCharacter::Carbine);
    Input->BindAction("SelectShotgun",IE_Pressed,this,&ANRCharacter::Shotgun);
    Input->BindAction("SelectPrecision",IE_Pressed,this,&ANRCharacter::Precision);
    Input->BindAction("SelectSaber",IE_Pressed,this,&ANRCharacter::Saber);
    Input->BindAction("SelectBaton",IE_Pressed,this,&ANRCharacter::Baton);
    Input->BindAction("TakeCover",IE_Pressed,this,&ANRCharacter::ToggleCover);
    Input->BindAction("NextGun",IE_Pressed,this,&ANRCharacter::NextGun);
    Input->BindAction("FireGun",IE_Pressed,this,&ANRCharacter::PullTrigger);
    Input->BindAction("FireGun",IE_Released,this,&ANRCharacter::ReleaseTrigger);
    Input->BindAxis("MoveForward",this,&ANRCharacter::Forward); Input->BindAxis("MoveRight",this,&ANRCharacter::Right);
    Input->BindAxis("Turn",this,&ANRCharacter::WeaponTurn); Input->BindAxis("LookUp",this,&ANRCharacter::WeaponPitch);
    Input->BindAxis("TurnRate",this,&ANRCharacter::TurnRate); Input->BindAxis("LookRate",this,&ANRCharacter::LookRate);
    Input->BindAction("Jump",IE_Pressed,this,&ACharacter::Jump); Input->BindAction("Jump",IE_Released,this,&ACharacter::StopJumping);
    Input->BindAction("Sprint",IE_Pressed,this,&ANRCharacter::SprintOn); Input->BindAction("Sprint",IE_Released,this,&ANRCharacter::SprintOff);
    Input->BindAction("Aim",IE_Pressed,this,&ANRCharacter::AimOn); Input->BindAction("Aim",IE_Released,this,&ANRCharacter::AimOff);
    Input->BindAction("WorldMap",IE_Pressed,this,&ANRCharacter::ToggleMap);
    Input->BindAction("MapPointer",IE_Pressed,this,&ANRCharacter::TogglePointer);
    Input->BindAction("MapCenter",IE_Pressed,this,&ANRCharacter::SelectMapCenter);
    Input->BindAction("MapSelect",IE_Pressed,this,&ANRCharacter::MapPress);Input->BindAction("MapSelect",IE_Released,this,&ANRCharacter::MapRelease);
    Input->BindAction("MapWarp",IE_Pressed,this,&ANRCharacter::MapWarp);
    Input->BindAction("MapDetailWarp",IE_Pressed,this,&ANRCharacter::MapDetailWarp);
    Input->BindAxis("MapNorth",this,&ANRCharacter::MapNorth);Input->BindAxis("MapEast",this,&ANRCharacter::MapEast);
    Input->BindAction("MapZoomIn",IE_Pressed,this,&ANRCharacter::MapZoomIn);Input->BindAction("MapZoomOut",IE_Pressed,this,&ANRCharacter::MapZoomOut);Input->BindAxis("MapZoomRate",this,&ANRCharacter::MapZoomRate);
}
void ANRCharacter::Forward(float V){
    if(!Controller||Inventory.health<=0||bTransitManaged||MenuActive()||Action.Slash.Active()||Action.Follow.Active())return;
    if(InCover()){if(V<-.30f)Action.Cover.Stuck=false;else return;}
    AddMovementInput(FRotator(0,Controller->GetControlRotation().Yaw,0).Vector(),V);
}
void ANRCharacter::Right(float V){
    if(!Controller||Inventory.health<=0||bTransitManaged||MenuActive()||Action.Slash.Active()||Action.Follow.Active())return;
    const FVector RightSide=InCover()?FVector::CrossProduct(Action.Cover.Normal,FVector::UpVector):
        FRotationMatrix(FRotator(0,Controller->GetControlRotation().Yaw,0)).GetUnitAxis(EAxis::Y);
    if(InCover()&&FMath::Abs(V)>.15f)Action.Cover.Sign=V>0?1.:-1.;
    AddMovementInput(RightSide,V);
}
void ANRCharacter::TurnRate(float V){WeaponTurn(V*120.f*GetWorld()->GetDeltaSeconds());}
void ANRCharacter::LookRate(float V){WeaponPitch(V*100.f*GetWorld()->GetDeltaSeconds());}
void ANRCharacter::SprintOn(){
    if(Action.Follow.Camera()){InterruptSequence();return;}
    if(Stamina>5&&!MenuActive()&&!Action.Slash.Active()){AimOff();Action.Cover.Stuck=false;bSprinting=true;}
}
void ANRCharacter::SprintOff(){bSprinting=false;}
void ANRCharacter::AimOn(){if(!MenuActive()&&!bSwimming&&!bTransitManaged){bAiming=Action.bAimHeld=true;Action.Hold=0.;bSprinting=false;}}
void ANRCharacter::AimOff(){bAiming=Action.bAimHeld=false;Action.Hold=0.;}
namespace {ANRHUD* MapHud(AController* C){auto* PC=Cast<APlayerController>(C);return PC?Cast<ANRHUD>(PC->GetHUD()):nullptr;}}
void ANRCharacter::ToggleMap(){if(auto* H=MapHud(Controller))H->ToggleMap();}
void ANRCharacter::TogglePointer(){if(auto* H=MapHud(Controller))H->TogglePointer();}
void ANRCharacter::SelectMapCenter(){if(auto* H=MapHud(Controller))H->SelectMapCenter();}
void ANRCharacter::MapClick(){if(auto* H=MapHud(Controller))H->MapClick();}
void ANRCharacter::MapWarp(){if(auto* H=MapHud(Controller))H->MapWarp(false);}
void ANRCharacter::MapDetailWarp(){if(auto* H=MapHud(Controller))H->MapWarp(true);}
void ANRCharacter::MapNorth(float V){if(auto* H=MapHud(Controller))H->RotateMap(V*60.*GetWorld()->GetDeltaSeconds(),0);}
void ANRCharacter::MapEast(float V){if(auto* H=MapHud(Controller))H->RotateMap(0,V*90.*GetWorld()->GetDeltaSeconds());}
void ANRCharacter::SetPolicePreview(){
    SetNPCPreview();bPolicePreview=true;Gun=0;Mags[0].reserve=180;
    RandomizeNPCFromSeed(uint32(PersonSeed),true);
    ApplyOutfit(0);Equip(2);
}
void ANRCharacter::SetNPCPreview(){
    bNPCPreview=true;PersonSeed=int32(GetTypeHash(GetActorLocation())%32000u)+1;
    RandomizeNPCFromSeed(uint32(PersonSeed),false);
    ApplyOutfit(PersonSeed%4);HumanPhase=.17f*(PersonSeed%31);
    GetCharacterMovement()->bRunPhysicsWithNoController=true;GetCharacterMovement()->MaxWalkSpeed=120.f;Camera->Deactivate();
}
void ANRCharacter::WorkCounter(FLinearColor Colour,uint32 Seed){
    bCounterStaff=true;Apron=Colour;
    SetNPCPreview();PersonSeed=1+int32(Seed%31000u);RandomizeNPCFromSeed(Seed,false);ApplyOutfit(3);
    GetCharacterMovement()->DisableMovement();
    GetCharacterMovement()->SetComponentTickEnabled(false);
    GetCapsuleComponent()->SetCapsuleRadius(26.f);
    SetActorTickInterval(.033f);
    Rig.Reset();PoseDelay=0.;UpdateHuman(0.);
}
void ANRCharacter::ReachHandle(const FVector& WorldHandle,const FVector& PalmNormal,float Weight,float Latch,int32 Hand){
    if(Weight<=0.f){ReleaseHandle();return;}
    ContactPoint=WorldHandle;
    ContactNormal=PalmNormal.GetSafeNormal();
    if(Hand>=0)ContactSide=Hand&1;
    else if(ContactWeight<.02f)ContactSide=GetActorTransform().InverseTransformPosition(WorldHandle).Y>=0.?1:0;
    ContactWeight=FMath::Clamp(Weight,0.f,1.f);FingerGrip=FMath::Clamp(Latch,0.f,1.f)*ContactWeight;
    ContactTTL=.12f;PoseDelay=0.f;
    bAiming=bTrigger=false;
}
void ANRCharacter::SetRidePose(float Seated,bool Driver,const FVector& Velocity,float Duck,float Steering){
    SeatBlend=FMath::Clamp(Seated,0.f,1.f);DrivingSeat=Driver;
    EntryDuck=FMath::Clamp(Duck,0.f,1.f);SteeringTurn=FMath::Clamp(Steering,-1.f,1.f);
    StepVelocity=Velocity;FootBlend[0]=FootBlend[1]=0.;
    if(!bNPCPreview)PoseDelay=0.f;
}
void ANRCharacter::Tick(float D){
    Super::Tick(D);
    if(RideLens.Ready&&bTransitManaged&&!DrivingSeat)
        if(const auto* Carriage=GetAttachParentActor())RideLens.Travel(Carriage->GetActorTransform(),D);
    if(RideLens.Ready&&bTransitManaged&&!DrivingSeat&&IsPlayerControlled()&&Controller){
        // Follow the relative turn of the passenger (and the moving car).
        // Retain any free look the player added between updates.
        const double Heading=GetActorRotation().Yaw;
        auto Aim=GetControlRotation();
        if(RideLens.Aligned)Aim.Yaw+=FRotator::NormalizeAxis(Heading-RideLens.PrevYaw);
        if(RideLens.Moving&&RideLens.Clock<.42){
            Aim.Yaw=FMath::FixedTurn(Aim.Yaw,Heading,double(D)*290.);
            Aim.Pitch=FMath::FInterpTo(FRotator::NormalizeAxis(Aim.Pitch),0.,D,6.);
        }
        Aim.Roll=0.;
        if(!MenuActive())Controller->SetControlRotation(Aim);
        RideLens.PrevYaw=Heading;RideLens.Aligned=true;
    }
    if(ContactWeight>0.f&&(ContactTTL-=D)<=0.f){
        ContactWeight=FMath::Max(0.f,ContactWeight-D*5.6f);
        FingerGrip=FMath::Min(FingerGrip,ContactWeight);
    }
    if(!bCounterStaff)UpdateWater(D);
    else{
        ReceiptTime=FMath::Max(0.f,ReceiptTime-D);
        const auto* PC=GetWorld()->GetFirstPlayerController();
        const APawn* Guest=PC?static_cast<APawn*>(PC->GetPawn()):nullptr;
        const FVector Delta=Guest?GetActorTransform().InverseTransformPosition(Guest->GetActorLocation()):FVector::ZeroVector;
        const bool Near=Guest&&Delta.X>0.&&Delta.SizeSquared()<FMath::Square(630.);
        const float Turn=Near?FMath::Clamp(float(Delta.Rotation().Yaw),-49.f,49.f):0.f;
        GuestYaw=FMath::FInterpTo(GuestYaw,Turn,D,3.8f);
        SetActorTickInterval(Near?.033f:.12f);
    }
    if(!bNPCPreview)UpdateLine(D);
    TickCombat(D);UpdateHuman(D);DrawActionFX(D);
    Conversation=FMath::Max(0.f,Conversation-D);Delighted=FMath::Max(0.f,Delighted-D);
    if(bHoldingLine)DrawLineCable();
    const float Rain=NRWeather::Exposure(GetWorld(),GetActorLocation());
    WetCloth=FMath::Clamp(WetCloth+D*(bSwimming?2.f:(SeatBlend>.75f?0.f:Rain)*.23f-.024f),0.f,1.f);
    if(Apparel&&WetCloth!=LastWetCloth&&(FMath::Abs(WetCloth-LastWetCloth)>.016f||WetCloth==0.f||WetCloth==1.f)){
        Apparel->SetScalarParameterValue(TEXT("WetCloth"),WetCloth);LastWetCloth=WetCloth;
    }
    if(bNPCPreview)return;
    Wanted.Tick(D);
    if(bHoldingLine)Stamina=FMath::Max(0.f,Stamina-D*(bReeling?15.f:5.f));
    else if(bGliding)Stamina=FMath::Max(0.f,Stamina-4.5f*D);
    else if(bSprinting&&GetVelocity().SizeSquared2D()>100.f) Stamina=FMath::Max(0.f,Stamina-(bSwimming?12.f:18.f)*D);
    else if(!Action.Slash.Active()&&Action.Slash.Guard<.2)Stamina=FMath::Min(100.f,Stamina+12.f*D);
    if(Stamina<=0.f){bSprinting=false;if(bGliding)StopGlider();}
    GliderBoostCd=FMath::Max(0.f,GliderBoostCd-D);
    if(bGliding){
        if(GetCharacterMovement()->IsMovingOnGround()||bSwimming||bHoldingLine||bTransitManaged){
            StopGlider();
        }else{
            auto* Move=GetCharacterMovement();
            Move->AirControl=0.95f;
            FVector Vel=Move->Velocity;
            const FRotator AimYaw(0.f,GetControlRotation().Yaw,0.f);
            const FVector Fwd=AimYaw.Vector();
            const FVector Horz=Fwd*880.f;
            Vel.X=FMath::FInterpTo(Vel.X,Horz.X,D,4.5f);
            Vel.Y=FMath::FInterpTo(Vel.Y,Horz.Y,D,4.5f);
            Vel.Z=FMath::Max(Vel.Z,-145.f);
            Move->Velocity=Vel;
            SetActorRotation(FMath::RInterpTo(GetActorRotation(),AimYaw,D,6.0f));
        }
    }
    GetCharacterMovement()->MaxWalkSpeed=Action.Slash.Active()?0.f:InCover()?136.f:Action.Optic>.15?92.f:bAiming?218.f:bSprinting?700.f:450.f;
    const bool Eye=InFirstPerson();
    const double Speed=GetVelocity().Size2D();
    const bool Grounded=GetCharacterMovement()->IsMovingOnGround();
    if(Grounded&&LastVz<-330.f)GroundDip=float(FMath::Clamp(-LastVz*.005,1.,8.));
    LastVz=float(GetVelocity().Z);GroundDip=FMath::FInterpTo(GroundDip,0.f,D,9.f);
    StepBob=FMath::FInterpTo(StepBob,Grounded&&!bAiming?float(FMath::Clamp(Speed/500.,0.,1.)):0.f,D,10.f);
    const float Travel=float(FMath::Clamp((Speed-690.)/1600.,0.,1.));
    const auto* ActiveMode=GetWorld()->GetAuthGameMode<ANRGameMode>();
    const bool Indoors=ActiveMode&&(ActiveMode->InsideBuilding()||ActiveMode->InShop()||ActiveMode->AtHome());
    Boom->TargetArmLength=FMath::FInterpTo(Boom->TargetArmLength,bTransitManaged&&!DrivingSeat?float(240.-SeatBlend*164.):Indoors?(bAiming?88.f:135.f):bSwimming?310.f:bGliding?435.f:bHoldingLine?462.f:bAiming&&!IsMelee()?151.f:380.f,D,10.f);
    Boom->SocketOffset=FMath::VInterpTo(Boom->SocketOffset,bTransitManaged&&!DrivingSeat?FVector(0,18.*Shoulder,55.-42.*SeatBlend):Indoors?FVector(0,30*Shoulder,53-GroundDip):bSwimming?FVector(0,22,75+WaterOffset):bAiming?FVector(0,55*Shoulder,60):FVector(0,41*Shoulder,65-GroundDip),D,9.f);
    const float DesiredFov=bAiming&&Armed()&&!IsMelee()?(Eye?61.f:64.f):(Eye?88.f:86.f)+Travel*10.f+(bSprinting?3.f:0.f);
    Camera->SetFieldOfView(FMath::FInterpTo(Camera->FieldOfView,DesiredFov,D,11.f));
    if(Torch->IsVisible()){
        Torch->SetWorldLocation(GetActorLocation()+GetActorQuat().RotateVector(HeadViewOffset())+GetControlRotation().Vector()*17.);
        Torch->SetWorldRotation(GetControlRotation());
    }
}

void ANRCharacter::ToggleGlider(){
    if(bGliding){
        // If a flying companion is summoned, Space triggers an updraft boost before folding!
        if(NRCompanion::Enabled()&&NRCompanion::Get().bSummoned&&GliderBoostCd<=0.f){
            if(const auto* Pal=NRCompanion::SummonedCompanion();Pal&&Pal->RideType==TEXT("fly")){
                GetCharacterMovement()->Velocity.Z=410.f;
                GliderBoostCd=5.0f;
                NREconomy::Get().Toast(FString::Printf(TEXT("%s の上昇気流ブースト！"),*Pal->Name),FPlatformTime::Seconds(),2.0);
                return;
            }
        }
        StopGlider();
        return;
    }
    if(GetCharacterMovement()->IsMovingOnGround()||bSwimming||bHoldingLine||bTransitManaged||Stamina<=5.f)return;
    bGliding=true;
    if(GliderWing)GliderWing->SetVisibility(true);
    GetCharacterMovement()->GravityScale=0.28f;
    GetCharacterMovement()->AirControl=0.95f;
}
void ANRCharacter::StopGlider(){
    if(!bGliding)return;
    bGliding=false;
    if(GliderWing)GliderWing->SetVisibility(false);
    GetCharacterMovement()->GravityScale=1.0f;
    GetCharacterMovement()->AirControl=0.42f;
}

void ANRCharacter::MapZoomIn(){if(MenuActive()){if(auto* H=MapHud(Controller))H->ZoomMap(1.);}else if(Armed())ZoomWeapon(1);}
void ANRCharacter::MapZoomOut(){if(MenuActive()){if(auto* H=MapHud(Controller))H->ZoomMap(-1.);}else if(Armed())ZoomWeapon(-1);}
void ANRCharacter::MapZoomRate(float V){if(auto* H=MapHud(Controller))H->ZoomMap(V*3.*GetWorld()->GetDeltaSeconds());}

void ANRCharacter::MapPress(){if(MenuActive()){if(auto* H=MapHud(Controller))H->MapPress();}else PullTrigger();}
void ANRCharacter::MapRelease(){ReleaseTrigger();if(auto* H=MapHud(Controller))H->MapRelease();}

bool ANRCharacter::BuySupply(NRFacility::Wallet& Wallet,int32 Kind,int32 Price){
    if(bNPCPreview||bTransitManaged||Inventory.health<=0||Price<1||Price>100||Wallet.credits<Price||
       !GetCharacterMovement()||!GetCharacterMovement()->IsMovingOnGround())return false;
    if(Kind==0&&Drinks<9)++Drinks;
    else if(Kind==1&&Meals<9)++Meals;
    else if(Kind==2&&Inventory.medkits<5)++Inventory.medkits;
    else return false;
    Wallet.credits-=Price;return true;
}
int32 ANRCharacter::UseSupply(int32 Only){
    if(bNPCPreview||bTransitManaged||Inventory.health<=0.)return 0;
    if(Only!=2&&Meals>0&&Inventory.health<100.){
        --Meals;Inventory.health=FMath::Min(100.,Inventory.health+25.);return 1;
    }
    if(Only!=1&&Drinks>0&&Stamina<100.f){
        --Drinks;Stamina=FMath::Min(100.f,Stamina+55.f);return 2;
    }
    return 0;
}
