namespace NRRetail {
// Find a rectangular room inside an arbitrary surveyed ring. Clip every wall
// to the shop's span before measuring depth, so a re-entrant corner or wing
// between two probes cannot end up inside the room.
inline double DepthAt(const NRCityArchitecture::FHouse& H,int32 Edge,const FVector& Front,
                      const FVector& Out,double Span,double Limit){
    const auto Across=FVector::CrossProduct(FVector::UpVector,Out);
    const double R=Span*.5+3.;
    double Depth=Limit;
    for(int32 I=0;I<H.Base.Num();++I){
        if(I==Edge)continue;
        const auto A=H.Base[I]-Front,B=H.Base[(I+1)%H.Base.Num()]-Front;
        const double U=FVector::DotProduct(A,Across),V=FVector::DotProduct(B,Across);
        if((U>R&&V>R)||(U<-R&&V<-R))continue;
        const double DA=-FVector::DotProduct(A,Out),DB=-FVector::DotProduct(B,Out);
        if(DA<-.15&&DB<-.15)continue;
        double T0=0.,T1=1.;
        if(FMath::Abs(V-U)>.001){
            const double L=(-R-U)/(V-U),R2=(R-U)/(V-U);
            T0=FMath::Max(0.,FMath::Min(L,R2));T1=FMath::Min(1.,FMath::Max(L,R2));
        }
        const double A0=FMath::Lerp(DA,DB,T0),A1=FMath::Lerp(DA,DB,T1);
        if(FMath::Max(A0,A1)<-.15)continue;
        Depth=FMath::Min(Depth,FMath::Min(A0,A1)-17.);
    }
    return Depth;
}
inline bool Overlap(const FShop& A,const FShop& B){
    const auto AY=FVector::CrossProduct(FVector::UpVector,A.Out),BY=FVector::CrossProduct(FVector::UpVector,B.Out);
    const auto Delta=A.Start-A.Out*(A.Depth*.5)-B.Start+B.Out*(B.Depth*.5);
    if(FMath::Abs(Delta.Z)>FMath::Max(A.Clear,B.Clear))return false;
    for(const auto& Axis:{A.Out,AY,B.Out,BY}){
        const double Span=A.Depth*FMath::Abs(Axis|A.Out)+A.Width*FMath::Abs(Axis|AY)
                        +B.Depth*FMath::Abs(Axis|B.Out)+B.Width*FMath::Abs(Axis|BY);
        if(FMath::Abs(Axis|Delta)*2.>Span+12.)return false;
    }
    return true;
}
template<class GroundFunction>
inline bool Fit(FShop& Shop,const NRCityArchitecture::FHouse& H,int32 Side,FVector Front,FVector Out,
                double Width,double Height,double DesiredDepth,GroundFunction&& Ground){
    const auto Y=FVector::CrossProduct(FVector::UpVector,Out);
    const double MinWidth=Shop.Home?336.:268.,MinDepth=Shop.Home?378.:308.;
    const double Surface=Ground(Front.X,Front.Y);
    double Best=0.;
    for(int Attempt=0;Attempt<9&&Width>=MinWidth-.1;++Attempt){
        double D=DepthAt(H,Side,Front,Out,Width,DesiredDepth);
        for(int Adjust=0;Adjust<6&&D>=MinDepth;++Adjust){
            double Highest=Surface;
            for(int I=0;I<=4;++I)for(int J=-2;J<=2;++J){
                const FVector P=Front-Out*(.25*D*I)+Y*(Width*.245*J);
                Highest=FMath::Max(Highest,Ground(P.X,P.Y));
            }
            if(Highest-Surface<=23.&&Height-(Highest-Surface)>=247.){
                const double Score=Width*D;
                if(Score>Best){
                    Shop.Start={Front.X,Front.Y,Highest+4.};Shop.Out=Out;
                    Shop.Width=Width;Shop.Clear=Height-(Highest-Surface)-4.;Shop.Depth=D;
                    Shop.Entry=Shop.Start+Out*117.+FVector(0.,0.,91.);Best=Score;
                }
                break;
            }
            D*=.78;
        }
        if(Width<=MinWidth||Width*.79*DesiredDepth<Best)break;
        Width=FMath::Max(MinWidth,Width*.79);
    }
    return Best>0.;
}
#include "NRLeafMotion.inl"
}
