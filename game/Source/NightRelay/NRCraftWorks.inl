// A light utility helicopter, high-wing touring plane and a harbour launch.
// Cross stations are local centimetres, from tail to nose. Hull seams,
// instrumentation, nav lights and the rotating assemblies share one finish.
namespace NRCraftWorks {
using namespace NRHardware;
const C Shell=Paint(C(.69f,.744f,.794f)),Kelp=Paint(C(.024f,.128f,.164f)),
    Orange=Paint(C(.859f,.155f,.035f)),Ink=Matte(C(.013f,.019f,.024f)),
    Window=Glaze(C(.027f,.088f,.124f)),Glass2=Glaze(C(.048f,.112f,.137f)),
    Al=Alloy(C(.342f,.38f,.41f)),Rim=Alloy(C(.62f,.66f,.7f)),Stone=Matte(C(.26f,.262f,.258f)),
    Cyan=Lit(C(.134f,.96f,.73f)),Red=Lit(C(.98f,.034f,.009f)),White=Lit(C(.868f,.924f,.94f));
struct FRib{double X,Width,Height,Z;};
template<class Select>
static void Loft(FParts& Body,std::initializer_list<FRib> Slice,Select Coat,int Count=32){
    auto Point=[](FRib Section,double A){
        return P(Section.X,FMath::Cos(A)*Section.Width,Section.Z+FMath::Sin(A)*Section.Height);
    };
    const auto* S=Slice.begin();
    for(int i=1;i<int(Slice.size());i++){
        const FRib A=S[i-1],B=S[i];
        for(int j=0;j<Count;j++){
            const double U=2.*UE_DOUBLE_PI*j/Count,V=2.*UE_DOUBLE_PI*(j+1)/Count;
            const auto L0=Point(A,U),L1=Point(A,V),R0=Point(B,U),R1=Point(B,V);
            const auto Center=(L0+L1+R0+R1)*.25;
            const auto Col=Coat(Center,i,j);
            const int K=Body.V.Num();Body.Quad(L0,L1,R1,R0,Col);
            if(Body.V.Num()==K)continue;
            for(int h=0;h<4;h++){
                const auto E=h>1?B:A;const auto D=Body.V[K+h]-P(E.X,0.,E.Z);
                const auto Radial=P(0.,D.Y/(E.Width*E.Width+.1),D.Z/(E.Height*E.Height+.1)).GetSafeNormal();
                auto& N=Body.N[K+h];N=(N*.26+Radial*FMath::Sqrt(FMath::Max(.0,1.-N.X*N.X))*.74+P(N.X*.74,0.,0.)).GetSafeNormal();
            }
        }
    }
}
static void Helicopter(FParts& Body,FParts& Main,FParts& Tail){
    Loft(Body,{{-207,4,4,45},{-142,51,46,39},{-83,71,64,37},{-68,77,72,37},{-9,86,80,36},
        {2,86,80,36},{64,85,76,35},{76,84,73,35},{119,72,68,31},{150,61,58,22},{174,45,42,15},
        {184,28,25,12},{188,1,1,12}},[](P V,int I,int J){
        if(V.Z<-16.)return Kelp;
        if(V.Z<0.&&I<9)return Orange;
        if(I>=8&&I<12&&V.Z>12.&&V.Z<105.)return J==8?Ink:Window;
        if((I==4||I==6)&&V.Z>26.&&V.Z<89.)return Glass2;
        return Shell;
    });
    Loft(Body,{{-480,4,6,75},{-430,11,13,69},{-173,26,26,43},{-94,32,31,35}},[](P V,int,int){return V.Z>62.?Orange:Kelp;},18);
    Body.Beam(P(-454,0,37),P(-483,0,152),11,52,Orange);
    Body.Beam(P(-480,0,149),P(-487,0,175),11,45,Ink);
    Body.Cushion(P(-422,0,74),P(35,186,6),2.5,Shell);
    Body.Cushion(P(-46,0,104),P(145,92,39),17,Al);
    Body.Cushion(P(-37,0,110),P(142,94,30),13,Orange);
    Body.Tube(P(-9,0,110),P(-9,0,154),7.,Rim);
    for(double S:{-1.,1.}){
        Body.Tube(P(-138,36*S,107),P(-82,32*S,104),12.,Ink,14,15.);
        Body.Tube(P(-139,36*S,107),P(-132,36*S,107),12.6,Al,14,-1.,false);
        for(int J=0;J<7;J++)Body.Box(P(-83.+J*6,47.*S,111),P(2.7,3,17),Ink,FRotator(12,0,0));
        for(double X:{-73.,75.}){
            Body.Tube(P(X,S*38.,-18.),P(X+8,S*77.,-59.),4.,Al);
            Body.Tube(P(X+8,S*77.,-58.),P(X+8,S*77.,-49.),6.,Ink);
        }
        Body.Tube(P(-154,S*77,-60),P(129,S*77,-60),5.,Ink,12);
        Body.Tube(P(128,S*77,-60),P(159,S*77,-43),5.,Ink,12,4.);
        Body.Tube(P(-5,S*86,10),P(-5,S*85,73),1.5,Ink,8);
        Body.Tube(P(65,S*85,20),P(65,S*83,76),2.,Shell,8);
        Body.Cushion(P(11,S*86,24),P(16,3,3.6),1.,Al);
        Body.Cushion(P(33,S*85,6),P(15,4,6),2.,S>0?Cyan:Red);
        Body.Tube(P(118,S*52.,-15),P(131,S*56.,-15),6.,White,16);
        for(int j=0;j<2;j++)Body.Tube(P(52.,S*83.,11.+j*4),P(141.,S*57.,11.+j*4),1.1,Ink,8);
    }
    Body.Tube(P(187,0,13),P(166,0,60),2.,Shell,8);
    Body.Tube(P(166,0,60),P(85,0,109),2.,Shell,8);
    Body.Tube(P(-462,0,95),P(-462,28,95),5.,Al);
    Main.Tube(P(0,0,-8),P(0,0,6),16.,Al);
    for(int i=0;i<4;i++){
        const auto X=FRotator(0.,i*90.,0.).Vector(),Y=P(-X.Y,X.X,0.);
        Main.Tube(X*8.,X*72.,4.,Rim,8);
        Main.Prism(X*252.+Y*5.,X*192.,Y*11.,P(0,0,1.8),Ink);
        Main.Prism(X*449.+Y*5.,X*6.,Y*11.,P(0,0,1.9),Orange);
    }
    Tail.Tube(P(0,-8,0),P(0,7.,0),7.,Al);
    for(double S:{-1.,1.}){
        Tail.Box(P(0,0,S*26.),P(11,3,48),Ink);
        Tail.Box(P(0,0,S*50.),P(11,3.1,7),Shell);
        Tail.Box(P(0,0,S*56.),P(11,3.1,5),Red);
    }
}

static void Tourer(FParts& Body,FParts& Prop){
    Loft(Body,{{-418,2,4,51},{-384,14,18,46},{-325,19,22,42},{-180,36,42,32},{-90,53,62,29},{-28,61,73,30},
        {0,62,74,31},{61,62,74,31},{69,62,74,31},{126,60,68,26},{174,58,53,17},
        {207,53,44,12},{263,48,41,12},{289,39,34,12},{301,25,24,12},{303,2,2,12}},
        [](P V,int I,int){
            if((I==7||I==9||I==10)&&V.Z>36.&&V.Z<95.)return Window;
            if(V.Z<4.-V.X*.096)return Kelp;
            if(V.Z<12.-V.X*.096)return Orange;
            if(I>13)return Al;
            return Shell;
        });
    for(double S:{-1.,1.}){
        const auto Wing=[&](P A,P B,P D,P E,double Thickness){
            const P Z(0,0,Thickness);
            if(S>0){Body.Quad(A,B,D,E,Shell);Body.Quad(E-Z,D-Z,B-Z,A-Z,Stone);}
            else {Body.Quad(E,D,B,A,Shell);Body.Quad(A-Z,B-Z,D-Z,E-Z,Stone);}
            Body.Beam(A,E,Thickness,Thickness,Shell);Body.Beam(B,D,Thickness,Thickness,Shell);
            Body.Tube(B-Z*.5,D-Z*.5,Thickness*.61,Shell,12);
            Body.Beam(E-Z*.5,D-Z*.5,Thickness,Thickness,Kelp);
        };
        Wing(P(-55,0,107),P(114,0,107),P(83,S*526,135),P(-41,S*526,135),10.);
        Wing(P(-385,0,66),P(-286,0,66),P(-343,S*172,75),P(-419,S*172,75),6.);
        Body.Beam(P(72,S*528,129),P(-36,S*528,129),12,13,Orange);
        Body.Tube(P(80,S*525,129),P(85,S*532,129),4.,S>0?Cyan:Red);
        Body.Tube(P(-10,S*51,-6),P(47,S*325,114),3.,Al);
        Body.Tube(P(-28,S*61,52),P(5,S*58,89),2.,Shell);
        Body.Beam(P(65,S*55,89),P(71,S*61,23),4,4,Shell);
        Body.Tube(P(81,S*60,23),P(103,S*56,23),1.7,Ink);
        for(int j=0;j<6;j++)Body.Box(P(213+j*6,S*(54.-j*.47),15),P(2.8,2,15),Ink,FRotator(9,0,0));
        Body.Tube(P(-84,S*34,-18),P(-87,S*89,-77),5.,Al);
        Body.Torus(P(-87,S*89,-77),P(0,1,0),14,5.5,Ink,26,8);
        Body.Tube(P(-87,S*82,-77),P(-87,S*96,-77),10.,Rim,16);
        Body.Cushion(P(-92,S*89,-70),P(57,18,18),8.,Shell);
    }
    Body.Beam(P(-352,0,49),P(-413,0,165),11,65,Shell);
    Body.Beam(P(-397,0,134),P(-415,0,165),12,66,Orange);
    Body.Tube(P(211,0,-27),P(215,0,-80),4.2,Al);
    Body.Torus(P(215,0,-80),P(0,1,0),12,4.5,Ink);
    Body.Tube(P(215,-7,-80),P(215,7,-80),8.,Al);
    Body.Tube(P(298,0,12),P(317,0,12),15.,Rim,20,3.);
    for(double S:{-1.,1.}){
        Prop.Cushion(P(0,S*47.,0),P(7,92,11),3.,Ink,FRotator(21,0,0));
        Prop.Box(P(0,S*90,0),P(7.3,7.,11.4),Orange,FRotator(21,0,0));
    }
}
static void Launch(FParts& Body){
    const FRib Station[]={{-305,88,-22,12},{-227,98,-29,16},{-90,103,-30,21},{65,102,-25,24},
        {151,92,-20,26},{237,61,-16,31},{299,25,11,38},{325,1,34,45}};
    for(double S:{-1.,1.}){
        for(int j=1;j<8;j++){
            const auto A=Station[j-1],B=Station[j];
            auto Plank=[&](double Width,double H,double Edge,double H2,C Tint){
                auto At=[&](FRib L,double Y,double Z){return P(L.X,S*L.Width*Y,L.Z+Z);};
                const auto K=At(A,Width,H),L=At(B,Width,H),M=At(B,Edge,H2),N=At(A,Edge,H2);
                if(S<0.)Body.Quad(K,L,M,N,Tint);else Body.Quad(N,M,L,K,Tint);
            };
            Plank(0.,-87.,.75,-63.,Ink);
            Plank(.75,-63.,.84,-48.,Kelp);
            Plank(.84,-48.,.88,-40.,Orange);
            Plank(.88,-40.,1.,-4.,Shell);
            Plank(1.,-4.,1.,0.,Ink);
            Plank(1.,0.,.88,1.,Shell);
            Plank(.88,1.,.88,-15.,Stone);
            Plank(.88,-15.,0.,-15.,Stone);
            if(j>=4){
                const P C0(A.X,S*A.Width*.91,A.Z+30.),C1(B.X,S*B.Width*.91,B.Z+30.);
                Body.Tube(C0,C1,1.65,Rim,8);
                Body.Tube(C0-P(0,0,30.),C0,1.5,Rim,8);
            }
        }
        Body.Cushion(P(-118,S*74.,18),P(150,29,44),9.,Shell);
        Body.Cushion(P(-118,S*74.,43),P(150,30,11),5.,Hide(C(.46f,.253f,.119f)));
        Body.Beam(P(-117,S*81.,16),P(-117,S*81.,147),5.,6.,Al);
        Body.Beam(P(115,S*75.,42),P(77,S*75.,147),6.,6.,Al);
        Body.Cushion(P(18,S*82.,153),P(255,6,8),2.,Kelp);
        Body.Cushion(P(-11,S*82.,155),P(16,7,6),2.,S>0?Cyan:Red);
        Body.Tube(P(-3,S*36.,4),P(-3,S*36.,42),5.,Al);
        Body.Cushion(P(-3,S*36.,46),P(49,43,12),5.,Shell);
        Body.Cushion(P(-24,S*36.,72),P(12,42,50),5.,Shell);
    }
    Body.Box(P(-305,0,-13),P(4,176,51),Kelp);
    Body.Cushion(P(-326,0,10),P(48,56,70),18.,Ink);
    Body.Cushion(P(-326,0,38),P(50,58,22),10.,Orange);
    Body.Cushion(P(75,0,34),P(76,141,62),9.,Shell);
    Body.Cushion(P(98,0,99),P(6,149,88),2.,Window,FRotator(19,0,0));
    Body.Cushion(P(12,0,151),P(259,165,11),5.,Shell);
    Body.Tube(P(0,0,155),P(0,0,184),2.8,Rim);Body.Tube(P(0,0,184),P(0,0,198),4.,White);
    Body.Torus(P(-119,0,82),P(1,0,0),28.,6.,Orange,28,10);
    Body.Tube(P(-119,0,111),P(-119,0,149),2.,Al);
    Body.Cushion(P(186,0,24),P(94,90,13),6.,Kelp);
}
}
