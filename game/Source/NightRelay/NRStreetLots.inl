// A separate budget keeps a shopping centre from consuming every signage slot.
// Work on the same immutable ground and curb snapshots as the street furniture.
if(S.Phase==7){
    S.Surfaces.Sort([](const auto& A,const auto& B){return A.Dist<B.Dist;});
    S.Phase=9;S.Cursor=S.Piece=0;
}
if(S.Phase==9){
    auto& ParkingAsphalt=S.Yard;
    const auto Place=[&](FVector P,double Height){
        P.Z=Terrain(FVector2D(P))+Height;
        return P;
    };
    auto UnderRoad=[&](const FVector& P,double Margin){
        double Z=0.,Gap=0.;
        return S.Pavement.Sample(FVector2D(P),Margin,Z,Gap)&&FMath::Abs(Z-P.Z)<115.;
    };
    auto NoBarrier=[&](const FVector& P,double Radius){
        const FVector2D V(P);
        if(UnderRoad(P,Radius))return true;
        for(const auto& G:S.Gateways)if(Distance(V,G.A,G.B)<G.Half+Radius)return true;
        for(const auto& Segment:S.ShopPaths)if(Distance(V,Segment.Key,Segment.Value)<111.+Radius)return true;
        for(const auto& Segment:S.ReserveAisles)if(Distance(V,Segment.Key,Segment.Value)<147.+Radius)return true;
        const auto* List=S.Spatial.Find(CellOf(V));
        if(List)for(const int32 I:*List){
            const auto& O=S.Shapes[I];
            if(O.Section==-2)continue;
            if(O.Kind==EStop::Building){
                if(S.InBuilding(O,V,8.))return true;
                continue;
            }
            if(O.Kind!=EStop::Crossing&&O.Kind!=EStop::Walk&&O.Kind!=EStop::Track&&
               O.Kind!=EStop::Way&&O.Kind!=EStop::Water)continue;
            if(Distance(V,O.A,O.B)<=Radius+O.Radius)return true;
        }
        for(const auto& Door:S.Doors){
            const auto L=Door.Local(P);
            if(L.X>=-40.&&L.X<490.&&FMath::Abs(L.Y)<128.+Radius)return true;
        }
        return false;
    };
    const FLinearColor PaintWhite(.0f,1.f,.0f,1.f),Bitumen(0.,0.,.95f,1.);
    auto Pad=[&](FVector A,FVector B,FVector C,FVector D,bool Painted,const FLinearColor* Mark=nullptr){
        // The apex of a scan-converted trapezoid may have zero length.
        if((A-B).SizeSquared()<.005){Swap(A,C);Swap(B,D);}
        if(FVector::CrossProduct(B-A,D-A).Z<0.)Swap(B,D);
        const double Cross=FVector::CrossProduct(B-A,D-A).Z;
        auto Normal=FVector::CrossProduct(B-A,(D-A).SizeSquared()>.005?D-A:C-A).GetSafeNormal();
        if(Cross<-.001||Normal.Z<.89||FVector::CrossProduct(C-B,D-B).Z<-.01)return;
        const FVector T=(B-A).GetSafeNormal();
        const int32 K=ParkingAsphalt.V.Num();
        for(const auto& P:{A,B,C,D})ParkingAsphalt.Vertex(P,Normal,FVector2D(P)*.01,Mark?*Mark:Painted?PaintWhite:Bitumen,T);
        ParkingAsphalt.I.Append({K,K+2,K+1,K,K+3,K+2});
    };
    const auto EndStop=[&](FVector A,FVector B,FVector C,FVector D){
        const FVector V=(B-A).GetSafeNormal2D(),W=FVector::CrossProduct(Up,V);
        if(FVector::DistSquared2D(A,B)<FMath::Square(208.))return;
        for(double T:{.21,.79}){
            auto M=Place(FMath::Lerp(FMath::Lerp(A,B,T),FMath::Lerp(D,C,T),.86),4.4);
            if(NoBarrier(M,37.))continue;
            Beam(S.Finishes,M-V*27.,M+V*27.,W*7.2,10.,Granite,true);
            Beam(S.Finishes,M-V*21.+Up*10.,M+V*21.+Up*10.,W*5.8,3.2,Slab,true);
            for(double X:{-1.,1.})Beam(S.Finishes,M+V*(X*14.-4.)+Up*13.22,M+V*(X*14.+4.)+Up*13.22,W*4.,.21,Reflector);
        }
    };
    while(S.Cursor<S.Surfaces.Num()){
        if(FPlatformTime::Seconds()>Limit)return;
        const auto& Item=S.Surfaces[S.Cursor];
        const int32 Step=S.Piece++;
        auto Advance=[&](){S.BoundaryPart=0;S.Piece=0;++S.Cursor;};
        const auto& Rows=Item.Row<0?S.PlotRows:RoadFixtureRows;
        const int32 SourceIndex=Item.Row<0?-Item.Row-1:Item.Row;
        if(!Rows.IsValidIndex(SourceIndex)){Advance();continue;}
        const auto& Row=Rows[SourceIndex];
        if(Row.Kind==NRRoadFixture::Kind::ParkingRow&&Row.Shape.Num()==4){
            Advance();
            if(ParkingAsphalt.V.Num()>194000)continue;
            #include "NRParkingPaint.inl"
            continue;
        }
        if(Row.Kind!=NRRoadFixture::Kind::StreetContext){Advance();continue;}
        if((Row.Use==TEXT("parking-entry")||Row.Use==TEXT("parking-public-entry"))&&Row.Shape.Num()==2){
            Advance();
            if(Item.Dist<15300.&&S.Finishes.V.Num()<93500&&ParkingAsphalt.V.Num()<191000){
                #include "NRParkingEntry.inl"
            }
            continue;
        }
        if(Row.Use==TEXT("parking-surface")&&Row.Shape.Num()==4){
            Advance();
            if(ParkingAsphalt.V.Num()>182000)continue;
            FVector Q[4];bool Good=true;
            for(int32 J=0;J<4;++J)Good&=LocalPosition(Row.Shape[J],Q[J]);
            if(!Good)continue;
            const double Run=FMath::Max(FVector::Dist2D(Q[0],Q[1]),FVector::Dist2D(Q[2],Q[3]));
            const double Span=FMath::Max(FVector::Dist2D(Q[0],Q[3]),FVector::Dist2D(Q[1],Q[2]));
            if(Run>5000.||Span>145000.)continue;
            const double Pitch=Item.Dist<6000.?155.:Item.Dist<12800.?235.:340.;
            const int32 U=FMath::Clamp(FMath::CeilToInt(Run/Pitch),1,28);
            const int32 V=FMath::Clamp(FMath::CeilToInt(Span/Pitch),1,48);
            auto At=[&](int32 X,int32 Y){
                return Place(FMath::Lerp(FMath::Lerp(Q[0],Q[1],double(X)/U),FMath::Lerp(Q[3],Q[2],double(X)/U),double(Y)/V),2.35);
            };
            for(int32 Y=0;Y<V;++Y){
                FVector A=At(0,Y),D=At(0,Y+1);
                for(int32 X=0;X<U;++X){
                    const FVector B=At(X+1,Y),C=At(X+1,Y+1);
                    const FVector Center=.25*(A+B+C+D);
                    if(!UnderRoad(Center,0.))Pad(A,B,C,D,false);
                    A=B;D=C;
                }
            }
            continue;
        }
        if(!Row.Shape.IsValidIndex(Step+1)||S.Finishes.V.Num()>=95000){Advance();continue;}
        FVector P,Q;
        if(!LocalPosition(Row.Shape[Step],P)||!LocalPosition(Row.Shape[Step+1],Q))continue;
        const auto Length=FVector::Dist2D(P,Q);
        if(Length<15.||Length>126000.||Distance(S.Origin,FVector2D(P),FVector2D(Q))>Range)continue;
        const FVector F=(Q-P).GetSafeNormal2D(),R=FVector::CrossProduct(Up,F);
        const bool Garden=Row.Use==TEXT("green")||Row.Use==TEXT("planted-area");
        const bool Masonry=Row.Use==TEXT("boundary-wall"),Rail=Row.Use==TEXT("boundary-rail");
        const bool Parking=Row.Use.StartsWith(TEXT("parking-"));
        const bool Hedge=Garden&&Row.Symbol!=TEXT("grass")&&Row.Use!=TEXT("planted-area");
        const bool Delineation=Row.Use==TEXT("private-area")||Row.Use==TEXT("boundary");
        if(!Garden&&!Masonry&&!Rail&&!Parking&&!Delineation)continue;
        const double H=Row.MappedHeight>0.&&(Rail||Masonry||Hedge)?Row.MappedHeight*100.:
            Masonry?135.:Rail?117.:Hedge?98.:Garden?18.:Parking?14.:3.4;
        const double Half=Row.StreetWidth>0.f?FMath::Clamp(50.*Row.StreetWidth,3.,Hedge?150.:48.):
            Masonry?8.7:Hedge?30.:Garden?13.:Parking?8.:5.7;
        const int32 N=FMath::Clamp(FMath::CeilToInt(Length/(Hedge?135.:Masonry?240.:218.)),1,850);
        const uint32 WaySeed=GetTypeHash(Row.Id);
        const int32 Begin=S.BoundaryPart;
        S.BoundaryPart=0;
        for(int32 I=Begin;I<N&&S.Finishes.V.Num()<95000;++I){
            if(I>Begin&&!(I%6)&&FPlatformTime::Seconds()>Limit){
                S.BoundaryPart=I;--S.Piece;return;
            }
            FVector A=Place(FMath::Lerp(P,Q,double(I)/N),-.8),B=Place(FMath::Lerp(P,Q,double(I+1)/N),-.8);
            const auto Mid=(A+B)*.5;
            const auto D2=FVector::DistSquared2D(Mid,Focus);
            if(D2>Range*Range||FMath::Abs(A.Z-B.Z)>68.||
               NoBarrier(Mid,Half+6.)||NoBarrier(A,Half+3.)||NoBarrier(B,Half+3.))continue;
            const bool Near=D2<FMath::Square(7250.);
            if(Garden){
                if(!Hedge&&D2>FMath::Square(12300.))continue;
                const uint32 Seed=HashCombineFast(WaySeed,HashCombineFast(uint32(Step),uint32(I)));
                if(Hedge)S.Plants.Hedge(A,B,Half*2.,H,Seed);
                else for(int32 J=0;J<4;J++)S.Plants.Add(J%3?ENRPlant::Ophiopogon:ENRPlant::Zoysia,
                    FMath::Lerp(A,B,(J+.5)*.25),57.,FMath::Max(26.,Half*2.),H,Seed%360u,Seed+J*31u);
                continue;
            }
            if(Rail){
                BoundaryRail(S.Finishes,S.WirePanels,A,B,H,Row.Symbol==TEXT("timber"),
                             Row.Symbol==TEXT("mesh"),Near,I+1==N);
                continue;
            }
            if(Masonry){
                const bool Brick=Row.Symbol==TEXT("brick"),Stone=Row.Symbol==TEXT("stone");
                const auto Face=Brick?FLinearColor(.235f,.102f,.063f,.93f):
                    Stone?FLinearColor(.181f,.17f,.141f,.951f):FLinearColor(.272f,.26f,.234f,.973f);
                const auto Foot=Up*FMath::Min(13.,H*.2);
                if(Near)Beam(S.Finishes,A,B,R*(Half+1.2),Foot.Z,Reveal,true);
                const auto Rise=Near?Foot:FVector::ZeroVector;
                CoursedWall(S.Finishes,A+Rise,B+Rise,R*Half,H-4.3-Rise.Z,Length*I/(N*100.),Face);
                Beam(S.Finishes,A+Up*(H-4.3),B+Up*(H-4.3),R*(Half+1.85),4.3,Granite,true);
                if(Near&&(I%2==0||I+1==N)){
                    const auto M=I+1==N?B:A;
                    Beam(S.Finishes,M-F*9.,M+F*9.,R*(Half+2.),H,Face,true);
                    Beam(S.Finishes,M-F*10.5+Up*H,M+F*10.5+Up*H,R*(Half+3.8),3.,Granite,true);
                }
                continue;
            }
            // Access restrictions alone indicate a plot, not a physical wall.
            const auto V=R*Half;
            Beam(S.Finishes,A+F*.4,B-F*.4,V,H,Delineation?Reveal:Granite,true);
            if(D2<FMath::Square(10200.))
                Beam(S.Finishes,A+F*.65+Up*H,B-F*.65+Up*H,V*1.06,Delineation?.72:2.8,
                     FLinearColor(.235f,.22f,.196f,.516f),true);
        }
    }
    S.Phase=10;S.Cursor=S.Piece=0;
}
