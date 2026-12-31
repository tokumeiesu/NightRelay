namespace NRIslandWalkQA {
struct FRun {
    TWeakObjectPtr<ANRGameMode> Owner;
    TArray<FVector> Pads;
    FVector Along,Across;
    int32 Step=0,FloorSamples=0;
    double Started=0.,Walking=0.,Air=0.,Last=0.;
    bool Done=false;
};
static FRun Trial;
inline bool Enabled(){
    return FApp::IsUnattended()&&FParse::Param(FCommandLine::Get(),TEXT("NRIslandWalkQA"))&&
        !FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_WORLD_DIR")).IsEmpty()&&
        !FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_SAVE_DIR")).IsEmpty();
}
inline void Offer(ANRGameMode* GM,const FString& Source,FVector Hall,FVector Door,FVector Left,FVector Right,FVector Face,FVector Side){
    if(!Enabled())return;
    FString Match;
    if(!FParse::Value(FCommandLine::Get(),TEXT("NRIslandWalkId="),Match)||Source!=Match)return;
    if(Trial.Owner.Get()!=GM)Trial=FRun{};
    Trial.Owner=GM;
    if(!Trial.Pads.IsEmpty())return;
    Trial.Pads={Hall,Door,Left,Right};Trial.Along=Face;Trial.Across=Side;
}
inline void Tick(ANRGameMode* GM){
    if(!Enabled())return;
    if(Trial.Owner.Get()!=GM){Trial=FRun{};Trial.Owner=GM;}
    if(Trial.Done)return;
    auto* World=GM->GetWorld();auto* PC=World?World->GetFirstPlayerController():nullptr;
    auto* Person=PC?Cast<ANRCharacter>(PC->GetPawn()):nullptr;
    if(!Person)return;
    auto* Move=Person->GetCharacterMovement();const auto* Capsule=Person->GetCapsuleComponent();
    const double Now=FPlatformTime::Seconds();
    if(Trial.Started<=0.){
        Trial.Started=Now;float X=0.f,Y=0.f;
        if(FParse::Value(FCommandLine::Get(),TEXT("NRIslandWarmX="),X)&&FParse::Value(FCommandLine::Get(),TEXT("NRIslandWarmY="),Y)&&
           FMath::IsFinite(X)&&FMath::IsFinite(Y)&&FMath::Abs(X)<400000.&&FMath::Abs(Y)<400000.){
            FHitResult Surface;
            FCollisionQueryParams GroundQuery(SCENE_QUERY_STAT(NRIslandWarm),true,Person);
            if(World->LineTraceSingleByChannel(Surface,FVector(X,Y,100000.),FVector(X,Y,-30000.),ECC_Visibility,GroundQuery))
                Person->SetActorLocation(Surface.ImpactPoint+FVector(0,0,125.),false,nullptr,ETeleportType::TeleportPhysics);
        }
    }
    auto End=[&](const TCHAR* Status){
        Trial.Done=true;Move->StopMovementImmediately();
        UE_LOG(LogTemp,Display,TEXT("NightRelay station walk result | %s | waypoints %d/4 | deck checks %d | airborne %.3f s"),
            Status,Trial.Step,Trial.FloorSamples,Trial.Air);
        if(!Trial.Pads.IsEmpty())
            FScreenshotRequest::RequestScreenshot(FPaths::Combine(FPaths::ProjectSavedDir(),TEXT("NightRelay-Island-Walk-QA.png")),false,false,false);
    };
    const FCollisionQueryParams PX(SCENE_QUERY_STAT(NRIslandPlatformQA),true,Person);
    auto DeckAt=[&](FVector P,FHitResult& Hit){
        return World->LineTraceSingleByChannel(Hit,P+FVector(0,0,98.),P-FVector(0,0,42.),ECC_Pawn,PX)&&
            Hit.GetComponent()&&Hit.GetComponent()->ComponentHasTag(TEXT("NRStationDeck"))&&
            Hit.GetComponent()->GetCollisionResponseToChannel(ECC_Vehicle)==ECR_Ignore&&Hit.ImpactNormal.Z>.80;
    };
    if(Trial.Walking<=0.){
        if(Now-Trial.Started>125.){End(TEXT("no-published-island-route"));return;}
        if(Trial.Pads.Num()!=4)return;
        FHitResult AtHall;
        for(int32 I=0;I<Trial.Pads.Num();++I){
            const FVector P=Trial.Pads[I],Q=I?Trial.Pads[I-1]:P;
            for(double T:{0.,.25,.50,.75,1.}){
                FHitResult H;
                if(!DeckAt(FMath::Lerp(Q,P,T),H))return;
                if(!I)AtHall=H;
            }
        }
        const FVector Spawn=AtHall.ImpactPoint+FVector(0,0,Capsule->GetScaledCapsuleHalfHeight()+3.);
        const FCollisionQueryParams Q(SCENE_QUERY_STAT(NRIslandPlatformSpawn),false,Person);
        if(World->OverlapBlockingTestByChannel(Spawn,FQuat::Identity,ECC_Pawn,
               FCollisionShape::MakeCapsule(Capsule->GetScaledCapsuleRadius(),Capsule->GetScaledCapsuleHalfHeight()),Q)){
            End(TEXT("hall-capsule-blocked"));return;
        }
        Person->SetActorLocation(Spawn,false,nullptr,ETeleportType::TeleportPhysics);
        Person->DisableInput(PC);Move->StopMovementImmediately();Move->SetMovementMode(MOVE_Falling);
        const FVector Look=Trial.Pads[1],Eye=Look+Trial.Along*1100.+Trial.Across*1350.+FVector(0,0,1200.);
        if(auto* Camera=World->SpawnActor<ACameraActor>(Eye,(Look-Eye).Rotation()))PC->SetViewTarget(Camera);
        Trial.Walking=Trial.Last=Now;Trial.Step=1;
        UE_LOG(LogTemp,Display,TEXT("NightRelay station walk setup | floor checked 20 samples | capsule starts in concourse"));
        return;
    }
    if(Now-Trial.Walking>25.){End(TEXT("walking-timeout"));return;}
    if(!Move->IsMovingOnGround()&&Now-Trial.Walking>.35)Trial.Air+=FMath::Clamp(Now-Trial.Last,0.,.2);
    Trial.Last=Now;
    if(Trial.Air>.25){End(TEXT("lost-station-floor"));return;}
    const FVector Here=Person->GetActorLocation(),Goal=Trial.Pads[Trial.Step];
    FHitResult Floor;
    if(DeckAt(FVector(Here.X,Here.Y,Goal.Z),Floor))++Trial.FloorSamples;
    if(FVector::DistSquared2D(Here,Goal)<FMath::Square(34.)&&Move->IsMovingOnGround()){
        if(++Trial.Step==Trial.Pads.Num()){End(TEXT("pass-both-boarding-sides"));return;}
    }
    Person->AddMovementInput((Trial.Pads[Trial.Step]-Here).GetSafeNormal2D(),.42);
}
} // namespace NRIslandWalkQA