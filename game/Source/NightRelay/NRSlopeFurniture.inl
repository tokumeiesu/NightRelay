// Optional art for a surveyed ground way, never for bridge decks or a
// passage in the street index. None of this trim supplies vehicle collision.
auto DressBank=[&](const FActiveStreets::FJob& Job,FVector A,FVector B,FVector Out,int32 Hand,
                   double At0,double At1,double ViewDistance,bool Developed){
    const auto& Road=Job.Road;
    if(!RoadFormation||!RoadFormation->Source||Road.Deck||Road.Tube||Road.NonMotor||Road.Foot||
       Road.Width<3.05||ViewDistance>21200.||S.Mesh.V.Num()>=143000)return;
    const auto& Source=*RoadFormation->Source;
    const FVector Centre=(A+B)*.5;
    // Temporarily suppress bank retaining walls/guardrails near mapped river channels.
    for(const auto& Ch:Source.Channels){
        if(Centre.X>Ch.North+900.||Centre.X<Ch.South-900.)continue;
        const double V=FMath::Clamp((Ch.North-Centre.X)/FMath::Max(1.,Ch.North-Ch.South),0.,1.);
        if(Centre.Y>=FMath::Lerp(Ch.LeftN,Ch.LeftS,V)-900.&&Centre.Y<=FMath::Lerp(Ch.RightN,Ch.RightS,V)+900.)return;
    }
    const double EdgeZ=Terrain(FVector2D(Centre));
    const double Original=Source.Height(FVector2D(Centre));
    const double Delta=EdgeZ-Original;
    const double Look=Terrain(FVector2D(Centre+Out*650.))-EdgeZ;
    if(FMath::Abs(Delta)<42.||FMath::Abs(Look)<98.||Delta*Look>=0.)return;
    const bool Fill=Delta>0.;
    const double Toe=Fill?(Road.Fast?83.:64.):Road.Avenue&&Developed?452.:Developed?193.:133.;
    const double Crown=Toe+(Fill?43.:338.);
    const auto Way=(B-A).GetSafeNormal2D();
    if(Way.IsNearlyZero()||FMath::Abs(FVector::DotProduct(Way,Out))>.38)return;
    for(double U:{.035,.5,.965}){
        const auto Spot=FMath::Lerp(A,B,U);
        for(double Offset=Toe;Offset<=Crown+30.;Offset+=57.){
            const auto At=FVector2D(Spot+Out*Offset);
            const auto M=S.Sample(Job,At,49.);
            if(M.Blocked||M.Above||M.Tree||M.Curb||M.Walk||M.Fixture)return;
            for(const auto& G:S.Gateways)
                if(Distance(At,G.A,G.B)<G.Half+92.)return;
            for(const auto& Drive:S.DrivewayBreaks)
                if(Distance(At,Drive.Key,Drive.Value)<219.)return;
        }
    }
    auto Touch=[&](FVector P,double Offset,double Elevation){
        P+=Offset*Out;P.Z=Terrain(FVector2D(P))+Elevation;return P;
    };
    const bool Near=ViewDistance<8800.;
    const FVector L=Touch(A,Toe,-5.),R=Touch(B,Toe,-5.);
    if(FMath::Abs(L.Z-R.Z)>(R-L).Size2D()*.23+8.)return;
    if(Fill){
        if(Developed&&!Road.Fast&&Road.Urban)return;
        if(Touch(A,725.,0.).Z>L.Z-116.||Touch(B,725.,0.).Z>R.Z-116.)return;
        // Formed steel W rail, with the bright rib and shadow lip following
        // the installed grade rather than a horizontal world-space bar.
        const FLinearColor Steel(.284f,.304f,.306f,.8f),Shadow(.117f,.137f,.146f,.8f);
        const double Z[]={49.,54.,62.,68.,76.,81.},O[]={5.,0.,7.,0.,6.,8.};
        const int32 Folds=Near?5:1;
        for(int32 J=0;J<Folds;++J){
            const int32 K=Near?J+1:5;
            const FVector Low=Up*Z[J]+Out*O[J],High=Up*Z[K]+Out*O[K];
            Panel(S.Mesh,L+Low,R+Low,R+High,L+High,(J==1||J==3)?Shadow:Steel,Hand<0);
        }
        Panel(S.Mesh,L+Up*81.+Out*8.,R+Up*81.+Out*8.,R+Up*81.+Out*15.,L+Up*81.+Out*15.,Steel,Hand<0);
        Panel(S.Mesh,L+Up*49.+Out*10.,R+Up*49.+Out*10.,R+Up*81.+Out*10.,L+Up*81.+Out*10.,Shadow,Hand>0);
        const FLinearColor Cap(.31f,.34f,.36f,.8f);
        for(double T0:{0.,.5}){
            if(T0>.01&&(R-L).Size2D()<245.)continue;
            const FVector Foot=FMath::Lerp(L,R,T0)+Out*14.;
            Post(S.Mesh,Foot-Up*19.,5.5,98.,1.,Alloy,Near?8:5);
            if(T0<.01&&Near){
                Post(S.Mesh,Foot+Up*79.,2.7,12.,.95,Cap,6);
                Post(S.Mesh,Foot+Up*91.,4.,6.,1.,Reflector,8);
            }
        }
        return;
    }
    const FVector BackL=Touch(A,Crown,3.),BackR=Touch(B,Crown,3.);
    const double H0=BackL.Z-L.Z,H1=BackR.Z-R.Z;
    if(FMath::Min(H0,H1)<75.||FMath::Max(H0,H1)>630.||FMath::Abs(H0-H1)>123.)return;
    const FVector LipL=L+Out*FMath::Min(68.,.17*H0)+Up*(H0+9.);
    const FVector LipR=R+Out*FMath::Min(68.,.17*H1)+Up*(H1+9.);
    // A battered, coursed concrete face, sloped coping and a return buried
    // in the measured uphill ground. Close both ends at clipped driveways.
    const FLinearColor Blocks(.205f,.198f,.176f,.973f),Cap(.283f,.276f,.256f),SideTint(.147f,.143f,.131f,.973f);
    Panel(S.Mesh,L,R,LipR,LipL,Blocks,Hand<0);
    Panel(S.Mesh,LipL,LipR,BackR,BackL,SideTint,Hand<0);
    Panel(S.Mesh,BackL,BackR,BackR-Up*48.,BackL-Up*48.,SideTint,Hand<0);
    Panel(S.Mesh,L,LipL,BackL,BackL-Up*(H0+35.),SideTint,Hand<0);
    Panel(S.Mesh,R,LipR,BackR,BackR-Up*(H1+35.),SideTint,Hand>0);
    Beam(S.Mesh,LipL,LipR,Out*17.,7.,Cap,true);
    Beam(S.Mesh,L-Out*21.+Up*6.,R-Out*21.+Up*6.,Out*18.,4.,Reveal);
    Beam(S.Mesh,L-Out*42.+Up*5.,R-Out*42.+Up*5.,Out*4.,8.,Granite);
    if(Near){
        const FVector P=FMath::Lerp(L,LipL,.32)-Out*1.5;
        const FVector Q=FMath::Lerp(R,LipR,.32)-Out*1.5;
        const auto Weep=(P+Q)*.5;
        Panel(S.Mesh,Weep-Way*5.,Weep+Way*5.,Weep+Way*5.+Up*7.,Weep-Way*5.+Up*7.,Seal,Hand<0);
        const double Mile=FMath::Min(At0,At1);
        if(FMath::FloorToInt(Mile/7.5)!=FMath::FloorToInt(FMath::Max(At0,At1)/7.5))
            Beam(S.Mesh,L-Out*2.,LipL-Out*2.,Way*1.6,1.9,Reveal);
    }
    return;
};
