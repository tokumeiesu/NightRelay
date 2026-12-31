#include "NRVehicleImpact.h"
#include "NRBreakage.h"
#include "Components/PrimitiveComponent.h"
#include "GameFramework/Actor.h"
#include "Engine/World.h"

UNRVehicleImpact::UNRVehicleImpact(){
    PrimaryComponentTick.bCanEverTick=true;
    PrimaryComponentTick.TickGroup=TG_PostPhysics;
    bAutoActivate=true;
}
void UNRVehicleImpact::Attach(UPrimitiveComponent* Body,bool Bus){
    if(!Body||!Body->GetOwner()||Body->GetOwner()->FindComponentByClass<UNRVehicleImpact>())return;
    AActor* Vehicle=Body->GetOwner();
    auto* Adapter=NewObject<UNRVehicleImpact>(Vehicle);
    Adapter->Shell=Body;
    const auto Bounds=Body->CalcBounds(FTransform::Identity);
    const auto Scale=Body->GetComponentScale().GetAbs();
    const auto Size=Scale*Bounds.BoxExtent;
    Adapter->Extent=FVector(FMath::Clamp(Size.X,Bus?410.:133.,Bus?770.:328.),
                           FMath::Clamp(Size.Y,70.,Bus?150.:123.),FMath::Clamp(Size.Z,51.,Bus?182.:95.));
    Adapter->LocalCenter=Bounds.Origin;
    Adapter->Previous=Body->GetComponentTransform().TransformPosition(Bounds.Origin);
    Adapter->Velocity=Vehicle->GetVelocity();
    Vehicle->AddInstanceComponent(Adapter);Adapter->RegisterComponent();
    Body->SetNotifyRigidBodyCollision(true);
    Body->OnComponentHit.AddUniqueDynamic(Adapter,&UNRVehicleImpact::Contact);
}
void UNRVehicleImpact::Contact(UPrimitiveComponent* Sender,AActor* Other,UPrimitiveComponent* Body,FVector NormalImpulse,const FHitResult& Hit){
    if(!Body||Body==Sender||Other==GetOwner()||!Hit.bBlockingHit||FMath::Abs(Hit.ImpactNormal.Z)>.72||
        Body->ComponentHasTag(TEXT("NRDriveTerrain"))||Body->ComponentHasTag(TEXT("NRRoadDeck")))return;
    const FVector Relative=Velocity-Body->GetComponentVelocity();
    const double Closing=FMath::Max(0.,-FVector::DotProduct(Relative,Hit.ImpactNormal))*.01;
    if(Closing<2.2||Impacts.Num()>=5)return;
    if(Impacts.ContainsByPredicate([Body](const FContact& C){return C.Hit.GetComponent()==Body;}))return;
    Impacts.Add(FContact{Hit,Relative.GetSafeNormal(),float(FMath::Min(850.,Closing*Closing*2.26))});
}
void UNRVehicleImpact::TickComponent(float DeltaTime,ELevelTick TickType,FActorComponentTickFunction* ThisTickFunction){
    Super::TickComponent(DeltaTime,TickType,ThisTickFunction);
    auto* Body=Shell.Get();auto* Vehicle=GetOwner();
    if(!Body||!Vehicle)return;
    const auto Transform=Body->GetComponentTransform();
    const auto Center=Transform.TransformPosition(LocalCenter);
    const auto Current=Vehicle->GetVelocity();
    const double Speed=FMath::Max(Current.Size2D(),Velocity.Size2D())*.01;
    // A geographic rebase or recovery placement is never an impact.
    if(FVector::DistSquared(Previous,Center)<=FMath::Square(80.+Speed*FMath::Min(.22,double(DeltaTime))*165.)){
        for(const auto& C:Impacts)if(C.Hit.GetComponent())NRImpact::Apply(GetWorld(),C.Hit,C.Direction,C.Strength,true);
        NRImpact::Bumper(Vehicle,Previous,Center,Transform.GetRotation(),Extent,Speed);
    }
    Impacts.Reset();Previous=Center;Velocity=Current;
}
void UNRVehicleImpact::EndPlay(const EEndPlayReason::Type Reason){
    if(auto* Body=Shell.Get())Body->OnComponentHit.RemoveDynamic(this,&UNRVehicleImpact::Contact);
    Impacts.Reset();Super::EndPlay(Reason);
}
