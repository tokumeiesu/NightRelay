    void ResolveMetroLimits(){
        // Repair a short tagging gap only if both ends of this entire
        // component meet buried tracks. Real daylight portals stay open.
        TBitArray<> Seen(false,Nodes.Num());
        for(int32 I=0;I<Nodes.Num();++I){
            const auto& N=Nodes[I];
            if(Seen[I]||!N.Metro||!N.Surface||N.Elevated||N.Tram)continue;
            TArray<int32,TInlineAllocator<32>> Part;
            Part.Add(I);Seen[I]=true;
            double Run=0.,Depth=0.;
            int32 Ends=0,Layer=0;
            bool Open=false;
            for(int32 J=0;J<Part.Num();++J){
                const auto& A=Nodes[Part[J]];
                if(A.Buffer||A.Crossing||A.Links.Num()<2)Open=true;
                for(int32 K:A.Links){
                    const auto& B=Nodes[K];
                    if(B.Tunnel&&!B.Surface){
                        ++Ends;Layer=FMath::Min(Layer,B.Layer);Depth+=B.Depth;
                    }else if(B.Metro&&!B.Tram&&!B.Elevated&&B.Surface){
                        if(K>Part[J])Run+=(B.P-A.P).Size();
                        if(!Seen[K]){Part.Add(K);Seen[K]=true;}
                    }else Open=true;
                }
            }
            if(Open||Ends<2||Run>4650.)continue;
            for(int32 K:Part){
                auto& J=Nodes[K];
                J.Surface=false;J.Tunnel=true;J.Layer=FMath::Min(-1,Layer);
                J.Depth=FMath::Max(J.Depth,Depth/Ends);
            }
        }
        for(const auto& Pair:Graph.TramTiles)for(const auto& S:Pair.Value.Stops){
            if(S.Entry&&!S.HasAnchor)continue;
            const auto P=S.HasAnchor?S.Anchor:S.Point;
            const auto Home=Cell(P);
            for(int32 X=-6;X<=6;++X)for(int32 Y=-6;Y<=6;++Y)
                if(const auto* Bin=Bins.Find(Home+FIntPoint(X,Y)))for(int32 I:*Bin){
                    auto& N=Nodes[I];
                    if(!N.Tunnel||N.Surface||N.Tram!=S.Tram||(S.Metro&&!N.Metro)||
                       (S.Grade<0&&N.Layer!=S.Grade))continue;
                    const auto D=P-N.P;
                    if(FMath::Abs(N.Dir|D)<=5200.&&FMath::Abs(FVector2D::CrossProduct(N.Dir,D))<1450.)N.NearPlatform=true;
                }
        }
    }
