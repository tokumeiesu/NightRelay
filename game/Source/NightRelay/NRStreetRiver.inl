// Streamed surface water centre lines supplement the regional polygons.
// Section edges follow a bounded miter. Sample the DEM across the entire
// width so a high bank cannot lift the river into a sloping sheet.
if(S.Phase==6){
    while(S.Cursor<S.Rivers.Num()&&S.Stream.V.Num()<46000){
        if(FPlatformTime::Seconds()>Limit)return;
        const int32 Index=S.Rivers[S.Cursor];
        if(!RoadFixtureRows.IsValidIndex(Index)||(RoadFixtureRows[Index].Use!=TEXT("river")&&RoadFixtureRows[Index].Use!=TEXT("reservoir"))){
            ++S.Cursor;S.Piece=0;continue;
        }
        const auto& Row=RoadFixtureRows[Index];
        const bool IsBasin=Row.Use==TEXT("reservoir");
        const double PoolZ=(Row.HydroLevel-ReferenceHeight)*100.;
        const double Radius=FMath::Clamp(Row.MappedHeight*50.,20.,12000.);
        const int32 Segment=S.Piece+1;
        if(!Row.Shape.IsValidIndex(Segment)){++S.Cursor;S.Piece=0;continue;}
        ++S.Piece;
        FVector PA,PB;
        if(!LocalPosition(Row.Shape[Segment-1],PA)||!LocalPosition(Row.Shape[Segment],PB))continue;
        const FVector2D A(PA),B(PB);
        if(Distance(S.Origin,A,B)>Range+Radius)continue;
        const double Length=(B-A).Size();
        if(Length<8.||Length>400000.)continue;
        const auto Axis=(B-A)/Length;
        const auto Right=FVector2D(-Axis.Y,Axis.X);
        auto Miter=[&](int32 At,int32 Next){
            FVector P,Q;
            if(!Row.Shape.IsValidIndex(Next)||!LocalPosition(Row.Shape[At],P)||!LocalPosition(Row.Shape[Next],Q))return Right;
            const auto D=FVector2D(Next>At?Q-P:P-Q).GetSafeNormal();
            const auto N=(Right+FVector2D(-D.Y,D.X)).GetSafeNormal();
            const double K=FVector2D::DotProduct(N,Right);
            return K<.58?Right:N/K;
        };
        const auto J0=Miter(Segment-1,Segment-2),J1=Miter(Segment,Segment+1);
        const int Steps=FMath::Clamp(FMath::CeilToInt(Length/475.),1,960);
        const double Closest=TAlong(S.Origin,A,B),Halo=(Range+Radius+700.)/Length;
        const int First=FMath::Clamp(FMath::FloorToInt((Closest-Halo)*Steps),0,Steps);
        const int Last=FMath::Clamp(FMath::CeilToInt((Closest+Halo)*Steps),0,Steps);
        const int Across=FMath::Clamp(FMath::CeilToInt(Radius/215.),2,28);
        TArray<FVector,TInlineAllocator<32>> Previous,Current;
        for(int I=First;I<=Last&&S.Stream.V.Num()<46000;++I){
            const double T=double(I)/Steps;
            const auto P=FMath::Lerp(A,B,T),N=FMath::Lerp(J0,J1,T);
            if((P-S.Origin).Size()>Range+Radius){Previous.Reset();continue;}
            Current.Reset();
            const double Floor=Terrain(P);
            for(int J=0;J<=Across;++J){
                const auto Loc=P+N*((2.*J/Across-1.)*Radius);
                const double BedZ=Terrain(Loc);
                const double Level=IsBasin&&PoolZ>BedZ&&PoolZ-BedZ<300.?PoolZ:BedZ;
                Current.Add(FVector(Loc,Level+3.7));
            }
            if(Previous.Num()==Current.Num()){
                for(int J=1;J<Current.Num();++J){
                    const auto& L0=Previous[J-1];const auto& L1=Current[J-1];
                    const auto& R0=Previous[J];const auto& R1=Current[J];
                    const FVector2D Mid((L0+L1+R0+R1)*.25);
                    if(FMath::Max(L1.Z,R1.Z)>Floor+(IsBasin?314.:79.)||FMath::Abs(R1.Z-L1.Z)>65.)continue;
                    if(IsBasin){
                        double BasinZ=0.;
                        if(PublishedWaterLevel(FVector(Mid,Floor),BasinZ,true))continue;
                    }else if(Radius>=200.&&TileWidth>0&&RegionSize>0.){
                        const double TSpan=RegionSize*100./TileWidth;
                        const int32 MX=FMath::FloorToInt(Mid.Y/TSpan+TileWidth*.5),MY=FMath::FloorToInt(-Mid.X/TSpan+TileWidth*.5);
                        if(MX>=0&&MX<TileWidth&&MY>=0&&MY<TileWidth&&(RiverBedsApplied.Contains(MY*TileWidth+MX)))continue;
                    }
                    bool Obstructed=false;
                    if(const auto* List=S.Spatial.Find(CellOf(Mid)))for(int32 Key:*List){
                        const auto& O=S.Shapes[Key];
                        if(O.Kind==EStop::Building&&FBox2D(O.A,O.B).IsInsideOrOn(Mid))Obstructed=true;
                        if(O.Kind==EStop::Way&&Distance(Mid,O.A,O.B)<O.Radius+18.)Obstructed=true;
                        if(Obstructed)break;
                    }
                    if(Obstructed)continue;
                    const int32 Base=S.Stream.V.Num();
                    for(const auto& Q:{L0,L1,R1,R0}){
                        const double Shore=IsBasin?1.:FMath::Clamp((Radius-FMath::Abs(FVector2D::DotProduct(FVector2D(Q)-A,Right)))/165.,0.,1.);
                        S.Stream.Vertex(Q,FVector::UpVector,FVector2D(Q.Y*.001,Q.X*.001),
                            FLinearColor(.024f,.09f,.072f,float(Shore)),FVector::RightVector);
                    }
                    S.Stream.I.Append({Base,Base+2,Base+1,Base,Base+3,Base+2});
                }
            }
            Swap(Previous,Current);
        }
    }
    S.Phase=7;S.Cursor=S.Piece=0;
}
