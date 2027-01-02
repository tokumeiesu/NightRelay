// Survey every mapped running line in the same local plane as the road
// network. A source row, a water polygon and a bridge tag are independent cuts.
// The rail-head datum is shared by both rails, sleepers, deck and wire supports.
struct FTrackGrade {
    using FSource=NRTransportRail::FTrackSource;
    using FStation=NRTransportRail::FTrackStation;
    struct FJoint{
        FVector2D P,Dir;
        double Ground=0.,Water=-1.e9,Deck=-1.e9,Paving=-1.e9,Target=0.;
        double Gauge=0.,WetHeight=0.;
        int32 Layer=0,Index=INDEX_NONE;
        bool Tram=false,Wet=false,Shared=false,Crossing=false,Elevated=false;
        double Depth=0.;uint32 Way=0;
        bool Tip=false,NearPlatform=false;
        bool Tunnel=false,Surface=false,Covered=false,Metro=false,Seam=false,Buffer=false,Wire=false;
        TArray<int32,TInlineAllocator<3>> Links;
        bool OnRoad()const{return Paving>-1.e8;}
    };
    struct FRun{
        const FSource* Source=nullptr;
        TArray<int32> Path;
    };
    struct FGap {int32 A,B;};
    TArray<FJoint> Nodes;
    TArray<FRun> Runs;
    TMap<FIntPoint,TArray<int32,TInlineAllocator<8>>> Bins;
    NRCorridorGraph::FState& Graph;
    TFunctionRef<double(const FVector2D&)> Ground;
    TFunctionRef<bool(const FVector2D&,double&)> Water;
    FTrackGrade(NRCorridorGraph::FState& Data,TFunctionRef<double(const FVector2D&)> Z,
                TFunctionRef<bool(const FVector2D&,double&)> Wet):Graph(Data),Ground(Z),Water(Wet){}
    static FIntPoint Cell(FVector2D P){
        return {FMath::FloorToInt32(P.X/1040.),FMath::FloorToInt32(P.Y/1040.)};
    }
    template<class F>void Nearby(FVector2D P,F Fn)const{
        const auto Home=Cell(P);
        for(int32 X=-1;X<=1;++X)for(int32 Y=-1;Y<=1;++Y)
            if(const auto* List=Bins.Find(Home+FIntPoint(X,Y)))for(int32 K:*List)Fn(K);
    }
    int32 Station(FVector2D P,FVector2D Dir,const FSource& R,bool Tip){
        int32 Id=INDEX_NONE;
        double Best=Tip?FMath::Square(32.):.09;
        Nearby(P,[&](int32 K){
            const auto& N=Nodes[K];
            if(N.Tram!=R.Tram||FMath::Abs(N.Gauge-R.HalfGauge)>6.||(FMath::Abs(N.Layer-R.Grade)>1&&(!Tip||(P-N.P).SizeSquared()>9.))||
               FMath::Abs(N.Dir|Dir)<.64)return;
            const double D=(N.P-P).SizeSquared();
            if((N.Layer!=R.Grade||N.Metro!=R.Subway||N.Tunnel!=R.Tunnel)&&
               (!Tip||!N.Tip||D>144.||FMath::Abs(N.Dir|Dir)<.84))return;
            if(N.Tunnel&&R.Tunnel&&N.Layer!=R.Grade&&N.Layer<0&&R.Grade<0&&
               (!Tip||!N.Tip||D>9.||FMath::Abs(N.Dir|Dir)<.975))return;
            if(N.Tunnel&&R.Tunnel&&N.Depth>0.&&R.Depth>0.&&FMath::Abs(N.Depth-R.Depth)>390.&&
               FMath::Abs(N.Dir|Dir)<.94)return;
            if(D<Best){Id=K;Best=D;}
        });
        if(Id==INDEX_NONE){
            Id=Nodes.AddDefaulted();auto& N=Nodes[Id];
            N.P=P;N.Dir=Dir;N.Ground=Ground(P);N.Tram=R.Tram;N.Gauge=R.HalfGauge;
            N.Layer=R.Grade;
            Bins.FindOrAdd(Cell(P)).Add(Id);
        }
        auto& N=Nodes[Id];
        N.Tip|=Tip;N.Shared|=R.Shared;N.Crossing|=R.Crossing;
        N.Metro|=R.Subway;N.Tunnel|=R.Tunnel;N.Surface|=!R.Tunnel;N.Covered|=R.Covered;N.Seam|=R.Seam;N.Wire|=R.Wire;
        if(!N.Way&&!R.Way.IsEmpty())N.Way=GetTypeHash(R.Way);
        if(R.Tunnel)N.Depth=FMath::Max(N.Depth,R.Depth>0.?R.Depth:(R.Subway?1100.:810.)+FMath::Max(0,-R.Grade-1)*520.);
        N.Layer=FMath::Max(N.Layer,R.Grade);
        if(R.Grade>0){
            N.Elevated=true;
            N.Deck=FMath::Max(N.Deck,R.Height>0.?R.Height:380.+175.*R.Grade);
        }
        return Id;
    }
    void Join(int32 A,int32 B){
        if(A==B)return;
        Nodes[A].Links.AddUnique(B);Nodes[B].Links.AddUnique(A);
    }
    void Collect(){
        TArray<FIntPoint> Keys;Graph.TramTiles.GetKeys(Keys);
        Keys.Sort([](FIntPoint A,FIntPoint B){return A.Y==B.Y?A.X<B.X:A.Y<B.Y;});
        TSet<FString> Admitted;
        for(FIntPoint Tile:Keys)for(const auto& R:Graph.TramTiles.FindChecked(Tile).Tracks){
            if(R.Points.Num()<2)continue;
            // A legacy pair can share a way/segment id across two clip tiles.
            // The line end coordinates, not the page it was read from, own it.
            const auto First=R.Points[0],Last=R.Points.Last();
            const FString Key=R.Id+FString::Printf(TEXT("/%d,%d,%d,%d"),FMath::RoundToInt(First.X),FMath::RoundToInt(First.Y),FMath::RoundToInt(Last.X),FMath::RoundToInt(Last.Y));
            if(Admitted.Contains(Key))continue;
            if(Nodes.Num()>=490000)return;
            FRun Route;Route.Source=&R;
            for(int32 K=1;K<R.Points.Num();++K){
                const auto A=R.Points[K-1],B=R.Points[K];
                const double Length=(B-A).Size();if(Length<2.)continue;
                const auto D=(B-A)/Length;
                const int32 N=FMath::Clamp(FMath::CeilToInt(Length/(R.Shared?155.:272.)),1,165);
                for(int32 I=Route.Path.IsEmpty()?0:1;I<=N;++I){
                    const auto Id=Station(FMath::Lerp(A,B,double(I)/N),D,R,I==0||I==N);
                    if(!Route.Path.IsEmpty()){
                        if(Route.Path.Last()==Id)continue;
                        Join(Route.Path.Last(),Id);
                    }
                    Route.Path.Add(Id);
                }
            }
            if(Route.Path.Num()>1){
                Nodes[Route.Path[0]].Buffer|=R.EndA;Nodes[Route.Path.Last()].Buffer|=R.EndB;
                Admitted.Add(Key);Runs.Add(MoveTemp(Route));
            }
        }
    }
    // Reconnect only mutually nearest, facing ends. This also covers river
    // boundaries at which the provider clipped two rail fragments separately.
    TArray<FGap> Reconnect(){
        TArray<int32> Pick;Pick.Init(INDEX_NONE,Nodes.Num());
        for(int32 Id=0;Id<Nodes.Num();++Id){
            const auto& A=Nodes[Id];if(A.Links.Num()!=1||A.Buffer)continue;
            const auto Out=(A.P-Nodes[A.Links[0]].P).GetSafeNormal();
            double Best=1.e9;
            auto Endpoint=[&](int32 J){
                const auto& B=Nodes[J];
                if(J==Id||A.Links[0]==J||B.Links.Num()!=1||B.Buffer||A.Tram!=B.Tram||
                   FMath::Abs(A.Gauge-B.Gauge)>6.||FMath::Abs(A.Layer-B.Layer)>1)return;
                const auto Delta=B.P-A.P;
                const double Length=Delta.Size();
                const bool Same=A.Way&&A.Way==B.Way;
                const bool Seam=A.Seam&&B.Seam;
                if(Length<2.||Length>(Same?2820.:Seam?1770.:980.))return;
                if(!Same&&A.Metro!=B.Metro&&Length>55.)return;
                if(!Same&&A.Tunnel&&B.Tunnel&&A.Layer<0&&B.Layer<0&&A.Layer!=B.Layer)return;
                const auto In=(Nodes[B.Links[0]].P-B.P).GetSafeNormal();
                if((Out|In)<.936||(Delta|Out)<Length*.906||(Delta|In)<Length*.906||
                    FMath::Abs(FVector2D::CrossProduct(Delta,Out))>35.+Length*.079)return;
                double W=0.;
                if(!Same&&!Seam&&Length>315.&&!A.Tunnel&&!B.Tunnel&&!A.Elevated&&!B.Elevated&&!Water((A.P+B.P)*.5,W))return;
                const double Cost=Length+350.*(1.-(Out|In));
                if(Cost<Best){Pick[Id]=J;Best=Cost;}
            };
            auto Home=Cell(A.P);
            const int32 Ext=A.Way?3:A.Seam?2:1;
            for(int32 X=-Ext;X<=Ext;++X)for(int32 Y=-Ext;Y<=Ext;++Y)
                if(const auto* Bin=Bins.Find(Home+FIntPoint(X,Y)))for(int32 K:*Bin)Endpoint(K);
        }
        TArray<FGap> Result;
        for(int32 I=0;I<Pick.Num();++I){
            const int32 J=Pick[I];if(J<=I||Pick[J]!=I)continue;
            const FJoint L=Nodes[I],R=Nodes[J];
            int32 Prev=I;
            const int32 Parts=FMath::Max(1,FMath::CeilToInt((R.P-L.P).Size()/233.));
            for(int32 K=1;K<=Parts;++K){
                int32 Next=J;
                if(K<Parts){
                    Next=Nodes.AddDefaulted();auto& Joint=Nodes[Next];
                    Joint=2*K<Parts?L:R;Joint.Links.Reset();Joint.P=FMath::Lerp(L.P,R.P,double(K)/Parts);
                    Joint.Dir=(R.P-L.P).GetSafeNormal();Joint.Ground=Ground(Joint.P);Joint.Buffer=false;
                    Joint.Tunnel=L.Tunnel||R.Tunnel;Joint.Surface=!Joint.Tunnel;
                    Joint.Elevated=!Joint.Tunnel&&(L.Elevated||R.Elevated);Joint.Deck=FMath::Max(L.Deck,R.Deck);Joint.Depth=FMath::Max(L.Depth,R.Depth);
                    Bins.FindOrAdd(Cell(Joint.P)).Add(Next);
                }
                Join(Prev,Next);Result.Add({Prev,Next});Prev=Next;
            }
        }
        return Result;
    }
    #include "NRMetroProfile.inl"
    #include "NRMetroSeparation.inl"
    void Measure(){
        for(auto& N:Nodes){
            if(N.Tunnel&&!N.Surface){
                N.Wet=false;N.WetHeight=-1.e9;N.Elevated=false;N.Shared=false;
                N.Target=N.Ground-N.Depth;
                continue;
            }
            const FVector2D Side(-N.Dir.Y,N.Dir.X);
            for(double D:{0.,-N.Gauge-21.,N.Gauge+21.}){
                double Z=0.;
                if(Water(N.P+Side*D,Z)){N.Wet=true;N.Water=FMath::Max(N.Water,Z);}
            }
            bool Street=false,Surface=false;
            double Below=-1.e9,Top=-1.e9;
            Graph.Driving.Visit(N.P,[&](const NRDriveSpace::FStrip& S){
                if(!S.Inside(N.P,5.))return;
                const double Z=S.Z(S.T(N.P));
                const double Cos=FMath::Abs(N.Dir|S.Dir);
                if(N.Shared&&Cos>.74&&S.Has(NRDriveSpace::Embedded|NRDriveSpace::Paired|NRDriveSpace::Arterial)&&
                   (!N.Elevated||S.Has(NRDriveSpace::Bridge))){
                    Street=true;Top=FMath::Max(Top,Z);
                }else if(Cos<.84&&!S.Has(NRDriveSpace::Bridge)){
                    Below=FMath::Max(Below,Z);
                    if(!N.Elevated&&!N.Wet)Surface=true;
                }
            });
            double Z=0.,Gap=0.;
            if(N.Shared&&Street&&Top>-1.e8)N.Paving=Top;
            if((Surface||N.Crossing||N.Shared)&&!N.Elevated&&!N.Wet&&
                Graph.Paved.Sample(N.P,4.,Z,Gap))N.Paving=Z;
            if(N.Shared&&(N.Elevated||N.Wet)&&Street)
                for(const auto& Level:Graph.RaisedPaving)
                    if(Level.Value.Sample(N.P,2.,Z,Gap)&&FMath::Abs(Z-Top)<120.){N.Paving=Z;break;}
            if(N.Wet&&!N.OnRoad())N.WetHeight=N.Water+195.;
            else N.WetHeight=-1.e9;
            if(N.Elevated&&!N.OnRoad()&&Below>-1.e8)
                N.WetHeight=FMath::Max(N.WetHeight,Below+574.);
            // A short dry-bank bridge tag may extend a few metres inland.
            // Its assumed layer rise is not a surveyed absolute height.
            N.Target=N.OnRoad()?N.Paving+1.18:N.Ground+32.5;
        }
        TArray<bool> River;River.Init(false,Nodes.Num());
        TArray<bool> Tagged;Tagged.Init(false,Nodes.Num());
        for(int32 I=0;I<Nodes.Num();++I){
            const auto& A=Nodes[I];
            if(A.OnRoad()||(!A.Elevated&&!A.Wet)||Tagged[I])continue;
            TArray<int32> Group{I};Tagged[I]=true;
            bool IsWet=false;
            for(int32 Q=0;Q<Group.Num();++Q){
                const auto& N=Nodes[Group[Q]];
                IsWet|=N.Wet;
                for(int32 K:N.Links)if(!Tagged[K]&&!Nodes[K].OnRoad()&&(Nodes[K].Wet||Nodes[K].Elevated)){
                    Tagged[K]=true;Group.Add(K);
                }
            }
            if(IsWet)for(int32 K:Group)River[K]=true;
        }
        // Compute two bank anchors without sampling the bed of the river.
        // Memoized distance and bank level are propagated from dry stations.
        using FStep=std::pair<double,int>;
        std::priority_queue<FStep,std::vector<FStep>,std::greater<FStep>> Frontier;
        TArray<double> Cost,Anchor;Cost.Init(1.e12,Nodes.Num());Anchor.Init(0.,Nodes.Num());
        for(int32 I=0;I<Nodes.Num();++I){
            auto& N=Nodes[I];
            if(!River[I]){
                if(N.Elevated&&!N.OnRoad())N.Target=N.Ground+N.Deck+20.;
                Cost[I]=0.;Anchor[I]=N.Target;
                for(int32 K:N.Links)if(River[K]){Frontier.emplace(0.,I);break;}
            }
        }
        while(!Frontier.empty()){
            const auto [D,Id]=Frontier.top();Frontier.pop();if(D>Cost[Id])continue;
            for(int32 K:Nodes[Id].Links){
                const double Next=D+(Nodes[Id].P-Nodes[K].P).Size();
                if(Next>=Cost[K])continue;
                Cost[K]=Next;Anchor[K]=Anchor[Id];Frontier.emplace(Next,K);
            }
        }
        for(int32 I=0;I<Nodes.Num();++I)if(River[I]){
            auto& N=Nodes[I];
            N.Target=FMath::Max(N.WetHeight+22.,Cost[I]<1.e11?Anchor[I]:N.Target);
        }
        // Relax noisy survey heights along the line only. Do not let a cliff
        // between adjacent tracks, or a street on another layer, tilt the bed.
        TArray<double> Smoothed;Smoothed.SetNumUninitialized(Nodes.Num());
        for(int32 Pass=0;Pass<12;++Pass){
            for(int32 I=0;I<Nodes.Num();++I){
                const auto& N=Nodes[I];double Sum=0.,Mass=0.;
                for(int32 K:N.Links){
                    const double W=1./FMath::Max(70.,(N.P-Nodes[K].P).Size());
                    Sum+=Nodes[K].Target*W;Mass+=W;
                }
                Smoothed[I]=N.OnRoad()||Mass<=0.?N.Target:FMath::Lerp(N.Target,Sum/Mass,.57);
            }
            for(int32 I=0;I<Nodes.Num();++I)Nodes[I].Target=Smoothed[I];
        }
        NRTransportProfile::Network Profile;
        for(auto& N:Nodes){
            const bool Portal=N.Surface&&N.Tunnel;
            const double Floor=N.OnRoad()?N.Target:Portal&&!N.Elevated?FMath::Max(N.WetHeight,N.Ground+16.):N.WetHeight;
            N.Index=Profile.Add(N.Target,N.OnRoad()?8.:1.,Floor);
            if(N.OnRoad())Profile.Cap(N.Index,N.Target);
            else if(Portal&&!N.Elevated)Profile.Cap(N.Index,N.Ground+48.);
            else if(N.Tunnel&&!N.Surface){
                // Bound the crown below the shallower verge and the nearest
                // surface road. The two portal constraints still take priority.
                const FVector2D Right(-N.Dir.Y,N.Dir.X);
                double Cover=FMath::Min3(N.Ground,Ground(N.P+Right*211.),Ground(N.P-Right*211.));
                double Paved=0.,Gap=0.;
                if(Graph.Paved.Sample(N.P,60.,Paved,Gap,true))Cover=FMath::Min(Cover,Paved-15.);
                Profile.Cap(N.Index,Cover-(N.NearPlatform?775.:N.Metro?712.:692.));
            }
        }
        for(int32 I=0;I<Nodes.Num();++I){
            const auto& N=Nodes[I];
            for(int32 K:N.Links)if(K>I){
                const auto& M=Nodes[K];
                const double Grade=N.OnRoad()&&M.OnRoad()?.12:
                    N.NearPlatform&&M.NearPlatform?.0025:N.Tram?.062:N.Metro?.033:.036;
                Profile.LinkPair(N.Index,M.Index,(N.P-M.P).Size()*Grade);
            }
            Nearby(N.P,[&](int32 K){
                if(K<=I)return;
                const auto& M=Nodes[K];
                if(N.Metro!=M.Metro||N.Tunnel!=M.Tunnel||N.Tram!=M.Tram||N.OnRoad()||M.OnRoad()||FMath::Abs(N.Dir|M.Dir)<.966||
                   FMath::Abs(N.Gauge-M.Gauge)>8.||(!River[I]&&!River[K]&&M.Layer!=N.Layer))return;
                const auto D=N.P-M.P;
                const double L=FMath::Abs(N.Dir|D),W=FMath::Abs(FVector2D::CrossProduct(N.Dir,D));
                if(L>174.||W<223.||W>670.||FMath::Abs(N.Target-M.Target)>556.)return;
                Profile.LinkPair(N.Index,M.Index,5.+L*(N.Tram?.062:.036));
            });
        }
        Profile.Solve();
        SeparateBores(Profile);
        for(auto& N:Nodes){
            N.Target=N.OnRoad()?N.Paving+1.18:Profile.At(N.Index);
            N.Elevated=!N.OnRoad()&&(!N.Tunnel||N.Surface)&&(N.Elevated||N.Wet||N.Target-N.Ground>166.);
        }
    }
    FVector2D Normal(int32 Index,FVector2D Dir,FVector2D Supplied)const{
        const FVector2D N(-Dir.Y,Dir.X);
        if(FMath::Abs(Supplied|N)>.83&&Supplied.SizeSquared()<1.71)
            return (Supplied|N)<0.?-Supplied:Supplied;
        const auto& A=Nodes[Index];
        if(A.Links.Num()!=2)return N;
        const auto U=(A.P-Nodes[A.Links[0]].P).GetSafeNormal();
        const auto V=(Nodes[A.Links[1]].P-A.P).GetSafeNormal();
        if((U|V)<.48)return N;
        const auto M=(U+V)/(1.+(U|V));
        const FVector2D R(-M.Y,M.X);
        return (R|N)<0.?-R:R;
    }
    FStation Section(int32 Id,FVector2D Dir,FVector2D Supplied=FVector2D::ZeroVector)const{
        const auto& N=Nodes[Id];
        return {FVector(N.P,N.Target),Normal(Id,Dir,Supplied),N.OnRoad(),N.Elevated,false,N.Tunnel&&!N.Surface,N.Metro,N.Covered};
    }
    #include "NRRailArchitecture.inl"
    #include "NRRailServices.inl"
    void Ribbon(FStation& A,FStation& B,double Gauge,bool Shared,NRRoadRuntime::FBatch& Batch){
        using NRRoadRuntime::Panel;
        const auto Up=FVector::UpVector;
        const FVector2D P(A.Head),Q(B.Head);
        const auto D=(Q-P).GetSafeNormal();
        if(D.IsNearlyZero())return;
        if(Shared&&Graph.CoversRail(P,Q,D)){A.Embedded=true;return;}
        const bool Bore=A.Tunnel||B.Tunnel||A.Covered||B.Covered;
        if(Bore)Tunnel(A,B,Batch);
        const bool Bridge=(A.Bridge||B.Bridge)&&!Bore;
        const bool Street=A.Flush&&B.Flush;
        const double Half=Gauge+58.;
        const double DropA=A.Flush?2.2:17.2,DropB=B.Flush?2.2:17.2;
        auto Offset=[](const FStation& S,double X,double H){
            return S.Head+FVector(S.Right*X,H);
        };
        const auto IA=Offset(A,-Half,-DropA),IB=Offset(B,-Half,-DropB);
        const auto OA=Offset(A,Half,-DropA),OB=Offset(B,Half,-DropB);
        if(!Street){
            const FLinearColor Stone(.192f,.167f,.144f),Slab(.286f,.292f,.287f),Wall(.254f,.248f,.224f);
            Panel(Batch.Concrete,IA,IB,OB,OA,Bridge?Slab:Stone);
            if(Bridge){
                const auto H=Up*69.;
                Panel(Batch.Trim,IA-H,IB-H,OB-H,OA-H,Wall,true);
                Panel(Batch.Trim,IB,IA,IA-H,IB-H,Slab);
                Panel(Batch.Trim,OA,OB,OB-H,OA-H,Slab);
                if(A.Bridge!=B.Bridge){
                    const auto L=A.Bridge?IB:IA,R=A.Bridge?OB:OA;
                    const double Toe=FMath::Min(L.Z-72.,Ground(FVector2D((L+R)*.5))-67.);
                    Panel(Batch.Trim,L,R,FVector(R.X,R.Y,Toe),FVector(L.X,L.Y,Toe),Wall,A.Bridge);
                }
            }else{
                const double W=Half+41.;
                const auto LA=Offset(A,-W,A.Flush?-4.:-42.),LB=Offset(B,-W,B.Flush?-4.:-42.);
                const auto RA=Offset(A,W,A.Flush?-4.:-42.),RB=Offset(B,W,B.Flush?-4.:-42.);
                Panel(Batch.Trim,LA,LB,IB,IA,Stone);
                Panel(Batch.Trim,OA,OB,RB,RA,Stone);
                if(!Bore)Graph.RegisterSurfaceZone(P,Q,W+32.,A.Head.Z-(A.Flush?1.:25.),B.Head.Z-(B.Flush?1.:25.),false);
            }
        }
        for(double Side:{-1.,1.}){
            const double X=Side*Gauge;
            const auto LA=Offset(A,X-3.53,0.),LB=Offset(B,X-3.53,0.);
            const auto RA=Offset(A,X+3.53,0.),RB=Offset(B,X+3.53,0.);
            const FLinearColor Metal(.49f,.507f,.518f),Web(.134f,.119f,.11f);
            Panel(Batch.Trim,LA,LB,RB,RA,Metal);
            const double BaseA=A.Flush?-1.8:-11.9,BaseB=B.Flush?-1.8:-11.9;
            Panel(Batch.Trim,Offset(A,X-1.44,BaseA),Offset(B,X-1.44,BaseB),LB,LA,Web);
            Panel(Batch.Trim,RA,RB,Offset(B,X+1.44,BaseB),Offset(A,X+1.44,BaseA),Web);
        }
        if(!Bore)Graph.RegisterRailCover(P,Q,60.);
    }
    TSet<FIntPoint> Supports;
    void Pier(const FStation& A,const FStation& B,double Width,NRRoadRuntime::FBatch& Batch){
        if(!A.Bridge||!B.Bridge||A.Tunnel||B.Tunnel)return;
        const auto Mid=(A.Head+B.Head)*.5;
        const auto At=FVector2D(Mid);
        const double Foot=Ground(At)-65.;
        const double Height=Mid.Z-145.-Foot;
        if(Height<85.||Height>7100.||Graph.Driving.Occupied(At,Foot+74.,160.,Height+100.))return;
        auto CellId=[](FVector2D V){return FIntPoint(FMath::FloorToInt32(V.X/2250.),FMath::FloorToInt32(V.Y/2250.));};
        const auto Key=CellId(At);
        if(Supports.Contains(Key))return;
        const auto F=(B.Head-A.Head).GetSafeNormal2D(),W=FVector(-F.Y,F.X,0.);
        const auto Base=FVector(At,Foot);
        const FLinearColor C(.363f,.35f,.326f);
        NRRoadRuntime::Beam(Batch.Barrier,Base-F*55.,Base+F*55.,W*73.,Height+15.,C,true);
        const auto Top=Base+FVector(0.,0.,Height);
        NRRoadRuntime::Beam(Batch.Trim,Top-F*64.,Top+F*64.,W*(Width+52.),62.,C,true);
        Supports.Add(Key);
    }
    template<typename Flush> void Build(NRRoadRuntime::FBatch& Batch,Flush FlushBatch){
        Collect();
        if(Runs.IsEmpty())return;
        const auto Gaps=Reconnect();
        ResolveMetroLimits();
        Measure();
        IndexService();
        Stations(Batch,FlushBatch);
        Routes();
        for(int32 I=0;I<Nodes.Num();++I)if(Nodes[I].Links.Num()==1){
            Buffer(I,Batch);if(Batch.Count()>74000)FlushBatch();
        }
        for(const auto& Run:Runs){
            const auto& S=*Run.Source;
            const bool Extra=Graph.TrackPlans.Contains(S.Id);
            NRTransportRail::FTrackPlan Secondary;
            auto& Plan=Extra?Secondary:Graph.TrackPlans.FindOrAdd(S.Id);
            Plan.HalfGauge=S.HalfGauge;Plan.Wire=S.Wire;Plan.Tram=S.Tram;Plan.WireHeight=S.WireHeight;
            Plan.Stations.Reserve(Run.Path.Num());
            for(int32 K=0;K<Run.Path.Num();++K){
                const int32 Id=Run.Path[K];
                const auto F=(Nodes[Run.Path[FMath::Min(K+1,Run.Path.Num()-1)]].P-Nodes[Run.Path[FMath::Max(0,K-1)]].P).GetSafeNormal();
                Plan.Stations.Add(Section(Id,F,K==0?S.RightA:K==Run.Path.Num()-1?S.RightB:FVector2D::ZeroVector));
                if(K==0)continue;
                auto& A=Plan.Stations[K-1];auto& B=Plan.Stations[K];
                Ribbon(A,B,S.HalfGauge,S.Shared,Batch);
                if(!A.Embedded)Pier(A,B,S.HalfGauge,Batch);
                if(Extra)GapHardware(A,B,S.HalfGauge,S.Wire,S.WireHeight,Batch);
                if(Batch.Count()>74500)FlushBatch();
            }
        }
        for(const auto& Gap:Gaps){
            const auto F=(Nodes[Gap.B].P-Nodes[Gap.A].P).GetSafeNormal();
            auto A=Section(Gap.A,F),B=Section(Gap.B,F);
            double Z=0.;
            if(!A.Tunnel&&!B.Tunnel&&Water(FVector2D((A.Head+B.Head)*.5),Z))A.Bridge=B.Bridge=true;
            const auto& L=Nodes[Gap.A];const auto& R=Nodes[Gap.B];
            Ribbon(A,B,L.Gauge,L.Shared&&R.Shared,Batch);
            if(!A.Embedded)Pier(A,B,L.Gauge,Batch);
            GapHardware(A,B,L.Gauge,L.Wire&&R.Wire,L.Tram?525.:570.,Batch);
            if(Batch.Count()>74500)FlushBatch();
        }
    }
};
