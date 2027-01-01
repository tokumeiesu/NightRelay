// Included inside NRCorridorBuild. Plan disjoint station intervals BEFORE
// generating a single vertex. The original centre lines remain routing data.
#include "NRSharedDeck.inl"
using FSection = NRCorridorGraph::FCorridorStation;

struct FCutRange {
    double Begin, End;                 // continuous indices on the source
    int32 FirstSeam, LastSeam;
};
struct FPairPoint {
    FSection Cross;
    int32 A = INDEX_NONE;
    double B = 0.;
    int32 Hand = 0;
    int32 Direction = 0;
};

static FSection SectionAt(const FBuiltChain& C, double At) {
    const int32 I=FMath::Clamp(FMath::FloorToInt32(At),0,C.Stations.Num()-2);
    const double F=FMath::Clamp(At-I,0.,1.);
    const auto& A=C.Stations[I];
    const auto& B=C.Stations[I+1];
    FSection R=F<.5?A:B;
    R.bNode=(F<=1.e-6&&A.bNode)||(F>=1.-1.e-6&&B.bNode);
    R.Pos=FMath::Lerp(A.Pos,B.Pos,F);
    R.S=FMath::Lerp(A.S,B.S,F);
    R.Z=FMath::Lerp(A.Z,B.Z,F);
    R.TerrainZ=FMath::Lerp(A.TerrainZ,B.TerrainZ,F);
    R.bLanding=(A.bLanding&&F<=1.e-5)||(B.bLanding&&F>=1.-1.e-5);
    if(A.MinimumZ>-1.e8&&B.MinimumZ>-1.e8)R.MinimumZ=FMath::Lerp(A.MinimumZ,B.MinimumZ,F);
    else if(F>1.e-5&&F<1.-1.e-5)R.MinimumZ=-1.e9;
    // Interpolate edge positions rather than rotating back to the centre line.
    const auto Left=FMath::Lerp(A.Edge(0),B.Edge(0),F);
    R.HalfW=(R.Pos-Left).Size();
    R.Right=(R.Pos-Left).GetSafeNormal();
    R.Dir=FVector2D(R.Right.Y,-R.Right.X);
    return R;
}

static FBuiltChain NewRun(const FBuiltChain& Original, int32 Source) {
    FBuiltChain C;
    C.SourceA=Source;C.DeckLayer=Original.DeckLayer;
    C.bHasParallelOppTwin=Original.bHasParallelOppTwin;
    C.bPromoted=true;
    C.ActiveStart=0;
    C.RoadName=Original.RoadName;
    C.Category=Original.Category;
    C.bFast=Original.bFast;
    C.bMotorway=Original.bMotorway;
    C.bTrunk=Original.bTrunk;
    C.bAvenue=Original.bAvenue;
    C.bOneWay=Original.bOneWay;
    C.ModeLanes=Original.ModeLanes;
    C.MedianWidthM=Original.MedianWidthM;
    return C;
}

static void PublishRun(TArray<FBuiltChain>& Output, FBuiltChain&& C) {
    if (C.Stations.Num()<2) return;
    C.ActiveEnd=C.Stations.Num()-1;
    for (const auto& St:C.Stations) {
        C.Bounds+=St.Pos;
        C.bHasBridge|=St.bMappedBridge;
        C.bHasWater|=St.bOverWater;
    }
    Output.Add(MoveTemp(C));
}

// Never infer an elevated interchange from crossfall in a DEM. Conversely,
// explicit elevated motor spans stay with the grade-separated deck builder.
// A river bridge keeps its dry approach pieces only when part of that crossing.
static void ClassifyLayers(TArray<FRawEdge>& Edges,const TArray<FNode>& Nodes,
                           const NRTransportRail::FIndex& Rails) {
    TSet<int32> Visited;
    for (int32 Id=0;Id<Edges.Num();++Id) {
        auto& E=Edges[Id];
        if (E.Span.Deck && !Visited.Contains(Id)) {
            TArray<int32> Group{Id};
            Visited.Add(Id);
            bool Water=false;
            for (int32 K=0;K<Group.Num();++K) {
                const auto& X=Edges[Group[K]];
                Water|=X.bOverWater;
                for (int32 Node:{X.NodeA,X.NodeB}) for (int32 Next:Nodes[Node].Edges) {
                    const auto& Other=Edges[Next];
                    if (!Other.Span.Deck || Visited.Contains(Next) ||
                        X.Span.Grade!=Other.Span.Grade || FMath::Abs(X.Dir|Other.Dir)<.65) continue;
                    Visited.Add(Next);
                    Group.Add(Next);
                }
            }
            for (int32 K:Group) {
                auto& B=Edges[K];
                B.bSeparateDeck=!Water || !B.Span.InferredDeckHeight || B.Span.Motorway;
            }
        }
        if (E.bSeparateDeck || E.Span.Motorway || Rails.Axes.IsEmpty()) continue;
        const int32 N=FMath::Clamp(FMath::CeilToInt32(E.Span.Length/1000.),1,64);
        for (int32 K=0;K<N && !E.bTram;++K) {
            const auto P=FMath::Lerp(E.Span.A,E.Span.B,(K+.5)/N);
            E.bTram=Rails.Near(P,E.Span.Width*50.+50.,E.Dir);
        }
    }
}

static bool PairCompatible(const FBuiltChain& A,const FBuiltChain& B) {
    if(A.DeckLayer!=B.DeckLayer||A.bMotorway!=B.bMotorway)return false;
    if(A.DeckLayer)return A.bHasParallelOppTwin&&B.bHasParallelOppTwin&&
        (IsSameOrBridgeName(A.RoadName,B.RoadName)||(A.bAvenue&&B.bAvenue));
    if (!A.bPromoted || !B.bPromoted || A.bMotorway || B.bMotorway ||
        (!A.RoadName.IsEmpty() && !B.RoadName.IsEmpty() && A.RoadName!=B.RoadName)) return false;
    if (!A.bOneWay && !B.bOneWay && !A.bHasWater && !B.bHasWater &&
        !(A.bHasParallelOppTwin && B.bHasParallelOppTwin && !A.RoadName.IsEmpty() && A.RoadName==B.RoadName))return false;
    return NRRoadCorridor::IsCompatiblePair(A.MedianWidthM,B.MedianWidthM,A.bFast,B.bFast,A.bAvenue,B.bAvenue,true);
}

static bool MakeCrossSection(const FSection& A, const FSection& B, const NRTransportRail::FIndex& Rails,
                             bool SameRoute, bool SharedStructure,FPairPoint& P) {
    const double Aligned=A.Dir|B.Dir;
    if (FMath::Abs(Aligned)<.86) return false;
    P.Direction=Aligned>=0.?1:-1;
    const auto Axis=(A.Dir+B.Dir*double(P.Direction)).GetSafeNormal();
    const FVector2D Normal(-Axis.Y,Axis.X);
    const double Lateral=(B.Pos-A.Pos)|Normal;
    const double Miss=FMath::Abs((B.Pos-A.Pos)|Axis);
    P.Hand=Lateral>=0.?1:-1;
    const double Gap=FMath::Abs(Lateral)-A.HalfW-B.HalfW;
    if (Gap < -(SharedStructure||SameRoute?255.:140.) || Gap>2050. || Miss>360.) return false;
    const auto InnerA=A.Edge(P.Hand>0?1:0);
    const auto InnerB=B.Edge(P.Hand*P.Direction>0?0:1);
    const bool Tram=Rails.Near((InnerA+InnerB)*.5,FMath::Max(180.,.5*Gap+120.),Axis);
    if (Gap>(SharedStructure?1150.:SameRoute?910.:535.)&&!Tram)return false;
    // A pair of river bridge tags seldom begins on the same cross section.
    // Only at-grade stretches reach this pass. The tram is independent
    // evidence that both approaches form a single avenue.
    if (A.bMappedBridge!=B.bMappedBridge && !(A.bOverWater || B.bOverWater) &&
        !(Tram && SameRoute) && !(SameRoute && Gap<330. && FMath::Abs(A.Z-B.Z)<65.)) return false;
    if (FMath::Abs(A.Z-B.Z)>(SharedStructure?1180.:Tram||SameRoute?630.:300.)) return false;
    const auto OuterA=A.Edge(P.Hand>0?0:1);
    const auto OuterB=B.Edge(P.Hand*P.Direction>0?1:0);
    auto& R=P.Cross;
    R.Pos=(OuterA+OuterB)*.5;
    R.HalfW=(OuterB-OuterA).Size()*.5;
    if (R.HalfW<180. || R.HalfW>2350.) return false;
    R.Right=(OuterB-OuterA).GetSafeNormal()*double(P.Hand);
    R.Dir=FVector2D(R.Right.Y,-R.Right.X);
    R.TerrainZ=(A.TerrainZ+B.TerrainZ)*.5;
    R.bOverWater=A.bOverWater||B.bOverWater;
    R.bMappedBridge=A.bMappedBridge||B.bMappedBridge;
    R.WaterZ=FMath::Max(A.WaterZ,B.WaterZ);
    R.bNode=A.bNode||B.bNode;
    R.bLanding=A.bLanding||B.bLanding;
    R.MinimumZ=FMath::Max(A.MinimumZ,B.MinimumZ);
    R.Z=FMath::Max3((A.Z+B.Z)*.5,R.WaterZ+145.,R.MinimumZ);
    R.bTram=Tram||A.bTram||B.bTram;
    R.bBridgeRail=R.bOverWater||R.bMappedBridge;
    R.bNeedsSubstructure=R.bBridgeRail;
    const auto SetBand=[&](int32 I,const FSection& S) {
        const double Scale=FMath::Min(1.,R.HalfW/FMath::Max(1.,A.HalfW+B.HalfW));
        R.OuterBandCm[I]=2.*S.HalfW*Scale;
        R.OuterLanes[I]=FMath::Max(1,NRRoadCorridor::EffectiveLaneCount(S.HalfW*.02,S.SegLanes,true));
    };
    SetBand(P.Hand>0?0:1,A);
    SetBand(P.Hand>0?1:0,B);
    R.WalkHint[P.Hand>0?0:1]=A.WalkHint[P.Hand>0?0:1];
    R.WalkHint[P.Hand>0?1:0]=B.WalkHint[P.Hand*P.Direction>0?1:0];
    R.SegLanes=R.OuterLanes[0]+R.OuterLanes[1];
    return true;
}

// A cut belongs to a pair only if both chains cover its entire interval.
// A one-point touch has no owner. Consecutive pairs share the boundary seam.
static void PlanSections(TArray<FBuiltChain>& Chains, const NRTransportRail::FIndex& Rails,
                         NRCorridorGraph::FState& Graph, int32& SeamCount) {
    TArray<FBuiltChain> Plan;
    TArray<TArray<FCutRange>> Cuts;
    Cuts.SetNum(Chains.Num());
    struct FRef { int32 Chain, Segment; };
    TMap<FIntPoint,TArray<FRef,TInlineAllocator<8>>> Candidates;
    const auto Cell=[](FVector2D P) {
        return FIntPoint(FMath::FloorToInt32(P.X/4400.),FMath::FloorToInt32(P.Y/4400.));
    };
    for (int32 J=0;J<Chains.Num();++J) {
        const auto& C=Chains[J];
        if (!C.bPromoted || (C.bMotorway&&!C.DeckLayer) || !C.bHasParallelOppTwin) continue;
        for (int32 I=C.ActiveStart;I<C.ActiveEnd;++I)
            Candidates.FindOrAdd(Cell((C.Stations[I].Pos+C.Stations[I+1].Pos)*.5)).Add({J,I});
    }
    auto Available=[&](int32 Chain,double A,double B) {
        if (A>B) Swap(A,B);
        for (const auto& Range:Cuts[Chain])
            if (A<Range.End-1.e-5 && B>Range.Begin+1.e-5) return false;
        return true;
    };
    auto ExistingSeam=[&](int32 Id,double U)->int32 {
        for (const auto& R:Cuts[Id]) {
            if (FMath::Abs(R.Begin-U)<1.e-5) return R.FirstSeam;
            if (FMath::Abs(R.End-U)<1.e-5) return R.LastSeam;
        }
        return INDEX_NONE;
    };
    for (int32 I=0;I<Chains.Num();++I) {
        const auto& A=Chains[I];
        if (!A.bPromoted || (A.bMotorway&&!A.DeckLayer) || !A.bHasParallelOppTwin) continue;
        TArray<FPairPoint> Run;
        int32 Peer=INDEX_NONE;
        auto Flush=[&]() {
            if (Run.Num()>=2) {
                const auto& B=Chains[Peer];
                const auto& First=Run[0];
                const auto& Last=Run.Last();
                const auto GetSeam=[&](const FPairPoint& P) {
                    int32 Key=ExistingSeam(I,P.A);
                    if (Key==INDEX_NONE) Key=ExistingSeam(Peer,P.B);
                    return Key==INDEX_NONE?SeamCount++:Key;
                };
                const int32 Begin=GetSeam(First), End=GetSeam(Last);
                Cuts[I].Add({double(First.A),double(Last.A),Begin,End});
                if (Last.B>First.B) Cuts[Peer].Add({First.B,Last.B,Begin,End});
                else Cuts[Peer].Add({Last.B,First.B,End,Begin});
                FBuiltChain Pair=NewRun(A,I);
                Pair.SourceB=Peer;
                Pair.bFast|=B.bFast;
                Pair.bTrunk|=B.bTrunk;
                Pair.bAvenue|=B.bAvenue;
                Pair.bOneWay=false;
                Pair.MedianWidthM=0.;
                for (auto& P:Run) {
                    auto& R=P.Cross;
                    if (Pair.Stations.Num()) {
                        const auto& Prev=Pair.Stations.Last();
                        R.S=Prev.S+(R.Pos-Prev.Pos).Size();
                    }
                    Pair.MedianWidthM+=R.HalfW*.02;
                    Pair.Stations.Add(R);
                }
                Pair.MedianWidthM/=Pair.Stations.Num();
                Pair.Stations[0].Seam=Begin;
                Pair.Stations.Last().Seam=End;
                PublishRun(Plan,MoveTemp(Pair));
                ++Graph.FusedTwinCount;
            }
            Run.Reset();
            Peer=INDEX_NONE;
        };
        for (int32 K=A.ActiveStart;K<=A.ActiveEnd;++K) {
            if (!Available(I,K,K)) { Flush(); continue; }
            const auto& St=A.Stations[K];
            const auto Base=Cell(St.Pos);
            double Best=1.e20;
            FPairPoint Hit;
            int32 Next=INDEX_NONE;
            for (int32 Y=-1;Y<=1;++Y) for (int32 X=-1;X<=1;++X) {
                const auto* Refs=Candidates.Find(Base+FIntPoint(X,Y));
                if (!Refs) continue;
                for (const auto& Ref:*Refs) {
                    if (Ref.Chain<=I) continue;
                    const auto& B=Chains[Ref.Chain];
                    if (!PairCompatible(A,B)) continue;
                    const auto& U=B.Stations[Ref.Segment];
                    const auto& V=B.Stations[Ref.Segment+1];
                    const auto Delta=V.Pos-U.Pos;
                    const double Sign=(St.Dir|U.Dir)<0.?-1.:1.;
                    const auto Along=(St.Dir+U.Dir*Sign).GetSafeNormal();
                    const double Length=Delta|Along;
                    if (FMath::Abs(Length)<1.) continue;
                    const double T=FMath::Clamp(((St.Pos-U.Pos)|Along)/Length,0.,1.);
                    const double At=Ref.Segment+T;
                    const auto D=U.Pos+T*Delta-St.Pos;
                    const double Error=FMath::Abs(D|Along);
                    if (Error>300. || (Error>3. && At>B.ActiveStart+1.e-5 && At<B.ActiveEnd-1.e-5) ||
                        !Available(Ref.Chain,At,At)) continue;
                    const double Score=FMath::Abs(FVector2D::CrossProduct(Along,D))+Error*6.+
                        (1.-FMath::Abs(St.Dir|U.Dir))*2100.-(Ref.Chain==Peer?400.:0.);
                    if (Score>=Best) continue;
                    FPairPoint Candidate;
                    Candidate.A=K;
                    Candidate.B=At;
                    if (!MakeCrossSection(St,SectionAt(B,At),Rails,!A.RoadName.IsEmpty()&&A.RoadName==B.RoadName,A.DeckLayer!=0,Candidate)) continue;
                    Next=Ref.Chain;
                    Hit=Candidate;
                    Best=Score;
                }
            }
            if (Next==INDEX_NONE) { Flush(); continue; }
            if (Run.Num()) {
                const auto& P=Run.Last();
                const double AlongB=(Hit.B-P.B)*P.Direction;
                const bool Match=Peer==Next && P.Direction==Hit.Direction && P.Hand==Hit.Hand &&
                    AlongB>1.e-5 && K==P.A+1 && Available(I,P.A,K) && Available(Next,P.B,Hit.B) &&
                    ((Hit.Cross.Edge(0)-P.Cross.Edge(0))|P.Cross.Dir)>.1 &&
                    ((Hit.Cross.Edge(1)-P.Cross.Edge(1))|P.Cross.Dir)>.1 &&
                    (Hit.Cross.Pos-P.Cross.Pos).Size()<840.;
                if (!Match) Flush();
            }
            Peer=Next;
            Run.Add(Hit);
        }
        Flush();
    }
    // Subtract complete intervals. Fractional peer endpoints are retained on
    // curved, reversed and differently segmented source lines.
    for (int32 I=0;I<Chains.Num();++I) {
        auto& C=Chains[I];
        if (!C.bPromoted) continue;
        if (!Cuts[I].Num()) {
            C.SourceA=I;
            PublishRun(Plan,MoveTemp(C));
            continue;
        }
        Cuts[I].Sort([](const FCutRange& A,const FCutRange& B){return A.Begin<B.Begin;});
        double Lower=C.ActiveStart;
        int32 Seam=INDEX_NONE;
        auto Tail=[&](double Upper,int32 To) {
            if (Upper-Lower<=1.e-5) return;
            FBuiltChain Part=NewRun(C,I);
            Part.Stations.Add(SectionAt(C,Lower));
            Part.Stations[0].Seam=Seam;
            for (int32 K=FMath::FloorToInt32(Lower)+1; K<Upper-1.e-5; ++K)
                Part.Stations.Add(C.Stations[K]);
            Part.Stations.Add(SectionAt(C,Upper));
            Part.Stations.Last().Seam=To;
            PublishRun(Plan,MoveTemp(Part));
        };
        for (const auto& R:Cuts[I]) {
            Tail(R.Begin,R.FirstSeam);
            Lower=R.End;
            Seam=R.LastSeam;
        }
        Tail(C.ActiveEnd,INDEX_NONE);
    }
    Graph.PairedCount=Graph.FusedTwinCount;
    Chains=MoveTemp(Plan);
}

// Smooth *along* the centre line, then solve once on the whole network.
// Water clearance is a lower bound, never a terrain target beneath the bridge.
static void SolveProfiles(TArray<FBuiltChain>& Chains,int32 SeamCount,bool Final,
                          const std::vector<NRBore::Path>& Bores) {
    NRTransportProfile::Network Profile(SeamCount);
    NRTransportTunnel::FPortalLimits Portals(Bores);
    TArray<int32> Ids;
    TMap<FIntVector,int32> Joints;
    TMap<int32,int32> JunctionPlanes;
    auto JointKey=[](const FBuiltChain& C,const FSection& S){
        return FIntVector(FMath::RoundToInt32(S.Pos.X*.1),FMath::RoundToInt32(S.Pos.Y*.1),S.bLanding?0:C.DeckLayer);
    };
    for (const auto& C:Chains) {
        for (const auto& S:C.Stations) {
            if (S.Seam!=INDEX_NONE)
                Joints.Add(JointKey(C,S),S.Seam);
        }
    }
    for (const auto& C:Chains) {
        int32 Last=INDEX_NONE;
        for (int32 K=0;K<C.Stations.Num();++K) {
            const auto& S=C.Stations[K];
            double Target=S.Z;
            if (!Final && K>0 && K<C.ActiveEnd && !S.bOverWater) {
                const double Span=S.bTram?1800.:1200.;
                double Sum=0., Weight=0.;
                auto Accumulate=[&](int32 I) {
                    const auto& P=C.Stations[I];
                    const double Dist=FMath::Abs(P.S-S.S);
                    if (Dist>Span) return false;
                    const double Interval=(C.Stations[FMath::Min(C.ActiveEnd,I+1)].S-
                                           C.Stations[FMath::Max(0,I-1)].S)*.5;
                    const double W=FMath::Square(1.-Dist/Span)*FMath::Min(Interval,300.);
                    Sum+=P.Z*W;Weight+=W;
                    return true;
                };
                for (int32 I=K;I<=C.ActiveEnd && Accumulate(I);++I) {}
                for (int32 I=K-1;I>=0 && Accumulate(I);--I) {}
                if (Weight>0.) Target=Sum/Weight;
            }
            const auto Key=JointKey(C,S);
            const bool End=S.bNode || K==0 || K==C.ActiveEnd;
            const int32* Existing=End?Joints.Find(Key):nullptr;
            const int32 Joint=S.Seam!=INDEX_NONE?S.Seam:(Existing?*Existing:INDEX_NONE);
            const int32 Id=Profile.Add(Target,C.Divided()?4.:1.,FMath::Max(S.MinimumZ,S.bOverWater?S.WaterZ+145.:-1.e9),Joint);
            if(Final&&!C.DeckLayer&&S.FlatGroup!=INDEX_NONE){
                if(const auto* Base=JunctionPlanes.Find(S.FlatGroup))Profile.LinkPair(Id,*Base,0.);
                else JunctionPlanes.Add(S.FlatGroup,Id);
            }
            if (End && !Existing) Joints.Add(Key,Id);
            if (Last!=INDEX_NONE) {
                const auto& P=C.Stations[K-1];
                const double Grade=S.bTram||P.bTram?.065:(C.bFast?.085:.115);
                Profile.LinkPair(Last,Id,(S.Pos-P.Pos).Size()*Grade);
                if(!C.DeckLayer&&!Bores.empty()&&!P.bOverWater&&!S.bOverWater&&!C.bFoot&&!C.bNonMotor){
                    const auto Along=(S.Pos-P.Pos).GetSafeNormal();
                    if(K==1||P.bNode)Portals.Match(P.Pos,Along,P.Z,Last);
                    if(End)Portals.Match(S.Pos,-Along,S.Z,Id);
                    Portals.Cross(P.Pos,S.Pos,P.Z,S.Z,Last,Id);
                }
            }
            Ids.Add(Id);
            Last=Id;
        }
    }
    int32 I=0;
    Portals.Apply(Profile);
    Profile.Solve();
    for (auto& C:Chains) for (auto& S:C.Stations) {
        S.Z=Profile.At(Ids[I++]);
        S.bNeedsSubstructure=S.bOverWater||S.bMappedBridge;
        S.bBridgeRail=S.bNeedsSubstructure&&!S.bAtJunction;
    }
}
