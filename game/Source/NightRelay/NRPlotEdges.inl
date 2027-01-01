// Finish the same forecourt geometry that produced the stalls and aisles.
// The separate pass keeps the open gate, pedestrian path and ramp free even
// when the parking rows and the sidewalk arrived in different updates.
if(S.Phase==11){
    while(S.CourtIndex<S.Forecourts.Num()&&S.Finishes.V.Num()<153000){
        if(FPlatformTime::Seconds()>Limit)return;
        const auto& Lot=S.Forecourts[S.CourtIndex++];
        const FVector2D Across(-Lot.Out.Y,Lot.Out.X);
        const auto SiteDist=(Lot.Center-S.Origin).Size();
        if(SiteDist>16900.)continue;
        const auto XY=[&](double L,double X){return Lot.Center+Across*L+Lot.Out*X;};
        const auto Base=[&](FVector2D V){return FVector(V,Terrain(V)+.55);};
        const auto Clear=[&](FVector2D V,double Radius){
            double Z=0.,Gap=0.;
            if(S.Pavement.Sample(V,Radius+6.,Z,Gap)&&FMath::Abs(Z-Terrain(V))<131.)return false;
            for(const auto& G:S.Gateways)if(Distance(V,G.A,G.B)<G.Half+Radius)return false;
            for(const auto& Lane:S.ReserveAisles)if(Distance(V,Lane.Key,Lane.Value)<143.+Radius)return false;
            for(const auto& Path:S.ShopPaths)if(Distance(V,Path.Key,Path.Value)<119.+Radius)return false;
            if(const auto* List=S.Spatial.Find(CellOf(V)))for(const int32 Id:*List){
                const auto& O=S.Shapes[Id];
                if(O.Kind==EStop::Deck)continue;
                if(O.Kind==EStop::Building){
                    if(S.InBuilding(O,V,Radius+4.))return false;
                }else if(O.Section==-2){
                    if(O.Row<Lot.FirstParcel||O.Row>=Lot.EndParcel)
                        if(S.ContainsParcel(O,V,Radius+4.))return false;
                }else if(Distance(V,O.A,O.B)<=O.Radius+Radius)return false;
            }
            for(const auto& Door:S.Doors){
                const auto Relative=Door.Local(FVector(V,Door.Center.Z));
                if(Relative.X>-26.&&Relative.X<640.&&FMath::Abs(Relative.Y)<112.+Radius)return false;
            }
            return true;
        };
        const auto Edging=[&](FVector2D Start,FVector2D End,bool IsRoadEnd){
            const double Total=(End-Start).Size();
            if(Total<78.)return;
            const int32 Count=FMath::Clamp(FMath::CeilToInt(Total/105.),1,61);
            const auto T=FVector((End-Start).GetSafeNormal(),0.),Outward=FVector::CrossProduct(Up,T);
            const FLinearColor Cap(.315f,.31f,.294f,.516f);
            for(int32 Piece=0;Piece<Count&&S.Finishes.V.Num()<153000;++Piece){
                const auto A0=FMath::Lerp(Start,End,double(Piece)/Count);
                const auto B0=FMath::Lerp(Start,End,double(Piece+1)/Count);
                if(!Clear(A0,12.)||!Clear(B0,12.)||!Clear((A0+B0)*.5,16.))continue;
                const FVector A=Base(A0),B=Base(B0);
                if(!FMath::IsFinite(A.Z)||!FMath::IsFinite(B.Z)||FMath::Abs(A.Z-B.Z)>18.)continue;
                const double H=IsRoadEnd?10.5:14.;
                Beam(S.Finishes,A,B,Outward*11.2,H-2.,Reveal,true);
                Beam(S.Finishes,A+T*.35+Up*2.,B-T*.35+Up*2.,Outward*8.4,H-2.,Granite,true);
                if(SiteDist>12200.)continue;
                Beam(S.Finishes,A+T*.46+Up*H,B-T*.46+Up*H,Outward*7.3,2.,Cap,true);
                if(IsRoadEnd&&SiteDist<6400.&&(Piece==0||Piece==Count-1)&&Count>=3){
                    const auto M=(A+B)*.5+Up*(H+2.);
                    if(Clear(FVector2D(M),39.)&&S.ClearSite(M,170.)){
                        Post(S.Finishes,M,7.,5.,.91,Alloy,8);
                        Post(S.Finishes,M+Up*5.,4.9,37.,.91,Powder,8);
                        Post(S.Finishes,M+Up*42.,4.7,4.3,.98,Reflector,8);
                        Post(S.Finishes,M+Up*46.3,4.7,2.8,.9,Powder,8);
                        S.Placed.Add(M);
                    }
                }
            }
        };
        // The gutter is within the lot. A gateway breaks both its upstand
        // and reflectors, including a gateway mapped at a skew angle.
        Edging(XY(Lot.Left+9.,Lot.Back+15.),XY(Lot.Left+9.,Lot.Lane-7.),false);
        Edging(XY(Lot.Right-9.,Lot.Lane-7.),XY(Lot.Right-9.,Lot.Back+15.),false);
        for(double Sign:{-1.,1.}){
            const double Edge=Sign<0.?Lot.Left:Lot.Right;
            if(FMath::Abs(Edge)<Lot.Opening+99.)continue;
            Edging(XY(Edge,Lot.Lane-10.),XY(Sign*(Lot.Opening+32.),Lot.Lane-10.),true);
        }
        if(SiteDist<8750.&&S.Finishes.V.Num()<151000){
            const FVector Forward(Lot.Out,0.),Side(Across,0.);
            const double Station=Lot.Lane-37.;
            const int32 Pieces=FMath::Clamp(FMath::CeilToInt(Lot.Opening/32.),3,10);
            for(int32 I=0;I<Pieces;++I){
                const double L=FMath::Lerp(-Lot.Opening,Lot.Opening,double(I)/Pieces);
                const double R=FMath::Lerp(-Lot.Opening,Lot.Opening,double(I+1)/Pieces);
                const auto A=Base(XY(L,Station))+Up*3.9,B=Base(XY(R,Station))+Up*3.9;
                if(FMath::Abs(B.Z-A.Z)>13.)continue;
                Panel(S.Finishes,A-Forward*8.,B-Forward*8.,B+Forward*8.,A+Forward*8.,Seal,true);
                for(int32 Rib=0;Rib<8;++Rib){
                    const auto V=FMath::Lerp(A,B,(Rib+.5)/8.)+Up*.28;
                    Panel(S.Finishes,V-Forward*7.4,V-Forward*7.4+Side*2.1,V+Forward*7.4+Side*2.1,V+Forward*7.4,Alloy,true);
                }
            }
        }
    }
    S.Phase=12;S.Cursor=S.Piece=0;
}
