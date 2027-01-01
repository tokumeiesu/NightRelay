// The road-facing normal is independent of the driving side. Post-only
// stops retain a usable boarding point even on a very narrow verge.
const auto Front=-S*PostHand;
const auto Along=FVector::CrossProduct(Up,Front);
const auto At=[&](double X,double Y,double Z){return G+Along*X+Front*Y+Up*Z;};
const bool Covered=!Compact&&Row.Shelter>1,Terminal=Covered&&Row.Shelter==3;
const double End=Terminal?308.:235.;
const FLinearColor Blue(.014f,.171f,.485f),Coral(.61f,.042f,.029f),Honey(.80f,.535f,.066f),
    Aluminium(.55f,.56f,.544f),Frame=Terminal?Graphite:Blue;
auto Unit=[&](double X,double Y,double Z,double L,double W,double H,FLinearColor Mat){
    Piece(At(X,Y,Z),Along,-Front,L,W,H,Mat);
};
auto Timetable=[&](double X,double Y,double Base){
    Unit(X,Y,Base,43.,7.,75.,Anodized);
    Unit(X,Y+4.,Base+2.,39.,1.,71.,Porcelain);
    for(int32 K=0;K<2;++K){
        Unit(X,Y+4.8,Base+64.-K*35.,38.,.7,6.,K?Coral:Blue);
        for(int32 I=0;I<5;++I)Unit(X,Y+4.8,Base+36.-K*32.+I*5.,36.,.6,.75,Steel);
    }
    Unit(X-11.,Y+5.,Base+5.,1.,.6,58.,Steel);
};
const double FlagX=Covered?-End+31.:0.,FlagY=Covered?58.:0.;
const FVector Post=At(FlagX,FlagY,-8.);
if(!Terminal){
    Pipe(Post,Post+Up*167.,3.6,Aluminium);
    for(int32 I=0;I<16;++I){
        auto Edge=[&](int32 K){return Post+Up*3.+(F*FMath::Cos(K*PI/8.)+S*FMath::Sin(K*PI/8.))*24.;};
        const auto A=Edge(I),B=Edge(I+1);
        Quad(A,B,B+Up*17.,A+Up*17.,Concrete);
        Quad(Post+Up*20.,A+Up*17.,B+Up*17.,B+Up*17.,Concrete);
    }
    const auto Disc=At(FlagX,FlagY,159.);
    Plate(Disc,Along,32,55.,55.,0.,Anodized);
    Plate(Disc+Front*1.2,Along,32,52.,52.,0.,Porcelain);
    for(int32 K=0;K<2;++K){
        const double H=K?-1.:1.;
        for(int32 I=0;I<7;++I){
            const double Z=11.+I*2.,W=2.*FMath::Sqrt(625.-Z*Z);
            Unit(FlagX,FlagY+2.,159.+Z*H-1.,W,1.,2.1,K?Blue:Coral);
        }
    }
    Letter(Disc+Front*3.5,Front,Row.Label,46.,10.,FColor(21,34,48));
    Letter(Disc+Front*3.5-Up*16.,Front,Row.Route.IsEmpty()?TEXT("BUS"):Row.Route,31.,5.8);
    Timetable(FlagX,FlagY,50.);
}
if(Covered){
    // Roll-formed arched shell, end frames and translucent rear screen.
    const double H=Terminal?295.:248.;
    for(double X:{-End+8.,End-8.}){
        Unit(X,-78.,-19.,13.,13.,H+24.,Frame);
        Unit(X,-78.,-13.,24.,24.,29.,Concrete);
        Unit(X,0.,H-12.,13.,185.,12.,Frame);
        if(Terminal)Unit(X,73.,-12.,14.,14.,H+12.,Frame);
    }
    for(int32 I=0;I<10;++I){
        const double A=PI*I/10.,B=PI*(I+1)/10.;
        auto Rim=[&](double X,double Angle){return At(X,92.*FMath::Cos(Angle),H+39.*FMath::Sin(Angle));};
        auto A0=Rim(-End,A),A1=Rim(End,A),B0=Rim(-End,B),B1=Rim(End,B);
        Quad(A0,A1,B1,B0,Terminal?Anodized:Blue);Quad(B0,B1,A1,A0,Porcelain);
        for(int32 K=0;K<=6;++K){
            const auto X=End*(K/3.-1.);
            Prism(Rim(X,A),Rim(X,B),Along*2.,3.,Frame);
        }
    }
    Unit(0.,0.,H-14.,End*1.55,9.,4.,Porcelain);
    Unit(0.,-80.,15.,End*2.-12.,7.,69.,Aluminium);
    for(int32 K=0;K<4;++K){
        const auto X=End*(K*.5-1.);
        Unit(X,-80.,81.,5.,7.,H-80.,Frame);
        NRRoadRuntime::Panel(TransitGlass,At(X,-80.,82.),At(X+End*.5,-80.,82.),
            At(X+End*.5,-80.,H),At(X,-80.,H),FLinearColor(.18f,.30f,.35f),false);
    }
    for(int32 K=0;K<(Terminal?5:6);++K){
        const double X=-111.+K*50.;
        const auto Seat=(K%3==1)?Anodized:Terminal?Blue:Honey;
        Unit(X,-43.,11.,7.,28.,33.,Graphite);Unit(X,-43.,44.,46.,43.,7.,Seat);
        Unit(X,-63.,51.,46.,7.,39.,Seat);
    }
    const auto Fascia=At(0.,94.,H-5.);
    BoardFace(Fascia,Front,End*1.98,Terminal?46.:32.,Terminal?Enamel:Blue);
    Letter(Fascia+Front*2.,Front,Row.Label,End*1.44,Terminal?23.:18.);
    if(!Row.ExitNumber.IsEmpty())Letter(Fascia+Front*2.+Along*(End*.83),Front,Row.ExitNumber,46.,19.);
    if(Terminal){
        Unit(FlagX,FlagY,-12.,49.,31.,245.,Graphite);
        Unit(FlagX,FlagY+16.,130.,44.,1.,98.,Honey);
        Letter(At(FlagX,FlagY+18.,196.),Front,Row.ExitNumber.IsEmpty()?TEXT("BUS"):Row.ExitNumber,39.,18.,FColor::Black);
        Timetable(FlagX,FlagY+15.,50.);
        if(!Row.Route.IsEmpty())Letter(At(FlagX,FlagY+18.,159.),Front,Row.Route,39.,10.,FColor::Black);
    }
    for(int32 K=0;K<3;++K)Unit(0.,76.+K*6.,2.,End*1.64,3.,1.,Honey);
}
TransitScene.SetLanding(Row.Id,At(Covered?0.:82.,Covered?53.:0.,0.));
