#pragma once
#include "CoreMinimal.h"
#include "NRCharacter.h"
#include "NRTransitRuntime.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Engine/World.h"
#include "HAL/PlatformTime.h"
#include "HAL/PlatformMisc.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonSerializer.h"
#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include <cmath>
// Civilians stay on observed footways. A responding unit can arrive on
// reachable ground when the current tile has no pedestrian network.
class FNRPedestrianRuntime {
    struct FAgent {TWeakObjectPtr<ANRCharacter> Walker;FVector End;bool Police=false; double Contact=0; FVector Start=FVector::ZeroVector;};
    TArray<FAgent> Agents;FString Active;double NextSpawn=0;
public:
    void VisitOnFoot(TFunctionRef<void(ANRCharacter*)> Visit)const{
        for(const auto& A:Agents)if(auto* C=A.Walker.Get())if(!C->IsTransitManaged())Visit(C);
    }
    TArray<ANRCharacter*> Walkers()const{TArray<ANRCharacter*> R;for(const auto& A:Agents)if(auto* C=A.Walker.Get())if(!A.Police)R.Add(C);return R;}
    void Clear(){for(auto& A:Agents)if(auto* C=A.Walker.Get())C->Destroy();Agents.Reset();Active.Empty();NextSpawn=0;}
    void Tick(UWorld* W,APawn* Player,const FString& File,double Span,int32 X,int32 Y,const TArray<FNRTransitRuntime::FMarker>& Destinations,TFunctionRef<bool(const FVector2D&,FVector&)> Project){
        if(!W||!Player||FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_NPC"))!=TEXT("1")){if(Agents.Num())Clear();return;}
        if(File!=Active){Active=File;NextSpawn=0;}const FVector PP=Player->GetActorLocation();auto* PlayerCharacter=Cast<ANRCharacter>(Player);const bool Alert=PlayerCharacter&&PlayerCharacter->Heat().Stars()>0;
        for(int32 I=Agents.Num()-1;I>=0;--I){
            auto& Agent=Agents[I];auto* C=Agent.Walker.Get();
            if(C&&C->IsTransitManaged())continue;
            if(!C||(Agent.Police&&!Alert)||FVector::Dist2D(PP,C->GetActorLocation())>10000){
                if(C)C->Destroy();Agents.RemoveAt(I);continue;
            }
            if(C->Gear().health<=0){C->RecoverMagazine(PlayerCharacter);continue;}
            const FVector P=C->GetActorLocation();const double Range=FVector::Dist2D(PP,P);
            auto* Move=C->GetCharacterMovement();FVector Dir=Agent.End-P;
            if(Agent.Police){
                bool Seen=false;
                if(Alert&&PlayerCharacter->Gear().health>0&&Range<5800.){
                    FHitResult Sight;FCollisionQueryParams SQ(SCENE_QUERY_STAT(NRPoliceSight),true,C);
                    SQ.AddIgnoredActor(Player);
                    Seen=!W->LineTraceSingleByChannel(Sight,P+FVector(0,0,46),PP+FVector(0,0,18),ECC_Visibility,SQ);
                }
                C->Engage(PlayerCharacter,Seen);
                if(Seen){
                    PlayerCharacter->ObservePolice();Move->MaxWalkSpeed=355.f;Dir=PP-P;
                    if(PlayerCharacter->IsThreat()&&Range>235.&&Range<2300.){
                        Move->MaxWalkSpeed=160.f;
                        const FVector Across=FVector::CrossProduct(FVector::UpVector,Dir.GetSafeNormal2D());
                        const double Strafe=FMath::Sin(W->GetTimeSeconds()*1.34+I*2.);
                        Dir=Across*(Strafe*430.)-Dir.GetSafeNormal2D()*(Range<610.?620.:0.);
                    }
                    if(Range<180&&Player->GetVelocity().Size2D()<100){
                        Agent.Contact+=W->GetDeltaSeconds();
                        if(Agent.Contact>=3.){PlayerCharacter->ResolveArrest();Agent.Contact=0;}
                    }else Agent.Contact=0;
                }else Agent.Contact=0;
            }else{
                const bool Flee=C->FleeDirection(Dir);
                Move->MaxWalkSpeed=Flee?430.f:126.f;
                if(!Flee&&Dir.Size2D()<100.){Swap(Agent.Start,Agent.End);Dir=Agent.End-P;}
            }
            Dir.Z=0;
            if(Dir.Size()<100){Move->StopMovementImmediately();continue;}
            Dir.Normalize();
            if(C->InWater()){C->AddMovementInput(Dir,1.f,true);continue;}
            if(!Move->IsMovingOnGround())continue;
            FCollisionQueryParams Q(SCENE_QUERY_STAT(NRWalk),true,C);
            bool Moving=false;
            for(double Turn:{0.,42.,-42.,82.,-82.}){
                const FVector Step=Dir.RotateAngleAxis(Turn,FVector::UpVector),At=P+Step*94.;
                FHitResult Hit;
                if(W->SweepSingleByChannel(Hit,P,At,FQuat::Identity,ECC_Pawn,FCollisionShape::MakeSphere(32),Q)
                    ||!W->LineTraceSingleByChannel(Hit,At+FVector(0,0,50),At-FVector(0,0,180),ECC_Visibility,Q)
                    ||Hit.ImpactNormal.Z<.78||FMath::Abs((P.Z-C->GetCapsuleComponent()->GetScaledCapsuleHalfHeight())-Hit.ImpactPoint.Z)>36.)continue;
                C->AddMovementInput(Step,1.f,true);Moving=true;break;
            }
            if(!Moving)Move->StopMovementImmediately();
        }
        const double Now=FPlatformTime::Seconds();int32 Responders=0;
        for(const auto& Agent:Agents)if(Agent.Police&&Agent.Walker.IsValid()&&Agent.Walker->Gear().health>0)Responders++;
        const bool Dispatch=Alert&&Responders<FMath::Clamp(PlayerCharacter->Heat().Stars(),1,3);
        if(Now<NextSpawn||(!Dispatch&&Agents.Num()>=3))return;
        NextSpawn=Now+(Dispatch?4.:12.);
        bool HasPolice=false;
        if(Dispatch){
            // Keep response independent of the delayed mobility download.
            FCollisionQueryParams Query(SCENE_QUERY_STAT(NRResponse),true,Player);
            for(int K=0;K<18;K++){
                const auto Dir=FVector::ForwardVector.RotateAngleAxis(25.+K*137.5+Responders*71.,FVector::UpVector);
                FVector Site=PP+Dir*(1570.+(K%5)*410.);
                FHitResult Floor,Sight;
                if(!W->LineTraceSingleByChannel(Floor,Site+FVector(0,0,260),Site-FVector(0,0,460),ECC_Pawn,Query)
                    ||Floor.ImpactNormal.Z<.89||Cast<APawn>(Floor.GetActor()))continue;
                Site=Floor.ImpactPoint+FVector(0,0,102);
                if(FMath::Abs(Site.Z-PP.Z)>220.||W->LineTraceSingleByChannel(Sight,Site,PP,ECC_Visibility,Query))continue;
                bool Near=false;for(const auto& A:Agents)if(A.Walker.IsValid()&&FVector::DistSquared(Site,A.Walker->GetActorLocation())<450.*450.)Near=true;
                if(Near)continue;
                FActorSpawnParameters Params;Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::DontSpawnIfColliding;
                auto* Unit=W->SpawnActor<ANRCharacter>(ANRCharacter::StaticClass(),Site,(-Dir).Rotation(),Params);
                if(Unit){Unit->SetPolicePreview();Agents.Add({Unit,PP,true,0.,Site});return;}
            }
        }
        if(IFileManager::Get().FileSize(*File)<=0||IFileManager::Get().FileSize(*File)>24*1024*1024)return;
        FString Text;TSharedPtr<FJsonObject> Doc;
        if(!FFileHelper::LoadFileToString(Text,*File)||!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),Doc)||!Doc.IsValid())return;
        const TArray<TSharedPtr<FJsonValue>>* Entries=nullptr;if(!Doc->TryGetArrayField(TEXT("links"),Entries))return;
        auto Point=[&](const TSharedPtr<FJsonValue>& Value,FVector& Out){const TArray<TSharedPtr<FJsonValue>>* A=nullptr;double Lon=0,Lat=0;if(!Value.IsValid()||!Value->TryGetArray(A)||A->Num()!=2||!(*A)[0]->TryGetNumber(Lon)||!(*A)[1]->TryGetNumber(Lat)||!FMath::IsFinite(Lat)||!FMath::IsFinite(Lon)||FMath::Abs(Lat)>85||FMath::Abs(Lon)>180)return false;if(!Project(FVector2D(Lat,Lon),Out))return false;Out.Z=PP.Z;return true;};
        for(const auto& V:*Entries){if((Dispatch&&HasPolice)||(!Dispatch&&Agents.Num()>=3))break;const TSharedPtr<FJsonObject>* O=nullptr;bool Preview=false;const TArray<TSharedPtr<FJsonValue>>* Shape=nullptr;if(!V.IsValid()||!V->TryGetObject(O)||!O||!O->IsValid()||!(*O)->TryGetBoolField(TEXT("walkPreview"),Preview)||!Preview||!(*O)->TryGetArrayField(TEXT("shape"),Shape)||Shape->Num()<2)continue;FVector A,B;if(!Point((*Shape)[0],A)||!Point((*Shape)[1],B))continue;double NearA=TNumericLimits<double>::Max(),NearB=TNumericLimits<double>::Max();for(const auto& Dest:Destinations){if(Dest.Mode!=TEXT("stop")&&Dest.Mode!=TEXT("airport"))continue;FVector Site;if(!Project(Dest.Geo,Site))continue;NearA=FMath::Min(NearA,FVector::Dist2D(A,Site));NearB=FMath::Min(NearB,FVector::Dist2D(B,Site));}if(Dispatch){if(FVector::Dist2D(A,PP)<FVector::Dist2D(B,PP))Swap(A,B);}else if(NearA<NearB&&NearA<25000.)Swap(A,B);FVector Dir=B-A;Dir.Z=0;double Len=Dir.Size();if(Len<800||Len>6000||FVector::Dist2D(A,PP)<1200||FVector::Dist2D(A,PP)>7000)continue;Dir.Normalize();A+=Dir*200;B-=Dir*200;
            bool Taken=false;for(const auto& Agent:Agents)if(FVector::Dist2D(Agent.Start,A)<240.||FVector::Dist2D(Agent.End,A)<240.)Taken=true;
            if(Taken)continue;
            FHitResult Hit;FCollisionQueryParams Q(SCENE_QUERY_STAT(NRWalkSpawn),true,Player);bool Valid=true;double Prev=0;for(double S=0;S<=Len-400.;S+=100){FVector P=A+Dir*S;if(!W->LineTraceSingleByChannel(Hit,P+FVector(0,0,1000),P-FVector(0,0,1000),ECC_Visibility,Q)||Hit.ImpactNormal.Z<.85||(S>0&&FMath::Abs(Hit.ImpactPoint.Z-Prev)>35)){Valid=false;break;}Prev=Hit.ImpactPoint.Z;if(S==0)A.Z=Prev+100;}if(!Valid)continue;FActorSpawnParameters Params;Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::DontSpawnIfColliding;auto* C=W->SpawnActor<ANRCharacter>(ANRCharacter::StaticClass(),A,Dir.Rotation(),Params);if(!C)continue;if(Dispatch){C->SetPolicePreview();HasPolice=true;}else C->SetNPCPreview();Agents.Add({C,B,Dispatch,0.,A});}
    }
};
