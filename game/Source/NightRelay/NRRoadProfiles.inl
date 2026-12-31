// Vertical alignment is solved on connected ground-level roads before any
// triangle is emitted. No DEM samples, actors or JSON objects are edited.
namespace NRFormation {
inline double Ease(double X){
    const double T=FMath::Clamp(X,0.,1.);
    return T*T*(3.-2.*T);
}
inline double Median(double A,double B,double C){
    return FMath::Max(FMath::Min(A,B),FMath::Min(FMath::Max(A,B),C));
}
#include "NRTerrainEvidence.inl"
struct FArm {int32 To;double Dist,MaxGrade;};
struct FStation {
    FVector2D P;
    TArray<FArm,TInlineAllocator<2>> Links;
    double Z=0.,Observed=0.,Width=0.,Apron=0.,Weight=0.;
    bool IsHub()const {return Apron>0.||Links.Num()>2;}
};
struct FRun {
    FAxis Road;
    FVector2D Dir;
    double Length=0.,Interval=0.,Buffer=0.,Feather=0.,Severity=0.,GradeChange=0.,PairGap=0.;
    TArray<int32> Knots;
    TArray<double> Tangents;
    double At(double S,const TArray<FStation>& Network)const{
        const double U=FMath::Clamp(S/Interval,0.,double(Knots.Num()-1));
        const int32 I=FMath::Min(Knots.Num()-2,int32(U));
        const double T=U-I,A=Network[Knots[I]].Z,B=Network[Knots[I+1]].Z;
        return FMath::Lerp(A,B,Ease(T))+T*(1.-T)*Interval*((1.-T)*Tangents[I]-T*Tangents[I+1]);
    }
};
#include "NRRoadKnots.inl"
struct FAlignment {
    const FSurvey& Survey;
    TArray<FStation> Nodes;
    TArray<FRun> Runs;
    TArray<FJunction> Junctions;
    TMap<FIntPoint,TArray<int32>> Ends;
    explicit FAlignment(const FSurvey& In):Survey(In){}
    int32 Knot(FVector2D P,bool End,double Width,double Apron,int32 Avoid){
        // Endpoint-only joining keeps opposite carriageways and overpasses separate.
        const FIntPoint Key(FMath::FloorToInt(P.X/60.),FMath::FloorToInt(P.Y/60.));
        int32 Best=INDEX_NONE;double Min=FMath::Square(45.);
        if(End)for(int32 Y=-1;Y<=1;++Y)for(int32 X=-1;X<=1;++X){
            if(const auto* Near=Ends.Find(Key+FIntPoint(X,Y)))for(int32 K:*Near){
                if(K==Avoid)continue;
                const double D=(P-Nodes[K].P).SizeSquared();
                if(D<Min){Min=D;Best=K;}
            }
        }
        if(Best==INDEX_NONE){
            Best=Nodes.AddDefaulted();Nodes[Best].P=P;
            if(End)Ends.FindOrAdd(Key).Add(Best);
        }
        auto& N=Nodes[Best];N.Width=FMath::Max(N.Width,Width);N.Apron=FMath::Max(N.Apron,Apron);
        return Best;
    }
    void Add(const FAxis& A,double Spacing){
        const double D=(A.B-A.A).Size();
        if(D<45.||D>500000.)return;
        auto& R=Runs.AddDefaulted_GetRef();
        R.Road=A;R.Length=D;R.Dir=(A.B-A.A)/D;
        const int32 Count=FMath::Clamp(FMath::CeilToInt(D/Spacing),1,1280);
        R.Interval=D/Count;R.Knots.Reserve(Count+1);
        const FVector2D L(-R.Dir.Y,R.Dir.X);
        for(int32 I=0;I<=Count;++I){
            const FVector2D P=FMath::Lerp(A.A,A.B,double(I)/Count);
            const int32 K=Knot(P,I==0||I==Count,A.Half,I==0?A.HubA:I==Count?A.HubB:0.,I?R.Knots[0]:INDEX_NONE);
            auto& Node=Nodes[K];
            const double C=Survey.RoadObservation(P);
            auto Cross=[&](double D0){
                const double H0=Survey.RoadObservation(P-L*D0),H1=Survey.RoadObservation(P+L*D0);
                R.Severity=FMath::Max(R.Severity,FMath::Abs(H0-H1)*.5);
                return .5*(H0+H1);
            };
            // A wall, bad height texel, or steep shoulder on just one side
            // must not drag the centreline off its continuous longitudinal grade.
            const double Near=Cross(A.Half*.63),Far=Cross(A.Half+75.);
            const double W=FMath::Clamp(A.Half/300.,.5,3.);
            Node.Observed+=W*FMath::Lerp(C,Median(C,Near,Far),.58);
            Node.Weight+=W;
            if(I){
                const int32 Prev=R.Knots.Last();
                if(Prev!=K){
                    auto Link=[&](int32 From,int32 To){
                        auto& Links=Nodes[From].Links;
                        if(auto* Other=Links.FindByPredicate([&](const FArm& E){return E.To==To;})){
                            Other->MaxGrade=FMath::Min(Other->MaxGrade,A.Limit);
                        }else Links.Add({To,R.Interval,A.Limit});
                    };
                    Link(Prev,K);Link(K,Prev);
                }
            }
            R.Knots.Add(K);
        }
    }
    // Follow a continuation through degree-two nodes for a physical distance.
    // At forks only a well-aligned continuation can contribute a trend.
    double Ahead(int32 From,FArm Arm,double Distance,double& Covered)const{
        Covered=0.;double H=Nodes[From].Z;
        for(int32 I=0;I<40;++I){
            const auto& Next=Nodes[Arm.To];
            if(Covered+Arm.Dist>=Distance){
                const double T=(Distance-Covered)/Arm.Dist;Covered=Distance;
                return FMath::Lerp(H,Next.Z,T);
            }
            H=Next.Z;Covered+=Arm.Dist;
            const FVector2D Dir=(Next.P-Nodes[From].P).GetSafeNormal();
            double Dot=Next.Links.Num()==2?-.1:.72;
            const FArm* Along=nullptr;
            for(const auto& E:Next.Links)if(E.To!=From){
                const double U=FVector2D::DotProduct(Dir,(Nodes[E.To].P-Next.P).GetSafeNormal());
                if(U>Dot){Along=&E;Dot=U;}
            }
            if(!Along)break;
            From=Arm.To;Arm=*Along;
        }
        return H;
    }
    void Filter(){
        TArray<double> Next;Next.SetNumUninitialized(Nodes.Num());
        for(auto& N:Nodes){N.Observed/=FMath::Max(N.Weight,.001);N.Z=N.Observed;}
        // A few tall points at a junction can bias the grade envelopes
        // along every street for hundreds of metres. Remove an excursion
        // only when the outgoing paths agree, never across a through slope.
        for(int32 K=0;K<Nodes.Num();++K){
            const auto& N=Nodes[K];Next[K]=N.Z;
            if(N.Links.Num()<2)continue;
            int32 Count=0,High=0,Low=0;double Highest=-1.e20,Lowest=1.e20;
            for(const auto& Arm:N.Links){
                double Run=0.;
                const double Z=Ahead(K,Arm,6700.,Run);
                if(Run<2400.)continue;
                const double Limit=Run*FMath::Max(.078,Arm.MaxGrade*.85)+65.;
                if(N.Z-Z>Limit)++High;
                if(Z-N.Z>Limit)++Low;
                Highest=FMath::Max(Highest,Z+Limit*.69);
                Lowest=FMath::Min(Lowest,Z-Limit*.69);++Count;
            }
            if(Count>=2&&Count*3>=2*N.Links.Num()){
                if(High==Count)Next[K]=FMath::Lerp(N.Z,Highest,.89);
                if(Low==Count)Next[K]=FMath::Lerp(N.Z,Lowest,.89);
            }
        }
        for(int32 K=0;K<Nodes.Num();++K)Nodes[K].Z=Next[K];
        // Winsorise isolated roofs/pits at three scales (including 33m DEM cells).
        for(const double Distance:{7500.,3600.,1600.}){
            for(int32 K=0;K<Nodes.Num();++K){
                const auto& N=Nodes[K];Next[K]=N.Z;
                if(N.Links.Num()!=2)continue;
                double L=0.,R=0.;
                const double ZA=Ahead(K,N.Links[0],Distance,L),ZB=Ahead(K,N.Links[1],Distance,R);
                if(FMath::Min(L,R)<Distance*.35)continue;
                const double Trend=FMath::Lerp(ZA,ZB,L/(L+R));
                const double Tolerance=FMath::Min(L,R)*.022+6.;
                const double Error=N.Z-Trend;
                if(FMath::Abs(Error)>Tolerance)
                    Next[K]=Trend+FMath::Sign(Error)*(Tolerance+.12*(FMath::Abs(Error)-Tolerance));
            }
            for(int32 K=0;K<Nodes.Num();++K)Nodes[K].Z=Next[K];
        }
        // Distance-weighted fairing eliminates short-wavelength road undulations.
        for(int32 Pass=0;Pass<24;++Pass){
            for(int32 K=0;K<Nodes.Num();++K){
                const auto& N=Nodes[K];double Total=0.,W=0.;
                for(const auto& A:N.Links){
                    const double F=1./FMath::Max(25.,A.Dist);
                    Total+=Nodes[A.To].Z*F;W+=F;
                }
                const double Rate=N.Links.Num()==1?.12:N.IsHub()?.52:.66;
                Next[K]=W>0.?FMath::Lerp(N.Z,Total/W,Rate):N.Z;
            }
            for(int32 K=0;K<Nodes.Num();++K)Nodes[K].Z=Next[K];
        }
    }
    struct FVisit {
        double Value;
        int32 K;
        bool operator<(const FVisit& B)const{return Value<B.Value;}
    };
    void LimitGrades(){
        // Spread the low-slope apron to the first few samples of every arm,
        // including a branch drawn with several very short ways.
        TArray<FVisit> Queue;TArray<double> ToHub;ToHub.Init(1.e10,Nodes.Num());
        for(int32 K=0;K<Nodes.Num();++K)if(Nodes[K].IsHub()){
            ToHub[K]=-FMath::Max(Nodes[K].Width+110.,Nodes[K].Apron);
            Queue.HeapPush(FVisit{ToHub[K],K});
        }
        while(Queue.Num()){
            FVisit Item;Queue.HeapPop(Item,EAllowShrinking::No);
            if(Item.Value>ToHub[Item.K])continue;
            for(const auto& A:Nodes[Item.K].Links){
                const double D=Item.Value+A.Dist;
                if(D<1750.&&D<ToHub[A.To]){
                    ToHub[A.To]=D;Queue.HeapPush(FVisit{D,A.To});
                }
            }
        }
        for(int32 I=0;I<Nodes.Num();++I)for(auto& A:Nodes[I].Links){
            const double Distance=FMath::Min(ToHub[I],ToHub[A.To])+A.Dist*.5;
            A.MaxGrade=FMath::Lerp(.019,A.MaxGrade,Ease(Distance/1270.));
        }
        // Upper and lower Lipschitz envelopes. Only seed edges violating
        // the design grade. Shortest paths make the result independent of
        // the iteration order, even on loops and across sheet boundaries.
        auto Envelope=[&](double Sign){
            TArray<double> H;H.Reserve(Nodes.Num());
            for(const auto& N:Nodes)H.Add(Sign*N.Z);
            for(int32 K=0;K<Nodes.Num();++K){
                for(const auto& A:Nodes[K].Links)if(H[K]+A.Dist*A.MaxGrade<H[A.To]){
                    Queue.HeapPush(FVisit{H[K],K});break;
                }
            }
            while(Queue.Num()){
                FVisit Item;Queue.HeapPop(Item,EAllowShrinking::No);
                if(Item.Value>H[Item.K])continue;
                for(const auto& A:Nodes[Item.K].Links){
                    const double Z=Item.Value+A.Dist*A.MaxGrade;
                    if(Z<H[A.To]){H[A.To]=Z;Queue.HeapPush(FVisit{Z,A.To});}
                }
            }
            return H;
        };
        const auto Upper=Envelope(1.),Lower=Envelope(-1.);
        for(int32 K=0;K<Nodes.Num();++K)Nodes[K].Z=.5*(Upper[K]-Lower[K]);
        // Round the crests left by the grade limiter. Each interior station
        // stays inside the admissible interval of both adjoining segments.
        for(int32 Pass=0;Pass<6;++Pass)for(int32 I=0;I<Nodes.Num();++I){
            const int32 K=Pass%2?Nodes.Num()-1-I:I;
            auto& N=Nodes[K];if(N.Links.Num()!=2)continue;
            const auto& L=N.Links[0];const auto& R=N.Links[1];
            const double A=Nodes[L.To].Z,B=Nodes[R.To].Z;
            const double Lo=FMath::Max(A-L.Dist*L.MaxGrade,B-R.Dist*R.MaxGrade);
            const double Hi=FMath::Min(A+L.Dist*L.MaxGrade,B+R.Dist*R.MaxGrade);
            if(Hi>=Lo)N.Z=FMath::Clamp(FMath::Lerp(N.Z,FMath::Lerp(A,B,L.Dist/(L.Dist+R.Dist)),.49),Lo,Hi);
        }
    }
    void SoftenGradeChanges(){
        // Grade alone does not prevent a series of alternating ramps.
        // Bound the change of slope per metre between neighbouring chords.
        // Distances are actual map distances, even on highly split streets.
        TArray<int32> Curves;Curves.Reserve(Nodes.Num()/8);
        for(int32 K=0;K<Nodes.Num();++K){
            const auto& N=Nodes[K];
            if(N.Links.Num()!=2||N.IsHub())continue;
            const auto& A=N.Links[0];const auto& B=N.Links[1];
            const double Change=(N.Z-Nodes[A.To].Z)/A.Dist+(N.Z-Nodes[B.To].Z)/B.Dist;
            if(FMath::Abs(Change)>(A.Dist+B.Dist)/65000.){
                Curves.Add(K);
                for(const auto* Near:{&A,&B}){
                    const auto& Q=Nodes[Near->To];
                    if(Q.Links.Num()==2&&!Q.IsHub())Curves.Add(Near->To);
                }
            }
        }
        for(int32 P=0;P<32;++P){
            double Motion=0.;
            for(int32 J=0;J<Curves.Num();++J){
                const int32 K=Curves[P%2?Curves.Num()-1-J:J];auto& N=Nodes[K];
                const auto& L=N.Links[0];const auto& R=N.Links[1];
                const double A=Nodes[L.To].Z,B=Nodes[R.To].Z;
                const double Radius=FMath::Max(L.MaxGrade,R.MaxGrade)<.08?35000.:N.Width>=365.?22000.:13000.;
                const double Limit=.5*(L.Dist+R.Dist)/Radius;
                const double Change=(N.Z-A)/L.Dist+(N.Z-B)/R.Dist;
                if(FMath::Abs(Change)<=Limit)continue;
                const double Lo=FMath::Max(A-L.Dist*L.MaxGrade,B-R.Dist*R.MaxGrade);
                const double Hi=FMath::Min(A+L.Dist*L.MaxGrade,B+R.Dist*R.MaxGrade);
                if(Hi<=Lo)continue;
                const double DZ=(Change-FMath::Sign(Change)*Limit)/(1./L.Dist+1./R.Dist);
                const double H=FMath::Clamp(N.Z-DZ*.86,Lo,Hi);
                Motion=FMath::Max(Motion,FMath::Abs(N.Z-H));N.Z=H;
            }
            if(Motion<.025)break;
        }
    }
    bool ContinueToBridge(const FLanding& Foot){
        const auto Delta=Foot.Deck-Foot.Joint;
        const double Length=FMath::Min(1280.,Delta.Size());
        if(Length<45.)return false;
        const auto Aim=Delta.GetSafeNormal();
        const FIntPoint Key(FMath::FloorToInt(Foot.Joint.X/60.),FMath::FloorToInt(Foot.Joint.Y/60.));
        int32 Match=INDEX_NONE;double Slope=0.,Best=.57;
        for(int32 Y=-1;Y<=1;++Y)for(int32 X=-1;X<=1;++X){
            if(const auto* Group=Ends.Find(Key+FIntPoint(X,Y)))for(int32 Id:*Group){
                const auto& N=Nodes[Id];
                const double Gap=(N.P-Foot.Joint).Size();
                if(Gap>28.)continue;
                for(const auto& E:N.Links){
                    const auto& Other=Nodes[E.To];
                    const double Score=FVector2D::DotProduct(Aim,(N.P-Other.P).GetSafeNormal())-Gap*.005;
                    if(Score<=Best)continue;
                    Match=Id;Best=Score;Slope=FMath::Clamp((N.Z-Other.Z)/E.Dist,-.098,.098);
                }
            }
        }
        if(Match==INDEX_NONE)return false;
        // Continue the last ground tangent under just the abutment. Never
        // use the valley or another carriageway beneath an elevated span
        // as a vertical control point for the approach.
        const double H=Nodes[Match].Z;
        const double Width=FMath::Max(Foot.Half,Nodes[Match].Width);
        const auto B=Foot.Joint+Aim*Length;
        const int32 End=Nodes.AddDefaulted();Nodes[End].P=B;Nodes[End].Z=H+Slope*Length;
        auto& R=Runs.AddDefaulted_GetRef();
        R.Road={Foot.Joint,B,Width,.098,0.,0.};
        R.Length=R.Interval=Length;R.Dir=Aim;R.Knots={Match,End};R.Tangents={Slope,Slope};
        R.Buffer=FMath::Clamp(195.+Width*.15,210.,420.);R.Feather=FMath::Clamp(940.+Width*.32,1000.,1650.);
        R.Severity=FMath::Max3(38.,FMath::Abs(H-Survey.Height(Foot.Joint)),FMath::Abs(Nodes[End].Z-Survey.Height(B)));
        return true;
    }
    void FitJunctions(){
        // A shared low-gradient plane is fitted by least squares to the arms.
        // Use their widths as confidence. A short alley must not roll an
        // arterial's full cross-section through a corner.
        for(int32 K=0;K<Nodes.Num();++K){
            const auto& N=Nodes[K];if(!N.IsHub()||N.Links.IsEmpty())continue;
            double XX=.12,XY=0.,YY=.12,XZ=0.,YZ=0.;
            const double Radius=FMath::Clamp(FMath::Max(N.Width+78.,N.Apron),200.,1760.);
            for(const auto& Arm:N.Links){
                const auto& Other=Nodes[Arm.To];
                const auto D=(Other.P-N.P).GetSafeNormal();
                double Run=0.;
                const double End=Ahead(K,Arm,Radius*.95,Run);
                const double Trend=FMath::Clamp((End-N.Z)/FMath::Max(35.,Run),-.036,.036);
                const double W=FMath::Clamp(Other.Width/300.,.46,2.4);
                XX+=D.X*D.X*W;XY+=D.X*D.Y*W;YY+=D.Y*D.Y*W;
                XZ+=D.X*Trend*W;YZ+=D.Y*Trend*W;
            }
            const double Det=XX*YY-XY*XY;
            FVector2D Gradient((XZ*YY-YZ*XY)/Det,(YZ*XX-XZ*XY)/Det);
            if(Gradient.SizeSquared()>.019*.019)Gradient=Gradient.GetSafeNormal()*.019;
            Junctions.Add({N.P,Gradient,N.Z,Radius});
        }
    }
    // Tie parallel divided carriageways together so twin halves of one boulevard
    // share a coherent grade across steep hills rather than drifting apart.
    void TieParallelCarriageways(){
        if(Runs.IsEmpty())return;
        constexpr double BucketCm=4500.;
        auto Bucket=[](FVector2D P){return FIntPoint(FMath::FloorToInt(P.X/BucketCm),FMath::FloorToInt(P.Y/BucketCm));};
        struct FNodeRun{int32 Run;int32 Local;};
        TMap<FIntPoint,TArray<FNodeRun,TInlineAllocator<8>>> Grid;
        for(int32 RIdx=0;RIdx<Runs.Num();++RIdx){
            const auto& R=Runs[RIdx];
            if(R.Road.Half<160.||R.Road.Limit>0.115)continue;
            for(int32 I=0;I<R.Knots.Num();++I)
                Grid.FindOrAdd(Bucket(Nodes[R.Knots[I]].P)).Add({RIdx,I});
        }
        TArray<TPair<int32,int32>> Pairs;
        for(int32 RIdx=0;RIdx<Runs.Num();++RIdx){
            auto& R=Runs[RIdx];
            if(R.Road.Half<160.||R.Road.Limit>0.115)continue;
            for(int32 I=0;I<R.Knots.Num();++I){
                const int32 K=R.Knots[I];
                const auto& N=Nodes[K];
                const FIntPoint B=Bucket(N.P);
                int32 BestNode=INDEX_NONE;double BestGap=NRRoadCorridor::MaxGapCm;
                for(int32 DY=-1;DY<=1;++DY)for(int32 DX=-1;DX<=1;++DX){
                    const auto* List=Grid.Find(FIntPoint(B.X+DX,B.Y+DY));if(!List)continue;
                    for(const auto& Cand:*List){
                        if(Cand.Run==RIdx)continue;
                        const auto& Other=Runs[Cand.Run];
                        if(FMath::Abs(FVector2D::DotProduct(R.Dir,Other.Dir))<0.89)continue;
                        const int32 OK=Other.Knots[Cand.Local];
                        if(OK==K)continue;
                        const auto& ON=Nodes[OK];
                        const FVector2D Delta=ON.P-N.P;
                        const double Dist=Delta.Size();
                        if(Dist>NRRoadCorridor::MaxCenterCm||Dist<100.)continue;
                        const double Gap=Dist-R.Road.Half-Other.Road.Half;
                        if(Gap<-80.||Gap>=BestGap)continue;
                        if(FMath::Abs(ON.Z-N.Z)>320.)continue;
                        BestGap=Gap;BestNode=OK;
                    }
                }
                if(BestNode!=INDEX_NONE){
                    R.PairGap=FMath::Max(R.PairGap,FMath::Clamp(BestGap,0.,NRRoadCorridor::MaxGapCm));
                    if(K<BestNode)Pairs.Emplace(K,BestNode);
                }
            }
        }
        // Softly relax paired stations toward a shared boulevard grade plane.
        for(int32 Pass=0;Pass<10;++Pass)for(const auto& P:Pairs){
            auto& A=Nodes[P.Key];auto& B=Nodes[P.Value];
            const double Mid=.5*(A.Z+B.Z);
            A.Z=FMath::Lerp(A.Z,Mid,.40);
            B.Z=FMath::Lerp(B.Z,Mid,.40);
        }
    }
    void Finish(){
        Filter();TieParallelCarriageways();LimitGrades();SoftenGradeChanges();FitJunctions();
        for(auto& R:Runs){
            R.Tangents.Reserve(R.Knots.Num());
            for(int32 I=0;I<R.Knots.Num();++I){
                const auto& N=Nodes[R.Knots[I]];
                double Slope=0.;
                if(!N.IsHub()&&N.Links.Num()==2){
                    const auto& A=N.Links[0];const auto& B=N.Links[1];
                    const double X=(N.Z-Nodes[A.To].Z)/A.Dist,Y=(Nodes[B.To].Z-N.Z)/B.Dist;
                    const bool Forward=I>0 ? A.To==R.Knots[I-1] : B.To==R.Knots[1];
                    if(X*Y>0.)Slope=(Forward?1.:-1.)*2.*X*Y/(X+Y);
                    R.GradeChange=FMath::Max(R.GradeChange,FMath::Abs(X-Y));
                }else if(N.Links.Num()==1&&!N.IsHub()){
                    const auto& A=N.Links[0];Slope=(I==0?1.:-1.)*(Nodes[A.To].Z-N.Z)/A.Dist;
                }
                R.Tangents.Add(Slope);
                const auto P=R.Road.A+R.Dir*(I*R.Interval);
                R.Severity=FMath::Max(R.Severity,FMath::Abs(N.Z-Survey.Height(P)));
            }
            // A full strip outside the edge line protects the pavement from
            // interpolation across the bank. Strong cuts get a longer runout.
            const double Guard=FMath::Clamp(Survey.Step*.077,165.,365.);
            const double PairPad=R.PairGap>0.?FMath::Min(950.,R.PairGap*.58):0.;
            R.Buffer=FMath::Clamp(145.+R.Road.Half*.13+R.Severity*.15+PairPad,Guard,FMath::Max(420.,PairPad+240.));
            R.Feather=FMath::Clamp(640.+R.Severity*1.89+R.Road.Half*.45+PairPad*.4,720.,3900.);
        }
    }
};
} // namespace NRFormation
