// Identify whole structures from parallel, laterally separated deck runs.
// Matching is independent of the digitisation direction and the row boundaries.
// Crossing decks, opposite layers and ramp forks retain their own profiles.
static void LinkElevatedPairs(TArray<FRawEdge>& Edges,const TArray<FNode>& Nodes,
                              const NRTransportRail::FIndex& Rails) {
    TMap<FIntPoint,TArray<int32,TInlineAllocator<6>>> Bins;
    const auto Cell=[](FVector2D P) {
        return FIntPoint(FMath::FloorToInt32(P.X/4200.),FMath::FloorToInt32(P.Y/4200.));
    };
    TArray<int32> Decks;
    for(int32 I=0;I<Edges.Num();++I){
        auto& E=Edges[I];
        if(!E.Span.Deck)continue;
        if(E.Span.Grade>=2||FMath::Max(E.Span.Rise0,E.Span.Rise1)>650.)E.bSeparateDeck=true;
        if(E.Category.EndsWith(TEXT("_link"))||E.Span.Width<2.8||E.Span.GoreSide)continue;
        Decks.Add(I);
        const int32 N=FMath::Clamp(FMath::CeilToInt(E.Span.Length/1000.),1,512);
        for(int32 K=0;K<=N;++K){
            auto& Bucket=Bins.FindOrAdd(Cell(FMath::Lerp(E.Span.A,E.Span.B,double(K)/N)));
            if(Bucket.IsEmpty()||Bucket.Last()!=I)Bucket.Add(I);
        }
    }
    TSet<int32> Seeds;
    for(int32 Id:Decks){
        auto& A=Edges[Id];
        const auto& R=A.Span;
        const FVector2D Mid=(R.A+R.B)*.5;
        const auto At=Cell(Mid);
        for(int32 Y=-1;Y<=1;++Y)for(int32 X=-1;X<=1;++X){
            const auto* List=Bins.Find(At+FIntPoint(X,Y));if(!List)continue;
            for(int32 Peer:*List){
                if(Peer==Id)continue;
                auto& B=Edges[Peer];const auto& S=B.Span;
                if(R.Grade!=S.Grade||R.Motorway!=S.Motorway||A.NodeA==B.NodeA||A.NodeB==B.NodeB||
                   A.NodeA==B.NodeB||A.NodeB==B.NodeA||FMath::Abs(A.Dir|B.Dir)<.908||
                   !NRRoadCorridor::IsCompatiblePair(R.Width,S.Width,R.Fast,S.Fast,R.Avenue,S.Avenue,true))continue;
                const double D=(Mid-S.A)|B.Dir;
                if(D< -145.||D>S.Length+145.)continue;
                const auto Foot=S.A+B.Dir*D;
                const double Gap=(Mid-Foot).Size()-(R.Width+S.Width)*50.;
                if(Gap< -240.||Gap>1850.)continue;
                const bool Tram=Rails.Near((Foot+Mid)*.5,FMath::Max(225.,Gap*.5+90.),A.Dir);
                const bool Named=!A.RoadName.IsEmpty()&&A.RoadName==B.RoadName;
                if(!Tram&&!Named&&(!R.OneWay||!S.OneWay||A.Category!=B.Category||
                   (!A.RoadName.IsEmpty()&&!B.RoadName.IsEmpty())||Gap>685.))continue;
                if(!Tram&&(!R.OneWay&&!S.OneWay&&Gap>365.))continue;
                if(!Tram&&Gap>(Named?1150.:685.))continue;
                const double Delta=FMath::Abs(R.OffsetAt(.5)-S.OffsetAt(FMath::Clamp(D/S.Length,0.,1.)));
                if(Delta>((Named||Tram)&&(R.InferredDeckHeight||S.InferredDeckHeight)?730.:260.))continue;
                A.bHasParallelOppTwin=B.bHasParallelOppTwin=true;
                A.bTram|=Tram;B.bTram|=Tram;
                if(A.bSeparateDeck||B.bSeparateDeck){Seeds.Add(Id);Seeds.Add(Peer);}
            }
        }
    }
    TArray<int32> Queue=Seeds.Array();
    for(int32 K=0;K<Queue.Num();++K){
        auto& A=Edges[Queue[K]];
        A.bSeparateDeck=false;A.bSharedDeck=true;A.bHasParallelOppTwin=true;
        for(int32 Node:{A.NodeA,A.NodeB})for(int32 Next:Nodes[Node].Edges){
            if(Seeds.Contains(Next))continue;
            const auto& B=Edges[Next];
            if(!B.Span.Deck||A.Span.Grade!=B.Span.Grade||A.Span.Motorway!=B.Span.Motorway||
               B.Category.EndsWith(TEXT("_link"))||B.Span.GoreSide||FMath::Abs(A.Dir|B.Dir)<.82||
               !IsSameOrBridgeName(A.RoadName,B.RoadName))continue;
            Seeds.Add(Next);Queue.Add(Next);
        }
    }
}
