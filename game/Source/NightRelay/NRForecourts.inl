// Parking POIs and an unusually deep hardstanding in front of a drive-up
// shop are weaker evidence than a mapped lot. Never publish inferred bays
// as drive routes, access rights, measured boundaries or parking capacity.
if(S.Phase==7){
    while(S.Cursor<S.PlotSources.Num()&&S.Cursor<42&&S.ApproximateBays<142){
        if(FPlatformTime::Seconds()>Limit)return;
        const auto& Site=S.PlotSources[S.Cursor++];
        const bool Shop=Site.Half>0.;
        const auto C=Site.Center;
        if(S.MappedBays.ContainsByPredicate([&](const auto& Other){return (C-Other).SizeSquared()<FMath::Square(Shop?1860.:1175.);}))continue;
        FVector2D N=Site.Out;double Best=DBL_MAX,Available=0.;
        for(const auto& Job:S.Jobs){
            const auto& R=Job.Road;
            if(R.Fast||R.Foot||R.Deck||R.NonMotor||R.Tube||R.Steps||R.Length<53.||R.Width<2.5)continue;
            const FVector2D T=(R.B-R.A)/R.Length;
            const auto Q=FMath::Lerp(R.A,R.B,TAlong(C,R.A,R.B)),D=Q-C;
            const double Gap=D.Size()-R.Width*50.;
            if(Gap<(Shop?905.:705.)||Gap>(Shop?3240.:4090.))continue;
            const auto Axis=D.GetSafeNormal();
            if(FMath::Abs(Axis|T)>.33||(Shop&&(Axis|Site.Out)<.92))continue;
            const double StandOff=R.Avenue?FMath::Clamp(R.Width*34.,195.,410.):R.Width<4.5?72.:149.;
            const double Depth=FVector2D::DotProduct(Q-C,Shop?Site.Out:Axis)-R.Width*50.-StandOff;
            if(Depth<(Shop?782.:501.))continue;
            const double Cost=Gap+FMath::Abs(Axis|T)*692.;
            if(Cost>=Best)continue;
            Best=Cost;N=Shop?Site.Out:Axis;
            Available=Depth;
        }
        if(Best==DBL_MAX)continue;
        const FVector2D Side(-N.Y,N.X);
        const auto At=[&](double L,double D){return C+Side*L+N*D;};
        const bool Parallel=Shop&&Available<1220.;
        const double Back=Shop?(Parallel?176.:205.):-532.,Face=Back+(Parallel?247.:502.);
        const double Aisle=FMath::Min(Available,Face+(Parallel?435.:535.));
        if(Aisle-Face<(Parallel?357.:508.))continue;
        double Z0=Terrain(C);
        auto Clear=[&](const FVector2D& Point,double Margin,bool Drive){
            const double Z=Terrain(Point);
            if(!FMath::IsFinite(Z)||FMath::Abs(Z-Z0)>76.)return false;
            if(!Drive)for(const auto& G:S.Gateways)
                if(Distance(Point,G.A,G.B)<G.Half+Margin)return false;
            for(const auto& Door:S.Doors){
                if(Shop&&(FVector2D(Door.Center)-C).SizeSquared()<64.)continue;
                const auto V=Door.Local(FVector(Point,Z));
                if(V.X>-4.&&V.X<760.&&FMath::Abs(V.Y)<139.+Margin)return false;
            }
            double Asphalt=0.,Delta=0.;
            if(S.Pavement.Sample(Point,Margin,Asphalt,Delta)&&FMath::Abs(Z-Asphalt)<112.)return false;
            if(const auto* List=S.Spatial.Find(CellOf(Point)))for(const int32 I:*List){
                const auto& O=S.Shapes[I];
                if(O.Kind==EStop::Deck)continue;
                if(O.Kind==EStop::Building){
                    if(S.InBuilding(O,Point,Margin))return false;
                }else if(O.Section==-2){
                    if(S.ContainsParcel(O,Point,Margin))return false;
                }else if(!(Drive&&(O.Kind==EStop::Walk||O.Kind==EStop::Curb))&&
                    Distance(Point,O.A,O.B)<=Margin+O.Radius)return false;
            }
            return true;
        };
        // Keep a full-length drive aisle to the street. Reserve the middle
        // of a shop front for pedestrians even in the absence of walkways.
        const double RampWidth=Shop?332.:315.;
        bool Exit=true;
        for(double D=Shop?Back+8.:Face+41.;D<Available+97.&&Exit;D+=97.)
            for(double X:{-166.,0.,166.})if(!Clear(At(X,FMath::Min(Available,D)),32.,D>Aisle)){Exit=false;break;}
        if(!Exit)continue;
        const double Unit=Parallel?604.:254.;
        const int32 MaxColumns=Shop?FMath::Clamp(FMath::FloorToInt((Site.Half+296.)/Unit),1,Parallel?2:6):4;
        struct FRun{double L,R;int32 N;};
        TArray<FRun,TInlineAllocator<2>> Runs;
        for(int32 Hand:{-1,1}){
            const double Start=Shop?147.:0.;
            int32 Count=0;
            for(int32 J=0;J<MaxColumns;++J){
                const double Border=Hand*(Start+Unit*J);
                bool Allowed=true;
                for(double DX=10.;DX<Unit;DX+=Parallel?97.:114.){
                    const double X=Border+Hand*DX;
                    double H=Terrain(At(X,Back));
                    for(double D=Back+10.;D<Aisle;D+=112.){
                        const auto P=At(X,D);const double Z=Terrain(P);
                        if(!Clear(P,30.,false)||FMath::Abs(Z-H)>16.){Allowed=false;break;}
                        H=Z;
                    }
                    if(!Allowed)break;
                }
                if(!Allowed||GreenMedian(FVector(At(Border+Hand*(Unit*.5),(Back+Face)*.5),0.),FVector(N,0.),Parallel?110.:186.))break;
                ++Count;
            }
            if(Count>0){
                const double L=Hand*Start,R=Hand*(Start+Count*Unit);
                Runs.Add({FMath::Min(L,R),FMath::Max(L,R),Count});
            }
        }
        int32 Bays=0;for(const auto& Run:Runs)Bays+=Run.N;
        if(Bays<(Shop?(Parallel?1:2):2))continue;
        if(Parallel&&Site.Half<425.)continue;
        // Keep an unobstructed connection to the remaining group when a
        // neighbouring building clips just one side of the frontage.
        double Left=-RampWidth*.5,Right=RampWidth*.5;
        const int32 ParcelStart=S.Parcels.Num();
        auto Push=[&](double L,double R,double D0,double D1,int32 Count){
            FRoadFixtureRow Row;
            Row.Kind=Count?NRRoadFixture::Kind::ParkingRow:NRRoadFixture::Kind::StreetContext;
            Row.Use=Count?(Parallel?TEXT("inferred-parallel"):TEXT("inferred-row")):TEXT("parking-surface");Row.Lanes=uint8(Count);
            TArray<FVector2D> Poly;FBox2D Box(ForceInit);
            FVector2D Corners[]={At(L,D0),At(R,D0),At(R,D1),At(L,D1)};
            if(Count&&Parallel)Swap(Corners[1],Corners[3]);
            for(const auto& V:Corners){
                Poly.Add(V);Box+=V;Row.Shape.Add(GeographicPosition(FVector(V,Terrain(V))));
            }
            Poly.Add(FVector2D(Poly[0]));
            const int32 K=S.Parcels.Add(MoveTemp(Poly));
            S.Add(Box.Min,Box.Max,0.,EStop::Private,-2,K);
            S.Surfaces.Add({-S.PlotRows.Add(MoveTemp(Row))-1,Site.Distance});
        };
        for(const auto& Run:Runs){
            if(Parallel){
                for(int32 I=0;I<Run.N;++I)Push(Run.L+Unit*I,Run.L+Unit*(I+1),Face,Back,1);
            }else Push(Run.L,Run.R,Face,Back,Run.N);
            Left=FMath::Min(Left,Run.L);Right=FMath::Max(Right,Run.R);
            S.ApproximateBays+=Run.N;
            if(Site.Distance<12600.&&S.Finishes.V.Num()<88100){
                const int32 Parts=Run.N*2;
                for(int32 J=0;J<Parts;++J){
                    const auto X=At(FMath::Lerp(Run.L,Run.R,double(J)/Parts),Back-9.);
                    const auto Y=At(FMath::Lerp(Run.L,Run.R,double(J+1)/Parts),Back-9.);
                    Beam(S.Finishes,FVector(X,Terrain(X)+.8),FVector(Y,Terrain(Y)+.8),FVector(N*7.4,0.),12.,Granite,true);
                }
            }
        }
        Push(Left,Right,Face,Aisle,0);
        if(Available>Aisle+18.)Push(-RampWidth*.5,RampWidth*.5,Aisle,Available,0);
        S.DrivewayBreaks.Emplace(At(0.,Aisle-100.),At(0.,Available+446.));
        S.Gateways.Add(FActiveStreets::FGateway{At(0.,Aisle-100.),At(0.,Available+446.),RampWidth*.5});
        S.Forecourts.Add({C,N,Left,Right,Back,Face,Aisle,Available,RampWidth*.5,Parallel,Shop,ParcelStart,S.Parcels.Num()});
        if(Shop)S.ShopPaths.Emplace(C,At(0.,Face+6.));
    }
    S.Cursor=S.Piece=0;
}
