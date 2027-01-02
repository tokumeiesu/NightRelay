#pragma once
#include "CoreMinimal.h"
#include "Engine/EngineTypes.h"
class AActor;
class USceneComponent;
class UBoxComponent;
class UStaticMeshComponent;
class USkeletalMeshComponent;
class UProceduralMeshComponent;

// Cut volumes use the reference component's coordinates. Residue is sent to
// the specified pivot's closed transform. A null pivot discards only the
// clipped region (e.g. a new pair of powered coach leaves will fill the bay).
namespace NRPanel {
// Optional Chaos vehicles retain their original skeleton, physics and wheel
// animation. A matching skin with a moving panel is shown only at rest.
struct FVehicleOverlay {
    TWeakObjectPtr<USkeletalMeshComponent> Body;
    TWeakObjectPtr<USceneComponent> Skin,Leaf,Grip;
    TArray<TWeakObjectPtr<UBoxComponent>> Guards;
    FVector Outside=FVector::ZeroVector,Hinge=FVector::ZeroVector,Chair=FVector::ZeroVector;
    double GroundZ=0.,Span=0.,Stroke=0.;
    bool Sliding=false,Active=false;
    ECollisionResponse Pawn=ECR_Block,Visibility=ECR_Block;
    void Show(bool On);
};
TSharedPtr<FVehicleOverlay> Prepare(USkeletalMeshComponent* Body,bool Shuttle);
USceneComponent* FactoryDoor(AActor* Vehicle);
struct FOpening {FBox Box;USceneComponent* Pivot=nullptr;};
bool Separate(UProceduralMeshComponent* Mesh,USceneComponent* Reference,const TArray<FOpening>& Ports);
bool Separate(const TArray<UStaticMeshComponent*>& Bodies,USceneComponent* Reference,const TArray<FOpening>& Ports);
UBoxComponent* Block(USceneComponent* Parent,FVector Center,FVector Extent,bool Physics=false);
}
