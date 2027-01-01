// Local road markings are derived from the installed driving surfaces, never
// from landscape ray casts. Mapped paint has first claim on each location.
namespace NRStreetFlow {
using NRDriveSpace::FArm;
using NRDriveSpace::FIntersection;
using NRDriveSpace::FNetwork;
using NRDriveSpace::FStrip;
using FGroup=std::vector<NRRoadPaint::Quad>;
static FVector2D Right(FVector2D D){return {-D.Y,D.X};}
static double Gap(FVector2D P,FVector2D A,FVector2D B){
    const FVector2D AB=B-A;
    const double T=FMath::Clamp(((P-A)|AB)/FMath::Max(1.,AB.SizeSquared()),0.,1.);
    return (P-A-AB*T).Size();
}
static double Separation(FVector2D A,FVector2D B,FVector2D P,FVector2D Q){
    const double C=FVector2D::CrossProduct(B-A,Q-P);
    if(FMath::Abs(C)>1.e-6){
        const double S=FVector2D::CrossProduct(P-A,Q-P)/C;
        const double T=FVector2D::CrossProduct(P-A,B-A)/C;
        if(S>=0.&&S<=1.&&T>=0.&&T<=1.)return 0.;
    }
    return FMath::Min(FMath::Min(Gap(A,P,Q),Gap(B,P,Q)),FMath::Min(Gap(P,A,B),Gap(Q,A,B)));
}
static void Stroke(FGroup& G,FVector2D A,FVector2D B,double W,double End=-1.){
    const auto N=Right((B-A).GetSafeNormal());
    if((B-A).SizeSquared()<.25)return;
    const auto L=A-N*(W*.5),R=A+N*(W*.5),X=B-N*((End<0.?W:End)*.5),Y=B+N*((End<0.?W:End)*.5);
    G.push_back(NRRoadPaint::Quad{{{{L.X,L.Y},0.},{{R.X,R.Y},0.},{{X.X,X.Y},0.},{{Y.X,Y.Y},0.}}});
}
enum class EUse:uint8 { Cross,NoCross,Stop,Other,Turn,Island };
struct FZone { FVector2D A,B; double Radius; EUse Use; double Z=1.e12; };
struct FSite { FVector2D A,B; double Width; bool Lines; bool Deck=false; };
struct FDirective {
    FVector2D Anchor,Axis;
    FString Masks;
    double Length=0.,Half=0.;
    int32 Lanes=0;
    bool One=false,Left=false,Gore=false;
};
struct FNotice { FVector2D P,Facing; double Z; int32 Face; double Width; };
struct FState {
    TArray<FZone> Claims;
    TArray<FSite> Sites;
    TArray<FDirective> Directives;
    TArray<int32> Junctions,WarningSites;
    TArray<FVector2D> Signals;
    TArray<FNotice> Notices;
    FNRMeshData Paint;
    bool Left=false,JP=false;
    void Reset(){
        Claims.Reset();ClaimCells.Reset();Sites.Reset();Directives.Reset();Junctions.Reset();WarningSites.Reset();Signals.Reset();Notices.Reset();Paint=FNRMeshData{};
        Left=JP=false;
    }
    // Fronts of two aligned zebra crossings may end either side of the
    // same refuge. Their long axes have disjoint intervals even though
    // the rounded collision radii used for arrows would overlap.
    static bool SeparateEnds(FVector2D A,FVector2D B,const FZone& C){
        const auto Axis=(B-A).GetSafeNormal();
        const auto Other=(C.B-C.A).GetSafeNormal();
        if(FMath::Abs(Axis|Other)<.978)return false;
        const double S=(C.A-A)|Axis,T=(C.B-A)|Axis;
        const double Turn=FMath::Abs(FVector2D::CrossProduct(Axis,Other))*C.Radius;
        return FMath::Max(S,T)+Turn<=-7.||FMath::Min(S,T)-Turn>=(B-A).Size()+7.;
    }
    TMap<FIntPoint,TArray<int32>> ClaimCells;
    static FIntPoint Corner(FVector2D A,FVector2D B,double R,bool High){
        const double Sign=High?1.:-1.;
        return FNetwork::Cell({(FMath::Max(A.X*Sign,B.X*Sign)+R)*Sign,
                               (FMath::Max(A.Y*Sign,B.Y*Sign)+R)*Sign});
    }
    void Claim(FZone C){
        if(C.A.ContainsNaN()||C.B.ContainsNaN()||!(C.Radius>=0.&&C.Radius<4200.)||
            (C.A-C.B).SizeSquared()>FMath::Square(12500.)||Claims.Num()>=32768)return;
        const auto Lo=Corner(C.A,C.B,C.Radius,false),Hi=Corner(C.A,C.B,C.Radius,true);
        const int32 I=Claims.Add(C);
        for(int32 X=Lo.X;X<=Hi.X;++X)for(int32 Y=Lo.Y;Y<=Hi.Y;++Y)
            ClaimCells.FindOrAdd(FIntPoint(X,Y)).Add(I);
    }
    bool CrossingOver(FVector A,FVector B,double Extra)const{
        const FVector2D P(A),Q(B);
        if(A.ContainsNaN()||B.ContainsNaN()||FVector::DistSquared2D(A,B)>FMath::Square(12500.))return true;
        const auto Lo=Corner(P,Q,Extra,false),Hi=Corner(P,Q,Extra,true);
        for(int32 X=Lo.X;X<=Hi.X;++X)for(int32 Y=Lo.Y;Y<=Hi.Y;++Y){
            const auto* List=ClaimCells.Find(FIntPoint(X,Y));
            if(!List)continue;
            for(int32 Id:*List){
                const auto& Other=Claims[Id];
                if(Other.Use!=EUse::Cross)continue;
                if(Other.Z<1.e11&&FMath::Abs(Other.Z-(A.Z+B.Z)*.5)>145.)continue;
                if(Separation(P,Q,Other.A,Other.B)<Other.Radius+Extra)return true;
            }
        }
        return false;
    }
    bool Free(FVector2D A,FVector2D B,double R,bool ForWalk=false,double Z=1.e12)const{
        if(A.ContainsNaN()||B.ContainsNaN()||!(R>=0.&&R<4200.)||(A-B).SizeSquared()>FMath::Square(12500.))return false;
        const double Extra=ForWalk?166.:18.;
        const auto Lo=Corner(A,B,R+Extra,false),Hi=Corner(A,B,R+Extra,true);
        for(int32 X=Lo.X;X<=Hi.X;++X)for(int32 Y=Lo.Y;Y<=Hi.Y;++Y){
            const auto* List=ClaimCells.Find(FIntPoint(X,Y));
            if(!List)continue;
            for(int32 Id:*List){
                const auto& Item=Claims[Id];
                if(!ForWalk&&Item.Use==EUse::NoCross)continue;
                if(Z<1.e11&&Item.Z<1.e11&&FMath::Abs(Z-Item.Z)>173.)continue;
                if(ForWalk&&Item.Use==EUse::Cross&&SeparateEnds(A,B,Item))continue;
                const double Pad=ForWalk&&(Item.Use==EUse::Cross||Item.Use==EUse::NoCross)?166.:18.;
                const double Limit=R+Item.Radius+Pad;
                if(FMath::Min(A.X,B.X)>FMath::Max(Item.A.X,Item.B.X)+Limit||
                   FMath::Min(A.Y,B.Y)>FMath::Max(Item.A.Y,Item.B.Y)+Limit||
                   FMath::Min(Item.A.X,Item.B.X)>FMath::Max(A.X,B.X)+Limit||
                   FMath::Min(Item.A.Y,Item.B.Y)>FMath::Max(A.Y,B.Y)+Limit)continue;
                if(Separation(A,B,Item.A,Item.B)<Limit)return false;
            }
        }
        return true;
    }
};
struct FSurvey {
    FVector2D C,D,N;
    double Z=0.,Half=0.,Median=0.;
    int32 Lanes=0;
    uint16 Flags=0;
    bool Has(uint16 Mask)const{return (Flags&Mask)!=0;}
};
struct FGuide {
    const FNetwork& Roads;
    const NRStreets::FPavement& Surface;
    FState& State;
    TArray<FVector>& Kerbs;
    bool Asphalt=true;
    const NRCorridorGraph::FState* Streets=nullptr;
    // A point is usable only when its own, grade-matched asphalt is visible.
    bool Sample(FVector2D P,double Level,double& Z,double Tolerance=135.)const{
        double Distance=0.;
        if(Surface.Sample(P,0.,Z,Distance)&&FMath::Abs(Z-Level)<=Tolerance)return true;
        double Best=Tolerance;
        bool Found=false;
        const FVector2D E(.5,.5);
        Surface.Visit(P-E,P+E,[&](const NRStreets::FPavement::FTriangle& F){
            const FVector2D AP=P-FVector2D(F.A),AB(F.B-F.A),AC(F.C-F.A);
            const double S=FVector2D::CrossProduct(AP,AC)/F.Det,T=FVector2D::CrossProduct(AB,AP)/F.Det;
            if(S<-.001||T<-.001||S+T>1.001)return;
            const double H=F.A.Z+S*(F.B.Z-F.A.Z)+T*(F.C.Z-F.A.Z);
            if(FMath::Abs(H-Level)>Best)return;
            Best=FMath::Abs(H-Level);Z=H;Found=true;
        });
        return Found;
    }
    bool Read(FVector2D P,FVector2D Axis,double Level,FSurvey& Out,double Reach=200.)const{
        double Best=1.e12;
        Roads.Visit(P,[&](const FStrip& R){
            const double Along=R.Run(P),T=R.T(P),H=R.Half(T),Z=R.Z(T);
            const double Over=FMath::Max3(0.,-Along,Along-R.Length);
            if(Over>Reach||FMath::Abs(Z-Level)>175.||(R.Has(NRDriveSpace::Motorway)&&Axis.IsNearlyZero()))return;
            const double Across=(P-R.A)|R.Right();
            if(FMath::Abs(Across)>H+Reach)return;
            const double Cos=Axis.IsNearlyZero()?1.:FMath::Abs(R.Dir|Axis);
            if(Cos<.785)return;
            const double Rank=Over*2.+FMath::Abs(Across)+FMath::Abs(Z-Level)*.74+(1.-Cos)*1700.;
            if(Rank>=Best)return;
            const FVector2D D=(R.Dir|Axis)<0.?-R.Dir:R.Dir;
            Out={P-R.Right()*Across,D,Right(D),Z,H,R.Median,R.Lanes,R.Flags};
            Best=Rank;
        });
        return Best<1.e11;
    }
    bool Draw(const FGroup& G,double Elevation,bool Crossing=false,double Cover=.72)const{
        if(G.empty()||G.size()>225||State.Paint.V.Num()>=92500)return false;
        const auto White=Asphalt?FLinearColor(.8f,.8f,0.f,1.f):FLinearColor(.72f,.71f,.68f,1.f);
        return NRPavementPaint::Project(Surface,G,White,
                                         Crossing,State.Paint,Cover,Elevation,155.);
    }
    // Probe all three longitudinal rows (leading edge, centre, trailing edge)
    // from the carriageway centre to the curb. Stop at the first real gap,
    // level change, side road or outside edge. Never jump a median to reach a
    // different road. Each final stroke is then clipped directly to triangles.
    bool Crosswalk(FSurvey R,double BarLength,bool Mapped,bool Lines=false,FVector2D Across=FVector2D::ZeroVector,
                   bool Bounded=false,double* InstalledWidth=nullptr)const{
        if(R.Has(NRDriveSpace::Motorway)||R.Half<115.||R.Half>2550.)return false;
        if(!Mapped&&R.Has(NRDriveSpace::Link|NRDriveSpace::Bridge))return false;
        const double Skew=FMath::Abs(Across|R.N);
        if(!Across.IsNearlyZero()&&Skew>.868){
            if((Across|R.N)<0.)Across=-Across;
            R.N=Across;R.D=FVector2D(R.N.Y,-R.N.X);
            R.Half/=Skew;R.Median/=Skew;
        }
        const bool Split=R.Median>=86.&&R.Half-R.Median*.5>=178.;
        const double Inner=Split?R.Median*.5+12.:0.;
        double Datum=0.;
        if(!Sample(R.C,R.Z,Datum,95.)){
            if(!Split)return false;
            // An open median can have no triangles at the intersection centre.
            // Grade is taken from the through lanes on each side of it.
            double LZ=0.,RZ=0.;
            const auto Probe=R.N*((R.Half+Inner)*.5);
            if(!Sample(R.C-Probe,R.Z,LZ)||!Sample(R.C+Probe,R.Z,RZ)||FMath::Abs(LZ-RZ)>154.)return false;
            Datum=(LZ+RZ)*.5;
        }
        const double Nominal=BarLength>=100.?FMath::Clamp(BarLength,120.,820.):
            FMath::Clamp(R.Half*.51+100.,208.,State.JP?400.:355.);
        for(const double Factor:{1.,.84,.69}){
            const double W=Nominal*Factor;
            if(W<148.&&Factor<1.)break;
            auto At=[&](double T){
                for(const double F:{0.,-.465,.465}){
                    const auto P=R.C+R.N*T+R.D*(F*W);
                    double H=0.;
                    if(!Sample(P,Datum,H,74.+.062*FMath::Abs(T)))return false;
                }
                return true;
            };
            auto End=[&](double Side){
                const double Max=Bounded?R.Half+3.:R.Half*1.13+48.;
                if(!At(Inner*Side))return 0.;
                double Good=Inner;
                for(double D=Inner+23.;D<=Max;D+=23.){
                    if(!At(D*Side))break;
                    Good=D;
                }
                double Bad=FMath::Min(Good+23.,Max);
                for(int32 K=0;K<5;++K){
                    const double Mid=(Good+Bad)*.5;
                    if(At(Mid*Side))Good=Mid;else Bad=Mid;
                }
                return FMath::Max(0.,Good-11.);
            };
            const double L=End(-1.),H=End(1.),Length=L+H;
            if(Length<202.||FMath::Min(L,H)<Inner+(R.Half-Inner)*(Mapped?.63:.72)||Length>5400.)continue;
            // A flare is part of the junction, not extra crossing length.
            if(!Mapped&&Length>R.Half*2.20+32.)return false;
            const auto A=R.C-R.N*L,B=R.C+R.N*H;
            if(!State.Free(A,B,W*.5,true,Datum))continue;
            FGroup Group;
            auto Bars=[&](FVector2D From,FVector2D To){
                const double Span=(To-From).Size();
                if(Span<137.)return;
                if(Lines){
                    for(const double Side:{-1.,1.}){
                        const auto Shift=R.D*(Side*(W*.5-7.));
                        Stroke(Group,From+Shift,To+Shift,14.);
                    }
                }else{
                    const double Pitch=State.JP?90.:82.;
                    const int32 Count=FMath::Clamp(FMath::RoundToInt(Span/Pitch+.5),2,65);
                    const double Step=Span/(Count-.5);
                    for(int32 K=0;K<Count;++K){
                        const auto Center=From+R.N*((K+.25)*Step);
                        Stroke(Group,Center-R.D*(W*.5),Center+R.D*(W*.5),FMath::Clamp(Step*.498,26.,49.));
                    }
                }
            };
            if(Split){
                Bars(A,R.C-R.N*Inner);
                Bars(R.C+R.N*Inner,B);
            }else Bars(A,B);
            if(Group.size()<2||!Draw(Group,Datum,true,.73))continue;
            if(InstalledWidth)*InstalledWidth=W;
            State.Claim({A,B,W*.5,EUse::Cross,Datum});
            Kerbs.Add(FVector(A,Datum));Kerbs.Add(FVector(B,Datum));
            return true;
        }
        return false;
    }
    void Notice(FVector2D P,FVector2D Face,double Z,int32 Type,double Width)const{
        if(!State.JP||State.Notices.Num()>=132||Face.IsNearlyZero())return;
        for(const auto& Prev:State.Notices){
            if((Prev.Facing|Face)<.54||FMath::Abs(Prev.Z-Z)>155.)continue;
            const double D=Prev.Face==Type?(Type==407?1420.:3190.):710.;
            if((Prev.P-P).SizeSquared()<D*D)return;
        }
        State.Notices.Add({P,Face,Z,Type,Width});
    }
    // Only follow consecutive intervals of one solved road, so a tight
    // junction or a neighbouring ramp can't be mistaken for a sharp curve.
    // A change of carriageway width must persist past the narrowing.
    void RoadWarning(int32 Id)const{
        using namespace NRDriveSpace;
        if(!State.JP||!Roads.Strips.IsValidIndex(Id)||State.Notices.Num()>=132)return;
        const auto& Base=Roads.Strips[Id];
        if(Base.Chain==INDEX_NONE||Base.Has(NRDriveSpace::Junction|Minor|Embedded|Link)||Base.H1<152.)return;
        struct FStation {FVector2D P,Dir;double Z,Half;bool Deck;};
        auto Follow=[&](int32 Step,double Distance,FStation& Where){
            int32 Index=Step>0?Id+1:Id;
            auto Last=Base.B;double Height=Base.Z1;
            for(int32 I=0;I<54&&Roads.Strips.IsValidIndex(Index);++I,Index+=Step){
                const auto& S=Roads.Strips[Index];
                if(S.Chain!=Base.Chain||S.Has(NRDriveSpace::Junction|Link|Minor|Embedded)||
                    ((Step>0?S.A:S.B)-Last).Size()>14.||FMath::Abs((Step>0?S.Z0:S.Z1)-Height)>55.)return false;
                if(Distance<=S.Length){
                    const double T=Step>0?Distance/S.Length:1.-Distance/S.Length;
                    Where={FMath::Lerp(S.A,S.B,T),S.Dir*double(Step),S.Z(T),S.Half(T),S.Has(Bridge)};
                    return true;
                }
                Distance-=S.Length;Last=Step>0?S.B:S.A;Height=Step>0?S.Z1:S.Z0;
            }
            return false;
        };
        FStation Ahead,Behind;
        if(!Follow(-1,1440.,Behind)||!Follow(1,1440.,Ahead))return;
        const auto Entry=(Base.B-Behind.P).GetSafeNormal(),Exit=(Ahead.P-Base.B).GetSafeNormal();
        const double Alignment=Entry|Exit;
        if(Alignment<-.83)return;
        const double Hand=FVector2D::CrossProduct(Entry,Exit);
        const bool Curve=Alignment<.824&&FMath::Abs(Hand)>.39;
        for(int32 Step:{1,-1}){
            // One-way chains may be reversed by the assembly pass. Leave
            // their warnings to the source-direction-aware map collector.
            if(Base.Has(OneWay))break;
            const auto& Start=Step>0?Behind:Ahead;
            const auto& Finish=Step>0?Ahead:Behind;
            int32 Type=0;
            if(Curve)Type=(Alignment<.36?2030:2020)+(Hand*Step>0.?2:1);
            else if(Alignment>.93&&Start.Half-Finish.Half>=91.&&Finish.Half<=.78*Start.Half){
                FStation Beyond;
                if(Follow(Step,2340.,Beyond)&&Beyond.Half<=Finish.Half+18.)Type=212;
            }
            if(!Type)continue;
            FStation Mount;
            if((!Follow(-Step,Base.Has(Express)?4660.:2830.,Mount)&&!Follow(-Step,1640.,Mount))||
               Mount.Deck||(Mount.Dir|Start.Dir)<.76)continue;
            Notice(Mount.P,Mount.Dir,Mount.Z,Type,Mount.Half*2.);
        }
    }
    void CrossingNotice(const FSurvey& R)const{
        if(R.Has(NRDriveSpace::Motorway|NRDriveSpace::Link|NRDriveSpace::Bridge))return;
        for(const auto& Signal:State.Signals)if((Signal-R.C).Size()<R.Half+680.)return;
        for(const double K:{-1.,1.}){
            if(R.Has(NRDriveSpace::OneWay)&&K>0.)continue;
            const auto D=R.D*K;
            FSurvey Post;
            if(Read(R.C+D*435.,D,R.Z,Post,70.)&&(Post.D|D)>.91)
                Notice(Post.C,Post.D,Post.Z,407,Post.Half*2.);
        }
    }
    void Site(const FSite& X)const{
        const auto At=(X.A+X.B)*.5,Across=(X.B-X.A).GetSafeNormal();
        const auto Legs=Roads.CrossedStrips(X.A,X.B,X.Deck);
        auto Put=[&](const FSurvey& R,bool Bounded){
            if(Crosswalk(R,X.Width,true,X.Lines,Across,Bounded)){CrossingNotice(R);return;}
            // Minor seam between two consecutive road fragments.
            for(double Move:{-64.,64.}){
                FSurvey Near;
                if(Read(R.C+R.D*Move,R.D,R.Z,Near,48.)&&(Near.D|R.D)>.94&&
                    Near.Has(NRDriveSpace::Bridge)==R.Has(NRDriveSpace::Bridge)&&
                    (Near.C-R.C).Size()<112.&&Crosswalk(Near,X.Width,true,X.Lines,Across,Bounded)){
                    CrossingNotice(Near);return;
                }
            }
        };
        if(!Legs.IsEmpty()){
            for(const auto& Leg:Legs){
                const auto& S=Roads.Strips[Leg.Strip];
                const auto P=X.A+Across*Leg.Along;
                FSurvey R{P,S.Dir,S.Right(),Leg.Z,S.Half(S.T(P)),S.Median,S.Lanes,S.Flags};
                Put(R,Legs.Num()>1||S.Has(NRDriveSpace::Paired));
            }
            return;
        }
        // An isolated node needs a heading from the underlying road. For
        // stacked roads the topmost triangle need not be the intended level.
        FSurvey Pick;
        double Best=1.e12;
        Roads.Visit(At,[&](const FStrip& S){
            if(S.Has(NRDriveSpace::Motorway)||S.Has(NRDriveSpace::Bridge)!=X.Deck)return;
            const auto Normal=S.Right();
            const double T=S.T(At),H=S.Half(T),AcrossCm=(At-S.A)|Normal;
            const double Run=S.Run(At),Over=FMath::Max3(0.,-Run,Run-S.Length);
            if(Over>112.||FMath::Abs(AcrossCm)>H+98.)return;
            if(!Across.IsNearlyZero()&&FMath::Abs(Across|Normal)<.84)return;
            const double Cost=Over*2.+FMath::Abs(AcrossCm)+
                (Across.IsNearlyZero()?0.:910.*(1.-FMath::Abs(Across|Normal)));
            if(Cost>=Best)return;
            Best=Cost;
            Pick={At-Normal*AcrossCm,S.Dir,Normal,S.Z(T),H,S.Median,S.Lanes,S.Flags};
        });
        if(Best<1.e11)Put(Pick,Pick.Has(NRDriveSpace::Paired));
    }
    struct FSweep { FVector2D A,B;double Half; };
    using FTracks=TArray<FSweep>;
    static int32 LaneCount(double Half,int32 Hint,bool One){
        return FMath::Clamp(NRRoadCorridor::EffectiveLaneCount(Half*.02,Hint,One),1,10);
    }
    // Build swept centrelines for every through lane and the feasible
    // outermost turning lanes. Inbound/outbound offsets use the local driving
    // side. One-way exits never contribute a backwards movement.
    FTracks Movements(const FIntersection& J,double Radius)const{
        FTracks Runs;
        const double Hand=State.Left?1.:-1.;
        auto Count=[](const FArm& A){
            const int32 All=LaneCount(A.Half,A.Lanes,!A.In||!A.Out);
            return (!A.In||!A.Out)?All:FMath::Max(1,All/2);
        };
        auto Center=[&](const FArm& A,bool Inward,int32 Lane){
            const bool One=!A.In||!A.Out;
            const int32 All=LaneCount(A.Half,A.Lanes,One);
            const double Pitch=2.*A.Half/All;
            const double U=All==1?0.:(One?-A.Half:(All%2)*Pitch*.5)+Pitch*(Lane+.5);
            return J.Point+A.Right()*(A.Offset+U*Hand*(Inward?1.:-1.));
        };
        for(const auto& A:J.Arms){
            if(!A.In)continue;
            const int32 N=Count(A);
            for(const auto& B:J.Arms){
                const double Cos=A.Dir|B.Dir;
                if(!B.Out||Cos>.838)continue;
                const bool Straight=Cos<-.836;
                const bool NearTurn=Hand*FVector2D::CrossProduct(A.Dir,B.Dir)>0.;
                const int32 Other=Count(B);
                const int32 Curves=Straight?FMath::Max(N,Other):1;
                for(int32 K=0;K<Curves;++K){
                    const int32 InLane=Straight?FMath::Min(N-1,K):NearTurn?N-1:0;
                    const int32 OutLane=Straight?FMath::Min(Other-1,K):NearTurn?Other-1:0;
                    const auto L=Center(A,true,InLane),R=Center(B,false,OutLane);
                    const auto P=L+A.Dir*Radius,Q=R+B.Dir*Radius;
                    const double Handle=Straight?.63:NearTurn?.47:.58;
                    const auto U=P-A.Dir*(Handle*Radius),V=Q-B.Dir*(Handle*Radius);
                    const int32 Pieces=Straight?4:9;
                    FVector2D Last=P;
                    for(int32 I=1;I<=Pieces;++I){
                        const double T=double(I)/Pieces,H=1.-T;
                        const auto Next=P*(H*H*H)+U*(3.*H*H*T)+V*(3.*H*T*T)+Q*(T*T*T);
                        Runs.Add({Last,Next,Straight?101.:113.});
                        Last=Next;
                    }
                }
            }
        }
        return Runs;
    }
    static bool ClearTracks(FVector2D P,const FTracks& Paths,double Extra=0.){
        for(const auto& Path:Paths){
            const double R=Path.Half+Extra;
            if(P.X<FMath::Min(Path.A.X,Path.B.X)-R||P.X>FMath::Max(Path.A.X,Path.B.X)+R||
               P.Y<FMath::Min(Path.A.Y,Path.B.Y)-R||P.Y>FMath::Max(Path.A.Y,Path.B.Y)+R)continue;
            if(Gap(P,Path.A,Path.B)<R)return false;
        }
        return true;
    }
    // Convex local outline. Half-plane clipping keeps each diagonal inside
    // the two tapers, regardless of the direction of the intersection.
    bool Island(FVector2D O,FVector2D D,double Z,const TArray<FVector2D>& Shape,
                const FTracks& Tracks,bool Chevrons)const{
        if(Shape.Num()<3||Shape.Num()>10)return false;
        const auto N=Right(D);
        auto World=[&](FVector2D P){return O+D*P.X+N*P.Y;};
        double L=1.e9,H=-1.e9,W=0.;
        FGroup Marks;
        FVector2D Mean(0.,0.);
        for(const auto& Local:Shape){
            Mean+=Local;L=FMath::Min(L,Local.X);H=FMath::Max(H,Local.X);W=FMath::Max(W,FMath::Abs(Local.Y));
        }
        Mean/=double(Shape.Num());
        if(H-L<120.||W<36.||!State.Free(O+D*L,O+D*H,W,false,Z))return false;
        for(int32 I=0;I<Shape.Num();++I){
            const auto A=Shape[I],B=Shape[(I+1)%Shape.Num()];
            const int32 Steps=FMath::Clamp(FMath::CeilToInt((B-A).Size()/63.),1,55);
            for(int32 K=0;K<=Steps;++K){
                const auto Edge=FMath::Lerp(A,B,double(K)/Steps);
                for(const double T:{0.,.5,1.}){
                    const auto P=World(FMath::Lerp(Edge,Mean,T));
                    double Elev=0.;
                    if(!ClearTracks(P,Tracks,8.)||!Sample(P,Z,Elev,143.))return false;
                }
            }
            Stroke(Marks,World(A),World(B),13.);
        }
        auto ClipStripe=[&](double At,double Slope,int32 Side){
            double Min=-W-2.,Max=W+2.;
            if(Side>0)Min=0.;else if(Side<0)Max=0.;
            for(int32 K=0;K<Shape.Num();++K){
                const auto A=Shape[K],B=Shape[(K+1)%Shape.Num()];
                const auto Axis=(B-A).GetSafeNormal();
                const double Sign=FVector2D::CrossProduct(Axis,Mean-A)>=0.?1.:-1.;
                const double AtZero=FVector2D::CrossProduct(Axis,FVector2D(At,0.)-A)*Sign-14.;
                const double Rate=FVector2D::CrossProduct(Axis,FVector2D(Slope,1.))*Sign;
                if(FMath::Abs(Rate)<.0001){if(AtZero<0.)return;continue;}
                if(Rate>0.)Min=FMath::Max(Min,-AtZero/Rate);else Max=FMath::Min(Max,-AtZero/Rate);
            }
            if(Max-Min<17.)return;
            Stroke(Marks,World({At+Slope*Min,Min}),World({At+Slope*Max,Max}),H-L>450.?24.:16.);
        };
        const double Spacing=FMath::Clamp((H-L)/8.4,53.,128.);
        for(double At=L+Spacing*.62;At<H;At+=Spacing){
            if(Chevrons){ClipStripe(At,.68,1);ClipStripe(At,-.68,-1);}
            else ClipStripe(At,State.Left?.63:-.63,0);
        }
        if(Marks.size()<size_t(Shape.Num()+2)||Marks.size()>225)return false;
        FNRMeshData Stripes;
        const auto White=Asphalt?FLinearColor(.8f,.8f,0.f,1.f):FLinearColor(.72f,.71f,.68f,1.f);
        if(!NRPavementPaint::Project(Surface,Marks,White,false,Stripes,.83,Z,155.))return false;
        if(Asphalt&&!Surface.Finishes.IsEmpty()){
            // Clip the same convex footprint to the same triangles. This
            // clears only the old stripe inside a successful island, never
            // the surrounding traffic lane or a crossing on another level.
            FGroup Inside;
            const auto AsPaint=[&](FVector2D P)->NRRoadPaint::P{
                const auto At=World(P);
                return {{At.X,At.Y},0.};
            };
            for(int32 I=1;I+1<Shape.Num();++I){
                const auto Last=AsPaint(Shape[I+1]);
                Inside.push_back(NRRoadPaint::Quad{{AsPaint(Shape[0]),AsPaint(Shape[I]),Last,Last}});
            }
            NRPavementPaint::Project(Surface,Inside,White,false,State.Paint,.85,Z,155.,true);
        }
        State.Paint.Append(MoveTemp(Stripes));
        State.Claim({O+D*L,O+D*H,W,EUse::Island,Z});
        return true;
    }
    // Seek the connected unoccupied wedge between the two swept branches,
    // rather than placing a stock triangle over an arbitrary link road.
    bool Fork(const FIntersection& J,const FArm& A,const FArm& B,const FTracks& Tracks,double Radius)const{
        const double Cos=A.Dir|B.Dir;
        if(Cos<.26||Cos>.985||(!A.In&&!B.Out&&J.Arms.Num()>4))return false;
        const auto D=(A.Dir+B.Dir).GetSafeNormal(),N=Right(D);
        const double Sine=FMath::Abs(D|A.Right());
        const double Bias=FMath::Clamp((A.Half-B.Half)*.42,-170.,170.)*((A.Dir|N)>0.?1.:-1.);
        const FVector2D Origin=J.Point+N*Bias;
        const double Far=FMath::Min(Radius*1.46,FMath::Max(A.Half,B.Half)/FMath::Max(.055,Sine)+235.);
        const double Step=FMath::Clamp(Far/31.,36.,82.);
        double Begin=0.,End=0.,Spread=0.;
        auto Usable=[&](double Run,double Width){
            for(const double Offset:{-Width,0.,Width}){
                const auto At=Origin+D*Run+N*Offset;
                double Height=0.;
                if(!ClearTracks(At,Tracks,18.)||!Sample(At,J.Z,Height,145.))return false;
            }
            return true;
        };
        for(double Run=FMath::Max(110.,FMath::Min(A.Half,B.Half)*.35);Run<=Far;Run+=Step){
            if(!Usable(Run,12.)){
                if(End-Begin>255.)break;
                Begin=End=Spread=0.;continue;
            }
            if(Begin<=0.)Begin=Run;
            End=Run;
            double W=18.;
            while(W<163.&&Usable(Run,W+12.))W+=12.;
            Spread=W;
        }
        if(End-Begin<220.)return false;
        for(const double Scale:{1.,.75,.56}){
            const double W=Spread*Scale;
            if(W<48.)break;
            if(Island(Origin,D,J.Z,{{Begin,0.},{End,-W},{End,W}},Tracks,End-Begin>470.))return true;
        }
        return false;
    }
    // Along the centre reservation the remaining clear width is bounded by
    // the two nearest traffic lanes. Test the complete taper on its actual
    // approach, including a narrower cross section or a bend further out.
    bool ApproachIsland(const FSurvey& R,const FTracks& Tracks)const{
        using namespace NRDriveSpace;
        if(R.Has(OneWay|Motorway|Embedded|Minor|Bridge)||R.Median>55.||R.Half<303.)return false;
        const int32 N=LaneCount(R.Half,R.Lanes,false);
        if(N<2||N%2)return false;
        // One half of the innermost lane, minus the vehicle envelope,
        // paint edge and a small margin. Use the *narrowest* sample that
        // the taper encounters. Perspective alone must never create an island.
        const double Limit=FMath::Min(149.,R.Half/N-111.);
        if(Limit<36.)return false;
        const double Start=FMath::Clamp(R.Half*.14,45.,120.);
        for(const double Length:{1700.,1160.,740.,480.}){
            double W=Limit;
            const auto O=R.C+R.D*Start;
            for(int32 I=0;I<=12&&W>=36.;++I){
                const double T=double(I)/12.;
                const auto P=O+R.D*(T*Length);
                FSurvey M;
                if(!Read(P,R.D,R.Z,M,70.)||M.Has(Embedded|OneWay|Motorway|Link|Bridge)||
                   M.Median>55.||(M.D|R.D)<.975||LaneCount(M.Half,M.Lanes,false)!=N){W=0.;break;}
                const double FreeSide=M.Half/N-111.-(M.C-P).Size();
                const double Fraction=T<.24?1.-T*(.07/.24):.93*(1.-T)/.76;
                W=FMath::Min(W,FreeSide/FMath::Max(.10,Fraction));
            }
            if(W<36.)continue;
            for(double Scale:{1.,.80,.62}){
                const double Offset=W*Scale;
                if(Offset<36.)break;
                const TArray<FVector2D> Shape{{0.,-Offset},{Length*.24,-Offset*.93},{Length,0.},
                    {Length*.24,Offset*.93},{0.,Offset}};
                if(Island(O,R.D,R.Z,Shape,Tracks,Offset>=67.))return true;
            }
        }
        return false;
    }
    bool Arrow(const FSurvey& R,FVector2D P,uint8 Mask)const{
        const FVector2D F=-R.D,L=R.N;
        const auto Point=[&](double X,double Y){return P+F*X+L*Y;};
        const auto Tail=Point(-135.,0.),Head=Point(132.,0.);
        if(!State.Free(Tail,Head,78.,false,R.Z))return false;
        FGroup G;
        Stroke(G,Tail,Point((Mask&2)?66.:1.,0.),15.);
        if(Mask&2)Stroke(G,Point(64.,0.),Head,63.,1.);
        for(const double Side:{-1.,1.})if(Mask&(Side>0.?1:4)){
            Stroke(G,Point(-15.,0.),Point(11.,14.*Side),15.);
            Stroke(G,Point(10.,13.*Side),Point(22.,34.*Side),15.);
            Stroke(G,Point(22.,33.*Side),Point(22.,48.*Side),15.);
            Stroke(G,Point(22.,47.*Side),Point(22.,99.*Side),49.,1.);
        }
        if(!Draw(G,R.Z,false,.85))return false;
        State.Claim({Tail,Head,76.,EUse::Turn,R.Z});
        return true;
    }
    // Split bearings point downstream. Turn-arrow bearings face the driver.
    // Both use the final pavement and the same occupancy and paint reservations.
    void Directed(const FDirective& Item)const{
        double Z=0.,GapCm=0.;
        if(!Surface.Sample(Item.Anchor,72.,Z,GapCm)||Item.Axis.IsNearlyZero())return;
        if(Item.Gore){
            if(Item.Length<300.||Item.Half<50.)return;
            const auto D=Item.Axis.GetSafeNormal();
            FTracks Runs;
            bool LeftBranch=false,RightBranch=false;
            TSet<int32> Seen;
            const auto End=Item.Anchor+D*Item.Length;
            // A lone carriageway does not justify a wedge down its centre.
            for(int32 K=0;K<=5;++K){
                const auto P=FMath::Lerp(Item.Anchor,End,K/5.);
                const auto* List=Roads.Bins.Find(FNetwork::Cell(P));
                if(!List)continue;
                for(int32 Id:*List){
                    if(Seen.Contains(Id)||!Roads.Strips.IsValidIndex(Id))continue;
                    Seen.Add(Id);
                    const auto& S=Roads.Strips[Id];
                    if(FMath::Abs(S.Dir|D)<.73||FMath::Abs(S.Z(S.T(P))-Z)>156.||
                       Gap(P,S.A,S.B)>S.Half(S.T(P))+220.)continue;
                    const double Side=(FMath::Lerp(S.A,S.B,S.T(End))-Item.Anchor)|Right(D);
                    LeftBranch|=Side< -66.;RightBranch|=Side>66.;
                    const int32 N=LaneCount(S.Half(.5),S.Lanes,S.Has(NRDriveSpace::OneWay));
                    for(int32 L=0;L<N;++L){
                        const double F=(L+.5)*2./N-1.;
                        Runs.Add({S.A+S.Right()*(S.H0*F),S.B+S.Right()*(S.H1*F),101.});
                    }
                }
            }
            if(!LeftBranch||!RightBranch)return;
            for(double Trim:{0.,.17,.34,.51}){
                const double From=Item.Length*Trim;
                const double Span=Item.Length-From;
                if(Span<216.)break;
                for(double Scale:{1.,.78,.56}){
                    const double W=Item.Half*Scale;
                    if(W<38.)break;
                    if(Island(Item.Anchor+D*From,D,Z,{{0.,0.},{Span,-W},{Span,W}},Runs,true))return;
                }
            }
            return;
        }
        const int32 Count=Item.Masks.Len();
        if(Count<1||Count>7)return;
        FSurvey R;
        if(!Read(Item.Anchor,Item.Axis,Z,R,126.)||(R.D|Item.Axis)<.85)return;
        const bool Fused=R.Has(NRDriveSpace::Paired)&&!R.Has(NRDriveSpace::OneWay);
        const int32 All=Item.Lanes>0?Item.Lanes:Count*(Item.One?1:2);
        if(All<Count)return;
        const double RoadWidth=R.Half*2.-R.Median;
        const double Width=Fused&&Item.One?RoadWidth*.5:RoadWidth;
        const double Pitch=Width/All;
        if(Pitch<192.||Pitch>600.)return;
        double Outer=Item.Left||Item.One?R.Half:Pitch*Count-R.Half;
        if(Fused&&Item.One){
            // Retain the mapped half of a divided carriageway after fusion.
            const double Signed=(Item.Anchor-R.C)|R.N;
            Outer=(FMath::Abs(Signed)>75.?Signed>0.:Item.Left)?R.Half:-R.Median*.5;
        }
        bool Installed=false;
        for(int32 I=0;I<Count;++I){
            const int32 Mask=Item.Masks[I]-'0';
            if(Mask<1||Mask>7)continue;
            const double Across=Outer-Pitch*(I+.5);
            if(FMath::Abs(Across)>R.Half-84.||(R.Median>0.&&FMath::Abs(Across)<R.Median*.5+80.))continue;
            Installed|=Arrow(R,R.C+R.N*Across,uint8(Mask));
        }
        if(Installed){
            const auto Front=R.C+R.N*(Outer-Pitch*.5);
            State.Claim({Front,Front-R.N*(Pitch*(Count-1)),189.,EUse::Turn,R.Z});
        }
    }
    void Arrows(const FIntersection& J,const FArm& A,const FSurvey& R)const{
        if(!A.In||A.Has(NRDriveSpace::Motorway|NRDriveSpace::Minor|NRDriveSpace::Link))return;
        const bool One=!A.Out;
        const int32 N=LaneCount(R.Half,R.Lanes,One),In=One?N:N/2;
        if(In<2||In>5||(!One&&N%2!=0))return;
        uint8 Available=0;
        for(const auto& Exit:J.Arms){
            if(!Exit.Out||(Exit.Dir|A.Dir)>.69)continue;
            if((Exit.Dir|A.Dir)<-.80)Available|=2;
            else Available|=(Exit.Dir|A.Right())>0.?1:4;
        }
        if(!(Available&2)||!(Available&5))return;
        const double Pitch=(R.Half*2.-R.Median)/N;
        if(Pitch<226.||Pitch>495.)return;
        for(int32 K=0;K<In;++K){
            const bool Outer=K==In-1,Inner=K==0;
            const int32 Near=State.Left?1:4,Far=State.Left?4:1;
            uint8 Mask=2;
            if(Inner&&(Available&Far))Mask=uint8(Far);
            if(Outer&&(Available&Near))Mask=uint8(2|Near);
            const double Y=((K+.5)*Pitch+(One?-R.Half:R.Median*.5))*(State.Left?1.:-1.);
            Arrow(R,R.C+R.N*Y,Mask);
        }
    }
    // A pre-existing mapped crossing also controls the stop bar and arrows.
    // Match its true position on this approach instead of painting a second,
    // independently offset zebra when the signal is processed.
    bool ExistingCrossing(const FSurvey& R,double ExpectedRun,double MinRun,double& Run,double& Width)const{
        const auto From=R.C-R.D*ExpectedRun;
        const auto Lo=FState::Corner(R.C,R.C,1190.,false),Hi=FState::Corner(R.C,R.C,1190.,true);
        double Best=1.e12;
        for(int32 I=Lo.X;I<=Hi.X;++I)for(int32 K=Lo.Y;K<=Hi.Y;++K){
            const auto* IDs=State.ClaimCells.Find(FIntPoint(I,K));
            if(!IDs)continue;
            for(int32 Id:*IDs){
                const auto& Z=State.Claims[Id];
                if(Z.Use!=EUse::Cross||(Z.Z<1.e11&&FMath::Abs(Z.Z-R.Z)>158.))continue;
                const auto Axis=Z.B-Z.A;
                const double Reach=Axis|R.N;
                if(FMath::Abs(Reach)<R.Half*.89||FMath::Abs(Axis.GetSafeNormal()|R.N)<.83)continue;
                const double T=((R.C-Z.A)|R.N)/Reach;
                if(T<-.04||T>1.04)continue;
                const double S=(Z.A+Axis*T-From)|R.D;
                const double Delta=FMath::Abs(S-ExpectedRun);
                if(S<MinRun||Delta>840.||Delta>=Best)continue;
                Best=Delta;Run=S;
                Width=2.*Z.Radius+FMath::Abs(Axis|R.D);
            }
        }
        return Best<1.e11;
    }
    bool ConnectedWalks(const FSurvey& R)const{
        if(!Streets||R.Has(NRDriveSpace::Bridge|NRDriveSpace::Link|NRDriveSpace::Motorway))return false;
        for(double Side:{-1.,1.}){
            bool Found=false;
            for(double Step:{0.,-98.,98.}){
                const auto Edge=R.C+R.D*Step+R.N*(Side*(R.Half+48.));
                double Z=0.;
                if(Streets->WalkAt(Edge,R.Z,Z,6.)&&FMath::Abs(Z-R.Z)<46.){Found=true;break;}
            }
            if(!Found)return false;
        }
        return true;
    }
    void Junction(const FIntersection& J)const{
        using namespace NRDriveSpace;
        if(J.Arms.Num()<3||J.Arms.Num()>8||State.Paint.V.Num()>91500)return;
        bool Major=false,Urban=false,Signal=false,Highway=false,Rail=false;
        double Largest=0.,Smallest=1.e12;
        for(const auto& A:J.Arms){
            Major|=A.Has(Arterial);Urban|=A.Has(BuiltUp);Highway|=A.Has(Motorway);
            Rail|=A.Has(Embedded);
            Largest=FMath::Max(Largest,A.Half);Smallest=FMath::Min(Smallest,A.Half);
        }
        for(const auto& P:State.Signals)if((P-J.Point).Size()<Largest+1020.){Signal=true;break;}
        const double Radius=FMath::Clamp(Largest*2.9+490.,1140.,3850.);
        const auto Tracks=Movements(J,Radius);
        bool Acute=false;double BestScore=-1.;int32 BestLeg=INDEX_NONE;
        struct FWork { FSurvey Cross; double Run=0.,Width=0.;bool Valid=false,Marked=false; };
        TArray<FWork,TInlineAllocator<8>> Work;Work.SetNum(J.Arms.Num());
        for(int32 I=0;I<J.Arms.Num();++I){
            const auto& A=J.Arms[I];
            // Intersection of the cross-traffic envelope with this approach.
            double Beyond=0.;bool OtherStreet=false;
            for(const auto& B:J.Arms){
                const double Cos=A.Dir|B.Dir;
                if(Cos>.985||Cos<-.81)continue;
                if(Cos>.34)Acute=true;
                const double Sin=FMath::Abs(A.Dir|B.Right());
                if(Sin<.60)continue;
                OtherStreet=true;
                const double Edge=B.Half+FMath::Min(A.Half,540.)*FMath::Abs(Cos)*.74;
                Beyond=FMath::Max(Beyond,Edge/Sin);
            }
            if(!OtherStreet||Highway||A.Has(Link|Motorway)||A.Half<138.)continue;
            auto& Job=Work[I];
            const double Bar=FMath::Clamp(A.Half*.48+104.,210.,State.JP?400.:355.);
            const double Run=Beyond+Bar*.5+92.;
            const auto Point=J.Point+A.Dir*Run+A.Right()*A.Offset;
            if(!Read(Point,A.Dir,A.Z,Job.Cross,134.)||Job.Cross.Has(Motorway|Link)||
               (Job.Cross.D|A.Dir)<.878||Gap(Job.Cross.C,J.Point,Point)>A.Half+150.)continue;
            Job.Valid=true;Job.Run=Run;Job.Width=Bar;
            double AtRun=Run,Observed=Bar;
            if(ExistingCrossing(Job.Cross,Run,Beyond-85.,AtRun,Observed)){
                Job.Marked=true;Job.Run=AtRun;Job.Width=Observed;
                const auto Target=Point+A.Dir*(AtRun-Run);
                FSurvey Mapped;
                if(Read(Target,A.Dir,Job.Cross.Z,Mapped,83.)&&(Mapped.D|A.Dir)>.88)Job.Cross=Mapped;
                else Job.Cross.C+=Job.Cross.D*(AtRun-Run);
            }
            const bool Eligible=Signal||(Urban&&(Major||J.Arms.Num()>=4||A.Half>=302.)&&
                !A.Has(Minor)&&Smallest>=125.)||
                (!A.Has(Minor|Express)&&A.Half>=173.&&ConnectedWalks(Job.Cross));
            if(Eligible&&!Job.Marked){
                for(const double Shift:{0.,96.,204.,326.}){
                    FSurvey R=Job.Cross;
                    if(Shift>0.&&!Read(Point+A.Dir*Shift,A.Dir,A.Z,R,75.))break;
                    if(Crosswalk(R,Bar,false,false,FVector2D::ZeroVector,R.Has(Paired),&Job.Width)){
                        Job.Cross=R;Job.Run=Run+Shift;Job.Marked=true;
                        if(A.In&&!Signal)Notice(R.C+R.D*(Job.Width*.5+211.),R.D,R.Z,407,R.Half*2.);
                        break;
                    }
                }
            }
            if(State.JP&&A.In&&(A.Has(Arterial)||Signal||J.Arms.Num()>=4)){
                bool Left=false,Ahead=false,RightTurn=false;
                for(const auto& Exit:J.Arms){
                    if((Exit.Dir|A.Dir)>.86)continue;
                    if((Exit.Dir|A.Dir)<-.84)Ahead=true;
                    else if((A.Right()|Exit.Dir)>0.)Left=true;else RightTurn=true;
                }
                const int32 Face=Signal?2082:Left&&RightTurn?(Ahead?2011:2013):
                    Ahead&&Left?2015:Ahead&&RightTurn?2012:2014;
                for(const double Back:{3320.,2470.,1810.}){
                    if(Back<Run+740.)continue;
                    FSurvey Station;
                    if(!Read(J.Point+A.Dir*Back+A.Right()*A.Offset,A.Dir,J.Z,Station,85.)||
                        Station.Has(Motorway|Bridge)||(Station.D|A.Dir)<.95)continue;
                    if(Signal&&A.Half<310.)break;
                    Notice(Station.C,Station.D,Station.Z,Face,Station.Half*2.);
                    break;
                }
            }
            const double Score=Job.Cross.Half+(A.Has(Arterial)?150.:0.)+(A.In?150.:0.);
            if(Score>BestScore&&A.In&&A.Out&&!A.Has(Minor)){BestScore=Score;BestLeg=I;}
        }
        bool Hatched=false;
        if(Acute||Highway||J.Arms.Num()==3){
            for(int32 I=0;I<J.Arms.Num()&&!Hatched;++I)
                for(int32 K=I+1;K<J.Arms.Num()&&!Hatched;++K)
                    Hatched=Fork(J,J.Arms[I],J.Arms[K],Tracks,Radius);
        }
        if(!Highway&&!Rail&&!Hatched&&J.Arms.Num()>=4&&Largest>=405.){
            const auto Dir=J.Arms[BestLeg>=0?BestLeg:0].Dir;
            for(const double Scale:{1.,.75,.54}){
                const double W=FMath::Min(169.,Largest*.27)*Scale;
                if(W<52.)break;
                if(Island(J.Point,Dir,J.Z,{{-W*1.38,0.},{0.,-W},{W*1.38,0.},{0.,W}},Tracks,false)){
                    Hatched=true;break;
                }
            }
        }
        if(!Highway&&BestLeg>=0&&(Major||Largest>=376.||Signal)){
            // Test the widest approach first, then its continuation or a
            // secondary leg. A single obstructed branch must not veto the rest.
            int32 Installed=0;
            for(int32 K=0;K<J.Arms.Num()&&Installed<(Signal&&Largest>=563.?2:1);++K){
                const int32 Leg=(K+BestLeg)%J.Arms.Num();
                const auto& Job=Work[Leg];const auto& Arm=J.Arms[Leg];
                if(!Job.Valid||!Arm.In||!Arm.Out||Arm.Has(Minor|Link|Embedded|Bridge))continue;
                if(Installed>0&&(Arm.Dir|J.Arms[BestLeg].Dir)>-.82)continue;
                const double Base=Job.Run+FMath::Max(Job.Width*.5,FMath::Clamp(Job.Cross.Half*.33,170.,255.))+169.;
                for(const double GapCm:{0.,289.,528.}){
                    FSurvey R;
                    if(Read(J.Point+Arm.Dir*(Base+GapCm)+Arm.Right()*Arm.Offset,Arm.Dir,J.Z,R,92.)&&
                       (R.D|Arm.Dir)>.96&&ApproachIsland(R,Tracks)){++Installed;break;}
                }
            }
        }
        if(!Highway)for(int32 I=0;I<J.Arms.Num();++I){
            const auto& Job=Work[I];const auto& A=J.Arms[I];
            if(!Job.Valid||!A.In)continue;
            if(Signal&&Job.Marked){
                const auto& R=Job.Cross;
                const double Hand=State.Left?1.:-1.;
                const auto P=R.C+R.D*(Job.Width*.5+121.);
                const auto Start=P+R.N*(Hand*(A.Out?R.Median*.5+15.:-R.Half+21.));
                const auto End=P+R.N*(Hand*(R.Half-22.));
                if(State.Free(Start,End,23.,false,R.Z)){
                    FGroup Stop;Stroke(Stop,Start,End,38.);
                    if(Draw(Stop,R.Z,false,.92))State.Claim({Start,End,21.,EUse::Stop,R.Z});
                }
            }
            FSurvey ArrowSite;
            const auto Target=Job.Cross.C+Job.Cross.D*(FMath::Max(180.,Job.Width*.5)+621.);
            if(Read(Target,A.Dir,Job.Cross.Z,ArrowSite,60.)&&(ArrowSite.D|Job.Cross.D)>.93)
                Arrows(J,A,ArrowSite);
        }
    }
};
} // namespace NRStreetFlow
