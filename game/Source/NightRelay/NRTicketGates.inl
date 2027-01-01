// Place the fare line across the approach, leaving walkable lanes and a
// wider passage beside the platform edge. The equipment is cosmetic.
const double GatesX=HasWalkThroughHall?HallX:-End*.79;
const int32 GateCount=Width>400.?4:3;
const double Pitch=(Width-131.)/(GateCount-1);
Block(GatesX,Width*.5,.1,284.,Width-13.,.9,TileTone);
for(int32 I=0;I<GateCount;++I){
    const double Y=108.+I*Pitch;
    Block(GatesX,Y,1.,142.,27.,7.,Graphite);
    Block(GatesX,Y,8.,136.,27.,76.,Steel);
    Block(GatesX,Y,84.,148.,29.,12.,Rim);
    Block(GatesX+4.,Y,96.,77.,24.,3.,Anodized);
    for(double D:{-1.,1.}){
        const double X=GatesX+D*69.;
        Block(X,Y,14.,5.,25.,63.,Pale);
        Block(X+D*3.,Y,45.,2.,21.,22.,Rim);
        Block(X-D*14.,Y,96.,24.,23.,3.,IC);
        Block(X-D*14.,Y,99.,13.,14.,1.,Lamp);
        Block(X-D*14.,Y,100.,10.,11.,.6,IC);
        const auto Face=At(X+D*4.4,Y,56.);
        const bool Enter=I!=GateCount-1;
        const bool Open=D<0.?Enter:!Enter;
        if(Open){
            for(double K:{-1.,1.})Pipe(Face,Face+S*6.+Up*(5.*K),1.35,SignalGreen);
            Pipe(Face,Face-S*7.,1.25,SignalGreen);
        }else Block(X+D*4.,Y,54.,2.,14.,4.,FLinearColor(.82f,.029f,.018f));
    }
    if(I>0){
        Block(GatesX,Y-16.,37.,16.,7.,36.,Rim);
        Block(GatesX,Y-Pitch*.5,1.,202.,13.,1.,Safety);
    }
}
const FVector Info=At(GatesX,Width*.5,241.);
const auto SignFace=-F;
BoardFace(Info,SignFace,Width-46.,83.,Rim);
Letter(Info+SignFace*2.+Up*19.,SignFace,Row.Label,Width-60.,23.);
const FString Lower=Row.StopLink.Destination.IsEmpty()?Row.Secondary:Row.StopLink.Destination;
if(!Lower.IsEmpty())Letter(Info+SignFace*2.-Up*15.,SignFace,Lower,Width-65.,18.,FColor(113,241,174));
BoardFace(Info+F*12.,F,Width-46.,83.,Enamel);
Letter(Info+F*14.,F,TEXT("EXIT"),163.,26.,FColor(255,213,77));
for(double D:{-1.,1.}){
    Pipe(Info+S*(D*Width*.34)+Up*40.,At(GatesX,Width*(.5+D*.34),H),3.,Frame);
    Block(GatesX,Width*.5+D*(Width*.5-7.),0.,304.,14.,H,Anodized);
    Block(GatesX,Width*.5+D*(Width*.5-8.),40.,304.,16.,118.,Pale);
}
