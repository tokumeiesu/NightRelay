// Work with individual approach axes. A circle centred on a raw OSM node
// misses the far side of a broad, offset boulevard and much of a Y-junction.
{
    auto& Crossings=CorridorGraph.Intersections;
    TArray<int32> Parent;Parent.Reserve(Crossings.Num());
    TArray<int32> Visited;Visited.Init(INDEX_NONE,AdjSegs.Num());
    TArray<double> Datum,Mass;Datum.Init(0.,Crossings.Num());Mass.Init(0.,Crossings.Num());
    auto Root=[&](int32 Id){
        while(Id!=Parent[Id]){Parent[Id]=Parent[Parent[Id]];Id=Parent[Id];}
        return Id;
    };
    for(int32 Id=0;Id<Crossings.Num();++Id){
        Parent.Add(Id);
        const auto& J=Crossings[Id];
        const auto Base=AdjBin(J.Point);
        double Radius=0.;
        for(const auto& A:J.Arms)Radius=FMath::Max(Radius,A.PavedRun+FMath::Abs(A.Offset)+600.);
        const int32 Extent=FMath::Clamp(FMath::CeilToInt(Radius/2800.),1,3);
        for(int32 DY=-Extent;DY<=Extent;++DY)for(int32 DX=-Extent;DX<=Extent;++DX){
            const auto* List=AdjBins.Find(Base+FIntPoint(DX,DY));if(!List)continue;
            for(int32 Key:*List){
                if(Visited[Key]==Id)continue;
                Visited[Key]=Id;
                const auto& Seg=AdjSegs[Key];
                if(!Seg.bIsCorridor||!Chains.IsValidIndex(Seg.ChainIdx))continue;
                auto& C=Chains[Seg.ChainIdx];
                if(C.DeckLayer||C.bFoot||C.bNonMotor||C.bMotorway)continue;
                auto& P=C.Stations[Seg.StationIdx];
                auto& Q=C.Stations[Seg.StationIdx+1];
                const auto Centre=(P.Pos+Q.Pos)*.5-J.Point;
                if(Centre.SizeSquared()>FMath::Square(Radius)||FMath::Abs((P.Z+Q.Z)*.5-J.Z)>640.)continue;
                if(P.bOverWater||Q.bOverWater)continue;
                const NRDriveSpace::FArm* Best=nullptr;double Score=1.e9;
                for(const auto& A:J.Arms){
                    const double Facing=FMath::Abs(Seg.Dir|A.Dir);
                    if(Facing<.79)continue;
                    const double D=Centre|A.Dir;
                    const double Miss=FMath::Abs((Centre|A.Right())-A.Offset);
                    if(D< -Seg.Length*.55-10.||D>A.PavedRun+Seg.Length*.52+90.||
                       Miss>FMath::Max(106.,FMath::Min(Seg.HalfW,A.Half)*.58)+FMath::Abs(D)*.101)continue;
                    const double Cost=Miss+(1.-Facing)*1210.+FMath::Max(0.,-D)*1.5+FMath::Abs(A.Half-Seg.HalfW)*.21;
                    if(Cost<Score){Best=&A;Score=Cost;}
                }
                if(!Best)continue;
                const double Along=Centre|Best->Dir;
                auto Tie=[&](FSection& S){
                    if(S.FlatGroup!=INDEX_NONE&&S.FlatGroup!=Id){
                        const int32 A=Root(Id),B=Root(S.FlatGroup);
                        if(A!=B)Parent[FMath::Max(A,B)]=FMath::Min(A,B);
                    }
                    S.FlatGroup=Id;
                    const double D=FMath::Abs((S.Pos-J.Point)|Best->Dir);
                    S.MarkDistance=FMath::Min(S.MarkDistance,D-Best->Opening);
                    S.bBridgeRail=false;
                };
                if(Along<=Best->PavedRun+Seg.Length*.5){Tie(P);Tie(Q);}
            }
        }
    }
    for(int32 Id=0;Id<Crossings.Num();++Id){
        const int32 R=Root(Id);
        double W=0.;
        for(const auto& A:Crossings[Id].Arms)W=FMath::Max(W,A.Half);
        Datum[R]+=Crossings[Id].Z*W;Mass[R]+=W;
    }
    for(auto& C:Chains){
        if(C.DeckLayer||C.bNonMotor)continue;
        for(auto& S:C.Stations)if(S.FlatGroup!=INDEX_NONE){
            S.FlatGroup=Root(S.FlatGroup);
            S.Z=Datum[S.FlatGroup]/FMath::Max(1.,Mass[S.FlatGroup]);
        }
    }
    ProtectUnderpasses(Chains);
    SolveProfiles(Chains,SeamCount,true,CorridorGraph.Bores);
    // Propagate signed chainage through row cuts. No longitudinal stretching
    // of the paint: the final 23 m are solid, the previous metres stay dashed.
    TArray<double> SeamDistance;SeamDistance.Init(1.e9,SeamCount);
    TArray<double> Solved;Solved.Init(-1.e9,Crossings.Num());
    for(int32 Pass=0;Pass<3;++Pass)for(auto& C:Chains){
        if(C.DeckLayer||C.bNonMotor)continue;
        for(int32 Direction:{-1,1}){
            const FSection* Prev=nullptr;
            for(int32 I=Direction>0?C.ActiveStart:C.ActiveEnd;I>=C.ActiveStart&&I<=C.ActiveEnd;I+=Direction){
                auto& S=C.Stations[I];
                if(Prev&&Prev->MarkDistance<4200.)
                    S.MarkDistance=FMath::Min(S.MarkDistance,Prev->MarkDistance+(S.Pos-Prev->Pos).Size());
                if(SeamDistance.IsValidIndex(S.Seam)){
                    double& D=SeamDistance[S.Seam];
                    D=S.MarkDistance=FMath::Min(D,S.MarkDistance);
                }
                if(S.FlatGroup!=INDEX_NONE)Solved[S.FlatGroup]=S.Z;
                if(S.MarkDistance<4200.)S.bAtJunction=S.MarkDistance<70.;
                Prev=&S;
            }
        }
    }
    for(int32 Id=0;Id<Crossings.Num();++Id){
        auto& J=Crossings[Id];
        const double Z=Solved[Root(Id)];
        if(Z< -1.e8)continue;
        J.Z=Z;for(auto& A:J.Arms)A.Z=Z;
    }
    for(auto& Hub:CorridorGraph.JunctionHubs){
        const auto Cell=NRDriveSpace::FNetwork::Cell(Hub.Center);
        double Best=FMath::Square(1220.);
        for(int32 DX=-1;DX<=1;++DX)for(int32 DY=-1;DY<=1;++DY)
            if(const auto* Local=CorridorGraph.IntersectionCells.Find(Cell+FIntPoint(DX,DY)))
                for(int32 I:*Local){
                    const auto& J=Crossings[I];
                    const double Dist=(Hub.Center-J.Point).SizeSquared();
                    if(Dist<Best){Hub.Z=J.Z;Best=Dist;}
                }
    }
}
