// All dimensions below are centimetres in the road-fitted body frame, not
// raw FBX units. Render pieces, grip and moving blocker share one pivot.
struct FNRCarPort {
    TWeakObjectPtr<USceneComponent> Pivot,Grip;
    TWeakObjectPtr<UBoxComponent> Blade;
    TArray<TWeakObjectPtr<UBoxComponent>> Surround;
    FVector Hinge=FVector::ZeroVector,Outside=FVector::ZeroVector,Inside=FVector::ZeroVector;
    FVector Seat=FVector::ZeroVector;
    FTransform Closed=FTransform::Identity;
    FBox Box=FBox(ForceInit);
    bool Sliding=false;
    double Inward=1.;
    FQuat ShutRotation=FQuat::Identity;
    FVector Slide(double Open)const{
        if(!Sliding)return FVector::ZeroVector;
        return {-(Box.GetSize().X+3.)*FMath::SmoothStep(.18,1.,Open),-16.*Inward*FMath::SmoothStep(0.,.24,Open),0.};
    }
    FQuat Turn(double Open)const{return FQuat(FVector::UpVector,Sliding?0.:FMath::DegreesToRadians(66.)*Open*Inward);}
    FVector Apply(FVector P,double Open)const{return Hinge+Slide(Open)+Turn(Open).RotateVector(P-Hinge);}
    void SetSurround(bool On){
        for(auto& W:Surround)if(auto* B=W.Get())B->SetCollisionEnabled(On?ECollisionEnabled::QueryOnly:ECollisionEnabled::NoCollision);
        if(auto* B=Blade.Get())B->SetCollisionEnabled(On?ECollisionEnabled::QueryAndPhysics:ECollisionEnabled::NoCollision);
    }
    void Dispose(){
        for(auto& W:Surround)if(auto* B=W.Get())B->DestroyComponent();
        if(auto* P=Pivot.Get()){
            TArray<USceneComponent*> Sub;P->GetChildrenComponents(true,Sub);
            for(int32 I=Sub.Num()-1;I>=0;--I)if(IsValid(Sub[I]))Sub[I]->DestroyComponent();
            P->DestroyComponent();
        }
    }
    void Finish(ANRPlayerRoadPawn* A,USceneComponent* Frame,USceneComponent* Leaf,FBox Port,bool Slider,double Z){
        Box=Port;Sliding=Slider;Pivot=Leaf;
        Closed=Leaf->GetRelativeTransform();
        Hinge=Frame->GetComponentTransform().InverseTransformPosition(Leaf->GetComponentLocation());
        ShutRotation=Frame->GetComponentQuat().Inverse()*Leaf->GetComponentQuat();
        Inward=Port.GetCenter().Y>0.?-1.:1.;
        const double W=FMath::Clamp(Inward>0.?-Port.Min.Y:Port.Max.Y,72.,125.);
        Outside={Port.Min.X+(Sliding?Port.GetSize().X-19.:19.),(-W-4.)*Inward,Z};
        Inside={Port.Max.X-42.,(-W+15.)*Inward,Z+2.};
        Seat={-12.,-38.*Inward,FMath::Clamp(Port.Max.Z-122.,-60.,-42.)};
        const auto Inverse=Frame->GetComponentTransform().GetRelativeTransform(Leaf->GetComponentTransform());
        using namespace NRHardware;
        FParts Handle;
        const auto Bright=Alloy(C(.49f,.48f,.45f));
        Handle.Cushion({0,0,0},{16.,2.54,2.4},1.,Bright);
        for(double X:{-6.,6.})Handle.Beam({X,0.,0.},{X,5.3*Inward,0.},2.,2.,Bright);
        auto* Pull=Handle.Attach(A,Leaf);Grip=Pull;
        if(Pull){
            Pull->SetRelativeScale3D(Inverse.GetScale3D());
            Pull->SetRelativeRotation(Inverse.GetRotation());
            Pull->SetRelativeLocation(Inverse.TransformPosition(Outside));
        }
        FParts Lining;
        const C Vinyl=Hide(C(.031f,.041f,.046f));
        const auto Center=Port.GetCenter();
        Lining.Cushion({Center.X,(-W+9.)*Inward,(Z+Port.Min.Z)*.5},{Port.GetSize().X-5.,6.,Z-Port.Min.Z+4.},2.,Vinyl);
        Lining.Cushion({Center.X,(-W+13.)*Inward,Z-6.},{Port.GetSize().X*.69,8.,4.},1.6,Vinyl);
        Lining.Beam(Inside-FVector(7,0,0),Inside+FVector(7,0,0),2.2,2.4,Bright);
        auto* Card=Lining.Attach(A,Leaf);
        if(Card)Card->SetRelativeTransform(Inverse);
        const FVector Thickness(Port.GetExtent().X,6.,Port.GetExtent().Z);
        Blade=NRPanel::Block(Leaf,Inverse.TransformPosition({Center.X,(-W+5.)*Inward,Center.Z}),Thickness*Inverse.GetScale3D(),true);
        auto Guard=[&](FVector At,FVector Extent){Surround.Add(NRPanel::Block(Frame,At,Extent));};
        const double R=204.;
        Guard({(Port.Min.X-R)*.5,0.,2.},{(R+Port.Min.X)*.5,W,49.});
        Guard({(Port.Max.X+R)*.5,0.,2.},{(R-Port.Max.X)*.5,W,49.});
        Guard({Center.X,(W-4.)*Inward,Center.Z},{Port.GetExtent().X,5.,Port.GetExtent().Z});
        Guard({Center.X,0.,Port.Min.Z-4.},{Port.GetExtent().X,W-4.,4.});
        Guard({Center.X,0.,Port.Max.Z+2.},{Port.GetExtent().X,W-8.,3.});
        SetSurround(false);
    }
};
static USceneComponent* NRCreateDoorPivot(ANRPlayerRoadPawn* A,USceneComponent* Root,FBox Box){
    auto* Pivot=NewObject<USceneComponent>(A);
    A->AddInstanceComponent(Pivot);Pivot->SetupAttachment(Root);
    Pivot->SetMobility(EComponentMobility::Movable);
    Pivot->SetRelativeLocation({Box.Max.X,Box.GetCenter().Y>0.?Box.Max.Y:Box.Min.Y,Box.GetCenter().Z});
    Pivot->RegisterComponent();return Pivot;
}
bool ANRPlayerRoadPawn::PrepareOriginalPort(USceneComponent* Root,const FBox& LeftDoor){
    if(!Root)return false;
    const auto Space=Root->GetComponentTransform().GetRelativeTransform(BodyRig->GetComponentTransform());
    FBox Port=LeftDoor.IsValid?LeftDoor.TransformBy(Space):
        FBox(FVector(-44.,-94.,-44.),FVector(64.,-54.,55.));
    if(!DoorPivotFL||!LeftDoor.IsValid||Port.GetSize().X<53.||Port.GetSize().X>181.||FMath::Abs(Port.GetCenter().Y)<23.){
        // Single-piece user meshes and the original sports hull have no
        // separately authored hinge. Extract the side, including its glazing.
        const auto* GM=GetWorld()->GetAuthGameMode<ANRGameMode>();
        const bool Right=GM&&GM->RightHandCab();
        Port=FBox(FVector(-44.,Right?51.:-100.,-44.),FVector(64.,Right?100.:-51.,bUserCarVisual?67.:54.));
        auto* Pivot=NRCreateDoorPivot(this,Root,Port);Pivot->SetRelativeLocation(Space.InverseTransformPosition({Port.Max.X,Right?88.:-88.,Port.GetCenter().Z}));
        TArray<USceneComponent*> DoorChildren;Root->GetChildrenComponents(true,DoorChildren);
        TArray<UStaticMeshComponent*> Bodies;
        for(auto* Child:DoorChildren)if(auto* Primitive=Cast<UStaticMeshComponent>(Child)){
            if(!Primitive->GetStaticMesh()||Primitive->GetName().Contains(TEXT("Wheel"))||Primitive->GetName().Contains(TEXT("Wiper")))continue;
            Bodies.Add(Primitive);
        }
        if(!NRPanel::Separate(Bodies,BodyRig,{{Port,Pivot}})){Pivot->DestroyComponent();return false;}
        DoorPivotFL=Pivot;
    }
    OriginalPort=MakeShared<FNRCarPort>();
    OriginalPort->Finish(this,BodyRig,DoorPivotFL,Port,false,FMath::Clamp(Port.Min.Z+68.,9.,31.));
    // Keep newly split pieces in the same visibility group as the stock skin.
    TArray<USceneComponent*> Direct;BodyRig->GetChildrenComponents(false,Direct);
    for(auto* C:Direct)if(C&&C->ComponentHasTag(TEXT("NRSegmentedSkin")))
        C->AttachToComponent(Root,FAttachmentTransformRules::KeepWorldTransform);
    return true;
}
void ANRPlayerRoadPawn::PrepareTouringPort(double Top,double Belt){
    if(TouringPort){TouringPort->Dispose();TouringPort.Reset();}
    const auto* GM=GetWorld()->GetAuthGameMode<ANRGameMode>();
    const bool Right=GM&&GM->RightHandCab();
    const FBox Port(FVector(SlidingDoor()?-66.:-44.,Right?52.:-85.7,-48.),FVector(SlidingDoor()?35.:61.,Right?85.7:-52.,Top-4.8));
    auto* Pivot=NRCreateDoorPivot(this,TouringBody,Port);
    if(!NRPanel::Separate(TouringBody,BodyRig,{{Port,Pivot}})){Pivot->DestroyComponent();return;}
    TouringPort=MakeShared<FNRCarPort>();TouringPort->Finish(this,BodyRig,Pivot,Port,SlidingDoor(),Belt-6.);
    SetAccessPose(0.f,0.f,false);
}
FNRCarPort* ANRPlayerRoadPawn::CurrentPort()const{return bAlternateBody?TouringPort.Get():OriginalPort.Get();}
bool ANRPlayerRoadPawn::HasAccessDoor()const{return CurrentPort()&&CurrentPort()->Pivot.IsValid();}
FTransform ANRPlayerRoadPawn::CabinFrame()const{return BodyRig->GetComponentTransform();}
FVector ANRPlayerRoadPawn::AccessSeat(double Half)const{
    const auto* Port=CurrentPort();
    return (Port?Port->Seat:FVector(-12.,-38.,-54.))+FVector(0,0,Half);
}
FVector ANRPlayerRoadPawn::AccessGrip(float Opening,bool Inside,float Pull)const{
    const auto* P=CurrentPort();if(!P)return GetActorLocation();
    const auto Base=Inside?P->Inside:P->Outside-FVector(0.,Pull*2.1*P->Inward,0.);
    return CabinFrame().TransformPosition(P->Apply(Base,Opening));
}
void ANRPlayerRoadPawn::SetAccessPose(float Fraction,float Pull,bool Managed){
    auto* P=CurrentPort();if(!P||!P->Pivot.IsValid())return;
    auto* Leaf=P->Pivot.Get();const auto Frame=CabinFrame();
    bAccessManaged=Managed;
    const double Open=FMath::Clamp(double(Fraction),0.,1.);
    DoorAngle=float(58.*Open);
    if(Managed){DoorTarget=Fraction;DoorCloseAt=0.f;}
    const bool Split=Open>.003;
    if(Split!=(Chassis->GetCollisionResponseToChannel(ECC_Pawn)==ECR_Ignore)){
        Chassis->SetCollisionResponseToChannel(ECC_Pawn,Split?ECR_Ignore:ECR_Block);
        Chassis->SetCollisionResponseToChannel(ECC_Visibility,Split?ECR_Ignore:ECR_Block);
        P->SetSurround(Split);
    }
    Leaf->SetWorldLocationAndRotation(Frame.TransformPosition(P->Hinge+P->Slide(Open)),Frame.GetRotation()*P->Turn(Open)*P->ShutRotation);
    if(auto* Grip=P->Grip.Get())Grip->SetWorldLocation(AccessGrip(Fraction,false,Pull));
}
bool ANRPlayerRoadPawn::CanOpenFrom(const AActor* Person)const{
    const auto* P=CurrentPort();if(!P||!P->Pivot.IsValid())return false;
    const auto Frame=CabinFrame();
    FCollisionQueryParams Q(SCENE_QUERY_STAT(NRDoorClearance),false,this);if(Person)Q.AddIgnoredActor(Person);
    const FVector Center(P->Box.GetCenter().X,P->Outside.Y+8.*P->Inward,P->Box.GetCenter().Z);
    const auto Shape=FCollisionShape::MakeBox(FVector(P->Box.GetExtent().X+1.,9.5,P->Box.GetExtent().Z-3.));
    FVector Prev=Frame.TransformPosition(Center);
    for(int32 K=1;K<=10;K++){
        const double T=double(K)/10.;
        const auto Next=Frame.TransformPosition(P->Apply(Center,T));
        FHitResult Hit;
        if(GetWorld()->SweepSingleByChannel(Hit,Prev,Next,Frame.GetRotation()*P->Turn(T),ECC_Pawn,Shape,Q))return false;
        Prev=Next;
    }
    return true;
}
