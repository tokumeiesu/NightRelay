FString ANRGameMode::OpeningAction(ANRCharacter* C,bool Activate)const{
    if(!C||C->Gear().health<=0.||C->IsTransitManaged()||C->InWater()||C->Swinging()||bEarthPreview)return {};
    using namespace NRRetail;
    const double Time=GetWorld()->GetTimeSeconds();
    double Best=DBL_MAX;
    int32 Side=INDEX_NONE;
    FShop* Entry=nullptr;FCasement* Window=nullptr;bool Outside=true;
    const auto At=C->GetActorLocation();
    auto Visit=[&](FShop& S){
        auto* A=S.Actor.Get();if(!A)return;
        const FVector P=S.Local(At);double Score=0.;
        if(FMath::Abs(P.X-15.)<111.+S.Door*.5&&FMath::Abs(P.Y)<S.Door+84.&&P.Z>22.&&P.Z<183.){
            const double Angle=FMath::SmoothStep(0.,1.,S.Slide);
            for(int32 J=0;J<2;J++)if(S.Leaves[J].IsValid()&&S.LeafBlock[J].IsValid()&&
               S.LeafBlock[J]->GetCollisionEnabled()!=ECollisionEnabled::NoCollision){
                const bool Front=((P-LeafCenter(S,J,Angle))|LeafTurn(S,J,Angle).GetForwardVector())>0.;
                if(CloseEnough(C,A,EntryHandle(S,J,Front,Angle),86.,Score)&&Score<Best){
                    Best=Score;Entry=&S;Side=J;Outside=Front;Window=nullptr;
                }
            }
        }
        for(auto& W:S.Windows){
            auto* Frame=W.Owner.Get();
            if(!Frame||!W.Sash.IsValid()||!W.Blocker.IsValid()||W.Blocker->GetCollisionEnabled()==ECollisionEnabled::NoCollision)continue;
            const FVector Local=Frame->GetActorTransform().InverseTransformPosition(At);
            if(FVector::DistSquared2D(Local,W.Bottom)>FMath::Square(233.)||FMath::Abs(Local.Z-W.Bottom.Z-W.HandZ)>76.)continue;
            const bool Front=((Local-W.At(W.Fraction))|W.Turn(W.Fraction).GetForwardVector())>0.;
            if(CloseEnough(C,Frame,W.Grip(Front),85.,Score)&&Score<Best){
                Best=Score;Entry=nullptr;Window=&W;Outside=Front;
            }
        }
    };
    if(BuildingVisitState)for(const auto& Hall:BuildingVisitState->Near){
        Visit(Hall->Entrance);
        if(Hall->TrackDoor.Actor.IsValid())Visit(Hall->TrackDoor);
    }
    if(Retail)for(auto& Pair:Retail->Shops)Visit(Pair.Value);
    if(Life)Visit(Life->Room);
    // The regular exit is a walk through the moving leaves. Offer a physical
    // threshold assist from inside if a streamed shell still catches the capsule.
    if(BuildingVisitState)if(auto Hall=BuildingVisitState->Current.Pin()){
        auto& Exit=Hall->Entrance;
        const FVector Local=Exit.Local(At);
        if(Hall->Inside&&Hall->Floor==0&&!Hall->Lift.Occupied&&Exit.Actor.IsValid()&&
           Local.X> -158.&&Local.X<8.&&FMath::Abs(Local.Y)<Exit.Door*.5+24.&&
           FMath::Abs(Local.Z-C->GetSimpleCollisionHalfHeight())<62.&&
           (C->GetActorForwardVector()|Exit.Out)>.14){
            if(Exit.Slide<.93){
                if(Activate){Exit.PullShut=Exit.ManualClose=false;PushDoor(Exit,Local,Time,false);}
                return TEXT("E　玄関を開けて外へ");
            }
            if(Activate){
                FCollisionQueryParams Q(SCENE_QUERY_STAT(NRThresholdExit),false,C);
                const double Half=C->GetSimpleCollisionHalfHeight(),Radius=C->GetSimpleCollisionRadius();
                const auto Shape=FCollisionShape::MakeCapsule(Radius,Half);
                for(double Run:{95.,140.,195.,260.,335.}){
                    const auto Probe=Exit.Start+Exit.Out*Run;FHitResult Hit;
                    if(!GetWorld()->LineTraceSingleByChannel(Hit,Probe+FVector(0,0,67.),Probe-FVector(0,0,194.),ECC_Pawn,Q)||
                       Hit.bStartPenetrating||Hit.ImpactNormal.Z<.72||Cast<APawn>(Hit.GetActor()))continue;
                    const auto Seat=Hit.ImpactPoint+FVector(0,0,Half+5.);
                    if(GetWorld()->OverlapBlockingTestByChannel(Seat,FQuat::Identity,ECC_Pawn,Shape,Q))continue;
                    // Do not cross a second wall, traffic, or a solid roadside object.
                    if(GetWorld()->SweepSingleByChannel(Hit,Seat,Exit.Start+Exit.Out*(Radius+28.)+FVector(0,0,Half+12.),
                        FQuat::Identity,ECC_Pawn,FCollisionShape::MakeCapsule(Radius*.9,Half*.69),Q))continue;
                    C->SetBase(static_cast<UPrimitiveComponent*>(nullptr));C->ReleaseHandle();C->GetCharacterMovement()->StopMovementImmediately();
                    C->SetActorLocation(Seat,false,nullptr,ETeleportType::TeleportPhysics);
                    C->GetCharacterMovement()->bForceNextFloorCheck=true;
                    Exit.HoldUntil=Time+1.3;Hall->Inside=false;BuildingVisitState->Current.Reset();break;
                }
            }
            return TEXT("E　玄関から外へ出る");
        }
    }
    if(Window){
        if(Activate&&!Window->Busy){
            Window->Exterior=Outside;Window->Target=Window->Fraction<.53;
            if(Window->Fraction<.01)Window->Direction=Outside?1.:-1.;
            Window->Busy=true;Window->Latch=0.;Window->Latched=true;
            C->ReleaseControls();
            const auto Aim=(Window->Owner->GetActorTransform().TransformPosition(Window->Grip(Outside))-At).GetSafeNormal2D();
            if(!Aim.IsNearlyZero())C->SetActorRotation(Aim.Rotation());
        }
        return Window->Busy?TEXT("窓の取っ手を操作中"):Window->Fraction>.53?TEXT("E　窓を閉める"):TEXT("E　窓を開ける");
    }
    if(Entry){
        if(Activate){
            const auto Local=Entry->Local(At);
            C->ReleaseControls();PushDoor(*Entry,Local,Time,true,Side);
            const auto P=EntryHandle(*Entry,Side,Outside,FMath::SmoothStep(0.,1.,Entry->Slide));
            const auto Aim=(Entry->Actor->GetActorTransform().TransformPosition(P)-At).GetSafeNormal2D();
            if(!Aim.IsNearlyZero())C->SetActorRotation(Aim.Rotation());
        }
        return Entry->PullShut?TEXT("ドアを閉めています"):Entry->Opening?TEXT("ドアを開いています"):Entry->Slide>.83?TEXT("E　ドアを閉める"):TEXT("E　ドアを開ける　／　そのまま歩いて入る");
    }
    return {};
}
bool ANRGameMode::UseOpening(APlayerController* PC){
    return PC&&!OpeningAction(Cast<ANRCharacter>(PC->GetPawn()),true).IsEmpty();
}
