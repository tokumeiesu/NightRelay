// Dispatch in the same publication transaction as the local pavement index.
// Explicit no-marking nodes and already installed road paint win before
// crossing hints. Finally fill justified omissions from the lane graph.
if(S.Phase==35){
    if(bPaintPagePending&&Now-PaintBuiltAt<.72&&Now-S.LayoutStarted<1.10)return;
    auto& Layout=S.Flow;
    if(!StreetNation.IsEmpty())Layout.JP=StreetNation==TEXT("JP");
    else if(!Layout.JP&&StreetTrafficSide.IsEmpty()){
        const auto Geo=GeographicPosition(Focus);
        Layout.JP=NRReality::Select(Geo.X,Geo.Y)==NRReality::Source::Plateau;
    }
    if(!StreetTrafficSide.IsEmpty())Layout.Left=StreetTrafficSide==TEXT("left");
    else if(Layout.JP)Layout.Left=true;
    for(const auto& Ref:PaintReferences){
        if(NRStreetFlow::Gap(S.Origin,Ref.A,Ref.B)>Scope)continue;
        switch(Ref.Mode){
        case 1:{
            const double Half=Ref.Width>0.?Ref.Width*.5:170.;
            Layout.Claim({Ref.A,Ref.B,Half,NRStreetFlow::EUse::Cross});
            for(const auto& End:{Ref.A,Ref.B}){
                double H=0.,Miss=0.;
                if(S.PendingPavement.Sample(End,64.,H,Miss))S.KerbOpenings.Add(FVector(End,H));
            }
            break;
        }
        case 2:Layout.Claim({Ref.A,Ref.B,160.,NRStreetFlow::EUse::NoCross});break;
        case 3:Layout.Claim({Ref.A,Ref.B,22.,NRStreetFlow::EUse::Stop});break;
        case 4:Layout.Claim({Ref.A,Ref.B,54.,NRStreetFlow::EUse::Other});break;
        case 5:case 6:Layout.Sites.Add({Ref.A,Ref.B,Ref.Width,Ref.Mode==6,Ref.Deck});break;
        default:break;
        }
    }
    // Prefer an actual crossing path to an isolated node at the same place.
    Layout.Sites.Sort([&](const NRStreetFlow::FSite& A,const NRStreetFlow::FSite& B){
        const bool PointA=(A.B-A.A).SizeSquared()<16.,PointB=(B.B-B.A).SizeSquared()<16.;
        if(PointA!=PointB)return !PointA;
        return (A.A-S.Origin).SizeSquared()<(B.A-S.Origin).SizeSquared();
    });
    const auto OriginCell=NRDriveSpace::FNetwork::Cell(S.Origin);
    for(int32 X=-14;X<=14;++X)for(int32 Y=-14;Y<=14;++Y)
        if(const auto* List=CorridorGraph.IntersectionCells.Find(OriginCell+FIntPoint(X,Y)))
            for(int32 Id:*List)if(CorridorGraph.Intersections.IsValidIndex(Id)&&
                (CorridorGraph.Intersections[Id].Point-S.Origin).SizeSquared()<FMath::Square(Range-1250.))
                Layout.Junctions.Add(Id);
    Layout.Junctions.Sort([&](int32 A,int32 B){
        return (CorridorGraph.Intersections[A].Point-S.Origin).SizeSquared()<
               (CorridorGraph.Intersections[B].Point-S.Origin).SizeSquared();
    });
    if(Layout.JP){
        const auto& Roads=CorridorGraph.Driving;
        // Exactly one cell owns each candidate even when the road width
        // spans multiple buckets. Work nearest the driver first.
        for(int32 X=-14;X<=14;++X)for(int32 Y=-14;Y<=14;++Y){
            const auto Key=OriginCell+FIntPoint(X,Y);
            if(const auto* Ids=Roads.Bins.Find(Key))for(int32 Id:*Ids){
                const auto& R=Roads.Strips[Id];
                if(R.Chain==INDEX_NONE||NRDriveSpace::FNetwork::Cell(R.B)!=Key||
                   R.Has(NRDriveSpace::Minor|NRDriveSpace::OneWay|NRDriveSpace::Junction))continue;
                if((R.B-S.Origin).SizeSquared()<FMath::Square(Range+1200.))Layout.WarningSites.Add(Id);
            }
        }
        Layout.WarningSites.Sort([&](int32 A,int32 B){
            return (Roads.Strips[A].B-S.Origin).SizeSquared()<(Roads.Strips[B].B-S.Origin).SizeSquared();
        });
    }
    S.Phase=36;S.Cursor=S.Piece=0;
}
if(S.Phase==36||S.Phase==37){
    NRStreetFlow::FGuide Planner{CorridorGraph.Driving,S.PendingPavement,S.Flow,S.KerbOpenings,CityAsphaltMaterial!=nullptr,&CorridorGraph};
    if(S.Phase==36){
        while(S.Cursor<S.Flow.Sites.Num()&&S.Flow.Paint.V.Num()<90400){
            if(FPlatformTime::Seconds()>Limit)return;
            Planner.Site(S.Flow.Sites[S.Cursor++]);
        }
        while(S.Piece<S.Flow.Directives.Num()&&S.Flow.Paint.V.Num()<90500){
            if(FPlatformTime::Seconds()>Limit)return;
            Planner.Directed(S.Flow.Directives[S.Piece++]);
        }
        S.Phase=37;S.Cursor=S.Piece=0;
    }
    while(S.Cursor<S.Flow.Junctions.Num()&&S.Flow.Paint.V.Num()<91500){
        if(FPlatformTime::Seconds()>Limit)return;
        const int32 Id=S.Flow.Junctions[S.Cursor++];
        if(CorridorGraph.Intersections.IsValidIndex(Id))Planner.Junction(CorridorGraph.Intersections[Id]);
    }
    while(S.Piece<S.Flow.WarningSites.Num()&&S.Flow.Notices.Num()<132){
        if(FPlatformTime::Seconds()>Limit)return;
        Planner.RoadWarning(S.Flow.WarningSites[S.Piece++]);
    }
    S.Phase=39;S.Piece=0;
}
if(S.Phase==39){
    #include "NRWalkLandings.inl"
    // The fixture pass reads the complete previous publication until
    // obstacles, pavement, opening clearances and signs agree on this one.
    S.PendingPavement.Finishes.Empty();
    S.Pavement=MoveTemp(S.PendingPavement);
    S.Sites=S.Shapes;S.SiteCells=S.Spatial;S.PublishedParcels=S.Parcels;S.SiteOrigin=S.Origin;
    S.CommittedNotices=MoveTemp(S.Flow.Notices);
    S.CommittedOpenings=S.KerbOpenings;
    S.CommittedPads=MoveTemp(S.WarningPads);
    ++S.Published;++S.NoticeRevision;
    PublishEmbeddedStreetRail(true);
    S.Phase=38;S.Cursor=S.Piece=0;
}
