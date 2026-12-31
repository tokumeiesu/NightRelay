// Small posts are placed on the resolved outer shoulder. Their footprint at
// walking height is the pole and foundation, not the width of the sign at
// 2.5 m. Use the same deck / sidewalk datum as the road that is being served.
if(Small&&!CorridorGraph.Driving.Strips.IsEmpty()){
    const auto& Network=CorridorGraph.Driving;
    const bool HaveAxis=!Face.IsNearlyZero();
    const FVector2D FacingHint(Face);
    const bool Board=!Item.Plates.IsEmpty();
    const bool OnBridge=Item.Grade>0;
    double PlateHalf=Signal?38.:31.;
    for(const auto& Plaque:Item.Plates)PlateHalf=FMath::Max(PlateHalf,Plaque.Width*.5);
    struct FSeat {FVector2D Foot,Dir;double H,Z,Price;bool Deck;};
    TArray<FSeat,TInlineAllocator<12>> Seats;
    Network.Visit(P,[&](const NRDriveSpace::FStrip& R){
        if(OnBridge&&!R.Has(NRDriveSpace::Bridge))return;
        const double T=R.T(P),H=R.Half(T),Z=R.Z(T);
        const auto Foot=FMath::Lerp(R.A,R.B,T);
        const double D=(Foot-P).Size(),End=FMath::Abs((Foot-P)|R.Dir);
        if(D>H+(Board?590.:435.)||End>310.)return;
        const double Cos=HaveAxis?FMath::Abs(FacingHint|R.Dir):1.;
        if(Cos<(Aimed?.70:.43))return;
        auto Dir=R.Dir;
        if(HaveAxis?(FacingHint|Dir)<0.:R.Has(NRDriveSpace::OneWay))Dir=-Dir;
        const double Surface=GroundHeight(Foot.X,Foot.Y);
        const bool Span=R.Has(NRDriveSpace::Bridge);
        const double Rank=D+End*1.8+(1.-Cos)*1230.+(OnBridge?0.:FMath::Min(760.,FMath::Abs(Surface-Z))*.54);
        Seats.Add({Foot,Dir,H,Z,Rank,Span});
    });
    Seats.Sort([](const FSeat& A,const FSeat& B){return A.Price<B.Price;});
    const int32 MaxSeats=FMath::Min(Seats.Num(),5);
    for(int32 I=0;I<MaxSeats;++I){
        const auto& Seat=Seats[I];
        const auto Side=FVector2D(-Seat.Dir.Y,Seat.Dir.X);
        const double Lateral=(P-Seat.Foot)|Side;
        const double First=FMath::Abs(Lateral)>Seat.H*.67?(Lateral>=0.?1.:-1.):
            (Item.bLeft||Item.RegionCode==TEXT("JP")?1.:-1.);
        const bool Fixed=Signal||Item.bMappedControl||Board||FMath::Abs(Lateral)>Seat.H*.67;
        for(double Hand:{First,-First}){
            if(Fixed&&Hand!=First)break;
            for(double Shift:{0.,85.,-85.,185.,-185.,335.,-335.,515.,-515.,680.}){
                if(Signal&&Shift<0.)continue;
                const auto Wanted=Seat.Foot+Seat.Dir*Shift;
                FVector2D Axis=Seat.Dir,Center=Wanted;
                double Half=Seat.H,Z=Seat.Z,Score=1.e12;
                bool Bridge=Seat.Deck;
                Network.Visit(Wanted,[&](const NRDriveSpace::FStrip& R){
                    const double T=R.T(Wanted),D=FMath::Abs(Axis|R.Dir);
                    if(D<.86||FMath::Abs(R.Z(T)-Seat.Z)>140.||(OnBridge&&!R.Has(NRDriveSpace::Bridge)))return;
                    const auto Mid=FMath::Lerp(R.A,R.B,T);
                    const double Cost=(Mid-Wanted).Size()+300.*(1.-D);
                    if(Cost>=Score||Cost>210.)return;
                    Score=Cost;Center=Mid;Half=R.Half(T);Z=R.Z(T);
                    Axis=(Seat.Dir|R.Dir)<0.?-R.Dir:R.Dir;
                    Bridge=R.Has(NRDriveSpace::Bridge);
                });
                if(Score>210.)continue;
                const auto N=FVector2D(-Axis.Y,Axis.X)*Hand;
                const auto Edge=Center+N*Half;
                // Follow a flared road mouth a few paces, but never jump a
                // divided carriageway to reach another road's sidewalk.
                for(double Out:{FMath::Max(45.,PlateHalf+15.),85.,142.,218.,292.}){
                    if(Out<PlateHalf+6.)continue;
                    const FVector2D Here=Edge+N*Out;
                    if((Here-P).Size()>FMath::Max(1850.,Seat.H+820.))continue;
                    if(Network.Occupied(Here,Z,20.)||Network.Occupied(Here-N*FMath::Max(0.,PlateHalf-9.),Z,4.))continue;
                    bool Denied=false;
                    for(const auto& Used:RoadsideReserved)
                        if((Here-FVector2D(Used)).SizeSquared()<FMath::Square(Used.Z+68.)){Denied=true;break;}
                    if(Denied)continue;
                    for(const auto& Spot:Streets.CommittedOpenings)
                        if(FMath::Abs(Spot.Z-Z)<160.&&(FVector2D(Spot)-Here).Size()<170.){Denied=true;break;}
                    if(Denied)continue;
                    if(const auto* Cells=Streets.SiteCells.Find(NRStreets::CellOf(Here)))for(int32 K:*Cells){
                        if(!Streets.Sites.IsValidIndex(K))continue;
                        const auto& Ob=Streets.Sites[K];
                        if(Ob.Kind==E::Building){
                            if(Ob.Section==-3&&Streets.PublishedParcels.IsValidIndex(Ob.Row)){
                                const auto& Path=Streets.PublishedParcels[Ob.Row];
                                bool Inside=false;
                                for(int32 G=1;G<Path.Num();++G){
                                    const auto U=Path[G-1],V=Path[G];
                                    if(NRStreets::Distance(Here,U,V)<PlateHalf+7.){Denied=true;break;}
                                    if((U.Y>Here.Y)!=(V.Y>Here.Y)&&Here.X<U.X+(V.X-U.X)*(Here.Y-U.Y)/(V.Y-U.Y))Inside=!Inside;
                                }
                                Denied|=Inside;
                            }else if(FBox2D(Ob.A,Ob.B).ExpandBy(PlateHalf+8.).IsInsideOrOn(Here))Denied=true;
                        }else if(Ob.Kind==E::Tree||Ob.Kind==E::Track||(!Bridge&&Ob.Kind==E::Water)){
                            Denied|=NRStreets::Distance(Here,Ob.A,Ob.B)<Ob.Radius+29.;
                        }
                        if(Denied)break;
                    }
                    if(Denied)continue;
                    double Floor=0.,GapCm=0.,Pave=0.;
                    TOptional<FVector> Cap;
                    if(Streets.Pavement.Sample(Here,15.,Pave,GapCm)&&FMath::Abs(Pave-Z)<165.)continue;
                    if(!CorridorGraph.WalkAt(Here,Z,Floor,2.)){
                        if(Bridge){
                            // Only a single-pole plate may be clamped to a
                            // physical side wall. Never bridge a break in it.
                            if(Signal||!Board||!RailCap||PlateHalf>54.||Out>71.||
                               !Streets.Pavement.Sample(Edge-N*22.,32.,Pave,GapCm)||FMath::Abs(Pave-Z)>100.)continue;
                            FVector ConcreteTop;
                            if(!TrafficRuntime.LaneDecks().ParapetAt(Edge,N,Z,ConcreteTop))continue;
                            const FVector2D Offset=Here-FVector2D(ConcreteTop);
                            if((Offset|N)<20.||Offset.Size()>91.||FMath::Abs(Offset|Axis)>24.)continue;
                            Floor=ConcreteTop.Z+8.;
                            Cap=ConcreteTop;
                        }else{
                            FVector Foot;double Slope=0.;
                            if(!Ground(FVector(Here,Z),Foot,Slope)&&!TerrainAt(FVector(Here,Z),Foot))continue;
                            Floor=Foot.Z;
                            if(FMath::Abs(Floor-Z)>95.)continue;
                        }
                    }
                    FVector Hit(Here,Floor);
                    if(!Cap.IsSet()){
                        double Tilt=0.;FVector Touch;
                        if(Footing(Hit,Floor,Bridge,Touch,Tilt))Hit=Touch;
                        else if(Bridge){bFixtureWantsDeck=true;continue;}
                        else if(Ground(Hit,Touch,Tilt))Hit=Touch;
                        else continue;
                        if(FMath::Abs(Hit.Z-Z)>(Bridge?107.:185.))continue;
                    }
                    if(Hit.ContainsNaN()||!UpperDeckClear(Hit,Signal&&Item.bCantilever?649.:405.))continue;
                    if(Signal&&Item.bCantilever&&!UpperDeckClear(Hit-FVector(N,0.)*232.,646.))continue;
                    if(RailCap)*RailCap=Cap;
                    Face=FVector(Axis,0.);Base=Hit;PostHand=Hand;
                    Mate=FVector(Center,Z);
                    RoadsideReserved.Add(FVector(Here,Signal?48.:32.));
                    return true;
                }
            }
        }
    }
}
