// One physical network for the active window. Authored local surveys
// and explicitly profiled groups retain ownership of their geometry.
namespace NRTransportTunnel {
using namespace NRRoadRuntime;
struct FPortal {
    FVector2D Center,Across;
    double Z=0.,Rate=0.;
    bool OneWay=false,Bridge=false;
    FSpan Arm;
    bool AtStart=false;
    int32 Hub=INDEX_NONE;
    double Run=0.;
    bool Virtual=false,Loose=false;
};
struct FSection {
    FVector2D P,Right;
    double Z,Half,Along,Flat=0.;
    FVector At(double Y,double H=0.)const{return FVector(P+Right*Y,Z+H);}
};

// A bridge end is absolute, including its miter. A surface road end comes
// from the final triangles, so a painted shoulder cannot shift a portal.
template<class FGround>
static bool FindPortal(const TArray<FSpan>& Arms,const FVector2D& P,const FVector2D& In,
                       const NRCorridorGraph::FState& Graph,const NRViaduct::FTable& Decks,
                       FGround Ground,FPortal& Out){
    FBatch Scratch;
    double Best=1.e20;
    for(const auto& R:Arms){
        const double A=(R.A-P).SizeSquared(),B=(R.B-P).SizeSquared();
        // Quantised and clipped tiles can leave a small gap. Only accept
        // the longer reach when both carriageway axes actually line up.
        if(FMath::Min(A,B)>FMath::Square(280.))continue;
        const bool First=A<B;
        const FVector2D Away=(First?R.B-R.A:R.A-R.B)/R.Length;
        const double Alignment=-(In|Away);
        if(Alignment<.53)continue;
        if(FMath::Min(A,B)>FMath::Square(115.)&&
           (Alignment<.91||FMath::Abs(FVector2D::CrossProduct(In,(First?R.A:R.B)-P))>72.))continue;
        const double Score=FMath::Min(A,B)+(1.-Alignment)*25000.;
        if(Score>=Best)continue;
        const auto Joint=First?R.A:R.B;
        const double Run=FMath::Min(450.,R.Length*.83);
        double Z=0.,Prior=0.,Gap=0.;
        const bool Bridge=R.Deck&&!Graph.OwnsRow(R.SourceKey);
        FVector2D Across=First?R.LeftJoint:R.RightJoint;
        if(Bridge){
            FDeck Builder{R,Scratch,Ground,&Decks};
            const auto Face=Builder.Slice(First?0.:1.);
            Z=Face.At(.5).Z;
            Prior=Builder.Slice(First?Run/R.Length:1.-Run/R.Length).At(.5).Z;
            Across=FVector2D(Face.R-Face.L)*.5;
        }else{
            if(!Graph.Paved.Sample(Joint,32.,Z,Gap))continue;
            if(!Graph.Paved.Sample(Joint+Away*Run,32.,Prior,Gap))Prior=Z;
            Across=FVector2D(Away.Y,-Away.X)*(R.Width*50.);
        }
        if(FVector2D::CrossProduct(In,Across)<0.)Across*=-1.;
        if(Across.Size()<124.||Across.Size()>1450.)continue;
        Out={Joint,Across,Z,FMath::Clamp((Z-Prior)/Run,-.09,.09),R.OneWay,Bridge,R,First};
        Best=Score;
    }
    return Best<1.e19;
}

template<class FHeight>
static void RetainEdge(FBatch&,const FVector&,const FVector&,const FVector&,FHeight,bool);
#include "NRBoreJunctions.inl"

static bool Sections(const NRBore::Path& Path,const FPortal& A,const FPortal& B,TArray<FSection>& Out){
    TArray<FVector2D> Points;
    Points.Add(A.Center);
    double Station=0.;
    for(int32 I=1;I+1<int32(Path.points.size());++I){
        Station+=(Path.points[I]-Path.points[I-1]).length();
        if((A.Hub>=0&&Station<A.Run+105.)||(B.Hub>=0&&Path.length-Station<B.Run+105.))continue;
        const auto V=Path.points[I];
        const FVector2D Q(V.x,V.y);
        if(A.Hub>=0&&Points.Num()==1&&FVector2D::CrossProduct(Q-A.Center,A.Across)<0.)continue;
        if(B.Hub>=0&&Path.length-Station<B.Run+950.&&FVector2D::CrossProduct(Q-B.Center,B.Across)<0.)continue;
        if((Q-Points.Last()).Size()>95.&&(Q-B.Center).Size()>95.)Points.Add(Q);
    }
    Points.Add(B.Center);
    // Ease angular changes in a clipped polyline before sweeping the arch.
    // The two real road joints remain fixed. Limit the deviation from each
    // mapped vertex so a bend cannot shorten into an adjacent carriageway.
    if(Points.Num()>2){
        const auto Source=MoveTemp(Points);
        Points.Reserve(Source.Num()*2);
        Points.Add(Source[0]);
        for(int32 I=1;I+1<Source.Num();++I){
            const auto Incoming=Source[I]-Source[I-1],Outgoing=Source[I+1]-Source[I];
            const auto D0=Incoming.GetSafeNormal(),D1=Outgoing.GetSafeNormal();
            const double Turn=(D1-D0).Size();
            if((D0|D1)<.34)return false;
            const double Run=FMath::Min(900.,FMath::Min(.38*FMath::Min(Incoming.Size(),Outgoing.Size()),
                                                    255./FMath::Max(.01,Turn)));
            if(Turn<.055||Run<145.){Points.Add(Source[I]);continue;}
            const auto L=Source[I]-D0*Run,R=Source[I]+D1*Run;
            const int32 N=FMath::Clamp(FMath::CeilToInt(Run/118.),2,8);
            for(int32 J=0;J<=N;++J){
                const double T=double(J)/N;
                Points.Add(FMath::Lerp(FMath::Lerp(L,Source[I],T),FMath::Lerp(Source[I],R,T),T));
            }
        }
        Points.Add(Source.Last());
    }
    TArray<FVector2D> Dirs;
    double Length=0.;
    for(int32 I=1;I<Points.Num();++I){
        const auto D=Points[I]-Points[I-1];
        if(D.Size()<15.||(!Dirs.IsEmpty()&&(D.GetSafeNormal()|Dirs.Last())<.64))return false;
        Dirs.Add(D.GetSafeNormal());Length+=D.Size();
    }
    if(Length<20.||Length>900000.||FMath::Abs(B.Z-A.Z)>Length*.165)return false;
    double Along=0.;
    const double Half=FMath::Clamp(Path.width*.5, FMath::Min(A.Across.Size(),B.Across.Size())*.86,
                                   FMath::Max(A.Across.Size(),B.Across.Size())*1.065);
    for(int32 I=0;I<Dirs.Num();++I){
        const double Len=(Points[I+1]-Points[I]).Size();
        const int32 Count=FMath::Max(Dirs.Num()==1?2:1,FMath::CeilToInt(Len/290.));
        for(int32 K=I?1:0;K<=Count;++K){
            const double T=double(K)/Count,S=Along+T*Len;
            FVector2D D=Dirs[I];
            if(K==Count&&I+1<Dirs.Num())D=(D+Dirs[I+1]).GetSafeNormal();
            FVector2D Across=FVector2D(-D.Y,D.X)*Half;
            const double Taper=FMath::Min(Length*.39,1420.);
            if(S<Taper)Across=FMath::Lerp(A.Across,Across,S/Taper);
            if(Length-S<Taper)Across=FMath::Lerp(-B.Across,Across,(Length-S)/Taper);
            const double Z=NRBore::profile(A.Z,B.Z,Length,S,A.Rate,-B.Rate);
            const double Feather=FMath::Min(650.,Length*.48);
            const double Flat=FMath::Max(A.Hub>=0?1.-S/Feather:0.,B.Hub>=0?1.-(Length-S)/Feather:0.);
            Out.Add({FMath::Lerp(Points[I],Points[I+1],T),Across.GetSafeNormal(),Z,Across.Size(),S,Flat});
        }
        Along+=Len;
    }
    return Out.Num()>=3;
}

// A continuous, two-sided reinforced concrete lining. The inside is a
// separate material surface from the earth side. At small cover heights
// the outside of the shell also closes the opening in the terrain.
constexpr int32 ArchSteps=12;
static FVector Ring(const FSection& S,int32 K,double Thickness){
    const double Radius=S.Half+43.+Thickness;
    const double Spring=360.;
    if(K==0||K==ArchSteps+2)return S.At(K==0?-Radius:Radius,-35.);
    const double A=(K-1)*(UE_DOUBLE_PI/ArchSteps);
    return S.At(-FMath::Cos(A)*Radius,FMath::Lerp(Spring+FMath::Sin(A)*(204.+Thickness),564.+Thickness,S.Flat));
}
static void Mouth(FBatch& M,const FSection& End,const FVector& Outward){
    const FLinearColor Face(.49f,.48f,.45f),Band(.25f,.265f,.27f);
    const FVector Pad=Outward*32.;
    for(int32 I=0;I<ArchSteps+2;++I){
        const auto L=Ring(End,I,0.),R=Ring(End,I+1,0.);
        const auto P=Ring(End,I,68.),Q=Ring(End,I+1,68.);
        const bool Flip=(FVector::CrossProduct(R-L,P-L)|Outward)<0.;
        Panel(M.Barrier,L+Pad,R+Pad,Q+Pad,P+Pad,Face,Flip);
        Panel(M.Trim,L,R,R+Pad,L+Pad,Band,Flip);
        Panel(M.Trim,P,Q,Q+Pad,P+Pad,Band,!Flip);
        Panel(M.Trim,Ring(End,I,44.)+Pad+Outward,Ring(End,I+1,44.)+Pad+Outward,
            Ring(End,I+1,50.)+Pad+Outward,Ring(End,I,50.)+Pad+Outward,Band,Flip);
    }
    for(double Side:{-1.,1.}){
        const auto P=End.At(Side*(End.Half+73.),-34.);
        Beam(M.Barrier,P-Outward*58.,P+Outward*55.,FVector(End.Right,0.)*Side*38.,135.,Stone,true);
        for(int J=0;J<3;++J){
            const auto Q=P+Up*(54.+J*28.);
            Beam(M.Trim,Q+Outward*55.,Q+Outward*57.,FVector(End.Right,0.)*26.,11.,Amber,true);
        }
    }
}
// Match the median paint on parallel dual-carriageway bores. Proximity
// at one crossing alone is insufficient. Check the heading and lateral
// separation at both ends and reject a pair that crosses over itself.
static int32 TwinSide(const NRBore::Path& Way,const std::vector<NRBore::Path>& All){
    auto Side=[](const NRBore::Point& A,const NRBore::Point& B,const NRBore::Point& P,
                 const NRBore::Point& Q,double HalfSum){
        const FVector2D D=FVector2D(B.x-A.x,B.y-A.y).GetSafeNormal();
        const FVector2D E=FVector2D(Q.x-P.x,Q.y-P.y).GetSafeNormal();
        const FVector2D Delta(P.x-A.x,P.y-A.y);
        const double Gap=FVector2D::CrossProduct(D,Delta);
        if((D|E)<.87||FMath::Abs(D|Delta)>6500.||FMath::Abs(Gap)<HalfSum*.74||FMath::Abs(Gap)>3800.)return 0;
        return Gap>0.?1:-1;
    };
    const auto& A=Way.points;
    for(const auto& Other:All){
        if(&Other==&Way||Other.layer!=Way.layer||Other.length<Way.length*.63||Way.length<Other.length*.63)continue;
        const auto& B=Other.points;
        const double HalfSum=.5*(Way.width+Other.width);
        const bool Flip=(A.front()-B.back()).length()<(A.front()-B.front()).length();
        const auto& P=Flip?B.back():B.front();
        if((A.front()-P).length()>7600.)continue;
        const int32 Entry=Side(A.front(),A[1],P,Flip?B[B.size()-2]:B[1],HalfSum);
        if(Entry&&Entry==-Side(A.back(),A[A.size()-2],Flip?B.front():B.back(),Flip?B[1]:B[B.size()-2],HalfSum))
            return Entry;
    }
    return 0;
}
static void Shell(FBatch& M,const FSection& A,const FSection& B,bool OneWay,int32 Layer,int32 Median,int32 LanesHint,bool Enclosed){
    auto& D=M.Asphalt;
    const auto Tangent=(B.At(0.)-A.At(0.)).GetSafeNormal();
    const FVector Side(A.Right,0.);
    const auto Normal=FVector::CrossProduct(Tangent,Side).GetSafeNormal();
    const int32 Base=D.V.Num();
    for(const auto* S:{&A,&B}){
        const double Width=S->Half*.02;
        const int32 LaneMode=Median<0?1:Median>0?2:OneWay?3:0;
        const int32 Lanes=NRRoadCorridor::EffectiveLaneCount(Width,LanesHint,OneWay||Median!=0);
        const FLinearColor Mark(1.f,0.f,float(Width/32.),float(1+LaneMode*8+FMath::Clamp(Lanes,1,7))/255.f);
        for(double Sign:{-1.,1.}){
            D.Vertex(S->At(Sign*S->Half),Normal,{S->Along*.01,Sign*Width*.5},Mark,Tangent);
            D.Aux.Add({8.38,8.38});
        }
    }
    D.I.Append({Base,Base+1,Base+2,Base+1,Base+3,Base+2});
    M.DriveStrips.Add({A.At(0.),B.At(0.),(A.Half+B.Half)*.5,Enclosed?FMath::Min(-1,Layer):0});
    if(!Enclosed)return;
    const FLinearColor Wall(.29f,.292f,.284f),Liner(.145f,.16f,.16f),Crown(.078f,.083f,.086f);
    for(int32 I=0;I<ArchSteps+2;++I){
        Panel(M.Barrier,Ring(A,I,0.),Ring(B,I,0.),Ring(B,I+1,0.),Ring(A,I+1,0.),
              I==0||I==ArchSteps+1?Wall:Crown,true);
        Panel(M.Barrier,Ring(A,I,43.),Ring(B,I,43.),Ring(B,I+1,43.),Ring(A,I+1,43.),Liner);
    }
    for(double Sign:{-1.,1.}){
        const auto L=A.At(Sign*(A.Half+21.)),R=B.At(Sign*(B.Half+21.));
        Beam(M.Concrete,L-Up*17.,R-Up*17.,Side*22.,33.,Stone);
        const auto X=A.At(Sign*(A.Half+42.)),Y=B.At(Sign*(B.Half+42.));
        Panel(M.Trim,X+Up*86.,Y+Up*86.,Y+Up*98.,X+Up*98.,Pale,Sign<0.);
        Panel(M.Trim,X+Up*99.,Y+Up*99.,Y+Up*104.,X+Up*104.,Amber,Sign<0.);
        const auto C=A.At(Sign*(A.Half*.69),456.),E=B.At(Sign*(B.Half*.69),456.);
        Beam(M.Trim,C,E,Side*7.,8.,Dark);
        if(FMath::FloorToInt(A.Along/880.)!=FMath::FloorToInt(B.Along/880.)){
            const auto lamp=(C+E)*.5-Up*8.;
            Beam(M.Trim,lamp-Tangent*54.,lamp+Tangent*54.,Side*12.,8.,Steel,true);
            Beam(M.Paint,lamp-Tangent*50.-Up*2.,lamp+Tangent*50.-Up*2.,Side*9.,2.,FLinearColor(1.f,.95f,.76f),true);
            Beam(M.Trim,X+Up*75.,X+Tangent*12.+Up*75.,Side*3.,16.,Amber,true);
        }
    }
}

// Clip the actual triangles, not a whole column of the landscape. Lock the
// cut to the two road cross sections and keep the upper planes in the lining.
static bool Prism(const FSection& A,const FSection& B,double PadA,double PadB,
                  NRRoadTrench::Cut& Cut,bool Roof){
    int32 Index=0;
    for(const auto& P:{A.At(-A.Half-PadA),B.At(-B.Half-PadB),B.At(B.Half+PadB),A.At(A.Half+PadA)})
        Cut.p[Index++]={P.X,P.Y,P.Z};
    if(!Cut.prepare())return false;
    const auto D=B.P-A.P;
    const auto Side=(A.Right+B.Right).GetSafeNormal();
    const auto Forward=FVector2D(Side.Y,-Side.X);
    if((D|Forward)<1.)return false;
    const auto G=Forward*((B.Z-A.Z)/(D|Forward));
    Cut.limits.reserve(Roof?8:1);
    Cut.limits.push_back({-G.X,-G.Y,1.,(G|A.P)-A.Z+24.});
    if(Roof){
        // Six chords lie between the inner and outer arch. Take the higher
        // supporting plane at a bend so the visible face stays unobstructed.
        for(int32 I=1;I<ArchSteps+1;I+=2){
            const FVector L=Ring(A,I,26.),R=Ring(A,I+2,26.);
            const FVector M=Ring(B,I,26.),N=Ring(B,I+2,26.);
            auto Axis=FVector::CrossProduct((M-L)+(N-R),(R-L)+(N-M)).GetSafeNormal();
            if(Axis.Z>0.)Axis*=-1.;
            if(Axis.Z>-.001)return false;
            const double Limit=FMath::Min(FMath::Min(Axis|L,Axis|R),FMath::Min(Axis|M,Axis|N));
            Cut.limits.push_back({Axis.X,Axis.Y,Axis.Z,-Limit});
        }
    }
    return true;
}
#include "NRBoreSweep.inl"
#include "NRBoreCover.inl"
template<class FGround>
static bool Opening(const FSection& A,const FSection& B,FGround Ground,TArray<NRRoadTrench::Cut>& Cuts){
    NRRoadTrench::Cut Cut;
    if(!Prism(A,B,64.,64.,Cut,true))return false;
    // Even a deep section participates in clipping. Coarse triangles can
    // span a hollow missed by point samples. Only reserve surface scenery
    // near an actual exposure, never clear a swath across the mountain.
    Cut.daylight=false;
    for(const auto* S:{&A,&B})for(double Sign:{-1.,0.,1.}){
        const auto P=S->At(Sign*(S->Half+64.));
        const double Cover=Ground(FVector2D(P))-P.Z;
        Cut.daylight|=Cover>=-25.&&Cover<=610.;
    }
    Cuts.Add(MoveTemp(Cut));
    return true;
}

// Bridges are not draped over the DEM. In particular their last few metres
// can intersect the flank of the hill even before the mapped portal starts.
template<class FGround>
static bool Approach(FBatch& M,const FPortal& Portal,const NRViaduct::FTable& Decks,
                     FGround Ground,TArray<NRRoadTrench::Cut>& Cuts){
    if(Portal.Hub>=0)return true;
    if(Portal.Virtual){
        // At a missing mouth the exposed apron is part of the driving
        // surface. At a known paved joint only clear the terrain wedge.
        const auto D=FVector2D(-Portal.Across.Y,Portal.Across.X).GetSafeNormal();
        const double Length=Portal.Loose?FMath::Clamp(750.+FMath::Max(0.,Ground(Portal.Center)-Portal.Z)*7.,750.,7200.):425.;
        const int32 Count=FMath::Max(2,FMath::CeilToInt(Length/155.));
        FSection Prev{Portal.Center,-Portal.Across.GetSafeNormal(),Portal.Z,Portal.Across.Size(),0.};
        const double Finish=Ground(Portal.Center+D*Length)+5.;
        for(int32 I=1;I<=Count;++I){
            const double S=I*Length/Count;
            const double Z=Portal.Loose?NRBore::profile(Portal.Z,Finish,Length,S,-Portal.Rate,0.):Portal.Z-S*Portal.Rate;
            FSection Next{Portal.Center+D*S,Prev.Right,Z,Prev.Half,S};
            NRRoadTrench::Cut Cut;
            if(!Prism(Prev,Next,62.-55.*Prev.Along/Length,62.-55.*S/Length,Cut,false))return false;
            if(Portal.Loose){
                auto& Floor=M.Asphalt;
                const int32 Base=Floor.V.Num();
                const auto T=(Next.At(0.)-Prev.At(0.)).GetSafeNormal();
                const auto Normal=FVector::CrossProduct(T,FVector(Prev.Right,0.)).GetSafeNormal();
                for(const auto* Row:{&Prev,&Next})for(double Side:{-1.,1.}){
                    Floor.Vertex(Row->At(Row->Half*Side),Normal,{Row->Along*.01,Side*Row->Half*.01},
                        {1.f,0.f,float(Row->Half/1600.),float(Portal.OneWay?26:3)/255.f},T);
                    Floor.Aux.Add({8.38,8.38});
                }
                Floor.I.Append({Base,Base+1,Base+2,Base+1,Base+3,Base+2});
                M.DriveStrips.Add({Prev.At(0.),Next.At(0.),Prev.Half,0});
                for(double K:{-1.,1.}){
                    const auto A=Prev.At(Prev.Half*K),B=Next.At(Next.Half*K);
                    const double H0=Ground(FVector2D(A))-A.Z,H1=Ground(FVector2D(B))-B.Z;
                    if(FMath::Max(H0,H1)>32.)Panel(M.Barrier,A-Up*25.,B-Up*25.,B+Up*FMath::Max(H1,0.),
                        A+Up*FMath::Max(H0,0.),Stone,K<0.);
                    if(FMath::Min(H0,H1)< -26.)Panel(M.Barrier,A,B,B+Up*FMath::Min(H1-15.,-12.),
                        A+Up*FMath::Min(H0-15.,-12.),Stone,K<0.);
                }
            }
            Cuts.Add(MoveTemp(Cut));Prev=Next;
        }
        return true;
    }
    const auto& R=Portal.Arm;
    const bool First=Portal.AtStart;
    const FDeck Deck{R,M,Ground,&Decks};
    const double Length=FMath::Min(R.Length,Portal.Bridge?3600.:520.);
    const int32 Count=FMath::Max(1,FMath::CeilToInt(Length/165.));
    FSection Prev{Portal.Center,-Portal.Across.GetSafeNormal(),Portal.Z,Portal.Across.Size(),0.};
    const auto Wing=[&](const FSection& S){return FMath::Lerp(61.,12.,FMath::Min(S.Along/525.,1.));};
    for(int32 I=1;I<=Count;++I){
        const double S=Length*I/Count;
        const double T=First?S/R.Length:1.-S/R.Length;
        const auto Slice=Deck.Slice(T);
        const auto Across=FVector2D(First?Slice.R-Slice.L:Slice.L-Slice.R)*.5;
        FSection Next{FMath::Lerp(R.A,R.B,T),Across.GetSafeNormal(),
            Portal.Bridge?Slice.At(.5).Z:Portal.Z-S*Portal.Rate,Across.Size(),S};
        const double W0=Wing(Prev),W1=Wing(Next);
        NRRoadTrench::Cut Cut;
        if(!Prism(Prev,Next,W0,W1,Cut,false))return false;
        bool Intrusion=false;
        for(const auto* End:{&Prev,&Next})for(double Side:{-1.,0.,1.}){
            const auto P=End->At(Side*(End->Half+Wing(*End)));
            Intrusion|=Ground(FVector2D(P))>P.Z-3.;
        }
        if(Portal.Bridge||Intrusion){
            if(Intrusion){
                for(double Sign:{-1.,1.}){
                    const auto A=Prev.At(Sign*(Prev.Half+W0-4.));
                    const auto B=Next.At(Sign*(Next.Half+W1-4.));
                    const double HA=FMath::Clamp(Ground(FVector2D(A))-A.Z+28.,0.,1800.);
                    const double HB=FMath::Clamp(Ground(FVector2D(B))-B.Z+28.,0.,1800.);
                    if(FMath::Max(HA,HB)<13.)continue;
                    Panel(M.Barrier,A-Up*32.,B-Up*32.,B+Up*HB,A+Up*HA,Stone,Sign<0.);
                    Beam(M.Trim,A+Up*HA,B+Up*HB,FVector(Prev.Right,0.)*9.,8.,Steel);
                }
            }
            Cut.daylight=Intrusion;
            Cuts.Add(MoveTemp(Cut));
        }
        Prev=Next;
    }
    return true;
}

static FIntPoint FloorCell(const FVector& P){
    return FIntPoint(FMath::FloorToInt(P.X/1800.),FMath::FloorToInt(P.Y/1800.));
}
} // namespace NRTransportTunnel

void ANRGameMode::BuildTransportTunnels(){
    using namespace NRTransportTunnel;
    BoreCuts.Reset();
    BoreApproaches.Reset();
    BoreFloors.Reset();
    if(bTunnelLocalGeo||GridN<2||TileWidth<1)return;
    const auto& Paths=CorridorGraph.Bores;
    if(Paths.empty())return;
    const auto Height=[&](FVector2D V){return GroundHeight(V.X,V.Y);};
    TMap<FIntPoint,TArray<FSpan>> Ends;
    TMultiMap<FIntPoint,FSpan> Fragments;
    const auto Bin=[](FVector2D P){return FIntPoint(FMath::FloorToInt(P.X/300.),FMath::FloorToInt(P.Y/300.));};
    for(const auto& Path:Paths)for(auto Q:{Path.points.front(),Path.points.back()}){
        const auto Cell=Bin({Q.x,Q.y});
        for(int32 Y=-1;Y<=1;++Y)for(int32 X=-1;X<=1;++X)Ends.FindOrAdd(Cell+FIntPoint(X,Y));
    }
    for(const auto& Item:ObjectTiles)for(const auto& Row:Item.Value.Roads){
        FSpan Arm;
        if(!Arm.Read(Row)||Arm.Tube||Arm.Steps||Arm.Foot||Arm.NonMotor)continue;
        if(Arm.Length<62.){
            if(Arm.Deck)Fragments.Add(Bin((Arm.A+Arm.B)*.5),Arm);
            continue;
        }
        auto* Left=Ends.Find(Bin(Arm.A));auto* Right=Ends.Find(Bin(Arm.B));
        if(!Left&&!Right)continue;
        if(Arm.Deck){Arm.BindLandings(RiverRoadSupports);Arm.BindProfile(Viaducts);}
        if(Left)Left->Add(Arm);
        if(Right&&Right!=Left)Right->Add(Arm);
    }
    auto Match=[&](NRBore::Point P,NRBore::Point Q,FPortal& Portal){
        const FVector2D V(P.x,P.y),Axis=FVector2D(Q.x-P.x,Q.y-P.y).GetSafeNormal();
        TArray<FSpan> Nearby;
        const auto Cell=Bin(V);
        for(int32 I=-1;I<=1;++I)for(int32 J=-1;J<=1;++J)
            if(const auto* Local=Ends.Find(Cell+FIntPoint(I,J)))Nearby.Append(*Local);
        return FindPortal(Nearby,V,Axis,CorridorGraph,Viaducts,Height,Portal);
    };
    const auto RegisterFloor=[&](const FNRLaneSupport::FStrip& S){
        const FVector Pad(S.Half+65.,S.Half+65.,0.);
        const auto Lo=FloorCell(S.A.ComponentMin(S.B)-Pad),Hi=FloorCell(S.A.ComponentMax(S.B)+Pad);
        for(int32 X=Lo.X;X<=Hi.X;++X)for(int32 Y=Lo.Y;Y<=Hi.Y;++Y)
            BoreFloors.FindOrAdd(FIntPoint(X,Y)).Add(S);
    };
    auto RegisterCuts=[&](const TArray<NRRoadTrench::Cut>& Cuts){
        const double Span=RegionSize*100./TileWidth,Half=RegionSize*50.;
        auto CellIndex=[&](double X){return FMath::Clamp(FMath::FloorToInt((X+Half)/Span),0,TileWidth-1);};
        for(const auto& Cut:Cuts){
            const int32 X0=CellIndex(Cut.top),X1=CellIndex(Cut.bottom);
            const int32 Y0=CellIndex(-Cut.right),Y1=CellIndex(-Cut.left);
            for(int32 Y=Y0;Y<=Y1;++Y)for(int32 X=X0;X<=X1;++X){
                const int32 Section=Y*TileWidth+X;
                BoreCuts.FindOrAdd(Section).Add(Cut);
                TransportSections.Add(Section);
            }
        }
    };
    TArray<FPlan> Plans;
    TMap<int32,FHub> Hubs;
    PlanNetwork(Paths,CorridorGraph,Match,Height,Plans,Hubs);
    // Roof tests use one immutable network. Adding open approach lanes
    // immediately made a later parallel bore depend on iteration order.
    struct FOpenLane { FNRLaneSupport::FStrip Strip; bool OneWay; int32 Lanes; };
    TArray<FOpenLane> OpenLanes;
    NRStreets::FPavement InferredPaving;
    int32 Built=0,Missing=0,Failed=0;
    for(int32 Index=0;Index<Plans.Num();++Index){
        auto& Plan=Plans[Index];
        if(!Plan.Ready){++Missing;continue;}
        const auto& Way=Paths[Index];
        auto& From=Plan.Ends[0];auto& To=Plan.Ends[1];
        TArray<NRTransportTunnel::FSection> Rings;
        if(!FormSweep(Way,From,To,Rings)){
            UE_LOG(LogTemp,Verbose,TEXT("NightRelay tunnel held for grade | %.1f m | %.1f -> %.1f"),Way.length*.01,From.Z*.01,To.Z*.01);
            ++Failed;continue;
        }
        const auto Envelope=ResolveRoof(Way,Rings,CorridorGraph.Driving,Height);
        const int32 Median=(From.Arm.Fast||To.Arm.Fast)?TwinSide(Way,Paths):0;
        const int32 Lanes=Way.lanes>0?Way.lanes:From.Arm.DeckLanes>0?From.Arm.DeckLanes:To.Arm.DeckLanes;
        FBatch Batch;
        TArray<NRRoadTrench::Cut> Cuts;
        bool Valid=true;
        for(int32 I=1;I<Rings.Num();++I){
            const auto& A=Rings[I-1];const auto& B=Rings[I];
            const bool Roof=Envelope.Closed[I]!=0;
            if(Roof){
                if(!Opening(A,B,Height,Cuts)){Valid=false;break;}
            }else{
                if(!OpenAir(Batch,A,B,Height,Cuts,Envelope.Excavate[I]!=0)){
                    Valid=false;break;
                }
            }
            Shell(Batch,A,B,Way.oneWay||From.OneWay||To.OneWay,Way.layer,Median,Lanes,Roof);
            if(Roof&&(I==1?From.Hub<0:!Envelope.Closed[I-1]))
                Mouth(Batch,A,(A.At(0.)-B.At(0.)).GetSafeNormal2D());
            if(Roof&&(I+1==Rings.Num()?To.Hub<0:!Envelope.Closed[I+1]))
                Mouth(Batch,B,(B.At(0.)-A.At(0.)).GetSafeNormal2D());
        }
        if(!Valid||(Envelope.Any&&(
            (!Envelope.Obstructed[1]&&!Approach(Batch,From,Viaducts,Height,Cuts))||
            (!Envelope.Obstructed.Last()&&!Approach(Batch,To,Viaducts,Height,Cuts))))){
            UE_LOG(LogTemp,Verbose,TEXT("NightRelay tunnel held for clearance | %.1f m"),Way.length*.01);
            ++Failed;continue;
        }
        NRPassage::Trim(Batch.Barrier,CorridorGraph.Driving,0,true);
        NRPassage::Trim(Batch.Trim,CorridorGraph.Driving,0,true);
        auto* Mesh=Batch.Publish(GetWorld(),SurfaceMaterial,true,CityAsphaltMaterial.Get());
        if(!Mesh){++Failed;continue;}
        // Register no terrain cut until the complete colliding road exists.
        FCollisionQueryParams Trace(SCENE_QUERY_STAT(NRBoreFloor),true);
        for(int32 I=1;I<Rings.Num()&&Valid;++I){
            const auto& A=Rings[I-1];const auto& B=Rings[I];
            for(double F:{-.7,0.,.7}){
                const auto P=(A.At(A.Half*F)+B.At(B.Half*F))*.5;
                FHitResult Hit;
                if(!Mesh->LineTraceComponent(Hit,P+Up*46.,P-Up*46.,Trace)||
                   Hit.ImpactNormal.Z<.84||FMath::Abs(Hit.ImpactPoint.Z-P.Z)>18.){
                    Valid=false;break;
                }
            }
        }
        if(!Valid){
            UE_LOG(LogTemp,Verbose,TEXT("NightRelay tunnel held for floor support | %.1f m"),Way.length*.01);
            Mesh->GetOwner()->Destroy();++Failed;continue;
        }
        // Cook the adjoining bridge spans with the bore, even when the far
        // portal's object tile has not streamed in yet. The normal road pass
        // must not create a second set of parapets at these joints.
        FBatch Bridges;
        TSet<const FJsonValue*> Owned;
        for(const auto* Portal:{&From,&To}){
            if(!Portal->Bridge)continue;
            const FSpan& R=Portal->Arm;
            if(BoreApproaches.Contains(R.SourceKey)||Owned.Contains(R.SourceKey))continue;
            FDeck Adapter{R,Bridges,Height,&Viaducts};
            Adapter.Corridors=&CorridorGraph;
            const int32 Sign=(Portal==&From?-1:1)*(Portal->AtStart?1:-1);
            Adapter.MedianSide=int8(Median*Sign);
            Adapter.Surface(FMath::Clamp(FMath::CeilToInt(R.Length/150.),1,1000),2);
            Owned.Add(R.SourceKey);
            // A few centimetres of a source way can remain after its flag
            // changes. Absorb only bridge fragments inside this exact seam.
            const auto Cell=Bin(Portal->Center);
            for(int32 I=-1;I<=1;++I)for(int32 J=-1;J<=1;++J){
                for(auto It=Fragments.CreateConstKeyIterator(Cell+FIntPoint(I,J));It;++It){
                    const auto& F=It.Value();
                    if(F.Grade!=R.Grade||FMath::Max((F.A-Portal->Center).Size(),(F.B-Portal->Center).Size())>75.)continue;
                    if(FMath::Abs(((F.B-F.A)/F.Length)|((R.B-R.A)/R.Length))>.85)Owned.Add(F.SourceKey);
                }
            }
        }
        if(!Bridges.DriveStrips.IsEmpty()){
            NRPassage::Trim(Bridges.Barrier,CorridorGraph.Driving,0,true);
            NRPassage::Trim(Bridges.Trim,CorridorGraph.Driving,0,true);
            auto* Connector=Bridges.Publish(GetWorld(),SurfaceMaterial,true,CityAsphaltMaterial.Get());
            if(!Connector){Mesh->GetOwner()->Destroy();++Failed;continue;}
            Connector->ComponentTags.Add(TEXT("NRRoadDeck"));
            Connector->ComponentTags.Add(TEXT("NRPortalBridge"));
            CorridorGraph.Meshes.Add(Connector);
            TrafficRuntime.LaneDecks().Publish(Connector,Bridges.DriveStrips);
            BoreApproaches.Append(Owned);
        }
        Mesh->ComponentTags.Add(TEXT("NRRoadDeck"));
        if(Envelope.Any)Mesh->ComponentTags.Add(TEXT("NRMappedBore"));
        else Mesh->ComponentTags.Add(TEXT("NRPhysicalPavement"));
        CorridorGraph.Meshes.Add(Mesh);
        TrafficRuntime.LaneDecks().Publish(Mesh,Batch.DriveStrips);
        for(const auto& S:Batch.DriveStrips){
            if(S.Grade<0||Height(FVector2D((S.A+S.B)*.5))>(S.A.Z+S.B.Z)*.5+45.)RegisterFloor(S);
            if(!S.Grade)OpenLanes.Add({S,Way.oneWay,Lanes});
        }
        // Keep the same recovery rule where a bridge passes into the cut.
        // Do not classify an entire elevated span as an underground road.
        for(const auto& S:Bridges.DriveStrips){
            const auto Mid=(S.A+S.B)*.5;
            if(Height(FVector2D(Mid))>Mid.Z)RegisterFloor(S);
        }
        RegisterCuts(Cuts);
        if(Way.inferred&&!CorridorGraph.AwaitingFloors.IsEmpty()){
            const auto& D=Batch.Asphalt;
            for(int32 Face=0;Face+2<D.I.Num();Face+=3)
                InferredPaving.Add(D.V[D.I[Face]],D.V[D.I[Face+1]],D.V[D.I[Face+2]],FVector2D::ZeroVector,0.);
        }
        for(const auto* End:{&From,&To})if(End->Hub>=0)Hubs.FindChecked(End->Hub).Live.Add(*End);
        ++Built;
        UE_LOG(LogTemp,Display,TEXT("NightRelay mapped bore | %.1f m | %.1f %.1f %.1f -> %.1f %.1f %.1f | %d cuts | %d wheel probes"),
            Way.length*.01,From.Center.X*.01,From.Center.Y*.01,From.Z*.01,To.Center.X*.01,To.Center.Y*.01,To.Z*.01,Cuts.Num(),3*(Rings.Num()-1));
    }
    for(auto& Entry:Hubs){
        auto& Hub=Entry.Value;
        if(Hub.Live.IsEmpty())continue;
        FBatch Hall;
        TArray<NRRoadTrench::Cut> Cuts;
        const double GroundAtHall=Height(Hub.P);
        bool Enclosed=GroundAtHall-Hub.Floor>=593.&&
            !CorridorGraph.Driving.Occupied(Hub.P,Hub.Floor+222.,85.,426.);
        for(const auto& Port:Hub.Live){
            for(const double Side:{-1.,0.,1.})
                if(CorridorGraph.Driving.Occupied(Port.Center+Port.Across*Side,Hub.Floor+222.,60.,426.))Enclosed=false;
        }
        BuildHall(Hub,Hall,Cuts,GroundAtHall,Enclosed,Height,CorridorGraph.Driving);
        NRPassage::Trim(Hall.Barrier,CorridorGraph.Driving,0,true);
        NRPassage::Trim(Hall.Trim,CorridorGraph.Driving,0,true);
        auto* Mesh=Hall.Publish(GetWorld(),SurfaceMaterial,true,CityAsphaltMaterial.Get());
        if(!Mesh){++Failed;continue;}
        Mesh->ComponentTags.Add(TEXT("NRRoadDeck"));
        if(Enclosed)Mesh->ComponentTags.Add(TEXT("NRMappedBore"));
        else Mesh->ComponentTags.Add(TEXT("NRPhysicalPavement"));
        Mesh->ComponentTags.Add(TEXT("NRBoreJunction"));
        CorridorGraph.Meshes.Add(Mesh);
        TrafficRuntime.LaneDecks().Publish(Mesh,Hall.DriveStrips);
        if(Enclosed||GroundAtHall>Hub.Floor+45.)for(const auto& Strip:Hall.DriveStrips)RegisterFloor(Strip);
        RegisterCuts(Cuts);
    }
    if(!InferredPaving.Faces.IsEmpty())for(const auto& Gap:CorridorGraph.AwaitingFloors){
        bool Complete=true;
        for(int32 K=0;K<Gap.Samples;++K){
            const auto P=FMath::Lerp(Gap.A,Gap.B,(K+.5)/Gap.Samples);
            double Z=0.,Distance=0.;
            if(!CorridorGraph.Paved.Sample(P,32.,Z,Distance)&&!InferredPaving.Sample(P,32.,Z,Distance)){
                Complete=false;break;
            }
        }
        if(Complete)CorridorGraph.OwnedRows.Add(Gap.Row);
    }
    CorridorGraph.AwaitingFloors.Reset();
    for(const auto& Lane:OpenLanes){
        const auto& S=Lane.Strip;
        CorridorGraph.Driving.Add(FVector2D(S.A),FVector2D(S.B),S.Half,S.Half,S.A.Z,S.B.Z,
            INDEX_NONE,nullptr,Lane.OneWay?NRDriveSpace::OneWay:0,Lane.Lanes);
    }
    UE_LOG(LogTemp,Display,TEXT("NightRelay tunnel graph | %d built | %d awaiting approaches | %d invalid"),Built,Missing,Failed);
}

// Keep terrain queries meaningful on the hilltop. Only recover a character
// onto a lower floor if their feet are already within this bore's envelope.
bool ANRGameMode::BoreFloorNear(const FVector& Feet,double& OutZ)const{
    const auto* Entries=BoreFloors.Find(NRTransportTunnel::FloorCell(Feet));
    const auto& Net=CorridorGraph.Railway;
    const auto* Rail=Net.Floors.Find(Net.Bin(FVector2D(Feet)));
    if(!Entries&&!Rail)return false;
    double Best=1.e20;
    auto Sample=[&](const auto& Strips){
    for(const auto& S:Strips){
        const FVector2D D(S.B-S.A),Delta(Feet-S.A);
        const double T=FMath::Clamp((D|Delta)/FMath::Max(1.,D.SizeSquared()),0.,1.);
        const double Gap2=(Delta-D*T).SizeSquared();
        if(Gap2>FMath::Square(S.Half+50.))continue;
        const double Z=FMath::Lerp(S.A.Z,S.B.Z,T),H=Feet.Z-Z;
        if(H< -285.||H>390.)continue;
        const double Score=Gap2+H*H;
        if(Score<Best){Best=Score;OutZ=Z;}
    }};
    if(Entries)Sample(*Entries);
    if(Rail)Sample(*Rail);
    return Best<1.e19;
}
