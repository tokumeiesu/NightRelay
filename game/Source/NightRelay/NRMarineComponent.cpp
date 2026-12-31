#include "NRMarineComponent.h"
#include "NRTransportPhysics.h"
#include "NRWaterMotion.h"
#include "Engine/World.h"
#include "Components/PrimitiveComponent.h"
#include "GameFramework/Actor.h"
UNRMarineComponent::UNRMarineComponent(){PrimaryComponentTick.bCanEverTick=true;PrimaryComponentTick.TickGroup=TG_PrePhysics;FloatOffsets={FVector(150,75,0),FVector(150,-75,0),FVector(-150,75,0),FVector(-150,-75,0)};}
void UNRMarineComponent::TickComponent(float DeltaTime,ELevelTick TickType,FActorComponentTickFunction* ThisTickFunction){Super::TickComponent(DeltaTime,TickType,ThisTickFunction);if(!bWaterVerified||!GetOwner()||FloatOffsets.Num()<1||FloatOffsets.Num()>32||!FMath::IsFinite(WaterSurfaceCm))return;
    auto* Body=Cast<UPrimitiveComponent>(GetOwner()->GetRootComponent());if(!Body||!Body->IsSimulatingPhysics())return;
    int32 Wet=0;for(const FVector Offset:FloatOffsets){if(Offset.ContainsNaN())continue;const FVector P=Body->GetComponentTransform().TransformPosition(Offset);const auto Wave=NRWaterMotion::At(P.X/100.,P.Y/100.,GetWorld()->GetTimeSeconds(),WaveAmplitudeM);double Depth=(WaterSurfaceCm-P.Z)/100.+Wave.height;if(Depth<=0)continue;double V=Body->GetPhysicsLinearVelocityAtPoint(P).Z/100.-Wave.vertical;double Force=NRTransport::Buoyancy({Depth,DisplacementM3/FloatOffsets.Num(),FullDepthM,V},WaterDensity);if(Force>0){++Wet;Body->AddForceAtLocation(FVector(0,0,Force*100.),P);}}
    if(!Wet)return;const FVector Vel=Body->GetPhysicsLinearVelocity()/100.;double Fraction=double(Wet)/FloatOffsets.Num();auto Drag=NRTransport::WaterDrag({Vel.X,Vel.Y,Vel.Z},Fraction,120.);Body->AddForce(FVector(Drag.x,Drag.y,Drag.z)*100.+Body->GetForwardVector()*FMath::Clamp(Throttle,-1.f,1.f)*MaxThrustNewtons*100.*Fraction);double Speed=FVector::DotProduct(Vel,Body->GetForwardVector());Body->AddTorqueInRadians(FVector(0,0,NRTransport::RudderMoment(Speed,Rudder,100.)*10000.*Fraction));
}
