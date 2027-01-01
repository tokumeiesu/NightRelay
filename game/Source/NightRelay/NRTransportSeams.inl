// Runs on the complete resident window. A cut made by a provider or by
// streaming is not a physical end. Make one shared node before sampling and
// solving the grades, rather than drawing a floating patch across two roads.
static void JoinSurfaceEnds(TArray<FRawEdge>& Edges,TArray<FNode>& Nodes,
    TFunctionRef<double(const FVector2D&)> Ground,TFunctionRef<bool(const FVector2D&,double&)> Water,
    const NRBore::Routes& Tubes){
    auto Cell=[](FVector2D P){return FIntPoint(FMath::FloorToInt(P.X/1400.),FMath::FloorToInt(P.Y/1400.));};
    auto Free=[](const FRawEdge& E){return !E.bSeparateDeck&&!E.Span.Deck&&!E.Span.Tube&&!E.Span.GroundPortal&&
        !E.bOverWater&&!E.Span.NonMotor&&E.Span.Grade==0&&E.Span.Length>45.;};
    TMap<FIntPoint,TArray<int32>> Bins;
    const int32 Initial=Edges.Num();
    for(int32 I=0;I<Initial;++I){
        const auto& E=Edges[I];if(!Free(E))continue;
        const int32 N=FMath::Clamp(FMath::CeilToInt(E.Span.Length/1150.),1,440);
        FIntPoint Last(MAX_int32,MAX_int32);
        for(int32 J=0;J<=N;++J){
            const auto K=Cell(FMath::Lerp(E.Span.A,E.Span.B,double(J)/N));
            if(K!=Last){Bins.FindOrAdd(K).Add(I);Last=K;}
        }
    }
    struct FProposal {int32 Tip,Target,Other;FVector2D Position;double Cost;};
    TArray<FProposal> Picks;
    for(int32 I=0;I<Nodes.Num();++I){
        const auto& N=Nodes[I];if(N.Edges.Num()!=1)continue;
        const int32 Source=N.Edges[0];const auto& E=Edges[Source];if(!Free(E))continue;
        const FVector2D P=N.Pos,Out=E.NodeB==I?E.Dir:-E.Dir;
        if(Tubes.nearEnd({P.X,P.Y},205.))continue;
        const auto Home=Cell(P);
        FProposal Pick{I,INDEX_NONE,INDEX_NONE,P,1.e9};
        double Next=1.e9;
        TSet<int32> Seen;
        for(int32 U=-1;U<=1;++U)for(int32 V=-1;V<=1;++V){
            const auto* List=Bins.Find(Home+FIntPoint(U,V));if(!List)continue;
            for(int32 J:*List){
                if(J==Source||Seen.Contains(J))continue;
                Seen.Add(J);
                const auto& B=Edges[J];
                if(B.NodeA==E.NodeA||B.NodeB==E.NodeA||B.NodeA==E.NodeB||B.NodeB==E.NodeB)continue;
                const auto A=Nodes[B.NodeA].Pos,D=Nodes[B.NodeB].Pos-A;
                const double T=FMath::Clamp(((P-A)|D)/FMath::Max(1.,D.SizeSquared()),0.,1.);
                const double Axis=FMath::Abs(B.Dir|Out);
                const bool Parallel=Axis>.73;
                if(E.Span.Motorway!=B.Span.Motorway&&(!Parallel||!E.Category.EndsWith(TEXT("_link"))))continue;
                const bool Named=!E.RoadName.IsEmpty()&&E.RoadName==B.RoadName;
                int32 To=INDEX_NONE;
                if(T*B.Span.Length<85.)To=B.NodeA;
                if((1.-T)*B.Span.Length<85.)To=B.NodeB;
                FVector2D Q=To==INDEX_NONE?A+D*T:Nodes[To].Pos;
                const FVector2D Delta=Q-P;const double Len=Delta.Size();
                const double Max=Parallel?(Named?1120.:620.):FMath::Min(700.,B.Span.Width*50.+145.);
                if(Len<1.||Len>Max||Tubes.nearEnd({Q.X,Q.Y},205.))continue;
                const double Along=Delta|Out,Side=FMath::Abs(FVector2D::CrossProduct(Out,Delta));
                if(Along< -16.||Side>FMath::Min(195.,55.+Len*.29))continue;
                if(Parallel){
                    if(To==INDEX_NONE||!ClassCompatible(E,B)||FVector2D::DotProduct(To==B.NodeA?B.Dir:-B.Dir,Out)<.77)continue;
                    if(!Named&&!E.RoadName.IsEmpty()&&!B.RoadName.IsEmpty()&&Len>140.)continue;
                    if(Len>240.&&E.Span.OneWay!=B.Span.OneWay)continue;
                    if(Along<Len*.72&&Len>72.)continue;
                }else{
                    // A side road ending in a verge may meet the middle of a
                    // continuous main-road span. Intersect its actual tangent.
                    if(To==INDEX_NONE){
                        const double Cross=FVector2D::CrossProduct(Out,D);
                        if(FMath::Abs(Cross)<1.)continue;
                        const double F=FVector2D::CrossProduct(A-P,Out)/Cross;
                        if(F<.015||F>.985)continue;
                        Q=A+D*F;if((Q-P).Size()>Max||((Q-P)|Out)<-2.)continue;
                    }
                    if(E.Span.Fast||B.Span.Motorway||(Len>300.&&E.Span.Width<2.65))continue;
                }
                double WZ=0.;
                if(Water(FMath::Lerp(P,Q,.5),WZ)||FMath::Abs(Ground(P)-Ground(Q))>130.+Len*.32)continue;
                const double Cost=(Q-P).Size()+Side*.65+(Parallel?0.:95.)-(Named?34.:0.);
                if(Pick.Target!=INDEX_NONE&&(Q-Pick.Position).Size()<42.)continue;
                if(Cost<Pick.Cost){Next=Pick.Cost;Pick={I,J,To,Q,Cost};}else Next=FMath::Min(Next,Cost);
            }
        }
        if(Pick.Target!=INDEX_NONE&&Next-Pick.Cost>29.)Picks.Add(Pick);
    }
    Picks.Sort([](const FProposal& A,const FProposal& B){return A.Cost==B.Cost?A.Tip<B.Tip:A.Cost<B.Cost;});
    auto Update=[&](FRawEdge& E){
        E.Span.A=Nodes[E.NodeA].Pos;E.Span.B=Nodes[E.NodeB].Pos;
        E.Span.Length=(E.Span.B-E.Span.A).Size();E.Dir=(E.Span.B-E.Span.A).GetSafeNormal();
    };
    TSet<int32> Locked;
    for(const auto& Pick:Picks){
        if(Locked.Contains(Pick.Tip)||Nodes[Pick.Tip].Edges.Num()!=1)continue;
        const int32 Id=Nodes[Pick.Tip].Edges[0];int32 To=Pick.Other;
        if(To!=INDEX_NONE&&Locked.Contains(To))continue;
        const auto P=Nodes[Pick.Tip].Pos;
        if(To==INDEX_NONE){
            // The target may have been split by an earlier branch. Search only
            // its children and insert a station on both sides of the junction.
            int32 Target=Pick.Target;
            const auto* Owner=Edges[Target].RowPtr;
            auto Contains=[&](int32 K){
                const auto& T=Edges[K];const double D=(Pick.Position-T.Span.A)|T.Dir;
                return D>24.&&D<T.Span.Length-24.&&(T.Span.A+T.Dir*D-Pick.Position).Size()<4.;
            };
            if(!Contains(Target)){
                Target=INDEX_NONE;
                for(int32 K=Initial;K<Edges.Num();++K)if(Edges[K].RowPtr==Owner&&Contains(K)){Target=K;break;}
                if(Target==INDEX_NONE)continue;
            }
            To=Nodes.AddDefaulted();Nodes[To].Pos=Pick.Position;
            FRawEdge Tail=Edges[Target];const int32 End=Tail.NodeB;
            Tail.NodeA=To;Edges[Target].NodeB=To;
            Update(Tail);Update(Edges[Target]);
            const int32 NewId=Edges.Add(MoveTemp(Tail));Nodes[End].Edges.Remove(Target);Nodes[End].Edges.Add(NewId);
            Nodes[To].Edges.Add(Target);Nodes[To].Edges.Add(NewId);
        }
        auto& Src=Edges[Id];
        const int32 Far=Src.NodeA==Pick.Tip?Src.NodeB:Src.NodeA;
        if((Nodes[Far].Pos-Nodes[To].Pos).Size()<30.)continue;
        if((P-Nodes[To].Pos).Size()>110.){
            FRawEdge Extension=Src;
            if(Src.NodeA==Pick.Tip){Extension.NodeA=To;Extension.NodeB=Pick.Tip;}
            else{Extension.NodeA=Pick.Tip;Extension.NodeB=To;}
            Update(Extension);
            const int32 K=Edges.Add(MoveTemp(Extension));Nodes[Pick.Tip].Edges.Add(K);Nodes[To].Edges.Add(K);
        }else{
            if(Src.NodeA==Pick.Tip)Src.NodeA=To;else Src.NodeB=To;
            Nodes[Pick.Tip].Edges.Reset();Nodes[To].Edges.Add(Id);Update(Src);
        }
        Locked.Add(Pick.Tip);Locked.Add(To);
    }
}

// A provider can leave both ways unsplit, or split exactly one of them on
// a tile edge. Construct the actual same-level node before tracing chains.
static void NodeSurfaceCrossings(TArray<FRawEdge>& Edges,TArray<FNode>& Nodes,
    TFunctionRef<bool(const FVector2D&,double&)> Water,const NRBore::Routes& Tubes){
    struct FCut { double Along; int32 Node; };
    const int32 Total=Edges.Num();
    TMap<int32,TArray<FCut,TInlineAllocator<3>>> Cuts;
    TMap<FIntPoint,TArray<int32,TInlineAllocator<6>>> Bins;
    TMap<FIntPoint,TArray<int32,TInlineAllocator<3>>> JointBins;
    TArray<int32> Seen;Seen.Init(INDEX_NONE,Total);
    const auto Key=[](FVector2D P,double Size){
        return FIntPoint(FMath::FloorToInt32(P.X/Size),FMath::FloorToInt32(P.Y/Size));
    };
    auto SplitAt=[&](int32 Id,double U,int32 Node){
        const auto& E=Edges[Id];
        if(E.NodeA!=Node&&E.NodeB!=Node&&U>24.&&U<E.Span.Length-24.)
            Cuts.FindOrAdd(Id).Add({U,Node});
    };
    auto AtTip=[](const FRawEdge& E,double T){
        return T<29.?E.NodeA:T>E.Span.Length-29.?E.NodeB:INDEX_NONE;
    };
    for(int32 I=0;I<Total;++I){
        const auto& A=Edges[I];
        if(A.bSeparateDeck||A.bSharedDeck||A.bOverWater||A.Span.Deck||A.Span.Tube||
           A.Span.Grade!=0||A.Span.Motorway||A.Span.Length<55.)continue;
        const int32 Steps=FMath::Clamp(FMath::CeilToInt(A.Span.Length/1420.),1,550);
        for(int32 K=0;K<Steps;++K){
            const auto P=FMath::Lerp(A.Span.A,A.Span.B,double(K)/Steps);
            const auto Q=FMath::Lerp(A.Span.A,A.Span.B,double(K+1)/Steps);
            const auto L=Key({FMath::Min(P.X,Q.X)-4.,FMath::Min(P.Y,Q.Y)-4.},1800.);
            const auto H=Key({FMath::Max(P.X,Q.X)+4.,FMath::Max(P.Y,Q.Y)+4.},1800.);
            for(int32 Y=L.Y;Y<=H.Y;++Y)for(int32 X=L.X;X<=H.X;++X){
                auto& Bin=Bins.FindOrAdd(FIntPoint(X,Y));
                for(int32 J:Bin){
                    if(J==I||Seen[J]==I)continue;
                    Seen[J]=I;
                    const auto& B=Edges[J];
                    if(A.NodeA==B.NodeA||A.NodeA==B.NodeB||A.NodeB==B.NodeA||A.NodeB==B.NodeB)continue;
                    const double Det=FVector2D::CrossProduct(A.Dir,B.Dir);
                    if(FMath::Abs(Det)<.235)continue;
                    const auto Delta=B.Span.A-A.Span.A;
                    const double U=FVector2D::CrossProduct(Delta,B.Dir)/Det;
                    const double V=FVector2D::CrossProduct(Delta,A.Dir)/Det;
                    if(U< -2.||V< -2.||U>A.Span.Length+2.||V>B.Span.Length+2.)continue;
                    const auto Cross=A.Span.A+A.Dir*U;
                    double Level=0.;
                    if(Water(Cross,Level)||Tubes.nearEnd({Cross.X,Cross.Y},235.))continue;
                    const int32 AtA=AtTip(A,U),AtB=AtTip(B,V);
                    if(AtA!=INDEX_NONE&&AtB!=INDEX_NONE)continue;
                    int32 Joint=AtA!=INDEX_NONE?AtA:AtB;
                    const auto K0=Key(Cross,60.);
                    if(Joint==INDEX_NONE)for(int32 DY=-1;DY<=1;++DY)for(int32 DX=-1;DX<=1;++DX)
                        if(const auto* Nearby=JointBins.Find(K0+FIntPoint(DX,DY)))
                            for(int32 Id:*Nearby)if((Nodes[Id].Pos-Cross).SizeSquared()<29.*29.)Joint=Id;
                    if(Joint==INDEX_NONE){Joint=Nodes.AddDefaulted();Nodes[Joint].Pos=Cross;}
                    JointBins.FindOrAdd(K0).AddUnique(Joint);
                    SplitAt(I,U,Joint);SplitAt(J,V,Joint);
                }
                if(Bin.IsEmpty()||Bin.Last()!=I)Bin.Add(I);
            }
        }
    }
    TArray<int32> Keys;Cuts.GetKeys(Keys);Keys.Sort();
    for(int32 Id:Keys){
        auto& List=Cuts.FindChecked(Id);
        List.Sort([](const FCut& A,const FCut& B){return A.Along<B.Along;});
        const auto Original=Edges[Id];int32 Prev=Original.NodeA;
        Nodes[Original.NodeA].Edges.Remove(Id);Nodes[Original.NodeB].Edges.Remove(Id);
        bool First=true;
        auto Append=[&](int32 To){
            if(To==Prev||(Nodes[To].Pos-Nodes[Prev].Pos).SizeSquared()<1.)return;
            auto Run=Original;Run.NodeA=Prev;Run.NodeB=To;
            Run.Span.A=Nodes[Prev].Pos;Run.Span.B=Nodes[To].Pos;
            Run.Span.Length=(Run.Span.B-Run.Span.A).Size();
            Run.Dir=(Run.Span.B-Run.Span.A)/Run.Span.Length;
            int32 Next=Id;
            if(First)Edges[Id]=MoveTemp(Run);else Next=Edges.Add(MoveTemp(Run));
            Nodes[Prev].Edges.Add(Next);Nodes[To].Edges.Add(Next);Prev=To;First=false;
        };
        for(const auto& Cut:List)Append(Cut.Node);
        Append(Original.NodeB);
    }
}
