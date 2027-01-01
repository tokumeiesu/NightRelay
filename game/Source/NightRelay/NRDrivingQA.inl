
// Opt-in Development package replay. No simulated transforms after spawning:
// steering and throttle execute in the possessed player's normal Pawn::Tick.
void ANRGameMode::TickDrivingQA(float D){
    if(bDrivingQAFinished)return;
    if(!bDrivingQAInit){
        bDrivingQAInit=true;
        if(!FApp::IsUnattended()||!FParse::Param(FCommandLine::Get(),TEXT("NRDrivingQA"))||
           FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_WORLD_DIR")).IsEmpty()||
           FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_SAVE_DIR")).IsEmpty()){
            bDrivingQAFinished=true;return;
        }
        bDrivingCurve=FParse::Param(FCommandLine::Get(),TEXT("NRDriveCurvePreview"));
        DrivingQAStarted=FPlatformTime::Seconds();
        TArray<FString> Lines;
        if(FFileHelper::LoadFileToStringArray(Lines,*FPaths::Combine(WorldDir(),TEXT("driving-qa.tsv")))&&Lines.Num()>=2&&Lines.Num()<=4096){
            for(const FString& Line:Lines){
                TArray<FString> P;Line.ParseIntoArrayWS(P);
                double X=0.,Y=0.;
                if(P.Num()!=2||!LexTryParseString(X,*P[0])||!LexTryParseString(Y,*P[1])||
                   !FMath::IsFinite(X)||!FMath::IsFinite(Y)||FMath::Abs(X)>2000000.||FMath::Abs(Y)>2000000.||
                   (!DrivingQARoute.IsEmpty()&&FVector2D::Distance(DrivingQARoute.Last(),FVector2D(X,Y))<10.)){
                    DrivingQARoute.Reset();break;
                }
                DrivingQARoute.Emplace(X,Y);
            }
        }
        if(bDrivingCurve){
            std::vector<NRDriveRoute::XY> Points;
            Points.reserve(DrivingQARoute.Num());
            for(const auto P:DrivingQARoute)Points.push_back({P.X*.01,P.Y*.01});
            if(!DrivingCurvePath.init(Points)){DrivingQARoute.Reset();}
        }
        for(int32 I=1;I<DrivingQARoute.Num();++I)DrivingQARouteCm+=FVector2D::Distance(DrivingQARoute[I-1],DrivingQARoute[I]);
        if(DrivingQARoute.Num()<2){bDrivingQAFinished=true;UE_LOG(LogTemp,Warning,TEXT("NightRelay driving QA invalid route"));return;}
    }
    const double Now=FPlatformTime::Seconds();
    auto* PC=GetWorld()->GetFirstPlayerController();if(!PC)return;
    auto* Car=Cast<ANRPlayerRoadPawn>(PC->GetPawn());
    if(!Car){
        if(Now-DrivingQAStarted>20.){bDrivingQAFinished=true;UE_LOG(LogTemp,Warning,TEXT("NightRelay driving QA initial ground unavailable | support %d overlap %d"),DrivingSpawnNoSupport,DrivingSpawnOverlap);return;}
        if(bEarthPreview||!HasTerrain())return;
        const auto A=DrivingQARoute[0], Dir=(DrivingQARoute[1]-A).GetSafeNormal();
        if(FMath::Max(FMath::Abs(A.X),FMath::Abs(A.Y))>RegionSize*50.-300.)return;
        // Use the natural terrain stream at the QA starting point.
        APawn* Old=PC->GetPawn();if(!Old)return;
        const double Ground=GroundHeight(A.X,A.Y);
        if(FVector2D::Distance(FVector2D(Old->GetActorLocation().X,Old->GetActorLocation().Y),A)>100.)
            Old->SetActorLocation(FVector(A.X,A.Y,Ground+180.),false,nullptr,ETeleportType::TeleportPhysics);
        const double Yaw=FMath::RadiansToDegrees(FMath::Atan2(Dir.Y,Dir.X));
        FTransform Start;
        // Ignore only the outgoing QA character for admission, not scenery or other actors.
        const bool bOldCollision=Old->GetActorEnableCollision();
        Old->SetActorEnableCollision(false);
        if(!ANRPlayerRoadPawn::DrivingQASpawn(GetWorld(),FVector(A.X,A.Y,Ground+78.),Yaw,Start)){
            Old->SetActorEnableCollision(bOldCollision);++DrivingSpawnNoSupport;return;
        }
        FActorSpawnParameters Params;
        Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::DontSpawnIfColliding;
        Car=GetWorld()->SpawnActor<ANRPlayerRoadPawn>(ANRPlayerRoadPawn::StaticClass(),Start,Params);
        Old->SetActorEnableCollision(bOldCollision);
        if(!Car){
            ++DrivingSpawnOverlap;
            if(DrivingSpawnOverlap==1){
                TArray<FOverlapResult> Overlaps;FCollisionQueryParams Query(SCENE_QUERY_STAT(NRReplaySpawnDiagnose),false,Old);
                GetWorld()->OverlapMultiByChannel(Overlaps,Start.GetLocation(),Start.GetRotation(),ECC_Vehicle,
                  FCollisionShape::MakeBox(FVector(192.,87.,47.)),Query);
                UE_LOG(LogTemp,Display,TEXT("NightRelay replay center rejected | height %.2f cm | %d overlap contacts"),Start.GetLocation().Z,Overlaps.Num());
                for(const auto& Contact:Overlaps)if(const auto* Comp=Contact.GetComponent())if(Contact.bBlockingHit){
                    FString ContactTags;for(const auto Tag:Comp->ComponentTags){if(ContactTags.Len()>220)break;ContactTags+=Tag.ToString()+TEXT(" ");}
                    UE_LOG(LogTemp,Display,TEXT("NightRelay replay initial blocking component: %s/%s [%s]"),*GetNameSafe(Contact.GetActor()),*GetNameSafe(Comp),*ContactTags);
                }
            }
            if(!FParse::Param(FCommandLine::Get(),TEXT("NRDrivingQALaneAdmission")))return;
            // Lane admission is opt-in for replays derived from map centerlines.
            // Preserve exact route, require natural four-wheel support and the same
            // spawn collision policy. Never raise the hull or admit another deck.
            Old->SetActorEnableCollision(false);
            for(double Side:{155.,-155.,85.,-85.}){
                const FVector2D P=A+FVector2D(-Dir.Y,Dir.X)*Side;
                FTransform LaneTransform;
                if(!ANRPlayerRoadPawn::DrivingQASpawn(GetWorld(),FVector(P.X,P.Y,Ground+78.),Yaw,LaneTransform)||
                   FMath::Abs(LaneTransform.GetLocation().Z-Start.GetLocation().Z)>55.)continue;
                Car=GetWorld()->SpawnActor<ANRPlayerRoadPawn>(ANRPlayerRoadPawn::StaticClass(),LaneTransform,Params);
                if(Car){Start=LaneTransform;UE_LOG(LogTemp,Display,TEXT("NightRelay replay lane admitted | offset %.0f cm | wheel-fit height %.2f cm"),Side,LaneTransform.GetLocation().Z);break;}
            }
            Old->SetActorEnableCollision(bOldCollision);
            if(!Car)return;
        }
        PC->Possess(Car); Old->Destroy(); Car->bDrivingQA=true;
        DrivingQAStarted=Now;DrivingQALastFrame=Now;DrivingQALastLocation=Start.GetLocation();
        UE_LOG(LogTemp,Display,TEXT("NightRelay driving QA start | cap %.1f km/h | points %d | curve %d | XY %.1f %.1f"),
                NRRoadCar::TopSpeed(Car->DriverProfile())*3.6,DrivingQARoute.Num(),int32(bDrivingCurve),A.X,A.Y);
        return;
    }
    if(!Car->bDrivingQA){bDrivingQAFinished=true;return;}
    if(DrivingQAFrameMs.Num()<20000&&D>0.f&&Now>DrivingQALastFrame)DrivingQAFrameMs.Add((Now-DrivingQALastFrame)*1000.);
    DrivingQALastFrame=Now;
    const auto P=Car->GetActorLocation();const FVector2D XY(P.X,P.Y);
    const FVector2D Previous(DrivingQALastLocation.X,DrivingQALastLocation.Y);
    const double Step=FVector::Dist2D(P,DrivingQALastLocation);
    DrivingQALastLocation=P;
    if(Step<1800.)DrivingQAPathMeters+=Step*.01;
    const double KmH=Car->GetVelocity().Size2D()*.036;
    const bool Park=FParse::Param(FCommandLine::Get(),TEXT("NRDriveParkQA"));
    const double BayGap=Park?FVector2D::Distance(XY,DrivingQARoute.Last()):0.;
    if(Park)if(auto* HUD=Cast<ANRHUD>(PC->GetHUD()))HUD->ParkingDriveQA(this,Car);
    DrivingQAPeak=FMath::Max(DrivingQAPeak,KmH);
    if(!bDrivingQAVehicleShot&&Now-DrivingQAStarted>=4.0&&
       FParse::Param(FCommandLine::Get(),TEXT("NRDrivingQAScreenshot"))){
        bDrivingQAVehicleShot=true;
        const FString File=FPaths::Combine(FPaths::ProjectSavedDir(),TEXT("NightRelay-Car-QA.png"));
        FScreenshotRequest::RequestScreenshot(File,false,false,false);
        UE_LOG(LogTemp,Display,TEXT("NightRelay driving QA screenshot requested %s"),*File);
    }
    int32 Closest=INDEX_NONE;double Nearest=TNumericLimits<double>::Max();
    for(const auto& Photo:PhotoTiles){const double R=(Photo.Center-XY).SizeSquared();if(R<Nearest){Nearest=R;Closest=Photo.Section;}}
    const int32 Visual=Closest!=INDEX_NONE&&ResidentPhotoMaterials.Contains(Closest)?Closest:INDEX_NONE;
    if(Visual==INDEX_NONE)++DrivingQABareFrames;
    if(DrivingQALastVisual!=Visual){++DrivingQAVisualChanges;DrivingQALastVisual=Visual;}
    while(DrivingQAIndex+1<DrivingQARoute.Num()){
        const FVector2D B=DrivingQARoute[DrivingQAIndex], Vec=B-DrivingQARoute[DrivingQAIndex-1];
        if(FVector2D::DotProduct(XY-B,Vec)<0.)break;
        ++DrivingQAIndex;
    }
    const FVector2D A=DrivingQARoute[DrivingQAIndex-1],B=DrivingQARoute[DrivingQAIndex];
    const FVector2D Dir=(B-A).GetSafeNormal();
    double Off=FMath::Abs(Dir.X*(XY.Y-A.Y)-Dir.Y*(XY.X-A.X));
    const bool NoFault=Car->MissingSupport==0&&Car->HeightStops==0&&Car->SweepStops==0;
    const bool End=NRRoadQA::FinishCrossing({Previous.X,Previous.Y},{XY.X,XY.Y},{A.X,A.Y},{B.X,B.Y},
        DrivingQAIndex==DrivingQARoute.Num()-1,NoFault,DrivingQAPathMeters*100.,DrivingQARouteCm)==NRRoadQA::GateResult::Forward;
    NRDriveRoute::Command Curve;
    double TimeLimit=75.;
    if(bDrivingCurve){
        Curve=DrivingCurvePath.tick(DrivingCurveProgress,{P.X*.01,P.Y*.01},
             FMath::DegreesToRadians(Car->GetActorRotation().Yaw),KmH/3.6,NRRoadCar::TopSpeed(Car->DriverProfile()));
        Off=Curve.lateral*100.;
        TimeLimit=FMath::Clamp(30.+DrivingCurvePath.length.back()/20.,75.,900.);
    }
    const TCHAR* Stop=Step>=1800.?TEXT("reposition"):
        Car->MissingSupport?TEXT("no-wheel-support"):Car->HeightStops?TEXT("height-step"):Car->SweepStops?TEXT("blocking-sweep"):
        ((!Park&&End)||(Park&&BayGap<450.&&KmH<.85&&DrivingQAPathMeters>1.))?TEXT("finish"):Off>450.?TEXT("left-route"):Now-DrivingQAStarted>TimeLimit?TEXT("timeout"):nullptr;
    if(Stop){
        bDrivingQAFinished=true;Car->QAThrottle=-1.;Car->QATurn=0.;
        if(Car->SweepStops){
            const auto V=GeographicPosition(P);
            UE_LOG(LogTemp,Display,TEXT("NightRelay blocking position | lat %.8f lon %.8f | %s"),V.X,V.Y,*Car->QALastBlock);
        }
        UE_LOG(LogTemp,Display,TEXT("NightRelay driving QA requested terrain-fit corrections | %d"),Car->QATerrainFits);
        if(FParse::Param(FCommandLine::Get(),TEXT("NRBridgeHeightAudit"))){
            const FVector Forward=Car->GetActorForwardVector().GetSafeNormal2D();
            const FVector Right=Car->GetActorRightVector().GetSafeNormal2D();
            for(double D0:{-300.,-150.,0.,150.,300.})for(double S0:{-85.,0.,85.}){
                const FVector Center=P+Forward*D0+Right*S0;
                const FVector ProbeTop(Center.X,Center.Y,Center.Z+1000.),ProbeBottom(Center.X,Center.Y,Center.Z-2400.);
                double Terrain=-1.e8,Deck=-1.e8;
                FCollisionQueryParams Sample(SCENE_QUERY_STAT(NRBridgeHeightAudit),true,Car);
                for(TObjectIterator<UProceduralMeshComponent> It;It;++It){
                    UProceduralMeshComponent* Component=*It;
                    if(!IsValid(Component)||Component->GetWorld()!=GetWorld()||!Component->IsRegistered()||Component->GetCollisionEnabled()==ECollisionEnabled::NoCollision)continue;
                    const bool IsTerrain=Component->ComponentHasTag(TEXT("NRDriveTerrain")),IsDeck=Component->ComponentHasTag(TEXT("NRRoadDeck"));
                    if((!IsTerrain&&!IsDeck)||!FMath::LineBoxIntersection(Component->Bounds.GetBox().ExpandBy(2.),ProbeTop,ProbeBottom,ProbeBottom-ProbeTop))continue;
                    FHitResult SampleHit;if(Component->LineTraceComponent(SampleHit,ProbeTop,ProbeBottom,Sample)){
                        if(IsTerrain)Terrain=FMath::Max(Terrain,SampleHit.ImpactPoint.Z);
                        if(IsDeck)Deck=FMath::Max(Deck,SampleHit.ImpactPoint.Z);
                    }
                }
                UE_LOG(LogTemp,Display,TEXT("NightRelay bridge grade audit | ahead %.0f side %.0f | original DEM %.2f | terrain %.2f | deck %.2f | car %.2f"),D0,S0,GroundHeight(Center.X,Center.Y,true),Terrain,Deck,P.Z);
            }
        }
        DrivingQAFrameMs.Sort();
        const int32 N=DrivingQAFrameMs.Num();
        const double Median=N?DrivingQAFrameMs[N/2]:0.,P95=N?DrivingQAFrameMs[(N-1)*95/100]:0.;
        UE_LOG(LogTemp,Display,TEXT("NightRelay driving QA result | %s | cap %.1f peak %.1f km/h | %.2f m | wheel miss %d height stop %d sweep %d | max supported rise %.2f cm | wall tick p50 %.2f p95 %.2f ms n %d | ground photo absent %d changes %d | XY %.1f %.1f off %.1f cm"),
            Stop,NRRoadCar::TopSpeed(Car->DriverProfile())*3.6,DrivingQAPeak,DrivingQAPathMeters,Car->MissingSupport,Car->HeightStops,Car->SweepStops,Car->LargestWheelHeightCm,Median,P95,N,DrivingQABareFrames,DrivingQAVisualChanges,XY.X,XY.Y,Off);
        return;
    }
    if(Now>=DrivingQAReportAt){
        DrivingQAReportAt=Now+1.;
        UE_LOG(LogTemp,Display,TEXT("NightRelay driving QA sample | %.1f km/h | %.1f m | wheel Z %.1f cm | terrain %d photos %d nearest %d object cells %d | XY %.1f %.1f"),
            KmH,DrivingQAPathMeters,P.Z-78.,TerrainTiles.Num(),ResidentPhotoMaterials.Num(),Visual,ObjectTiles.Num(),XY.X,XY.Y);
    }
    if(bDrivingCurve){
        // The route controller's proximity finish is advisory; the objective is
        // the forward swept gate above. Continue slowly until actual crossing.
        Car->QATurn=Curve.turn;
        Car->QAThrottle=Curve.finished?(KmH<10.? .50:-.25):Curve.throttle;
        return;
    }
    const double Ahead=Park?FMath::Clamp(120.+KmH*7.,130.,230.):FMath::Clamp(300.+KmH*12.,400.,4500.);
    FVector2D Target=A+Dir*FMath::Clamp(FVector2D::DotProduct(XY-A,Dir)+Ahead,0.,(B-A).Size());
    const double Unused=Ahead-FVector2D::Distance(XY,Target);
    if(Unused>0.&&DrivingQAIndex+1<DrivingQARoute.Num()&&Target.Equals(B,1.)){
        const auto C=DrivingQARoute[DrivingQAIndex+1];
        Target=B+(C-B).GetSafeNormal()*FMath::Min((C-B).Size(),Unused);
    }
    const FVector2D Aim=Target-XY;
    const double Want=FMath::RadiansToDegrees(FMath::Atan2(Aim.Y,Aim.X));
    const double Err=FMath::FindDeltaAngleDegrees(Car->GetActorRotation().Yaw,Want);
    Car->QATurn=FMath::Clamp(Err*.12,-1.,1.);
    Car->QAThrottle=Park?(BayGap<360.||KmH>13.?-.9:KmH<10.?.38:0.):FMath::Abs(Err)>17.&&KmH>55.?-.8:1.;
}


// Development only: physically follow the signed lane graph. No cart or driver
// transform after initial scene admission; normal ground support and collision
// and the ordinary seat interaction govern all subsequent progress.
bool ANRGameMode::VisitChainSurface(FVector XY,FVector2D Dir,int8 Grade,double& Height,FVector2D* SpanA,FVector2D* SpanB,double* HalfWidth) const{
    if(!HasTerrain()||TileWidth<1||bEarthPreview)return false;
    const double Span=RegionSize*100./TileWidth;
    const int32 SX=FMath::FloorToInt(XY.Y/Span+TileWidth*.5),SY=FMath::FloorToInt(-XY.X/Span+TileWidth*.5);
    if(SX<0||SY<0||SX>=TileWidth||SY>=TileWidth)return false;
    const auto* Roads=ObjectTiles.Find(SY*TileWidth+SX);if(!Roads||Roads->RoadVisuals.IsEmpty())return false;
    double Best=FMath::Square(360.);bool Matched=false;
    for(const auto& Value:Roads->Roads){
        const TSharedPtr<FJsonObject>* O=nullptr;double Layer=0.;NRRoadRuntime::FSpan R;
        if(!Value.IsValid()||!Value->TryGetObject(O)||!O||!O->IsValid()||!R.Read(Value)||R.Length<70.||R.Foot)continue;
        (*O)->TryGetNumberField(TEXT("level"),Layer);if(Layer!=Grade||R.Deck!=(Grade>0))continue;
        const FVector2D Forward=(R.B-R.A)/R.Length;
        if(FMath::Abs(FVector2D::DotProduct(Dir,Forward))<.84)continue;
        const double T=FMath::Clamp(FVector2D::DotProduct(FVector2D(XY)-R.A,Forward)/R.Length,0.,1.);
        const FVector2D Near=FMath::Lerp(R.A,R.B,T);
        const double D=FVector2D::DistSquared(FVector2D(XY),Near);
        if(D>=Best)continue;
        Height=GroundHeight(Near.X,Near.Y)+FMath::Lerp(R.Rise0,R.Rise1,T)+5.+R.Width*.16;Best=D;Matched=true;
        if(SpanA)*SpanA=R.A;
        if(SpanB)*SpanB=R.B;
        if(HalfWidth)*HalfWidth=R.Width*50.;
    }
    if(!Matched)return false;
    FHitResult Hit;FCollisionQueryParams Query(SCENE_QUERY_STAT(NRVisitChainDeck),false);
    if(const auto* PC=GetWorld()->GetFirstPlayerController())if(APawn* Pawn=static_cast<APawn*>(PC->GetPawn()))Query.AddIgnoredActor(Pawn);
    if(!GetWorld()->LineTraceSingleByChannel(Hit,FVector(XY.X,XY.Y,Height+115.),FVector(XY.X,XY.Y,Height-115.),ECC_Visibility,Query)||
       Hit.ImpactNormal.Z<.76||!Hit.GetComponent()||(Grade>0&&!Hit.GetComponent()->ComponentHasTag(TEXT("NRRoadDeck"))))return false;
    Height=Hit.ImpactPoint.Z;return true;
}
void ANRGameMode::TickVisitChainQA(){
    if(VisitChainStage<0)return;
    if(!bVisitChainInitialized){
        bVisitChainInitialized=true;VisitChainStart=FPlatformTime::Seconds();
        if(!FApp::IsUnattended()||FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_WORLD_DIR")).IsEmpty()||
           FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_SAVE_DIR")).IsEmpty()){VisitChainStage=-1;return;}
    }
    const bool LocalOnly=FParse::Param(FCommandLine::Get(),TEXT("NRVisitChainLocal"));
    double ExitAt=-1.;FParse::Value(FCommandLine::Get(),TEXT("NRVisitChainExitAt="),ExitAt);
    const bool RampOnly=FMath::IsFinite(ExitAt)&&ExitAt>200.&&ExitAt<1500.&&!LocalOnly;
    const double Now=FPlatformTime::Seconds();
    auto* PC=Cast<ANRVehicleController>(GetWorld()->GetFirstPlayerController());if(!PC||!PC->GetPawn())return;
    auto* HUD=Cast<ANRHUD>(PC->GetHUD());if(!HUD)return;
    auto Stop=[&](const TCHAR* Why){
        const auto LL=GeographicPosition(PC->GetPawn()->GetActorLocation());
        auto* Car=VisitChainVehicle.Get();
        if(Car){Car->QATurn=0.;Car->QAThrottle=-1.;Car->Park();}
        UE_LOG(LogTemp,Display,TEXT("NightRelay visit chain result | %s | stage %d | %.2f m physical | %.8f %.8f | support %d height %d sweep %d | %s"),
            Why,VisitChainStage,VisitChainMeters,LL.X,LL.Y,Car?Car->MissingSupport:0,Car?Car->HeightStops:0,Car?Car->SweepStops:0,Car?*Car->QALastBlock:TEXT(""));
        VisitChainStage=-1;
    };
    if(VisitChainStage==0){
        if(Now-VisitChainStart>43.){Stop(VisitChain.Path.IsEmpty()?TEXT("no mapped route"):TEXT("mapped entry deck not admitted"));return;}
        if(!HasTerrain()||bEarthPreview)return;
        if(VisitChain.Path.IsEmpty()){
            int32 Slot=2;FParse::Value(FCommandLine::Get(),TEXT("NRVisitChainSlot="),Slot);
            if(StreetParkingVisits.IsEmpty())return;
            VisitChain=StreetParkingVisits[FMath::Clamp(Slot,0,StreetParkingVisits.Num()-1)];
            std::vector<NRDriveRoute::XY> In,Out;
            for(int32 I=0;I<VisitChain.Path.Num();++I){
                FVector V;if(!LocalPosition(VisitChain.Path[I],V)){Stop(TEXT("route outside loaded world"));return;}
                if(I<=VisitChain.StopIndex)In.push_back({V.X*.01,V.Y*.01});
                if(I>=VisitChain.StopIndex)Out.push_back({V.X*.01,V.Y*.01});
            }
            if(LocalOnly){
                if(In.size()<2||Out.size()<2){Stop(TEXT("local geometry missing"));return;}
                const auto StopAt=In.back(),U=NRDriveRoute::unit(NRDriveRoute::sub(StopAt,In[In.size()-2]));
                const auto V=NRDriveRoute::unit(NRDriveRoute::sub(Out[1],StopAt));
                if(NRDriveRoute::norm(NRDriveRoute::sub(StopAt,In[In.size()-2]))<19.||
                   NRDriveRoute::norm(NRDriveRoute::sub(Out[1],StopAt))<19.){Stop(TEXT("no mapped 19 metre interval"));return;}
                In={NRDriveRoute::sub(StopAt,NRDriveRoute::mul(U,18.)),StopAt};
                Out={StopAt,NRDriveRoute::add(StopAt,NRDriveRoute::mul(V,18.))};
            }
            if(!VisitChainIn.init(In)||!VisitChainOut.init(Out)){Stop(TEXT("unsafe route polyline"));return;}
            UE_LOG(LogTemp,Display,TEXT("NightRelay visit chain mapped | %s | grade %d / %d | %.1f m approach then %.1f m exit"),
                *VisitChain.Id,int(VisitChain.Grades[0]),int(VisitChain.Grades.Last()),VisitChainIn.length.back(),VisitChainOut.length.back());
        }
        const auto StartXY=RampOnly?VisitChainOut.at(ExitAt):VisitChainIn.p[0];
        const auto AimXY=RampOnly?VisitChainOut.at(ExitAt+2.):VisitChainIn.p[1];
        FVector A(StartXY.x*100.,StartXY.y*100.,0.);
        FVector B(AimXY.x*100.,AimXY.y*100.,0.);
        const auto Edge=RampOnly?std::size_t(std::upper_bound(VisitChainOut.length.begin(),VisitChainOut.length.end(),ExitAt)-VisitChainOut.length.begin()-1):0;
        const int32 At=RampOnly?VisitChain.StopIndex+int32(Edge):0;
        if(!VisitChain.Grades.IsValidIndex(At)){Stop(TEXT("no route grade"));return;}
        const int8 Expected=LocalOnly?0:VisitChain.Grades[At];
        const FVector2D Dir=FVector2D(B-A).GetSafeNormal();
        double Height=GroundHeight(A.X,A.Y);
        APawn* Person=PC->GetPawn();
        if(FVector::DistSquared2D(Person->GetActorLocation(),A)>FMath::Square(100.))
            Person->SetActorLocation(FVector(A.X,A.Y,Height+200.),false,nullptr,ETeleportType::TeleportPhysics);
        if(!VisitChainSurface(A,Dir,Expected,Height)){
            if(!LocalOnly)return;
            Height=GroundHeight(A.X,A.Y);
        }
        const double Yaw=FMath::RadiansToDegrees(FMath::Atan2(Dir.Y,Dir.X));
        FTransform Start;Person->SetActorEnableCollision(false);
        const bool Supported=ANRPlayerRoadPawn::DrivingQASpawn(GetWorld(),FVector(A.X,A.Y,Height+78.),Yaw,Start);
        FActorSpawnParameters Params;Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::DontSpawnIfColliding;
        auto* Car=Supported?GetWorld()->SpawnActor<ANRPlayerRoadPawn>(ANRPlayerRoadPawn::StaticClass(),Start,Params):nullptr;
        FVector DeltaSelected=FVector::ZeroVector;
        if(!Car&&!LocalOnly&&!RampOnly&&Expected>=0){
            const FVector2D Across(-Dir.Y,Dir.X);
            const double MaxForward=FMath::Clamp(FVector::Dist2D(A,B)-295.,0.,1240.);
            const auto V=[](const FVector2D& P){return NRRoadAdmission::Vec{P.X,P.Y};};
            for(double Forward:{0.,230.,410.,610.,760.,910.,1060.,1210.}){
                if(Car||Forward>MaxForward)break;
                for(double Side:{0.,35.,-35.,70.,-70.,100.,-100.,125.,-125.,165.,-165.,205.,-205.}){
                    FVector P=A+FVector(Dir*Forward+Across*Side,0.);
                    FVector2D EdgeA,EdgeB;double Width=0.,Plane=Height;
                    if(!VisitChainSurface(P,Dir,Expected,Plane,&EdgeA,&EdgeB,&Width)||
                       FMath::Abs(Plane-Height)>75.||
                       !NRRoadAdmission::inCorridor(V(FVector2D(P)),V(Dir),V(EdgeA),V(EdgeB),Width)||
                       !NRRoadAdmission::inCorridor(V(FVector2D(P)+Dir*100.),V(Dir),V(EdgeA),V(EdgeB),Width))continue;
                    P.Z=Plane+78.;
                    if(!ANRPlayerRoadPawn::SupportedSpawn(GetWorld(),P,Yaw,Person,Expected,Start,true)||
                       !ANRPlayerRoadPawn::SupportedRunout(GetWorld(),Start,Person,Expected))continue;
                    Car=GetWorld()->SpawnActor<ANRPlayerRoadPawn>(ANRPlayerRoadPawn::StaticClass(),Start,Params);
                    if(Car){DeltaSelected=Start.GetLocation()-A;break;}
                }
            }
        }
        Person->SetActorEnableCollision(true);
        if(!Car)return;
        if(!DeltaSelected.IsNearlyZero())UE_LOG(LogTemp,Display,TEXT("NightRelay visit carriageway start | XY offset %.1f cm | supported four wheels, full hull and 1m swept runout | pitch %.2f roll %.2f"),DeltaSelected.Size2D(),Start.Rotator().Pitch,Start.Rotator().Roll);
        if(!PC->AdoptVisitQAVehicle(Car)){Car->Destroy();Stop(TEXT("seat not admitted"));return;}
        Car->bDrivingQA=true;VisitChainVehicle=Car;VisitChainPrevious=Car->GetActorLocation();
        auto Main=VisitChain.Path.Last();Main.Y=FMath::Clamp(Main.Y-.003,-180.,180.);
        if(!RampOnly&&!HUD->BeginVisitChainQA(VisitChain,Main)){Stop(TEXT("route UI not admitted"));return;}
        VisitChainStage=RampOnly?4:1;VisitChainEvent=Now;
        if(RampOnly){VisitChainProgress.edge=Edge;VisitChainProgress.progress=ExitAt;}
        UE_LOG(LogTemp,Display,TEXT("NightRelay visit chain admission | signed deck grade %d height %.2f m"),int(Expected),Height*.01);
        return;
    }
    auto* Car=VisitChainVehicle.Get();if(!Car){Stop(TEXT("vehicle missing"));return;}
    if(Now-VisitChainEvent>295.){Stop(TEXT("travel timeout"));return;}
    if(VisitChainStage==2||VisitChainStage==3){
        auto* Person=Cast<ANRCharacter>(PC->GetPawn());
        if(!Person){Stop(TEXT("person not possessed"));return;}
        const FVector Delta=Person->GetActorLocation()-VisitChainWalkOrigin;
        if(VisitChainStage==2){
            if(Delta.Size2D()>=185.){VisitChainStage=3;VisitChainNext=Now;}
            else Person->AddMovementInput(Car->GetActorForwardVector(),.42f);
        }else{
            if(Delta.Size2D()>39.)Person->AddMovementInput(-Delta.GetSafeNormal2D(),.42f);
            else if(Now-VisitChainNext>.3){
                PC->ToggleVisitQASeat();
                if(PC->GetPawn()==Car){
                    VisitChainStage=5;VisitChainNext=Now+3.;
                }
            }
        }
        return;
    }
    if(PC->GetPawn()!=Car){Stop(TEXT("car not possessed"));return;}
    if(VisitChainStage==5){
        if(HUD->VisitChainExitActive()){
            VisitChainStage=4;VisitChainProgress={};VisitChainPrevious=Car->GetActorLocation();VisitChainNext=Now;
            UE_LOG(LogTemp,Display,TEXT("NightRelay visit chain walk and return | walked at least 1.85m; same car and automatic exit guide"));
        }else if(Now>VisitChainNext)Stop(TEXT("automatic exit guidance absent"));
        return;
    }
    const FVector XY=Car->GetActorLocation();const double Move=FVector::Dist2D(XY,VisitChainPrevious);
    VisitChainPrevious=XY;
    if(Move>1750.){Stop(TEXT("unexpected relocation"));return;}
    VisitChainMeters+=Move*.01;
    if(Car->MissingSupport||Car->HeightStops||Car->SweepStops){Stop(TEXT("physical roadway block"));return;}
    const auto& Route=VisitChainStage==1?VisitChainIn:VisitChainOut;
    const double Speed=Car->GetVelocity().Size2D()*.01;
    const auto Command=Route.tick(VisitChainProgress,{XY.X*.01,XY.Y*.01},FMath::DegreesToRadians(Car->GetActorRotation().Yaw),Speed,LocalOnly?3.:(VisitChainStage==1?13.:11.));
    if(Now>=VisitChainNext){
        VisitChainNext=Now+2.;
        UE_LOG(LogTemp,Display,TEXT("NightRelay visit chain trace | phase %d | %.1f/%.1f m | %.2f m lateral | %.1f km/h"),
            VisitChainStage,Command.progress,Route.length.back(),Command.lateral,Speed*3.6);
    }
    if(Command.lateral>5.5){Stop(TEXT("left mapped carriageway"));return;}
    if(VisitChainStage==1&&HUD->VisitChainArrived()&&Speed<.20){
        Car->Park();PC->ToggleVisitQASeat();
        if(PC->GetPawn()==Car){Stop(TEXT("no walkable door clearance"));return;}
        VisitChainWalkOrigin=PC->GetPawn()->GetActorLocation();VisitChainStage=2;
        FScreenshotRequest::RequestScreenshot(FPaths::Combine(FPaths::ProjectSavedDir(),TEXT("NightRelay-Visit-Walk.png")),false,false,false);
        return;
    }
    if(RampOnly&&Command.progress>=ExitAt+74.){Stop(TEXT("local exit crossed old blockage"));return;}
    if(!RampOnly&&VisitChainStage==4&&HUD->VisitChainRestored()){Stop(TEXT("finish with original destination"));return;}
    if(VisitChainStage==4&&Command.finished&&Speed<.20){Stop(LocalOnly?TEXT("local park, walk, reboard, exit drive"):TEXT("end reached but wrong or unverified layer"));return;}
    Car->QATurn=Command.turn;Car->QAThrottle=Command.throttle;
}

