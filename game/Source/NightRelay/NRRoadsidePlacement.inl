// Called from TickMappedRoadFixtures. F faces the approaching traffic,
// cross(Up,F) points to the driver's left. All extents are centimetres.
auto FindStreetSite=[&](const FRoadFixtureRow& Item,const FVector& Anchor,FVector& Face,FVector& Base,
                        bool Transit,bool Entrance,bool Portal,bool Small,double& PostHand,FVector& Mate,bool CompactFlag=false,TOptional<FVector>* RailCap=nullptr){
    if(!StreetScenery.IsValid()||bEarthPreview||Item.Grade<0||(Item.Grade>0&&!Small))return false;
    const auto& Streets=*StreetScenery;
    const bool Signal=Item.Kind==NRRoadFixture::Kind::Signal;
    const bool RailGate=Item.Kind==NRRoadFixture::Kind::LevelCrossing;
    const bool BusStop=Item.StopLink.Linked&&Item.StopLink.Mode==TEXT("bus");
    const bool Aimed=(Signal||RailGate||BusStop||!Item.Plates.IsEmpty())&&!Face.IsNearlyZero();
    using E=FStreetScenery::EObstacle;
    const FVector2D P(Anchor);
    if(!Streets.Published||(P-Streets.SiteOrigin).Size()>NRStreets::Scope-2400.)return false;
    #include "NRRoadsidePost.inl"
    if(Item.Grade>0)return false;
    TSet<int32> Nearby;
    NRStreets::Cells(P,P,4200.,[&](FIntPoint K){
        if(const auto* Rows=Streets.SiteCells.Find(K))for(int32 N:*Rows)if(Streets.Sites.IsValidIndex(N))Nearby.Add(N);
    });
    struct FCandidate {int32 Key;double Score;FVector2D Mid,Axis;};
    TArray<FCandidate,TInlineAllocator<16>> Options;
    bool OnRoad=false;
    for(int32 I:Nearby){
        if(!Streets.Sites.IsValidIndex(I))continue;
        const auto& O=Streets.Sites[I];
        if(O.Kind!=E::Way)continue;
        const auto Axis=(O.B-O.A).GetSafeNormal();
        const auto Foot=FMath::Lerp(O.A,O.B,NRStreets::TAlong(P,O.A,O.B));
        const double Distance=(Foot-P).Size();
        OnRoad|=Distance<O.Radius+20.;
        if(Distance>O.Radius+(Entrance?1700.:Transit?1300.:Small?240.:120.))continue;
        const double Alignment=FMath::Abs(FVector2D::DotProduct(Axis,FVector2D(Face)));
        if((!Transit&&!Small&&Alignment<.88)||(Aimed&&Alignment<.83))continue;
        if((Signal||RailGate)&&Streets.Pavement.Faces.IsEmpty())continue;
        if(Aimed&&FMath::Abs(FVector2D::DotProduct(P-Foot,Axis))>230.)continue;
        Options.Add({I,Distance+(Transit?0.:450.*(1.-Alignment)),Foot,Axis});
    }
    if(Item.Use==TEXT("transit:metro")&&!OnRoad)return false;
    Options.Sort([](const FCandidate& A,const FCandidate& B){return A.Score==B.Score?A.Key<B.Key:A.Score<B.Score;});
    const bool Furniture=Item.Use.StartsWith(TEXT("street:"));
    const bool Shelter=Transit&&!CompactFlag&&Item.Shelter>1&&Item.Use==TEXT("transit:bus");
    const double HalfL=Entrance?289.:Furniture?76.:Shelter?(Item.Shelter==3?335.:255.):Transit?38.:Small?20.:32.;
    double HalfW=Entrance?124.:Furniture?66.:Shelter?105.:Transit?38.:Small?41.:32.;
    for(const auto& FacePlate:Item.Plates)HalfW=FMath::Max(HalfW,FacePlate.Width*.5+4.);
    for(int32 Index=0;Index<FMath::Min(Options.Num(),10);++Index){
        const auto& C=Options[Index];const auto& Lane=Streets.Sites[C.Key];
        FVector T(C.Axis,0.);
        if(FVector::DotProduct(T,Face)<0.)T=-T;
        const auto SideAxis=FVector::CrossProduct(Up,T);
        auto Clear=[&](FVector Q){
            double AsphaltZ=0.,Gap=0.;
            if(Streets.Pavement.SampleAt(FVector2D(Q),GroundHeight(C.Mid.X,C.Mid.Y),178.,Small?53.:Entrance?128.:Shelter?107.:42.,AsphaltZ,Gap))return false;
            for(const auto& Used:RoadsideReserved)if(FVector::DistSquared2D(Q,Used)<FMath::Square(HalfL+Used.Z+30.))return false;
            for(int32 I:Nearby){
                const auto& O=Streets.Sites[I];
                if(O.Kind==E::Building||O.Section==-2){
                    if(O.Section==-2&&(O.Kind==E::Traffic||O.Kind==E::Walk||O.Kind==E::Curb))continue;
                    // Parcel boundaries near existing station exits are often
                    // coincident with the station building's frontage.
                    if(O.Kind==E::Green)continue;
                    const FVector2D Margin(FMath::Abs(T.X)*HalfL+FMath::Abs(SideAxis.X)*HalfW,
                                           FMath::Abs(T.Y)*HalfL+FMath::Abs(SideAxis.Y)*HalfW);
                    if(FBox2D(O.A-Margin,O.B+Margin).IsInsideOrOn(FVector2D(Q)))return false;
                    continue;
                }
                if(O.Kind!=E::Way&&O.Kind!=E::Private&&O.Kind!=E::Water&&O.Kind!=E::Track)continue;
                // Segment against an oriented rectangle expanded by half of
                // the other carriageway. Covers both ends and crossing roads.
                const auto A=FVector(O.A,0.)-Q,B=FVector(O.B,0.)-Q;
                double Lo=0.,Hi=1.;
                auto Clip=[&](FVector Axis,double Extent){
                    const double U=FVector::DotProduct(A,Axis),V=FVector::DotProduct(B-A,Axis);
                    const double R=Extent+O.Radius+12.;
                    if(FMath::Abs(V)<.0001)return FMath::Abs(U)<=R;
                    double L=(-R-U)/V,H=(R-U)/V;
                    if(L>H)Swap(L,H);
                    Lo=FMath::Max(Lo,L);Hi=FMath::Min(Hi,H);return Lo<=Hi;
                };
                if(Clip(T,HalfL)&&Clip(SideAxis,HalfW))return false;
            }
            return true;
        };
        const double Signed=FVector::DotProduct(Anchor-FVector(C.Mid,0.),SideAxis);
        const bool FixedShoulder=RailGate||BusStop||(!Item.Plates.IsEmpty()&&FMath::Abs(Signed)<Lane.Radius*.7)||Item.bMappedControl||Item.Use==TEXT("limit-post")||(Signal&&Item.Use==TEXT("approach"));
        const double First=BusStop?Item.StopLink.Hand:FixedShoulder?(Item.bLeft?1.:-1.):(Transit||Small)?(Signed>=0.?1.:-1.):Item.bLeft?1.:-1.;
        if(Signal||RailGate){
            double H=0.,Dist=0.;
            if(!Streets.Pavement.Sample(C.Mid,24.,H,Dist))continue;
        }
        for(double Hand:{First,-First}){
            if(FixedShoulder&&Hand!=First)break;
            for(double Shift:{0.,-160.,160.,-360.,360.,-680.,680.,-1100.,1100.,-1660.,1660.}){
                if((Entrance||Small||Furniture)&&FMath::Abs(Shift)>680.)break;
                if(BusStop&&FMath::Abs(Shift)>360.)continue;
                if((RailGate||Signal)&&Shift<0.)continue;
                if(RailGate&&Shift>680.)continue;
                const double Offset=FMath::Max(Lane.Radius,double(Item.StreetWidth)*.5)+HalfW+38.;
                FVector Q=FVector(C.Mid,0.)+SideAxis*Hand*Offset+T*Shift;
                if(Signal&&Item.Use==TEXT("mapped-post")&&Shift==0.&&Hand==First&&Signed*Hand>=Offset)
                    Q=FVector(Anchor.X,Anchor.Y,0.);
                if(Entrance&&Shift==0.&&Hand==First&&Signed*Hand>=Offset)Q=FVector(Anchor.X,Anchor.Y,0.); 
                if(FVector::DistSquared2D(Q,Anchor)>FMath::Square(Entrance?1150.:2450.)||!Clear(Q))continue;
                double Slope=0.;FVector Hit;
                double WalkZ=0.,DeckZ=0.,DeckGap=0.;
                if(!Streets.Pavement.SampleAt(C.Mid,GroundHeight(C.Mid.X,C.Mid.Y),224.,60.,DeckZ,DeckGap))DeckZ=GroundHeight(C.Mid.X,C.Mid.Y);
                if(CorridorGraph.Driving.Occupied(FVector2D(Q),DeckZ,22.))continue;
                if(!CorridorGraph.WalkAt(FVector2D(Q),DeckZ,WalkZ))WalkZ=DeckZ;
                if(!Footing(Q,WalkZ,Item.Grade>0,Hit,Slope)&&(Item.Grade>0||!Ground(Q,Hit,Slope)))continue;
                if(FMath::Abs(Hit.Z-DeckZ)>183.)continue;
                if(!UpperDeckClear(Hit,RailGate?490.:Signal&&Item.bCantilever?649.:Transit?380.:Small?398.:850.))continue;
                if(Signal&&Item.bCantilever&&!UpperDeckClear(Hit-SideAxis*(Hand*232.),646.))continue;
                if(Entrance||Shelter||Furniture){
                    bool Fits=true;
                    for(double U:{-1.,1.})for(double V:{-1.,1.}){
                        FVector Corner;
                        if(!Ground(Q+T*(U*HalfL)+SideAxis*(V*HalfW),Corner,Slope)||FMath::Abs(Corner.Z-Hit.Z)>37.)Fits=false;
                    }
                    if(!Fits)continue;
                }
                // Reject central reservations on paired one-way roads.
                // A transit shelter belongs on a walking frontage.
                if(Transit||Signal||RailGate){
                    bool MedianSite=false;
                    for(int32 I:Nearby){
                        const auto& O=Streets.Sites[I];
                        if(I==C.Key||O.Kind!=E::Way||O.Radius<258.)continue;
                        const FVector2D A=FMath::Lerp(O.A,O.B,NRStreets::TAlong(FVector2D(Q),O.A,O.B));
                        const auto Delta=FVector(A,0.)-Q;
                        if(FMath::Abs(FVector2D::DotProduct((O.B-O.A).GetSafeNormal(),C.Axis))>.92&&
                           FVector::DotProduct(Delta,SideAxis)*Hand>0.&&Delta.Size2D()<O.Radius+410.){MedianSite=true;break;}
                    }
                    if(MedianSite)continue;
                }
                if(!Transit&&!Small){
                    // Mount the board on a cantilever towards the served lane.
                    const auto Opp=Hit-SideAxis*(Hand*(2.*(Lane.Radius+43.)));
                    if(!UpperDeckClear(Hit-SideAxis*(Hand*290.),845.))continue;
                    if(Portal){
                        FVector Other;
                        if(!Clear(Opp)||!Ground(Opp,Other,Slope)||FMath::Abs(Other.Z-Hit.Z)>65.||!UpperDeckClear(Other,845.))continue;
                        Mate=Other;RoadsideReserved.Add(FVector(Opp.X,Opp.Y,HalfL));
                    }
                }
                Base=Hit;PostHand=Hand;
                if(Signal||RailGate||Transit||Item.bMappedControl)Mate=FVector(C.Mid,Hit.Z)+T*Shift;
                if(!Small||Face.IsNearlyZero()||Aimed)Face=T;
                RoadsideReserved.Add(FVector(Q.X,Q.Y,HalfL));
                return true;
            }
        }
    }
    return false;
};
