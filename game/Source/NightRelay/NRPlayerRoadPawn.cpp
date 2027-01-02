#include "NRPlayerRoadPawn.h"
#include "NRGameMode.h"
#include "NRBreakage.h"
#include "NRUserModels.h"
#include "NRAudio.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Components/SpotLightComponent.h"
#include "Components/PointLightComponent.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "NRHardware.h"
#include "NRMovingPanel.h"
#include "Components/BoxComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "Engine/StaticMesh.h"
#include "Misc/App.h"
#include "HAL/PlatformMisc.h"
#include "Engine/World.h"
#include "Engine/ScopedMovementUpdate.h"
#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"
#include "NRMotorworks.inl"
#include "NRCarDoor.inl"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "NRRoadQAPolicy.h"
#include "NRWheelArticulation.h"
#if !UE_BUILD_SHIPPING
#include "ProceduralMeshComponent.h"
#endif

namespace {
constexpr double Ride=66.;
const FName CarContactTag(TEXT("NightRelayDriveCar"));
#if !UE_BUILD_SHIPPING
FString StructuralContact(const FHitResult& Hit){
    auto* Mesh=Cast<UProceduralMeshComponent>(Hit.GetComponent());
    if(!Mesh||!Mesh->ComponentHasTag(TEXT("NRRoadDeck")))return {};
    const FVector Pos=Mesh->GetComponentTransform().InverseTransformPosition(Hit.ImpactPoint);
    const FVector Normal=Mesh->GetComponentTransform().InverseTransformVectorNoScale(Hit.ImpactNormal).GetSafeNormal();
    double Best=1.e9;int32 BestSection=INDEX_NONE,BestTri=INDEX_NONE;double Distance=0.,Align=0.;
    for(int32 I=0;I<Mesh->GetNumSections();++I)if(const auto* S=Mesh->GetProcMeshSection(I);S&&S->bEnableCollision){
        for(int32 K=0;K+2<S->ProcIndexBuffer.Num();K+=3){
            const auto A=S->ProcVertexBuffer[S->ProcIndexBuffer[K]].Position;
            const auto B=S->ProcVertexBuffer[S->ProcIndexBuffer[K+1]].Position;
            const auto C=S->ProcVertexBuffer[S->ProcIndexBuffer[K+2]].Position;
            FBox Bound(ForceInit);Bound+=A;Bound+=B;Bound+=C;
            if(!Bound.ExpandBy(32.).IsInsideOrOn(Pos))continue;
            const double Cos=FMath::Abs(FVector::DotProduct(FVector::CrossProduct(B-A,C-A).GetSafeNormal(),Normal));
            const double D=FVector::Distance(Pos,FMath::ClosestPointOnTriangleToPoint(Pos,A,B,C));
            // Chaos edge features on a thin road can have a horizontal hit
            // normal even when the triangle itself faces upward. Geometry
            // distance ranks first, normal is only the near-tie discriminator.
            const double Score=D+(1.-Cos)*2.;
            if(Score<Best){Best=Score;BestSection=I;BestTri=K/3;Distance=D;Align=Cos;}
        }
    }
    if(BestSection==INDEX_NONE||Distance>32.)return TEXT(" deck-part=unresolved");
    for(const FName& Tag:Mesh->ComponentTags){
        FString T=Tag.ToString();if(!T.StartsWith(TEXT("NRContact|")))continue;
        TArray<FString> P;T.ParseIntoArray(P,TEXT("|"),false);
        if(P.Num()!=5||FCString::Atoi(*P[1])!=BestSection||FCString::Atoi(*P[2])>BestTri||FCString::Atoi(*P[3])<=BestTri)continue;
        return FString::Printf(TEXT(" deck-part=%s section=%d triangle=%d fit-distance=%.2fcm normal-match=%.3f"),*P[4],BestSection,BestTri,Distance,Align);
    }
    return FString::Printf(TEXT(" deck-part=unlabelled section=%d triangle=%d fit-distance=%.2fcm normal-match=%.3f"),BestSection,BestTri,Distance,Align);
}
#endif
NRRoadCar::Surface RoadSupport(UWorld* World,const FVector& P,double Yaw,const AActor* Ignore,const UPrimitiveComponent** Common=nullptr,int32* RoadWheels=nullptr,int32* DeckWheels=nullptr,FString* Audit=nullptr,bool* Articulated=nullptr,const FRotator* ExistingBank=nullptr){
    if(Articulated)*Articulated=false;
    if(Common)*Common=nullptr;
    if(RoadWheels)*RoadWheels=0;
    if(DeckWheels)*DeckWheels=0;
    if(!World||P.ContainsNaN()||!FMath::IsFinite(Yaw))return {};
    FCollisionQueryParams Q(SCENE_QUERY_STAT(NRPlayerCarGround),true);
    if(Ignore)Q.AddIgnoredActor(Ignore);
    Q.bReturnFaceIndex=Audit!=nullptr;
    const FRotator Rotation(0,Yaw,0);
    std::array<double,4> Ground{},Normal{};
    const UPrimitiveComponent* First=nullptr;bool Same=true;
    int32 I=0;
    FHitResult Samples[4];
    for(double X:{123.,-123.})for(double Y:{-62.,62.}){
        const FVector W=P+Rotation.RotateVector(FVector(X,Y,0));FHitResult H;
        if(!World->LineTraceSingleByChannel(H,W+FVector(0,0,105),W-FVector(0,0,170),ECC_Visibility,Q)||
           !H.bBlockingHit||!H.GetComponent()||H.ImpactPoint.ContainsNaN()){
            if(Audit)*Audit=FString::Printf(TEXT("wheel-probe-miss corner=%d ray=%s +105/-170cm"),I,*W.ToCompactString());
            return {};
        }
        const auto Channel=H.GetComponent()->GetCollisionObjectType();
        if(Channel!=ECC_WorldStatic&&Channel!=ECC_WorldDynamic)return {};
        if(H.GetActor()&&(H.GetActor()->IsA<APawn>()||H.GetActor()->ActorHasTag(CarContactTag)))return {};
        const bool Deck=H.GetComponent()->ComponentHasTag(TEXT("NRRoadDeck"));
        if(DeckWheels&&Deck)++*DeckWheels;
        if(RoadWheels&&(Deck||H.GetComponent()->ComponentHasTag(TEXT("NRDriveTerrain"))))++*RoadWheels;
        if(I==0)First=H.GetComponent();else if(H.GetComponent()!=First)Same=false;
        Ground[I]=H.ImpactPoint.Z*.01;Normal[I]=H.ImpactNormal.Z;Samples[I]=H;++I;
    }
    auto Result=NRRoadCar::Support(Ground,Normal);
    const bool SameTerrain=Same&&First&&First->ComponentHasTag(TEXT("NRDriveTerrain"));
    double Agreement=1.;
    bool Witnessed=false,UsedArticulation=false;
    if(!Result.supported&&SameTerrain&&NRWheelArticulation::residual(Ground)<=.14) {
        for(int32 A=0;A<4;++A)for(int32 B=A+1;B<4;++B)
            Agreement=FMath::Min(Agreement,FVector::DotProduct(Samples[A].ImpactNormal,Samples[B].ImpactNormal));
        Witnessed=Agreement>=.88;
        // Require a continuous upward-facing contact at both axle midpoints
        // and chassis centre. Reject another component, inferred elevations,
        // depressions, road gaps, steep walls and any stacked deck.
        for(int32 Station=0;Witnessed&&Station<3;++Station){
            const FVector Pt=P+Rotation.RotateVector(FVector(Station==0?123.:Station==2?-123.:0.,0,0));
            const double H=Station==0?(Ground[0]+Ground[1])*50.:
                Station==2?(Ground[2]+Ground[3])*50.:(Ground[0]+Ground[1]+Ground[2]+Ground[3])*25.;
            FHitResult Centre;
            Witnessed=World->LineTraceSingleByChannel(Centre,Pt+FVector(0,0,105),Pt-FVector(0,0,170),ECC_Visibility,Q)&&
                Centre.bBlockingHit&&Centre.GetComponent()==First&&Centre.ImpactNormal.Z>=.82&&
                FMath::IsFinite(Centre.ImpactPoint.Z)&&FMath::Abs(Centre.ImpactPoint.Z-H)<=17.;
        }
        Result=NRWheelArticulation::supported(Ground,Normal,SameTerrain,Witnessed,Agreement,
            ExistingBank?ExistingBank->Pitch:0.,ExistingBank?ExistingBank->Roll:0.);
        UsedArticulation=Result.supported;
        if(Articulated)*Articulated=UsedArticulation;
    }
    if(Audit&&(!Result.supported||UsedArticulation)){
        *Audit=FString::Printf(TEXT("wheel-contact %s | diagonal %.2f cm per-wheel %.2f cm | same-terrain %d | midpoints %d | normal agreement %.3f"),
            UsedArticulation?TEXT("articulated"):TEXT("rejected"),400.*NRWheelArticulation::residual(Ground),
            100.*NRWheelArticulation::residual(Ground),int32(SameTerrain),int32(Witnessed),Agreement);
        for(int32 W=0;W<4;++W){
            const auto& H=Samples[W];const auto* C=H.GetComponent();
            *Audit+=FString::Printf(TEXT(" | wheel %d %s grade %s face %d time %.4f z %.2fcm up %.3f"),W,*GetNameSafe(C),
                C&&C->ComponentHasTag(TEXT("NRDriveTerrain"))?TEXT("terrain"):C&&C->ComponentHasTag(TEXT("NRRoadDeck"))?TEXT("deck"):TEXT("other"),
                H.FaceIndex,H.Time,H.ImpactPoint.Z,H.ImpactNormal.Z);
        }
    }
    if(Common&&Result.supported&&Same)*Common=First;
    return Result;
}
}
UStaticMeshComponent* ANRPlayerRoadPawn::Part(const TCHAR* Name,USceneComponent* Parent,UStaticMesh* Mesh,
    const FVector& Offset,const FVector& Scale){
    auto* P=CreateDefaultSubobject<UStaticMeshComponent>(FName(Name));P->SetupAttachment(Parent);
    P->SetStaticMesh(Mesh);P->SetRelativeLocation(Offset);P->SetRelativeScale3D(Scale);
    P->SetCollisionEnabled(ECollisionEnabled::NoCollision);P->SetGenerateOverlapEvents(false);return P;
}
ANRPlayerRoadPawn::ANRPlayerRoadPawn(){
    PrimaryActorTick.bCanEverTick=true;PrimaryActorTick.TickGroup=TG_PrePhysics;
    AutoPossessPlayer=EAutoReceiveInput::Disabled;AutoPossessAI=EAutoPossessAI::Disabled;
    Tags.Add(CarContactTag);
    Chassis=CreateDefaultSubobject<UBoxComponent>(TEXT("SweptRoadChassis"));SetRootComponent(Chassis);
    Chassis->SetBoxExtent(FVector(204,86,44));Chassis->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
    Chassis->SetCollisionObjectType(ECC_Vehicle);Chassis->SetCollisionResponseToAllChannels(ECR_Ignore);
    for(auto Ch:{ECC_WorldStatic,ECC_WorldDynamic,ECC_Pawn,ECC_PhysicsBody,ECC_Vehicle,ECC_Visibility,ECC_Camera})
        Chassis->SetCollisionResponseToChannel(Ch,ECR_Block);
    Chassis->SetGenerateOverlapEvents(false);Chassis->SetCanEverAffectNavigation(false);Chassis->CanCharacterStepUpOn=ECB_No;
    BodyRig=CreateDefaultSubobject<USceneComponent>(TEXT("RoadCarBodyRig"));BodyRig->SetupAttachment(Chassis);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cyl(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    AccentMesh.Add(Part(TEXT("Bonnet"),BodyRig,Cube.Object,FVector(113,0,-1),FVector(1.45,1.59,.45)));
    AccentMesh.Add(Part(TEXT("LowerBody"),BodyRig,Cube.Object,FVector(1,0,-13),FVector(3.72,1.70,.48)));
    AccentMesh.Add(Part(TEXT("RearDeck"),BodyRig,Cube.Object,FVector(-131,0,3),FVector(1.16,1.62,.43)));
    DarkMesh.Add(Part(TEXT("CabWindows"),BodyRig,Cube.Object,FVector(-27,0,30),FVector(1.83,1.38,.54)));
    AccentMesh.Add(Part(TEXT("CabRoof"),BodyRig,Cube.Object,FVector(-28,0,59),FVector(1.65,1.43,.10)));
    for(int32 Wheel=0;Wheel<4;++Wheel){
        const TCHAR* Pivots[]={TEXT("SteerFL"),TEXT("SteerFR"),TEXT("SteerRL"),TEXT("SteerRR")};
        const TCHAR* Tires[]={TEXT("TireFL"),TEXT("TireFR"),TEXT("TireRL"),TEXT("TireRR")};
        auto* Pivot=CreateDefaultSubobject<USceneComponent>(FName(Pivots[Wheel]));Pivot->SetupAttachment(BodyRig);
        Pivot->SetRelativeLocation(FVector(Wheel<2?123:-123,Wheel%2?77:-77,-48));WheelSteer.Add(Pivot);
        auto* Tire=Part(Tires[Wheel],Pivot,Cyl.Object,FVector::ZeroVector,FVector(.60,.60,.26));
        Tire->SetRelativeRotation(FRotator(0,0,90));WheelMesh.Add(Tire);DarkMesh.Add(Tire);
    }
    Boom=CreateDefaultSubobject<USpringArmComponent>(TEXT("RoadCarChase"));Boom->SetupAttachment(Chassis);
    Boom->TargetArmLength=540;Boom->SocketOffset=FVector(0,0,78);Boom->SetRelativeRotation(FRotator(-11,0,0));
    Boom->bUsePawnControlRotation=false;Boom->bInheritPitch=false;Boom->bInheritRoll=false;
    Boom->bDoCollisionTest=true;Boom->ProbeSize=13;
    Chase=CreateDefaultSubobject<UCameraComponent>(TEXT("RoadCarCamera"));Chase->SetupAttachment(Boom,USpringArmComponent::SocketName);
}
void ANRPlayerRoadPawn::SetModelKey(const FString& Key){
    if(Key.IsEmpty()||Key==ActiveModelKey)return;
    ActiveModelKey=Key;
    bAlternateBody=false;
    if(TouringBody)TouringBody->SetVisibility(false,true);
    if(UserCarRoot){UserCarRoot->DestroyComponent();UserCarRoot=nullptr;}
    DoorPivotFL=nullptr;WiperPivotL=nullptr;WiperPivotR=nullptr;SteerPivot=nullptr;
    bUserCarVisual=LoadUserCarVisual();
    if(bUserCarVisual){
        bUserCarVisual=PrepareOriginalPort(UserCarRoot,FactoryDoor);
        if(bUserCarVisual){UpdateHeadlamps();return;}
        if(UserCarRoot)UserCarRoot->SetVisibility(false,true);DoorPivotFL=nullptr;
    }
}
bool ANRPlayerRoadPawn::LoadUserCarVisual(){
    const NRUserModels::FModelInfo Info=NRUserModels::Find(ActiveModelKey);
    if(!Info.bFound||Info.StaticMeshes.IsEmpty())return false;

    TArray<UStaticMesh*> BodyMeshes,DoorFLMeshes,WiperLMeshes,WiperRMeshes,SteerMeshes,WheelMeshes,HeadMeshes,BrakeMeshes,OtherDoorMeshes;
    TArray<USkeletalMesh*> BodySkelMeshes,DoorFLSkelMeshes;
    TArray<UStaticMesh*> FrontRight;
    TArray<USkeletalMesh*> FrontRightSkel;
    auto IsRight=[](const FString& Low){
        return (Low.Contains(TEXT("door_fr"))&&!Low.Contains(TEXT("door_frame")))||Low.Contains(TEXT("doorglass_fr"))||
            Low.Contains(TEXT("door_r_front"))||Low.Contains(TEXT("door_frame_rfront"));
    };
    auto IsFrontLeftDoorPart=[](const FString& Low)->bool{
        if(Low.Contains(TEXT("_001"))||Low.Contains(TEXT("_002"))||Low.Contains(TEXT("_003")))return false;
        if(Low.Contains(TEXT("door_fl"))||Low.Contains(TEXT("doorglass_fl"))||Low.Contains(TEXT("door_l_front"))||Low.Contains(TEXT("door_frame_lfront")))return true;
        return Low.Contains(TEXT("exterior_separate_door"))||Low.Contains(TEXT("door_inside_card"))||
            Low.Contains(TEXT("door_inside_pull"))||Low.Contains(TEXT("door_outside_latch"))||
            Low.Contains(TEXT("exterior_handle"))||Low.Contains(TEXT("interior_latch"))||
            Low.Contains(TEXT("armrest"))||Low.Contains(TEXT("mirror_mount"))||
            Low.Contains(TEXT("mirror_reflective_face"))||Low.Contains(TEXT("mirror_shell"))||
            Low.Contains(TEXT("transparent_window_front"));
    };
    for(const FString& Path:Info.StaticMeshes){
        auto* Mesh=LoadObject<UStaticMesh>(nullptr,*Path,nullptr,LOAD_NoWarn);
        if(!Mesh)continue;
        const FString Low=Path.ToLower();
        if(IsRight(Low))FrontRight.Add(Mesh);
        else if(IsFrontLeftDoorPart(Low))DoorFLMeshes.Add(Mesh);
        else if(Low.Contains(TEXT("door_fr"))||Low.Contains(TEXT("doorglass_fr"))||
                Low.Contains(TEXT("door_rl"))||Low.Contains(TEXT("doorglass_rl"))||
                Low.Contains(TEXT("door_rr"))||Low.Contains(TEXT("doorglass_rr"))||
                Low.Contains(TEXT("door_r_front"))||Low.Contains(TEXT("door_l_rear"))||Low.Contains(TEXT("door_r_rear")))OtherDoorMeshes.Add(Mesh);
        else if(Low.Contains(TEXT("wiperl")))WiperLMeshes.Add(Mesh);
        else if(Low.Contains(TEXT("wiperr")))WiperRMeshes.Add(Mesh);
        else if(Low.Contains(TEXT("pan_steer"))||Low.Contains(TEXT("_steer"))||Low.Contains(TEXT("steering")))SteerMeshes.Add(Mesh);
        else if(Low.Contains(TEXT("headlight"))||Low.Contains(TEXT("headlamp")))HeadMeshes.Add(Mesh);
        else if(Low.Contains(TEXT("brakelight"))||Low.Contains(TEXT("taillight"))||Low.Contains(TEXT("tail_l"))||Low.Contains(TEXT("tail_r")))BrakeMeshes.Add(Mesh);
        else if(Low.Contains(TEXT("wheel"))||Low.Contains(TEXT("tire"))||Low.Contains(TEXT("rim")))WheelMeshes.Add(Mesh);
        else BodyMeshes.Add(Mesh);
    }
    for(const FString& Path:Info.SkeletalMeshes){
        auto* SM=LoadObject<USkeletalMesh>(nullptr,*Path,nullptr,LOAD_NoWarn);
        if(!SM)continue;
        const FString Low=Path.ToLower();
        if(IsRight(Low))FrontRightSkel.Add(SM);
        else if(IsFrontLeftDoorPart(Low))DoorFLSkelMeshes.Add(SM);
        else BodySkelMeshes.Add(SM);
    }
    const auto* LocalRules=GetWorld()->GetAuthGameMode<ANRGameMode>();
    bool RightDrive=LocalRules&&LocalRules->RightHandCab();
    FBox WheelBounds(ForceInit),SkinBounds(ForceInit);
    for(auto* M:SteerMeshes)WheelBounds+=M->GetBoundingBox();
    for(auto* M:BodyMeshes)SkinBounds+=M->GetBoundingBox();
    if(WheelBounds.IsValid&&SkinBounds.IsValid&&
       FMath::Abs(WheelBounds.GetCenter().Y-SkinBounds.GetCenter().Y)>SkinBounds.GetSize().Y*.075)
        RightDrive=WheelBounds.GetCenter().Y>SkinBounds.GetCenter().Y;
    if((RightDrive||(DoorFLMeshes.IsEmpty()&&DoorFLSkelMeshes.IsEmpty()))&&(!FrontRight.IsEmpty()||!FrontRightSkel.IsEmpty())){
        Swap(FrontRight,DoorFLMeshes);Swap(FrontRightSkel,DoorFLSkelMeshes);
    }
    OtherDoorMeshes.Append(FrontRight);BodySkelMeshes.Append(FrontRightSkel);
    if(BodyMeshes.IsEmpty()&&DoorFLMeshes.IsEmpty()&&BodySkelMeshes.IsEmpty()&&DoorFLSkelMeshes.IsEmpty())return false;

    FBox Combined(ForceInit);
    auto Accumulate=[&](const TArray<UStaticMesh*>& List){for(auto* M:List)if(M)Combined+=M->GetBoundingBox();};
    Accumulate(BodyMeshes);Accumulate(DoorFLMeshes);Accumulate(OtherDoorMeshes);Accumulate(WheelMeshes);Accumulate(HeadMeshes);Accumulate(BrakeMeshes);
    for(auto* SM:BodySkelMeshes)if(SM)Combined+=SM->GetBounds().GetBox();
    for(auto* SM:DoorFLSkelMeshes)if(SM)Combined+=SM->GetBounds().GetBox();
    const FVector RawSize=Combined.GetSize();
    const double MaxHoriz=FMath::Max(RawSize.X,RawSize.Y);
    if(MaxHoriz<0.5)return false;
    // Match realistic vehicle lengths in cm (rotated front-03 fleet + Kaorax).
    double TargetLen=342.0;
    if(ActiveModelKey==TEXT("Patrol"))TargetLen=499.0;
    else if(ActiveModelKey==TEXT("Taxi"))TargetLen=456.0;
    else if(ActiveModelKey==TEXT("SUV"))TargetLen=494.0;
    else if(ActiveModelKey==TEXT("Hatch"))TargetLen=433.0;
    else if(ActiveModelKey==TEXT("Minivan"))TargetLen=496.0;
    else if(ActiveModelKey==TEXT("KeiCar"))TargetLen=350.0;
    else if(ActiveModelKey==TEXT("AmbulanceCar"))TargetLen=664.0;
    else if(ActiveModelKey==TEXT("BoxTruck"))TargetLen=655.0;
    else if(ActiveModelKey==TEXT("DumpTruck"))TargetLen=725.0;
    else if(ActiveModelKey==TEXT("FireEngine"))TargetLen=840.0;
    const double Scale=TargetLen/MaxHoriz;
    const FVector Center=Combined.GetCenter();
    // Exact lamp offsets derived from front-03/lamp-sockets.json (relative to BodyRig at Ride=66cm)
    HeadLampOffset=FVector(TargetLen*0.48,FMath::Min(90.,RawSize.Y*Scale*0.36),-8.);
    TailLampOffset=FVector(-TargetLen*0.48,FMath::Min(90.,RawSize.Y*Scale*0.38),-4.);
    if(ActiveModelKey==TEXT("Patrol")){HeadLampOffset=FVector(241.,64.,4.);TailLampOffset=FVector(-248.,74.,26.);}
    else if(ActiveModelKey==TEXT("Taxi")){HeadLampOffset=FVector(219.,59.,12.);TailLampOffset=FVector(-229.,68.,26.);}
    else if(ActiveModelKey==TEXT("SUV")){HeadLampOffset=FVector(242.,65.,37.);TailLampOffset=FVector(-247.,76.,32.);}
    else if(ActiveModelKey==TEXT("Hatch")){HeadLampOffset=FVector(209.,56.,6.);TailLampOffset=FVector(-217.,70.,26.);}
    else if(ActiveModelKey==TEXT("Minivan")){HeadLampOffset=FVector(242.,70.,19.);TailLampOffset=FVector(-248.,72.,37.);}
    else if(ActiveModelKey==TEXT("KeiCar")){HeadLampOffset=FVector(172.,50.,27.);TailLampOffset=FVector(-175.,57.,31.);}
    else if(ActiveModelKey==TEXT("AmbulanceCar")){HeadLampOffset=FVector(325.,72.,29.);TailLampOffset=FVector(-330.,83.,89.);}
    else if(ActiveModelKey==TEXT("BoxTruck")){HeadLampOffset=FVector(387.,79.,-3.);TailLampOffset=FVector(-389.,91.,107.);}
    else if(ActiveModelKey==TEXT("DumpTruck")){HeadLampOffset=FVector(433.,84.,60.);TailLampOffset=FVector(-435.,97.,108.);}
    else if(ActiveModelKey==TEXT("FireEngine")){HeadLampOffset=FVector(416.,79.,78.);TailLampOffset=FVector(-418.,97.,123.);}
    else if(ActiveModelKey==TEXT("Kaorax")){HeadLampOffset=FVector(168.,56.,2.);TailLampOffset=FVector(-168.,58.,20.);}

    auto* View=NewObject<USceneComponent>(this,TEXT("UserCarVisualRoot"));
    AddInstanceComponent(View);View->SetupAttachment(BodyRig);
    View->SetRelativeLocation(FVector(-Center.X*Scale,-Center.Y*Scale,-Combined.Min.Z*Scale-66.0));
    View->SetRelativeScale3D(FVector(Scale));
    View->RegisterComponent();
    UserCarRoot=View;

    auto AttachList=[&](const TArray<UStaticMesh*>& List,USceneComponent* Parent,const TCHAR* Prefix){
        for(int32 I=0;I<List.Num();++I){
            auto* Comp=NewObject<UStaticMeshComponent>(this,FName(*FString::Printf(TEXT("%s_%d"),Prefix,I)));
            AddInstanceComponent(Comp);Comp->SetupAttachment(Parent);
            Comp->SetStaticMesh(List[I]);
            Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Comp->SetGenerateOverlapEvents(false);
            Comp->SetCanEverAffectNavigation(false);
            Comp->RegisterComponent();
        }
    };
    AttachList(BodyMeshes,View,TEXT("NRCarBody"));
    AttachList(OtherDoorMeshes,View,TEXT("NRCarDoorOther"));
    AttachList(WheelMeshes,View,TEXT("NRCarWheel"));
    AttachList(HeadMeshes,View,TEXT("NRCarHead"));
    AttachList(BrakeMeshes,View,TEXT("NRCarBrake"));
    for(int32 I=0;I<BodySkelMeshes.Num();++I){
        auto* Comp=NewObject<USkeletalMeshComponent>(this,FName(*FString::Printf(TEXT("NRCarSkel_%d"),I)));
        AddInstanceComponent(Comp);Comp->SetupAttachment(View);
        Comp->SetSkeletalMeshAsset(BodySkelMeshes[I]);
        Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Comp->SetGenerateOverlapEvents(false);
        Comp->SetCanEverAffectNavigation(false);
        Comp->RegisterComponent();
    }

    // Keep the historical component name while hinging the selected driver leaf.
    if(!DoorFLMeshes.IsEmpty()||!DoorFLSkelMeshes.IsEmpty()){
        FBox DoorBox(ForceInit);
        for(auto* M:DoorFLMeshes)if(M)DoorBox+=M->GetBoundingBox();
        for(auto* SM:DoorFLSkelMeshes)if(SM)DoorBox+=SM->GetBounds().GetBox();
        FactoryDoor=DoorBox;
        const FVector Hinge(DoorBox.Max.X,DoorBox.GetCenter().Y>Center.Y?DoorBox.Max.Y:DoorBox.Min.Y,DoorBox.GetCenter().Z);
        DoorPivotFL=NewObject<USceneComponent>(this,TEXT("NRDoorPivotFL"));
        AddInstanceComponent(DoorPivotFL);DoorPivotFL->SetupAttachment(View);
        DoorPivotFL->SetRelativeLocation(Hinge);DoorPivotFL->RegisterComponent();
        for(int32 I=0;I<DoorFLMeshes.Num();++I){
            auto* Comp=NewObject<UStaticMeshComponent>(this,FName(*FString::Printf(TEXT("NRDoorFL_%d"),I)));
            AddInstanceComponent(Comp);Comp->SetupAttachment(DoorPivotFL);
            Comp->SetStaticMesh(DoorFLMeshes[I]);
            Comp->SetRelativeLocation(-Hinge);
            Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Comp->RegisterComponent();
        }
        for(int32 I=0;I<DoorFLSkelMeshes.Num();++I){
            auto* Comp=NewObject<USkeletalMeshComponent>(this,FName(*FString::Printf(TEXT("NRDoorFLSkel_%d"),I)));
            AddInstanceComponent(Comp);Comp->SetupAttachment(DoorPivotFL);
            Comp->SetSkeletalMeshAsset(DoorFLSkelMeshes[I]);
            Comp->SetRelativeLocation(-Hinge);
            Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Comp->RegisterComponent();
        }
    }
    auto MakePivot=[&](const TArray<UStaticMesh*>& List,const TCHAR* PivotName,const TCHAR* Prefix)->USceneComponent*{
        if(List.IsEmpty())return nullptr;
        FBox B(ForceInit);for(auto* M:List)if(M)B+=M->GetBoundingBox();
        const FVector PivotPt=B.GetCenter();
        auto* P=NewObject<USceneComponent>(this,FName(PivotName));
        AddInstanceComponent(P);P->SetupAttachment(View);
        P->SetRelativeLocation(PivotPt);P->RegisterComponent();
        for(int32 I=0;I<List.Num();++I){
            auto* Comp=NewObject<UStaticMeshComponent>(this,FName(*FString::Printf(TEXT("%s_%d"),Prefix,I)));
            AddInstanceComponent(Comp);Comp->SetupAttachment(P);
            Comp->SetStaticMesh(List[I]);
            Comp->SetRelativeLocation(-PivotPt);
            Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Comp->RegisterComponent();
        }
        return P;
    };
    WiperPivotL=MakePivot(WiperLMeshes,TEXT("NRWiperPivotL"),TEXT("NRWiperL"));
    WiperPivotR=MakePivot(WiperRMeshes,TEXT("NRWiperPivotR"),TEXT("NRWiperR"));
    SteerPivot=MakePivot(SteerMeshes,TEXT("NRSteerPivot"),TEXT("NRSteer"));

    for(const auto& P:AccentMesh)if(P)P->SetVisibility(false,true);
    for(const auto& P:DarkMesh)if(P)P->SetVisibility(false,true);
    for(const auto& P:WheelSteer)if(P)P->SetVisibility(false,true);
    UE_LOG(LogTemp,Display,TEXT("NightRelay user car visual loaded | %s scale=%.4f doorFL=%d wipers=%d/%d steer=%d"),
        *ActiveModelKey,Scale,DoorPivotFL?1:0,WiperPivotL?1:0,WiperPivotR?1:0,SteerPivot?1:0);
    return true;
}

void ANRPlayerRoadPawn::SetDoorOpen(bool bOpen,bool bPlaySound){
    const float Next=bOpen?1.f:0.f;
    if(FMath::Abs(Next-DoorTarget)>0.1f&&bPlaySound){
        NRAudio::PlayDoorClunk(this,GetWorld(),GetActorLocation(),bOpen);
    }
    DoorTarget=Next;
    DoorCloseAt=bOpen?float(FPlatformTime::Seconds()+2.2):0.f;
}

void ANRPlayerRoadPawn::SoundHorn(){
    const double Now=FPlatformTime::Seconds();
    if(Now-LastHornAt<0.42)return;
    LastHornAt=Now;
    NRAudio::PlayHorn(this,GetWorld(),GetActorLocation());
}

void ANRPlayerRoadPawn::UpdateHeadlamps(){
    // LightSetting: 0=OFF, 1=LOW, 2=HIGH, 3=AUTO (always dim-on at dusk/night, ON while driving)
    bool bAutoOn=true;
    if(const auto* GM=GetWorld()?GetWorld()->GetAuthGameMode<ANRGameMode>():nullptr){
        const float H=GM->GetHour();
        bAutoOn=(H>=17.5f||H<6.5f);
    }
    const bool On=(LightSetting==1||LightSetting==2||(LightSetting==3&&bAutoOn));
    const float Intensity=LightSetting==2?78000.f:(LightSetting==1?38000.f:24000.f);
    const float Radius=LightSetting==2?10500.f:5800.f;
    const float OuterCone=LightSetting==2?24.f:38.f;
    if(!HeadSpotL){
        auto MakeSpot=[&](const TCHAR* Name,double Side)->USpotLightComponent*{
            auto* L=NewObject<USpotLightComponent>(this,FName(Name));
            AddInstanceComponent(L);L->SetupAttachment(BodyRig);
            L->SetRelativeLocation(FVector(HeadLampOffset.X,Side*HeadLampOffset.Y,HeadLampOffset.Z));
            L->SetRelativeRotation(FRotator(-6.,0.,0.));
            L->SetLightColor(FLinearColor(1.f,.95f,.86f));
            L->SetCastShadows(false);
            L->RegisterComponent();return L;
        };
        HeadSpotL=MakeSpot(TEXT("NRHeadSpotL"),-1.);
        HeadSpotR=MakeSpot(TEXT("NRHeadSpotR"),1.);
        auto MakeTail=[&](const TCHAR* Name,double Side)->UPointLightComponent*{
            auto* L=NewObject<UPointLightComponent>(this,FName(Name));
            AddInstanceComponent(L);L->SetupAttachment(BodyRig);
            L->SetRelativeLocation(FVector(TailLampOffset.X,Side*TailLampOffset.Y,TailLampOffset.Z));
            L->SetAttenuationRadius(320.f);
            L->SetCastShadows(false);
            L->RegisterComponent();return L;
        };
        TailGlowL=MakeTail(TEXT("NRTailGlowL"),-1.);
        TailGlowR=MakeTail(TEXT("NRTailGlowR"),1.);
    }
    if(HeadSpotL){HeadSpotL->SetRelativeLocation(FVector(HeadLampOffset.X,-HeadLampOffset.Y,HeadLampOffset.Z));HeadSpotL->SetVisibility(On);HeadSpotL->SetIntensity(Intensity);HeadSpotL->SetAttenuationRadius(Radius);HeadSpotL->SetOuterConeAngle(OuterCone);}
    if(HeadSpotR){HeadSpotR->SetRelativeLocation(FVector(HeadLampOffset.X,HeadLampOffset.Y,HeadLampOffset.Z));HeadSpotR->SetVisibility(On);HeadSpotR->SetIntensity(Intensity);HeadSpotR->SetAttenuationRadius(Radius);HeadSpotR->SetOuterConeAngle(OuterCone);}
    const bool Braking=BrakeLamp();
    const bool Rev=BackupLamp();
    const FLinearColor TailColor=Rev?FLinearColor(.95f,.97f,1.f):FLinearColor(1.f,.06f,.04f);
    const float TailPower=Braking?4400.f:(Rev?2600.f:(On?1000.f:0.f));
    if(TailGlowL){TailGlowL->SetRelativeLocation(FVector(TailLampOffset.X,-TailLampOffset.Y,TailLampOffset.Z));TailGlowL->SetLightColor(TailColor);TailGlowL->SetIntensity(TailPower);TailGlowL->SetVisibility(TailPower>1.f);}
    if(TailGlowR){TailGlowR->SetRelativeLocation(FVector(TailLampOffset.X,TailLampOffset.Y,TailLampOffset.Z));TailGlowR->SetLightColor(TailColor);TailGlowR->SetIntensity(TailPower);TailGlowR->SetVisibility(TailPower>1.f);}
}

void ANRPlayerRoadPawn::UpdateArticulation(double Dt){
    const double Now=FPlatformTime::Seconds();
    if(!bAccessManaged){
        if(DoorTarget>0.5f&&(FMath::Abs(State.speed)>1.2||(DoorCloseAt>0.f&&Now>DoorCloseAt)))SetDoorOpen(false,true);
        const float Position=FMath::FInterpConstantTo(DoorAngle,DoorTarget*58.f,float(Dt),82.f);
        if(Position!=DoorAngle)SetAccessPose(Position/58.f,0.f,false);
    }
    if(SteerPivot){
        SteerPivot->SetRelativeRotation(FRotator(0.f,0.f,float(State.steer*135.)));
    }
    if(WiperMode>0){
        const float PrevSin=FMath::Sin(WiperPhase);
        WiperPhase+=float(Dt)*(WiperMode==2?5.8f:3.1f);
        const float CurSin=FMath::Sin(WiperPhase);
        if((PrevSin<=0.f&&CurSin>0.f)&&Now-LastWiperSoundAt>.35){
            LastWiperSoundAt=Now;
            NRAudio::PlayWiperSweep(this,GetWorld(),GetActorLocation());
        }
    }else{
        WiperPhase=-1.5707963f;
    }
    WiperProgress=WiperMode?(.5f+.5f*FMath::Sin(WiperPhase)):FMath::FInterpTo(WiperProgress,0.f,float(Dt),7.f);
    const float TargetWiperAngle=WiperProgress*72.f;
    if(WiperPivotL)WiperPivotL->SetRelativeRotation(FRotator(0.f,0.f,TargetWiperAngle));
    if(WiperPivotR)WiperPivotR->SetRelativeRotation(FRotator(0.f,0.f,TargetWiperAngle));
    UpdateHeadlamps();
}

bool ANRPlayerRoadPawn::RestoreSportVisual(){
    // Exact cooked assets used by the locally installed Epic SportsCar
    // template. This is a visual-only assembly, not a new vehicle controller.
    auto* Body=LoadObject<UStaticMesh>(nullptr,TEXT("/Game/Vehicles/SportsCar/SM_SportsCar.SM_SportsCar"),nullptr,LOAD_NoWarn);
    auto* Glass=LoadObject<UStaticMesh>(nullptr,TEXT("/Game/Vehicles/SportsCar/SM_SportsCar_Glass.SM_SportsCar_Glass"),nullptr,LOAD_NoWarn);
    auto* Wheel=LoadObject<UStaticMesh>(nullptr,TEXT("/Game/Vehicles/SportsCar/SM_SportsCar_Wheel.SM_SportsCar_Wheel"),nullptr,LOAD_NoWarn);
    if(!Body||!Glass||!Wheel||Body->GetStaticMaterials().Num()<2)return false;
    const UMaterialInterface* Paint=nullptr;
    for(int32 i=0;i<Body->GetStaticMaterials().Num();++i)
        if(const auto* M=Body->GetMaterial(i);M&&M->GetFName()==FName(TEXT("MI_SportsCarBody"))){Paint=M;break;}
    if(!Paint)return false;
    constexpr double Fit=.76;
    auto* View=NewObject<USceneComponent>(this,TEXT("OriginalSportsCarVisual"));
    SportsRoot=View;
    AddInstanceComponent(View);View->SetupAttachment(BodyRig);
    View->SetRelativeLocation(FVector(-9.2,0.,-67.1));View->SetRelativeScale3D(FVector(Fit));
    View->RegisterComponent();
    auto PartView=[&](const TCHAR* Name,USceneComponent* Parent,UStaticMesh* Mesh){
        auto* P=NewObject<UStaticMeshComponent>(this,FName(Name));
        AddInstanceComponent(P);P->SetupAttachment(Parent);P->SetStaticMesh(Mesh);
        P->SetCollisionProfileName(TEXT("NoCollision"));P->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        P->SetGenerateOverlapEvents(false);P->SetCanEverAffectNavigation(false);
        P->RegisterComponent();return P;
    };
    PartView(TEXT("OriginalSportsBody"),View,Body);
    PartView(TEXT("OriginalSportsGlass"),View,Glass);
    // Wheel bone reference positions of the original installed template.
    // Uniformly fit its silhouette to the unchanged collision chassis.
    const FVector WheelPoints[]={FVector(135,-90,25),FVector(135,90,25),FVector(-129.2,-90,26.5),FVector(-129.2,90,26.5)};
    const TCHAR* TireNames[]={TEXT("OriginalSportFL"),TEXT("OriginalSportFR"),TEXT("OriginalSportRL"),TEXT("OriginalSportRR")};
    const TCHAR* PivotNames[]={TEXT("OriginalSportPivotFL"),TEXT("OriginalSportPivotFR"),TEXT("OriginalSportPivotRL"),TEXT("OriginalSportPivotRR")};
    for(const auto& P:AccentMesh)if(P)P->SetVisibility(false,true);
    for(const auto& P:DarkMesh)if(P)P->SetVisibility(false,true);
    for(const auto& P:WheelSteer)if(P)P->SetVisibility(false,true);
    WheelSteer.Reset();WheelMesh.Reset();
    for(int32 i=0;i<4;++i){
        auto* P=NewObject<USceneComponent>(this,FName(PivotNames[i]));
        AddInstanceComponent(P);P->SetupAttachment(View);P->SetRelativeLocation(WheelPoints[i]);P->RegisterComponent();
        WheelSteer.Add(P);
        auto* Tire=PartView(TireNames[i],P,Wheel);
        Tire->SetRelativeRotation(FRotator(0,i%2?0.:180.,0.));
        WheelMesh.Add(Tire);
    }
    UE_LOG(LogTemp,Display,TEXT("NightRelay player car visual | original SportsCar | body=%s | glass=%s | wheel=%s | paint=%s"),
        *Body->GetPathName(),*Glass->GetPathName(),*Wheel->GetPathName(),*Paint->GetPathName());
    return true;
}
void ANRPlayerRoadPawn::BeginPlay(){
    Super::BeginPlay();
#if !UE_BUILD_SHIPPING
    int32 Cap=0;
    if(FParse::Value(FCommandLine::Get(),TEXT("NRDriveProfile="),Cap)){
        if(Cap==160)Profile=NRRoadCar::Profile::Test160;
        else if(Cap==220)Profile=NRRoadCar::Profile::Test220;
        else if(Cap==300)Profile=NRRoadCar::Profile::Test300;
    }
#endif
    bool bLoadOriginal=true;
#if !UE_BUILD_SHIPPING
    if(FApp::IsUnattended()&&FParse::Param(FCommandLine::Get(),TEXT("NRDrivingOldCarVisual"))&&
       !FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_WORLD_DIR")).IsEmpty()&&
       !FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_SAVE_DIR")).IsEmpty())bLoadOriginal=false;
#endif
    bUserCarVisual=bLoadOriginal&&LoadUserCarVisual();
    if(bUserCarVisual){
        bUserCarVisual=PrepareOriginalPort(UserCarRoot,FactoryDoor);
        if(bUserCarVisual){UpdateHeadlamps();return;}
        if(UserCarRoot)UserCarRoot->SetVisibility(false,true);DoorPivotFL=nullptr;
    }
    bOriginalSportVisual=bLoadOriginal&&RestoreSportVisual();
    if(bOriginalSportVisual){
        bOriginalSportVisual=PrepareOriginalPort(SportsRoot,FBox(ForceInit));
        if(bOriginalSportVisual){UpdateHeadlamps();return;}
        if(SportsRoot)SportsRoot->SetVisibility(false,true);
    }
    SetTrim(0);
    UE_LOG(LogTemp,Display,TEXT("NightRelay player car visual | generic fallback"));
    if(auto* Accent=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/NightRelayGenerated/M_DoorDetail.M_DoorDetail")))
        for(const auto& P:AccentMesh)if(P)P->SetMaterial(0,Accent);
    if(auto* Dark=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/NightRelayGenerated/M_Road.M_Road")))
        for(const auto& P:DarkMesh)if(P)P->SetMaterial(0,Dark);
}
bool ANRPlayerRoadPawn::SupportedSpawn(UWorld* World,FVector At,double Yaw,const AActor* Driver,int32 ExpectedGrade,FTransform& Out,bool PreferFit){
    const UPrimitiveComponent* Common=nullptr;int32 RoadWheels=0,DeckWheels=0;
    const auto G=RoadSupport(World,At,Yaw,Driver,&Common,&RoadWheels,&DeckWheels);
    if(!G.supported||(ExpectedGrade>=0&&(RoadWheels!=4||(ExpectedGrade==0?DeckWheels!=0:DeckWheels!=4))))return false;
    const double Pitch=FMath::RadiansToDegrees(G.pitch),Roll=-FMath::RadiansToDegrees(G.roll);
    At.Z=G.centre*100.+Ride;
    FCollisionQueryParams Q(SCENE_QUERY_STAT(NRSharedRoadSpawn),true,Driver);
    const FCollisionResponseParams Responses(GetDefault<ANRPlayerRoadPawn>()->Chassis->GetCollisionResponseToChannels());
    const auto Shape=FCollisionShape::MakeBox(GetDefault<ANRPlayerRoadPawn>()->Chassis->GetUnscaledBoxExtent());
    const FRotator Level(0,Yaw,0);
    auto Empty=[&](const FRotator& Rot){return !World->OverlapBlockingTestByChannel(At,Rot.Quaternion(),ECC_Vehicle,Shape,Q,Responses);};
    const bool CanFit=Common&&RoadWheels==4&&std::max(std::abs(Pitch),std::abs(Roll))<=12.;
    const FRotator Fitted(Pitch,Yaw,Roll);
    if(PreferFit&&CanFit&&Empty(Fitted)){Out=FTransform(Fitted,At);return true;}
    if(Empty(Level)){Out=FTransform(Level,At);return true;}
    // Begin on the very same four-wheel plane used while moving. Nothing is
    // raised, ignored, disabled or translated through terrain or obstacles.
    if(!CanFit||!Empty(Fitted))return false;
    Out=FTransform(Fitted,At);return true;
}
bool ANRPlayerRoadPawn::SupportedRunout(UWorld* World,const FTransform& Start,const AActor* Driver,int32 ExpectedGrade){
    // Check the first metre before a vehicle exists. Never move or teleport
    // an actor to perform these queries.
    FCollisionQueryParams Query(SCENE_QUERY_STAT(NRSharedRoadRunout),true,Driver);
    const auto* Default=GetDefault<ANRPlayerRoadPawn>();
    const FCollisionResponseParams Responses(Default->Chassis->GetCollisionResponseToChannels());
    const auto Shape=FCollisionShape::MakeBox(Default->Chassis->GetUnscaledBoxExtent());
    const double Yaw=Start.Rotator().Yaw;
    const FVector Forward=FRotator(0.,Yaw,0.).Vector();
    auto Last=Start;
    for(double Step:{18.,38.,65.,100.}){
        FTransform Next;
        if(!SupportedSpawn(World,Start.GetLocation()+Forward*Step,Yaw,Driver,ExpectedGrade,Next,true)||
           FMath::Abs(Last.GetLocation().Z-Next.GetLocation().Z)>26.)return false;
        const double Angle=FMath::RadiansToDegrees(Last.GetRotation().AngularDistance(Next.GetRotation()));
        if(!FMath::IsFinite(Angle)||Angle>12.)return false;
        const int32 Samples=FMath::Max(1,FMath::CeilToInt(Angle/1.5));
        for(int32 I=1;I<=Samples;++I){
            const auto Rot=FQuat::Slerp(Last.GetRotation(),Next.GetRotation(),double(I)/Samples);
            if(World->OverlapBlockingTestByChannel(Last.GetLocation(),Rot,ECC_Vehicle,Shape,Query,Responses))return false;
        }
        FHitResult Hit;
        if(World->SweepSingleByChannel(Hit,Last.GetLocation(),Next.GetLocation(),Next.GetRotation(),ECC_Vehicle,Shape,Query,Responses)||
           Hit.bStartPenetrating)return false;
        Last=Next;
    }
    return true;
}
bool ANRPlayerRoadPawn::FindSpawn(UWorld* World,const FVector& At,double Yaw,const AActor* Driver,FTransform& Spawn){
    if(!World||At.ContainsNaN()||!FMath::IsFinite(Yaw))return false;
    const FRotator Rot(0,Yaw,0);
    FCollisionQueryParams Q(SCENE_QUERY_STAT(NRPlayerCarSpawn),false);
    if(Driver)Q.AddIgnoredActor(Driver);
    FCollisionObjectQueryParams Objects;
    for(auto Ch:{ECC_WorldStatic,ECC_WorldDynamic,ECC_Pawn,ECC_PhysicsBody,ECC_Vehicle})Objects.AddObjectTypesToQuery(Ch);
    // Prefer ahead; adjacent space lets a player start on a narrow street
    // without spawning a vehicle inside a building, actor, or parked car.
    for(const auto& Delta:{FVector(480,0,0),FVector(310,235,0),FVector(310,-235,0),FVector(-455,0,0)}){
        FVector P=At+Rot.RotateVector(Delta);
        FTransform Candidate;
        if(!SupportedSpawn(World,P,Yaw,Driver,-1,Candidate))continue;
        P=Candidate.GetLocation();
        if(FMath::Abs(P.Z-At.Z)>145.||World->OverlapAnyTestByObjectType(P,Candidate.GetRotation(),Objects,FCollisionShape::MakeBox(FVector(202,94,62)),Q))continue;
        // Don't spawn through a wall into a visually inaccessible courtyard.
        FHitResult H;
        if(World->LineTraceSingleByChannel(H,At+FVector(0,0,35),P+FVector(0,0,35),ECC_Visibility,Q))continue;
        if(!SupportedRunout(World,Candidate,Driver,-1))continue;
        Spawn=Candidate;return true;
    }
    return false;
}
void ANRPlayerRoadPawn::SetDrivingInput(double Throttle,double Turn,bool Reverse,bool Handbrake,bool Menu){
    Controls={Throttle,Turn,Reverse,Handbrake,Menu};
}
void ANRPlayerRoadPawn::Park(){Controls={};State={};MotionVelocity=FVector::ZeroVector;}
FString ANRPlayerRoadPawn::DrivingStatus() const{
    const TCHAR* Mode=Controls.menu?TEXT("PARKED"):bBlocked?TEXT("BLOCKED"):!bContact?TEXT("CHECKING GROUND"):Controls.reversing?TEXT("REVERSE"):TEXT("DRIVE");
    if(Profile!=NRRoadCar::Profile::Standard)return FString::Printf(TEXT("%s | %.0f km/h | TEST %d | R direction | E exit"),Mode,FMath::Abs(State.speed)*3.6,FMath::RoundToInt(NRRoadCar::TopSpeed(Profile)*3.6));
    const TCHAR* Lamp=LightSetting==2?TEXT("HIGH"):LightSetting==1?TEXT("LOW"):LightSetting==3?TEXT("AUTO"):TEXT("OFF");
    return FString::Printf(TEXT("%s   /   %s   /   L  %s"),*ActiveModelKey,Mode,Lamp);
}
FVector ANRPlayerRoadPawn::EstimatedContactPoint() const{return GetActorLocation()-FVector(0.,0.,Ride);}
void ANRPlayerRoadPawn::FollowRoadCorrection(double DeltaCM){
    if(!FMath::IsFinite(DeltaCM)||bRebasePending)return;
    SetActorLocation(GetActorLocation()+FVector::UpVector*DeltaCM,false,nullptr,ETeleportType::TeleportPhysics);
    bGroundFitted=false;
}
void ANRPlayerRoadPawn::CompleteRoadWarp(const FTransform& Landing){
    if(Landing.ContainsNaN())return;
    Park();SupportGrace=0.;
    bContact=false;bBlocked=false;bGroundFitted=false;bRebasePending=true;
    SetActorLocationAndRotation(Landing.GetLocation(),Landing.GetRotation(),false,nullptr,ETeleportType::TeleportPhysics);
}
void ANRPlayerRoadPawn::RebaseToRoad(const FVector& GroundEstimate,bool KeepMotion){
    if(GroundEstimate.ContainsNaN())return;
    if(!KeepMotion)Park();
    SupportGrace=KeepMotion?.8:0.;
    bContact=false;bBlocked=false;bGroundFitted=false;bRebasePending=true;
    // The local map changed its origin, not the vehicle's geographic point.
    // Preserve horizontal world position from the accepted region transform
    // and reacquire actual wheel support before accelerating again.
    SetActorLocation(GroundEstimate+FVector(0,0,Ride),false,nullptr,ETeleportType::TeleportPhysics);
}
void ANRPlayerRoadPawn::Advance(double Dt){
    bool Custom=Profile==NRRoadCar::Profile::Standard;
#if !UE_BUILD_SHIPPING
    if(bDrivingQA)Custom=false;
#endif
    const double Grade=FMath::DegreesToRadians(BodyRig->GetComponentRotation().Pitch);
    const auto Step=Custom?NRRoadCar::Drive(State,Controls,Dt,Trim,Grade):NRRoadCar::Step(State,Controls,Dt,Profile);
    const FVector Before=GetActorLocation();const double Yaw=GetActorRotation().Yaw;
    const FRotator NextRot(0,Yaw+FMath::RadiansToDegrees(Step.yaw),0);
    const FRotator MidRot(0,Yaw+FMath::RadiansToDegrees(Step.yaw)*.5,0);
    FVector Next=Before+MidRot.RotateVector(FVector(Step.distance*100.,0,0));
    const UPrimitiveComponent* FourWheels=nullptr;
    int32 RoadWheels=0,DeckWheels=0;
    FString WheelAudit;
    FString* AuditPtr=nullptr;
#if !UE_BUILD_SHIPPING
    if(bDrivingQA&&(FParse::Param(FCommandLine::Get(),TEXT("NRVisitChainQA"))||
                   FParse::Param(FCommandLine::Get(),TEXT("NRWheelContactQA"))))AuditPtr=&WheelAudit;
#endif
    bool ExtendedSuspension=false;
    const auto ExistingPose=GetActorRotation();
    const auto Ground=RoadSupport(GetWorld(),Next,NextRot.Yaw,this,&FourWheels,&RoadWheels,&DeckWheels,AuditPtr,
        &ExtendedSuspension,bGroundFitted?&ExistingPose:nullptr);
#if !UE_BUILD_SHIPPING
    if(AuditPtr&&(ExtendedSuspension||!Ground.supported)&&!WheelAudit.IsEmpty())
        UE_LOG(LogTemp,Display,TEXT("NightRelay wheel-contact probe | XY %.1f %.1f | step %.4f s | %s"),Next.X,Next.Y,Dt,*WheelAudit);
#endif
    bContact=Ground.supported;bBlocked=false;
    State=Step.state;
    if(!Ground.supported||!NRRoadCar::Reachable(Ground.centre+Ride*.01-Before.Z*.01,Step.distance)){
#if !UE_BUILD_SHIPPING
        if(!Ground.supported){++MissingSupport;if(!WheelAudit.IsEmpty())QALastBlock=MoveTemp(WheelAudit);}else ++HeightStops;
#endif
        State.speed=0.;bBlocked=true;return;
    }
    Next.Z=Ground.centre*100.+Ride;
#if !UE_BUILD_SHIPPING
    LargestWheelHeightCm=FMath::Max(LargestWheelHeightCm,FMath::Abs(Next.Z-Before.Z));
#endif
    FHitResult Hit;
    // The root box is the actual swept body, not one of the visual wheels.
    // A streamed-out road or blocking object stops the car, not the software.
    const auto IsHit=[&](){return Hit.bBlockingHit||Hit.bStartPenetrating;};
    const double Pitch=FMath::RadiansToDegrees(Ground.pitch),Roll=-FMath::RadiansToDegrees(Ground.roll);
    const FQuat Fitted=FRotator(Pitch,NextRot.Yaw,Roll).Quaternion();
    const bool bTerrain=FourWheels&&FourWheels->ComponentHasTag(TEXT("NRDriveTerrain"));
    bool bAllowFit=true;
#if !UE_BUILD_SHIPPING
    if(bDrivingQA&&FParse::Param(FCommandLine::Get(),TEXT("NRDrivingNoTerrainFit")))bAllowFit=false;
    if(bDrivingQA&&bTerrain)QALastBlock.Reset();
#endif
    auto Describe=[&](const FHitResult& H,const TCHAR* Path){
#if !UE_BUILD_SHIPPING
        if(!bDrivingQA||(!H.bBlockingHit&&!H.bStartPenetrating))return;
        const auto* C=H.GetComponent();
        const auto* A=H.GetActor();
        QALastBlock=FString::Printf(TEXT("%s actor=%s class=%s component=%s category=%s confirmed-wheel-same=%d road-wheels=%d deck-wheels=%d type=%d face=%d item=%d initial-overlap=%d t=%.4f hit=%s normal=%s from=%s to=%s pitch=%.2f roll=%.2f"),
            Path,*GetNameSafe(A),A?*GetNameSafe(A->GetClass()):TEXT("none"),*GetNameSafe(C),
            C&&C->ComponentHasTag(TEXT("NRDriveTerrain"))?TEXT("terrain"):
            C&&C->ComponentHasTag(TEXT("NRRoadDeck"))?TEXT("road-deck"):
            C&&C->ComponentHasTag(TEXT("NRMappedBuilding"))?TEXT("mapped-building"):TEXT("other"),
            int32(C&&C==FourWheels),RoadWheels,DeckWheels,C?int32(C->GetCollisionObjectType()):-1,H.FaceIndex,H.Item,int32(H.bStartPenetrating),
            H.Time,*H.ImpactPoint.ToCompactString(),*H.ImpactNormal.ToCompactString(),*Before.ToCompactString(),*Next.ToCompactString(),Pitch,Roll);
        if(FParse::Param(FCommandLine::Get(),TEXT("NRVisitChainQA")))QALastBlock+=StructuralContact(H);
#else
        (void)H;(void)Path;
#endif
    };
    auto Occupied=[&](const FVector& Position,const FQuat& Rotation){
        const FCollisionQueryParams Q(SCENE_QUERY_STAT(NRCarTerrainFit),true,this);
        const FCollisionResponseParams Response(Chassis->GetCollisionResponseToChannels());
        return GetWorld()->OverlapBlockingTestByChannel(Position,Rotation,Chassis->GetCollisionObjectType(),
            FCollisionShape::MakeBox(Chassis->GetScaledBoxExtent()),Q,Response);
    };
    auto TryFit=[&](){
        // Orientation alone is not swept by UE. Check the small angular path at
        // the start, then use the original full box and collision channels for
        // the entire translation, and verify the actual end shape again.
        const FQuat From=GetActorQuat();
        const double Angle=FMath::RadiansToDegrees(From.AngularDistance(Fitted));
        if(!FMath::IsFinite(Angle)||Angle>24.||Occupied(Next,Fitted))return false;
        const int32 Count=FMath::Max(1,FMath::CeilToInt(Angle/1.5));
        for(int32 I=1;I<=Count;++I)
            if(Occupied(Before,FQuat::Slerp(From,Fitted,double(I)/Count)))return false;
        constexpr auto MoveFlags=MOVECOMP_NoFlags;
        Chassis->MoveComponent(FVector::ZeroVector,Fitted,false,nullptr,MoveFlags,ETeleportType::None);
        FHitResult FitHit;
        Chassis->MoveComponent(Next-Before,Fitted,true,&FitHit,MoveFlags,ETeleportType::None);
        if(FitHit.bBlockingHit||FitHit.bStartPenetrating||!GetActorLocation().Equals(Next,0.25)){
            Describe(FitHit,TEXT("fitted-attempt"));return false;
        }
        return true;
    };
    // Keep the last measured pose as the starting point for every sweep.
    auto SweepContinuousBank=[&](){
        const FQuat StartRotation=GetActorQuat();
        const double Angle=FMath::RadiansToDegrees(StartRotation.AngularDistance(Fitted));
        const double Travel=FVector::Distance(Before,Next);
        if(!FMath::IsFinite(Angle)||Angle>4.5||Travel>75.)return false;
        const int32 Count=FMath::Max(1,FMath::Max(FMath::CeilToInt(Angle),FMath::CeilToInt(Travel/8.)));
        for(int32 I=1;I<=Count;++I){
            const FQuat R=FQuat::Slerp(StartRotation,Fitted,double(I)/Count);
            const FVector P=FMath::Lerp(Before,Next,double(I)/Count);
            if(Occupied(GetActorLocation(),R)||Occupied(P,R))return false;
            Chassis->MoveComponent(FVector::ZeroVector,R,false,nullptr,MOVECOMP_NoFlags,ETeleportType::None);
            FHitResult H;
            Chassis->MoveComponent(P-GetActorLocation(),R,true,&H,MOVECOMP_NoFlags,ETeleportType::None);
            if(H.bBlockingHit||H.bStartPenetrating||!GetActorLocation().Equals(P,.25)){
                Describe(H,TEXT("bank-continuous"));
                return false;
            }
        }
        return true;
    };
    bool bUsedFit=false;
    {
        FScopedMovementUpdate Scoped(Chassis,EScopedUpdate::DeferredUpdates);
        const double Tilt=std::max(std::abs(Pitch),std::abs(Roll));
        const FRotator PreviousHull=GetActorRotation();
        const bool ExistingFit=bGroundFitted||std::abs(PreviousHull.Pitch)>=.7||std::abs(PreviousHull.Roll)>=.7;
        const bool TerrainFit=ExistingFit&&bTerrain&&NRRoadQA::PermitTerrainFit(true,false,false,true,true,1.,Pitch,Roll)&&Tilt>=.7;
        // The original box is rotated by proven wheel support before it noses
        // into gentle banking. No collider, channel or surface is excluded.
        const bool DeckFit=NRRoadQA::PermitDeckFit(RoadWheels,DeckWheels,true,false,false,false,0.,Pitch,Roll)&&
            (bGroundFitted||Tilt>=3.0);
        const bool ContinueFit=bAllowFit&&(TerrainFit||DeckFit);
        const bool BankContinuation=bAllowFit&&ExistingFit&&bTerrain&&DeckWheels==0&&RoadWheels==4&&Tilt>18.1&&
            NRRoadQA::ContinueMeasuredBank(PreviousHull.Pitch,PreviousHull.Roll,Pitch,Roll);
        if(BankContinuation){
            bUsedFit=SweepContinuousBank();
            if(!bUsedFit)Scoped.RevertMove();
#if !UE_BUILD_SHIPPING
            if(bUsedFit&&AuditPtr&&Step.distance>.005)UE_LOG(LogTemp,Display,TEXT("NightRelay fitted bank continuation | XY %.1f %.1f | pitch %.2f roll %.2f"),Next.X,Next.Y,Pitch,Roll);
#endif
        }else if(ContinueFit){
            bUsedFit=TryFit();
            if(!bUsedFit)Scoped.RevertMove();
        }
        if(BankContinuation&&!bUsedFit){
            // Retain previous collision-free pose, not a horizontal reset.
            Hit.bBlockingHit=true;
        }else if(!bUsedFit){
            Chassis->MoveComponent(Next-Before,NextRot.Quaternion(),true,&Hit,MOVECOMP_NoFlags,ETeleportType::None);
            if(IsHit()){
                Describe(Hit,TEXT("level-hull"));
                const FHitResult Original=Hit;
                const bool TerrainContact=bTerrain&&Hit.GetComponent()==FourWheels&&
                    NRRoadQA::PermitTerrainFit(false,Hit.bBlockingHit,Hit.bStartPenetrating,true,true,Hit.ImpactNormal.Z,Pitch,Roll);
                const bool DeckContact=NRRoadQA::PermitDeckFit(RoadWheels,DeckWheels,false,Hit.bBlockingHit,Hit.bStartPenetrating,
                    Hit.GetComponent()&&Hit.GetComponent()->ComponentHasTag(TEXT("NRRoadDeck")),Hit.ImpactNormal.Z,Pitch,Roll);
                if(bAllowFit&&(TerrainContact||DeckContact)){
                    Scoped.RevertMove();
                    bUsedFit=TryFit();
                    if(bUsedFit){
#if !UE_BUILD_SHIPPING
                        if(bDrivingQA){++QATerrainFits;UE_LOG(LogTemp,Display,TEXT("NightRelay %s hull fit | %s"),DeckContact?TEXT("deck"):TEXT("terrain"),*QALastBlock);}
#endif
                        Hit=FHitResult();
                    }else{
                        Scoped.RevertMove();
                        Chassis->MoveComponent(Next-Before,NextRot.Quaternion(),true,&Hit,MOVECOMP_NoFlags,ETeleportType::None);
                        if(!IsHit())Hit=Original;
                    }
                }
            }
        }
    }
    bGroundFitted=bUsedFit;
    const double ImpactSpeed=FMath::Abs(State.speed);
    if(ImpactSpeed>2.2){
        NRImpact::Bumper(this,Before,GetActorLocation(),NextRot.Quaternion(),Chassis->GetScaledBoxExtent(),ImpactSpeed);
        if(IsHit()&&Hit.GetComponent()&&!Hit.bStartPenetrating){
            const auto Direction=(Next-Before).GetSafeNormal();
            const double NormalSpeed=ImpactSpeed*FMath::Max(0.,-FVector::DotProduct(Direction,Hit.ImpactNormal));
            if(NormalSpeed>=2.2&&NRImpact::Apply(GetWorld(),Hit,Direction,float(FMath::Min(850.,2.26*NormalSpeed*NormalSpeed)),true)){
                State.speed*=.73;
                const auto Remain=Next-GetActorLocation();Hit=FHitResult{};
                if(!Remain.IsNearlyZero())Chassis->MoveComponent(Remain*.73,NextRot.Quaternion(),true,&Hit,MOVECOMP_NoFlags,ETeleportType::None);
            }
        }
    }
    if(IsHit()){
#if !UE_BUILD_SHIPPING
        ++SweepStops;
#endif
        State.speed=0.;bBlocked=true;
    }
    WheelPhase=FMath::Fmod(WheelPhase+FMath::RadiansToDegrees(Step.distance/(bOriginalSportVisual?.2984:.31)),360.);
    BodyRig->SetRelativeRotation(GetActorQuat().Inverse()*Fitted);
    if(bAlternateBody){
        for(int32 I=0;I<TouringWheels.Num();I++)if(auto* Rim=TouringWheels[I].Get()){
            Rim->SetRelativeRotation(FRotator(-WheelPhase,I<2?State.steer*26.:0.,0.));
        }
        const bool Braking=Controls.handbrake||Controls.throttle<-.12||Controls.menu;
        if(Braking!=bLitBrake||Controls.reversing!=bLitReverse)UpdateRunningLights(Braking,Controls.reversing);
        return;
    }
    for(int32 I=0;I<WheelSteer.Num()&&I<WheelMesh.Num();++I){
        WheelSteer[I]->SetRelativeRotation(FRotator(0,I<2?State.steer*27.:0,0));
        if(bOriginalSportVisual)
            WheelMesh[I]->SetRelativeRotation(FRotator(0,I%2?0.:180.,0.).Quaternion()*FRotator(I%2?WheelPhase:-WheelPhase,0,0).Quaternion());
        else WheelMesh[I]->SetRelativeRotation(FRotator(WheelPhase,0,90));
    }
}
#if !UE_BUILD_SHIPPING
bool ANRPlayerRoadPawn::DrivingQASpawn(UWorld* World,FVector At,double Yaw,FTransform& Out){
    const auto G=RoadSupport(World,At,Yaw,nullptr);
    if(!G.supported)return false;
    At.Z=G.centre*100.+Ride;
    Out=FTransform(FRotator(0.,Yaw,0.),At);
    return true;
}
bool ANRPlayerRoadPawn::StepTunnelDriveQA(double Steer,double Throttle){
    SetDrivingInput(Throttle,Steer,false,false,false);Advance(1./120.);return bContact&&!bBlocked;
}
#endif
void ANRPlayerRoadPawn::Tick(float DeltaSeconds){
    Super::Tick(DeltaSeconds);
    const double Dt=NRRoadCar::clamp(DeltaSeconds,0.,NRRoadCar::kFrameLimit);
    if(!GetController()||Dt<=0.){Park();if(Dt>0.&&(DoorAngle>0.f||DoorTarget>.1f))UpdateArticulation(Dt);return;}
    if(bRebasePending){
        const FVector At=GetActorLocation();
        const auto G=RoadSupport(GetWorld(),At,GetActorRotation().Yaw,this);
        if(!G.supported||FMath::Abs(At.Z-G.centre*100.-Ride)>120.){
            MotionVelocity=FVector::ZeroVector;
            SupportGrace=FMath::Max(0.,SupportGrace-Dt);
            if(SupportGrace<=0.)State={};
            return;
        }
        const FVector Supported(At.X,At.Y,G.centre*100.+Ride);
        FCollisionQueryParams Q(SCENE_QUERY_STAT(NRPlayerCarRebaseSpace),false,this);
        if(GetWorld()->OverlapBlockingTestByChannel(Supported,GetActorQuat(),ECC_Vehicle,
           FCollisionShape::MakeBox(Chassis->GetScaledBoxExtent()),Q)){State={};bBlocked=true;return;}
        // No motion/contact is advertised while the new terrain cooks.
        SetActorLocation(Supported,false,nullptr,ETeleportType::TeleportPhysics);
        bRebasePending=false;SupportGrace=0.;MotionVelocity=FVector::ZeroVector;
    }
#if !UE_BUILD_SHIPPING
    if(bDrivingQA)SetDrivingInput(QAThrottle,QATurn,false,false,false);
#endif
    const FVector Before=GetActorLocation();
    double Remaining=Dt;
    while(Remaining>0.00001){
        const double Step=FMath::Min(Remaining,FMath::Min(NRRoadCar::MotionStep(Profile,State.speed),.80/(FMath::Abs(State.speed)+.40)));Advance(Step);Remaining-=Step;
        if(bBlocked)break;
    }
    MotionVelocity=(GetActorLocation()-Before)/Dt;
    UpdateArticulation(Dt);
    if(Chase){
        const float SpeedRatio=float(FMath::Clamp(FMath::Abs(State.speed)/36.,0.,1.));
        const float TargetFov=66.f+SpeedRatio*16.f;
        Chase->SetFieldOfView(FMath::FInterpTo(Chase->FieldOfView,TargetFov,float(Dt),6.5f));
        static double NextEngineAt=0.;
        const double Now=FPlatformTime::Seconds();
        if(Now>=NextEngineAt){
            NextEngineAt=Now+(SpeedRatio>.05f?0.12:0.20);
            NRAudio::PlayEnginePulse(this,GetWorld(),GetActorLocation(),SpeedRatio);
        }
        // Tire squeal audio only (legacy exhaust/muffler sphere smoke puffs removed).
        const double AbsSpeed=FMath::Abs(State.speed);
        const bool bDrifting=AbsSpeed>7.5&&(FMath::Abs(State.steer)>0.38||Controls.handbrake);
        if(bDrifting&&Now-LastSkidSoundAt>=0.21){
            LastSkidSoundAt=Now;
            NRAudio::PlayTireSkid(this,GetWorld(),GetActorLocation(),float(FMath::Clamp((AbsSpeed-7.0)/18.0,0.25,1.0)));
        }
    }
}
#include "NRStreetCars.h"
namespace {
bool AttachUserTrafficModel(AActor* Owner,USceneComponent* Base,uint32 Seed){
    if(!Owner||!Base)return false;
    struct FCachedTraffic {
        FString Name;
        double TargetLen=450.;
        NRUserModels::FModelInfo Info;
        bool bLoaded=false;
        bool bValid=false;
        TArray<TWeakObjectPtr<UStaticMesh>> Static;
        TArray<TWeakObjectPtr<USkeletalMesh>> Skeletal;
        FBox Bounds;
    };
    static bool bScanned=false;
    static TArray<FCachedTraffic> Fleet;
    if(!bScanned){
        bScanned=true;
        static const struct { const TCHAR* Key; double Len; } Specs[]={
            {TEXT("KeiTruck"),347.},{TEXT("Kaorax"),342.},
            {TEXT("Patrol"),499.},{TEXT("Taxi"),456.},{TEXT("SUV"),494.},
            {TEXT("Hatch"),433.},{TEXT("Minivan"),496.},{TEXT("KeiCar"),350.},
            {TEXT("AmbulanceCar"),664.},{TEXT("BoxTruck"),655.},
            {TEXT("DumpTruck"),725.},{TEXT("FireEngine"),840.}
        };
        for(const auto& Spec:Specs){
            const NRUserModels::FModelInfo Info=NRUserModels::Find(Spec.Key);
            if(!Info.bFound)continue;
            FCachedTraffic Entry;Entry.Name=Spec.Key;Entry.TargetLen=Spec.Len;Entry.Info=Info;Entry.Bounds=FBox(ForceInit);
            Fleet.Add(MoveTemp(Entry));
        }
        UE_LOG(LogTemp,Display,TEXT("NightRelay user traffic catalog ready | %d models"),Fleet.Num());
    }
    if(Fleet.IsEmpty())return false;
    FCachedTraffic& Pick=Fleet[Seed%uint32(Fleet.Num())];
    // Lazy-load one model on demand instead of spiking memory with all 13 vehicles at once.
    if(Pick.bLoaded&&Pick.bValid){
        for(const auto& W:Pick.Static)if(!W.IsValid()){Pick.bLoaded=false;break;}
        if(Pick.bLoaded)for(const auto& W:Pick.Skeletal)if(!W.IsValid()){Pick.bLoaded=false;break;}
    }
    if(!Pick.bLoaded){
        Pick.bLoaded=true;Pick.bValid=false;Pick.Static.Reset();Pick.Skeletal.Reset();Pick.Bounds=FBox(ForceInit);
        for(const FString& P:Pick.Info.StaticMeshes){
            if(auto* M=LoadObject<UStaticMesh>(nullptr,*P,nullptr,LOAD_NoWarn)){
                Pick.Static.Add(M);Pick.Bounds+=M->GetBoundingBox();
            }
        }
        // Always load skeletal parts too (front-03 doors/mirrors/side glass are SkeletalMeshes).
        for(const FString& P:Pick.Info.SkeletalMeshes){
            if(auto* SM=LoadObject<USkeletalMesh>(nullptr,*P,nullptr,LOAD_NoWarn)){
                Pick.Skeletal.Add(SM);Pick.Bounds+=SM->GetBounds().GetBox();
            }
        }
        const auto CompleteBody=[&](const FBox& Box){
            if(!Box.IsValid||!Pick.Bounds.IsValid)return false;
            const auto Overall=Pick.Bounds.GetSize(),Part=Box.GetSize();
            const bool AlongY=Overall.Y>Overall.X;
            return (AlongY?Part.Y:Part.X)>FMath::Max(Overall.X,Overall.Y)*.57&&
                   (AlongY?Part.X:Part.Y)>FMath::Min(Overall.X,Overall.Y)*.46&&
                   Part.Z>Overall.Z*.16&&Box.Max.Z>Pick.Bounds.Min.Z+Overall.Z*.52;
        };
        bool BodyPresent=false;
        for(const auto& W:Pick.Static)if(auto* Mesh=W.Get())BodyPresent|=CompleteBody(Mesh->GetBoundingBox());
        for(const auto& W:Pick.Skeletal)if(auto* Mesh=W.Get())BodyPresent|=CompleteBody(Mesh->GetBounds().GetBox());
        // Accept multi-material merged custom vehicles even when no single material mesh covers 57% of the hull.
        Pick.bValid=BodyPresent||(Pick.Static.Num()>=1&&Pick.Bounds.IsValid&&Pick.Bounds.GetSize().GetMax()>0.5);

        UE_LOG(LogTemp,Display,TEXT("NightRelay user traffic lazy-loaded | %s static=%d skel=%d valid=%d"),
            *Pick.Name,Pick.Static.Num(),Pick.Skeletal.Num(),int32(Pick.bValid));
    }
    if(!Pick.bValid)return false;
    const FVector Size=Pick.Bounds.GetSize();
    const double Longest=FMath::Max(1.0,FMath::Max(Size.X,Size.Y));
    const double Scale=Pick.TargetLen/Longest;
    const float YawDeg=(Size.Y>Size.X)?-90.f:0.f;
    const FVector Center=Pick.Bounds.GetCenter();
    auto* Pivot=NewObject<USceneComponent>(Owner);
    Owner->AddInstanceComponent(Pivot);Pivot->SetMobility(EComponentMobility::Movable);
    Pivot->SetupAttachment(Base);
    Pivot->SetRelativeRotation(FRotator(0.f,YawDeg,0.f));
    Pivot->SetRelativeScale3D(FVector(Scale));
    const FVector Shift(-Center.X,-Center.Y,-Pick.Bounds.Min.Z);
    Pivot->SetRelativeLocation(FRotator(0.f,YawDeg,0.f).RotateVector(Shift*Scale)+FVector(0.f,0.f,-50.f));
    Pivot->RegisterComponent();
    for(const auto& WM:Pick.Static)if(UStaticMesh* M=WM.Get()){
        auto* C=NewObject<UStaticMeshComponent>(Owner);Owner->AddInstanceComponent(C);
        C->SetMobility(EComponentMobility::Movable);C->SetStaticMesh(M);
        C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        C->SetCanEverAffectNavigation(false);
        C->SetupAttachment(Pivot);C->RegisterComponent();
    }
    for(const auto& WSM:Pick.Skeletal)if(USkeletalMesh* SM=WSM.Get()){
        auto* C=NewObject<USkeletalMeshComponent>(Owner);Owner->AddInstanceComponent(C);
        C->SetMobility(EComponentMobility::Movable);C->SetSkeletalMeshAsset(SM);
        C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        C->SetCanEverAffectNavigation(false);
        C->SetupAttachment(Pivot);C->RegisterComponent();
    }
    return true;
}
}
// A parked car shares its silhouette and paint with the traffic fleet.
// Fixed wheels and unlit lenses are part of one draw section.
bool FNRStreetCar::Parked(AActor* Owner,USceneComponent* Base,uint32 Seed){
    if(AttachUserTrafficModel(Owner,Base,Seed))return true;
    using namespace NRHardware;
    const int32 Variant=int32(Seed%6u);
    FParts B;
    NRCoachwork::Assemble(B,Variant,int32((Seed/11u)%12u));
    const auto Steel=Alloy({.35f,.366f,.39f});
    const auto Black=Matte({.017f,.02f,.024f});
    for(double Side:{-1.,1.}){
        for(double Axle:{-123.,123.}){
            const FVector Hub(Axle,77.*Side,-48.);
            const auto Y=FVector::RightVector*Side;
            B.Tube(Hub-Y*10.,Hub+Y*10.,29.9,Black,20);
            B.Tube(Hub+Y*10.,Hub+Y*10.9,21.,NRCoachwork::Lip,18);
            B.Torus(Hub+Y*11.,Y,20.4,1.05,Steel,18,4);
            B.Tube(Hub+Y*11.,Hub+Y*12.,5.7,Steel,10);
            const int32 Spokes=NRCoachwork::Spec(Variant).Spokes;
            for(int32 K=0;K<Spokes;++K){
                const double A=2.*UE_DOUBLE_PI*K/Spokes;
                const FVector V(FMath::Cos(A),0.,FMath::Sin(A));
                B.Beam(Hub+Y*11.5+V*4.,Hub+Y*11.3+V*20.,1.4,3.3,Steel);
            }
        }
        B.Cushion({192.7,Side*53.,-9.2},{1.87,34.,4.63},.7,Glaze({.22f,.245f,.27f}));
        B.Cushion({-192.9,Side*49.,-9.7},{1.6,43.8,4.4},.6,Glaze({.278f,.007f,.009f}));
        B.Box({-193.,Side*32.,-14.4},{1.1,14.3,2.1},Glaze({.095f,.086f,.08f}));
    }
    if(auto* Shell=B.Attach(Owner,Base)){
        Shell->SetRelativeLocation({0.,0.,14.});
        return true;
    }
    return false;
}
void FNRStreetCar::Build(AActor* Owner,USceneComponent* Base,uint32 Seed){
    if(AttachUserTrafficModel(Owner,Base,Seed))return;
    const int Variant=int(Seed%6u);
    NRHardware::FParts B;NRCoachwork::Assemble(B,Variant,int32((Seed/11u)%12u));
    auto* Body=B.Attach(Owner,Base);if(!Body)return;
    Body->SetRelativeLocation(FVector(0.,0.,14.));
    for(int K=0;K<4;++K){
        NRHardware::FParts Rim;
        NRCoachwork::Rim(Rim,Variant,K%2?1.:-1.);
        auto* Wheel=Rim.Attach(Owner,Body);
        if(!Wheel)continue;
        Wheels[K]=Wheel;Wheel->SetRelativeLocation(FVector(K<2?123.:-123.,K%2?77.:-77.,-48.));
    }
    NRHardware::FParts Lights;
    for(double S:{-1.,1.}){
        Lights.Cushion({192.77,S*53.,-9.21},{1.94,34.1,4.61},.93,NRHardware::Lit({.66f,.78f,.92f}));
        Lights.Cushion({-192.83,S*49.,-9.74},{1.54,44.,4.31},.62,NRHardware::Lit({.54f,.019f,.013f}));
    }
    Lights.Attach(Owner,Body,nullptr,false);
    NRHardware::FParts Pads;
    const auto Red=NRHardware::Lit({1.f,.025f,.009f});
    for(int32 I=0;I<2;++I){
        const double Side=I?1.:-1.;
        Pads.Cushion({-193.9,Side*48.,-9.72},{1.04,41.,4.45},.42,Red);
        Pads.Box({-193.52,Side*68.,-14.9},{1.2,4.,10.3},Red);
        NRHardware::FParts Blinkers;
        const auto Amber=NRHardware::Lit({1.f,.296f,.017f});
        Blinkers.Cushion({194.,Side*67.,-14.},{1.27,10.,3.5},.53,Amber);
        Blinkers.Cushion({-194.,Side*60.,-15.25},{1.27,13.,3.2},.61,Amber);
        Blinkers.Box({66.4,Side*102.,6.},{6.,.7,1.7},Amber);
        Flashers[I]=Blinkers.Attach(Owner,Body,nullptr,false);
        if(auto* M=Flashers[I].Get())M->SetVisibility(false);
    }
    Pads.Box({-193.04,0.,-8.},{1.62,32.,2.11},Red);
    Stops=Pads.Attach(Owner,Body,nullptr,false);
    if(auto* M=Stops.Get())M->SetVisibility(false);
}
void FNRStreetCar::Roll(double Metres,double Speed,double Bend,bool Brake,double Seconds,double Dt){
    Angle=FMath::Fmod(Angle-FMath::RadiansToDegrees(Metres/.3),360.);
    WheelYaw=FMath::FInterpTo(WheelYaw,FMath::Clamp(Bend*.62,-29.,29.),Dt,8.);
    if(Brake||Speed<.27)BrakeUntil=Seconds+.38;
    if(FMath::Abs(Bend)>22.){Hand=Bend>0.?1:-1;IndicatorUntil=Seconds+1.3;}
    for(int32 I=0;I<4;++I)if(auto* Wheel=Wheels[I].Get())
        Wheel->SetRelativeRotation(FRotator(Angle,I<2?WheelYaw:0.,0.));
    for(int32 I=0;I<2;++I)if(auto* L=Flashers[I].Get()){
        const bool Lit=Hand==(I?1:-1)&&IndicatorUntil>Seconds&&FMath::Fmod(Seconds,.76)<.39;
        if(L->IsVisible()!=Lit)L->SetVisibility(Lit);
    }
    if(auto* M=Stops.Get())if(M->IsVisible()!=(BrakeUntil>Seconds))M->SetVisibility(BrakeUntil>Seconds);
}
