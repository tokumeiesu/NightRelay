// Included in NRTransportTunnel. Build the end constraints for an entire
// underground graph before sweeping the first span. Hub elevations never
// bind to a street crossing overhead.
struct FPlan {
    FPortal Ends[2];
    bool Ready=true;
};
struct FHub {
    FVector2D P;
    double Floor=0.,Lower=-1.e9,Upper=1.e9;
    int32 Layer=-1;
    TArray<int32> Ports;
    TArray<FPortal> Live;
};
static FVector2D Endpoint(const NRBore::Path& Path,int32 End,int32 Offset=0){
    const auto P=Path.points[End?Path.points.size()-1-Offset:Offset];
    return {P.x,P.y};
}
template<class FMatch,class FHeight>
static void PlanNetwork(const std::vector<NRBore::Path>& Paths,const NRCorridorGraph::FState& Graph,
                        FMatch Match,FHeight Height,TArray<FPlan>& Plans,TMap<int32,FHub>& Hubs){
    Plans.SetNum(int32(Paths.size()));
    for(int32 I=0;I<Plans.Num();++I){
        const auto& Way=Paths[I];
        for(int32 J=0;J<2;++J){
            auto& End=Plans[I].Ends[J];
            const auto P=Endpoint(Way,J);
            const auto In=(Endpoint(Way,J,1)-P).GetSafeNormal();
            const int32 Id=J?Way.hubB:Way.hubA;
            if(In.IsNearlyZero()||!FMath::IsFinite(Way.length)||Way.length<60.){
                Plans[I].Ready=false;continue;
            }
            End.Center=P;
            End.Across=FVector2D(-In.Y,In.X)*FMath::Clamp(Way.width*.5,122.,1460.);
            End.OneWay=Way.oneWay;
            if(Id>=0){
                auto& Hub=Hubs.FindOrAdd(Id);
                Hub.P=P;Hub.Layer=FMath::Min(-1,Way.layer);
                Hub.Ports.Add(I*2+J);
                End.Hub=Id;End.Virtual=true;
                continue;
            }
            if(!Way.inferred&&Match(Way.points[J?Way.points.size()-1:0],Way.points[J?Way.points.size()-2:1],End))continue;
            // A mapped chain can end in the middle of a surface way. Search
            // outwards only, so the opposite carriageway cannot move the lip.
            End.Virtual=true;
            double Gap=0.,Z=0.,Prior=0.;
            auto Aligned=[&](FVector2D Q,double Level){
                bool Same=false;
                Graph.Driving.Visit(Q,[&](const NRDriveSpace::FStrip& Strip){
                    if(!Strip.Inside(Q,40.)||FMath::Abs(In|Strip.Dir)<.83)return;
                    if(FMath::Abs(Strip.Z(Strip.T(Q))-Level)<80.&&
                       FMath::Abs((Q-Strip.A)|Strip.Right())<=Strip.Half(Strip.T(Q))*.85)Same=true;
                });
                return Same;
            };
            if(Way.inferred){
                const auto Side=J?Way.acrossB:Way.acrossA;
                End.Across=FVector2D(Side.x,Side.y);
                End.Z=J?Way.zB:Way.zA;
                if(Graph.Paved.Sample(P,22.,Z,Gap)&&Aligned(P,Z))End.Z=Z;
                if(Graph.Paved.Sample(P-In*235.,28.,Prior,Gap)&&Aligned(P-In*235.,Prior))
                    End.Rate=FMath::Clamp((End.Z-Prior)/235.,-.10,.10);
                continue;
            }
            bool Found=false;
            for(double S=0.;S<=1850.;S+=65.){
                const auto Q=P-In*S;
                if(!Graph.Paved.Sample(Q,28.,Z,Gap)||!Graph.Paved.Sample(Q-In*165.,32.,Prior,Gap))continue;
                if(FMath::Abs(Z-Prior)>68.||!Aligned(Q,Z)||!Aligned(Q-In*165.,Prior))continue;
                End.Center=Q;End.Z=Z;End.Rate=FMath::Clamp((Z-Prior)/165.,-.09,.09);
                Found=true;break;
            }
            if(Found)continue;
            // No endpoint metadata and no adjacent way yet. Intersect the
            // lower grade envelope with the hillside, leaving an open cut
            // from the lip down to the exposed, drivable apron.
            End.Loose=true;End.Z=Height(P)+6.;
            for(double S=180.;S<=3600.;S+=90.){
                const auto Q=P-In*S;
                const double H=Height(Q)+6.;
                if(!FMath::IsFinite(H)||H+S*.085>=End.Z)continue;
                End.Center=Q;End.Z=H;
            }
            if(!FMath::IsFinite(End.Z))Plans[I].Ready=false;
        }
    }
    // Portal-to-portal bounds are propagated through chained Y junctions.
    // A weighted grade from the known mouths wins over noisy mountain DEM.
    for(auto& Entry:Hubs){
        auto& Hub=Entry.Value;
        double Sum=0.,Weight=0.;
        for(int32 Port:Hub.Ports){
            auto& End=Plans[Port/2].Ends[Port%2];
            const auto& Far=Plans[Port/2].Ends[1-Port%2];
            const auto& Way=Paths[Port/2];
            const auto Axis=FVector2D(End.Across.Y,-End.Across.X).GetSafeNormal();
            double Run=End.Across.Size()+270.;
            for(int32 Peer:Hub.Ports){
                if(Port==Peer)continue;
                const auto& Other=Plans[Peer/2].Ends[Peer%2];
                const double Cos=End.Across.GetSafeNormal()|Other.Across.GetSafeNormal();
                const double Cot=FMath::Sqrt(FMath::Max(0.,(1.+Cos)/FMath::Max(.012,1.-Cos)));
                Run=FMath::Max(Run,(FMath::Max(End.Across.Size(),Other.Across.Size())+72.)*Cot+85.);
            }
            End.Run=FMath::Min3(Run,Way.length*(Far.Hub<0?.48:.32),5800.);
            End.Center=Hub.P+Axis*End.Run;
            if(Far.Hub>=0||!Plans[Port/2].Ready)continue;
            const double Len=FMath::Max(30.,Way.length-End.Run);
            const double D=Len*.132;
            Hub.Lower=FMath::Max(Hub.Lower,Far.Z-D);Hub.Upper=FMath::Min(Hub.Upper,Far.Z+D);
            Sum+=Far.Z/Len;Weight+=1./Len;
        }
        const double Cover=Height(Hub.P)-695.;
        Hub.Floor=Weight>0.?FMath::Min(Cover,Sum/Weight):Cover;
        if(Hub.Lower<=Hub.Upper)Hub.Floor=FMath::Clamp(Hub.Floor,Hub.Lower,Hub.Upper);
        else Hub.Floor=.5*(Hub.Lower+Hub.Upper);
    }
    for(int32 Pass=0;Pass<32&&!Hubs.IsEmpty();++Pass){
        bool Moved=false;
        for(int32 I=0;I<Plans.Num();++I){
            auto& Pair=Plans[I];
            if(!Pair.Ready||Pair.Ends[0].Hub<0||Pair.Ends[1].Hub<0)continue;
            auto& A=Hubs.FindChecked(Pair.Ends[0].Hub);
            auto& B=Hubs.FindChecked(Pair.Ends[1].Hub);
            const double Limit=.12*FMath::Max(35.,Paths[I].length-Pair.Ends[0].Run-Pair.Ends[1].Run);
            auto& Low=A.Floor<B.Floor?A:B;auto& High=A.Floor<B.Floor?B:A;
            const double Diff=High.Floor-Low.Floor-Limit;
            if(Diff<.1)continue;
            const double Step=FMath::Clamp(High.Floor-High.Lower,0.,Diff);
            High.Floor-=Step;Low.Floor+=FMath::Clamp(Low.Upper-Low.Floor,0.,Diff-Step);
            Moved|=Step>0.||Low.Floor<Low.Upper;
        }
        if(!Moved)break;
    }
    for(int32 I=0;I<Plans.Num();++I){
        auto& Pair=Plans[I];
        for(auto& End:Pair.Ends)if(End.Hub>=0)End.Z=Hubs.FindChecked(End.Hub).Floor;
        const double D=FMath::Max(20.,Paths[I].length-Pair.Ends[0].Run-Pair.Ends[1].Run)*.132;
        auto& A=Pair.Ends[0];auto& B=Pair.Ends[1];
        if(A.Loose)A.Z=FMath::Min(A.Z,B.Z+D);
        if(B.Loose)B.Z=FMath::Min(B.Z,A.Z+D);
    }
}

// Union the flat junction legs in plan. Clip a wall against *every* other
// leg, preserving the solid perimeter and leaving all drive openings clear.
// The same polygons form the road, the roof, the collision and the DEM cut.
template<class FHeight>
static void BuildHall(FHub& Hub,FBatch& Batch,TArray<NRRoadTrench::Cut>& Cuts,double Terrain,bool Enclosed,
                      FHeight Height,const NRDriveSpace::FNetwork& Roads){
    using NRRoadTrench::Cut;
    using NRTunnel::Poly;
    TArray<Cut> Parts;
    for(const auto& Port:Hub.Live){
        const FVector2D D=FVector2D(Port.Across.Y,-Port.Across.X).GetSafeNormal();
        const auto W=Port.Across+D.GetRotated(90.)*43.;
        const auto Tail=Hub.P-D*FMath::Min(Port.Run*.56,W.Size()*.96);
        Cut Tile;int32 Count=0;
        for(const auto& Point:{Tail-W,Port.Center-W,Port.Center+W,Tail+W})
            Tile.p[Count++]={Point.X,Point.Y,Hub.Floor};
        if(!Tile.prepare())continue;
        Parts.Add(Tile);
        Tile.limits.push_back({0.,0.,1.,24.-Hub.Floor});
        if(Enclosed)Tile.limits.push_back({0.,0.,-1.,Hub.Floor+588.});
        Tile.daylight=Terrain<Hub.Floor+634.;
        Cuts.Add(MoveTemp(Tile));
        Batch.DriveStrips.Add({FVector(Tail,Hub.Floor),FVector(Port.Center,Hub.Floor),W.Size(),Enclosed?Hub.Layer:0});
    }
    for(int32 I=0;I<Parts.Num();++I){
        const auto& Part=Parts[I];
        std::vector<Poly> Fill{Poly(Part.p.begin(),Part.p.end())};
        for(int32 J=0;J<I&&!Fill.empty();++J){
            std::vector<Poly> Next;
            for(const auto& Face:Fill)Parts[J].subtract(Face,Next);
            Fill=std::move(Next);
        }
        for(const auto& Face:Fill){
            auto& D=Batch.Asphalt;
            auto& Ceiling=Batch.Barrier;
            const int32 Base=D.V.Num(),Roof=Ceiling.V.Num();
            for(auto Point:Face){
                const FVector P(Point.x,Point.y,Hub.Floor);
                const FVector2D UV=(FVector2D(P)-Hub.P)*.01;
                D.Vertex(P,Up,UV,{1.f,0.f,0.f,0.f},FVector::ForwardVector);
                D.Aux.Add({0.,0.});
                if(Enclosed)Ceiling.Vertex(P+Up*564.,-Up,UV,Dark,FVector::ForwardVector);
            }
            for(int32 K=2;K<int32(Face.size());++K){
                const auto& A=Face[0];const auto& B=Face[K-1];const auto& C=Face[K];
                if((B.x-A.x)*(C.y-A.y)-(B.y-A.y)*(C.x-A.x)<.02)continue;
                D.I.Append({Base,Base+K,Base+K-1});
                if(Enclosed)Ceiling.I.Append({Roof,Roof+K-1,Roof+K});
            }
        }
        for(int32 Edge:{0,2,3}){
            // Edge 1 is the actual swept arch connection, never a wall.
            const auto A=Part.p[Edge],B=Part.p[(Edge+1)%4];
            TArray<FVector2D,TInlineAllocator<16>> Filled;
            for(int32 J=0;J<Parts.Num();++J){
                if(I==J)continue;
                double Lo=0.,Hi=1.;
                for(int32 K=0;K<4&&Lo<Hi;++K){
                    const double U=Parts[J].distance(K,A),V=Parts[J].distance(K,B);
                    if(U<-.01&&V<-.01){Hi=-1.;break;}
                    if(U<-.01)Lo=FMath::Max(Lo,U/(U-V));
                    else if(V<-.01)Hi=FMath::Min(Hi,U/(U-V));
                }
                if(Lo<Hi)Filled.Add({Lo,Hi});
            }
            Filled.Sort([](FVector2D X,FVector2D Y){return X.X<Y.X;});
            double Cursor=0.;
            auto Wall=[&](double Until){
                if(Until<=Cursor+1.e-5)return;
                const auto U=A.lerp(B,Cursor),V=A.lerp(B,Until);
                const FVector P(U.x,U.y,Hub.Floor),Q(V.x,V.y,Hub.Floor);
                if((Q-P).Size2D()<1.)return;
                const auto In=FVector::CrossProduct(Up,(Q-P).GetSafeNormal());
                if(!Enclosed){
                    RetainEdge(Batch,P,Q,In*-24.,Height,Roads,true);
                    return;
                }
                Panel(Batch.Barrier,P-Up*22.,Q-Up*22.,Q+Up*564.,P+Up*564.,Stone,true);
                for(double H:{86.,104.}){
                    Beam(Batch.Trim,P+In*3.+Up*H,Q+In*3.+Up*H,In*2.,7.,H<100.?Pale:Amber);
                }
            };
            for(const auto& Length:Filled){Wall(Length.X);Cursor=FMath::Max(Cursor,Length.Y);}
            Wall(1.);
        }
    }
    if(Enclosed&&Parts.Num()){
        const FVector P(Hub.P,Hub.Floor+551.);
        Beam(Batch.Trim,P-FVector(92.,0.,0.),P+FVector(92.,0.,0.),FVector(0.,13.,0.),8.,Steel,true);
        Beam(Batch.Paint,P-FVector(87.,0.,1.),P+FVector(87.,0.,-1.),FVector(0.,9.,0.),2.,FLinearColor(.99f,.945f,.79f),true);
    }
}
