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
    // A single press starts the real leaf and queues the crossing until
    // clear. A person walking away from the door cancels the request.
    if(!InShop()&&!AtHome()&&BuildingVisitState)if(auto Hall=BuildingVisitState->Current.Pin()){
        if(auto* Exit=Hall->DoorFromRoom(C)){
            const auto P=Exit->Local(At);
            if((C->GetActorForwardVector()|Exit->Out)>.10||(!Window&&P.X>-85.)){
                if(Activate)Hall->AskOut(C,*Exit,Time);
                return Hall->RequestedUntil>Time?TEXT("出口を開いています"):TEXT("E　扉を開けて外へ出る");
            }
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
