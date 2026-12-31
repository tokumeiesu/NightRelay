void ANRGameMode::ReserveStreet(const FVector2D& A,const FVector2D& B,double Radius,double Walk){
    const double Len=(B-A).Size();
    if(!FMath::IsFinite(Len)||Len<4.||Len>500000.||!FMath::IsFinite(Radius)||!FMath::IsFinite(Walk)||
       Radius<16.||Radius>5000.)return;
    const int32 Index=GroundRoads.Add({A,B,Radius,FMath::Clamp(Walk,0.,700.)});
    const int32 Steps=FMath::Max(1,FMath::CeilToInt(Len/2300.));
    FIntPoint Last(MAX_int32,MAX_int32);
    for(int32 I=0;I<=Steps;++I){
        const auto P=FMath::Lerp(A,B,double(I)/Steps);
        const FIntPoint Key(FMath::FloorToInt(P.X/5000.),FMath::FloorToInt(P.Y/5000.));
        if(Key!=Last){GroundRoadCells.FindOrAdd(Key).Add(Index);Last=Key;}
    }
}
void ANRGameMode::IndexClearanceDecks(const TSharedPtr<FJsonObject>& Root){
    ClearanceDecks.Reset();ClearanceDeckCells.Reset();GroundRoads.Reset();GroundRoadCells.Reset();
    const TArray<TSharedPtr<FJsonValue>>* Rows=nullptr;
    TArray<TSharedPtr<FJsonValue>> Window;
    // Resolved bridges have absolute deck heights, including vertical curve
    // corrections and their actual outer walk width. Raw rows use DEM offsets.
    auto AddDeck=[&](FVector2D A,FVector2D B,double Half,double ZA,double ZB,
                     const TSharedPtr<FJsonValue>& Source,bool Absolute){
        const double Len=(A-B).Size();
        if(Len<5.||Len>500000.||!FMath::IsFinite(Len)||!FMath::IsFinite(ZA)||!FMath::IsFinite(ZB)||
           !FMath::IsFinite(Half)||Half<15.||Half>6500.)return;
        const int32 I=ClearanceDecks.Add({A,B,Half,ZA,ZB,Source,Absolute});
        const int32 Steps=FMath::Clamp(FMath::CeilToInt(Len/2300.),1,224);
        FIntPoint Last(MAX_int32,MAX_int32);
        for(int32 J=0;J<=Steps;++J){
            const auto P=FMath::Lerp(A,B,double(J)/Steps);
            const FIntPoint Cell(FMath::FloorToInt(P.X/5000.),FMath::FloorToInt(P.Y/5000.));
            if(Cell!=Last){ClearanceDeckCells.FindOrAdd(Cell).Add(I);Last=Cell;}
        }
    };
    if(Root.IsValid()){
        if(!Root->TryGetArrayField(TEXT("roads"),Rows)||!Rows||Rows->Num()>20000)return;
    }else{
        for(const auto& Tile:ObjectTiles)Window.Append(Tile.Value.Roads);
        Rows=&Window;
        for(const auto& Strip:CorridorGraph.SurfaceZones){
            if(Strip.bOverWater)AddDeck(Strip.A,Strip.B,Strip.HalfWidth,Strip.ZA,Strip.ZB,{},true);
            else ReserveStreet(Strip.A,Strip.B,Strip.HalfWidth,32.);
        }
        // A buried alignment only occupies the site at its open cuts.
        for(const auto& Page:BoreCuts)for(const auto& Cut:Page.Value)if(Cut.daylight){
            const auto Get=[&](int32 I){return FVector2D(Cut.p[I].x,Cut.p[I].y);};
            ReserveStreet((Get(0)+Get(3))*.5,(Get(1)+Get(2))*.5,
                FMath::Max((Get(0)-Get(3)).Size(),(Get(1)-Get(2)).Size())*.5,16.);
        }
    }
    for(const auto& R:*Rows){
        if(!Root.IsValid()&&CorridorGraph.OwnsRow(R.Get()))continue;
        const TSharedPtr<FJsonObject>* Obj=nullptr;if(!R.IsValid()||!R->TryGetObject(Obj)||!Obj||!Obj->IsValid())continue;
        const auto& O=**Obj;FString Kind,Proof,Approach,Class;double W=0.,H0=0.,H1=0.;FVector2D A,B;bool bBridge=false,bTunnel=false;
        O.TryGetStringField(TEXT("structure"),Kind);O.TryGetStringField(TEXT("bridgeEvidence"),Proof);O.TryGetStringField(TEXT("approachEvidence"),Approach);
        O.TryGetStringField(TEXT("class"),Class);O.TryGetBoolField(TEXT("bridge"),bBridge);O.TryGetBoolField(TEXT("tunnel"),bTunnel);
        const auto* VA=O.Values.Find(TEXT("a"));const auto* VB=O.Values.Find(TEXT("b"));
        if(!VA||!VB||!Point(*VA,A)||!Point(*VB,B)||!O.TryGetNumberField(TEXT("width"),W)||!FMath::IsFinite(W)||W<.55||W>30.)continue;
        const double Len=(A-B).Size();
        if(Len<10.||Len>500000.)continue;
        double Margin=0.,Shift=0.;
        if(!bTunnel&&Kind!=TEXT("footbridge")){
            NRRoadRuntime::FSpan Street;
            if(Street.Read(R)&&!Street.NonMotor&&!Street.Foot&&!Street.Tube){
                auto WalkWidth=[&](int32 Side){
                    return NRRoadCorridor::FootwayWidth(W,Street.Motorway,Street.Trunk,
                        Street.Avenue,Street.Urban,Street.WalkHint[Side]);
                };
                const double LeftW=WalkWidth(0),RightW=WalkWidth(1);
                Margin=(LeftW+RightW)*.5;
                Shift=(RightW-LeftW)*.5;
            }
        }
        const auto Dir=(B-A)/Len;
        const auto Offset=FVector2D(-Dir.Y,Dir.X)*Shift;
        if(!bBridge&&!bTunnel&&Kind.IsEmpty()&&Class!=TEXT("track")){
            const bool Walk=Class==TEXT("footway")||Class==TEXT("pedestrian")||Class==TEXT("path")||
                Class==TEXT("steps")||Class==TEXT("cycleway")||Class==TEXT("bridleway");
            const double Shoulder=Walk?15.:(Class==TEXT("motorway")||Class==TEXT("trunk")||
                Class==TEXT("primary")||Class==TEXT("secondary"))?110.:65.;
            ReserveStreet(A+Offset,B+Offset,W*50.+Margin,Margin>0.?25.:Shoulder);
        }
        if(Kind!=TEXT("bridge")&&Kind!=TEXT("footbridge"))continue;
        if(!O.TryGetNumberField(TEXT("riseA"),H0)||!O.TryGetNumberField(TEXT("riseB"),H1)||
           !FMath::IsFinite(H0)||!FMath::IsFinite(H1)||FMath::Min(H0,H1)<0.||FMath::Max(H0,H1)>80.)continue;
        AddDeck(A+Offset,B+Offset,W*50.+Margin,H0*100.,H1*100.,R,false);
    }
}
#include "NRBuildingSetback.inl"
bool ANRGameMode::BuildingCrossesDeck(const TArray<FVector2D>& Ring,double Base,double Top)const{
    if(Ring.Num()<3||Ring.Num()>256||ClearanceDeckCells.IsEmpty()||Top-Base<210.)return false;
    FVector2D Lo(1.e12,1.e12),Hi(-1.e12,-1.e12);
    for(const auto& V:Ring){Lo.X=FMath::Min(Lo.X,V.X);Lo.Y=FMath::Min(Lo.Y,V.Y);Hi.X=FMath::Max(Hi.X,V.X);Hi.Y=FMath::Max(Hi.Y,V.Y);}
    if((Hi-Lo).Size()>40000.)return false;
    auto Inside=[&](const FVector2D& P){
        if(P.X<Lo.X||P.X>Hi.X||P.Y<Lo.Y||P.Y>Hi.Y)return false;
        bool Hit=false;
        for(int32 J=0,I=Ring.Num()-1;J<Ring.Num();I=J++){
            const auto& A=Ring[I];const auto& B=Ring[J];
            if((A.Y>P.Y)!=(B.Y>P.Y)&&P.X<(B.X-A.X)*(P.Y-A.Y)/(B.Y-A.Y)+A.X)Hit=!Hit;
        }
        return Hit;
    };
    const FIntPoint Min(FMath::FloorToInt(Lo.X/5000.)-1,FMath::FloorToInt(Lo.Y/5000.)-1);
    const FIntPoint Max(FMath::FloorToInt(Hi.X/5000.)+1,FMath::FloorToInt(Hi.Y/5000.)+1);
    const FVector2D Mid=(Lo+Hi)*.5;
    const double RingRadius=(Hi-Lo).Size()*.5;
    TSet<int32,DefaultKeyFuncs<int32>,TInlineSetAllocator<32>> Seen;
    for(int32 Y=Min.Y;Y<=Max.Y;++Y)for(int32 X=Min.X;X<=Max.X;++X)if(const auto* Bucket=ClearanceDeckCells.Find({X,Y}))for(int32 Id:*Bucket){
        if(Seen.Contains(Id))continue;Seen.Add(Id);
        const auto& D=ClearanceDecks[Id];const auto Axis=(D.B-D.A).GetSafeNormal();const FVector2D Side(-Axis.Y,Axis.X);
        const double Length=(D.B-D.A).Size();
        const double T=FVector2D::DotProduct(Mid-D.A,Axis);
        const double Pad=RingRadius+D.Width;
        if(T+Pad<0.||T-Pad>Length||FMath::Abs(FVector2D::DotProduct(Mid-D.A,Side))>Pad)continue;
        const double Start=FMath::Max(0.,T-Pad),End=FMath::Min(Length,T+Pad);
        const int32 Steps=FMath::Clamp(FMath::CeilToInt((End-Start)/100.),1,400);int32 Count=0;
        for(int32 S0=0;S0<=Steps;++S0){
            const double F=FMath::Lerp(Start,End,double(S0)/Steps)/Length;const auto C=FMath::Lerp(D.A,D.B,F);
            const auto Plus=C+Side*D.Width*.64,Minus=C-Side*D.Width*.64;
            const auto InBounds=[&](const FVector2D& P){return P.X>=Lo.X&&P.X<=Hi.X&&P.Y>=Lo.Y&&P.Y<=Hi.Y;};
#if !UE_BUILD_SHIPPING
            if(!bCityLoadReference)
#endif
            if(!InBounds(C)&&!InBounds(Plus)&&!InBounds(Minus)){Count=0;continue;}
#if !UE_BUILD_SHIPPING
            if(bCityLoadAudit)++CityDeckTerrainProbes;
#endif
            const double Datum=FMath::Lerp(D.RiseA,D.RiseB,F);
            const double Z=D.WorldZ?Datum:Viaducts.Level(D.Source.Pin().Get(),F,GroundHeight(C.X,C.Y)+Datum);
            if(Z>Base+100.&&Top>Z-35.&&(Inside(C)||Inside(Plus)||Inside(Minus))){
                if(++Count>=2)return true;
            }else Count=0;
        }
    }
    return false;
}
