#include "NRTransportPawn.h"
#include "NRUserModels.h"
#include "NRFlightComponent.h"
#include "NRGameMode.h"
#include "NRHardware.h"
#include "NRCraftWorks.inl"

#include "NRCraftSite.h"
#include "NRGroundGearMath.h"
#include "NRMarineComponent.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/SpringArmComponent.h"
#include "Camera/CameraComponent.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Dom/JsonObject.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "NRInshore.inl"
ANRTransportPawn::ANRTransportPawn(){
    PrimaryActorTick.bCanEverTick=true;PrimaryActorTick.TickGroup=TG_PrePhysics;
    Hull=CreateDefaultSubobject<UBoxComponent>(TEXT("Hull"));SetRootComponent(Hull);Hull->SetBoxExtent(FVector(330,95,55));Hull->SetCollisionProfileName(TEXT("PhysicsActor"));Hull->SetSimulatePhysics(true);Hull->SetLinearDamping(.02f);Hull->SetAngularDamping(.15f);
    Visual=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("VehicleVisual"));Visual->SetupAttachment(Hull);Visual->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Boom=CreateDefaultSubobject<USpringArmComponent>(TEXT("ViewBoom"));Boom->SetupAttachment(Hull);Boom->TargetArmLength=1200;Boom->SocketOffset=FVector(0,0,220);Boom->bInheritRoll=false;Boom->bInheritPitch=false;
    Camera=CreateDefaultSubobject<UCameraComponent>(TEXT("ViewCamera"));Camera->SetupAttachment(Boom,USpringArmComponent::SocketName);
    Flight=CreateDefaultSubobject<UNRFlightComponent>(TEXT("Aerodynamics"));Marine=CreateDefaultSubobject<UNRMarineComponent>(TEXT("Hydrodynamics"));
}
void ANRTransportPawn::Configure(bool bBoat,double WaterZ,const TArray<FVector2D>& WaterArea){bMarine=bBoat;VerifiedWater=WaterArea;Hull->SetMassOverrideInKg(NAME_None,bBoat?2000.f:1100.f,true);if(!bBoat){auto* Rolling=NewObject<UPhysicalMaterial>(this);Rolling->Friction=.035f;Rolling->Restitution=0.f;Hull->SetPhysMaterialOverride(Rolling);}Flight->bFlightEnabled=!bBoat;Marine->bWaterVerified=bBoat&&VerifiedWater.Num()>=3;Marine->WaterSurfaceCm=WaterZ;Marine->DisplacementM3=4;Marine->FullDepthM=.8f;
    if(!bBoat){
        // Try B737 first, falling back to B757 (both present in UserModels manifest).
        const TCHAR* AirKeys[]={TEXT("B737"),TEXT("B757")};
        for(const TCHAR* AirKey:AirKeys){
            const NRUserModels::FModelInfo Info=NRUserModels::Find(AirKey);
            if(!Info.bFound)continue;
            TArray<UStaticMesh*> Parts;FBox Bounds(ForceInit);
            for(const FString& P:Info.StaticMeshes){
                if(auto* M=LoadObject<UStaticMesh>(nullptr,*P,nullptr,LOAD_NoWarn)){Parts.Add(M);Bounds+=M->GetBoundingBox();}
            }
            if(!Bounds.IsValid||Parts.IsEmpty())continue;
            const FVector Size=Bounds.GetSize();
            const double Longest=FMath::Max(1.0,FMath::Max(Size.X,Size.Y));
            const double Scale=2600.0/Longest;
            const float YawDeg=(Size.Y>Size.X)?-90.f:0.f;
            const FVector Center=Bounds.GetCenter();
            auto* Pivot=NewObject<USceneComponent>(this,TEXT("UserAircraftPivot"));
            Pivot->SetupAttachment(Hull);
            Pivot->SetRelativeRotation(FRotator(0.f,YawDeg,0.f));
            Pivot->SetRelativeScale3D(FVector(Scale));
            const FVector Shift(-Center.X,-Center.Y,-Bounds.Min.Z);
            Pivot->SetRelativeLocation(FRotator(0.f,YawDeg,0.f).RotateVector(Shift*Scale)+FVector(0.f,0.f,-55.f));
            Pivot->RegisterComponent();
            for(UStaticMesh* M:Parts){
                auto* C=NewObject<UStaticMeshComponent>(this);
                C->SetStaticMesh(M);C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
                C->SetCanEverAffectNavigation(false);
                C->SetupAttachment(Pivot);C->RegisterComponent();
            }
            Visual->SetVisibility(false);
            Boom->TargetArmLength=3200.f;
            Boom->SocketOffset=FVector(0.f,0.f,520.f);
            UE_LOG(LogTemp,Display,TEXT("NightRelay user aircraft loaded | %s via=%s parts=%d scale=%.4f size=(%.2f,%.2f,%.2f)"),
                AirKey,*Info.Source,Parts.Num(),Scale,Size.X,Size.Y,Size.Z);
            return;
        }
    }
    FString Asset;if(GConfig)GConfig->GetString(TEXT("NightRelay.Transit"),bBoat?TEXT("BoatMesh"):TEXT("AircraftMesh"),Asset,GGameIni);auto* Mesh=Asset.IsEmpty()?nullptr:LoadObject<UStaticMesh>(nullptr,*Asset);
    const bool bImported=Mesh!=nullptr;
    if(!Mesh)Mesh=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube"));
    Visual->SetStaticMesh(Mesh);Visual->SetRelativeScale3D(bImported?FVector::OneVector:(bBoat?FVector(6.6,1.9,1.1):FVector(8.5,1.15,1.15)));
    Visual->SetRelativeLocation(bImported&&!bBoat&&Asset.Contains(TEXT("SM_TransitAircraft"))?FVector(0,0,-60):FVector::ZeroVector);
    // Preserve a custom vehicle mesh from project settings. The bundled
    // distant traffic silhouettes are replaced for the pilot's vehicle.
    if(!bImported||Asset.Contains(TEXT("/NightRelayGenerated/SM_Transit")))BuildCraft();
}
void ANRTransportPawn::ConfigureHelicopter(){
    bHelicopter=true;bMarine=false;Flight->bFlightEnabled=false;Marine->bWaterVerified=false;
    Hull->SetBoxExtent(FVector(190,80,65));Hull->SetMassOverrideInKg(NAME_None,1250.f,true);
    Hull->SetAngularDamping(1.f);Hull->SetLinearDamping(.12f);BuildCraft();
}
void ANRTransportPawn::BuildCraft(){
    using namespace NRHardware;
    Visual->SetVisibility(false);
    FParts Body,Main,Tail;
    if(bHelicopter)NRCraftWorks::Helicopter(Body,Main,Tail);
    else if(bMarine)NRCraftWorks::Launch(Body);
    else NRCraftWorks::Tourer(Body,Main);
    Airframe=Body.Attach(this,Hull);
    if(bMarine){
        if(bInshore)Airframe->SetRelativeLocation(P(0.,0.,-64.));
        FParts Empty;Spray=Empty.Attach(this,Hull,nullptr,false);
    }else{
        RotorVisual=Main.Attach(this,Hull);
        RotorVisual->SetRelativeLocation(bHelicopter?P(-9,0,154):P(303,0,12));
        if(bHelicopter){SecondaryRotor=Tail.Attach(this,Hull);SecondaryRotor->SetRelativeLocation(P(-462,28,95));}
    }
}
FVector ANRTransportPawn::GetVelocity() const{if(bInshore)return WakeVelocity;return Hull?Hull->GetPhysicsLinearVelocity():FVector::ZeroVector;}
void ANRTransportPawn::SetInput(float F,float R,float P,float Y,bool Brake,bool Paused){ForwardAxis=FMath::Clamp(F,-1.f,1.f);RightAxis=FMath::Clamp(R,-1.f,1.f);PitchAxis=FMath::Clamp(P,-1.f,1.f);YawAxis=FMath::Clamp(Y,-1.f,1.f);bBrake=Brake;bPaused=Paused;}
bool ANRTransportPawn::CanExit() const{return GetVelocity().Size()<100&& (bMarine||bGrounded);}
FString ANRTransportPawn::Status() const{return bHelicopter?FString::Printf(TEXT("HELI | ROTOR %d%% | COL %d%%"),int(Rotor.rpm*100),int(Rotor.collective*100)):bMarine?(bInshore?TEXT("INSHORE | MAPPED WATER"):TEXT("BOAT | W/S A/D")):FString::Printf(TEXT("%s | THR %d%%"),bGrounded?TEXT("GROUND"):TEXT("AIR"),FMath::RoundToInt(ThrottleValue*100));}
void ANRTransportPawn::Tick(float DeltaSeconds){Super::Tick(DeltaSeconds);if(!Hull)return;
    if(bInshore){UpdateInshore(DeltaSeconds);return;}
    if(!Hull->IsSimulatingPhysics())return;
    if(!bHelicopter&&!bMarine&&RotorVisual)RotorVisual->AddLocalRotation(FRotator(0,0,DeltaSeconds*(IsPlayerControlled()?1800.+ThrottleValue*9200.:0.)));
    if(bMarine&&Spray)WakeTrail(DeltaSeconds,Marine->WaterSurfaceCm);
    FHitResult Hit;FCollisionQueryParams Q(SCENE_QUERY_STAT(NRCraftGround),true,this);bGrounded=GetWorld()->LineTraceSingleByChannel(Hit,GetActorLocation(),GetActorLocation()-FVector(0,0,90),ECC_Visibility,Q)&&Hit.ImpactNormal.Z>.85;
    if(bHelicopter){const double Dt=FMath::Clamp(double(DeltaSeconds),0.,.1);ThrottleValue=FMath::Clamp(ThrottleValue+(bPaused?0:ForwardAxis)*float(Dt)*.45f,0.f,1.f);if(bBrake&&bGrounded)ThrottleValue=0;Rotor.Step(Dt,ThrottleValue,!bBrake||!bGrounded);const FVector V=Hull->GetPhysicsLinearVelocity()/100.;const double Mass=Hull->GetMass();const double Lift=Rotor.Lift(Mass,GetActorLocation().Z/100.,V.Z);Hull->AddForce(GetActorUpVector()*Lift*100.-V*Mass*35.);const FVector Rate=Hull->GetComponentQuat().UnrotateVector(Hull->GetPhysicsAngularVelocityInRadians());const FVector Up=Hull->GetComponentQuat().UnrotateVector(FVector::UpVector);const FVector Desired(bPaused?0:-RightAxis*.35,bPaused?0:-PitchAxis*.35,0);const FVector Error=FVector::CrossProduct(FVector::UpVector,Up);const FVector Moment=(Desired+Error)*Mass*6.-Rate*Mass*2.+FVector(0,0,bPaused?0:YawAxis*Mass*2.);Hull->AddTorqueInRadians(Hull->GetComponentQuat().RotateVector(Moment)*10000.*Rotor.rpm);RotorPhase=FMath::Fmod(RotorPhase+Dt*1820.*Rotor.rpm,360.);
        if(RotorVisual)RotorVisual->SetRelativeRotation(FRotator(0,RotorPhase,0));
        if(SecondaryRotor)SecondaryRotor->SetRelativeRotation(FRotator(RotorPhase*5.,0,0));
        return;}
    if(bMarine){TArray<NRCraftSite::Point> Ring;for(const auto& P:VerifiedWater)Ring.Add({P.X,P.Y});bool Wet=Ring.Num()>=3;for(const auto& Offset:Marine->FloatOffsets){const FVector F=Hull->GetComponentTransform().TransformPosition(Offset);Wet=Wet&&NRCraftSite::Contains(Ring.GetData(),Ring.Num(),{F.X,F.Y});}Marine->bWaterVerified=Wet;Marine->Throttle=bPaused||bBrake||!Wet?0:ForwardAxis;Marine->Rudder=bPaused?0:RightAxis;return;}
    ThrottleValue=FMath::Clamp(ThrottleValue+(bPaused?0:ForwardAxis)*DeltaSeconds*.45f,0.f,1.f);if(bBrake&&bGrounded)ThrottleValue=0;
    Flight->SetFlightControls(ThrottleValue,bPaused?0:RightAxis,bPaused?0:PitchAxis,bPaused?0:YawAxis);
    // Three independent contact probes, spring and damper force at each landing-gear mount.
    int32 GearContacts=0;for(const FVector Offset:{FVector(210,0,-35),FVector(-85,-70,-35),FVector(-85,70,-35)}){const FVector Mount=Hull->GetComponentTransform().TransformPosition(Offset);const FVector Down=-GetActorUpVector();FHitResult Contact;if(!GetWorld()->LineTraceSingleByChannel(Contact,Mount,Mount+Down*75,ECC_Visibility,Q)||Contact.ImpactNormal.Z<.8)continue;const double Compression=(75.-Contact.Distance)/100.;const FVector Normal=Contact.ImpactNormal;const FVector Vel=Hull->GetPhysicsLinearVelocityAtPoint(Mount)/100.;const double Force=NRGroundGear::Spring(Compression,FVector::DotProduct(Vel,Normal),32000.,2600.,14000.);if(Force<=0)continue;++GearContacts;const FVector Forward=FVector::VectorPlaneProject(GetActorForwardVector(),Normal).GetSafeNormal(),Side=FVector::CrossProduct(Normal,Forward).GetSafeNormal();const double Lateral=NRGroundGear::Tire(FVector::DotProduct(Vel,Side),Force,1800.,.65),Rolling=NRGroundGear::Tire(FVector::DotProduct(Vel,Forward),Force,bBrake?2400.:40.,bBrake?.65:.035);Hull->AddForceAtLocation((Normal*Force+Side*Lateral+Forward*Rolling)*100.,Mount);}
    bGrounded=GearContacts>0||bGrounded;if(bGrounded){const FVector V=Hull->GetPhysicsLinearVelocity();Hull->AddTorqueInRadians(FVector(0,0,(bPaused?0:YawAxis)*FMath::Min(V.Size(),1500.)*20000.));}
}
