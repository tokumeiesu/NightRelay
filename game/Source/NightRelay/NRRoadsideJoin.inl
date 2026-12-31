// The two values at an opening are surveyed ends of real ribbons. We never
// place a free-standing symbol at a guessed intersection radius.
struct FStreetEnds {
    struct FTip {
        FVector P,Outer;
        FVector2D Axis,Out;
        double Inset;
        bool Used=false;
    };
    struct FPair {
        int32 I,J;
        double Cost;
        FVector2D Corner;
        bool Straight;
    };
    TArray<FTip> Lines,Walks;
    static FIntPoint Key(const FVector2D& P){
        return FIntPoint(FMath::FloorToInt32(P.X/2600.),FMath::FloorToInt32(P.Y/2600.));
    }
    static double Cross(FVector2D U,FVector2D V){return FVector2D::CrossProduct(U,V);}
    void PaintEnd(FVector Edge,FVector2D Axis,FVector2D Out,double Inset){
        if(Axis.IsNearlyZero()||Inset<20.)return;
        const FVector P=Edge-FVector(Out,0.)*Inset;
        Lines.Add({P,Edge,Axis,Out,Inset});
    }
    void WalkEnd(FVector Inner,FVector Outer,FVector2D Axis){
        if(Axis.IsNearlyZero()||FVector::Dist2D(Inner,Outer)<65.)return;
        Walks.Add({Inner,Outer,Axis,FVector2D(Outer-Inner).GetSafeNormal(),0.});
    }
    static bool Fit(const FTip& A,const FTip& B,bool Ink,FPair& Match){
        const FVector2D P(A.P),Q(B.P);
        const double Dist=(Q-P).Size(),DZ=FMath::Abs(A.P.Z-B.P.Z);
        if(Dist<2.||Dist>(Ink?3160.:1170.)||DZ>FMath::Min(Ink?140.:80.,Dist*.116+16.))return false;
        const double Dot=A.Axis|B.Axis;
        Match.Straight=Dot<-.912&&(A.Out|B.Out)>.86;
        Match.Cost=Dist+DZ*4.;
        if(Match.Straight){
            if(((P-Q)|A.Axis)<=0.||((Q-P)|B.Axis)<=0.||
               FMath::Abs((P-Q)|A.Out)>FMath::Min(195.,Dist*.25+27.))return false;
            Match.Corner=(P+Q)*.5;
            return true;
        }
        const double D=Cross(A.Axis,B.Axis);
        if(FMath::Abs(D)<.27||Dot>.84||(A.Out|B.Axis)<.24||(B.Out|A.Axis)<.24)return false;
        const double AlongA=Cross(P-Q,B.Axis)/D,AlongB=Cross(P-Q,A.Axis)/D;
        if(FMath::Min(AlongA,AlongB)<(Ink?-7.:-24.)||
           FMath::Max(AlongA,AlongB)>(Ink?2250.:1080.)||AlongA+AlongB>Dist*2.28)return false;
        Match.Corner=P-A.Axis*AlongA;
        Match.Cost+=(AlongA+AlongB)*.37+FMath::Abs(Dot)*44.;
        return true;
    }
    static bool JoinLine(const FTip& A,const FTip& B,const FPair& Match,
                         const NRCorridorGraph::FState& G,NRRoadRuntime::FBatch& Batch){
        const FVector2D P(A.P),Q(B.P),K=Match.Corner;
        auto Follow=[&](const FTip& T,FVector2D End){
            const double L=(End-FVector2D(T.P)).Size();
            const int32 Count=FMath::Max(1,FMath::CeilToInt(L/90.));
            for(int32 I=0;I<Count;++I){
                const double F=double(I)/Count;
                const auto At=FMath::Lerp(FVector2D(T.P),End,F);
                double Z=0.,Gap=0.;
                if(!G.Paved.Sample(At,1.,Z,Gap)||FMath::Abs(Z-T.P.Z)>144.||
                   G.Driving.InMedian(At,Z,3.))return false;
                // A continuing line must not close the open mouth of a road.
                if((Match.Straight||L*(1.-F)>200.)&&
                    G.Driving.Occupied(At+T.Out*(T.Inset+64.),Z,-9.,143.))return false;
            }
            return true;
        };
        if(!Follow(A,K)||!Follow(B,K))return false;
        std::vector<NRRoadPaint::Quad> Marks;Marks.reserve(3);
        if(Match.Straight)PaintStroke(Marks,P,Q,13.);
        else{
            const double Cut=FMath::Min3(48.,(P-K).Size()*.23,(Q-K).Size()*.23);
            const auto L=K+A.Axis*Cut,R=K+B.Axis*Cut;
            PaintStroke(Marks,P+A.Axis*3.,L-A.Axis*2.,13.);
            PaintStroke(Marks,L,R,13.);
            PaintStroke(Marks,R-B.Axis*2.,Q+B.Axis*3.,13.);
        }
        // Project as one transaction. Losing either leg rejects the return.
        return NRPavementPaint::Project(G.Paved,Marks,FLinearColor(.634f,.634f,.574f),false,
            Batch.Paint,.991,(A.P.Z+B.P.Z)*.5,151.);
    }
    static bool JoinWalk(const FTip& A,const FTip& B,const FPair& Match,
                         NRCorridorGraph::FState& G,NRRoadRuntime::FBatch& Batch){
        struct FRow {FVector In,Out;};
        TArray<FRow,TInlineAllocator<5>> R;
        R.Add({A.P,A.Outer});
        if(!Match.Straight){
            const auto K=Match.Corner;
            const FVector2D OA(A.Outer),OB(B.Outer);
            const double D=Cross(A.Axis,B.Axis);
            const auto KOut=OA-A.Axis*(Cross(OA-OB,B.Axis)/D);
            const double W=FMath::Min(FVector::Dist2D(A.P,A.Outer),FVector::Dist2D(B.P,B.Outer));
            const double Width=(KOut-K).Size();
            if(Width>W*2.65||Width<W*.55)return false;
            const double Z=(A.P.Z+B.P.Z)*.5;
            const auto AlongA=(OA-KOut)|A.Axis,AlongB=(OB-KOut)|B.Axis;
            if(AlongA>3.&&AlongB>3.){
                R.Add({FVector(K,Z),FVector(KOut,Z)});
            }else{
                // On compact corners the outer paving already overlaps;
                // fill just the exposed strip leading into that overlap.
                const double Reach=FMath::Min((FVector2D(A.P)-K).Size(),(FVector2D(B.P)-K).Size());
                if(Reach<5.)return false;
                const auto Mid=K+(KOut-K)*FMath::Min(.92,Reach*.94/W);
                const auto Limit=FVector(FVector2D(Mid),Z);
                if(FVector::Dist2D(Limit,FVector(K,Z))<34.)return false;
                R.Add({FVector(K,Z),Limit});
            }
        }
        R.Add({B.P,B.Outer});
        for(int32 I=1;I<R.Num();++I){
            const auto& P=R[I-1];const auto& Q=R[I];
            const auto Along=(Q.In-P.In).GetSafeNormal2D();
            if(FVector::Dist2D(P.In,Q.In)<2.||((Q.Out-P.Out)|Along)<1.||
               Cross(FVector2D(Along),FVector2D(P.Out-P.In))*Cross(FVector2D(Along),FVector2D(Q.Out-Q.In))<=0.)return false;
            const int32 N=FMath::Max(2,FMath::CeilToInt(FVector::Dist2D(P.In,Q.In)/43.));
            for(int32 K=0;K<=N;++K){
                const auto L=FMath::Lerp(P.In,Q.In,double(K)/N);
                const auto H=FMath::Lerp(P.Out,Q.Out,double(K)/N);
                for(double F:{.09,.38,.72,.99}){
                    const auto M=FMath::Lerp(L,H,F);
                    if(G.Driving.InMedian(FVector2D(M),M.Z,8.)||
                       G.Driving.Occupied(FVector2D(M),M.Z,-4.,155.)||G.IsOverWater(FVector2D(M)))return false;
                }
            }
        }
        const FVector Down(0.,0.,29.);
        const FLinearColor Stone(.29f,.284f,.271f);
        double U=0.;
        for(int32 I=1;I<R.Num();++I){
            const auto& P=R[I-1];const auto& Q=R[I];
            const int32 Side=Cross(FVector2D(Q.In-P.In),FVector2D(P.Out-P.In))>0.?1:-1;
            const double W0=FVector::Dist2D(P.In,P.Out),W1=FVector::Dist2D(Q.In,Q.Out);
            const double V=U+FVector::Dist2D(P.In,Q.In)*.01;
            NRRoadRuntime::WalkFinish(Batch.Concrete,P.In,Q.In,Q.Out,P.Out,Side,U,V,(W0+W1)*.5,true);
            NRRoadRuntime::Panel(Batch.Concrete,P.In-Down,Q.In-Down,Q.In,P.In,Stone,Side<0);
            NRRoadRuntime::Panel(Batch.Trim,P.Out-Down,Q.Out-Down,Q.Out,P.Out,Stone,Side>0);
            G.AddWalk({P.In,Q.In,P.Out,Q.Out,U,V,false,false});
            const auto C=(P.In+P.Out)*.5,D=(Q.In+Q.Out)*.5;
            G.RegisterSurfaceZone(FVector2D(C),FVector2D(D),FMath::Max(W0,W1)*.5+18.,C.Z-8.,D.Z-8.,false);
            U=V;
        }
        return true;
    }
    template<class Flush> void Connect(NRCorridorGraph::FState& Graph,NRRoadRuntime::FBatch& Batch,Flush FlushBatch){
        for(bool Ink:{true,false}){
            auto& Ends=Ink?Lines:Walks;
            TMap<FIntPoint,TArray<int32,TInlineAllocator<6>>> Bins;
            TArray<FPair> Pairs;
            const int32 Range=Ink?2:1;
            for(int32 I=0;I<Ends.Num();++I){
                const auto Home=Key(FVector2D(Ends[I].P));
                for(int32 X=-Range;X<=Range;++X)for(int32 Y=-Range;Y<=Range;++Y)
                    if(const auto* Nearby=Bins.Find(Home+FIntPoint(X,Y)))for(int32 J:*Nearby){
                        FPair Pair{I,J,0.,FVector2D::ZeroVector,false};
                        if(Fit(Ends[I],Ends[J],Ink,Pair))Pairs.Add(Pair);
                    }
                Bins.FindOrAdd(Home).Add(I);
            }
            Pairs.Sort([](const FPair& A,const FPair& B){
                return A.Cost==B.Cost?(A.I==B.I?A.J<B.J:A.I<B.I):A.Cost<B.Cost;
            });
            for(const auto& Match:Pairs){
                auto& A=Ends[Match.I];auto& B=Ends[Match.J];
                if(A.Used||B.Used)continue;
                if(Ink?JoinLine(A,B,Match,Graph,Batch):JoinWalk(A,B,Match,Graph,Batch))A.Used=B.Used=true;
                if(Batch.Count()>88000)FlushBatch();
            }
        }
    }
};
