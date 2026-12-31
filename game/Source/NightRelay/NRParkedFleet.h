#pragma once
#include "GameFramework/Pawn.h"
#include "NRStreetCars.h"
#include "NRBreakage.h"
#include "NRTrafficSight.h"
#include "Components/BoxComponent.h"
#include "CollisionQueryParams.h"
#include "Engine/World.h"

// A parked vehicle is scenery with collision. It never joins the simulated
// traffic graph. Occupancy is an artistic estimate keyed by geographic bay.
struct FNRParkedFleet {
    struct FBay{
        FIntPoint Key;
        FVector Ground;
        FQuat Pose;
        uint32 Style;
        double Scale;
    };
    struct FCar{
        TWeakObjectPtr<AActor> Actor;
        double LastSeen=0.,AbsentSince=0.;
    };
    TMap<FIntPoint,FCar> Cars;
    TArray<FBay> Candidates;
    int32 Cursor=0;
    double Next=0.;
    void Clear(){
        for(auto& Pair:Cars)if(auto* A=Pair.Value.Actor.Get())A->Destroy();
        Cars.Reset();Candidates.Reset();Next=0.;Cursor=0;
    }
    void Rebase(FVector Previous,FVector Current,double Scale){
        Candidates.Reset();Cursor=0;
        for(auto& Pair:Cars)if(auto* A=Pair.Value.Actor.Get()){
            const auto Delta=A->GetActorLocation()-Previous;
            A->SetActorLocation(Current+FVector(Delta.X*Scale,Delta.Y*Scale,Delta.Z),false,nullptr,ETeleportType::TeleportPhysics);
            Pair.Value.AbsentSince=0.;
        }
    }
    void Commit(TArray<FBay>& Source,const FVector& Focus,double Now){
        Source.Sort([&](const FBay& A,const FBay& B){
            return FVector::DistSquared2D(A.Ground,Focus)<FVector::DistSquared2D(B.Ground,Focus);
        });
        if(Source.Num()>192)Source.SetNum(192,EAllowShrinking::No);
        Candidates=MoveTemp(Source);Cursor=0;
        for(auto& Pair:Cars){
            const auto* Slot=Candidates.FindByPredicate([&](const FBay& B){return B.Key==Pair.Key;});
            if(!Slot){
                if(Pair.Value.AbsentSince<=0.)Pair.Value.AbsentSince=Now;
                continue;
            }
            Pair.Value.AbsentSince=0.;
            if(auto* A=Pair.Value.Actor.Get()){
                const auto P=Slot->Ground+Slot->Pose.GetAxisZ()*(64.*Slot->Scale);
                if(FMath::Abs(P.Z-A->GetActorLocation().Z)>2.&&FVector::DistSquared2D(A->GetActorLocation(),P)<1600.)
                    A->SetActorLocationAndRotation(P,Slot->Pose,false,nullptr,ETeleportType::TeleportPhysics);
            }
        }
    }
    void Tick(UWorld* W,APawn* Pawn,double Now){
        if(!W||!Pawn||Now<Next||(Candidates.IsEmpty()&&Cars.IsEmpty()))return;
        Next=Now+.068;
        const FNRTrafficSight Sight(W,Pawn);
        for(auto It=Cars.CreateIterator();It;++It){
            auto& State=It.Value();auto* Car=State.Actor.Get();
            if(!Car){It.RemoveCurrent();continue;}
            const double D=FVector::DistSquared2D(Car->GetActorLocation(),Sight.Driver);
            if(D<FMath::Square(4500.)||Sight.Visible(Car->GetActorLocation())||Car->WasRecentlyRendered(.4f)){
                State.LastSeen=Now;continue;
            }
            if(Now-State.LastSeen>3.&&(D>FMath::Square(17300.)||(State.AbsentSince>0.&&Now-State.AbsentSince>8.))){
                Car->Destroy();It.RemoveCurrent();
            }
        }
        if(Cars.Num()>=28||Candidates.IsEmpty())return;
        FCollisionObjectQueryParams Objects;
        Objects.AddObjectTypesToQuery(ECC_Vehicle);Objects.AddObjectTypesToQuery(ECC_Pawn);
        FCollisionQueryParams Query(SCENE_QUERY_STAT(NRBayVacancy),false);
        for(int32 Attempt=0;Attempt<FMath::Min(9,Candidates.Num());++Attempt){
            const auto& B=Candidates[Cursor];Cursor=(Cursor+1)%Candidates.Num();
            if(Cars.Contains(B.Key)||FVector::DistSquared2D(B.Ground,Sight.Driver)>FMath::Square(14900.))continue;
            const FVector Center=B.Ground+B.Pose.GetAxisZ()*(64.*B.Scale);
            if(!Sight.CanEnter(Center))continue;
            const FVector Extent(191.,88.,55.);
            const auto Box=FCollisionShape::MakeBox((Extent+FVector(12.,12.,-7.))*B.Scale);
            if(W->OverlapBlockingTestByChannel(Center,B.Pose,ECC_Visibility,Box,Query)||
               W->OverlapAnyTestByObjectType(Center,B.Pose,Objects,Box,Query))continue;
            FActorSpawnParameters Spawn;Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
            auto* Car=W->SpawnActor<AActor>(AActor::StaticClass(),Center,B.Pose.Rotator(),Spawn);
            if(!Car)continue;
            auto* Root=NewObject<UBoxComponent>(Car);Car->AddInstanceComponent(Root);Car->SetRootComponent(Root);
            Root->SetMobility(EComponentMobility::Movable);
            Root->InitBoxExtent(Extent);Root->SetCollisionProfileName(TEXT("BlockAllDynamic"));
            Root->SetCollisionObjectType(ECC_Vehicle);Root->SetGenerateOverlapEvents(false);Root->SetCanEverAffectNavigation(false);
            Root->SetWorldTransform(FTransform(B.Pose,Center,FVector(B.Scale)));
            Root->RegisterComponent();
            Car->Tags.AddUnique(TEXT("NRLotVehicle"));
            if(!FNRStreetCar::Parked(Car,Root,B.Style)){Car->Destroy();continue;}
            NRImpact::Register(Root,NRImpact::EPart::Parked);
            Cars.Add(B.Key,FCar{Car,Now,0.});return;
        }
    }
};

