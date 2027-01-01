// Facing points back toward the arriving driver. Build each complete symbol
// in that driver's frame and clip its strokes to committed asphalt triangles.
if(!Bearing||Row.Label.Len()>7||Row.Label.IsEmpty())continue;
const FVector ForwardPaint=Row.Use==TEXT("paint:gore")?F:-F,LeftPaint=FVector::CrossProduct(Up,-ForwardPaint);
auto Stroke=[](std::vector<NRRoadPaint::Quad>& Group,const FVector& From,const FVector& To,double W0,double W1){
    const FVector N=FVector::CrossProduct(FVector::UpVector,To-From).GetSafeNormal2D();
    if(N.IsNearlyZero())return;
    const auto A=From-N*(W0*.5),B=From+N*(W0*.5),C=To-N*(W1*.5),D=To+N*(W1*.5);
    Group.push_back(NRRoadPaint::Quad{{{{A.X,A.Y},0.},{{B.X,B.Y},0.},{{C.X,C.Y},0.},{{D.X,D.Y},0.}}});
};
auto Install=[&](const std::vector<NRRoadPaint::Quad>& Group){
    if(Group.empty())return;
    if(NRPavementPaint::Project(CorridorGraph.Paved,Group,Porcelain,false,Data,.76))return;
    if(StreetScenery.IsValid()&&StreetScenery->Published)
        NRPavementPaint::Project(StreetScenery->Pavement,Group,Porcelain,false,Data,.76);
};
if(Row.Use==TEXT("paint:gore")){
    const double LengthCm=Row.MappedHeight*100.,HalfM=Row.StreetWidth*50.;
    // Taper both stripes at the nose. Keep an unpainted margin separating
    // the chevrons from the two outlines at every station.
    for(double Fraction:{1.,.78,.59}){
        const double Run=LengthCm*Fraction,EndHalf=HalfM*Fraction;
        if(Run<310.||EndHalf<51.)break;
        std::vector<NRRoadPaint::Quad> Stripes;
        for(const double SideSign:{-1.,1.})
            Stroke(Stripes,XY+LeftPaint*(SideSign*5.),XY+ForwardPaint*Run+LeftPaint*(SideSign*EndHalf),10.,13.);
        for(double D=180.;D<Run-18.;D+=145.){
            const double Space=EndHalf*D/Run-14.;if(Space<22.)continue;
            for(const double SideSign:{-1.,1.})
                Stroke(Stripes,XY+ForwardPaint*(D-Space*.75),XY+ForwardPaint*D+LeftPaint*(SideSign*Space),24.,24.);
        }
        if(Stripes.size()<4)continue;
        const int32 StartedAt=Data.I.Num();Install(Stripes);if(Data.I.Num()>StartedAt)break;
    }
}else{
    FFixtureSurface Lane;
    if(!ReadMatchedRoad(XY,F,0,false,Lane))continue;
    const int32 ApproachCount=Row.Label.Len();
    const int32 AllCount=Row.Lanes?int32(Row.Lanes):ApproachCount*(Row.Route==TEXT("one")?1:2);
    if(AllCount<ApproachCount)continue;
    const double FullWidth=Lane.Width*100.,Pitch=FullWidth/AllCount;
    if(Pitch<195.||Pitch>620.)continue;
    const double LeftEdge=Row.bLeft?FullWidth*.5:Pitch*ApproachCount-FullWidth*.5;
    const double ScaleY=FMath::Clamp((Pitch-58.)/193.,.67,1.);
    for(int32 StripeNo=0;StripeNo<ApproachCount;++StripeNo){
        const int32 Mask=Row.Label[StripeNo]-'0';if(Mask<1||Mask>7)continue;
        const FVector Anchor=FVector(Lane.Mid,Lane.Z)+LeftPaint*(LeftEdge-Pitch*(StripeNo+.5));
        std::vector<NRRoadPaint::Quad> Parts;Parts.reserve(10);
        auto P=[&](double X,double Y){return Anchor+ForwardPaint*X+LeftPaint*(Y*ScaleY);};
        Stroke(Parts,P(-157.,0.),P((Mask&2)?70.:0.,0.),16.,16.);
        if(Mask&2)Stroke(Parts,P(70.,0.),P(151.,0.),67.*ScaleY,1.);
        for(const double Handed:{-1.,1.})if(Mask&(Handed>0.?1:4)){
            Stroke(Parts,P(-13.,0.),P(17.,Handed*16.),16.,16.);
            Stroke(Parts,P(14.,Handed*12.),P(28.,Handed*34.),16.,16.);
            Stroke(Parts,P(27.,Handed*30.),P(27.,Handed*49.),16.,16.);
            Stroke(Parts,P(27.,Handed*48.),P(27.,Handed*100.),56.,1.);
        }
        Install(Parts);
    }
}
