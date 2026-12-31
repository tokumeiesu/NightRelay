// Paint in the stall basis, in centimetres. Reuse the exact triangular
// height interpolation of the driveway rather than floating a square decal.
const double Extent=FMath::Min3(104.,Length*.41,Depth*.23);
const FLinearColor Dye(Accessible?.27f:.68f,1.f,0.f,1.f);
const double AcrossSign=(FVector::CrossProduct(Grid[1][0]-Grid[0][0],Grid[0][GridDepth]-Grid[0][0]).Z>0.)?-1.:1.;
auto OnBay=[&](FVector2D Pin,double Lift){
    const double X=.5+AcrossSign*Pin.X*Extent/Length;
    const double V=(.425+Pin.Y*Extent/Depth)*GridDepth;
    const int32 Level=FMath::Clamp(FMath::FloorToInt(V),0,GridDepth-1);
    const double Y=V-Level;
    const auto& A=Grid[0][Level];const auto& B=Grid[1][Level];
    const auto& C=Grid[1][Level+1];const auto& D=Grid[0][Level+1];
    return (X>=Y?A+(B-A)*X+(C-B)*Y:A+(D-A)*Y+(C-D)*X)+Up*Lift;
};
bool Clear=true;
for(int32 J=0;J<=GridDepth;++J){
    if(!Good[0][J]||!Good[1][J]||FMath::Abs(Grid[0][J].Z-Grid[1][J].Z)>40.)Clear=false;
    if(J&&UnderRoad((Grid[0][J]+Grid[1][J-1])*.5,22.))Clear=false;
}
if(Clear){
    auto PanelMark=[&](FVector2D A,FVector2D B,FVector2D C,FVector2D D,double H,const FLinearColor* Color=nullptr){
        Pad(OnBay(A,H),OnBay(B,H),OnBay(C,H),OnBay(D,H),true,Color);
    };
    for(int32 X=0;X<4;++X)for(int32 Y=0;Y<6;++Y){
        const double L=-1.+X*.5,R=L+.5,B=-1.+Y/3.,T=B+1./3.;
        PanelMark({L,B},{R,B},{R,T},{L,T},1.29,&Dye);
    }
    auto LineInk=[&](FVector2D A,FVector2D B,double Width){
        const auto U=(B-A).GetSafeNormal();const FVector2D V(-U.Y*Width*.5,U.X*Width*.5);
        PanelMark(A-V,B-V,B+V,A+V,1.92);
    };
    auto Ring=[&](FVector2D M,double Radius,double Span,double Start,double Sweep,int32 Steps){
        auto Circle=[&](int32 I,double R){
            const double Angle=FMath::DegreesToRadians(Start+I*Sweep/Steps);
            return M+FVector2D(std::cos(Angle)*R,std::sin(Angle)*R);
        };
        for(int32 I=0;I<Steps;++I)PanelMark(Circle(I,Radius-Span),Circle(I,Radius),Circle(I+1,Radius),Circle(I+1,Radius-Span),1.93);
    };
    if(Accessible){
        Ring({-.175,-.232},.507,.111,104.,238.,24);
        Ring({-.15,.664},.158,.156,0.,360.,16);
        LineInk({-.154,.45},{-.054,-.082},.139);
        LineInk({-.101,.227},{.312,.227},.094);
        LineInk({-.12,-.049},{.34,-.049},.131);
        LineInk({.28,-.02},{.565,-.468},.133);
        LineInk({.51,-.45},{.736,-.371},.113);
    }else{
        // Two connector pins, cable and a white lightning stroke.
        for(double Sgn:{-1.,1.})LineInk({Sgn*.187,.79},{Sgn*.187,.48},.097);
        LineInk({-.42,.48},{.42,.48},.092);
        for(double Sgn:{-1.,1.}){
            LineInk({Sgn*.375,.48},{Sgn*.375,-.18},.091);
            LineInk({Sgn*.375,-.152},{Sgn*.167,-.349},.092);
        }
        LineInk({-.187,-.34},{.187,-.34},.092);
        LineInk({0.,-.34},{0.,-.59},.092);
        LineInk({-.039,-.558},{.445,-.558},.088);
        LineInk({.41,-.571},{.605,-.331},.087);
        LineInk({.096,.347},{-.09,.079},.106);
        LineInk({-.12,.093},{.143,.093},.092);
        LineInk({.104,.109},{-.087,-.196},.101);
    }
}

