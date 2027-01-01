// Only the exposed, outer verge of an admitted ground walk is plantable.
// This is a separate budget: a tree-lined avenue cannot starve the road mesh,
// zebra markings or fixtures. Roll it forward over the usual scenery frames.
auto AddStreetTree=[&](FVector P,double Height,double Width,uint32 Key){
    S.Plants.Tree(P,Height,Width,Key);
    // Low-sided trunk collision only. The visible trunk comes from the scene.
    const FVector Z(0,0,FMath::Min(253.,Height*.6));
    const double Radius=FMath::Clamp(Height*.018,8.,17.);
    for(int32 K=0;K<6;K++){
        const FVector L=FRotator(0,60.*K,0).Vector()*Radius,R=FRotator(0,60.*(K+1),0).Vector()*Radius;
        Panel(S.SolidTrunks,P+L,P+R,P+R+Z,P+L+Z,FLinearColor::White);
    }
};
auto PlantGroundWalk=[&](const NRCorridorGraph::FState::FWalkStrip& W){
    auto& Greenery=S.Promenade;
    const auto FreeBed=[&](FVector P,double Margin){
        const FVector2D XY(P);
        if(CorridorGraph.Driving.InMedian(XY,P.Z,12.)||CorridorGraph.Driving.Occupied(XY,P.Z,9.,120.))return false;
        if(const auto* List=S.Spatial.Find(CellOf(XY)))for(const int32 Id:*List){
            const auto& O=S.Shapes[Id];
            if(O.Kind==EStop::Building){
                if(S.InBuilding(O,XY,Margin))return false;
                continue;
            }
            if(O.Kind==EStop::Way||O.Kind==EStop::Walk||O.Kind==EStop::Curb||O.Kind==EStop::Green)continue;
            if(O.Kind==EStop::Deck&&!O.bLowDeck)continue;
            const double Extra=O.Kind==EStop::Crossing?275.:O.Kind==EStop::Traffic?85.:12.;
            if(Distance(XY,O.A,O.B)<=O.Radius+Margin+Extra)return false;
        }
        for(const auto& Gate:S.Gateways)if(Distance(XY,Gate.A,Gate.B)<Gate.Half+Margin+28.)return false;
        for(const auto& Pnt:S.KerbOpenings)if(FVector::DistSquared2D(Pnt,P)<FMath::Square(268.+Margin)&&FMath::Abs(P.Z-Pnt.Z)<200.)return false;
        return true;
    };
    if(W.Bridge||!W.Plant||Greenery.V.Num()>=122000)return;
    const FVector OA=(W.OutA-W.InA).GetSafeNormal2D(),OB=(W.OutB-W.InB).GetSafeNormal2D();
    const double Bed=NRRoadRuntime::BedWidth(FMath::Min(FVector::Dist2D(W.OutA,W.InA),FVector::Dist2D(W.OutB,W.InB)));
    if(Bed<55.)return;
    const FVector P=W.InA+OA*(Bed*.5+8.),Q=W.InB+OB*(Bed*.5+8.);
    const FVector Axis=(Q-P).GetSafeNormal2D();
    const double Len=FVector::Dist2D(P,Q),Dist=(FVector2D((P+Q)*.5)-S.Origin).Size();
    if(Len<24.||Len>2500.||Dist>18000.)return;
    const double UMin=FMath::Min(W.U0,W.U1),UMax=FMath::Max(W.U0,W.U1);
    const int32 Side=(FVector::CrossProduct(Axis,OA).Z>0.)?1:-1;
    const double Phase=Side>0?3.35:8.2;
    const double Station=FMath::CeilToDouble((UMin-Phase)/10.8)*10.8+Phase;
    const double TreeT=FMath::Abs(W.U1-W.U0)<.001?0.:(Station-W.U0)/(W.U1-W.U0);
    const FVector Tree=FMath::Lerp(P,Q,FMath::Clamp(TreeT,0.,1.));
    const bool TreeHere=Station>=UMin&&Station<UMax&&Bed>=65.&&FreeBed(Tree,110.)&&
        S.ClearSite(Tree,480.)&&Dist<15900.;
    if(TreeHere){
        const double V=.5+.5*FMath::Sin(Tree.X*.011+Tree.Y*.019);
        AddStreetTree(Tree+Up*2.,555.+V*194.,359.+V*97.,GetTypeHash(Tree));
        S.Placed.Add(Tree);
    }
    const int32 N=FMath::Clamp(FMath::CeilToInt(Len/(Dist<6400.?105.:225.)),1,16);
    for(int32 J=0;J<N;++J){
        const double T0=double(J)/N,T1=double(J+1)/N;
        const FVector A=FMath::Lerp(P,Q,T0),B=FMath::Lerp(P,Q,T1),Mid=(A+B)*.5;
        if(!FreeBed(Mid,34.)||!FreeBed(A,18.)||!FreeBed(B,18.))continue;
        const FVector Out0=FMath::Lerp(OA,OB,T0).GetSafeNormal2D(),Out1=FMath::Lerp(OA,OB,T1).GetSafeNormal2D();
        const FVector Out=(Out0+Out1).GetSafeNormal2D();
        const double R=Bed*.5-9.;
        auto Part=[&](FVector L,FVector H,FVector Y,FVector X,FLinearColor Color,bool Flip=false){
            Panel(Greenery,L,H,Y,X,Color,Flip!=(Side<0));
        };
        const FLinearColor Soil(.073f,.042f,.021f,.2f),Kerb(.274f,.272f,.256f,.516f);
        Part(A-Out0*R+Up*2.,B-Out1*R+Up*2.,B+Out1*R+Up*2.,A+Out0*R+Up*2.,Soil);
        const FVector RimA=A+Out0*R,RimB=B+Out1*R;
        Part(RimA+Up*7.,RimB+Up*7.,RimB+Out1*9.+Up*7.,RimA+Out0*9.+Up*7.,Kerb);
        Part(RimA+Out0*9.,RimB+Out1*9.,RimB+Out1*9.+Up*7.,RimA+Out0*9.+Up*7.,Kerb,true);
        if(TreeHere&&FVector::Dist2D(Tree,Mid)<Len/N*.5+15.)continue;
        const uint32 Seed=GetTypeHash(Mid);
        S.Plants.Hedge(A+Up*3.,B+Up*3.,2.*R-2.,62.+double(Seed%8u),Seed);
        if(Dist<8200.&&Seed%3u==0)S.Plants.Add(ENRPlant::Ophiopogon,Mid+Out*(R*.63),27.,27.,21.,Seed%360u,Seed);
    }
};
if(S.Phase==38){
    while(S.Cursor<S.WalkJobs.Num()&&S.Promenade.V.Num()<122000){
        if(FPlatformTime::Seconds()>Limit)return;
        const int32 Id=S.WalkJobs[S.Cursor++];
        if(CorridorGraph.Sidewalks.IsValidIndex(Id))PlantGroundWalk(CorridorGraph.Sidewalks[Id]);
    }
    S.WalkJobs.Reset();
    S.Phase=6;S.Cursor=S.Piece=0;
}
