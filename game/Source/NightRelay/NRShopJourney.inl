// Map view, navigation and the physical shop share the same entrance point.
// The parking manoeuvre is a separate leg and never replaces the saved pin.
bool ANRGameMode::AtSelectedShop(FVector2D Door)const{
    if(!Retail||!Retail->Room.IsValid())return false;
    FVector Point;
    if(!LocalPosition(Door,Point))return false;
    for(const auto& Pair:Retail->Shops){
        const auto& Shop=Pair.Value;
        if(!Shop.Home&&Shop.Actor==Retail->Room&&FVector::DistSquared2D(Shop.Entry,Point)<FMath::Square(245.))return true;
    }
    return false;
}
uint32 ANRGameMode::WalkPublication()const{
    if(!StreetScenery||!StreetScenery->Published)return 0;
    return HashCombineFast(PointerHash(StreetScenery.Get()),StreetScenery->Published)|0x80000000u;
}
float ANRGameMode::WalkCost(FVector2D P,FVector2D Goal,bool GoingToDoor)const{
    if(!StreetScenery)return 0.f;
    const auto& S=*StreetScenery;
    if((P-S.SiteOrigin).SizeSquared()>FMath::Square(NRStreets::Scope-160.))return 0.f;
    const auto* Nearby=S.SiteCells.Find(NRStreets::CellOf(P));
    if(!Nearby)return 1.82f;
    using K=FStreetScenery::EObstacle;
    bool Walk=false,Crossing=false,Road=false,Court=false,Restricted=false,Track=false;
    double RoadHalf=0.;
    const double ToGoal=(P-Goal).SizeSquared();
    const bool Threshold=GoingToDoor&&ToGoal<FMath::Square(104.);
    const auto InRing=[&](const auto& Site,double Radius){
        if(!FBox2D(Site.A,Site.B).ExpandBy(Radius).IsInsideOrOn(P))return false;
        if(!S.PublishedParcels.IsValidIndex(Site.Row))return true;
        const auto& Poly=S.PublishedParcels[Site.Row];
        bool Inside=false;
        for(int32 I=1;I<Poly.Num();++I){
            const auto& A=Poly[I-1];const auto& B=Poly[I];
            if(NRStreets::Distance(P,A,B)<=Radius)return true;
            if((A.Y>P.Y)!=(B.Y>P.Y)&&P.X<A.X+(B.X-A.X)*(P.Y-A.Y)/(B.Y-A.Y))Inside=!Inside;
        }
        return Inside;
    };
    for(const int32 Id:*Nearby){
        const auto& Site=S.Sites[Id];
        if(Site.Kind==K::Deck||Site.Kind==K::Curb||Site.Kind==K::Traffic)continue;
        if(Site.Kind==K::Building){
            if(!Threshold&&(Site.Section==-3?InRing(Site,33.):
                FBox2D(Site.A,Site.B).ExpandBy(33.).IsInsideOrOn(P)))return 0.f;
            continue;
        }
        if(Site.Section==-2){
            if(!InRing(Site,0.))continue;
            if(Site.Parking)Court=true;else Restricted=true;
            continue;
        }
        const double D=NRStreets::Distance(P,Site.A,Site.B);
        if(D>Site.Radius+44.)continue;
        switch(Site.Kind){
        case K::Water:case K::Private:case K::Green:return 0.f;
        case K::Tree:if(D<FMath::Clamp(Site.Radius*.2,46.,85.))return 0.f;break;
        case K::Fixture:if(D<48.)return 0.f;break;
        case K::Track:Track=true;break;
        case K::Walk:Walk=true;break;
        case K::Crossing:Crossing=true;break;
        case K::Way:
            if(D<Site.Radius+12.){
                if(Site.Express)return 0.f;
                Road=true;RoadHalf=FMath::Max(RoadHalf,Site.Radius);
            }else Walk=true;
            break;
        default:break;
        }
    }
    if(Track&&!Crossing)return 0.f;
    if(Restricted&&!Court&&!Walk&&!Crossing&&!Threshold)return 0.f;
    if(Crossing)return 1.02f;
    if(Road){
        if(RoadHalf>282.&&!Court)return 0.f;
        return Court?1.79f:3.8f;
    }
    return Walk?1.f:Court?1.18f:1.6f;
}

const ANRGameMode::FMappedParkingVisit* ANRHUD::ShopParking(const NRPlaces::FSpot& Store)const{
    const auto* Pawn=GetOwningPawn();
    const auto* GM=GetWorld()?GetWorld()->GetAuthGameMode<ANRGameMode>():nullptr;
    if(!GM||Store.Source!=NRPlaces::ESource::Door||!Cast<ANRPlayerRoadPawn>(Pawn))return nullptr;
    const auto Here=GM->GeographicPosition(Pawn->GetActorLocation());
    const ANRGameMode::FMappedParkingVisit* Best=nullptr;
    double Least=DBL_MAX;
    for(const auto& V:GM->MappedParkingVisits()){
        if(V.StopIndex<1||V.StopIndex+1>=V.Path.Num()||V.Path.Num()!=V.Grades.Num()||V.Grades[V.StopIndex]!=0)continue;
        const auto Stop=V.Path[V.StopIndex],Gate=V.Path[0];
        if(!NRPlaces::Valid(Stop)||!NRPlaces::Valid(Gate))continue;
        const double Gap=NRRouteRoad::Gap(Stop,Store.Geo);
        if(Gap>152.||Gap<3.)continue;
        FVector A,B;
        if(!GM->ParkingVisitGround(Stop,A)||!GM->ParkingVisitGround(Store.Geo,B)||FMath::Abs(A.Z-B.Z)>530.)continue;
        // Rank the walk first. Only consider recorded paths with a way
        // back to a road. A nearby parking name alone is never a driveway.
        const double Score=Gap+.057*NRRouteRoad::Gap(Store.Geo,Gate)+.018*NRRouteRoad::Gap(Here,Gate);
        if(!Best||Score<Least||(FMath::IsNearlyEqual(Score,Least)&&V.Id<Best->Id)){
            Best=&V;Least=Score;
        }
    }
    return Best;
}

void ANRHUD::BeginShopGuide(const NRPlaces::FSpot& Store,bool UseLot){
    using Leg=FNRShopJourney::ELeg;
    Arrival.Door=Store.Geo;
    Arrival.Store=Store.Name.IsEmpty()?FString(TEXT("店舗入口")):Store.Name;
    Arrival.ViaLot=false;Arrival.Change(Leg::Approach);
    if(Cast<ANRCharacter>(GetOwningPawn())){SetWalkLeg(Leg::Door);return;}
    if(auto* Vehicle=Cast<ANRPlayerRoadPawn>(GetOwningPawn()))ApproachVehicle=Vehicle;
    if(UseLot)if(const auto* Visit=ShopParking(Store)){
        Arrival.ViaLot=true;
        Waypoint=Visit->Path[Visit->StopIndex];
        UseParkingPath(*Visit);
        WaypointLabel=FString(TEXT("駐車場  /  "))+Arrival.Store;
    }
}
void ANRHUD::SetWalkLeg(FNRShopJourney::ELeg Next){
    ClearRouteJob();RoutePoints.Reset();DriveBook.Reset();
    ApproachCut=0;RouteNext=AwayFromRouteSince=RouteMeters=0.;bDriveToEntry=false;
    Arrival.Change(Next);
    Waypoint=Arrival.Door;WaypointLabel=Arrival.Store;
    if(Arrival.Returning()&&MappedParkedVehicle.IsValid()){
        if(const auto* GM=GetWorld()->GetAuthGameMode<ANRGameMode>()){
            Waypoint=GM->GeographicPosition(MappedParkedVehicle->GetActorLocation());
            WaypointLabel=TEXT("駐車した車");
        }
    }
}
bool ANRHUD::MapFootChoice()const{
    return Arrival.Pedestrian()&&!bParkingExit&&
        MappedParkedVehicle.IsValid()&&Cast<ANRCharacter>(GetOwningPawn());
}
bool ANRHUD::ToggleWalkGoal(){
    if(!MapFootChoice())return false;
    SetWalkLeg(Arrival.Returning()?FNRShopJourney::ELeg::Door:FNRShopJourney::ELeg::Return);
    return true;
}

void ANRHUD::FinishJourneyLeg(){
    const bool Resume=bDetour,Store=Resume&&bOriginalStore;
    const auto Main=OriginalWaypoint;
    FString Label=OriginalWaypointLabel;
    CancelRoute();
    bOriginalStore=bDetour=false;
    bHasWaypoint=Resume;
    OriginalWaypoint=FVector2D::ZeroVector;OriginalWaypointLabel.Reset();
    Waypoint=Resume?Main:FVector2D::ZeroVector;
    WaypointLabel=Resume?Label:FString();
    if(Store)BeginShopGuide({Main,Label,{},{},NRPlaces::ESource::Door,0.},true);
}

bool ANRHUD::GuideShopWalk(ANRGameMode* GM,APawn* Pawn){
    using Leg=FNRShopJourney::ELeg;
    if(!Arrival.HasStore()||!GM||!Pawn||bParkingExit||Arrival.Leg==Leg::Depart)return false;
    const auto Here=GM->GeographicPosition(Pawn->GetActorLocation());
    if(Cast<ANRPlayerRoadPawn>(Pawn)){
        if(Arrival.Leg==Leg::Approach){
            ApproachVehicle=Pawn;
            return false;
        }
        if(Arrival.Returning()&&Pawn==MappedParkedVehicle.Get()){
            if(Arrival.ViaLot&&BeginParkingExit())return true;
            FinishJourneyLeg();
            return true;
        }
        // The player switched cars without finishing this leg. Discard the
        // old manoeuvre rather than transmitting its exit to another car.
        ActiveParkingVisit={};bParkingArrived=bParkingFootOrigin=bParkingWalkConfirmed=false;
        MappedParkedVehicle.Reset();ApproachVehicle=Pawn;
        Waypoint=Arrival.Door;WaypointLabel=Arrival.Store;
        ClearRouteJob();RoutePoints.Reset();DriveBook.Reset();ApproachCut=0;AwayFromRouteSince=0.;RouteNext=0.;
        BeginShopGuide({Arrival.Door,Arrival.Store,{},{},NRPlaces::ESource::Door,0.},true);
        return false;
    }
    if(!Cast<ANRCharacter>(Pawn))return true;
    if(Arrival.Leg==Leg::Approach){
        // Disembarking from an ordinary manually selected spot is valid too.
        // Do not adopt the lot's exit unless the actual stopping point matched.
        if(!bParkingArrived){
            Arrival.ViaLot=false;ActiveParkingVisit={};
            if(ApproachVehicle.IsValid()&&FVector::DistSquared2D(Pawn->GetActorLocation(),
               ApproachVehicle->GetActorLocation())<FMath::Square(950.))MappedParkedVehicle=ApproachVehicle;
        }
        SetWalkLeg(Leg::Door);
    }
    if(Arrival.Leg==Leg::Door&&GM->AtSelectedShop(Arrival.Door)){
        SetWalkLeg(Leg::Inside);
        return true;
    }
    if(Arrival.Leg==Leg::Inside){
        if(GM->AtSelectedShop(Arrival.Door)||GM->InShop())return true;
        if(MappedParkedVehicle.IsValid())SetWalkLeg(Leg::Return);
        else{
            FinishJourneyLeg();
            return true;
        }
    }
    if(Arrival.Returning()){
        if(!MappedParkedVehicle.IsValid()){
            SetWalkLeg(Leg::Door);
            bParkingArrived=Arrival.ViaLot=false;ActiveParkingVisit={};
        }else Waypoint=GM->GeographicPosition(MappedParkedVehicle->GetActorLocation());
    }
    const auto Range=NRRouteRoad::Gap(Here,Waypoint);
    const double Now=FPlatformTime::Seconds();
    if(Range<2.25||Range>219.){
        Arrival.Walk.Clear();RoutePoints.Reset();Arrival.Edge=1;Arrival.Drawn=0;return true;
    }
    const auto Version=GM->WalkPublication();
    auto& Search=Arrival.Walk;
    if(!Version){
        Search.Clear();RoutePoints.Reset();Arrival.Drawn=0;return true;
    }
    if(Now>=Arrival.LastProbe){
        Arrival.LastProbe=Now+.16;
        if(RoutePoints.Num()>1){
            const auto Closest=NRRouteRoad::Near(RoutePoints,RoutePoints.Num(),Here);
            Arrival.Edge=FMath::Max(1,Closest.Edge);
            if(Closest.GapMetres>3.8||NRRouteRoad::Gap(Waypoint,RoutePoints.Last())>1.8){
                RoutePoints.Reset();Arrival.Edge=1;Arrival.Drawn=0;
            }else if(Arrival.Drawn==Version)return true;
        }
    }else if(!Search.Live())return true;
    if(Search.Live()&&(Search.Revision!=Version||
        (Search.Start-FVector2D(Pawn->GetActorLocation())).SizeSquared()>FMath::Square(500.)||Now-Search.Since>2.65)){
        Search.Clear();Arrival.Retry=Now+.095;
    }
    if(!Search.Live()){
        if(Now<Arrival.Retry)return true;
        FVector Dest;
        if(!GM->LocalPosition(Waypoint,Dest)||!Search.Begin(FVector2D(Pawn->GetActorLocation()),FVector2D(Dest),Version,Now)){
            Arrival.Retry=Now+.8;return true;
        }
    }
    TArray<FVector2D> Path;
    const auto Progress=Search.Advance([&](FVector2D P){return GM->WalkCost(P,Search.Goal,!Arrival.Returning());},Path);
    if(Progress==FNRFootSearch::EProgress::Searching)return true;
    if(Progress==FNRFootSearch::EProgress::Ready){
        TArray<FVector2D> Walk;
        Walk.Reserve(Path.Num());
        for(const auto& Point:Path){
            const auto LL=GM->GeographicPosition(FVector(Point,0.));
            if(!NRPlaces::Valid(LL)){Walk.Reset();break;}
            Walk.Add(LL);
        }
        RoutePoints=MoveTemp(Walk);
        Arrival.Drawn=Version;Arrival.Edge=1;Arrival.Retry=Now+1.;
    }else{
        RoutePoints.Reset();Arrival.Edge=1;Arrival.Drawn=0;Arrival.Retry=Now+2.4;
    }
    Search.Clear();
    return true;
}
