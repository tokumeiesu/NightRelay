// The road route and the recorded access aisle have different lifetimes.
// Keep the old path on screen while the worker finds a new connection.
namespace NRRouteRoad {
inline double Gap(FVector2D A,FVector2D B){
    return NRWorldContext::DistanceMeters(A.X,A.Y,B.X,B.Y);
}
inline double Bearing(FVector2D A,FVector2D B){
    const double L=FMath::UnwindDegrees(B.Y-A.Y)*FMath::Cos(FMath::DegreesToRadians(A.X));
    return FMath::RadiansToDegrees(FMath::Atan2(L,B.X-A.X));
}
struct FNearest{
    int32 Edge=0;
    double GapMetres=TNumericLimits<double>::Max(),Walked=0.;
};
inline FNearest Near(const TArray<FVector2D>& Path,int32 Count,FVector2D Here){
    FNearest Best;
    const double K=111195.*FMath::Cos(FMath::DegreesToRadians(Here.X));
    const auto Local=[&](FVector2D P){return FVector2D((P.X-Here.X)*111195.,FMath::UnwindDegrees(P.Y-Here.Y)*K);};
    if(Count<2||Count>Path.Num())return Best;
    FVector2D A=Local(Path[0]);double Arc=0.;
    for(int32 I=1;I<Count;++I){
        const FVector2D B=Local(Path[I]),V=B-A;
        const double Sq=V.SizeSquared();
        if(Sq>.0001){
            const double T=FMath::Clamp(-FVector2D::DotProduct(A,V)/Sq,0.,1.),D=(A+V*T).Size();
            if(D<Best.GapMetres){Best.GapMetres=D;Best.Edge=I;Best.Walked=Arc+T*FMath::Sqrt(Sq);}
            Arc+=FMath::Sqrt(Sq);
        }
        A=B;
    }
    return Best;
}
inline int32 SupportLayer(APawn* Pawn){
    if(!Cast<ANRPlayerRoadPawn>(Pawn)||!Pawn->GetWorld())return INDEX_NONE;
    const auto P=Pawn->GetActorLocation();
    FCollisionQueryParams Q(SCENE_QUERY_STAT(NRRouteFloor),true,Pawn);FHitResult H;
    if(!Pawn->GetWorld()->LineTraceSingleByChannel(H,P+FVector(0,0,25.),P-FVector(0,0,205.),ECC_Visibility,Q)||
       !H.GetComponent()||H.ImpactNormal.Z<.72)return INDEX_NONE;
    return H.GetComponent()->ComponentHasTag(TEXT("NRRoadDeck"))?1:0;
}
inline bool Fetch(const FString& File,FVector2D Start,FVector2D Target,TArray<FVector2D>& Path,double& Metres,FNRDriveBook& Notes){
    const int64 Size=IFileManager::Get().FileSize(*File);
    FString Text;TSharedPtr<FJsonObject> Doc;
    const TSharedPtr<FJsonObject>* Route=nullptr;
    const TArray<TSharedPtr<FJsonValue>>* Values=nullptr;
    if(Size<2||Size>1024*1024||!FFileHelper::LoadFileToString(Text,*File)||
       !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),Doc)||!Doc||
       !Doc->TryGetObjectField(TEXT("route"),Route)||!Route||!Route->IsValid()||
       !(*Route)->TryGetArrayField(TEXT("points"),Values)||!Values||Values->Num()<2||Values->Num()>10000||
       !(*Route)->TryGetNumberField(TEXT("meters"),Metres)||!FMath::IsFinite(Metres)||Metres<=0.)return false;
    Path.Reserve(Values->Num());
    for(const auto& Value:*Values){
        const TArray<TSharedPtr<FJsonValue>>* Pair=nullptr;
        FVector2D P;
        if(!Value||!Value->TryGetArray(Pair)||!Pair||Pair->Num()!=2||!(*Pair)[0]||!(*Pair)[1]||
            !(*Pair)[0]->TryGetNumber(P.Y)||!(*Pair)[1]->TryGetNumber(P.X)||!NRPlaces::Valid(P))return false;
        Path.Add(P);
    }
    if(Gap(Start,Path[0])>=66.||Gap(Target,Path.Last())>=66.)return false;
    Notes.Read(**Route,Path,Metres);
    return true;
}
}
#include "NRShopJourney.inl"
void ANRHUD::ClearRouteJob(){
    if(RouteProc.IsValid()){
        if(FPlatformProcess::IsProcRunning(RouteProc))FPlatformProcess::TerminateProc(RouteProc,true);
        FPlatformProcess::CloseProc(RouteProc);RouteProc=FProcHandle();
    }
    if(!RouteFile.IsEmpty())IFileManager::Get().Delete(*RouteFile);
    RouteFile.Empty();
}
void ANRHUD::CancelRoute(){
    ActiveParkingVisit={};MappedParkedVehicle.Reset();ApproachVehicle.Reset();Arrival.Reset();
    bParkingArrived=bParkingExit=bParkingPinOnly=bParkingFootOrigin=bParkingWalkConfirmed=false;
    bDriveToEntry=bLastLegReady=false;
    DriveBook.Reset();ApproachCut=0;LastRouteProbe=AwayFromRouteSince=0.;
    if(GetWorld())if(auto* GM=GetWorld()->GetAuthGameMode<ANRGameMode>())GM->RoadActions().CancelRace();
    ClearRouteJob();RoutePoints.Reset();RouteMeters=0.;RouteNext=0.;Race.Cancel();RacePawn.Reset();
}
void ANRHUD::UseParkingPath(const ANRGameMode::FMappedParkingVisit& Selected){
    if(Selected.StopIndex<1||!Selected.Path.IsValidIndex(Selected.StopIndex))return;
    DriveBook.Reset();ApproachCut=0;ActiveParkingVisit=Selected;
    if(!Selected.Name.IsEmpty())WaypointLabel=Selected.Name;
    RoutePoints.Reset();
    for(int32 I=0;I<=Selected.StopIndex;++I)RoutePoints.Add(Selected.Path[I]);
    if(auto* GM=GetWorld()->GetAuthGameMode<ANRGameMode>())if(auto* Player=GetOwningPawn()){
        const auto Geo=GM->GeographicPosition(Player->GetActorLocation());
        const auto P=NRRouteRoad::Near(RoutePoints,RoutePoints.Num(),Geo);
        bDriveToEntry=P.GapMetres>14.&&NRRouteRoad::Gap(Geo,RoutePoints[0])>18.;
        if(bDriveToEntry)RoutePoints.Reset();
    }
}
void ANRHUD::PollRoute(ANRGameMode* GM,APawn* Pawn){
    if(!GM||!Pawn||!bHasWaypoint||Race.running||Race.finished)return;
    if(!ActiveParkingVisit.Path.IsEmpty())TickParkingVisit(GM,Pawn);
    if(!bHasWaypoint||GuideShopWalk(GM,Pawn))return;
    if(!ActiveParkingVisit.Path.IsEmpty()){
        if(!bDriveToEntry||ActiveParkingVisit.Path.IsEmpty()||bParkingExit||bParkingArrived)return;
        const auto Gate=ActiveParkingVisit.Path[0];
        const auto Geo=GM->GeographicPosition(Pawn->GetActorLocation());
        if(NRRouteRoad::Gap(Geo,Gate)<13.||
           NRRouteRoad::Near(ActiveParkingVisit.Path,ActiveParkingVisit.StopIndex+1,Geo).GapMetres<5.){
            bDriveToEntry=false;AwayFromRouteSince=0.;ClearRouteJob();RoutePoints.Reset();DriveBook.Reset();ApproachCut=0;
            for(int32 I=0;I<=ActiveParkingVisit.StopIndex;++I)RoutePoints.Add(ActiveParkingVisit.Path[I]);
            return;
        }
        UpdateRoadGuidance(GM,Pawn,Gate);
    }else UpdateRoadGuidance(GM,Pawn,Waypoint);
}

void ANRHUD::UpdateRoadGuidance(ANRGameMode* GM,APawn* Pawn,const FVector2D& End){
    const double Now=FPlatformTime::Seconds();
    if(Now<LastRouteProbe)return;
    LastRouteProbe=Now+.17;
    const auto Geo=GM->GeographicPosition(Pawn->GetActorLocation());
    if(!NRPlaces::Valid(Geo)||!NRPlaces::Valid(End))return;
    const double Yaw=Cast<ANRPlayerRoadPawn>(Pawn)&&Pawn->GetVelocity().SizeSquared2D()>FMath::Square(210.)?
        FMath::UnwindDegrees(GM->GeographicHeading(Pawn->GetVelocity().Rotation().Yaw)):999.;
    const int32 Layer=NRRouteRoad::SupportLayer(Pawn);
    if(RouteProc.IsValid()&&(!FPlatformProcess::IsProcRunning(RouteProc)||Now-RouteStarted>25.)){
        TArray<FVector2D> Fresh;double Metres=0.;FNRDriveBook Notes;
        const bool Ready=!FPlatformProcess::IsProcRunning(RouteProc)&&NRRouteRoad::Fetch(RouteFile,RouteOrigin,End,Fresh,Metres,Notes);
        ClearRouteJob();
        if(Ready&&(NRRouteRoad::Gap(Geo,RouteOrigin)<24.||NRRouteRoad::Near(Fresh,Fresh.Num(),Geo).GapMetres<30.)){
            RoutePoints=MoveTemp(Fresh);DriveBook=MoveTemp(Notes);RouteMeters=Metres;ApproachCut=RoutePoints.Num();
            AwayFromRouteSince=0.;RouteNext=Now+2.;
            // Keep distinct networks visually separate unless the final
            // projected road point falls on the recorded entrance.
            if(bDriveToEntry&&!ActiveParkingVisit.Path.IsEmpty()&&NRRouteRoad::Gap(RoutePoints.Last(),End)<4.&&
               RoutePoints.Num()+ActiveParkingVisit.StopIndex+1<10000){
                for(int32 I=0;I<=ActiveParkingVisit.StopIndex;++I)RoutePoints.Add(ActiveParkingVisit.Path[I]);
            }
        }else RouteNext=Now+5.;
    }
    const double EndDistance=NRRouteRoad::Gap(Geo,End);
    if(bLastLegReady&&EndDistance<85.)return;
    bLastLegReady=false;
    if(ApproachCut>=2&&ApproachCut<=RoutePoints.Num()){
        NRRouteRoad::FNearest Match;
        if(DriveBook.HasPath(ApproachCut)){
            DriveBook.Locate(RoutePoints,Geo,Layer,Yaw);
            Match.Edge=DriveBook.Edge;Match.GapMetres=DriveBook.Gap;Match.Walked=DriveBook.Travelled;
        }else Match=NRRouteRoad::Near(RoutePoints,ApproachCut,Geo);
        const auto Last=RoutePoints[ApproachCut-1];
        if(EndDistance<70.&&NRRouteRoad::Gap(Geo,Last)<10.&&NRRouteRoad::Gap(Last,End)>10.){
            RoutePoints.Reset();RouteMeters=0.;ApproachCut=0;DriveBook.Reset();ClearRouteJob();bLastLegReady=true;return;
        }
        const bool RoadCar=Cast<ANRPlayerRoadPawn>(Pawn)!=nullptr;
        const bool Leaving=Match.GapMetres>(RoadCar?23.:34.)||
            (RoadCar&&Pawn->GetVelocity().SizeSquared2D()>FMath::Square(380.)&&Match.Edge>0&&
             FMath::Abs(FMath::UnwindDegrees(NRRouteRoad::Bearing(RoutePoints[Match.Edge-1],RoutePoints[Match.Edge])-
             GM->GeographicHeading(Pawn->GetVelocity().Rotation().Yaw)))>126.);
        if(!Leaving){AwayFromRouteSince=0.;return;}
        if(AwayFromRouteSince<=0.)AwayFromRouteSince=Now;
        if(Now-AwayFromRouteSince<1.6)return;
    }
    if(RouteProc.IsValid()||Now<RouteNext||GM->IsMapBusy()||EndDistance<10.)return;
    RouteNext=Now+8.;
#if PLATFORM_DESKTOP
    const FString Node=FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_NODE"));
    const FString Script=FPaths::Combine(FPaths::GetPath(FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_MAP_WORKER"))),TEXT("navigation.mjs"));
    if(!FPaths::FileExists(Node)||!FPaths::FileExists(Script))return;
    const FString Id=FGuid::NewGuid().ToString(EGuidFormats::Digits);
    RouteFile=FPaths::Combine(WorldDir(),TEXT("runtime"),Id+TEXT(".route.json"));
    const double Approach=bDriveToEntry&&ActiveParkingVisit.Path.Num()>1&&NRRouteRoad::Gap(End,ActiveParkingVisit.Path[1])>2.?
        NRRouteRoad::Bearing(End,ActiveParkingVisit.Path[1]):999.;
    const FString Args=FString::Printf(TEXT("\"%s\" %.8f %.8f %.8f %.8f %s %.2f %.2f %d %d"),*Script,Geo.X,Geo.Y,End.X,End.Y,*Id,Yaw,Approach,Layer,bDriveToEntry?0:-1);
    RouteProc=FPlatformProcess::CreateProc(*Node,*Args,false,true,true,nullptr,0,nullptr,nullptr);
    RouteOrigin=Geo;RouteStarted=Now;
#endif
}

