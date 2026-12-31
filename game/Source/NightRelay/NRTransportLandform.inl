// Compare both shoulders against the original height field. A road baked
// into the terrain must not bias a later streaming pass toward the cliff.
static void FitShelf(FBuiltChain& Chain,const TArray<FRawEdge>& Edges,const TArray<FNode>& Nodes,
                     TFunctionRef<double(const FVector2D&)> Raw,
                     TFunctionRef<bool(const FVector2D&,double&)> Water){
    auto& S=Chain.Stations;
    if(S.Num()<4||Chain.bMotorway||Chain.bHasParallelOppTwin||Chain.bFoot||Chain.bNonMotor||
       Chain.MedianWidthM>10.5||S.Last().S<1750.)return;
    TArray<double> Off,Space;
    Off.Init(0.,S.Num());Space.Init(1.e9,S.Num());
    bool Any=false;int32 Seg=0;
    for(int32 I=0;I<S.Num();++I){
        auto& K=S[I];
        if(!I||I==S.Num()-1||K.bTram||K.bOverWater||K.bMappedBridge)Space[I]=0.;
        if(I&&K.bNode&&Chain.Segs.IsValidIndex(Seg)){
            const auto& Piece=Chain.Segs[Seg++];const auto& E=Edges[Piece.EdgeIdx];
            if(Nodes[Piece.bReversed?E.NodeA:E.NodeB].Edges.Num()!=2)Space[I]=0.;
        }
        if(!Space[I])continue;
        const auto Across=K.Right;
        const double H=Raw(K.Pos),Probe=K.HalfW+235.;
        const double L=Raw(K.Pos-Across*Probe),R=Raw(K.Pos+Across*Probe);
        // Keep the mapped centre on normal hills and in a cut with two high banks.
        if(H-FMath::Min(L,R)<135.||FMath::Abs(L-R)<190.)continue;
        const double Sign=L<R?1.:-1.;
        const double Cap=FMath::Min(530.,K.HalfW*1.20+175.);
        const double Narrow=K.HalfW+68.;
        auto Cost=[&](double Offset){
            const auto P=K.Pos+Across*(Sign*Offset);
            const double Center=Raw(P);
            double WZ=0.;
            if(FMath::Abs(Center-H)>178.||Water(P,WZ))return 1.e8;
            double Value=Offset*.095+FMath::Abs(Center-H)*.52;
            double Gaps[2]={0.,0.};
            for(int32 J=0;J<2;++J){
                const FVector2D D=Across*(J?1.:-1.);
                const double Side=Raw(P+D*Narrow)-Center;
                if(Water(P+D*Narrow,WZ))return 1.e8;
                Value+=FMath::Abs(Side)*(Side<0.?1.8:.83);
                for(int32 K0=0;K0<=5;++K0){
                    const double Rise=Raw(P+D*(Narrow+105.*K0))-Center;
                    if(Rise< -82.||Rise>114.)break;
                    Gaps[J]+=105.;
                }
            }
            return Value+FMath::Abs(Gaps[0]-Gaps[1])*.22-FMath::Min(Gaps[0],Gaps[1])*.41;
        };
        const double Initial=Cost(0.);double Best=Initial;
        for(double D=60.;D<=Cap;D+=60.){
            const double Candidate=Cost(D);
            if(Candidate<Best-3.){Best=Candidate;Off[I]=Sign*D;}
        }
        if(Initial-Best<52.)Off[I]=0.;
        Any|=Off[I]!=0.;
    }
    if(!Any)return;
    // Reserve the mouth of every intersection and bridge, then limit sideways
    // slew in metres of run. No snapping a station onto the other carriageway.
    for(int32 Pass=0;Pass<2;++Pass){
        for(int32 J=1;J<S.Num();++J){
            const int32 I=Pass?S.Num()-1-J:J,Prev=I+(Pass?1:-1);
            Space[I]=FMath::Min(Space[I],Space[Prev]+FMath::Abs(S[I].S-S[Prev].S));
        }
    }
    TArray<double> Filter=Off;
    for(int32 Pass=0;Pass<3;++Pass){
        for(int32 I=1;I+1<S.Num();++I){
            const double Max=FMath::Max(0.,Space[I]-180.)*.17;
            Filter[I]=FMath::Clamp((Off[I-1]+Off[I]*2.+Off[I+1])*.25,-Max,Max);
        }
        Swap(Filter,Off);
    }
    for(int32 Pass=0;Pass<2;++Pass)for(int32 J=1;J<S.Num();++J){
        const int32 I=Pass?S.Num()-1-J:J,Prev=I+(Pass?1:-1);
        const double Limit=.145*FMath::Abs(S[I].S-S[Prev].S);
        Off[I]=FMath::Clamp(Off[I],Off[Prev]-Limit,Off[Prev]+Limit);
    }
    Chain.Bounds=FBox2D(ForceInit);
    for(int32 I=0;I<S.Num();++I){
        auto& K=S[I];double WZ=0.;
        if(FMath::Abs(Off[I])>.5&&Space[I]>0.){
            const auto Next=K.Pos+K.Right*Off[I];
            if(!Water(Next,WZ)&&!Water(Next-K.Right*K.HalfW,WZ)&&!Water(Next+K.Right*K.HalfW,WZ)){
                K.Pos=Next;K.TerrainZ=Raw(Next);
            }
        }
        Chain.Bounds+=K.Pos;
        if(I)K.S=S[I-1].S+(K.Pos-S[I-1].Pos).Size();
    }
    for(int32 I=0;I<S.Num();++I){
        const auto D=(S[FMath::Min(I+1,S.Num()-1)].Pos-S[FMath::Max(I-1,0)].Pos).GetSafeNormal();
        if(!D.IsNearlyZero()){S[I].Dir=D;S[I].Right=FVector2D(-D.Y,D.X);}
    }
}

// Estimate a portal pair on a through road where the unformed mountain
// rises faster than a usable road can from *both* approaches. A sustained
// uphill road or an exposed cliff edge has no such pair. Do not bridge a
// watercourse, branch, railway or structural deck with a guessed tunnel.
static void CutMountainRuns(TArray<FBuiltChain>& Chains,const TArray<FRawEdge>& Edges,
        const TArray<FNode>& Nodes,TFunctionRef<double(const FVector2D&)> Raw,
        std::vector<NRBore::Path>& Paths){
    TArray<FBuiltChain> Output;
    Output.Reserve(Chains.Num());
    for(int32 CI=0;CI<Chains.Num();++CI){
        auto& C=Chains[CI];const auto& S=C.Stations;
        const int32 N=S.Num();
        if(!C.bPromoted||C.DeckLayer||C.bFoot||C.bSidewalk||C.bNonMotor||N<8||S.Last().S<4300.||
           C.MedianWidthM<2.5||C.MedianWidthM>28.||C.Category==TEXT("service")||C.Category==TEXT("living_street")){
            Output.Add(MoveTemp(C));continue;
        }
        const double Grade=C.bFast?.087:.119;
        struct FRead {double Z=0.,Wing=0.;int32 A=0,B=0;bool Block=false;};
        TArray<FRead> Land;Land.SetNum(N);
        int32 Seg=0;
        for(int32 I=0;I<N;++I){
            const auto& St=S[I];auto& K=Land[I];K.A=K.B=I;
            K.Z=Raw(St.Pos);
            const FVector2D Offset=St.Right*(St.HalfW+48.);
            K.Wing=FMath::Min(Raw(St.Pos+Offset),Raw(St.Pos-Offset));
            K.Block=St.bMappedBridge||St.bTram||St.bOverWater||!FMath::IsFinite(K.Z)||
                    !FMath::IsFinite(K.Wing)||St.HalfW<121.||St.HalfW>1450.;
            if(I&&St.bNode&&C.Segs.IsValidIndex(Seg)){
                const auto& Part=C.Segs[Seg++];const auto& E=Edges[Part.EdgeIdx];
                if(Nodes[Part.bReversed?E.NodeA:E.NodeB].Edges.Num()>2)K.Block=true;
            }
            if(I&&I+1<N&&((St.Pos-S[I-1].Pos).GetSafeNormal()|(S[I+1].Pos-St.Pos).GetSafeNormal())<.78)K.Block=true;
        }
        for(int32 I=1;I<N;++I){
            const int32 A=Land[I-1].A;
            if(!Land[I].Block&&!Land[I-1].Block&&Land[A].Z+(S[I].S-S[A].S)*Grade<Land[I].Z)Land[I].A=A;
            const int32 J=N-I-1,B=Land[J+1].B;
            if(!Land[J].Block&&!Land[J+1].Block&&Land[B].Z+(S[B].S-S[J].S)*Grade<Land[J].Z)Land[J].B=B;
        }
        int32 Head=0;
        auto Surface=[&](int32 Begin,int32 End){
            if(Begin>=End)return;
            auto Part=NewRun(C,CI);
            Part.bHasParallelOppTwin=C.bHasParallelOppTwin;
            Part.MaxLanes=C.MaxLanes;
            Part.Stations.Append(S.GetData()+Begin,End-Begin+1);
            for(auto& St:Part.Stations)St.S-=S[Begin].S;
            Part.Stations[0].bNode=Part.Stations.Last().bNode=true;
            PublishRun(Output,MoveTemp(Part));
        };
        int32 LastA=INDEX_NONE,LastB=INDEX_NONE;
        for(int32 I=2;I<N-2;++I){
            const auto& K=Land[I];
            int32 A=FMath::Max(Head+1,K.A),B=FMath::Min(K.B,N-2);
            if(K.Block||A>=I||B<=I||S[B].S-S[A].S<3250.||B-A>2300)continue;
            const double Left=Land[A].Z+(S[I].S-S[A].S)*Grade;
            const double Right=Land[B].Z+(S[B].S-S[I].S)*Grade;
            if(K.Z-FMath::Max(Left,Right)<410.)continue;
            const double Run=S[B].S-S[A].S;
            if(Run>700000.||FMath::Abs(Land[A].Z-Land[B].Z)>Run*.104)continue;
            // One pass per ridge. A dense DEM can yield hundreds of
            // stations with the exact same bounding pair and chord.
            if(LastA==A&&LastB==B)continue;
            LastA=A;LastB=B;
            auto Line=[&](int32 J){
                return FMath::Lerp(Land[A].Z,Land[B].Z,(S[J].S-S[A].S)/Run);
            };
            // Find the first and last actual intersections with the flank.
            int32 First=-1,Last=-1;double Covered=0.,Gap=0.,Worst=0.,Top=0.;
            bool Clear=true;
            for(int32 J=A;J<=B;++J){
                if(Land[J].Block){Clear=false;break;}
                const double H=Land[J].Z-Line(J);
                if(H< -210.){Clear=false;break;}
                if(H>=205.){
                    if(First<0)First=J;
                    Last=J;
                }
                if(J==A)continue;
                const double DS=S[J].S-S[J-1].S;
                const double Cover=FMath::Min(Land[J].Wing-Line(J)+130.,H);
                Top=FMath::Max(Top,Cover);
                if(Cover>=652.){Worst=FMath::Max(Worst,Gap);Covered+=DS;Gap=0.;}
                else if(Covered>0.&&H<185.)Gap+=DS;
                if(Worst>1200.){Clear=false;break;}
            }
            if(!Clear||First<0||Last<=First||Worst>1200.||Covered<1240.||Top<880.)continue;
            const int32 L=FMath::Max(A,First-1),R=FMath::Min(B,Last+1);
            const double Length=S[R].S-S[L].S;
            if(L<=Head||R>=N-1||Length<2920.||Covered<Length*.32||
               (S[R].Pos-S[L].Pos).Size()<Length*.75||
               FMath::Abs(Land[L].Z-Land[R].Z)>Length*.118)continue;
            NRBore::Path Bore;
            Bore.layer=-1;Bore.inferred=true;Bore.oneWay=C.bOneWay;Bore.lanes=C.ModeLanes;
            Bore.zA=Land[L].Z+6.;Bore.zB=Land[R].Z+6.;
            const auto U=S[L].Right*S[L].HalfW,V=-S[R].Right*S[R].HalfW;
            Bore.acrossA={U.X,U.Y};Bore.acrossB={V.X,V.Y};
            Bore.width=FMath::Clamp(C.MedianWidthM*100.,245.,2850.);
            for(int32 J=L;J<=R;++J){
                const auto P=S[J].Pos;
                if(!Bore.points.empty()){
                    const auto& Prev=Bore.points.back();
                    const double Step=(P-FVector2D(Prev.x,Prev.y)).Size();
                    if(J!=R&&Step<140.)continue;
                    Bore.length+=Step;
                }
                Bore.points.push_back({P.X,P.Y});
            }
            // Do not remove a usable surface chain for a folded arch.
            if(Bore.points.size()<3||!NRTransportTunnel::CanFormBore(Bore))continue;
            Surface(Head,L);
            Paths.push_back(std::move(Bore));
            Head=R;I=R+1;
        }
        if(Head)Surface(Head,N-1);else Output.Add(MoveTemp(C));
    }
    Chains=MoveTemp(Output);
}
