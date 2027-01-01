// These are final (post weld, shelf fit, pair fusion, and grade solve) centre
// lines. A divided highway contributes its two OUTER edges only. Do not put its
// original, unfused source rows back into this index.
{
    auto& Drives=CorridorGraph.Driving;
    Drives.Clear();
    CorridorGraph.Sidewalks.Reset();
    CorridorGraph.SidewalkBins.Reset();
    for(int32 CI=0;CI<Chains.Num();++CI){
        const auto& C=Chains[CI];
        if(!C.bPromoted||C.bNonMotor||C.bFoot||C.bSidewalk||C.ActiveStart<0)continue;
        const bool Urban=C.bAvenue||C.Category==TEXT("residential")||C.Category==TEXT("living_street");
        const uint16 Common=(C.bMotorway?NRDriveSpace::Motorway:0)|
            (C.bOneWay&&!C.Divided()?NRDriveSpace::OneWay:0)|
            (C.bAvenue||C.bTrunk?NRDriveSpace::Arterial:0)|
            (Urban?NRDriveSpace::BuiltUp:0)|(C.Divided()||C.bHasParallelOppTwin?NRDriveSpace::Paired:0)|
            (C.bFast?NRDriveSpace::Express:0)|
            (C.Category.EndsWith(TEXT("_link"))?NRDriveSpace::Link:0)|
            (C.Category==TEXT("service")||C.Category==TEXT("living_street")?NRDriveSpace::Minor:0);
        for(int32 J=C.ActiveStart+1;J<=C.ActiveEnd;++J){
            const auto& P=C.Stations[J-1];
            const auto& S=C.Stations[J];
            const uint16 Flags=Common|
                (S.bMappedBridge||P.bMappedBridge||S.bOverWater||P.bOverWater?NRDriveSpace::Bridge:0)|
                (S.bAtJunction||P.bAtJunction?NRDriveSpace::Junction:0)|
                (S.bTram||P.bTram?NRDriveSpace::Embedded:0);
            Drives.Add(P.Pos,S.Pos,P.HalfW,S.HalfW,P.Z,S.Z,CI,nullptr,Flags,S.SegLanes,C.Divided()?S.MedianCm():0.);
        }
    }
    TSet<const FJsonValue*> LayoutRows;
    for(int32 Id:CandidateRows)LayoutRows.Add(Edges[Id].RowPtr);
    for(const auto& Pair:Aliases)if(CandidateRows.Contains(Pair.Value))LayoutRows.Add(Pair.Key);
    NRRoadRuntime::FBatch ScratchWalk;
    for(const int32 Sec:SortedSections)for(const auto& Row:ObjectTiles.FindChecked(Sec).Roads){
        if(!Row.IsValid()||LayoutRows.Contains(Row.Get()))continue;
        NRRoadRuntime::FSpan R;
        if(!R.Read(Row)||R.NonMotor||R.Foot||R.Tube||R.Steps||R.Sidewalk)continue;
        R.BindProfile(Viaducts);
        NRRoadRuntime::FDeck Deck{R,ScratchWalk,SampleGround,&Viaducts};
        const int32 N=FMath::Clamp(FMath::CeilToInt(R.Length/655.),1,96);
        double Z0=Deck.Slice(0.).At(.5).Z;
        for(int32 J=1;J<=N;++J){
            const double T=double(J)/N;
            const double Z1=Deck.Slice(T).At(.5).Z;
            Drives.Add(FMath::Lerp(R.A,R.B,double(J-1)/N),FMath::Lerp(R.A,R.B,T),
                       R.Width*50.,R.Width*50.,Z0,Z1,INDEX_NONE,R.SourceKey,R.TrafficFlags(),R.DeckLanes);
            Z0=Z1;
        }
    }

    Drives.PlanMedians();
    for(int32 CI=0;CI<Chains.Num();++CI){
        auto& C=Chains[CI];
        if(!C.bPromoted||C.bNonMotor||C.bFoot||C.bSidewalk||C.ActiveStart<0)continue;
        const bool Residential=C.Category==TEXT("residential")||C.Category==TEXT("living_street");
        for(int32 J=C.ActiveStart+1;J<=C.ActiveEnd;++J){
            auto& P=C.Stations[J-1];
            auto& S=C.Stations[J];
            for(int32 Side=0;Side<2;++Side){
                const double Direction=Side?1.:-1.;
                const auto A=P.Edge(Side),B=S.Edge(Side);
                const double Length=(B-A).Size();
                const bool Span=S.bMappedBridge||S.bOverWater||P.bMappedBridge||P.bOverWater;
                const double Aim=NRRoadCorridor::FootwayWidth((S.HalfW+P.HalfW)*.01,C.bMotorway,
                    C.bTrunk,C.bAvenue,Residential,S.WalkHint[Side]);
                // Even a road without a sidewalk needs an unobstructed outside
                // margin before we can install a bridge rail.
                if(Length<4.||((B-A)|(S.Pos-P.Pos))<=0.){
                    S.BreakRail[Side]=true;continue;
                }
                if(Aim<=0.&&!Span&&!S.bNeedsSubstructure&&!P.bNeedsSubstructure)continue;
                const bool Paired=C.bHasParallelOppTwin||C.bOneWay||C.Divided();
                auto Clearance=[&](double T){
                    const auto At=FMath::Lerp(A,B,T);
                    const auto Out=FMath::Lerp(P.Right,S.Right,T).GetSafeNormal()*Direction;
                    const double Z=FMath::Lerp(P.Z,S.Z,T);
                    double Room=Drives.Shoulder(At,Out,Z,FMath::Max(Aim,28.),CI,nullptr,Paired);
                    if(Room>=0.&&(P.bTram||S.bTram||!Span)&&!Rails.Axes.IsEmpty()){
                        const auto Dir=FVector2D(Out.Y,-Out.X);
                        for(double D=0.;D<=Room+30.;D+=70.){
                            if(Rails.Near(At+Out*D,103.,Dir)){Room=D-76.;break;}
                        }
                    }
                    return Room;
                };
                const double MinW=Aim>0.?88.:12.;
                // An overlap in the source widths can put the inside kerb
                // directly on a traffic lane, before the shoulder ray starts.
                if(!C.Divided()&&P.bSuppressOuter[Side]&&S.bSuppressOuter[Side]&&
                   (C.bHasParallelOppTwin||P.bTram||S.bTram)&&
                   (Drives.InMedian(A,P.Z,75.)||Drives.InMedian(B,S.Z,75.))){
                    S.BreakRail[Side]=true;continue;
                }
                const int32 Cuts=FMath::Clamp(FMath::CeilToInt(Length/86.),2,32);
                double Start=0.,RunW=Aim,Best=0.,From=0.,To=0.,Width=0.;
                bool Open=false;
                for(int32 L=0;L<=Cuts;++L){
                    const double T=double(L)/Cuts;
                    const double Room=Clearance(T);
                    const bool Good=Room>=MinW;
                    if(L>0&&Open!=Good){
                        double Lo=double(L-1)/Cuts,Hi=T;
                        for(int32 K=0;K<6;++K){
                            const double Mid=(Lo+Hi)*.5;
                            if((Clearance(Mid)>=MinW)==Open)Lo=Mid;else Hi=Mid;
                        }
                        if(Good){Start=Hi;RunW=Aim;}
                        else if(Lo-Start>Best){From=Start;To=Lo;Width=RunW;Best=To-From;}
                    }
                    if(Good)RunW=FMath::Min(RunW,Room);
                    if(L==Cuts&&Good&&1.-Start>Best){From=Start;To=1.;Width=RunW;Best=To-From;}
                    Open=Good;
                }
                if(Best*Length<FMath::Min(36.,Length*.65)){
                    S.BreakRail[Side]=true;
                    if(Aim>0.)++CorridorGraph.SidewalkCuts;
                    continue;
                }
                // At a side street the limiting width can fall rapidly. Trim
                // the interval ends instead of carrying a narrow spike into it.
                S.WalkStart[Side]=From;S.WalkEnd[Side]=To;
                if(Aim<=0.)continue;
                if(From>0.||To<1.)++CorridorGraph.SidewalkCuts;
                S.WalkWidth[Side]=Width;
                double& Before=Side?P.RightSidewalkW:P.LeftSidewalkW;
                double& After=Side?S.RightSidewalkW:S.LeftSidewalkW;
                double& Full=Side?C.RightWalkW:C.LeftWalkW;
                Before=FMath::Max(Before,Width);After=FMath::Max(After,Width);Full=FMath::Max(Full,Width);
            }
        }
        // Cull only short double-cut islands. A valid outer walk continuing
        // over the source boundary must survive even on a very short row.
        for(int32 Side=0;Side<2;++Side){
            for(int32 I=C.ActiveStart+1;I<=C.ActiveEnd;){
                if(C.Stations[I].WalkWidth[Side]<=0.){++I;continue;}
                int32 End=I;
                double Run=0.;
                for(;;){
                    const auto& W=C.Stations[End];
                    Run+=(W.Edge(Side)-C.Stations[End-1].Edge(Side)).Size()*(W.WalkEnd[Side]-W.WalkStart[Side]);
                    if(End==C.ActiveEnd||W.WalkEnd[Side]<1.||C.Stations[End+1].WalkWidth[Side]<=0.||
                       C.Stations[End+1].WalkStart[Side]>0.)break;
                    ++End;
                }
                const bool Cut0=I>C.ActiveStart+1||C.Stations[I].WalkStart[Side]>0.;
                const bool Cut1=End<C.ActiveEnd||C.Stations[End].WalkEnd[Side]<1.;
                if(Cut0&&Cut1&&Run<(C.bHasParallelOppTwin?465.:231.)){
                    for(int32 K=I;K<=End;++K){
                        C.Stations[K].BreakRail[Side]=true;C.Stations[K].WalkWidth[Side]=0.;
                    }
                }
                I=End+1;
            }
        }
    }
}
