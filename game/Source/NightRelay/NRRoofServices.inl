// Inside FParts::Finish. Keep silhouette trim on mapped footprints only.
// A registered mesh already owns its cornice and rooftop service details.
if(H.Composite||H.MainEdge<0||H.Base.Num()<3||H.Radius<128.||Count()>=32900)return;
const FVector Up=FVector::UpVector;
const auto Zinc=Blend(H.Slates,Color(0x879198),.44f),Liner=Blend(H.Paint,Color(0x3f494e),.58f);
const FVector2D Tag(5.*256.+H.Plan.Seed%255u+1.,H.Plan.Accent);
if(H.Plan.Roof!=0){
    const auto Clay=Blend(H.Slates,Color(0x636266),.15f);
    const auto EdgeTrim=Blend(H.Paint,Color(0xe1e1d8),.26f);
    for(const auto& Line:H.RoofLines){
        if(Count()>=32900)break;
        const FVector P=Line.A,Q=Line.B,T=(Q-P).GetSafeNormal();
        if(Line.Wall<0){
            // Bent sheet / ridge tile. The cap follows the tilt of both pitches.
            FVector Across=FVector::CrossProduct(T,Line.Normal).GetSafeNormal();
            if(Across.IsNearlyZero())continue;
            const FVector A=Across*(H.Japan?10.5:8.),B=Line.Normal*(H.Japan?8.5:6.);
            Face(Metal,P+A,Q+A,Q+B,P+B,Clay,Tag);
            Face(Metal,P+B,Q+B,Q-A,P-A,Clay*.82f,Tag);
            if(Close){
                Face(Metal,P-A,P+A,P+B,P+B,Liner,Tag);
                Face(Metal,Q+A,Q-A,Q+B,Q+B,Liner,Tag);
            }
            continue;
        }
        if(H.Plan.Shared(Line.Wall))continue;
        const FVector Out=FVector::CrossProduct(T,Up).GetSafeNormal();
        const double Run=H.Plan.Kind==1?(H.Japan?32.:23.)+2.*(H.Plan.Accent%4):14.;
        // Extend in the original roof plane, including rake and mono-pitch sides.
        const double Slope=FMath::Clamp(-(Out|Line.Normal)/Line.Normal.Z,-.70,.70);
        const FVector Lip=(Out+Up*Slope)*Run;
        const FVector A=P+Lip,B=Q+Lip,D=Up*10.;
        Face(Metal,A,B,Q,P,Clay,Tag);
        Face(Metal,A-D,B-D,B,A,EdgeTrim,Tag);
        Face(Metal,P-D,Q-D,B-D,A-D,Liner*.66f,Tag);
        if(!Close)continue;
        Face(Metal,A-Up*2.+Out*.7,B-Up*2.+Out*.7,B+Out*.7,A+Out*.7,Zinc,Tag);
        if(FMath::Abs(T.Z)<.055&&Slope<-.06){
            // Half-round gutter with a rolled lip, not a solid dark rectangle.
            const auto Back=Out*1.-Up*6.,Belly=Out*5.-Up*15.,Outer=Out*12.-Up*12.,Rim=Out*14.-Up*6.;
            Face(Metal,A+Back,B+Back,B+Belly,A+Belly,Liner*.61f,Tag);
            Face(Metal,A+Belly,B+Belly,B+Outer,A+Outer,Zinc*.72f,Tag);
            Face(Metal,A+Outer,B+Outer,B+Rim,A+Rim,Zinc,Tag);
            Face(Metal,A+Rim,B+Rim,B+Rim-Out*2.,A+Rim-Out*2.,EdgeTrim,Tag);
        }
    }
    return;
}
const int32 CountSides=H.Base.Num();
const auto PAt=[&](int32 I){return FVector(FVector2D(H.Base[(I+CountSides)%CountSides]),H.RidgeZ);};
const FVector X=(PAt(H.MainEdge+1)-PAt(H.MainEdge)).GetSafeNormal();
const FVector Y=FVector::CrossProduct(Up,X);
if(X.IsNearlyZero())return;
const double Winding=H.Reverse?-1.:1.;
const double Parapet=H.Plan.Kind==1?13.:H.Plan.Kind==5?25.:H.Plan.Kind==4?43.:33.;
const double Gauge=H.Plan.Kind==1?8.:13.;
auto Inset=[&](int32 I){
    const FVector P=PAt(I);
    const FVector L=FVector::CrossProduct(Up,(P-PAt(I-1)).GetSafeNormal())*Winding;
    const FVector R=FVector::CrossProduct(Up,(PAt(I+1)-P).GetSafeNormal())*Winding;
    const FVector M=(L+R).GetSafeNormal();
    return M*FMath::Min(Gauge*2.1,Gauge/FMath::Max(.15,M|R));
};
if(CountSides<=40)for(int32 I=0;I<CountSides&&Count()<32900;++I){
    const int32 A=H.Reverse?I+1:I,B=H.Reverse?I:I+1;
    const FVector P=PAt(A),Q=PAt(B),L=P+Inset(A),R=Q+Inset(B),Top=Up*Parapet;
    if(FVector::DistSquared(P,Q)<25.)continue;
    Face(Metal,P,Q,Q+Top,P+Top,H.Paint,Tag);
    Face(Metal,R,L,L+Top,R+Top,Liner,Tag);
    Face(Metal,P+Top,Q+Top,R+Top,L+Top,Zinc,Tag);
    if(Close){
        const auto Lip=FVector::CrossProduct((Q-P).GetSafeNormal(),Up)*1.5+Top;
        Face(Metal,P+Lip-Up*3.,Q+Lip-Up*3.,Q+Lip,P+Lip,Zinc*.77f,Tag);
    }
}
// Don't obscure an orthophoto, or guess major rooftop equipment on a small
// house or a dense outline. Search for a clear disk inside concave plans.
if(!Close||H.HasPhoto||H.Plan.Kind==1||H.Radius<386.||CountSides>40||Count()>31600)return;
auto RadiusAt=[&](FVector Point){
    const FVector2D S(Point);
    bool Inside=false;
    double R2=1.e15;
    for(int32 J=0;J<CountSides;++J){
        const FVector2D A(PAt(J)),B(PAt(J+1)),D=B-A,V=S-A;
        if((A.Y>S.Y)!=(B.Y>S.Y)&&S.X<A.X+D.X*V.Y/D.Y)Inside=!Inside;
        const double U=FMath::Clamp(FVector2D::DotProduct(V,D)/FMath::Max(.01,D.SizeSquared()),0.,1.);
        R2=FMath::Min(R2,(V-D*U).SizeSquared());
    }
    return Inside?FMath::Sqrt(R2):0.;
};
FVector Origin(H.Center,H.RidgeZ);
double Best=RadiusAt(Origin);
const auto Mid=Origin;
for(int32 I=-2;I<=2;++I)for(int32 J=-2;J<=2;++J){
    const auto Q=Mid+(X*I+Y*J)*(H.Radius*.205);
    const double R=RadiusAt(Q);
    if(R>Best+6.){Origin=Q;Best=R;}
}
if(Best<164.)return;
const auto Steel=Color(0xa0a9ad),Enamel=Color(0xbfc3bd),Dark=Color(0x363d42);
auto Pos=[&](double A,double B,double C){return Origin+X*A+Y*B+Up*C;};
auto Cabinet=[&](double U,double V,double W,double D,double Z,double Height,FLinearColor Tint){
    const auto A=Pos(U-W,V-D,Z),B=Pos(U+W,V-D,Z),C=Pos(U+W,V+D,Z),E=Pos(U-W,V+D,Z),T=Up*Height;
    Face(Metal,A,B,B+T,A+T,Tint,Tag);Face(Metal,B,C,C+T,B+T,Tint*.87f,Tag);
    Face(Metal,C,E,E+T,C+T,Tint,Tag);Face(Metal,E,A,A+T,E+T,Tint*.93f,Tag);
    Face(Metal,A+T,B+T,C+T,E+T,Tint*1.05f,Tag);
};
const int32 Units=Best>300.&&H.Plan.Kind==5?3:Best>221.&&H.Plan.Kind>=3?2:1;
const double Rack=Units*73.;
Cabinet(0.,0.,Rack+5.,62.,1.,5.,Liner*.75f);
for(int Sign:{-1,1})Cabinet(0.,Sign*34.,Rack,5.,6.,11.,Steel);
Cabinet(0.,54.,Rack-7.,7.,8.,27.,Zinc);
for(int32 I=0;I<Units;++I){
    const double U=(I-(Units-1)*.5)*146.;
    const double Top=H.Plan.Kind==5?131.:104.;
    Cabinet(U,0.,56.,40.,17.,Top-17.,Enamel);
    Cabinet(U,0.,58.,42.,Top,4.,Steel);
    for(int32 J:{-1,1}){
        const double V=40.6*J;
        auto Slat=[&](double A,double B,double Lo,double High,double Depth,FLinearColor C){
            if(J==1)Swap(A,B);
            const double Y0=V+Depth*J;
            Face(Metal,Pos(U+A,Y0,Lo),Pos(U+B,Y0,Lo),Pos(U+B,Y0,High),Pos(U+A,Y0,High),C,Tag);
        };
        Slat(-47.,32.,29.,Top-9.,0.,Dark);
        for(double S=32.;S<Top-10.;S+=7.)Slat(-47.,32.,S,S+2.,1.,Steel*.82f);
        Slat(38.,49.,Top-21.,Top-14.,.55,Liner);
    }
    const auto Fan=Pos(U,0.,Top+4.8);
    auto Dir=[&](double A){return X*FMath::Cos(A)+Y*FMath::Sin(A);};
    for(int32 J=0;J<16;++J){
        const auto P=Dir(J*PI/8.),Q=Dir((J+1)*PI/8.);
        Face(Metal,Fan,Fan+P*31.,Fan+Q*31.,Fan+Q*31.,Dark,Tag);
        Face(Metal,Fan+P*33.,Fan+Q*33.,Fan+Q*31.+Up*2.,Fan+P*31.+Up*2.,Zinc,Tag);
        if(J%2==0)Face(Metal,Fan+Up*1.+P*7.,Fan+Up*1.+Q*7.,Fan+Up*1.+Dir((J+2.3)*PI/8.)*29.,Fan+Up*1.+Q*26.,Steel*.5f,Tag);
    }
    for(int32 J=-3;J<=3;++J){
        const double V=J*7.,L=FMath::Sqrt(31.*31.-V*V);
        const auto C=Fan+Up*2.5+Y*V;
        Face(Metal,C-X*L,C+X*L,C+X*L+Y,C-X*L+Y,Steel,Tag);
    }
}
if(Best>292.&&H.Plan.Kind>=3&&Count()<32600){
    // Roof hatch enclosure with a protective drip edge and weather louvres.
    Cabinet(0.,174.,103.,78.,.5,177.,Blend(H.Paint,Steel,.22f));
    Cabinet(0.,174.,110.,84.,177.,10.,Zinc);
    Cabinet(-39.,94.,38.,3.,4.,155.,Liner);
    for(int32 I=0;I<9;++I)Cabinet(52.,93.,29.,4.,88.+I*7.,3.,Steel*.63f);
}

