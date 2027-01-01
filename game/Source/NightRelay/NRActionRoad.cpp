#include "NRActionRoad.h"
#include "NRAudio.h"
#include "NRGameMode.h"
#include "NRCharacter.h"
#include "NRVehicleController.h"
#include "NRPlayerRoadPawn.h"
#include "NRPathMath.h"
#include "NRTrafficMath.h"
#include "NRForwardOnlyDrive.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformTime.h"
#include "HAL/PlatformMisc.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "Misc/FileHelper.h"
#include "Misc/ConfigCacheIni.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonSerializer.h"
#include "Components/TextRenderComponent.h"
#include "Components/PointLightComponent.h"
#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#if NR_WITH_CHAOS
#include "WheeledVehiclePawn.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "UObject/SoftObjectPath.h"
#endif
void FNRActionRoad::ClearAgent(Agent& A){if(auto* P=A.Car.Get())P->Destroy();A=Agent{};}
void FNRActionRoad::StopRequest(){if(Proc.IsValid()){if(FPlatformProcess::IsProcRunning(Proc))FPlatformProcess::TerminateProc(Proc,true);FPlatformProcess::CloseProc(Proc);Proc=FProcHandle();}if(!Result.IsEmpty())IFileManager::Get().Delete(*Result);Result.Empty();}
void FNRActionRoad::Clear(){StopRequest();ClearAgent(Police);CancelRace();Retry=0;}
void FNRActionRoad::CancelRace(){ClearAgent(Racer);bRace=false;RaceElapsed=0;}
bool FNRActionRoad::Spawn(ANRGameMode* GM,Agent& A,const TArray<FVector>& Path,bool IsPolice,double Z){
#if NR_WITH_CHAOS
    if(Path.Num()<2)return false;FString ClassPath;if(GConfig){if(IsPolice)GConfig->GetString(TEXT("NightRelay.Vehicle"),TEXT("PolicePawnClass"),ClassPath,GGameIni);else GConfig->GetString(TEXT("NightRelay.Vehicle"),TEXT("RacePawnClass"),ClassPath,GGameIni);if(ClassPath.IsEmpty())GConfig->GetString(TEXT("NightRelay.Vehicle"),TEXT("PawnClass"),ClassPath,GGameIni);}auto* Cls=ClassPath.IsEmpty()?nullptr:FSoftClassPath(ClassPath).TryLoadClass<AWheeledVehiclePawn>();if(!Cls)return false;
    auto* W=GM->GetWorld();FVector At=Path[0];At.Z=Z;FVector Dir=(Path[1]-Path[0]).GetSafeNormal2D();if(Dir.IsNearlyZero())return false;FHitResult H;FCollisionQueryParams Q(SCENE_QUERY_STAT(NRActionSpawn),true);for(int I=0;I<4;++I){FVector P=At+Dir*I*150.;if(!W->LineTraceSingleByChannel(H,P+FVector(0,0,800),P-FVector(0,0,1200),ECC_Visibility,Q)||H.ImpactNormal.Z<.9)return false;if(I==0)At.Z=H.ImpactPoint.Z+90.;else if(FMath::Abs(H.ImpactPoint.Z-(At.Z-90.))>70)return false;}
    FTransform T(Dir.Rotation(),At);auto* Car=W->SpawnActorDeferred<AWheeledVehiclePawn>(Cls,T,nullptr,nullptr,ESpawnActorCollisionHandlingMethod::DontSpawnIfColliding);if(!Car)return false;Car->AutoPossessPlayer=EAutoReceiveInput::Disabled;Car->AutoPossessAI=EAutoPossessAI::Disabled;Car->FinishSpawning(T);auto* M=Cast<UChaosWheeledVehicleMovementComponent>(Car->GetVehicleMovement());bool Rig=M&&Car->GetMesh()&&Car->GetMesh()->GetSkeletalMeshAsset()&&Car->GetMesh()->GetPhysicsAsset()&&M->GetNumWheels()>=4;if(Rig)for(const auto& Wheel:M->WheelSetups)if(!Wheel.WheelClass||Car->GetMesh()->GetBoneIndex(Wheel.BoneName)==INDEX_NONE)Rig=false;if(!Rig){Car->Destroy();return false;}NRForwardOnlyDrive::Configure(*M);M->SetHandbrakeInput(false);auto* Label=NewObject<UTextRenderComponent>(Car);Car->AddInstanceComponent(Label);Label->SetupAttachment(Car->GetRootComponent());Label->SetRelativeLocation(FVector(0,0,200));Label->SetText(FText::FromString(IsPolice?TEXT("POLICE"):TEXT("RIVAL")));Label->SetHorizontalAlignment(EHTA_Center);Label->SetWorldSize(35);Label->SetTextRenderColor(IsPolice?FColor::Cyan:FColor::Yellow);Label->RegisterComponent();if(IsPolice){auto Light=[&](double Side,FColor Color){auto* L=NewObject<UPointLightComponent>(Car);Car->AddInstanceComponent(L);L->SetupAttachment(Car->GetRootComponent());L->SetRelativeLocation(FVector(0,Side,155));L->SetLightColor(FLinearColor(Color));L->SetIntensity(14000);L->SetAttenuationRadius(900);L->RegisterComponent();return L;};A.Red=Light(-45,FColor::Red);A.Blue=Light(45,FColor::Blue);}A.Car=Car;A.Path=Path;A.Next=0;return true;
#else
    return false;
#endif
}
void FNRActionRoad::Drive(ANRGameMode* GM,Agent& A,double Speed,double D){
#if NR_WITH_CHAOS
    auto* Car=Cast<AWheeledVehiclePawn>(A.Car.Get());if(!Car)return;auto* M=Cast<UChaosWheeledVehicleMovementComponent>(Car->GetVehicleMovement());if(!M)return;const FVector P=Car->GetActorLocation();while(A.Path.IsValidIndex(A.Next)&&FVector::Dist2D(P,A.Path[A.Next])<=800.)++A.Next;if(A.Next>=A.Path.Num()){NRForwardOnlyDrive::Apply(*M,M->GetForwardSpeed()/100.,0.,.35f,1.f,.3,.15);return;}FVector Dir=A.Path[A.Next]-P;Dir.Z=0;const FVector H=Car->GetActorForwardVector(),F=Dir.GetSafeNormal();const double S=Car->GetVelocity().Size()/100.,Dist=Dir.Size();const double Reach=FMath::Min(Dist,FMath::Clamp(S*S/4.+3.,3.,18.)*100.);FHitResult Hit;FCollisionQueryParams Q(SCENE_QUERY_STAT(NRActionDrive),true,Car);bool Block=GM->GetWorld()->SweepSingleByChannel(Hit,P,P+F*Reach,FQuat::Identity,ECC_Visibility,FCollisionShape::MakeSphere(95),Q);for(double J=FMath::Min(Reach,200.);!Block&&J>0&&J<=Reach;J+=200.){FVector B=P+F*J;Block=!GM->GetWorld()->LineTraceSingleByChannel(Hit,B+FVector(0,0,100),B-FVector(0,0,280),ECC_Visibility,Q)||Hit.ImpactNormal.Z<.85||FMath::Abs(P.Z-Hit.ImpactPoint.Z)>180;}double Limit=Speed;if(A.Next>0&&A.Next+1<A.Path.Num()){auto U=A.Path[A.Next-1],V=A.Path[A.Next],W=A.Path[A.Next+1];Limit=NRPathMath::CornerSpeed({U.X,U.Y},{V.X,V.Y},{W.X,W.Y},Limit);}if(A.Next==A.Path.Num()-1)Limit=FMath::Min(Limit,NRTrafficMath::StopSpeed(FMath::Max(0.,Dist/100.-4.),Speed));if(Block||FVector::DotProduct(H,F)<.1)Limit=0;M->SetSteeringInput(float(NRPathMath::Steering({H.X,H.Y},{F.X,F.Y})));NRForwardOnlyDrive::Apply(*M,FVector::DotProduct(Car->GetVelocity(),F)/100.,Limit,.35f,.9f,.3,.15);
#endif
}
bool FNRActionRoad::StartRace(ANRGameMode* GM,const TArray<FVector2D>& Points,APawn* Player){CancelRace();if(!GM||!Player||Points.Num()<2||Points.Num()>10000)return false;TArray<FVector> Route;for(const auto& Geo:Points){FVector P;if(!GM->LocalPosition(Geo,P))return false;Route.Add(P);}if(FVector::Dist2D(Route[0],Player->GetActorLocation())>1800)return false;if(!Spawn(GM,Racer,Route,false,Player->GetActorLocation().Z))return false;bRace=true;return true;}
void FNRActionRoad::Tick(ANRGameMode* GM,APlayerController* PC,float D){if(!GM||!PC||!PC->GetPawn()||!GM->GroundGameplayReady()){Clear();return;}if(GM->IsMapBusy()){Clear();return;}APawn* Player=PC->GetPawn();if(bRace){if(!Racer.Car.IsValid()){CancelRace();}else{RaceElapsed+=FMath::Clamp(double(D),0.,.25);Drive(GM,Racer,8.,D);if(Racer.Next>=Racer.Path.Num()&&Racer.FinishedAt<0)Racer.FinishedAt=RaceElapsed;}}
#if !NR_WITH_CHAOS
    {
        auto* VC=Cast<ANRVehicleController>(PC);auto* C=VC?VC->GameplayCharacter():Cast<ANRCharacter>(Player);
        if(!C||C->Heat().Stars()==0){if(Police.Car.IsValid())ClearAgent(Police);return;}
        const double Now=FPlatformTime::Seconds();const FVector P=Player->GetActorLocation();
        if(Police.Car.IsValid()&&FVector::Dist2D(Police.Car->GetActorLocation(),P)>22000.)ClearAgent(Police);
        if(!Police.Car.IsValid()&&Now>=Retry){
            Retry=Now+4.;
            FCollisionQueryParams Q(SCENE_QUERY_STAT(NRPatrolSpawn),true,Player);
            for(int32 K=0;K<10;++K){
                const FVector Dir=FVector::ForwardVector.RotateAngleAxis(36.f*K+FMath::FRandRange(0.f,20.f),FVector::UpVector);
                FVector Site=P+Dir*FMath::FRandRange(3200.f,5200.f);
                FHitResult H;
                if(GM->GetWorld()->LineTraceSingleByChannel(H,Site+FVector(0,0,800),Site-FVector(0,0,1200),ECC_Visibility,Q)&&H.ImpactNormal.Z>=.85){
                    Site.Z=H.ImpactPoint.Z+70.;
                    FActorSpawnParameters SP;SP.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButDontSpawnIfColliding;
                    auto* Patrol=GM->GetWorld()->SpawnActor<ANRPlayerRoadPawn>(ANRPlayerRoadPawn::StaticClass(),Site,(P-Site).GetSafeNormal2D().Rotation(),SP);
                    if(Patrol){
                        Patrol->SetModelKey(TEXT("Patrol"));
                        Patrol->SetActorEnableCollision(true);
                        auto Light=[&](double Side,FColor Color){auto* L=NewObject<UPointLightComponent>(Patrol);Patrol->AddInstanceComponent(L);L->SetupAttachment(Patrol->GetRootComponent());L->SetRelativeLocation(FVector(0,Side,155));L->SetLightColor(FLinearColor(Color));L->SetIntensity(18000);L->SetAttenuationRadius(1100);L->RegisterComponent();return L;};
                        Police.Red=Light(-42,FColor::Red);Police.Blue=Light(42,FColor::Blue);
                        Police.Car=Patrol;
                        break;
                    }
                }
            }
        }
        if(auto* Patrol=Police.Car.Get()){
            const FVector Cur=Patrol->GetActorLocation();
            FVector ToP=P-Cur;ToP.Z=0.;
            const double Dist=ToP.Size();
            const double ChaseSpeed=FMath::Clamp(520.+C->Heat().Stars()*130.,550.,1200.);
            if(Dist>360.){
                const FVector Dir=ToP.GetSafeNormal();
                const FVector NextXY=Cur+Dir*FMath::Min(Dist-280.,ChaseSpeed*FMath::Clamp(double(D),0.,.08));
                FHitResult H;FCollisionQueryParams Q(SCENE_QUERY_STAT(NRPatrolMove),true,Patrol);Q.AddIgnoredActor(Player);
                if(GM->GetWorld()->LineTraceSingleByChannel(H,NextXY+FVector(0,0,220),NextXY-FVector(0,0,340),ECC_Visibility,Q)&&H.ImpactNormal.Z>=.72){
                    Patrol->SetActorLocationAndRotation(FVector(NextXY.X,NextXY.Y,H.ImpactPoint.Z+70.),FMath::RInterpTo(Patrol->GetActorRotation(),Dir.Rotation(),D,3.5f));
                }
            }
            const bool Flash=FMath::Fmod(Now,.5)<.25;
            if(Police.Red.IsValid())Police.Red->SetVisibility(Flash);
            if(Police.Blue.IsValid())Police.Blue->SetVisibility(!Flash);
            static double NextSirenAt=0.;static int32 SirenPhase=0;
            if(Now>=NextSirenAt&&Dist<7500.){NextSirenAt=Now+1.05;NRAudio::PlayPoliceSiren(GM,GM->GetWorld(),Cur,SirenPhase++);}
            if(Dist<3600.){
                FHitResult Hit;FCollisionQueryParams Q(SCENE_QUERY_STAT(NRPatrolSight),true,Patrol);Q.AddIgnoredActor(Player);
                if(!GM->GetWorld()->LineTraceSingleByChannel(Hit,Cur+FVector(0,0,120),P+FVector(0,0,80),ECC_Visibility,Q))C->ObservePolice();
            }
        }
    }
#endif
#if NR_WITH_CHAOS && PLATFORM_DESKTOP
    auto* VC=Cast<ANRVehicleController>(PC);auto* C=VC?VC->GameplayCharacter():Cast<ANRCharacter>(Player);if(!C||C->Heat().Stars()==0){if(Police.Car.IsValid())ClearAgent(Police);if(Proc.IsValid())StopRequest();return;}const double Now=FPlatformTime::Seconds();const FVector P=Player->GetActorLocation();const auto Goal=GM->GeographicPosition(P);if(Police.Car.IsValid()&&FVector::Dist2D(Police.Car->GetActorLocation(),P)>18000)ClearAgent(Police);if(Police.Car.IsValid()){Drive(GM,Police,6.+C->Heat().Stars(),D);const bool Flash=FMath::Fmod(Now,.6)<.3;if(Police.Red.IsValid())Police.Red->SetVisibility(Flash);if(Police.Blue.IsValid())Police.Blue->SetVisibility(!Flash);static double NextSirenAt=0.;static int32 SirenPhase=0;if(Now>=NextSirenAt){NextSirenAt=Now+1.05;NRAudio::PlayPoliceSiren(GM,GM->GetWorld(),Police.Car->GetActorLocation(),SirenPhase++);}if(FVector::Dist2D(Police.Car->GetActorLocation(),P)<3500){FHitResult Hit;FCollisionQueryParams Q(SCENE_QUERY_STAT(NRPoliceObserve),true,Police.Car.Get());Q.AddIgnoredActor(Player);if(!GM->GetWorld()->LineTraceSingleByChannel(Hit,Police.Car->GetActorLocation()+FVector(0,0,120),P+FVector(0,0,80),ECC_Visibility,Q))C->ObservePolice();}}
    if(Proc.IsValid()){if(FPlatformProcess::IsProcRunning(Proc)&&Now-Requested<20)return;const FString File=Result;FString Text;TSharedPtr<FJsonObject> O;const TSharedPtr<FJsonObject>* Route=nullptr;const TArray<TSharedPtr<FJsonValue>>* Points=nullptr;TArray<FVector> Path;if(IFileManager::Get().FileSize(*File)>0&&IFileManager::Get().FileSize(*File)<1024*1024&&FFileHelper::LoadFileToString(Text,*File)&&FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),O)&&O.IsValid()&&O->TryGetObjectField(TEXT("route"),Route)&&Route&&Route->IsValid()&&(*Route)->TryGetArrayField(TEXT("points"),Points)&&Points->Num()>=2&&Points->Num()<10000){for(const auto& V:*Points){const TArray<TSharedPtr<FJsonValue>>* A=nullptr;double Lat=0,Lon=0;FVector Pos;if(!V.IsValid()||!V->TryGetArray(A)||A->Num()!=2||!(*A)[0]->TryGetNumber(Lon)||!(*A)[1]->TryGetNumber(Lat)||!GM->LocalPosition(FVector2D(Lat,Lon),Pos)){Path.Reset();break;}Path.Add(Pos);}}StopRequest();if(Path.Num()>=2){if(Police.Car.IsValid()){if(FVector::Dist2D(Police.Car->GetActorLocation(),Path[0])<4000){Police.Path=MoveTemp(Path);Police.Next=0;}}else if(FVector::Dist2D(P,Path[0])>=2500&&FVector::Dist2D(P,Path[0])<15000)Spawn(GM,Police,Path,true,P.Z);}Retry=Now+5.;}
    if(Now<Retry)return;const FString Node=FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_NODE")),Script=FPaths::Combine(FPaths::GetPath(FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_MAP_WORKER"))),TEXT("pursuit-route.mjs"));Retry=Now+8.;if(!FPaths::FileExists(Node)||!FPaths::FileExists(Script))return;const FString Id=FGuid::NewGuid().ToString(EGuidFormats::Digits);const FVector2D Start=Police.Car.IsValid()?GM->GeographicPosition(Police.Car->GetActorLocation()):Goal;const FString Dir=FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_WORLD_DIR"));if(Dir.IsEmpty())return;Result=FPaths::Combine(Dir,TEXT("runtime"),Id+TEXT(".pursuit.json"));const FString Args=FString::Printf(TEXT("\"%s\" %.8f %.8f %.8f %.8f %s %s"),*Script,Start.X,Start.Y,Goal.X,Goal.Y,*Id,Police.Car.IsValid()?TEXT("follow"):TEXT("dispatch"));Proc=FPlatformProcess::CreateProc(*Node,*Args,false,true,true,nullptr,0,nullptr,nullptr);Requested=Now;
#endif
}
