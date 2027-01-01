if(!Bearing)continue;
FFixtureSurface Carrier;
const bool Found=ReadMatchedRoad(XY,F,Row.Grade,false,Carrier);
if(!Found){
    if(Row.Grade>0||!TerrainAt(XY,G))continue;
    G.Z+=6.;
}else{
    const FVector Center(Carrier.Mid,Carrier.Z);
    if(Row.Grade>0){
        if(!DeckGround(Center,Row.Grade,Row.Bearing,G))continue;
    }else G=Center;
}
if(!UpperDeckClear(G,645.))continue;
// Only use a pair of adjacent islands on the outside when the map
// describes a single toll point spanning several through lanes.
const double W=Found?FMath::Clamp(Carrier.Width*100.,345.,2800.):366.;
const int32 Lanes=FMath::Clamp(int32(Row.Lanes),1,FMath::Min(8,FMath::Max(1,FMath::FloorToInt(W/305.))));
const double Span=W/Lanes;
const FLinearColor Violet(.228f,.098f,.592f),White(.771f,.795f,.773f),Vermilion(.58f,.044f,.023f),
    Booth(.17f,.33f,.31f),Window(.029f,.093f,.119f);
const double Edge=W*.5+41.;
for(double Hand:{-1.,1.}){
    const auto Side=G+S*(Edge*Hand);
    Piece(Side,F,S,39.,42.,521.,Anodized);
    Pipe(Side+F*28.,Side+F*28.+Up*502.,6.,Steel);
    if(Row.bGantry)continue;
    Piece(Side,F,S,815.,79.,37.,Concrete);
    for(double Near:{-1.,1.}){
        const auto Tip=Side+F*(Near*352.);
        for(int Band=0;Band<5;++Band)
            Piece(Tip+Up*(Band*14.),F,S,113.,78.,14.,Band%2?Vermilion:White);
        for(int Band=0;Band<7;++Band)
            Piece(Tip+Up*(70.+Band*22.),F,S,11.,11.,22.,Band%2?Graphite:FLinearColor(.84f,.52f,.027f));
    }
    const auto H=Side-F*138.+Up*37.;
    Piece(H,F,S,202.,81.,110.,Booth);
    Piece(H+Up*110.,F,S,198.,79.,99.,Window);
    Piece(H+Up*209.,F,S,219.,88.,19.,White);
    for(double End:{-1.,1.}){
        Piece(H+F*(End*96.)+Up*110.,F,S,7.,82.,104.,Steel);
        Piece(H+S*(End*40.)+Up*110.,F,S,9.,6.,104.,Steel);
    }
    const auto Terminal=Side+F*101.+Up*37.;
    Piece(Terminal,F,S,58.,58.,147.,Booth);
    Piece(Terminal+F*30.+Up*56.,F,S,5.,49.,76.,Graphite);
    for(int I=0;I<4;++I)Piece(Terminal+F*33.+Up*(70.+15.*I),F,S,3.,30.,4.,Steel);
}
Piece(G+Up*493.,F,S,Row.bGantry?69.:630.,W+167.,28.,Anodized);
if(!Row.bGantry){
    Piece(G+Up*521.,F,S,662.,W+193.,11.,White);
    for(int I=-4;I<=4;++I)Piece(G+F*(I*68.)+Up*482.,F,S,10.,W+91.,11.,Steel);
    Piece(G+F*305.+Up*491.,F,S,31.,W+166.,83.,Steel);
    for(int I=0;I<6;++I)Piece(G+F*322.+Up*(499.+12.*I),F,S,4.,W+160.,3.,Anodized);
}
if(!Row.Label.IsEmpty()&&!Row.bGantry){
    const auto NamePlate=G+F*247.+Up*611.;
    const double SignWidth=FMath::Min(406.,W*.86);
    for(double Hand:{-1.,1.})Pipe(NamePlate-F*12.+S*(Hand*SignWidth*.34)-Up*90.,
        NamePlate-F*12.+S*(Hand*SignWidth*.34),5.,Steel);
    BoardFace(NamePlate,F,SignWidth,69.,MotorGreen);
    Letter(NamePlate+F*2.,F,Row.Label,SignWidth-26.,31.);
}
for(int J=0;J<Lanes;++J){
    const auto C=G+S*((J+.5)*Span-W*.5);
    for(double Hand:{1.,-1.}){
        if(Hand<0.&&!Row.bBidirectionalToll)continue;
        const auto N=F*Hand;
        const auto Sign=C+N*(Row.bGantry?59.:337.)+Up*534.;
        const double Size=FMath::Min(265.,Span*.83);
        if(Row.Detail==1){
            for(double Side:{-1.,1.}){
                const auto B=Sign+S*(Hand*Side*Size*.251);
                BoardFace(B,N,Size*.49,61.,Side>0.?Violet:MotorGreen);
                Letter(B+N*2.,N,Side>0.?TEXT("ETC"):TEXT("一般"),Size*.435,26.);
            }
        }else{
            BoardFace(Sign,N,Size,61.,Row.Detail?Violet:Graphite);
            Letter(Sign+N*2.,N,Row.Detail?TEXT("ETC 専用"):TEXT("TOLL"),Size*.9,30.);
        }
        for(double Side:{-1.,1.}){
            const auto Sensor=Sign+S*(Span*.27*Side)-Up*72.-N*30.;
            Piece(Sensor,N,S,41.,39.,23.,Graphite);
            Piece(Sensor+N*22.+Up*3.,N,S,5.,24.,15.,Window);
        }
    }
}

