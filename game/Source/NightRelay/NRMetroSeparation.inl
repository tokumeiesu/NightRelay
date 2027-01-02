    // Protect over/under crossings before rail, train, station and cut meshes
    // are published. Independent levels may share XY but never share a floor.
    void SeparateBores(NRTransportProfile::Network& Profile)const{
        TArray<int32> Line;Line.Init(INDEX_NONE,Nodes.Num());
        TArray<int32> Queue;
        for(int32 I=0;I<Nodes.Num();++I){
            if(!Nodes[I].Tunnel||Nodes[I].Surface||Line[I]!=INDEX_NONE)continue;
            Line[I]=I;Queue.Reset();Queue.Add(I);
            for(int32 K=0;K<Queue.Num();++K)for(int32 J:Nodes[Queue[K]].Links){
                if(Line[J]!=INDEX_NONE||!Nodes[J].Tunnel||Nodes[J].Surface)continue;
                Line[J]=I;Queue.Add(J);
            }
        }
        struct FCrossingLevel {int32 Upper,Lower;double Clearance;};
        TArray<FCrossingLevel> Crossings;
        for(int32 I=0;I<Nodes.Num();++I){
            if(Line[I]==INDEX_NONE)continue;
            const auto& A=Nodes[I];
            Nearby(A.P,[&](int32 J){
                if(J<=I||Line[J]==INDEX_NONE||Line[I]==Line[J])return;
                const auto& B=Nodes[J];
                const bool Ordered=A.Layer<0&&B.Layer<0&&A.Layer!=B.Layer;
                const bool DepthKnown=A.Depth>0.&&B.Depth>0.&&FMath::Abs(A.Depth-B.Depth)>235.;
                const double Dot=FMath::Abs(A.Dir|B.Dir);
                if(!Ordered&&!DepthKnown&&Dot>.64)return;
                const FVector2D D=B.P-A.P;
                const double Range=A.NearPlatform||B.NearPlatform?680.:489.;
                if(D.SizeSquared()>Range*Range)return;
                // Parallel running lines of a pair share their natural grade.
                // Unlabelled, non-intersecting curves must also remain apart.
                if(!Ordered&&!DepthKnown){
                    const double Cross=FVector2D::CrossProduct(A.Dir,B.Dir);
                    if(FMath::Abs(Cross)<.35||FMath::Abs(FVector2D::CrossProduct(D,A.Dir)/Cross)>187.
                       ||FMath::Abs(FVector2D::CrossProduct(D,B.Dir)/Cross)>187.)return;
                }
                const bool FirstAbove=Ordered?A.Layer>B.Layer:DepthKnown?A.Depth<B.Depth:Line[I]<Line[J];
                const auto& Upper=FirstAbove?A:B;const auto& Lower=FirstAbove?B:A;
                // Include lining, slab, and the maximum vertical difference
                // to a crossing between adjacent height samples.
                Crossings.Add({Upper.Index,Lower.Index,(Lower.Metro?738.:768.)+(Upper.NearPlatform?38.:0.)});
            });
        }
        if(Crossings.IsEmpty())return;
        // Propagate the ceiling through each affected approach without
        // introducing a vertical step. Lower and upper portals still apply.
        TMap<int32,double> Caps;
        for(int32 Tier=0;Tier<4;++Tier){
            Caps.Reset();
            for(const auto& X:Crossings){
                const double Limit=Profile.At(X.Upper)-X.Clearance;
                if(Profile.At(X.Lower)<=Limit+.05)continue;
                if(double* Prior=Caps.Find(X.Lower))*Prior=FMath::Min(*Prior,Limit);
                else Caps.Add(X.Lower,Limit);
            }
            if(Caps.IsEmpty())break;
            for(const auto& Entry:Caps)Profile.Cap(Entry.Key,Entry.Value);
            Profile.Solve();
        }
    }
