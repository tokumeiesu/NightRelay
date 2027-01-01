// The map supplies the species, the herd layout is a local visual estimate.
// Use a tapered ribcage, articulated lower legs, cloven feet and crown.
const bool Sheep=Stock.Contains(TEXT("sheep"));
for(int Animal=0;Animal<2;++Animal){
    const uint32 Hash=NRCityArchitecture::Mix(Seed+Animal*211u);
    FVector Root=At((Animal?.72:.26)*Length,(Animal?.67:.37)*Width);
    if(!Ground(Root))continue;
    const double Scale=(Sheep?.55:1.)*(.91+.09*(Hash%37)/37.);
    const auto Ahead=FRotator(0.,D.Rotation().Yaw+Animal*31.,0.).Vector(),Across=FVector::CrossProduct(Up,Ahead);
    const auto Coat=Tone(Sheep?0xd9d2be:Hash%3?0x643d2d:0x34312d);
    const auto Light=Tone(Sheep?0xe3e0d4:0xcac3ac),Hoof=Tone(0x2b2622);
    auto Local=[&](double X,double Y,double Z){return Root+(Ahead*X+Across*Y+Up*Z)*Scale;};
    auto Hull=[&](FVector Center,double L,double W,double H,FLinearColor Mat,double Pitch=0.){
        const double A=Pitch*PI/180.;
        const auto F=Ahead*FMath::Cos(A)+Up*FMath::Sin(A),U=Up*FMath::Cos(A)-Ahead*FMath::Sin(A);
        auto Q=[&](int I,int J){
            const double V=PI*(I/5.-.5),T=J*PI/4.;
            return Center+Scale*(F*(L*FMath::Sin(V))+(Across*(W*FMath::Cos(T))+U*(H*FMath::Sin(T)))*FMath::Cos(V));
        };
        for(int I=0;I<5;++I)for(int J=0;J<8;++J){
            auto Col=Mat;
            if(!Sheep&&L>65.&&((I==2&&J<4)||(I==1&&J>4)||(I==3&&J==5)))Col=Light;
            const auto V0=Q(I,J),V1=Q(I,J+1),V2=Q(I+1,J+1),V3=Q(I+1,J);
            if(I==0)NRRoadRuntime::Panel(Grass,V2,V3,V0,V1,Col);
            else NRRoadRuntime::Panel(Grass,V0,V1,V2,V3,Col);
        }
    };
    Hull(Local(0,0,99),87.,36.,42.,Coat);
    Hull(Local(-46,0,110),40.,35.,36.,Coat);
    Hull(Local(59,0,106),34.,33.,35.,Coat);
    for(double Pair:{-1.,1.})for(double Side:{-1.,1.}){
        const double X=Pair*55.+Side*(Pair>0.?6.:-7.),Y=Side*20.;
        Hull(Local(X,Y,68),38.,10.,13.,Coat,Pair<0.?79.:94.);
        Hull(Local(X+Pair*3.,Y,25),26.,5.,5.8,Sheep?Hoof:Light,Pair<0.?101.:86.);
        Hull(Local(X+Pair*3.+2.,Y,3),9.,6.,5.5,Hoof);
    }
    const bool Grazing=Hash%4!=0;
    Hull(Local(82,0,Grazing?76.:124.),Grazing?49.:39.,20.,23.,Coat,Grazing?-51.:29.);
    const double Z=Grazing?36.:123.;
    Hull(Local(114,0,Z),31.,18.,19.,Sheep?Hoof:Coat,Grazing?-52.:-36.);
    Hull(Local(130,0,Z-18.),12.,15.,11.,Tone(Sheep?0x312923:0xa67e6b),-24.);
    for(double Side:{-1.,1.}){
        Hull(Local(107,Side*21.,Z+14.),8.,11.,4.,Coat,-11.);
        Hull(Local(115,Side*16.,Z+5.),2.9,2.6,2.9,Hoof);
    }
    if(!Sheep){
        Hull(Local(-86,0,88.),45.,2.6,3.,Coat,82.);
        Hull(Local(-92,0,46.),12.,5.,4.,Hoof,80.);
    }
    ++LandscapeCounts.FindOrAdd(TEXT("livestock"));
}
