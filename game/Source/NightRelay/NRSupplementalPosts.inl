// The normal road-page queue owns all sign rendering, including inferred
// warning faces. Snapshot the latter so a street rebuild cannot invalidate a
// queued index. Map records still have the first choice of mounting point.
RoadWarningRows.Reset();
if(StreetScenery.IsValid()){
    RoadWarningRevision=StreetScenery->NoticeRevision;
    struct FExisting {FVector2D XY,Face;int32 Group=0;};
    auto Meaning=[](const FString& Plate){
        if(Plate.StartsWith(TEXT("407")))return 407;
        if(Plate.StartsWith(TEXT("201")))return 201;
        if(Plate.StartsWith(TEXT("208-2")))return 208;
        if(Plate.StartsWith(TEXT("212")))return 212;
        if(Plate.StartsWith(TEXT("202"))||Plate.StartsWith(TEXT("203"))||
            Plate.StartsWith(TEXT("204"))||Plate.StartsWith(TEXT("205"))||Plate.StartsWith(TEXT("206")))return 202;
        return 0;
    };
    TArray<FExisting> Existing;
    for(const auto& R:RoadFixtureRows){
        if(R.Kind!=Fixture::Sign||R.Shape.IsEmpty()||R.Use.StartsWith(TEXT("paint:")))continue;
        FVector P;
        if(!LocalPosition(R.Shape[0],P)||FVector::DistSquared2D(P,Focus)>FMath::Square(NRStreets::Scope))continue;
        FVector2D Face=FVector2D::ZeroVector;
        if(NRRoadFixture::GoodBearing(R.Bearing)){
            const auto V=NRRoadFixture::Facing(R.Bearing);
            Face=FVector2D(V.x,V.y);
        }
        const int32 Group=R.Plates.IsEmpty()?0:Meaning(R.Plates[0].Key);
        Existing.Add({FVector2D(P),Face,Group});
    }
    for(const auto& N:StreetScenery->CommittedNotices){
        if(RoadWarningRows.Num()>=100||(N.P-FVector2D(Focus)).SizeSquared()>FMath::Square(NRStreets::Range))continue;
        const int32 Family=N.Face==407?407:N.Face==2082?208:N.Face==212?212:
            N.Face>=2020&&N.Face<=2069?202:201;
        if(Existing.ContainsByPredicate([&](const FExisting& E){
            if(!E.Face.IsNearlyZero()&&(E.Face|N.Facing)<.53)return false;
            const double GapCm=Family==E.Group?(Family==407?1690.:3230.):294.;
            return (N.P-E.XY).SizeSquared()<FMath::Square(GapCm);
        }))continue;
        FRoadFixtureRow Extra;
        Extra.Id=FString::Printf(TEXT("local-warning/%d/%d/%d/%d"),N.Face,FMath::RoundToInt(N.P.X/10.),
            FMath::RoundToInt(N.P.Y/10.),N.Facing.X>0.?1:-1);
        Extra.Kind=Fixture::Sign;Extra.RegionCode=TEXT("JP");Extra.Country=1;Extra.bLeft=true;
        Extra.Use=TEXT("road-warning");Extra.StreetWidth=float(N.Width);
        const auto LL0=GeographicPosition(FVector(N.P,N.Z));
        const auto LL1=GeographicPosition(FVector(N.P+N.Facing*410.,N.Z));
        const double Heading=FMath::RadiansToDegrees(FMath::Atan2((LL1.Y-LL0.Y)*FMath::Cos(FMath::DegreesToRadians(LL0.X)),LL1.X-LL0.X));
        Extra.Bearing=FMath::Fmod(Heading+360.,360.);
        if(!NRRoadFixture::GoodBearing(Extra.Bearing))continue;
        Extra.Shape.Add(LL0);
        FPostedPlate Face;Face.Sheet=0;Face.Outline=2;Face.Width=Face.Height=75.;
        int32 Column=1;double Top=556.,Bottom=750.;
        switch(N.Face){
            case 407:Column=3;Top=2343.;Bottom=2561.;Face.Width=69.;Face.Height=77.5;
                Face.Outline=4;Face.Key=TEXT("407-A");break;
            case 2082:Column=10;Top=800.;Bottom=994.;Face.Key=TEXT("208-2");break;
            case 2011:Column=1;Face.Key=TEXT("201-A");break;
            case 2015:Face.bMirror=true;Column=2;Face.Key=TEXT("201-B.L");break;
            case 2012:Column=2;Face.Key=TEXT("201-B.R");break;
            case 2013:Column=3;Face.Key=TEXT("201-C");break;
            case 2014:Column=4;Face.Key=TEXT("201-D");break;
            case 2021:Column=8;Face.Key=TEXT("202.L");break;
            case 2022:Column=6;Face.Key=TEXT("202.R");break;
            case 2031:Column=9;Face.Key=TEXT("203.L");break;
            case 2032:Column=7;Face.Key=TEXT("203.R");break;
            case 212:Column=5;Top=800.;Bottom=994.;Face.Key=TEXT("212");break;
            default:continue;
        }
        // Same design-space cells as jp-sign-sheets.mjs, including mirrored
        // tee branches. Never substitute a sample name, exit or speed.
        const double X=220.5+Column*253.58;
        Face.UV=FVector4((X-97.)/3488.,Top/2906.,(X+97.)/3488.,Bottom/2906.);
        Extra.Plates.Add(MoveTemp(Face));
        Existing.Add({N.P,N.Facing,Family});
        const int32 Id=RoadWarningRows.Add(MoveTemp(Extra));
        RoadFixturePending.Add(-1-Id);
    }
}
