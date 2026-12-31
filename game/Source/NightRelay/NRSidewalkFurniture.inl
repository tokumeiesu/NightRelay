if(!FindStreetSite(Row,XY,F,G,true,false,false,false,PostHand,Mate))continue;
S=FVector::CrossProduct(Up,F);
const auto Front=-S*PostHand,Across=FVector::CrossProduct(Up,Front);
const auto At=[&](double X,double Y,double Z){return G+Front*X+Across*Y+Up*Z;};
auto BoxAt=[&](double X,double Y,double Z,double L,double W,double H,FLinearColor Shade){
    Piece(At(X,Y,Z),Front,Across,L,W,H,Shade);
};
const bool JP=Row.RegionCode==TEXT("JP"),UK=Row.RegionCode==TEXT("GB"),US=Row.RegionCode==TEXT("US");
const auto Scarlet=NRCityArchitecture::Color(0xbc2524),Gold=NRCityArchitecture::Color(0xe8b638);
const auto Paint=UK||JP?Scarlet:US?Enamel:Row.RegionCode==TEXT("DE")||Row.RegionCode==TEXT("FR")?Gold:MotorGreen;
if(Row.Use==TEXT("street:post")){
    if(UK){
        Pipe(At(0,0,-4),At(0,0,16),29.,Graphite);Pipe(At(0,0,15),At(0,0,127),25.,Paint);
        Pipe(At(0,0,124),At(0,0,132),30.,Paint);Plate(At(24,0,95),Across,14,24.,21.,0.,Graphite);
        BoxAt(0,0,131,43,43,6,Paint);
    }else{
        if(US)for(double D:{-1.,1.})BoxAt(0,23.*D,-8,43,6,39,Paint);
        else BoxAt(0,0,-8,16,16,75,Anodized);
        BoxAt(0,0,US?28:63,48,61,US?86:57,Paint);BoxAt(0,0,114,53,65,8,Paint);
        BoxAt(24.5,0,101,2,47,7,Graphite);BoxAt(27,0,108,9,51,2,Paint);
    }
    BoxAt(25.6,0,68,1,31,20,Porcelain);
    Letter(At(27,0,78),Front,JP?TEXT("〒"):US?TEXT("MAIL"):TEXT("POST"),29.,JP?15.:9.,FColor(40,53,63));
    for(int K=0;K<4;++K)BoxAt(26.,0.,46.+K*3.,1.,14.,.7,Steel);
}else if(Row.Use==TEXT("street:phone")){
    const auto Frame=UK?Scarlet:JP?MotorGreen:Steel;
    BoxAt(0,0,-9,110,105,17,Concrete);BoxAt(0,0,212,111,109,17,Frame);
    for(double X:{-1.,1.})for(double Y:{-1.,1.})BoxAt(48.*X,47.*Y,5,6,6,210,Frame);
    for(double D:{-1.,1.}){
        const double Y=47.*D;
        NRRoadRuntime::Panel(TransitGlass,At(-46,Y,14),At(46,Y,14),At(46,Y,211),At(-46,Y,211),FLinearColor(.19f,.32f,.34f),D>0.);
        for(int I=0;I<(UK?6:2);++I)BoxAt(0.,Y,17.+I*(UK?33.:115.),98.,4.,3.,Frame);
        if(UK)BoxAt(0.,Y,8.,4.,4.,207.,Frame);
    }
    BoxAt(-48,0,5,6,98,206,Anodized);BoxAt(-34,0,87,31,91,5,Graphite);
    BoxAt(-32,0,92,26,49,52,Frame);BoxAt(-18,5,127,2,22,10,Graphite);
    BoxAt(-16,-16,98,7,8,37,Graphite);
    for(int I=0;I<12;++I)BoxAt(-18.,(I%3)*6.,100.+(I/3)*5.,4.,4.,3.,Porcelain);
    BoardFace(At(56,0,220),Front,93.,17.,Frame);
    Letter(At(58,0,220),Front,JP?TEXT("公衆電話"):TEXT("TELEPHONE"),86.,11.);
}else{
    if(Row.Route.Contains(TEXT("drink"))||Row.Route.Contains(TEXT("water"))||Row.Route.Contains(TEXT("coffee")))
        RegisterDrinks(Row.Id,At(101.,0.,86.));
    const uint32 K=GetTypeHash(Row.Id);
    const auto Case=K%3==0?Scarlet:K%3==1?Enamel:Porcelain;
    BoxAt(0,0,-5,75,109,15,Graphite);BoxAt(0,0,8,78,112,174,Case);
    BoxAt(40,0,85,4,103,88,Graphite);BoxAt(43,0,86,2,99,84,Porcelain);
    const FLinearColor Can[]={Enamel,MotorGreen,Scarlet,Gold,Steel,Porcelain};
    for(int I=0;I<3;++I){
        const double Z=90.+27.*I;
        BoxAt(46,0,Z,9,99,5,Anodized);
        for(int J=0;J<9;++J){
            const auto Q=At(46.,J*10.6-42.4,Z+6.);
            Pipe(Q,Q+Up*15.,3.8,Can[(K+I*5+J*7)%6]);Pipe(Q+Up*14.,Q+Up*16.,2.8,Steel);
            BoxAt(50.,J*10.6-42.4,Z+.5,2.,5.,2.,Enamel);
        }
    }
    NRRoadRuntime::Panel(TransitGlass,At(51,-50,86),At(51,50,86),At(51,50,171),At(51,-50,171),FLinearColor(.31f,.43f,.47f));
    BoxAt(41.,0.,20.,6.,79.,22.,Graphite);BoxAt(45.,0.,19.,9.,81.,4.,Anodized);
    BoxAt(42.,29.,48.,6.,32.,30.,Graphite);BoxAt(46.,29.,64.,3.,17.,7.,MotorGreen);
    if(Row.Label!=TEXT("vend"))Letter(At(40.,-19.,63.),Front,Row.Label,57.,13.);
}
