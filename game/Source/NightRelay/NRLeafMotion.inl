// Included inside NRRetail. Keep a single time base for housing, shops and
// streamed lobbies (some of their scheduling clocks use wall time).
inline FQuat LeafTurn(const FShop& S,int32 Index,double Open){
    const double Sign=Index?1.:-1.;
    return FQuat(FVector::UpVector,S.Hinged?-Sign*S.SwingSense*FMath::DegreesToRadians(89.)*Open:0.);
}
inline FVector LeafCenter(const FShop& S,int32 Index,double Open){
    const double Sign=Index?1.:-1.;
    if(!S.Hinged)return {15.+7.*FMath::SmoothStep(0.,.22,Open),Sign*S.Door*(.25+.51*Open),0.};
    const FVector Hinge(15.,Sign*S.Door*.5,0.);
    return Hinge+LeafTurn(S,Index,Open).RotateVector({0.,-Sign*S.Door*.25,0.});
}
inline FVector EntryHandle(const FShop& S,int32 I,bool Outside,double Open){
    const double Sign=I?1.:-1.;
    return LeafCenter(S,I,Open)+LeafTurn(S,I,Open).RotateVector({Outside?9.:-9.,-Sign*(S.Door*.25-9.),102.});
}
inline bool SweepLeaf(AActor* A,ANRCharacter* C,FVector From,FVector To,FQuat Q,FVector Size,bool IgnorePerson){
    if(!A)return false;
    FCollisionQueryParams Check(SCENE_QUERY_STAT(NRPortalSwing),false,A);
    if(C&&IgnorePerson)Check.AddIgnoredActor(C);
    const auto Space=A->GetActorTransform();
    TArray<FHitResult> Contacts;
    FCollisionObjectQueryParams Filter;
    for(const auto Kind:{ECC_Pawn,ECC_Vehicle,ECC_PhysicsBody,ECC_WorldDynamic})Filter.AddObjectTypesToQuery(Kind);
    const auto Hit=A->GetWorld()->SweepMultiByObjectType(Contacts,Space.TransformPosition(From),Space.TransformPosition(To),
        Space.GetRotation()*Q,Filter,FCollisionShape::MakeBox(Size),Check);
    // Nearby wall finishes and the jamb lie in the aperture's own plane.
    // A person, a vehicle, or movable furniture must stop the closer.
    if(!Hit)return true;
    for(const auto& Other:Contacts){
        auto* Component=Other.GetComponent();
        if(!Component||Component->GetCollisionResponseToChannel(ECC_Pawn)!=ECR_Block)continue;
        const auto Channel=Component->GetCollisionObjectType();
        if(Cast<APawn>(Other.GetActor())||Channel==ECC_Vehicle||Channel==ECC_PhysicsBody||
            Component->ComponentHasTag(TEXT("NRMovingPanel")))return false;
    }
    return true;
}
inline void PushDoor(FShop& S,const FVector& P,double Now,bool Explicit,int32 Which=INDEX_NONE){
    if(S.PullShut||(S.Opening&&Explicit))return;
    if(Explicit&&S.Slide>.83){
        if(FMath::Abs(P.X-15.)<54.&&FMath::Abs(P.Y)<S.Door*.5+30.)return;
        S.HandleSide=Which!=INDEX_NONE?Which:(P.Y>=0.?1:0);
        const double Open=FMath::SmoothStep(0.,1.,S.Slide);
        S.FromStreet=((P-LeafCenter(S,S.HandleSide,Open))|LeafTurn(S,S.HandleSide,Open).GetForwardVector())>0.;
        S.HoldUntil=0.;S.ManualClose=S.PullShut=true;S.Latch=0.;S.ReleaseAt=Now+1.58;return;
    }
    if(S.Slide<.009&&!S.Opening){
        S.Latch=0.;S.FromStreet=P.X>=15.;S.SwingSense=S.FromStreet?1.:-1.;
        S.HandleSide=Which!=INDEX_NONE?Which:(P.Y>=0.?1:0);S.Opening=true;S.ManualClose=false;
    }
    S.HoldUntil=Now+(Explicit?4.:1.63);
}
inline bool CloseEnough(ANRCharacter* C,AActor* A,const FVector& Handle,double Reach,double& Dist){
    if(!C||!A||C->IsTransitManaged()||C->Gear().health<=0||C->Swinging()||C->InWater())return false;
    const auto H=A->GetActorTransform().TransformPosition(Handle);
    const auto V=H-C->GetActorLocation();
    if(FMath::Abs(V.Z)>76.)return false;
    const auto Direction=V.GetSafeNormal2D();
    const double Forward=Direction|C->GetActorForwardVector().GetSafeNormal2D();
    if(Forward<-.18||V.Size2D()>Reach)return false;
    FCollisionQueryParams Q(SCENE_QUERY_STAT(NRLatch),false,C);Q.AddIgnoredActor(A);
    FHitResult Hit;
    if(A->GetWorld()->LineTraceSingleByChannel(Hit,C->GetActorLocation()+FVector(0.,0.,27.),H,ECC_Visibility,Q)&&
        FVector::DistSquared(Hit.ImpactPoint,H)>FMath::Square(15.))return false;
    Dist=V.Size2D()+FMath::Abs(V.Z-19.)*.32+22.*(1.-Forward);return true;
}
inline void AnimateSash(FCasement& Window,ANRCharacter* C,double Dt){
    auto* A=Window.Owner.Get();auto* Leaf=Window.Sash.Get();if(!Leaf||!A||!Window.Busy)return;
    const double Sign=Window.Exterior?1.:-1.;
    const auto Space=A->GetActorTransform();
    const auto Before=Space.TransformPosition(Window.Grip(Window.Exterior));
    const bool Reach=C&&!C->IsTransitManaged()&&FVector::DistSquared(Before,C->GetActorLocation())<FMath::Square(109.);
    if(!Reach&&Window.Latch<.26){Window.Busy=false;Window.Latch=0.;return;}
    Window.Latch+=Dt;
    if(Window.Latch>.26&&Window.Latched){
        Window.Latched=false;
        NRAudio::PlayDoorClunk(A,A->GetWorld(),Before,Window.Target);
    }
    const auto Next=Window.Latch>.26?FMath::FInterpConstantTo(Window.Fraction,Window.Target?1.:0.,Dt,1.66):Window.Fraction;
    if(Next!=Window.Fraction){
        const FVector High(0,0,Window.Height*.5);
        if(!SweepLeaf(A,C,Window.At(Window.Fraction)+High,Window.At(Next)+High,
                Window.Turn(Next),{2.5,Window.Width*.5-2.,Window.Height*.5-2.},false)){
            Window.Busy=false;Window.Latch=0.;Window.Latched=true;
            if(auto* Handle=Window.Lever.Get())Handle->SetRelativeRotation(FRotator::ZeroRotator);
            return;
        }
        Window.Fraction=Next;Leaf->SetRelativeLocationAndRotation(Window.At(Next),Window.Turn(Next));
    }
    const double Strength=FMath::SmoothStep(0.,.21,Window.Latch)*(1.-FMath::SmoothStep(.69,.98,Window.Latch));
    const double Curl=FMath::SmoothStep(.14,.29,Window.Latch)*(1.-FMath::SmoothStep(.57,.84,Window.Latch));
    if(auto* Lever=Window.Lever.Get())Lever->SetRelativeRotation(FRotator(0.,0.,-39.*Curl));
    if(Reach&&Strength>.001){
        const auto Handle=Space.TransformPosition(Window.Grip(Window.Exterior));
        const double Weight=Strength*(1.-FMath::SmoothStep(62.,96.,FVector::Dist2D(Handle,C->GetActorLocation())));
        C->ReachHandle(Handle,Space.TransformVectorNoScale(Window.Turn(Next).RotateVector({Sign,0.,0.})),float(Weight),float(Curl));
    }
    if(Window.Latch>=1.&&Next==(Window.Target?1.:0.)){
        Window.Busy=false;Window.Latched=true;Window.Latch=0.;
    }
}
inline void AnimateDoor(FShop& S,const FVector& Focus,bool OnFoot,double /*Schedule*/,double Delta){
    auto* A=S.Actor.Get();if(!A||!A->GetWorld())return;
    auto* PC=A->GetWorld()->GetFirstPlayerController();
    auto* C=OnFoot&&PC?Cast<ANRCharacter>(PC->GetPawn()):nullptr;
    if(C&&(C->IsTransitManaged()||C->Swinging()||C->InWater()||C->Gear().health<=0))C=nullptr;
    const double Dt=FMath::Clamp(Delta,0.,.09);
    for(auto& Window:S.Windows)if(Window.Busy)AnimateSash(Window,C,Dt);
    const FVector P=S.Local(Focus);
    const double Now=A->GetWorld()->GetTimeSeconds();
    const double Half=C?C->GetSimpleCollisionHalfHeight():84.;
    const double Radius=C?C->GetSimpleCollisionRadius():34.;
    const bool Level=C&&P.Z-Half>-83.&&P.Z-Half<FMath::Min(108.,S.Top-Half);
    const bool Egress=Level&&P.X<=15.&&P.X>=-126.&&FMath::Abs(P.Y)<S.Door*.5+Radius*.45;
    // On the room side the escape path works even while backing up, standing
    // against the leaf or arriving directly from an elevator.
    if(Egress&&S.ManualClose&&P.X> -68.){S.ManualClose=false;S.PullShut=false;S.Latch=1.;}
    const bool Passage=Level&&FMath::Abs(P.X-15.)<Radius+33.&&FMath::Abs(P.Y)<S.Door*.5+Radius;
    const double D=FMath::Abs(P.X-15.);
    const bool Centered=Level&&FMath::Abs(P.Y)<FMath::Max(46.,S.Door*.5-4.);
    const bool Approaching=Centered&&D<104.&&((C->GetActorForwardVector()|S.Out)*(P.X>15.?-1.:1.)>.12||
        ((C->GetVelocity()|S.Out)*(P.X>15.?-1.:1.)>20.));
    if(S.ManualClose&&S.ReleaseAt<Now&&!S.PullShut)S.ManualClose=false;
    if(S.PullShut&&(Passage||(!Level&&S.Latch<.25))){
        S.PullShut=S.ManualClose=false;S.HoldUntil=Now+1.;S.Latch=1.;
        if(auto* Grip=S.Handles[S.HandleSide].Get())Grip->SetRelativeRotation(FRotator::ZeroRotator);
    }
    if(!S.ManualClose&&(Egress||Approaching||Passage)&&S.HoldUntil<Now+.6){
        PushDoor(S,P,Now,false);
        if(S.Slide>.01&&S.Slide<.95&&!S.Opening){S.Latch=1.;S.Opening=true;}
    }
    if((Passage||Egress)&&S.Slide>.07&&!S.PullShut)S.HoldUntil=FMath::Max(S.HoldUntil,Now+1.15);
    if(!S.Opening&&!S.PullShut&&S.Slide<=0.&&S.HoldUntil<=Now)return;
    if(S.Opening||S.PullShut){
        if(!Level&&S.Latch<.24){S.HoldUntil=0.;S.Opening=false;S.Latch=0.;return;}
        S.Latch+=Dt;
        if(S.Opening&&S.Latch>.235&&S.Latched){
            S.Latched=false;NRAudio::PlayDoorClunk(A,A->GetWorld(),S.Start,true);
        }
    }
    const bool Want=S.HoldUntil>Now;
    if(!Want)S.Opening=false;
    const bool HoldLatch=(S.Opening||S.PullShut)&&S.Latch<=.235;
    const double Next=HoldLatch?S.Slide:FMath::FInterpConstantTo(S.Slide,Want?1.:0.,Dt,Want?(S.Hinged?1.95:2.28):1.47);
    const double Angle=FMath::SmoothStep(0.,1.,Next);
    const double Prev=FMath::SmoothStep(0.,1.,S.Slide);
    if(Next!=S.Slide){
        for(int32 I=0;I<2;I++){
            const FVector High(0.,0.,S.Top*.5);
            if(!SweepLeaf(A,C,LeafCenter(S,I,Prev)+High,LeafCenter(S,I,Angle)+High,LeafTurn(S,I,Angle),
                {2.5,FMath::Max(2.,S.Door*.25-3.),S.Top*.5-4.},Want&&(S.Opening||Egress||Passage))){
                if(auto* Grip=S.Handles[S.HandleSide].Get())Grip->SetRelativeRotation(FRotator::ZeroRotator);
                if(!Want){S.HoldUntil=Now+.68;S.ManualClose=S.PullShut=false;}
                return;
            }
        }
        S.Slide=Next;
        for(int32 I=0;I<2;I++)if(auto* Leaf=S.Leaves[I].Get()){
            Leaf->SetRelativeLocationAndRotation(LeafCenter(S,I,Angle),LeafTurn(S,I,Angle));
        }
        if(Next==0.&&!S.Latched){
            NRAudio::PlayDoorClunk(A,A->GetWorld(),S.Start,false);
            S.Latched=true;S.PullShut=false;S.Latch=0.;
            if(auto* Grip=S.Handles[S.HandleSide].Get())Grip->SetRelativeRotation(FRotator::ZeroRotator);
        }
    }
    if(S.Opening||S.PullShut){
        const double Strength=FMath::SmoothStep(0.,.18,S.Latch)*(1.-FMath::SmoothStep(.39,.73,S.Latch));
        const double Grip=FMath::SmoothStep(.11,.25,S.Latch)*(1.-FMath::SmoothStep(.34,.58,S.Latch));
        if(auto* Handle=S.Handles[S.HandleSide].Get())Handle->SetRelativeRotation(FRotator(0,0,Grip*29.*(S.HandleSide?1.:-1.)));
        if(Level&&Strength>.001){
            const auto Contact=EntryHandle(S,S.HandleSide,S.FromStreet,Angle);
            const double Blend=1.-FMath::SmoothStep(64.,94.,FVector::Dist2D(P,Contact));
            const auto N=LeafTurn(S,S.HandleSide,Angle).RotateVector({S.FromStreet?1.:-1.,0.,0.});
            if(Blend>0.)C->ReachHandle(A->GetActorTransform().TransformPosition(Contact),
                A->GetActorTransform().TransformVectorNoScale(N),float(Strength*Blend),float(Grip));
        }
        if(S.Latch>.8)S.Opening=false;
    }
}
