const bool Japan=Row.Country==1,NorthAmerica=Row.Country==2,EastAsia=Row.Country==3;
const bool Horizontal=Row.Layout?Row.Layout==1:Japan||EastAsia;
const bool Overhang=Row.bCantilever;
const double CenterHeight=Overhang?(Horizontal?552.:582.):316.;
const double Reach=Overhang?FMath::Clamp(FVector::Dist2D(G,Mate)*.69,162.,427.):39.;
const FVector TowardLane=-S*PostHand;
const FVector Center=G+TowardLane*Reach+Up*CenterHeight;
const FLinearColor Galvanized(.304f,.327f,.341f),Casing=Japan?FLinearColor(.416f,.438f,.44f):
    NorthAmerica?FLinearColor(.67f,.329f,.036f):FLinearColor(.038f,.045f,.047f);
const FLinearColor Pole=Row.Country==4?Graphite:Galvanized;
const double Radius=Overhang?10.4:7.;
Piece(G-Up*6.,F,S,38.,37.,12.,Concrete);
Pipe(G,G+Up*41.,Radius+3.,Pole);
Pipe(G+Up*41.,G+Up*(CenterHeight+53.),Radius,Pole);
for(double H:{47.,169.,CenterHeight-26.,CenterHeight+25.})ClampRing(G,Radius,H);
const FVector Hub=G+Up*CenterHeight-F*7.;
const FVector Arm=Hub+TowardLane*Reach;
Pipe(Hub,Arm,Overhang?6.8:4.5,Galvanized);
if(Overhang){
    Pipe(Hub+Up*44.,Hub+TowardLane*(Reach*.69),3.5,Galvanized);
    Pipe(Arm-Up*20.,Arm+Up*18.,4.3,Steel);
    Pipe(Hub-Up*17.,Hub+TowardLane*49.,4.1,Steel);
    Piece(G+F*12.+Up*104.,F,S,19.,25.,46.,Anodized);
    Piece(G+F*22.+Up*108.,F,S,2.,20.,37.,Steel);
    Pipe(G+F*11.+Up*148.,G+F*11.+Up*303.,1.5,Anodized);
}
const double RadiusLens=Overhang?14.:11.,Pitch=RadiusLens*2.+7.;
const double W=(Horizontal?3.:1.)*Pitch+4.,H=(Horizontal?1.:3.)*Pitch+4.;
if(NorthAmerica||Row.Country==4||Row.Country==5){
    Piece(Center-Up*(H*.5+6.),F,S,6.,W+12.,H+12.,Row.Country==4?Porcelain:Graphite);
    Piece(Center+F*4.-Up*(H*.5+4.),F,S,3.,W+8.,H+8.,Graphite);
}
Piece(Center+F*4.-Up*(H*.5),F,S,18.,W,H,Casing);
Piece(Center+F*14.-Up*(H*.5-2.),F,S,4.,W-4.,H-4.,Graphite);
// Share each approach's phase with the stop-distance solver. The LEDs are
// one material section for the batch, with no per-pole tick or point lights.
const bool SecondGroup=NRSignal::Second(F);
if(DiodeMaterial)NextSignals.Add(Mate,F,G);
auto Display=[&](FVector P,FVector Facing,int32 Lamp,double Radius,bool Walk){
    const auto Axis=FVector::CrossProduct(Up,Facing);
    const FLinearColor Code(Lamp*.5f,SecondGroup?1.f:0.f,Walk?1.f:0.f,1.f);
    const int32 Count=Walk?4:18;
    const int32 K=Diodes.V.Num();
    Diodes.Vertex(P,Facing,{.5,.5},Code,Axis);
    for(int I=0;I<=Count;++I){
        const auto Theta=UE_DOUBLE_PI*2.*I/Count+(Walk?.25*UE_DOUBLE_PI:0.);
        const double U=FMath::Cos(Theta)*(Walk?1.41421356:1.),V=FMath::Sin(Theta)*(Walk?1.41421356:1.);
        Diodes.Vertex(P+(Axis*U+Up*V)*Radius,Facing,{.5+.5*U,.5-.5*V},Code,Axis);
        if(I)Diodes.I.Append({K,K+I+1,K+I});
    }
};
const FLinearColor Filters[]={FLinearColor(.53f,.024f,.019f),FLinearColor(.286f,.097f,.009f),FLinearColor(.007f,.202f,.132f)};
for(int J=0;J<3;++J){
    const double Offset=(J-1)*Pitch;
    const FVector Axis=Horizontal?S*(Japan?1.:-1.):-Up;
    const auto Eye=Center+F*17.+Axis*Offset;
    Lens(Eye,F,RadiusLens,DiodeMaterial?Filters[J]*.085f:Filters[J],Japan?26.:19.);
    if(DiodeMaterial)Display(Eye+F*2.92,F,J,RadiusLens*.945,false);
    Piece(Eye-F*12.-Up*(Pitch*.5+1.),F,S,10.,8.,2.,Steel);
}
if(Row.bPedestrian){
    // The crossing is across the road. Its two-aspect unit faces walkers,
    // independently of the vehicle signal's orientation.
    const FVector N=TowardLane,X=FVector::CrossProduct(Up,N);
    const auto Box=G+N*25.+Up*241.;
    Piece(Box-Up*30.,N,X,22.,32.,60.,Japan?Casing:Graphite);
    for(int J=0;J<2;++J){
        const auto Eye=Box+N*12.+Up*(J==0?14.:-14.);
        const auto Tint=Filters[J*2];
        Piece(Eye-Up*12.,N,X,4.,24.,24.,FLinearColor(.011f,.016f,.019f));
        Piece(Eye+N*6.+Up*12.,N,X,19.,27.,1.6,Graphite);
        const auto Origin=Eye+N*3.;
        if(DiodeMaterial){Display(Origin,N,J*2,11.3,true);continue;}
        Plate(Origin+Up*7.,X,8,4.4,4.4,0.,Tint);
        Pipe(Origin+Up*4.,Origin-Up*2.,1.55,Tint);
        for(double Hand:{-1.,1.}){
            Pipe(Origin-Up*2.,Origin+X*(Hand*(J?5.:1.7))-Up*9.,1.,Tint);
            Pipe(Origin+Up*3.,Origin+X*(Hand*(J?6.:3.))-Up*2.,.91,Tint);
        }
    }
    if(Row.bCallButton){
        const auto Call=G+N*14.+Up*107.;
        Piece(Call-Up*13.,N,X,14.,16.,26.,FLinearColor(.78f,.48f,.035f));
        Plate(Call+N*8.,X,12,8.,8.,0.,Graphite);
    }
}
