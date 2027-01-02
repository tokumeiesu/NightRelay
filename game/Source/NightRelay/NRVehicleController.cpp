#include "NRVehicleController.h"
#include "NREconomy.h"
#include "NRGameplayUI.h"
#include "NRStoryMod.h"
#include "NRStoryUI.h"
#include "NRCompanion.h"
#include "NRCompanionUI.h"
#include "NRCompanionWorld.h"
#include "NRVehicleImpact.h"
#include "NRMovingPanel.h"
#include "NRAudio.h"
#include "NRSessionStore.h"
#include "NRCharacter.h"
#include "NRTransportPawn.h"
#include "NRPlayerRoadPawn.h"
#include "NRGameMode.h"
#include "Misc/FileHelper.h"
#include "Misc/CoreDelegates.h"
#if PLATFORM_WINDOWS
#include "Windows/WindowsHWrapper.h"
#else
#include <cstdio>
#endif
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "HAL/PlatformMisc.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Components/InputComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerInput.h"
#include "GameFramework/SpringArmComponent.h"
#include "Camera/CameraComponent.h"
#include "Engine/World.h"
#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "Misc/ConfigCacheIni.h"
#include "UObject/SoftObjectPath.h"
#if NR_WITH_CHAOS
#include "WheeledVehiclePawn.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#endif
namespace {ANRHUD* HUDOf(APlayerController* P){return Cast<ANRHUD>(P->GetHUD());}}
bool ANRVehicleController::InVehicle() const{return IsValid(TestVehicle)&&GetPawn()==TestVehicle.Get();}
bool ANRVehicleController::MapOpen() const{auto* H=Cast<ANRHUD>(GetHUD());return H&&(H->IsMapOpen()||H->IsEquipmentOpen()||H->IsMenuOpen());}
void ANRVehicleController::SetupInputComponent(){
    Super::SetupInputComponent();if(!InputComponent)return;
    InputComponent->BindAction("ChangePerspective",IE_Pressed,this,&ANRVehicleController::ChangePerspective);
    InputComponent->BindAction("HelicopterSpawn",IE_Pressed,this,&ANRVehicleController::SpawnHelicopter);
    InputComponent->BindAction("EquipBlaster",IE_Pressed,this,&ANRVehicleController::EquipBlaster);
    InputComponent->BindAction("ReloadBlaster",IE_Pressed,this,&ANRVehicleController::ReloadBlaster);
    InputComponent->BindAction("ChangeOutfit",IE_Pressed,this,&ANRVehicleController::ChangeOutfit);
    InputComponent->BindAction("SaveGameState",IE_Pressed,this,&ANRVehicleController::SaveGameState);
    InputComponent->BindAction("LoadGameState",IE_Pressed,this,&ANRVehicleController::LoadGameState);
    InputComponent->BindAction("AircraftSpawn",IE_Pressed,this,&ANRVehicleController::SpawnAircraft);
    InputComponent->BindAction("BoatSpawn",IE_Pressed,this,&ANRVehicleController::SpawnBoat);
    InputComponent->BindAction("Equipment",IE_Pressed,this,&ANRVehicleController::Equipment);
    InputComponent->BindAction("Waypoint",IE_Pressed,this,&ANRVehicleController::Waypoint);
    InputComponent->BindAction("ScenicView",IE_Pressed,this,&ANRVehicleController::ScenicView);
    InputComponent->BindAction("EquipHands",IE_Pressed,this,&ANRVehicleController::EquipHands);
    InputComponent->BindAction("EquipTorch",IE_Pressed,this,&ANRVehicleController::EquipTorch);
    InputComponent->BindAction("UseEquipment",IE_Pressed,this,&ANRVehicleController::UseEquipment).bConsumeInput=false;
    InputComponent->BindAction("Heal",IE_Pressed,this,&ANRVehicleController::Heal);
    InputComponent->BindAction("FacilityUse",IE_Pressed,this,&ANRVehicleController::FacilityUse);
    InputComponent->BindAction("TimeTrial",IE_Pressed,this,&ANRVehicleController::TimeTrial);
    InputComponent->BindAxis("CraftPitch",this,&ANRVehicleController::CraftPitchInput);
    InputComponent->BindAxis("CraftYaw",this,&ANRVehicleController::CraftYawInput);
    InputComponent->BindAction("BusSpawn",IE_Pressed,this,&ANRVehicleController::SpawnBus);
    InputComponent->BindAction("OperateService",IE_Pressed,this,&ANRVehicleController::OperateService);
    InputComponent->BindAction("NextCar",IE_Pressed,this,&ANRVehicleController::NextCar);
    InputComponent->BindAction("VehicleSpawn",IE_Pressed,this,&ANRVehicleController::SpawnTestVehicle);
    InputComponent->BindAction("VehicleInteract",IE_Pressed,this,&ANRVehicleController::InteractVehicle);
    InputComponent->BindAction("VehicleReverse",IE_Pressed,this,&ANRVehicleController::ToggleReverse);
    InputComponent->BindAction("VehicleWipers",IE_Pressed,this,&ANRVehicleController::ToggleWipers);
    InputComponent->BindAction("VehicleHorn",IE_Pressed,this,&ANRVehicleController::SoundHorn);
    InputComponent->BindAction("Jump",IE_Pressed,this,&ANRVehicleController::HandbrakeOn).bConsumeInput=false;
    InputComponent->BindAction("Jump",IE_Released,this,&ANRVehicleController::HandbrakeOff).bConsumeInput=false;
    InputComponent->BindAxis("MoveForward",this,&ANRVehicleController::Drive).bConsumeInput=false;
    InputComponent->BindAxis("MoveRight",this,&ANRVehicleController::Steer).bConsumeInput=false;
    InputComponent->BindAxis("VehiclePedals",this,&ANRVehicleController::VehiclePedals).bConsumeInput=false;
    InputComponent->BindAction("GameMenu",IE_Pressed,this,&ANRVehicleController::OpenSessionMenu).bExecuteWhenPaused=true;
    InputComponent->BindAction("WorldMap",IE_Pressed,this,&ANRVehicleController::VehicleMap).bConsumeInput=false;
    InputComponent->BindAction("MapWarp",IE_Pressed,this,&ANRVehicleController::VehicleMapWarp).bConsumeInput=false;
    InputComponent->BindAction("MapDetailWarp",IE_Pressed,this,&ANRVehicleController::VehicleMapDetailWarp).bConsumeInput=false;
    InputComponent->BindAction("MapSelect",IE_Pressed,this,&ANRVehicleController::VehicleMapPress).bConsumeInput=false;
    InputComponent->BindAction("MapSelect",IE_Released,this,&ANRVehicleController::VehicleMapRelease).bConsumeInput=false;
    InputComponent->BindAction("MapZoomIn",IE_Pressed,this,&ANRVehicleController::VehicleMapZoomIn).bConsumeInput=false;
    InputComponent->BindAction("MapZoomOut",IE_Pressed,this,&ANRVehicleController::VehicleMapZoomOut).bConsumeInput=false;
}
void ANRVehicleController::SpawnTestVehicle(){SpawnRoadVehicle(false);}
void ANRVehicleController::SpawnBus(){SpawnRoadVehicle(true);}
bool ANRVehicleController::SpawnOptionalChaos(ANRCharacter* C,bool Bus){
#if NR_WITH_CHAOS
    FString ClassPath=FPlatformMisc::GetEnvironmentVariable(Bus?TEXT("NIGHTRELAY_BUS_CLASS"):TEXT("NIGHTRELAY_VEHICLE_CLASS"));
    if(ClassPath.IsEmpty()&&GConfig)GConfig->GetString(TEXT("NightRelay.Vehicle"),Bus?TEXT("BusPawnClass"):TEXT("PawnClass"),ClassPath,GGameIni);
    auto* Cls=ClassPath.IsEmpty()?nullptr:FSoftClassPath(ClassPath).TryLoadClass<AWheeledVehiclePawn>();
    if(!Cls)return false;
    const FVector Start=C->GetActorLocation()+C->GetActorForwardVector()*(Bus?900:480);
    FHitResult Hit;FCollisionQueryParams Query(SCENE_QUERY_STAT(NRVehicleSpawn),true,C);
    if(!GetWorld()->LineTraceSingleByChannel(Hit,Start+FVector(0,0,150),Start-FVector(0,0,500),ECC_Visibility,Query)||
       Hit.ImpactNormal.Z<.9)return false;
    const FTransform Spawn(FRotator(0,C->GetActorRotation().Yaw,0),Hit.ImpactPoint+FVector(0,0,Bus?160:90));
    auto* V=GetWorld()->SpawnActorDeferred<AWheeledVehiclePawn>(Cls,Spawn,this,nullptr,ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButDontSpawnIfColliding);
    if(!V)return false;
    V->AutoPossessPlayer=EAutoReceiveInput::Disabled;V->AutoPossessAI=EAutoPossessAI::Disabled;V->FinishSpawning(Spawn);
    auto* Move=Cast<UChaosWheeledVehicleMovementComponent>(V->GetVehicleMovement());
    if(!Move||!V->GetMesh()||!V->GetMesh()->GetSkeletalMeshAsset()||!V->GetMesh()->GetPhysicsAsset()||Move->GetNumWheels()<4){V->Destroy();return false;}
    for(const auto& Setup:Move->WheelSetups)
        if(!Setup.WheelClass||V->GetMesh()->GetBoneIndex(Setup.BoneName)==INDEX_NONE){V->Destroy();return false;}
    // Do not animate through a sealed shell. Use the fitted road model if
    // an optional cooked asset provides neither a door nor readable skin.
    if(!NRPanel::FactoryDoor(V)){
        auto Port=NRPanel::Prepare(V->GetMesh(),Bus);
        if(!Port){V->Destroy();return false;}
        ExternalPort=MoveTemp(Port);
    }else ExternalPort.Reset();
    UNRVehicleImpact::Attach(V->GetMesh(),Bus);
    TestVehicle=V;Move->SetHandbrakeInput(true);return true;
#else
    return false;
#endif
}
void ANRVehicleController::OperateService(){
    if(MapOpen())return;
    if(auto* GM=GetWorld()->GetAuthGameMode<ANRGameMode>()){
        auto& Services=GM->LocalServices();
        if(Services.TakeControls()){
            if(Services.Operating())bFirstView=true;
        }else if(Services.IsRiding())ClientMessage(TEXT("運転席の操作は区間便のみ可能です"));
    }
}
namespace {
static constexpr int32 kNumDriveModels = 11;
static const TCHAR* kDriveModelKeys[kNumDriveModels] = {
    TEXT("Kaorax"), TEXT("Patrol"), TEXT("Taxi"), TEXT("SUV"), TEXT("Hatch"),
    TEXT("Minivan"), TEXT("KeiCar"), TEXT("AmbulanceCar"), TEXT("BoxTruck"), TEXT("DumpTruck"), TEXT("FireEngine")
};
static const TCHAR* kDriveModelLabels[kNumDriveModels] = {
    TEXT("KAORAX"), TEXT("パトカー"), TEXT("タクシー"), TEXT("SUV"), TEXT("ハッチバック"),
    TEXT("ミニバン"), TEXT("軽自動車"), TEXT("救急車"), TEXT("ボックストラック"), TEXT("ダンプ"), TEXT("消防車")
};
}
void ANRVehicleController::NextCar(){
    if(MapOpen()||!Cast<ANRCharacter>(GetPawn()))return;
    SelectedCar=(SelectedCar+1)%kNumDriveModels;
    const FString Msg=FString::Printf(TEXT("車両選択: %s (%d/%d)   /   V  呼び出す"),kDriveModelLabels[SelectedCar],SelectedCar+1,kNumDriveModels);
    NREconomy::Get().Toast(Msg,FPlatformTime::Seconds(),2.8);
    ClientMessage(Msg);
}
void ANRVehicleController::SpawnRoadVehicle(bool Bus){
    auto* C=Cast<ANRCharacter>(GetPawn());
    if(Entry||!HasAuthority()||!C||MapOpen()||C->IsTransitManaged()||!C->GetCharacterMovement()->IsMovingOnGround())return;
    const auto* GM=GetWorld()->GetAuthGameMode<ANRGameMode>();
    if(GM&&(GM->InShop()||GM->AtHome()||GM->InsideBuilding()))return;
    if(!GM||!GM->GroundGameplayReady()){ClientMessage(TEXT("路面データを読み込み中です"));return;}
    const int32 Choice=Bus?5:0;
    const FString DesiredKey=Bus?TEXT("CityBus"):kDriveModelKeys[SelectedCar%kNumDriveModels];
    APawn* Previous=TestVehicle.Get();
    if(IsValid(Previous)&&FVector::DistSquared(C->GetActorLocation(),Previous->GetActorLocation())<2400.*2400.){
        if(auto* Car=Cast<ANRPlayerRoadPawn>(Previous)){
            if(Car->CanExit()&&(Car->BodyStyle()!=Choice||(!Bus&&Car->ModelKey()!=DesiredKey))){
                Car->SetTrim(Choice);
                if(!Bus)Car->SetModelKey(DesiredKey);
                bCurrentBus=Bus;
                ClientMessage(FString::Printf(TEXT("%s   /   F   乗車"),Bus?TEXT("路線バス"):kDriveModelLabels[SelectedCar%kNumDriveModels]));return;
            }
        }
        if((Choice==0&&!bCurrentBus)||(Bus&&bCurrentBus)||Cast<ANRPlayerRoadPawn>(Previous)){
            ClientMessage(TEXT("近くに駐車中の車両があります。F で乗車できます"));return;
        }
    }
    if(!Bus||!SpawnOptionalChaos(C,Bus)){
        FTransform Spawn;
        if(!ANRPlayerRoadPawn::FindSpawn(GetWorld(),C->GetActorLocation(),C->GetActorRotation().Yaw,C,Spawn)){
            ClientMessage(TEXT("平坦で広い道路へ移動して V を押してください"));return;
        }
        FActorSpawnParameters Info;Info.Owner=this;Info.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::DontSpawnIfColliding;
        auto* Car=GetWorld()->SpawnActor<ANRPlayerRoadPawn>(ANRPlayerRoadPawn::StaticClass(),Spawn.GetLocation(),Spawn.GetRotation().Rotator(),Info);
        if(!Car){ClientMessage(TEXT("車両を配置できる空きスペースがありません"));return;}
        Car->SetTrim(Choice);
        if(!Bus)Car->SetModelKey(DesiredKey);
        ExternalPort.Reset();TestVehicle=Car;
    }
    bCurrentBus=Bus;
    if(IsValid(Previous)&&Previous!=TestVehicle.Get())Previous->Destroy();
    VehicleBoom=nullptr;VehicleCamera=nullptr;
    ClientMessage(TEXT("車両を用意しました。近づいて F で乗車できます"));
}
#if !UE_BUILD_SHIPPING
bool ANRVehicleController::AdoptVisitQAVehicle(APawn* NewCar){
    auto* Person=Cast<ANRCharacter>(GetPawn());
    if(!Person||!Cast<ANRPlayerRoadPawn>(NewCar)||!HasAuthority())return false;
    Driver=Person;TestVehicle=NewCar;
    Person->GetCharacterMovement()->StopMovementImmediately();Person->GetCharacterMovement()->DisableMovement();
    Person->SetActorHiddenInGame(true);Person->SetActorEnableCollision(false);
    Possess(NewCar);
    if(GetPawn()!=NewCar){
        Person->SetActorHiddenInGame(false);Person->SetActorEnableCollision(true);
        Person->GetCharacterMovement()->SetMovementMode(MOVE_Walking);Driver=nullptr;TestVehicle=nullptr;return false;
    }
    SetViewTarget(NewCar);return true;
}
#endif
#include "NRActionTracks.h"
#include "NRWeather.h"
#include "NRDriverEntry.inl"
void ANRVehicleController::InteractVehicle(){
    if(Entry||MapOpen()||!HasAuthority())return;
    auto* GM=GetWorld()->GetAuthGameMode<ANRGameMode>();
    const bool Leaving=InVehicle();
    if(!Leaving){
        if(GM&&GM->LocalServices().IsRiding()){GM->TransitInteract(this);return;}
        if(!InCraft()&&GM&&GM->UseOpening(this))return;
        if(GM&&(GM->AtHome()||GM->InsideBuilding()||GM->InShop())){
            if(NRStoryMod::ActiveMod()&&!NRStoryMod::Get().Progress.ActiveDialogueId.IsEmpty()&&NRStoryMod::Get().NearbyAnchorDistM>=0.&&NRStoryMod::Get().NearbyAnchorDistM<=60.){
                NRStoryUI::OpenDialogue(GM,NRStoryMod::Get().Progress.ActiveDialogueId);
            }
            return;
        }
        if(InteractCraft())return;
        if(GM&&(GM->TransitInteract(this)||GM->RetailDoor(this)))return;
    }
    auto* V=TestVehicle.Get();auto* C=Leaving?Driver.Get():Cast<ANRCharacter>(GetPawn());
    if(!Leaving&&GM&&NRStoryMod::ActiveMod()&&!NRStoryMod::Get().Progress.ActiveDialogueId.IsEmpty()&&
       NRStoryMod::Get().NearbyAnchorDistM>=0.&&NRStoryMod::Get().NearbyAnchorDistM<=60.){
        // Prefer vehicle boarding when very close to a parked car door, otherwise story event!
        const bool NearCar=IsValid(V)&&IsValid(C)&&FVector::DistSquared(C->GetActorLocation(),V->GetActorLocation())<=FMath::Square(bCurrentBus?805.:548.);
        if(!NearCar){NRStoryUI::OpenDialogue(GM,NRStoryMod::Get().Progress.ActiveDialogueId);return;}
    }
    if(!IsValid(V)||!IsValid(C)||!GM){
        if(!Leaving&&IsValid(C))C->UseGear();
        return;
    }
    auto* Road=Cast<ANRPlayerRoadPawn>(V);
    if((Road?!Road->CanExit():V->GetVelocity().Size()>85.)){
        if(Leaving)ClientMessage(TEXT("降車する前に停車してください"));return;
    }
    if(!Leaving&&(!GM->GroundGameplayReady()||C->IsTransitManaged()||!C->GetCharacterMovement()->IsMovingOnGround()||
        FVector::DistSquared(C->GetActorLocation(),V->GetActorLocation())>FMath::Square(bCurrentBus?805.:548.))){
        if(IsValid(C))C->UseGear();
        return;
    }
    BeginDriverMove(C,V,Leaving);
}
void ANRVehicleController::ToggleWipers(){
    if(auto* Road=Cast<ANRPlayerRoadPawn>(GetPawn())){
        Road->CycleWipers();
        const int32 M=Road->WiperSetting();
        ClientMessage(M==0?TEXT("ワイパー: OFF"):M==1?TEXT("ワイパー: LOW"):TEXT("ワイパー: HIGH"));
    }
}
void ANRVehicleController::SoundHorn(){
    if(auto* Road=Cast<ANRPlayerRoadPawn>(GetPawn()))Road->SoundHorn();
}
void ANRVehicleController::Drive(float Value){CraftForward=FMath::Clamp(Value,-1.f,1.f);}
void ANRVehicleController::Steer(float Value){CraftRight=FMath::Clamp(Value,-1.f,1.f);}
void ANRVehicleController::VehiclePedals(float Value){PedalAxis=FMath::Clamp(Value,-1.f,1.f);}
void ANRVehicleController::PrepareForPanel(){
    if(auto* Pilot=GameplayCharacter())Pilot->StopForPanel();
    if(PlayerInput)PlayerInput->FlushPressedKeys();
    CraftForward=CraftRight=CraftPitch=CraftYaw=PedalAxis=0.f;
    HandbrakeOff();
}
void ANRVehicleController::OpenSessionMenu(){
    if(auto* H=HUDOf(this))H->GameMenu();
}
bool ANRVehicleController::InputKey(const FInputKeyEventArgs& P){
    if(NRGameplayUI::IsAnyOpen()||NRStoryUI::IsOpen()||NRCompanionUI::IsOpen()){
        if(P.Event==IE_Pressed&&(P.Key==EKeys::Escape||P.Key==EKeys::Gamepad_Special_Right||P.Key==EKeys::F4||P.Key==EKeys::F2||P.Key==EKeys::F3||P.Key==EKeys::F1)){
            NRGameplayUI::CloseAll();
            NRStoryUI::Close();
            NRCompanionUI::Close();
            return true;
        }
        return Super::InputKey(P);
    }
    if(auto* H=HUDOf(this)){
        if(H->IsMenuOpen()){
            // Block both gameplay and map commands during pause, even on a
            // possessed vehicle. Never leave a trigger down after resuming.
            if(P.Event==IE_Pressed||P.Event==IE_Repeat||P.Event==IE_DoubleClick)
                H->SessionKey(P.Key,P.Event!=IE_Pressed);
            return true;
        }
        if(!H->IsMapOpen()&&!H->IsEquipmentOpen()&&P.Event==IE_Pressed){
            auto* GM=GetWorld()?GetWorld()->GetAuthGameMode<ANRGameMode>():nullptr;
            if(P.Key==EKeys::F1&&GM){NRCompanionUI::OpenHub(GM,0);return true;}
            if(P.Key==EKeys::F4&&GM){NRGameplayUI::OpenClockDial(GM);return true;}
            if(P.Key==EKeys::F3&&GM){NRStoryUI::OpenStoryHub(GM,0);return true;}
            if((P.Key==EKeys::F2||(P.Key==EKeys::B&&GM&&!GM->InShop()))&&GM){NRGameplayUI::OpenEconomyHub(GM,0);return true;}
            // [Q]: Capture nearest wild 3D anomaly (Palworld no-consent, region-locked) when not holding Grapple gadget
            if(P.Key==EKeys::Q&&!InVehicle()&&!InCraft()&&NRCompanion::Enabled()&&NRCompanion::Get().HotbarIndex!=8){
                if(APawn* PP=GetPawn()){
                    NRCompanionWorld::TryCaptureNearestWild(PP->GetActorLocation(),FPlatformTime::Seconds());
                    return true;
                }
            }
            // [Space] while airborne -> toggle Glider gliding (or updraft boost with fly companion)
            if(P.Key==EKeys::SpaceBar&&!InVehicle()&&!InCraft()){
                if(auto* C=Cast<ANRCharacter>(GetPawn())){
                    if(!C->GetCharacterMovement()->IsMovingOnGround()&&!C->InWater()&&!C->Swinging()){
                        C->ToggleGlider();
                        return true;
                    }
                }
            }
            // [1..4]: Genshin-style live 4-character switch when Story MOD is loaded
            if(NRCompanion::Enabled()&&!InVehicle()&&!InCraft()&&
               (P.Key==EKeys::One||P.Key==EKeys::Two||P.Key==EKeys::Three||P.Key==EKeys::Four)){
                const int32 Target=(P.Key==EKeys::One)?0:(P.Key==EKeys::Two)?1:(P.Key==EKeys::Three)?2:3;
                const auto* SMod=NRStoryMod::ActiveMod();
                if(SMod&&SMod->Characters.IsValidIndex(Target)){
                    if(auto* C=Cast<ANRCharacter>(GetPawn())){
                        auto& CS=NRCompanion::Get();
                        const int32 Prev=FMath::Clamp(CS.ActiveCharSlot,0,3);
                        CS.CharHp[Prev]=C->Gear().health;
                        CS.CharStamina[Prev]=C->GetStamina();
                        CS.CharGun[Prev]=C->ActiveGun();
                        CS.ActiveCharSlot=Target;
                        auto Snap=C->Snapshot();
                        Snap.health=FMath::Clamp(CS.CharHp[Target],20.,100.);
                        Snap.outfit=Target%4;
                        C->Restore(Snap);
                        C->SelectGun(CS.CharGun[Target]);
                        NRCompanion::Save();
                        NREconomy::Get().Toast(FString::Printf(TEXT("キャラ切替 [%d]: %s (%s)"),
                            Target+1,*SMod->Characters[Target].Name,*SMod->Characters[Target].Element),FPlatformTime::Seconds(),2.4);
                        return true;
                    }
                }
            }
            // [E]: Summon / recall active companion (only when a Story MOD is loaded!)
            if(P.Key==EKeys::E&&!InVehicle()&&!InCraft()&&NRCompanion::Enabled()){
                auto& CS=NRCompanion::Get();
                if(auto* Active=NRCompanion::SummonedCompanion()){
                    CS.bSummoned=!CS.bSummoned;
                    NREconomy::Get().Toast(FString::Printf(TEXT("%s を%sしました"),*Active->Name,CS.bSummoned?TEXT("召喚"):TEXT("撤収")),FPlatformTime::Seconds(),2.4);
                }else{
                    NREconomy::Get().Toast(TEXT("お供が編成されていません（[F1] ボックス / [Q] 捕獲）"),FPlatformTime::Seconds(),2.6);
                }
                return true;
            }
            // Mouse Wheel: cycle weapons, melee & Spider-Man grapple/swing gadget
            if((P.Key==EKeys::MouseScrollUp||P.Key==EKeys::MouseScrollDown)&&!InVehicle()&&!InCraft()){
                if(auto* C=Cast<ANRCharacter>(GetPawn())){
                    auto& CS=NRCompanion::Get();
                    const int32 Delta=(P.Key==EKeys::MouseScrollUp)?1:-1;
                    CS.HotbarIndex=(CS.HotbarIndex+Delta+NRCompanion::kHotbarCount)%NRCompanion::kHotbarCount;
                    const auto& Item=NRCompanion::kHotbar[CS.HotbarIndex];
                    if(Item.EquipSlot==2)C->SelectGun(Item.GunIdx);
                    else if(Item.EquipSlot==3)C->Equip(0); // Grapple ready (Q to swing)
                    else C->Equip(Item.EquipSlot);
                    NREconomy::Get().Toast(FString::Printf(TEXT("装備切替: %s [%s]"),Item.Name,Item.Tag),FPlatformTime::Seconds(),1.8);
                    return true;
                }
            }
            if(P.Key==EKeys::LeftMouseButton&&bShowMouseCursor&&GM){
                float MX=0.f,MY=0.f;int32 VW=0,VH=0;
                GetViewportSize(VW,VH);
                if(GetMousePosition(MX,MY)&&VW>0&&MX>=VW-126&&MX<=VW-12&&MY>=8&&MY<=48){
                    NRGameplayUI::OpenClockDial(GM);return true;
                }
            }
            if(P.Key==EKeys::G&&GM&&!InVehicle()&&!InCraft()){
                if(auto* Walker=Cast<ANRCharacter>(GetPawn())){
                    const double NowS=FPlatformTime::Seconds();
                    auto& Ec=NREconomy::Get();
                    ANRCharacter* Nearest=nullptr;double BestDist=480.;
                    for(ANRCharacter* NPC:GM->Pedestrians().Walkers()){
                        if(!IsValid(NPC)||NPC->Gear().health<=0)continue;
                        const double Dist=FVector::Dist2D(Walker->GetActorLocation(),NPC->GetActorLocation());
                        if(Dist<BestDist){BestDist=Dist;Nearest=NPC;}
                    }
                    if(Nearest){
                        if(!Ec.bShakedownCooldownReady(NowS)){
                            Ec.Toast(TEXT("少し待ってから取り立ててください"),NowS,2.2);
                        }else{
                            Ec.NextShakedownAt=NowS+6.0;
                            const int64 Loot=FMath::RandRange(1500,8500);
                            Ec.HandCash+=Loot;Ec.TotalEarned+=Loot;
                            Nearest->Alarm(Walker->GetActorLocation());
                            if(FMath::FRand()<0.68f)Walker->ReportIncident(0.85);
                            Ec.Toast(FString::Printf(TEXT("通行人から %s を取り立て！（手持ち現金 / 銀行へ保護推奨）"),*NREconomy::FormatYen(Loot)),NowS,4.0);
                            NREconomy::Save();
                        }
                        return true;
                    }
                }
            }
        }
        if(H->IsEquipmentOpen()&&(P.Event==IE_Pressed||P.Event==IE_Repeat||P.Event==IE_DoubleClick)&&
           H->LoadoutKey(P.Key,P.Event!=IE_Pressed))return true;
        if(!H->IsEquipmentOpen()&&!H->IsMapOpen()&&(P.Key==EKeys::I||P.Key==EKeys::Gamepad_DPad_Down)
           &&Cast<ANRCharacter>(GetPawn())&&!Entry.IsValid()){
            if(P.Event==IE_Pressed)H->ToggleInventory();
            return true;
        }
        if(H->IsMapOpen()&&(P.Event==IE_Pressed||P.Event==IE_Repeat||P.Event==IE_DoubleClick)&&
           H->PlaceKey(P.Key,P.Event!=IE_Pressed))return true;
        if(P.Key==EKeys::Z&&!H->IsMapOpen()&&!H->IsEquipmentOpen()){
            if(P.Event==IE_Pressed){H->TogglePhone();NRAudio::PlayUI(this,GetWorld(),H->IsPhoneOpen()?1:2);}
            return true;
        }
        if(P.Key==EKeys::O&&!H->IsMapOpen()&&!H->IsEquipmentOpen()){
            if(P.Event==IE_Pressed){
                const int32 St=NRAudio::CycleRadio(this,GetWorld());
                ClientMessage(FString::Printf(TEXT("RADIO: %s"),NRAudio::RadioStationName(St)));
            }
            return true;
        }
        if((P.Key==EKeys::K&&!H->IsMapOpen()&&!H->IsEquipmentOpen())||(P.Key==EKeys::H&&H->IsMapOpen())){
            if(P.Key==EKeys::K&&Cast<ANRPlayerRoadPawn>(GetPawn())){
                if(P.Event==IE_Pressed)Cast<ANRPlayerRoadPawn>(GetPawn())->SoundHorn();
                return true;
            }
            if(P.Event==IE_Pressed)H->OpenRecord(H->IsMapOpen());
            return true;
        }
        if(P.Key==EKeys::L&&!H->IsMapOpen()&&!H->IsEquipmentOpen()){
            if(auto* Car=Cast<ANRPlayerRoadPawn>(GetPawn())){
                if(P.Event==IE_Pressed){
                    Car->CycleLighting();
                    static const TCHAR* Names[]={TEXT("OFF"),TEXT("LOW"),TEXT("HIGH"),TEXT("AUTO")};
                    NREconomy::Get().Toast(FString::Printf(TEXT("ライト: %s"),Names[FMath::Clamp(Car->LightingMode(),0,3)]),FPlatformTime::Seconds(),2.0);
                }
                return true;
            }
        }
        if(P.Key==EKeys::Escape||P.Key==EKeys::Gamepad_Special_Right){
            if(P.Event==IE_Pressed){
                if(auto* Mode=GetWorld()->GetAuthGameMode<ANRGameMode>())Mode->CancelFurnishing();
                OpenSessionMenu();
            }
            return true;
        }
    }
    if(!MapOpen()&&(P.Event==IE_Pressed||P.Event==IE_Repeat||P.Event==IE_DoubleClick))
        if(auto* Mode=GetWorld()->GetAuthGameMode<ANRGameMode>())
            if(Mode->FurnishingKey(P.Key,P.Event!=IE_Pressed)||Mode->CheckoutKey(P.Key,P.Event!=IE_Pressed,this)||
               Mode->LiftSelector(P.Key))return true;
    return Super::InputKey(P);
}
void ANRVehicleController::UpdateRotation(float DeltaTime){
    if(auto* H=HUDOf(this)){
        const float Sensitivity=H->LookSpeed();
        RotationInput.Yaw*=Sensitivity;
        RotationInput.Pitch*=Sensitivity*(H->InvertLook()?-1.f:1.f);
    }
    Super::UpdateRotation(DeltaTime);
}
void ANRVehicleController::ToggleReverse(){
    if(!InVehicle()||MapOpen())return;
    if(auto* Road=Cast<ANRPlayerRoadPawn>(TestVehicle.Get())){
        if(!Road->CanChangeGear()){ClientMessage(TEXT("進行方向を変える前に停車してください"));return;}
        bReverse=!bReverse;return;
    }
#if NR_WITH_CHAOS
    if(TestVehicle->GetVelocity().Size()<60)if(auto* V=Cast<AWheeledVehiclePawn>(TestVehicle.Get()))
        if(auto* M=Cast<UChaosWheeledVehicleMovementComponent>(V->GetVehicleMovement())){
            bReverse=!bReverse;M->SetUseAutomaticGears(!bReverse);M->SetTargetGear(bReverse?-1:1,true);
        }
#endif
}
void ANRVehicleController::HandbrakeOn(){bHandbrake=InVehicle()||InCraft();}
void ANRVehicleController::HandbrakeOff(){bHandbrake=false;}
FString ANRVehicleController::RoadDrivingStatus() const{
    if(!InVehicle())return {};
    if(const auto* Road=Cast<ANRPlayerRoadPawn>(TestVehicle.Get()))return Road->DrivingStatus();
    return FString::Printf(TEXT("%s | R direction | E exit"),bReverse?TEXT("REVERSE"):TEXT("DRIVE"));
}
void ANRVehicleController::PlayerTick(float D){
    Super::PlayerTick(D);
    if(Entry){StepDriverMove(D);return;}
    PollLoad();TickProfileCheckpoint();
#if !UE_BUILD_SHIPPING
    TickProfileSaveQA();
#endif
    UpdatePerspective(D);
    if(auto* GM=GetWorld()->GetAuthGameMode<ANRGameMode>())if(GM->LocalServices().Operating()){
        const float Axis=FMath::Abs(PedalAxis)>.04f?PedalAxis:CraftForward;
        GM->LocalServices().SetCabInput(MapOpen()?0.f:Axis,MapOpen()||IsInputKeyDown(EKeys::SpaceBar)||IsInputKeyDown(EKeys::Gamepad_FaceButton_Bottom));
    }
    if(InCraft())Craft->SetInput(FMath::Abs(PedalAxis)>.04f?PedalAxis:CraftForward,CraftRight,CraftPitch,CraftYaw,bHandbrake,MapOpen());
    if(!InVehicle())return;
    const float Power=FMath::Abs(PedalAxis)>.04f?PedalAxis:CraftForward;
    const bool Menu=MapOpen();
    if(auto* Road=Cast<ANRPlayerRoadPawn>(TestVehicle.Get())){
        Road->SetDrivingInput(Power,CraftRight,bReverse,bHandbrake,Menu);
        if(Driver&&Driver->IsTransitManaged()){
            Driver->SetRidePose(1.f,true,FVector::ZeroVector,.16f,Road->SteerFraction());
            const auto Cab=Road->CabinFrame();
            Driver->SetActorLocationAndRotation(Cab.TransformPosition(Road->AccessSeat(Driver->GetCapsuleComponent()->GetScaledCapsuleHalfHeight())),Cab.GetRotation());
        }
        return;
    }
#if NR_WITH_CHAOS
    if(auto* V=Cast<AWheeledVehiclePawn>(TestVehicle.Get()))if(auto* M=Cast<UChaosWheeledVehicleMovementComponent>(V->GetVehicleMovement())){
        M->SetThrottleInput(Menu?0.f:FMath::Clamp(Power,0.f,1.f));
        M->SetBrakeInput(Menu?1.f:FMath::Clamp(-Power,0.f,1.f));M->SetSteeringInput(Menu?0.f:CraftRight);
        M->SetHandbrakeInput(bHandbrake||Menu);
    }
#endif
}
ANRCharacter* ANRVehicleController::ReleaseForTravel(){
    if(!HasAuthority())return nullptr;
    if(Entry)CancelDriverMove();
    if(auto* Walker=Cast<ANRCharacter>(GetPawn()))return Walker;
    auto* Pilot=Driver.Get();
    if(!IsValid(Pilot))return nullptr;
    APawn* Previous=GetPawn();
    PrepareForPanel();
    Possess(Pilot);
    if(GetPawn()!=Pilot){if(IsValid(Previous))Possess(Previous);return nullptr;}
    if(auto* Car=Cast<ANRPlayerRoadPawn>(Previous))Car->Park();
    if(auto* Aircraft=Cast<ANRTransportPawn>(Previous))Aircraft->SetInput(0,0,0,0,true,false);
#if NR_WITH_CHAOS
    if(auto* PhysicsCar=Cast<AWheeledVehiclePawn>(Previous))
        if(auto* Engine=Cast<UChaosWheeledVehicleMovementComponent>(PhysicsCar->GetVehicleMovement())){
            Engine->SetThrottleInput(0.f);Engine->SetBrakeInput(1.f);Engine->SetHandbrakeInput(true);
        }
#endif
    if(bTrackedControls){ClearBoardView();bFirstView=bBeforeDrive;Pilot->SetFirstView(bFirstView);}
    Driver=nullptr;bReverse=false;bHandbrake=false;
    Pilot->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
    SetViewTarget(Pilot);
    return Pilot;
}
void ANRVehicleController::OnLocalRegionChange(){if(Entry)CancelDriverMove();if(IsValid(Craft)&&!InCraft()){Craft->Destroy();Craft=nullptr;}if(IsValid(TestVehicle)&&!InVehicle()){TestVehicle->Destroy();TestVehicle=nullptr;VehicleBoom=nullptr;VehicleCamera=nullptr;}}
void ANRVehicleController::VehicleMap(){if(InVehicle()||InCraft())if(auto* H=HUDOf(this))H->ToggleMap();}
void ANRVehicleController::VehicleMapWarp(){if(InVehicle()||InCraft())if(auto* H=HUDOf(this))H->MapWarp(false);}
void ANRVehicleController::VehicleMapDetailWarp(){if(InVehicle()||InCraft())if(auto* H=HUDOf(this))H->MapWarp(true);}
void ANRVehicleController::VehicleMapPress(){if(InVehicle()||InCraft())if(auto* H=HUDOf(this))H->MapPress();}
void ANRVehicleController::VehicleMapRelease(){if(InVehicle()||InCraft())if(auto* H=HUDOf(this))H->MapRelease();}
void ANRVehicleController::VehicleMapZoomIn(){if(InVehicle()||InCraft())if(auto* H=HUDOf(this))H->ZoomMap(1);}
void ANRVehicleController::VehicleMapZoomOut(){if(InVehicle()||InCraft())if(auto* H=HUDOf(this))H->ZoomMap(-1);}

bool ANRVehicleController::InCraft()const{return IsValid(Craft)&&GetPawn()==Craft.Get();}
void ANRVehicleController::CraftPitchInput(float V){CraftPitch=V;}
void ANRVehicleController::CraftYawInput(float V){CraftYaw=V;}
void ANRVehicleController::Equipment(){if(auto* H=HUDOf(this))H->ToggleEquipment();}
void ANRVehicleController::Waypoint(){if(auto* H=HUDOf(this))H->SetWaypoint();}
void ANRVehicleController::ScenicView(){if(auto* H=HUDOf(this))H->ToggleScenicView();}
void ANRVehicleController::SpawnAircraft(){SpawnCraft(false);}
void ANRVehicleController::SpawnBoat(){SpawnCraft(true);}
void ANRVehicleController::SpawnCraft(bool Boat){
    auto* C=Cast<ANRCharacter>(GetPawn());auto* GM=GetWorld()->GetAuthGameMode<ANRGameMode>();
    if(!C||!GM||MapOpen()||IsValid(Craft)||C->IsTransitManaged()||GM->InShop()||GM->AtHome()||GM->InsideBuilding()||
        (!C->GetCharacterMovement()->IsMovingOnGround()&&!(Boat&&C->InWater())))return;
    FVector At;FRotator Rot;double WaterZ=0.;TArray<FVector2D> WaterArea;
    const bool Survey=GM->FindCraftSite(Boat,C->GetActorLocation(),At,Rot,WaterZ,WaterArea);
    if(!Survey&&(!Boat||!GM->FindInshoreLaunch(C->GetActorLocation(),At,Rot,WaterZ))){
        ClientMessage(Boat?TEXT("水面が広く安全な場所へ移動してください"):TEXT("読み込み済みの滑走路上の開けた場所へ移動してください"));return;
    }
    FActorSpawnParameters Params;Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::DontSpawnIfColliding;
    Craft=GetWorld()->SpawnActor<ANRTransportPawn>(ANRTransportPawn::StaticClass(),At,Rot,Params);
    if(Craft){
        if(!Survey)Craft->ConfigureInshore(WaterZ);else Craft->Configure(Boat,WaterZ,WaterArea);
        ClientMessage(TEXT("近づいて E で搭乗できます"));
    }else ClientMessage(TEXT("出発位置が塞がっています"));
}
bool ANRVehicleController::InteractCraft(){if(MapOpen()||!IsValid(Craft))return false;auto* V=Craft.Get();if(InCraft()){if(!IsValid(Driver)||!V->CanExit()){ClientMessage(TEXT("停止・着陸してから降車してください"));return true;}auto* C=Driver.Get();const double Half=C->GetCapsuleComponent()->GetScaledCapsuleHalfHeight(),Radius=C->GetCapsuleComponent()->GetScaledCapsuleRadius();for(double Side:{-1.,1.}){FVector At=V->GetActorLocation()+V->GetActorRightVector()*Side*300;FHitResult H;FCollisionQueryParams Q(SCENE_QUERY_STAT(NRCraftExit),true,V);Q.AddIgnoredActor(C);const bool Floor=GetWorld()->LineTraceSingleByChannel(H,At+FVector(0,0,100),At-FVector(0,0,250),ECC_Visibility,Q)&&H.ImpactNormal.Z>=.85;
        double Water=0;bool Wide=false;auto* GM=GetWorld()->GetAuthGameMode<ANRGameMode>();
        const bool Swim=V->IsBoat()&&GM&&GM->SwimSurface(At,Water,Wide)&&Wide&&FMath::Abs(Water-At.Z)<160.&&(!Floor||H.ImpactPoint.Z<Water);
        if(!Swim&&!Floor)continue;
        FVector Dest=Swim?FVector(At.X,At.Y,Water+Half+1.):H.ImpactPoint+FVector(0,0,Half+5);
        if(GetWorld()->OverlapBlockingTestByChannel(Dest,FQuat::Identity,ECC_Pawn,FCollisionShape::MakeCapsule(Radius,Half),Q))continue;V->SetInput(0,0,0,0,true,false);C->SetActorLocation(Dest,false,nullptr,ETeleportType::TeleportPhysics);Possess(C);if(GetPawn()==C){C->SetActorHiddenInGame(false);C->SetActorEnableCollision(true);C->GetCharacterMovement()->SetMovementMode(MOVE_Walking);Driver=nullptr;}return true;}ClientMessage(TEXT("降車できる足場がありません"));return true;}
    auto* C=Cast<ANRCharacter>(GetPawn());if(!C||!V->CanExit()||FVector::DistSquared(C->GetActorLocation(),V->GetActorLocation())>650.*650.||(!C->GetCharacterMovement()->IsMovingOnGround()&&!(V->IsBoat()&&C->InWater())))return false;FHitResult H;FCollisionQueryParams Q(SCENE_QUERY_STAT(NRCraftEnter),true,C);Q.AddIgnoredActor(V);if(GetWorld()->LineTraceSingleByChannel(H,C->GetActorLocation(),V->GetActorLocation(),ECC_Visibility,Q))return false;Driver=C;C->GetCharacterMovement()->StopMovementImmediately();C->GetCharacterMovement()->DisableMovement();C->SetActorHiddenInGame(true);C->SetActorEnableCollision(false);Possess(V);if(GetPawn()!=V){C->SetActorHiddenInGame(false);C->SetActorEnableCollision(true);C->GetCharacterMovement()->SetMovementMode(MOVE_Walking);Driver=nullptr;}else{SetViewTarget(V);bHandbrake=false;}return true;}

void ANRVehicleController::EquipHands(){if(auto* C=Cast<ANRCharacter>(GetPawn()))C->Equip(0);}
void ANRVehicleController::EquipTorch(){if(auto* C=Cast<ANRCharacter>(GetPawn()))C->Equip(1);}
void ANRVehicleController::UseEquipment(){if(!MapOpen())if(auto* C=Cast<ANRCharacter>(GetPawn()))C->UseGear();}
void ANRVehicleController::Heal(){if(auto* C=Cast<ANRCharacter>(GetPawn()))C->UseMedkit();}
void ANRVehicleController::FacilityUse(){if(MapOpen()||InVehicle()||InCraft())return;if(auto* GM=GetWorld()->GetAuthGameMode<ANRGameMode>())GM->UseFacility(this);}
void ANRVehicleController::TimeTrial(){if(auto* H=HUDOf(this))H->ToggleTimeTrial();}

ANRCharacter* ANRVehicleController::GameplayCharacter() const{if(auto* C=Cast<ANRCharacter>(GetPawn()))return C;return Driver.Get();}

void ANRVehicleController::EquipBlaster(){if(auto* C=Cast<ANRCharacter>(GetPawn()))C->SelectGun(0);}
void ANRVehicleController::ReloadBlaster(){
    if(auto* H=HUDOf(this); H && H->IsMapOpen())return;
    if(auto* C=Cast<ANRCharacter>(GetPawn()))C->ReloadGear();
}
void ANRVehicleController::ChangeOutfit(){if(auto* C=Cast<ANRCharacter>(GetPawn()))C->CycleOutfit();}
void ANRVehicleController::SpawnHelicopter(){auto* C=Cast<ANRCharacter>(GetPawn());auto* GM=GetWorld()->GetAuthGameMode<ANRGameMode>();if(!C||!GM||GM->InShop()||GM->AtHome()||GM->InsideBuilding()||GM->IsEarthPreview()||GM->IsMapBusy()||MapOpen()||IsValid(Craft)||!C->GetCharacterMovement()->IsMovingOnGround())return;FVector P=C->GetActorLocation()+C->GetActorForwardVector()*480.;FHitResult H;FCollisionQueryParams Q(SCENE_QUERY_STAT(NRHeliPad),true,C);double Z=0;bool First=true;for(double X:{-350.,0.,350.})for(double Y:{-350.,0.,350.}){FVector T=P+FVector(X,Y,0);if(!GetWorld()->LineTraceSingleByChannel(H,T+FVector(0,0,250),T-FVector(0,0,500),ECC_Visibility,Q)||H.ImpactNormal.Z<.94||(!First&&FMath::Abs(H.ImpactPoint.Z-Z)>35)){ClientMessage(TEXT("ヘリの着陸できる平坦な場所がありません"));return;}if(First){Z=H.ImpactPoint.Z;First=false;}}P.Z=Z+70.;if(GetWorld()->OverlapBlockingTestByChannel(P+FVector(0,0,160),FQuat::Identity,ECC_Visibility,FCollisionShape::MakeBox(FVector(350,350,80)),Q))return;FActorSpawnParameters Params;Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::DontSpawnIfColliding;Craft=GetWorld()->SpawnActor<ANRTransportPawn>(ANRTransportPawn::StaticClass(),P,FRotator(0,C->GetActorRotation().Yaw,0),Params);if(Craft){Craft->ConfigureHelicopter();ClientMessage(TEXT("ヘリ: E 搭乗 | W/S 上昇・下降 | A/D ロール | 矢印 ピッチ | Q/R ヨー"));}}

namespace {
FString NRStateName(int32 Slot){return NRSession::SlotFile(TEXT("NightRelay-state-v1.json"),Slot);}
bool NRWriteCheckpoint(const FString& Name,const TSharedRef<FJsonObject>& Root){
    const FString Path=NRSession::ProfileFile(*Name);
    const FString Temp=Path+TEXT(".")+FGuid::NewGuid().ToString(EGuidFormats::Digits)+TEXT(".tmp");
    auto& Files=IFileManager::Get();
    Files.MakeDirectory(*FPaths::GetPath(Path),true);
    FString Data;
    const auto Writer=TJsonWriterFactory<>::Create(&Data);
    if(!FJsonSerializer::Serialize(Root,Writer)||Data.Len()>15000)return false;
    if(!FFileHelper::SaveStringToFile(Data,*Temp,FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)){
        Files.Delete(*Temp,false,true);return false;
    }
    if(Files.FileSize(*Temp)>16384){Files.Delete(*Temp,false,true);return false;}
#if PLATFORM_WINDOWS
    const bool OK=::MoveFileExW(*Temp,*Path,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=0;
#else
    const bool OK=std::rename(TCHAR_TO_UTF8(*Temp),TCHAR_TO_UTF8(*Path))==0;
#endif
    if(!OK)Files.Delete(*Temp,false,true);
    return OK;
}
}
void ANRVehicleController::BeginPlay(){
    Super::BeginPlay();
    ProfileSlot=NRSession::ActiveSlot();
    FCoreDelegates::OnEnginePreExit.AddUObject(this,&ANRVehicleController::SaveProfileOnExit);
}
void ANRVehicleController::EndPlay(const EEndPlayReason::Type Reason){
    if(Reason==EEndPlayReason::Quit)SaveProfileOnExit();
    FCoreDelegates::OnEnginePreExit.RemoveAll(this);
    Super::EndPlay(Reason);
}
bool ANRVehicleController::SaveExists()const{return IFileManager::Get().FileExists(*NRSession::ProfileFile(*NRStateName(ProfileSlot)));}
FString ANRVehicleController::SaveStamp()const{
    return SaveExists()?IFileManager::Get().GetTimeStamp(*NRSession::ProfileFile(*NRStateName(ProfileSlot))).ToString(TEXT("%Y.%m.%d   %H:%M UTC")):TEXT("No save");
}
bool ANRVehicleController::CaptureSaveAnchor(){
    auto* GM=GetWorld()?GetWorld()->GetAuthGameMode<ANRGameMode>():nullptr;
    auto* C=GameplayCharacter();
    const APawn* P=GetPawn();
    if(!IsValid(C)||!P||!GM||!GM->GroundGameplayReady()||GM->IsEarthPreview()||bPendingLoad||
        GM->InShop()||GM->AtHome()||GM->InsideBuilding()||GM->LocalServices().IsRiding()||C->Gear().health<=0.)return false;
    const bool Road=InVehicle();
    if(!Road&&(P!=C||!C->GetCharacterMovement()->IsMovingOnGround()))return false;
    FVector At=P->GetActorLocation();
    if(Road){
        FHitResult Hit;FCollisionQueryParams Trace(SCENE_QUERY_STAT(NRProfileRoadGround),true,P);
        Trace.AddIgnoredActor(C);
        if(!GetWorld()->LineTraceSingleByChannel(Hit,At+FVector(0,0,70),At-FVector(0,0,240),ECC_Visibility,Trace)||
           Hit.ImpactNormal.Z<.8)return false;
        At.Z=Hit.ImpactPoint.Z+C->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()+5.;
    }
    const FVector2D Geo=GM->GeographicPosition(At);
    auto Safe=C->Snapshot();Safe.lat=Geo.X;Safe.lon=Geo.Y;
    Safe.elevation=GM->GeographicElevation(At);Safe.yaw=FRotator::NormalizeAxis(P->GetActorRotation().Yaw);
    if(!Safe.valid())return false;
    LastSaveAnchor=Safe;return true;
}
bool ANRVehicleController::WriteProfileCheckpoint(const TCHAR* Kind,bool AllowFallback){
    auto* GM=GetWorld()?GetWorld()->GetAuthGameMode<ANRGameMode>():nullptr;
    auto* C=GameplayCharacter();
    if(!IsLocalController()||!IsValid(C)||!GM||bPendingLoad||!bProfileSession)return false;
    if(!CaptureSaveAnchor()&&!AllowFallback)return false;
    if(!LastSaveAnchor.IsSet())return false;
    auto S=C->Snapshot();const auto& At=LastSaveAnchor.GetValue();
    S.lat=At.lat;S.lon=At.lon;S.elevation=At.elevation;S.yaw=At.yaw;
    if(!S.valid())return false;
    auto O=MakeShared<FJsonObject>();O->SetNumberField(TEXT("schema"),1);
#define NR_SAVE_FIELD(x) O->SetNumberField(TEXT(#x),S.x)
    NR_SAVE_FIELD(lat);NR_SAVE_FIELD(lon);NR_SAVE_FIELD(yaw);NR_SAVE_FIELD(elevation);NR_SAVE_FIELD(health);NR_SAVE_FIELD(heat);NR_SAVE_FIELD(medkits);NR_SAVE_FIELD(slot);NR_SAVE_FIELD(ammo);NR_SAVE_FIELD(reserve);NR_SAVE_FIELD(outfit);
    NR_SAVE_FIELD(weapon);NR_SAVE_FIELD(rifle);NR_SAVE_FIELD(rifleStock);NR_SAVE_FIELD(shells);NR_SAVE_FIELD(shellStock);
    NR_SAVE_FIELD(precision);NR_SAVE_FIELD(precisionStock);NR_SAVE_FIELD(combatXP);
#undef NR_SAVE_FIELD
    O->SetStringField(TEXT("savedAt"),FDateTime::UtcNow().ToIso8601());
    O->SetStringField(TEXT("reason"),Kind);
    O->SetNumberField(TEXT("profileSlot"),ProfileSlot);
    GM->ReadBag(*C).Write(*O);
    if(!NRWriteCheckpoint(NRStateName(ProfileSlot),O))return false;
    UE_LOG(LogTemp,Display,TEXT("NightRelay profile checkpoint %s | slot %d | %.8f %.8f | outfit %d"),Kind,ProfileSlot,S.lat,S.lon,S.outfit);
    return true;
}
void ANRVehicleController::SaveGameState(){
    if(WriteProfileCheckpoint(TEXT("manual"),false)){
        bAutomaticSaveBlocked=false;const int32 Seconds=NRSession::AutoSaveSeconds(ProfileSlot);
        NextProfileSave=FPlatformTime::Seconds()+Seconds;
        ClientMessage(TEXT("\u30bb\u30fc\u30d6\u3057\u307e\u3057\u305f"));
    }else ClientMessage(TEXT("\u5b89\u5168\u306a\u5730\u9762\u306b\u505c\u8eca\u30fb\u7740\u5730\u3057\u3066\u304b\u3089\u30bb\u30fc\u30d6\u3057\u3066\u304f\u3060\u3055\u3044"));
}
void ANRVehicleController::SaveProfileOnExit(){
    if(bExitSaveDone||bAutomaticSaveBlocked||!bProfileSession)return;
    bExitSaveDone=WriteProfileCheckpoint(TEXT("exit"),true);
}
void ANRVehicleController::TickProfileCheckpoint(){
    if(!IsLocalController()||!GetWorld())return;
    auto* GM=GetWorld()->GetAuthGameMode<ANRGameMode>();
    if(!GM||!GM->GroundGameplayReady()||!GameplayCharacter())return;
    const double Now=FPlatformTime::Seconds();
    if(!bProfileSession){
        if(!GM->ShouldResumeProfile()||GM->IsMapBusy())return;
        bProfileSession=true;
        if(SaveExists()){bAutomaticSaveBlocked=true;LoadGameState();}
        NextProfileSave=Now+NRSession::AutoSaveSeconds(ProfileSlot);
    }
    if(Now>=NextProfileAnchor&&!bPendingLoad&&!bAutomaticSaveBlocked){
        NextProfileAnchor=Now+.35;
        CaptureSaveAnchor();
    }
    if(Now<NextProfilePrefsRead)return;
    NextProfilePrefsRead=Now+1.;
    const int32 Seconds=NRSession::AutoSaveSeconds(ProfileSlot);
    if(LastProfileSeconds!=Seconds){LastProfileSeconds=Seconds;NextProfileSave=Now+Seconds;}
    if(Seconds==0||Now<NextProfileSave||bPendingLoad||bAutomaticSaveBlocked)return;
    NextProfileSave=Now+(WriteProfileCheckpoint(TEXT("auto"),true)?Seconds:5);
}
void ANRVehicleController::LoadGameState(){auto* C=Cast<ANRCharacter>(GetPawn());auto* GM=GetWorld()->GetAuthGameMode<ANRGameMode>();if(!C||!GM||MapOpen()||GM->IsMapBusy()||bPendingLoad)return;FString Data;TSharedPtr<FJsonObject> O;const FString Path=NRSession::ProfileFile(*NRStateName(ProfileSlot));if(IFileManager::Get().FileSize(*Path)<=0||IFileManager::Get().FileSize(*Path)>16384||!FFileHelper::LoadFileToString(Data,*Path)||!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Data),O)||!O.IsValid()){ClientMessage(TEXT("読み込めるセーブデータがありません"));return;}NRAction::Snapshot S;double Schema=0;if(!O->TryGetNumberField(TEXT("schema"),Schema)||Schema!=1)return;
#define NR_READ_DOUBLE(x) if(!O->TryGetNumberField(TEXT(#x),S.x))return
#define NR_READ_INT(x) {double N=0;if(!O->TryGetNumberField(TEXT(#x),N)||!FMath::IsFinite(N)||N<0||N>1000||N!=std::floor(N))return;S.x=int(N);}
NR_READ_DOUBLE(lat);NR_READ_DOUBLE(lon);NR_READ_DOUBLE(yaw);NR_READ_DOUBLE(elevation);NR_READ_DOUBLE(health);NR_READ_DOUBLE(heat);NR_READ_INT(medkits);NR_READ_INT(slot);NR_READ_INT(ammo);NR_READ_INT(reserve);NR_READ_INT(outfit);
if(O->HasField(TEXT("weapon"))){
    NR_READ_INT(weapon);NR_READ_INT(rifle);NR_READ_INT(rifleStock);NR_READ_INT(shells);NR_READ_INT(shellStock);
    if(O->HasField(TEXT("precision"))){NR_READ_INT(precision);NR_READ_INT(precisionStock);}
    if(O->HasField(TEXT("combatXP"))){
        double Points=0.;
        if(!O->TryGetNumberField(TEXT("combatXP"),Points)||!FMath::IsFinite(Points)||Points<0.||Points>99999999.||Points!=std::floor(Points))return;
        S.combatXP=int32(Points);
    }
}
#undef NR_READ_INT
#undef NR_READ_DOUBLE
double SavedSlot=0.;if((O->HasField(TEXT("profileSlot"))&&(!O->TryGetNumberField(TEXT("profileSlot"),SavedSlot)||SavedSlot!=ProfileSlot))||!S.valid()||!FNRShopLedger::Read(*O,PendingBag)){ClientMessage(TEXT("セーブデータを読み込めません"));return;}FVector Pos;if(!GM->LocalPosition(FVector2D(S.lat,S.lon),Pos)&&!GM->RequestRegion(S.lat,S.lon,true)){ClientMessage(TEXT("セーブ先の地域を利用できません"));return;}PendingLoad=S;bPendingLoad=true;LoadDeadline=FPlatformTime::Seconds()+120.;ClientMessage(TEXT("セーブ地点を読み込み中…"));}
void ANRVehicleController::PollLoad(){if(!bPendingLoad)return;auto* C=Cast<ANRCharacter>(GetPawn());auto* GM=GetWorld()->GetAuthGameMode<ANRGameMode>();if(!C||!GM||FPlatformTime::Seconds()>LoadDeadline){bPendingLoad=false;ClientMessage(TEXT("読み込みがタイムアウト／キャンセルされました"));return;}if(GM->IsMapBusy())return;FVector Pos;if(!GM->LocalPosition(FVector2D(PendingLoad.lat,PendingLoad.lon),Pos))return;FHitResult H;FCollisionQueryParams Q(SCENE_QUERY_STAT(NRSaveRestore),true,C);Pos.Z=GM->LocalElevation(PendingLoad.elevation);if(!GetWorld()->LineTraceSingleByChannel(H,Pos+FVector(0,0,150),Pos-FVector(0,0,350),ECC_Visibility,Q)||H.ImpactNormal.Z<.8)return;const double Half=C->GetCapsuleComponent()->GetScaledCapsuleHalfHeight(),Radius=C->GetCapsuleComponent()->GetScaledCapsuleRadius();Pos=H.ImpactPoint+FVector(0,0,Half+5);if(GetWorld()->OverlapBlockingTestByChannel(Pos,FQuat::Identity,ECC_Pawn,FCollisionShape::MakeCapsule(Radius,Half),Q))return;if(C->SetActorLocation(Pos,false,nullptr,ETeleportType::TeleportPhysics)&&C->Restore(PendingLoad)){
    if(PendingBag.IsSet())GM->ApplyBag(*C,PendingBag.GetValue());
    PendingBag.Reset();C->GetCharacterMovement()->StopMovementImmediately();C->GetCharacterMovement()->SetMovementMode(MOVE_Walking);SetControlRotation(FRotator(0,PendingLoad.yaw,0));bPendingLoad=false;bAutomaticSaveBlocked=false;LastSaveAnchor=PendingLoad;
    UE_LOG(LogTemp,Display,TEXT("NightRelay profile restored | slot %d | %.8f %.8f | outfit %d | credits %d"),ProfileSlot,PendingLoad.lat,PendingLoad.lon,PendingLoad.outfit,GM->ReadBag(*C).Credits);ClientMessage(TEXT("セーブデータを読み込みました"));}}

#if !UE_BUILD_SHIPPING
void ANRVehicleController::TickProfileSaveQA(){
    if(!FApp::IsUnattended()||!FParse::Param(FCommandLine::Get(),TEXT("NRProfileSaveQA"))||
       FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_SAVE_DIR")).IsEmpty()||
       FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_WORLD_DIR")).IsEmpty())return;
    static int32 Step=0;
    static double Start=FPlatformTime::Seconds();
    static FVector2D Initial=FVector2D::ZeroVector;
    static FString FirstStamp;
    if(Step<0)return;
    auto* GM=GetWorld()?GetWorld()->GetAuthGameMode<ANRGameMode>():nullptr;
    auto* C=Cast<ANRCharacter>(GetPawn());
    if(!GM||!C||!bProfileSession)return;
    const auto File=NRStateName(ProfileSlot);
    const auto Data=NRSession::ReadObject(*File,16384);
    if(FParse::Param(FCommandLine::Get(),TEXT("NRProfileResumeQA"))){
        if(!Data||bPendingLoad||bAutomaticSaveBlocked||!LastSaveAnchor.IsSet())return;
        const auto Bag=GM->ReadBag(*C);const auto Geo=GM->GeographicPosition(C->GetActorLocation());
        const bool Good=Bag.Credits==387&&Bag.Drinks==2&&Bag.Meals==1&&Bag.Goods.FindRef(TEXT("qa-notebook"))==2&&
            C->Snapshot().outfit==2&&FMath::Abs(Geo.X-Data->GetNumberField(TEXT("lat")))<.000003&&
            FMath::Abs(Geo.Y-Data->GetNumberField(TEXT("lon")))<.000003;
        UE_LOG(LogTemp,Display,TEXT("NightRelay profile QA restore | pass %d | slot %d | %.8f %.8f"),Good,ProfileSlot,Geo.X,Geo.Y);
        Step=-1;bExitSaveDone=true;FPlatformMisc::RequestExit(false);return;
    }
    if(Step==0&&CaptureSaveAnchor()&&!Data){
        auto CheckBag=GM->ReadBag(*C);CheckBag.Credits=387;CheckBag.Drinks=2;CheckBag.Meals=1;
        CheckBag.Goods.Add(TEXT("qa-notebook"),2);GM->ApplyBag(*C,CheckBag);
        auto Gear=C->Snapshot();Gear.outfit=2;C->Restore(Gear);Step=1;
    }else if(Step==1&&Data&&Data->GetStringField(TEXT("reason"))==TEXT("auto")){
        FirstStamp=Data->GetStringField(TEXT("savedAt"));Step=2;
        UE_LOG(LogTemp,Display,TEXT("NightRelay profile QA first autosave | slot %d"),ProfileSlot);
    }else if(Step==2&&Data&&FirstStamp!=Data->GetStringField(TEXT("savedAt"))){
        Initial=FVector2D(Data->GetNumberField(TEXT("lat")),Data->GetNumberField(TEXT("lon")));Step=3;
    }else if(Step==3){
        const auto Geo=GM->GeographicPosition(C->GetActorLocation());
        if(FVector2D::Distance(Initial,Geo)>.000022){
            SaveProfileOnExit();
            const bool Good=bExitSaveDone;
            UE_LOG(LogTemp,Display,TEXT("NightRelay profile QA moved then exit | pass %d | slot %d | %.8f %.8f -> %.8f %.8f"),Good,ProfileSlot,Initial.X,Initial.Y,Geo.X,Geo.Y);
            Step=-1;FPlatformMisc::RequestExit(false);
        }else{
            const double Phase=FMath::Fmod(FPlatformTime::Seconds()-Start,6.);
            const FVector Dir=Phase<1.5?FVector(1,0,0):Phase<3.?FVector(0,1,0):Phase<4.5?FVector(-1,0,0):FVector(0,-1,0);
            C->AddMovementInput(Dir,1.,true);
        }
    }
}
#endif
