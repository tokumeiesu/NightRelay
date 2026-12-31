#include "NRFlightComponent.h"
#include "NRFlightMath.h"
#include "NRTransportPhysics.h"
#include "Components/PrimitiveComponent.h"
#include "GameFramework/Actor.h"
UNRFlightComponent::UNRFlightComponent(){PrimaryComponentTick.bCanEverTick=true;PrimaryComponentTick.TickGroup=TG_PrePhysics;}
void UNRFlightComponent::SetFlightControls(float InThrottle,float Roll,float Pitch,float Yaw){if(!FMath::IsFinite(InThrottle)||!FMath::IsFinite(Roll)||!FMath::IsFinite(Pitch)||!FMath::IsFinite(Yaw))return;Throttle=FMath::Clamp(InThrottle,0.f,1.f);FlightControls=FVector(FMath::Clamp(Roll,-1.f,1.f),FMath::Clamp(Pitch,-1.f,1.f),FMath::Clamp(Yaw,-1.f,1.f));}
void UNRFlightComponent::TickComponent(float DeltaTime,ELevelTick TickType,FActorComponentTickFunction* ThisTickFunction){Super::TickComponent(DeltaTime,TickType,ThisTickFunction);if(!bFlightEnabled||!GetOwner())return;auto* Body=Cast<UPrimitiveComponent>(GetOwner()->GetRootComponent());if(!Body||!Body->IsSimulatingPhysics())return;
    auto Vec=[](FVector V){return NRFlight::Vec{V.X,V.Y,V.Z};};NRFlight::Airframe A;A.mass=Body->GetMass();A.area=WingAreaM2;A.maxThrust=ThrustNewtons;NRFlight::State S{Vec(Body->GetComponentLocation()/100.),Vec(Body->GetPhysicsLinearVelocity()/100.)};auto F=NRFlight::Forces(A,S,Vec(Body->GetForwardVector()),Vec(Body->GetUpVector()),Vec(WindMetersPerSecond),Throttle,AirDensity);if(!F.valid)return;
    // Chaos supplies gravity; apply aerodynamic and propulsion forces only.
    const auto Acc=F.acceleration+NRFlight::Vec{0,0,9.80665};Body->AddForce(FVector(Acc.x,Acc.y,Acc.z)*A.mass*100.);
    const FQuat Orientation=Body->GetComponentQuat();const FVector Rate=Orientation.UnrotateVector(Body->GetPhysicsAngularVelocityInRadians());
    const auto Moment=NRTransport::FlightMoment(Vec(FlightControls),Vec(Rate),F.airspeed,AirDensity,WingAreaM2,WingspanM);
    Body->AddTorqueInRadians(Orientation.RotateVector(FVector(Moment.x,Moment.y,Moment.z))*10000.);
}
