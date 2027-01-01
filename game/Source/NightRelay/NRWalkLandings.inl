// Work from the accepted paint, not all candidate crossings. A landing is
// supported only by a continuous, finished sidewalk. No floating ground decal.
auto AddWarningPad=[&](const NRStreetFlow::FZone& Mark,FVector2D Tip,FVector2D Outward){
    if(Outward.IsNearlyZero()||(Tip-S.Origin).SizeSquared()>FMath::Square(NRStreets::Range))return;
    double RoadZ=Mark.Z,GapCm=0.;
    if(RoadZ>1.e11&&!S.PendingPavement.Sample(Tip,62.,RoadZ,GapCm))return;
    NRCorridorGraph::FState::FWalkHit Hit;
    bool Ready=false;
    for(double Offset:{26.,54.,91.,126.}){
        if(CorridorGraph.SampleWalk(Tip+Outward*Offset,RoadZ,Hit)&&FMath::Abs(Hit.Z-RoadZ)<62.){
            Ready=true;break;
        }
    }
    if(!Ready||!CorridorGraph.Sidewalks.IsValidIndex(Hit.Index))return;
    const auto& W=CorridorGraph.Sidewalks[Hit.Index];
    const auto Inside=FMath::Lerp(W.InA,W.InB,Hit.T);
    const auto Outside=FMath::Lerp(W.OutA,W.OutB,Hit.T);
    const auto N=(Outside-Inside).GetSafeNormal2D();
    const FVector Tangent(N.Y,-N.X,0.);
    const double Width=FVector::Dist2D(Inside,Outside);
    if(Width<90.||(FVector2D(N)|Outward)<.78||FVector::Dist2D(Inside,FVector(Tip,RoadZ))>115.)return;
    const auto Base=Inside+Tangent*((FVector(Tip,RoadZ)-Inside)|Tangent);
    const double Course=(Width+NRRoadRuntime::BedWidth(Width))*.5;
    const auto Center=Base+N*42.;
    for(const auto& Old:S.WarningPads)if(FVector::DistSquared2D(Old,Center)<FMath::Square(110.)&&
        FMath::Abs(Old.Z-Center.Z)<135.)return;
    // Fit each corner and its centre to the same grade. Stop rather than
    // covering a kerb return, stair, driveway, or an uncovered seam.
    auto Support=[&](double Along,double Side,FVector& P){
        P=Base+Tangent*Along+N*Side;
        NRCorridorGraph::FState::FWalkHit Spot;
        if(CorridorGraph.Driving.Occupied(FVector2D(P),P.Z,4.,127.)||
           !CorridorGraph.SampleWalk(FVector2D(P),P.Z,Spot)||
           FMath::Abs(Spot.Z-P.Z)>19.)return false;
        P.Z=Spot.Z+.53;
        return true;
    };
    auto Tile=[&](double X0,double X1,double Y0,double Y1,bool Dots){
        FVector A,B,C,D,M;
        if(!Support(X0,Y0,A)||!Support(X1,Y0,B)||!Support(X1,Y1,C)||!Support(X0,Y1,D)||
           !Support((X0+X1)*.5,(Y0+Y1)*.5,M)||FMath::Abs(M.Z-(A.Z+C.Z)*.5)>1.65)return false;
        auto& Target=S.Promenade;
        const int32 First=Target.V.Num();
        const auto Normal=FVector::CrossProduct(B-A,D-A).GetSafeNormal();
        if(Normal.Z<.85)return false;
        const FLinearColor Gold(.756f,.455f,.072f,Dots?.684f:.65f);
        const auto Put=[&](FVector P,double Along,double Side){
            const FVector2D UV=Dots?FVector2D((Along+150.)*.01,(Side-27.)*.01):
                FVector2D((Side-57.)*.01,-Along*.01);
            Target.Vertex(P,Normal,UV,Gold,Dots?Tangent:N);
        };
        Put(A,X0,Y0);Put(B,X1,Y0);Put(C,X1,Y1);Put(D,X0,Y1);
        Target.I.Append({First,First+2,First+1,First,First+3,First+2});
        return true;
    };
    if(!Tile(-30.,30.,27.,57.,true))return;
    S.WarningPads.Add(Center);
    for(double Sign:{-1.,1.}){
        for(double D=30.;D+30.<=FMath::Min(120.,Mark.Radius-5.);D+=30.){
            const double X=Sign>0.?D:-D-30.;
            if(!Tile(X,X+30.,27.,57.,true))break;
        }
    }
    if(Course>87.){
        const double End=Course-15.;
        for(double At=57.;At<End-.5;At+=30.)
            if(!Tile(-15.,15.,At,FMath::Min(At+30.,End),false))return;
        Tile(-15.,15.,End,End+30.,true);
    }
};
while(S.Piece<S.Flow.Claims.Num()&&S.WarningPads.Num()<192){
    if(FPlatformTime::Seconds()>Limit)return;
    const auto& Mark=S.Flow.Claims[S.Piece++];
    if(Mark.Use!=NRStreetFlow::EUse::Cross)continue;
    const auto N=(Mark.B-Mark.A).GetSafeNormal();
    AddWarningPad(Mark,Mark.A,-N);
    AddWarningPad(Mark,Mark.B,N);
}
