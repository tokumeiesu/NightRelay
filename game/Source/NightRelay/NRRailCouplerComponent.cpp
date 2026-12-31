#include "NRRailCouplerComponent.h"
#include "Components/PrimitiveComponent.h"
#include "PhysicsEngine/PhysicsConstraintComponent.h"
#include "GameFramework/Actor.h"
bool UNRRailCouplerComponent::ConnectRailBodies(UPrimitiveComponent* Leading,UPrimitiveComponent* Following,FVector LeadingAnchor,FVector FollowingAnchor){
    if(!GetOwner()||!IsValid(Leading)||!IsValid(Following)||Leading==Following||Leading->GetOwner()==Following->GetOwner()||!Leading->IsSimulatingPhysics()||!Following->IsSimulatingPhysics()||LeadingAnchor.ContainsNaN()||FollowingAnchor.ContainsNaN()||FVector::Dist(LeadingAnchor,FollowingAnchor)>35||FVector::Dist(LeadingAnchor,Leading->GetComponentLocation())>2000||FVector::Dist(FollowingAnchor,Following->GetComponentLocation())>2000||FVector::DotProduct(Leading->GetForwardVector(),Following->GetForwardVector())<.7)return false;
    if(IsValid(Coupling))return false;
    Coupling=NewObject<UPhysicsConstraintComponent>(GetOwner());if(!Coupling)return false;GetOwner()->AddInstanceComponent(Coupling);Coupling->RegisterComponent();Coupling->SetWorldLocationAndRotation((LeadingAnchor+FollowingAnchor)*.5,Leading->GetComponentRotation());Coupling->SetDisableCollision(true);
    Coupling->SetLinearXLimit(LCM_Limited,15.f);Coupling->SetLinearYLimit(LCM_Locked,0);Coupling->SetLinearZLimit(LCM_Locked,0);
    Coupling->SetAngularSwing1Limit(ACM_Limited,25.f);Coupling->SetAngularSwing2Limit(ACM_Limited,12.f);Coupling->SetAngularTwistLimit(ACM_Limited,8.f);Coupling->SetConstrainedComponents(Leading,NAME_None,Following,NAME_None);return true;
}
void UNRRailCouplerComponent::DisconnectRailBodies(){if(IsValid(Coupling)){Coupling->BreakConstraint();Coupling->DestroyComponent();}Coupling=nullptr;}
void UNRRailCouplerComponent::EndPlay(const EEndPlayReason::Type Reason){DisconnectRailBodies();Super::EndPlay(Reason);}
