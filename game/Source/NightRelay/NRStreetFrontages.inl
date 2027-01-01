// Buildings are surveyed outlines, never assumed to be cadastral polygons.
// When the map has no boundary, lay a low joint halfway across a short,
// uninterrupted gap between *opposing* walls. Keep entrances and paths free.
if(S.Phase==10){
    auto GroundPoint=[&](FVector2D P,double Height){return FVector(P,Terrain(P)+Height);};
    auto InsideDrive=[&](FVector P,bool Apron){
        const FVector2D V(P);
        double Z=0.,Gap=0.;
        if(S.Pavement.Sample(V,Apron?6.:33.,Z,Gap)&&FMath::Abs(Z-P.Z)<138.)return true;
        if(const auto* List=S.Spatial.Find(CellOf(V)))for(const int32 I:*List){
            const auto& O=S.Shapes[I];
            if(O.Section==-2){
                if(S.ContainsParcel(O,V,Apron?.6:12.))return true;
                continue;
            }
            if(O.Kind==EStop::Building){if(!Apron&&S.InBuilding(O,V,23.))return true;continue;}
            if(O.Kind==EStop::Deck)continue;
            if((O.Kind==EStop::Way||O.Kind==EStop::Traffic||O.Kind==EStop::Walk||O.Kind==EStop::Private||
                O.Kind==EStop::Green||O.Kind==EStop::Water||O.Kind==EStop::Track||O.Kind==EStop::Crossing||
                O.Kind==EStop::Tree||O.Kind==EStop::Curb||O.Kind==EStop::Fixture)&&
                Distance(V,O.A,O.B)<=O.Radius+(Apron?8.:40.))return true;
        }
        if(!Apron){
            for(const auto& Gate:S.Gateways)if(Distance(V,Gate.A,Gate.B)<Gate.Half+34.)return true;
            for(const auto& Path:S.ReserveAisles)if(Distance(V,Path.Key,Path.Value)<170.)return true;
        }
        if(!Apron)for(const auto& Door:S.Doors){
            const auto Local=Door.Local(P);
            if(Local.X>-90.&&Local.X<1300.&&FMath::Abs(Local.Y)<Door.Half+60.)return true;
        }
        return false;
    };
    while(S.Cursor<S.Doors.Num()){
        if(FPlatformTime::Seconds()>Limit)return;
        const auto& Door=S.Doors[S.Cursor];
        const auto Origin=FVector2D(Door.Center);
        auto NextDoor=[&](){++S.Cursor;S.WalkColumn=0;};
        if((Origin-S.Origin).Size()>Range||Door.Half<65.||S.Finishes.V.Num()>119000){NextDoor();continue;}
        const auto* Lot=S.Forecourts.FindByPredicate([&](const auto& Site){
            return Site.Shop&&(Site.Center-Origin).SizeSquared()<64.;
        });
        const auto Across=FVector2D(Door.Across),Normal=FVector2D(Door.Out);
        // Set the granite work to a common local datum. Every piece in a
        // frontage shares its metre coordinates, including the deeper path.
        const auto PointAt=[&](double U,double D){
            const auto V=Origin+Across*U+Normal*D;
            const double A=FMath::SmoothStep(12.,139.,D);
            return FVector(V,FMath::Lerp(Door.Center.Z+1.2,Terrain(V)+6.9,A));
        };
        const double Extent=Lot?FMath::Max(Door.Half+12.,FMath::Max(-Lot->Left,Lot->Right)+4.):Door.Half+12.;
        const double Walk=FMath::Min(143.,Extent);
        const int32 Wing=FMath::Max(0,FMath::CeilToInt((Extent-Walk)/106.));
        const int32 CenterTiles=FMath::Max(2,FMath::CeilToInt(Walk/64.)*2);
        const int32 Column=S.WalkColumn++;
        if(Column>=Wing*2+CenterTiles){NextDoor();continue;}
        auto UAt=[&](int32 K){
            if(K<Wing)return FMath::Lerp(-Extent,-Walk,double(K)/Wing);
            if(K>Wing+CenterTiles)return FMath::Lerp(Walk,Extent,double(K-Wing-CenterTiles)/Wing);
            return FMath::Lerp(-Walk,Walk,double(K-Wing)/CenterTiles);
        };
        const double Low=UAt(Column),High=UAt(Column+1),Middle=.5*(Low+High);
        const bool Entrance=Column>=Wing&&Column<Wing+CenterTiles;
        if(!Entrance&&Lot&&(Middle<Lot->Left||Middle>Lot->Right)&&FMath::Abs(Middle)>Door.Half)continue;
        const double Depth=Lot?(Entrance?Lot->Face:Lot->Back-18.):Entrance?780.:375.;
        auto Free=[&](FVector P){
            if(InsideDrive(P,true))return false;
            const auto V=FVector2D(P);
            if(const auto* List=S.Spatial.Find(CellOf(V)))for(const int32 I:*List){
                const auto& B=S.Shapes[I];
                if(B.Kind==EStop::Building&&S.InBuilding(B,V,4.))return false;
            }
            return true;
        };
        double D0=8.;
        for(int32 I=0;I<13&&D0<Depth-.02;++I){
            const double D1=FMath::Min(Depth,I==0?84.:I==1?149.:D0+78.);
            const FVector A=PointAt(Low,D0),B=PointAt(High,D0),C=PointAt(High,D1),E=PointAt(Low,D1);
            const auto Midpoint=(A+B+C+E)*.25;
            // At the shop centre allow the pedestrian strip to approach
            // its own parking course. Never overlap the asphalt stall itself.
            const FVector Inset=Lot&&Entrance&&D1>=Depth-.01?Door.Out*2.:FVector::ZeroVector;
            if(!Free(Midpoint)||!Free(FMath::Lerp(E,C,.19)-Inset)||!Free(FMath::Lerp(E,C,.81)-Inset)||
               FMath::Abs(E.Z-A.Z)>20.||FMath::Abs(B.Z-A.Z)>22.||FMath::Abs(C.Z-B.Z)>20.||
               (D0>155.&&!Lot&&GreenMedian(Midpoint,Door.Out,38.)))break;
            const FVector T=(B-A).GetSafeNormal();
            const FVector Upward=FVector::CrossProduct(E-A,T).GetSafeNormal();
            if(Upward.Z<.84)break;
            auto& Finish=S.Finishes;
            const int32 First=Finish.V.Num();
            const FLinearColor Stone(.297f,.284f,.263f,.58f);
            Finish.Vertex(A,Upward,{Low*.01,D0*.01},Stone,T);
            Finish.Vertex(B,Upward,{High*.01,D0*.01},Stone,T);
            Finish.Vertex(C,Upward,{High*.01,D1*.01},Stone,T);
            Finish.Vertex(E,Upward,{Low*.01,D1*.01},Stone,T);
            Finish.I.Append({First,First+1,First+2,First,First+2,First+3});
            if(I==0&&FMath::Abs(Middle)<93.){
                Panel(Finish,A+Up*.54,B+Up*.54,C+Up*.54,E+Up*.54,Seal,true);
                if((Origin-S.Origin).SizeSquared()<FMath::Square(5300.))for(int32 J=1;J<=9;++J){
                    const FVector X=FMath::Lerp(A,E,J*.1)+Up*.65,Y=FMath::Lerp(B,C,J*.1)+Up*.65;
                    Panel(Finish,X,Y,Y+Door.Out*1.8,X+Door.Out*1.8,Reveal,true);
                }
            }
            if(I==1){
                Beam(Finish,E,C,-Door.Out*4.,.74,Powder);
                if((Origin-S.Origin).SizeSquared()<FMath::Square(6600.)){
                    const int32 Slots=FMath::Clamp(FMath::RoundToInt((High-Low)/6.),3,20);
                    for(int32 J=0;J<Slots;++J){
                        const FVector V=FMath::Lerp(E,C,(J+.5)/Slots)+Up*.97;
                        Panel(Finish,V-Door.Out*3.8,V+Door.Across*1.5-Door.Out*3.8,
                            V+Door.Across*1.5+Door.Out*3.8,V+Door.Out*3.8,Alloy,true);
                    }
                }
            }
            if(Entrance&&Lot&&D0>=147.&&(Column==Wing||Column==Wing+CenterTiles-1)){
                const auto V=Column==Wing?A:B,U=Column==Wing?E:C;
                Beam(Finish,V+Up*.14,U+Up*.14,Door.Across*3.2,.45,Reveal);
            }
            D0=D1;
        }
    }
    while(S.Piece<S.Edges.Num()&&S.Finishes.V.Num()<133000){
        if(FPlatformTime::Seconds()>Limit)return;
        const int32 K=S.Piece++;
        const auto& E=S.Edges[K];
        const FVector2D F=(E.B-E.A).GetSafeNormal(),M=(E.A+E.B)*.5;
        const auto* Nearby=S.EdgeCells.Find(CellOf(M));
        if(!Nearby)continue;
        double Best=865.,Start=0.,End=0.,Slant=0.;int32 Opposite=-1;
        for(const int32 Id:*Nearby){
            const auto& Q=S.Edges[Id];
            if(E.Plot==Q.Plot||FVector2D::DotProduct(E.N,Q.N)>-.966)continue;
            const double X=FVector2D::DotProduct(Q.A-E.A,F),Y=FVector2D::DotProduct(Q.B-E.A,F);
            const double L=FMath::Max(0.,FMath::Min(X,Y)),R=FMath::Min((E.B-E.A).Size(),FMath::Max(X,Y));
            if(R-L<207.)continue;
            const double Denom=FVector2D::DotProduct(E.N,Q.N);
            const double W=FVector2D::DotProduct(Q.A-E.A-F*L,Q.N)/Denom;
            const double W1=FVector2D::DotProduct(Q.A-E.A-F*R,Q.N)/Denom;
            if(FMath::Min(W,W1)<107.||FMath::Max(W,W1)>850.||W>=Best)continue;
            Start=L;End=R;Slant=(W1-W)/(R-L);Opposite=Id;Best=W;
        }
        if(Opposite<K)continue;
        const int32 N=FMath::Max(1,FMath::FloorToInt((End-Start-80.)/126.));
        auto Boundary=[&](double X){return E.A+F*X+E.N*(.5*(Best+(X-Start)*Slant));};
        for(int32 I=0;I<N;++I){
            const auto P=GroundPoint(Boundary(Start+40.+(End-Start-80.)*I/N),.3);
            const auto Q=GroundPoint(Boundary(Start+40.+(End-Start-80.)*(I+1)/N),.3);
            if(InsideDrive(P,false)||InsideDrive(Q,false)||InsideDrive((P+Q)*.5,false)||FMath::Abs(P.Z-Q.Z)>19.)continue;
            // A third footprint crossing the space invalidates this divider.
            bool Clear=true;
            for(const auto Index:*Nearby){
                const auto& Edge=S.Edges[Index];
                if(Edge.Plot!=E.Plot&&Edge.Plot!=S.Edges[Opposite].Plot&&
                   Distance(FVector2D((P+Q)*.5),Edge.A,Edge.B)<122.){Clear=false;break;}
            }
            if(!Clear)continue;
            const auto V=(Q-P).GetSafeNormal2D(),R=FVector::CrossProduct(Up,V);
            // A low gravel margin and recessed seam read as a plot line,
            // without inventing a fence in an unrecorded passage.
            const bool Narrow=Best<230.;
            const double Rim=Narrow?13.:FMath::Min(36.,Best*.09);
            if(Narrow||FVector::DistSquared2D(P,Focus)<FMath::Square(11400.)){
                const FLinearColor Shingle(.152f,.141f,.121f,.537f);
                const auto L=P+Up*2.65,U=Q+Up*2.65;
                Panel(S.Finishes,L-R*Rim,U-R*Rim,U+R*Rim,L+R*Rim,Shingle);
                for(double Hand:{-1.,1.})
                    Beam(S.Finishes,L+R*(Hand*Rim),U+R*(Hand*Rim),R*1.16,1.05,Reveal);
            }
            if(Narrow){
                Beam(S.Finishes,P+Up*2.65,Q+Up*2.65,R*3.5,1.13,Granite);
                continue;
            }
            Beam(S.Finishes,P,Q,R*10.3,4.2,Reveal);
            Beam(S.Finishes,P+V*.65+Up*4.,Q-V*.65+Up*4.,R*7.8,7.,
                 FLinearColor(.248f,.237f,.215f,.516f),true);
            if(Best>300.&&I%4==0&&FVector::DistSquared2D(P,Focus)<FMath::Square(7500.)){
                Beam(S.Finishes,P-V*5.+Up*11.,P+V*5.+Up*11.,R*5.,27.,Slab,true);
                Beam(S.Finishes,P-V*5.2+Up*38.,P+V*5.2+Up*38.,R*5.2,2.,Powder,true);
            }
        }
    }
    S.Phase=11;S.Cursor=S.Piece=0;
}
