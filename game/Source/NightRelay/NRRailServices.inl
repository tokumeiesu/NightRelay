    // A service is generated only between two mapped stops connected by
    // a traversable rail path. All path work happens on the survey worker.
    void Routes(){
        using namespace NRTransportRail;
        auto& Net=Graph.Railway;
        if(Net.Platforms.Num()<2||SpanNodes.Num()!=Net.Spans.Num())return;
        TSet<int32> ServedPlatforms;
        for(const auto& Exit:Net.Access)ServedPlatforms.Add(Exit.Value.Station);
        TMap<int32,int32> StopsAt;
        TArray<int32> OriginNodes;OriginNodes.Init(INDEX_NONE,Net.Platforms.Num());
        TArray<int32> Order;
        for(int32 Id=0;Id<Net.Platforms.Num();++Id){
            const auto& H=Net.Platforms[Id];
            FPin Hit;
            if(H.Key.IsEmpty()||H.Name.IsEmpty()||!Net.Nearest(FVector2D(H.Track),185.,Hit,FVector2D(H.Facing),H.Tram?1:0,-1,H.Track.Z,H.Grade,H.Underground?1:0,H.Underground))continue;
            if(H.Underground&&!ServedPlatforms.Contains(Id))continue;
            const auto Pair=SpanNodes[Hit.Index];const auto P=FVector2D(H.Track);
            const int32 J=(Nodes[Pair.X].P-P).SizeSquared()<(Nodes[Pair.Y].P-P).SizeSquared()?Pair.X:Pair.Y;
            if(StopsAt.Contains(J))continue;
            StopsAt.Add(J,Id);Order.Add(Id);OriginNodes[Id]=J;
        }
        if(Order.Num()<2)return;
        Order.Sort([&](int32 I,int32 J){return Net.Platforms[I].Track.SizeSquared2D()<Net.Platforms[J].Track.SizeSquared2D();});
        struct FCandidate {double Cost;int32 Id;bool operator<(const FCandidate& B)const{return Cost==B.Cost?Id<B.Id:Cost<B.Cost;}};
        struct FCost {double Cost=DBL_MAX;int32 Prev=INDEX_NONE;};
        TSet<int32> Occupied;
        TMap<int32,FCost> Path;
        TArray<FCandidate> Queue;
        int32 TotalBudget=103000;
        TSet<int32> Consumed;
        auto Extend=[&](int32 Start,int32 Incoming,TArray<int32>& Out)->int32{
            const auto& A=Net.Platforms[StopsAt.FindChecked(Start)];
            Path.Reset();Queue.Reset();
            Path.Add(Start,{0.,INDEX_NONE});Queue.HeapPush(FCandidate{0.,Start});
            int32 Goal=INDEX_NONE,Seen=0;
            while(!Queue.IsEmpty()&&++Seen<11700&&--TotalBudget>0){
                FCandidate Next;Queue.HeapPop(Next,EAllowShrinking::No);
                const int32 U=Next.Id;
                const auto C=Path.FindChecked(U);if(C.Cost<Next.Cost)continue;
                if(U!=Start)if(const auto* End=StopsAt.Find(U)){
                    if(C.Cost>=6300.&&!Occupied.Contains(*End)&&Net.Platforms[*End].Name!=A.Name&&Net.Platforms[*End].Tram==A.Tram){
                        Goal=U;break;
                    }
                    if(C.Cost>6300.)continue;
                }
                const auto& N=Nodes[U];
                const int32 Prev=C.Prev>=0?C.Prev:Incoming;
                for(int32 V:N.Links){
                    if(V==Prev||Consumed.Contains(V))continue;
                    const auto& M=Nodes[V];
                    if(M.Tram!=A.Tram||N.Tram!=A.Tram||FMath::Abs(N.Gauge-M.Gauge)>6.)continue;
                    const auto D=M.P-N.P;
                    const double Alignment=Prev<0?1.:((N.P-Nodes[Prev].P).GetSafeNormal()|D.GetSafeNormal());
                    if(Alignment<(A.Tram?.59:.71))continue;
                    const double Cost=C.Cost+D.Size()+FMath::Max(0.,1.-Alignment)*1500.;
                    if(Cost>383000.)continue;
                    auto& Best=Path.FindOrAdd(V);
                    if(Best.Cost<=Cost)continue;
                    Best={Cost,U};Queue.HeapPush(FCandidate{Cost,V});
                }
            }
            if(Goal<0)return INDEX_NONE;
            TArray<int32> Back;
            for(int32 U=Goal;U!=Start;U=Path.FindChecked(U).Prev){
                if(U<0||Back.Num()>Path.Num())return INDEX_NONE;
                Back.Add(U);
            }
            if(Back.IsEmpty())return INDEX_NONE;
            for(int32 K=Back.Num()-1;K>=0;--K){Out.Add(Back[K]);Consumed.Add(Back[K]);}
            Occupied.Add(StopsAt.FindChecked(Goal));
            return Goal;
        };
        // Grow both ends along connected track only. Short platform pairs
        // can now form a through service without merging parallel tracks,
        // taking a switch in reverse or skipping an intermediate stop.
        for(int32 Id:Order){
            if(TotalBudget<=0||Net.Services.Num()>=24)break;
            if(Occupied.Contains(Id))continue;
            const int32 Start=OriginNodes[Id];
            if(Start<0||Consumed.Contains(Start))continue;
            TArray<int32> Front,Back;
            TSet<int32> Calls;
            Calls.Add(Start);Consumed.Add(Start);
            auto Grow=[&](TArray<int32>& Chain,int32 Ahead){
                int32 Last=Start;
                while(Calls.Num()<16&&TotalBudget>0){
                    const int32 Prev=Chain.Num()>=2?Chain[Chain.Num()-2]:Chain.Num()?Start:Ahead;
                    const int32 End=Extend(Last,Prev,Chain);
                    if(End<0)break;
                    Calls.Add(End);Last=End;
                }
            };
            Grow(Front,INDEX_NONE);
            if(Front.IsEmpty()){Consumed.Remove(Start);continue;}
            Grow(Back,Front[0]);
            Occupied.Add(Id);
            TArray<int32> Chain;
            for(int32 J=Back.Num()-1;J>=0;--J)Chain.Add(Back[J]);
            Chain.Add(Start);Chain.Append(Front);
            if(Net.Platforms[StopsAt.FindChecked(Chain.Last())].Key<Net.Platforms[StopsAt.FindChecked(Chain[0])].Key)
                for(int32 J=0;J<Chain.Num()/2;++J)Chain.Swap(J,Chain.Num()-1-J);
            auto Line=MakeShared<FRoute>();Line->Tram=Net.Platforms[Id].Tram;
            double L=0.;
            for(int32 J:Chain){
                const auto& N=Nodes[J];Line->Metro|=N.Metro;
                const auto Q=FVector(N.P,N.Target);
                if(!Line->Points.IsEmpty())L+=FVector::Distance(Line->Points.Last(),Q)*.01;
                Line->Points.Add(Q);Line->Length.Add(L);
                if(!Calls.Contains(J))continue;
                const auto& Station=Net.Platforms[StopsAt.FindChecked(J)];
                const FString Prefix=Line->Tram?TEXT("tram-profile/"):TEXT("rail-profile/");
                const auto Landing=Station.Underground?Station.At(Station.Along(Q)):Station.Center;
                Line->Stops.Add({Prefix+Station.Key,Station.Name,Landing,L});
            }
            if(L<61.||Line->Stops.Num()<2)continue;
            const auto& From=Line->Stops[0];const auto& To=Line->Stops.Last();
            Line->Id=From.Key;Line->End=To.Key;
            Line->Origin=From.Name;Line->Destination=To.Name;
            Line->BeginDoor=From.Platform;Line->EndDoor=To.Platform;
            Net.Services.Add(Line);
        }
    }
