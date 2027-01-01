// Cross sections share the track endpoint, miter and height. Measure
// both rails and the outer edges against the rendered asphalt triangles.
const FLinearColor Rock(.202f,.188f,.167f),Chair(.168f,.126f,.093f),Metal(.245f,.247f,.24f),
    Bright(.593f,.614f,.623f),Channel(.023f,.022f,.021f),Rubber(.064f,.061f,.053f);
const double HalfGauge=Row.GaugeM*50.;
const auto Joint=[&](FVector2D Vector){
    const FVector Axis(Vector,0.);
    return FVector::DotProduct(Axis,S)>.82?Axis:S;
};
const FVector StartNormal=Joint(Row.RailA),EndNormal=Joint(Row.RailB);
const bool Level=Row.Grade==0||bBridgeEmbedded;
const bool NearStreet=!bBridgeEmbedded&&StreetScenery.IsValid()&&StreetScenery->Published&&
    (FVector2D((U+V)*.5)-StreetScenery->SiteOrigin).Size()<NRStreets::Scope-1300.;
const bool Profile=(Level&&!bBridgeEmbedded)&&(Row.bCrossing||InPavement||Row.BlendA<800.f||Row.BlendB<800.f);
const int32 Parts=FMath::Clamp(FMath::CeilToInt(L/(Profile?42.:NearStreet?105.:315.)),1,64);
struct FTrackSlice{
    FVector P,Across;
    double Bed,Top,Blend;
    bool Supported=true;
    FVector Point(double X,double Z=0.)const{return P+Across*X+FVector(0.,0.,Top+Z);}
};
auto SectionAt=[&](double T){
    const auto Center=FMath::Lerp(U,V,T);
    const auto Across=FMath::Lerp(StartNormal,EndNormal,T);
    if(InPavement){
        const auto& Asphalt=StreetScenery->Pavement;double Z[3]={},Gap=0.;int I=0;
        for(const double D:{-HalfGauge,0.,HalfGauge}){
            const auto At=Center+Across*D;
            if(!Asphalt.Sample(FVector2D(At),20.,Z[I],Gap)||Gap>12.)return FTrackSlice{FVector(Center.X,Center.Y,0.),Across,0.,0.,0.,false};
            ++I;
        }
        if(FMath::Abs(Z[0]-Z[2])>28.)return FTrackSlice{FVector(Center.X,Center.Y,0.),Across,0.,0.,0.,false};
        return FTrackSlice{FVector(Center.X,Center.Y,0.),Across,Z[1],FMath::Max3(Z[0],Z[1],Z[2])+1.5,0.,true};
    }
    if(bBridgeEmbedded){
        return FTrackSlice{FVector(Center.X,Center.Y,0.),Across,Center.Z-3.,Center.Z+1.2,0.,true};
    }
    const double Raw=Level?GroundHeight(Center.X,Center.Y):Center.Z;
    const double Bed=Level&&!Row.bCrossing?Center.Z+FMath::Clamp(Raw-Center.Z,-12.,12.):Raw;
    double Floor=Bed+6.,Run=Row.bCrossing||InPavement?0.:FMath::Min(double(Row.BlendA)+L*T,double(Row.BlendB)+L*(1.-T));
    if(Level&&NearStreet){
        const auto& Surface=StreetScenery->Pavement;
        for(double Offset:{-HalfGauge-34.,-HalfGauge,0.,HalfGauge,HalfGauge+34.}){
            const FVector At=Center+Across*Offset;
            double Pave=0.,Gap=0.;
            if(Surface.Sample(FVector2D(At),Profile?135.:32.,Pave,Gap)&&FMath::Abs(Pave-Bed)<95.){
                Run=FMath::Min(Run,Gap);Floor=FMath::Max(Floor,Pave-0.18*Gap);
            }
            if(Level)Floor=FMath::Max(Floor,FMath::Min(GroundHeight(At.X,At.Y),Bed+16.)+5.);
        }
        if(Run>0.&&Run<10000.){
            double Pave=0.,Gap=0.;
            if(Surface.Sample(FVector2D(Center),550.,Pave,Gap)&&FMath::Abs(Pave-Bed)<95.)
                Run=FMath::Min(Run,FMath::Max(0.,Gap-95.));
        }
    }
    const double K=FMath::Clamp(Run/520.,0.,1.);
    const double Blend=Level?K*K*(3.-2.*K):1.;
    const double Head=Level?FMath::Lerp(Floor+4.15,FMath::Max(Bed+32.7,Floor+4.15),Blend):Bed+20.7;
    return FTrackSlice{FVector(Center.X,Center.Y,0.),Across,Bed,Head,Blend};
};
FTrackSlice Prev=SectionAt(0.);
for(int Step=1;Step<=Parts;++Step){
    const auto Next=SectionAt(double(Step)/Parts);
    if(InPavement&&(!Prev.Supported||!Next.Supported||FMath::Abs(Prev.Top-Next.Top)>18.)){Prev=Next;continue;}
    auto Strip=[&](double X0,double X1,double Z0,double Z1,FLinearColor Tint){
        NRRoadRuntime::Panel(Data,Prev.Point(X0,Z0),Next.Point(X0,Z0),Next.Point(X1,Z1),Prev.Point(X1,Z1),Tint);
    };
    const double Weight=(Prev.Blend+Next.Blend)*.5;
    const bool PanelRoad=bBridgeEmbedded||(Level&&(InPavement||Row.bCrossing||Weight<.07));
    if(PanelRoad){
        if(!InPavement||Row.bCrossing){
            // Narrow reveal joints, three separately bedded rubber/slab panels.
            const double W=HalfGauge+47.;
            Strip(-W,W,-2.52,-2.52,Rubber);
            const FLinearColor PanelTint(.139f,.128f,.107f);
            Strip(-W+1.,-HalfGauge-5.,-1.99,-1.99,PanelTint);
            Strip(-HalfGauge+11.,HalfGauge-11.,-2.,-2.,FLinearColor(.191f,.168f,.137f));
            Strip(HalfGauge+5.,W-1.,-1.99,-1.99,PanelTint);
            if(Step%3==0||Step==Parts){
                const auto End=Next.Point(0.,-1.81);
                Quad(End-F*1.2-S*W,End-S*W,End+S*W,End-F*1.2+S*W,Channel);
            }
        }
        for(double D:{-1.,1.}){
            const double Slot=D*(HalfGauge-7.4);
            Strip(Slot-3.5,Slot+3.5,-1.65,-1.65,Channel);
            Strip(Slot-3.7,Slot-3.1,-1.35,-1.35,Metal);
            Strip(Slot+3.1,Slot+3.7,-1.35,-1.35,Metal);
        }
    }else if(Level){
        const double BedHalf=HalfGauge+39.;
        auto Ballast=[&](const FTrackSlice& R,double X,bool Edge){
            return R.Point(X,Edge?R.Bed+1.9-R.Top:-2.45-13.7*R.Blend);
        };
        for(int I=0;I<3;++I){
            const double Xs[]={-BedHalf-33.,-BedHalf,BedHalf,BedHalf+33.};
            NRRoadRuntime::Panel(Data,Ballast(Prev,Xs[I],I==0),Ballast(Next,Xs[I],I==0),
                                 Ballast(Next,Xs[I+1],I==2),Ballast(Prev,Xs[I+1],I==2),Rock);
        }
    }
    for(double D:{-1.,1.}){
        const double X=D*HalfGauge;
        const double Drop=PanelRoad?2.2:5.9;
        Strip(X-3.65,X-3.65,-Drop,-.56,Metal);
        Strip(X+3.65,X+3.65,-.56,-Drop,Metal);
        Strip(X-3.65,X-2.32,-.56,0.,Metal);
        Strip(X-2.32,X+2.32,0.,0.,Bright);
        Strip(X+2.32,X+3.65,0.,-.56,Metal);
        if(!PanelRoad){
            Strip(X-1.1,X-1.1,-11.5,-5.8,Metal);
            Strip(X+1.1,X+1.1,-5.8,-11.5,Metal);
            Strip(X-6.9,X+6.9,-11.6,-11.6,Metal);
        }
    }
    Prev=Next;
}
if(!Row.bCrossing&&!InPavement&&!bBridgeEmbedded){
    const int N=FMath::Clamp(FMath::RoundToInt(L/63.),1,40);
    for(int I=0;I<N;++I){
        const auto CrossTie=SectionAt((I+.5)/N);
        if(CrossTie.Blend<.55)continue;
        Piece(CrossTie.Point(0.,-17.),F,S,20.,HalfGauge*2.+60.,5.5,Chair);
        if(NearStreet&&Level)for(double Hand:{-1.,1.})
            Piece(CrossTie.Point(Hand*HalfGauge,-12.),F,S,15.,21.,2.1,Metal);
    }
}
