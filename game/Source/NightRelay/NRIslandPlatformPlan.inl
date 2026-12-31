// Inferred island only: two numbered boarding sides of one named station,
// two distinct, continuous parallel running tracks and the same mapped layer.
struct FIslandPlan {
    FVector Rail,Along,Across;
    double Width=0.,End=0.,Rise=0.;
    int32 Grade=0;
    FString First,Second;
    bool Primary=false;
};
const auto IslandPlan=[&](){
    FIslandPlan Result;
    if(Tram||Row.Use!=TEXT("transit:rail")||Row.ExitNumber.IsEmpty()||Row.Label.IsEmpty())return Result;
    FVector Start;
    if(!LocalPosition(Row.Shape[0],Start))return Result;
    using FBoardRow=std::decay_t<decltype(Row)>;
    const FBoardRow* MateRow=nullptr;FVector OtherStart=FVector::ZeroVector;
    for(const auto& Peer:RoadFixtureRows){
        if(Peer.Id==Row.Id||Peer.Kind!=Fixture::GuideBoard||Peer.Use!=Row.Use||Peer.Label!=Row.Label||
           Peer.ExitNumber.IsEmpty()||Peer.ExitNumber==Row.ExitNumber||Peer.Shape.IsEmpty())continue;
        FVector PeerPoint;if(!LocalPosition(Peer.Shape[0],PeerPoint))continue;
        const double Dist=FVector::DistSquared2D(Start,PeerPoint);
        if(Dist<FMath::Square(570.)||Dist>FMath::Square(1650.))continue;
        if(MateRow)return Result; // Multiple possible platforms: do not invent a connection.
        MateRow=&Peer;OtherStart=PeerPoint;
    }
    if(!MateRow)return Result;
    Result.Primary=Row.Id.Compare(MateRow->Id)<0;
    if(!Result.Primary)Swap(Start,OtherStart);
    struct FIslandTrack {FVector P,Dir;double Dist2=0.,Rise=0.;int32 Grade=0;bool Found=false;};
    auto FindIslandTrack=[&](FVector Pos,double Search){
        FIslandTrack Best;Best.Dist2=FMath::Square(Search);
        for(const auto& Rail:RoadFixtureRows){
            if(Rail.Kind!=Fixture::Railway||Rail.bStreetRail||Rail.Grade<0||Rail.Shape.Num()<2)continue;
            for(int32 K=1;K<Rail.Shape.Num();++K){
                FVector RA,RB;
                if(!LocalPosition(Rail.Shape[K-1],RA)||!LocalPosition(Rail.Shape[K],RB))continue;
                const FVector Delta=(RB-RA).GetSafeNormal2D();
                if(Delta.IsNearlyZero())continue;
                const double T=FMath::Clamp(FVector::DotProduct(Pos-RA,Delta),0.,FVector::Dist2D(RA,RB));
                const FVector AtRail=RA+Delta*T;
                const double D2=FVector::DistSquared2D(Pos,AtRail);
                if(D2>Best.Dist2)continue;
                Best={AtRail,Delta,D2,Rail.Grade>0?100.*(Rail.MappedHeight>0.?Rail.MappedHeight:3.8+1.75*Rail.Grade):0.,Rail.Grade,true};
            }
        }
        return Best;
    };
    const auto NearRail=FindIslandTrack(Start,150.),FarRail=FindIslandTrack(OtherStart,150.);
    if(!NearRail.Found||!FarRail.Found||NearRail.Grade!=FarRail.Grade||FMath::Abs(NearRail.Rise-FarRail.Rise)>30.||
       FMath::Abs(FVector::DotProduct(NearRail.Dir,FarRail.Dir))<.975)return Result;
    const auto AlongRail=NearRail.Dir;
    auto AcrossRail=FVector::CrossProduct(Up,AlongRail);
    const auto Span=FarRail.P-NearRail.P;
    if(FVector::DotProduct(Span,AcrossRail)<0.)AcrossRail=-AcrossRail;
    const double Sep=FVector::DotProduct(Span,AcrossRail);
    if(Sep<570.||Sep>1650.||FMath::Abs(FVector::DotProduct(Span,AlongRail))>600.)return Result;
    const auto NearAnchor=NearRail.P+AlongRail*(FVector::DotProduct(Span,AlongRail)*.5);
    double LeastSep=Sep;
    for(double Distance:{-1170.,-585.,0.,585.,1170.}){
        const auto Q=NearAnchor+AlongRail*Distance;
        const auto L=FindIslandTrack(Q,66.),R=FindIslandTrack(Q+AcrossRail*Sep,75.);
        if(!L.Found||!R.Found||L.Grade!=NearRail.Grade||R.Grade!=NearRail.Grade||
           FMath::Abs(L.Rise-NearRail.Rise)>30.||FMath::Abs(R.Rise-NearRail.Rise)>30.||
           FMath::Abs(FVector::DotProduct(L.Dir,AlongRail))<.97||FMath::Abs(FVector::DotProduct(R.Dir,AlongRail))<.97)return Result;
        LeastSep=FMath::Min(LeastSep,FVector::DotProduct(R.P-Q,AcrossRail));
        // Reject an additional mapped running line in the interior.
        if(FindIslandTrack(Q+AcrossRail*(Sep*.5),Sep*.5-115.).Found)return Result;
    }
    if(LeastSep-370.<330.)return Result;
    Result.Rail=NearAnchor;Result.Along=AlongRail;Result.Across=AcrossRail;Result.Width=LeastSep-370.;
    Result.End=1170.;Result.Rise=NearRail.Rise;Result.Grade=NearRail.Grade;
    Result.First=Result.Primary?Row.ExitNumber:MateRow->ExitNumber;
    Result.Second=Result.Primary?MateRow->ExitNumber:Row.ExitNumber;
    return Result;
}();