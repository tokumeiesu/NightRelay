// Drive the body and door from the same normalized stroke. World travel and
// movement input are locked only while the controller is stepping through it.
struct FNRDriverEntry {
    TWeakObjectPtr<ANRCharacter> Pilot;
    TWeakObjectPtr<APawn> Vehicle;
    TWeakObjectPtr<ANRPlayerRoadPawn> Road;
    TWeakObjectPtr<USceneComponent> Custom;
    TSharedPtr<NRPanel::FVehicleOverlay> Overlay;
    double Stroke=110.;
    FTransform Closed=FTransform::Identity;
    FVector Original=FVector::ZeroVector,Landing=FVector::ZeroVector;
    FVector Seat=FVector::ZeroVector,ClosedGrip=FVector::ZeroVector,CustomAxis=FVector::ZeroVector;
    TArray<FVector> Route;TArray<double> Distance;
    double Clock=0.,Walk=0.,Yaw=0.,Clearance=252.,Height=0.;
    bool Out=false,Slider=false,Unlatched=false,LatchSound=false,Started=false,Selected=false;
    double Ref()const{return NRBoard::Time(Clock-Walk,Slider,Out);}
    FVector Eye()const{return NRBoard::SeatEye(Seat,Pilot->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());}
    FTransform Frame()const{return Road.IsValid()?Road->CabinFrame():Vehicle->GetActorTransform();}
    double Inward()const{return ClosedGrip.Y>0.?-1.:1.;}
    FVector Grip(double Open,bool Inside=false,double Pull=0.)const{
        if(Road.IsValid())return Frame().InverseTransformPosition(Road->AccessGrip(float(Open),Inside,float(Pull)));
        FVector P=ClosedGrip+(Inside?FVector(28.,18.*Inward(),2.):FVector(0.,-2.*Pull*Inward(),0.));
        if(Slider)return P+FVector(-Stroke*FMath::SmoothStep(.16,1.,Open),-16.*Inward()*FMath::SmoothStep(0.,.22,Open),0.);
        return CustomAxis+FQuat(FVector::UpVector,Open*1.13*Inward()).RotateVector(P-CustomAxis);
    }
    void Door(double Open,double Pull,bool Managed){
        if(auto* Car=Road.Get())Car->SetAccessPose(float(Open),float(Pull),Managed);
        else if(auto* Panel=Custom.Get()){
            if(Overlay)Overlay->Show(Managed);
            const auto Space=Frame();
            auto T=Closed;
            if(Slider)T.AddToTranslation({-Stroke*FMath::SmoothStep(.16,1.,Open),-16.*Inward()*FMath::SmoothStep(0.,.22,Open),0.});
            else T.SetRotation(FQuat(FVector::UpVector,Open*1.13*Inward())*T.GetRotation());
            Panel->SetWorldTransform(T*Space);
            if(Overlay)if(auto* Knob=Overlay->Grip.Get())Knob->SetRelativeLocation(
                Overlay->Outside-Overlay->Hinge-FVector(0.,2.*Pull*Inward(),0.));
        }
    }
    bool Ground(FVector& P)const{
        auto* C=Pilot.Get();auto* V=Vehicle.Get();const auto Here=Frame().TransformPosition(P);
        const auto* Capsule=C->GetCapsuleComponent();
        const double Half=Capsule->GetScaledCapsuleHalfHeight(),Radius=Capsule->GetScaledCapsuleRadius();
        FCollisionQueryParams Q(SCENE_QUERY_STAT(NRDriverStep),false,C);Q.AddIgnoredActor(V);
        FHitResult H;UWorld* W=C->GetWorld();
        if(!W->LineTraceSingleByChannel(H,Here+FVector(0,0,76.),Here-FVector(0,0,Half+72.),ECC_Pawn,Q)||
           H.ImpactNormal.Z<.76||!H.GetComponent()||Cast<APawn>(H.GetActor())||H.GetComponent()->GetCollisionObjectType()==ECC_Vehicle)return false;
        const FVector Stand=H.ImpactPoint+FVector(0,0,Half+2.);
        if(W->OverlapBlockingTestByChannel(Stand,FQuat::Identity,ECC_Pawn,FCollisionShape::MakeCapsule(Radius,Half),Q))return false;
        const FVector Local=Frame().InverseTransformPosition(Stand);
        if(FMath::Abs(Local.Z-P.Z)>55.)return false;
        P=Local;return true;
    }
    bool BuildRoute(FVector From,FVector To){
        auto* C=Pilot.Get();auto* V=Vehicle.Get();
        const auto* Capsule=C->GetCapsuleComponent();
        const auto Shape=FCollisionShape::MakeCapsule(Capsule->GetScaledCapsuleRadius()-.5f,Capsule->GetScaledCapsuleHalfHeight()-20.f);
        const auto Space=Frame();
        FCollisionQueryParams Q(SCENE_QUERY_STAT(NRDriverWalk),false,C);
        auto Attempt=[&](TArray<FVector> Path){
            TArray<double> Arc;Arc.Add(0.);FHitResult H;
            for(int32 I=1;I<Path.Num();++I){
                if(!Ground(Path[I]))return false;
                if(C->GetWorld()->SweepSingleByChannel(H,Space.TransformPosition(Path[I-1]),Space.TransformPosition(Path[I]),
                    FQuat::Identity,ECC_Pawn,Shape,Q)&&(!H.bStartPenetrating||H.GetActor()!=V))return false;
                const double Len=FVector::Distance(Path[I-1],Path[I]);
                if(FMath::Abs(Path[I].Z-Path[I-1].Z)>22.+.25*Len)return false;
                Arc.Add(Arc.Last()+Len);
            }
            if(Arc.Last()>1320.)return false;
            Route=MoveTemp(Path);Distance=MoveTemp(Arc);
            Walk=FMath::Clamp(Distance.Last()/265.,.14,5.1);
            return true;
        };
        if(Attempt({From,To}))return true;
        const double First=From.X>0.?1.:-1.;
        for(double Side:{First,-First}){
            const double X=Clearance*Side;
            const FVector Near(X,ClosedGrip.Y-68.*Inward(),To.Z),Far(X,-ClosedGrip.Y+68.*Inward(),To.Z);
            if(From.Y*Inward()>0.&&Attempt({From,Far,Near,To}))return true;
            if(Attempt({From,Near,To}))return true;
        }
        return false;
    }
    FVector StepRoute(double T,double& Facing)const{
        const double U=FMath::Clamp(T/Walk,0.,1.);
        const double D=Distance.Last()*U;
        int32 K=1;while(K+1<Distance.Num()&&D>Distance[K])++K;
        const auto Along=Route[K]-Route[K-1];
        const double Target=Along.SizeSquared2D()>4.?Along.Rotation().Yaw:90.*Inward();
        Facing=Yaw+FRotator::NormalizeAxis(Target-Yaw)*FMath::SmoothStep(0.,.24,U);
        const double Stand=(Slider?87.:56.)*Inward();
        Facing+=FRotator::NormalizeAxis(Stand-Facing)*FMath::SmoothStep(.68,1.,U);
        return FMath::Lerp(Route[K-1],Route[K],(D-Distance[K-1])/FMath::Max(.001,Distance[K]-Distance[K-1]));
    }
    FVector PullStance(double Open)const{
        const auto Handle=Grip(Open);
        return FVector(Handle.X-(Slider?6.:34.+23.*Open),Handle.Y-Inward()*(Slider?48.:38.-9.*Open),Height);
    }
};
bool ANRVehicleController::BeginDriverMove(ANRCharacter* C,APawn* Vehicle,bool Leaving){
    if(!C||Entry||!Vehicle||C->Gear().health<=0||C->Swinging()||C->InWater())return false;
    auto* Road=Cast<ANRPlayerRoadPawn>(Vehicle);
    if(Road&&(!Road->HasAccessDoor()||!Road->CanOpenFrom(C))){
        ClientMessage(TEXT("ドアを開けるための空間が足りません"));return false;
    }
    auto Move=MakeShared<FNRDriverEntry>();Move->Out=Leaving;Move->Vehicle=Vehicle;Move->Pilot=C;Move->Road=Road;
    const auto Frame=Move->Frame();
    const double Half=C->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
    Move->Original=C->GetActorLocation();Move->Yaw=FRotator::NormalizeAxis(C->GetActorRotation().Yaw-Frame.Rotator().Yaw);
    Move->Height=Half-65.;
    if(Road){
        Move->Slider=Road->SlidingDoor();
        Move->ClosedGrip=Move->Grip(0.);
        Move->Seat=Road->AccessSeat(Half);
        Move->Clearance=278.;
    }else if(ExternalPort&&ExternalPort->Leaf.IsValid()&&ExternalPort->Leaf->GetOwner()==Vehicle){
        const auto& D=*ExternalPort;
        Move->Overlay=ExternalPort;Move->Custom=D.Leaf;Move->Slider=D.Sliding;
        Move->Closed=D.Leaf->GetComponentTransform().GetRelativeTransform(Frame);
        Move->Stroke=D.Stroke;Move->CustomAxis=D.Hinge;Move->Clearance=D.Span;
        Move->Height=Half+D.GroundZ;Move->Seat=D.Chair+FVector(0,0,Half);
        Move->ClosedGrip=D.Outside;
    }else{
        auto* P=NRPanel::FactoryDoor(Vehicle);if(!P)return false;
        Move->Custom=P;Move->Closed=P->GetComponentTransform().GetRelativeTransform(Frame);
        Move->Slider=P->ComponentHasTag(TEXT("NRSlidingDoor"));
        const auto Bounds=Vehicle->GetComponentsBoundingBox(false);
        Move->Slider|=bCurrentBus;Move->Clearance=bCurrentBus?665.:283.;
        Move->Height=Half+Bounds.Min.Z-Vehicle->GetActorLocation().Z;
        const FVector Pivot=Move->Closed.GetLocation();
        const bool Right=FMath::Abs(Pivot.Y)>16.?Pivot.Y>0.:
            P->GetName().Contains(TEXT("Door_FR"))||P->ComponentHasTag(TEXT("NRRightDoor"));
        const double Side=Right?1.:-1.;
        const double Edge=FMath::Abs(Pivot.Y)>41.?FMath::Abs(Pivot.Y)+3.:(bCurrentBus?131.:94.);
        Move->ClosedGrip=FVector(bCurrentBus?355.:-24.,Side*Edge,Move->Height+13.);
        TArray<USceneComponent*> Parts;P->GetChildrenComponents(true,Parts);
        for(auto* Part:Parts)if(Part&&(Part->ComponentHasTag(TEXT("NRDoorHandle"))||Part->GetName().Contains(TEXT("Outside_Handle")))){
            Move->ClosedGrip=Frame.InverseTransformPosition(Part->GetComponentLocation());break;
        }
        Move->CustomAxis=Move->Custom.IsValid()?Frame.InverseTransformPosition(Move->Custom->GetComponentLocation()):Move->ClosedGrip+FVector(85.,0,0);
        Move->Seat=FVector(bCurrentBus?419.:-12.,Side*38.,Move->Height+(bCurrentBus?72.:12.));
    }
    FVector Standing=Move->PullStance(0.);
    if(!Move->Ground(Standing)){ClientMessage(TEXT("ドアの前に立てる場所がありません"));return false;}
    Move->Height=Standing.Z;Move->Landing=Standing;
    for(double T:{.33,.67,1.}){
        auto Back=Move->PullStance(T);
        if(!Move->Ground(Back)){ClientMessage(TEXT("ドアの手前が塞がっています"));return false;}
    }
    if(!Leaving&&!Move->BuildRoute(Frame.InverseTransformPosition(C->GetActorLocation()),Standing)){
        ClientMessage(TEXT("運転席側のドアに近づいてください"));return false;
    }
    if(Road)Road->Park();
#if NR_WITH_CHAOS
    if(auto* Chaos=Cast<AWheeledVehiclePawn>(Vehicle))if(auto* M=Cast<UChaosWheeledVehicleMovementComponent>(Chaos->GetVehicleMovement())){
        M->SetThrottleInput(0);M->SetSteeringInput(0);M->SetBrakeInput(1);M->SetHandbrakeInput(true);
    }
#endif
    if(!Leaving)bBeforeDrive=bFirstView;
    bEntryEyes=Leaving?bFirstView:true;
    Entry=Move;Driver=C;
    C->SetTransitManaged(true);C->GetCharacterMovement()->StopMovementImmediately();C->SetBase(static_cast<UPrimitiveComponent*>(nullptr));C->GetCharacterMovement()->DisableMovement();
    C->SetActorEnableCollision(false);C->SetActorHiddenInGame(false);C->SetRidePose(Leaving?1.f:0.f,true);
    if(C->GetAttachParentActor())C->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
    bHandbrake=true;CraftForward=CraftRight=PedalAxis=0.f;
    Move->Door(0.,0.,true);return true;
}
void ANRVehicleController::CancelDriverMove(){
    if(!Entry)return;
    auto Move=Entry;Entry.Reset();ClearBoardView();
    auto* C=Move->Pilot.Get();auto* V=Move->Vehicle.Get();
    if(V)Move->Door(0.,0.,false);
    if(!C){Driver=nullptr;return;}
    if(Move->Out&&V&&GetPawn()==V){
        C->AttachToActor(V,FAttachmentTransformRules::KeepWorldTransform);C->SetActorLocation(Move->Original);
        C->SetRidePose(1.f,true);C->ReleaseHandle();return;
    }
    C->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
    if(GetPawn()!=C)Possess(C);
    if(!Move->Out){C->SetActorLocation(Move->Original);bFirstView=bBeforeDrive;C->SetFirstView(bFirstView);}
    C->SetActorEnableCollision(true);C->SetTransitManaged(false);C->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
    Driver=nullptr;bHandbrake=false;
}
void ANRVehicleController::StepDriverMove(float Dt){
    if(!Entry)return;
    auto& Move=*Entry;
    auto* C=Move.Pilot.Get();auto* V=Move.Vehicle.Get();
    if(!C||!V||(!Move.Road.IsValid()&&!Move.Custom.IsValid())||GetPawn()!=(Move.Out?V:static_cast<APawn*>(C))){CancelDriverMove();return;}
    if(MapOpen())return;
    const double D=FMath::Clamp(double(Dt),0.,.09);Move.Clock+=D;
    const auto Frame=Move.Frame();
    const double T=Move.Clock-Move.Walk;
    const double F=Move.Ref();
    const auto Ease=[&](double A,double B){return NRTrack::Ease(F,A,B);};
    const double Open=NRBoard::Open(F);
    const double Pull=NRBoard::Pull(F);
    if(!Move.Unlatched&&(Move.Out?F<=50.:F>=10.)){
        if(Move.Road.IsValid()&&!Move.Road->CanOpenFrom(C)){CancelDriverMove();return;}
        Move.Unlatched=true;NRAudio::PlayDoorClunk(V,V->GetWorld(),Frame.TransformPosition(Move.ClosedGrip),true);
    }
    if(!Move.LatchSound&&(Move.Out?F<=10.:F>=50.)){
        Move.LatchSound=true;NRAudio::PlayDoorClunk(V,V->GetWorld(),Frame.TransformPosition(Move.ClosedGrip),false);
    }
    Move.Door(Open,Pull,true);
    double Yaw=0.;
    FVector Local;
    const double EntryPhase=NRBoard::Across(F);
    const double Duck=FMath::Sin(UE_DOUBLE_PI*EntryPhase);
    const auto Threshold=FVector(Move.ClosedGrip.X+8.,Move.ClosedGrip.Y-15.*Move.Inward(),Move.Height+4.);
    const double Crouch=Move.Slider?.64:1.;
    const double Bend=Crouch*NRTrack::Window(F,25.,38.,41.,49.);
    double Seat=FMath::SmoothStep(.43,.96,EntryPhase);
    if(T<0.){
        Local=Move.StepRoute(Move.Clock,Yaw);Seat=0.;
    }else{
        const double Hall=FMath::SmoothStep(0.,.45,EntryPhase),Sit=FMath::SmoothStep(.41,1.,EntryPhase);
        const FVector Wait=Move.PullStance(Open);
        const FVector Doorway=FMath::Lerp(Wait,Threshold,Hall);
        Local=FMath::Lerp(Doorway,Move.Seat,Sit);
        Local.Z+=Duck*4.;
        const double Heading=Move.Slider?87.:56.-Open*17.;
        Yaw=FMath::Lerp(FMath::Lerp(Heading,82.,Hall),0.,Sit)*Move.Inward();
        const double Lean=Open*EntryPhase;
        Local+=FVector(Lean*9.,-Lean*20.*Move.Inward(),0.);
        Yaw-=22.*Lean*Move.Inward();
    }
    const FVector Previous=C->GetActorLocation(),Here=Frame.TransformPosition(Local);
    C->SetActorLocationAndRotation(Here,Frame.GetRotation()*FRotator(0.,Yaw,0.).Quaternion(),false,nullptr,ETeleportType::None);
    C->SetRidePose(float(Seat),true,((Here-Previous)/FMath::Max(.001,D)).GetClampedToMaxSize(253.),float(Bend+.16*Seat));
    if(T>=0.&&EntryPhase>.001&&EntryPhase<.999){
        // Inside leg crosses the sill first. On exit the same contact order
        // runs backwards, so the outside foot supports the body on the road.
        const double Half=C->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
        const double ThresholdZ=Move.Height-Half+(Move.Overlay&&Move.Slider?37.:24.);
        for(int32 I=0;I<2;I++){
            const double Sign=I?1.:-1.;
            const double Phase=Sign*Move.Inward()>0.?FMath::SmoothStep(.025,.66,EntryPhase):FMath::SmoothStep(.30,.98,EntryPhase);
            auto Step=Move.PullStance(1.)+FVector(-9.*Sign*Move.Inward(),0.,9.-Half);
            const auto Cabin=Move.Seat+FVector(52.,Sign*14.5,14.-Half);
            const auto Lip=FVector(Move.ClosedGrip.X+14.-Sign*8.*Move.Inward(),Move.ClosedGrip.Y-2.*Move.Inward(),FMath::Max(ThresholdZ+15.,Cabin.Z+8.));
            auto Foot=Phase<.5?FMath::Lerp(Step,Lip,Phase*2.):FMath::Lerp(Lip,Cabin,Phase*2.-1.);
            Foot.Z+=8.*FMath::Sin(Phase*UE_DOUBLE_PI);
            C->PlantFoot(I,Frame.TransformPosition(Foot),FMath::SmoothStep(0.,.1,EntryPhase)*(1.-FMath::SmoothStep(.81,1.,EntryPhase)));
        }
    }
    if(T>=-.24){
        const bool Inner=F>=32.;
        const double First=NRTrack::Window(F,-3.,9.,17.,23.);
        const double Last=NRTrack::Window(F,35.,42.,46.,51.);
        const double Grip=FMath::Max(NRTrack::Window(F,6.,10.,15.,21.),NRBoard::Release(F));
        const FVector Normal=FQuat(FVector::UpVector,Move.Slider?0.:Open*1.15*Move.Inward()).RotateVector({0.,(Inner?1.:-1.)*Move.Inward(),0.});
        const FVector Eye=Move.Eye();
        const bool Left=Move.ClosedGrip.Y<0.;
        const int32 DoorHand=Left?0:1,ReachHand=1-DoorHand;
        const double Toward=Left?1.:-1.;
        const int32 PullHand=Inner?ReachHand:DoorHand;
        const bool UseEyes=bEntryEyes&&T>=-.15;
        C->CabinArms(UseEyes);
        // The outer hand leads, the other crosses the chest to the inner pull.
        const auto InnerGrip=Move.Grip(Open,true);
        const auto Target=Frame.TransformPosition(Move.Grip(Open,Inner,Pull));
        C->ReachHandle(Target,Frame.TransformVectorNoScale(Normal),float(FMath::Max(First,Last)),float(Grip),PullHand);
        auto Palm=[&](int32 Hand,FVector P,FVector Dir,double Weight,double Curl){
            C->PalmTarget(Hand,Frame.TransformPosition(P),Frame.TransformVectorNoScale(Dir),Weight,Curl);
        };
        const double Brace=NRTrack::Window(F,29.,37.,43.,49.);
        const auto BracePoint=InnerGrip+FVector(-11.,2.*Toward,-11.);
        const double ReachWheel=Ease(48.,58.);
        Palm(DoorHand,FMath::Lerp(BracePoint,Eye+NRBoard::Grasp(DoorHand,0.),ReachWheel),
            FMath::Lerp(FVector(.48,-Toward,-.15),FVector(.97,.08*Toward,.32),ReachWheel),FMath::Max(Brace,ReachWheel),.48+.38*ReachWheel);
        auto Mirror=[&](FVector P){P.Y*=Toward;return P;};
        const double Press=Ease(48.,58.),Shift=Ease(69.,78.),Both=Ease(90.,101.);
        const auto Button=NRBoard::SwitchPoint(F,Eye,Toward);
        const auto Shifter=NRBoard::ShiftPoint(F,Eye,Toward);
        const FVector Lap=Eye+Mirror({19.,19.,-56.});
        const FVector Console=FMath::Lerp(FMath::Lerp(Lap,Button,Press),Shifter,Shift);
        const auto Aim=FMath::Lerp(FVector(1.,0.,.10),FVector(.79,-.10*Toward,-.59),Shift);
        Palm(ReachHand,FMath::Lerp(Console,Eye+NRBoard::Grasp(ReachHand,0.),Both),
            FMath::Lerp(Aim,FVector(.97,-.08*Toward,.32),Both),Ease(47.,51.),.12+.57*Shift+.17*Both);
        BoardView(V,Eye,F,float(D),bCurrentBus&&!Move.Road.IsValid());
        if(!Move.Out&&!Move.Started&&F>=62.){
            if(auto* RoadVehicle=Move.Road.Get())RoadVehicle->WakeWipers(NRWeather::Exposure(GetWorld(),Frame.TransformPosition(Eye)));
            Move.Started=true;NRAudio::PlayEnginePulse(V,GetWorld(),Frame.TransformPosition(Eye),.23f);
        }
        if(!Move.Out&&!Move.Selected&&F>=82.){
            Move.Selected=true;NRAudio::PlayDoorChime(V,GetWorld(),Frame.TransformPosition(Shifter));
        }
    }
    if(Move.Out?F>0.:F<NRBoard::Last)return;
    Move.Door(0.,0.,false);
    if(!Move.Out){
        C->AttachToActor(V,FAttachmentTransformRules::KeepWorldTransform);C->SetRidePose(1.f,true,FVector::ZeroVector,.16f);
        C->ReleaseHandle();
        bAutoManageActiveCameraTarget=false;Possess(V);bAutoManageActiveCameraTarget=true;
        if(GetPawn()!=V){CancelDriverMove();return;}
        bReverse=false;
#if NR_WITH_CHAOS
        if(auto* Chaos=Cast<AWheeledVehiclePawn>(V))if(auto* M=Cast<UChaosWheeledVehicleMovementComponent>(Chaos->GetVehicleMovement())){
            if(!IsValid(VehicleBoom)||VehicleBoom->GetOwner()!=V){
                VehicleBoom=NewObject<USpringArmComponent>(V);V->AddInstanceComponent(VehicleBoom);
                VehicleBoom->SetupAttachment(V->GetRootComponent());VehicleBoom->TargetArmLength=650;
                VehicleBoom->SocketOffset=FVector(0,0,180);VehicleBoom->RegisterComponent();
                VehicleCamera=NewObject<UCameraComponent>(V);V->AddInstanceComponent(VehicleCamera);
                VehicleCamera->SetupAttachment(VehicleBoom,USpringArmComponent::SocketName);VehicleCamera->RegisterComponent();
            }
            M->SetUseAutomaticGears(true);M->SetTargetGear(1,true);M->SetBrakeInput(0.f);M->SetHandbrakeInput(false);
        }
#endif
        bFirstView=bEntryEyes;bSeatWrap=false;
        C->CabinArms(bFirstView&&bTrackedControls);
        SetViewTargetWithBlend(V,bFirstView?.10f:.39f,VTBlend_Cubic,0.f,true);
        ClientMessage(TEXT("W/S 加速・ブレーキ　A/D 操舵　R 後退　X 視点切替　E 降車"));
    }else{
        bAutoManageActiveCameraTarget=false;Possess(C);bAutoManageActiveCameraTarget=true;
        if(GetPawn()!=C){if(GetPawn()!=V)Possess(V);CancelDriverMove();return;}
        C->SetActorRotation(FRotator(0,C->GetActorRotation().Yaw,0));
        ClearBoardView();bFirstView=bBeforeDrive;C->SetFirstView(bFirstView);
        C->SetTransitManaged(false);C->SetActorEnableCollision(true);
        C->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
        SetControlRotation(C->GetActorRotation());SetViewTargetWithBlend(C,.35f,VTBlend_Cubic,0.f,true);
        Driver=nullptr;
    }
    bHandbrake=false;CraftForward=CraftRight=PedalAxis=0.f;Entry.Reset();
}
bool ANRVehicleController::DriverMoveView(FMinimalViewInfo& View)const{
    if(!Entry||!Entry->Vehicle.IsValid()||!Entry->Pilot.IsValid())return false;
    const auto& M=*Entry;const auto Frame=M.Frame();
    const double F=M.Ref(),Open=NRBoard::Open(F);
    const auto Outside=M.Grip(Open,false,NRBoard::Pull(F)),Inside=M.Grip(Open,true);
    const auto Eye=M.Pilot->GetActorLocation()+FVector(0,0,24.);
    const double Mix=M.Out?(bEntryEyes?1.:FMath::SmoothStep(0.,.21,M.Clock)):
        FMath::SmoothStep(FMath::Max(0.,M.Walk-.42),M.Walk+.055,M.Clock);
    if(Mix<=.001)return false;
    if(bEntryEyes){
        FVector Local;FRotator Head;float Lens=88.f;
        NRBoard::Look(F,M.Eye(),M.ClosedGrip,Outside,Inside,M.Inward(),M.Slider,M.Out,Local,Head,Lens);
        FVector Viewpoint=Frame.TransformPosition(Local);
        const auto HeadQ=Frame.GetRotation()*Head.Quaternion();
        FCollisionQueryParams Check(SCENE_QUERY_STAT(NRBoardEye),false,M.Pilot.Get());Check.AddIgnoredActor(M.Vehicle.Get());
        const auto Focus=M.Pilot->GetActorLocation()+FVector(0.,0.,32.);
        FHitResult Wall;
        if(GetWorld()->SweepSingleByChannel(Wall,Focus,Viewpoint,FQuat::Identity,ECC_Camera,FCollisionShape::MakeSphere(5.),Check))
            Viewpoint=Wall.Location+Wall.Normal*2.;
        View.Location=FMath::Lerp(View.Location,Viewpoint,Mix);
        View.Rotation=FQuat::Slerp(View.Rotation.Quaternion(),HeadQ,Mix).Rotator();
        View.FOV=FMath::Lerp(View.FOV,Lens,float(Mix));return true;
    }
    FVector AimLocal,ViewLocal;float Lens=68.f;
    const auto Handle=FMath::Lerp(Outside,Inside,NRTrack::Ease(F,24.,36.));
    const double Scale=FMath::Clamp(M.Clearance/283.,1.,2.41);
    NRBoard::Exterior(F,Frame.InverseTransformPosition(Eye),Handle,M.Eye(),M.Inward(),Scale,AimLocal,ViewLocal,Lens);
    const auto At=Frame.TransformPosition(AimLocal);
    FVector Camera=Frame.TransformPosition(ViewLocal);
    FCollisionQueryParams Q(SCENE_QUERY_STAT(NRDriverCamera),false,M.Pilot.Get());Q.AddIgnoredActor(M.Vehicle.Get());
    FHitResult H;
    if(GetWorld()->SweepSingleByChannel(H,At,Camera,FQuat::Identity,ECC_Camera,FCollisionShape::MakeSphere(9.),Q))
        Camera=H.Location+H.Normal*4.;
    View.Location=FMath::Lerp(View.Location,Camera,Mix);
    View.Rotation=FQuat::Slerp(View.Rotation.Quaternion(),(At-Camera).Rotation().Quaternion(),Mix).Rotator();
    View.FOV=FMath::Lerp(View.FOV,Lens,float(Mix));return true;
}

bool ANRVehicleController::SeatReadout(FNRSeatReadout& Info)const{
    auto* Car=Entry?Entry->Vehicle.Get():TestVehicle.Get();
    if(!IsValid(Car)||(!Entry&&GetPawn()!=Car))return false;
    const auto* Road=Cast<ANRPlayerRoadPawn>(Car);
    Info.Kmh=float(Car->GetVelocity().Size2D()*.036);
    Info.Drive=!bHandbrake;Info.Live=true;Info.Reverse=bReverse;
    Info.Revs=Road?Road->EstimatedRpm():0.f;
    if(Road){
        Info.Open=Road->IsDoorOpen();Info.Lamp=Road->LightingMode();
        Info.Wiper=Road->WiperSetting();Info.Reverse=Road->IsReversing();
    }
    if(Entry){
        const double Frame=Entry->Ref();
        Info.Approach=true;
        Info.Live=Entry->Out||Entry->Started;
        Info.Drive=!Entry->Out&&Entry->Selected;
        Info.Reverse=false;Info.Open=NRBoard::Open(Frame)>.01;
        Info.Opacity=float(NRTrack::Ease(Frame,Entry->Out?29.:53.,Entry->Out?48.:63.));
        if(!Info.Live)Info.Revs=0.f;
        else if(!Entry->Out&&Road)Info.Revs+=float(1010.*NRTrack::Window(Frame,62.,65.,66.,73.));
    }
    return true;
}
