// Fit the centre elevation of each inferred deck on its connected graph.
// Measured roads, footbridges, tunnels and the horizontal map geometry keep
// their original interpretation. No edits to downloaded JSON or routing.
namespace NRViaduct {
struct FEdge {int32 Id;double Length,Grade;};
struct FJoint {
    FVector2D Position;
    TArray<FEdge,TInlineAllocator<2>> Links;
    double Rise=0.,Z=0.,Target=0.,Minimum=-1.e14,Maximum=1.e14,Half=0.;
    int32 Layer=0;
    bool Pinned=false,bLowBridge=false;
};
struct FWay {
    TSharedPtr<FJsonValue> Source;
    TArray<int32,TInlineAllocator<6>> Joints;
    double Step=0.;
    bool GroundA=false,GroundB=false;
};
struct FQueuePoint {
    int32 Id;
    double Cost;
    bool operator<(const FQueuePoint& Other)const{return Cost<Other.Cost;}
};
struct FBuilder {
    FTable& Out;
    TFunctionRef<double(FVector2D)> Ground;
    const TArray<NRFormation::FBridgeCeiling>* FlatDatums=nullptr;
    const NRCorridorGraph::FState* Surface=nullptr;
    double AbutmentZ(const FVector2D& P,double Rise)const{
        if(FlatDatums&&Rise<=35.){
            for(const auto& B:*FlatDatums){
                if(B.RiseA<=35.&&FVector2D::DistSquared(P,B.A)<60.*60.)return B.ZA;
                if(B.RiseB<=35.&&FVector2D::DistSquared(P,B.B)<60.*60.)return B.ZB;
            }
        }
        return Ground(P)+Rise;
    }
    TArray<FJoint> Graph;
    TArray<FWay> Ways;
    TMap<FIntPoint,TArray<int32,TInlineAllocator<3>>> Ends;
    static FIntPoint Bucket(FVector2D P,double Step){
        return FIntPoint(FMath::FloorToInt(P.X/Step),FMath::FloorToInt(P.Y/Step));
    }
    int32 Locate(FVector2D P,int32 Layer,double Rise,bool Endpoint,int32 Exclude){
        const auto Bin=Bucket(P,40.);
        if(Endpoint){
            int32 Match=INDEX_NONE;double Best=FMath::Square(27.);
            for(int32 Y=-1;Y<=1;++Y)for(int32 X=-1;X<=1;++X){
                if(const auto* Group=Ends.Find(Bin+FIntPoint(X,Y)))for(const auto Id:*Group){
                    if(Id==Exclude)continue;
                    const auto& Q=Graph[Id];
                    const double D=(P-Q.Position).SizeSquared(),Gap=FMath::Abs(Q.Rise-Rise);
                    if(Gap>15.||D>=Best||(Q.Layer!=Layer&&(Gap>3.||D>36.)))continue;
                    Best=D;Match=Id;
                }
            }
            if(Match!=INDEX_NONE)return Match;
        }
        const int32 Id=Graph.AddDefaulted();
        auto& Q=Graph[Id];Q.Position=P;Q.Layer=Layer;Q.Rise=Rise;Q.Z=Q.Target=Ground(P)+Rise;
        if(Endpoint)Ends.FindOrAdd(Bin).Add(Id);
        return Id;
    }
    void Add(const TSharedPtr<FJsonValue>& Row,const NRRoadRuntime::FSpan& Road){
        if(!Road.Deck||Road.Foot||Road.Steps||Road.Length<12.||Road.Grade<0)return;
        const auto* Installed=Out.Find(Row.Get());
        // A low overpass is still a separate layer. Only a verified water
        // crossing can use bank-to-bank interpolation.
        const bool bLowRiverBridge=!Installed && Road.InferredDeckHeight && Road.Grade<=1 &&
            Surface && Surface->IsOverWater((Road.A+Road.B)*.5) && FMath::Max(Road.Rise0,Road.Rise1)<=650.;
        const bool Fixed=Installed||(!Road.InferredDeckHeight&&!bLowRiverBridge);
        const int32 Count=FMath::Clamp(FMath::CeilToInt(Road.Length/410.),1,1280);
        const double Step=Road.Length/Count;
        const int32 Layer=FMath::Max(1,Road.Grade);
        FWay Way;Way.Step=Step;Way.Source=Row;
        Way.GroundA=Road.BlendA;Way.GroundB=Road.BlendB;
        int32 Prev=INDEX_NONE;
        for(int32 J=0;J<=Count;++J){
            const double T=double(J)/Count;
            const auto P=FMath::Lerp(Road.A,Road.B,T);
            const auto Joint=FMath::Lerp(Road.LeftJoint,Road.RightJoint,T);
            const double Rise=Road.OffsetAt(T);
            const int32 K=Locate(P,Layer,Rise,J==0||J==Count,Prev);
            auto& N=Graph[K];N.Half=FMath::Max(N.Half,Road.Width*50.);
            if(!N.Pinned){
                if(Fixed||Rise<=32.||(J==0&&Road.PortalA)||(J==Count&&Road.PortalB)){
                    N.Z=N.Target=Installed?Installed->At(T):(bLowRiverBridge?AbutmentZ(P,Rise):Ground(P)+Rise);
                    N.Minimum=N.Maximum=N.Z;N.Pinned=true;
                }else if(bLowRiverBridge){
                    // Unconstrained interior nodes interpolate linearly between both bank abutments
                    // so neither riverbed cuts nor DEM mounds bend the bridge deck.
                    N.bLowBridge=true;
                    N.Minimum=-1.e12;
                    N.Maximum=1.e12;
                    N.Target=Ground(P);
                    N.Z=N.Target;
                }else{
                    // Centre and quarter lane probes preserve a continuous
                    // underside without lifting a low ramp off its abutment.
                    const double Base=Ground(P);
                    const double Shoulder=FMath::Max(Ground(P+Joint*.79),Ground(P-Joint*.79));
                    const double Crown=FMath::Clamp(Shoulder-Base,0.,140.)*FMath::Clamp((Rise-160.)/350.,0.,1.);
                    const double Margin=FMath::Min(Rise*.94,498.+FMath::Max(0,Layer-1)*515.);
                    N.Minimum=FMath::Max(N.Minimum,Base+Crown+Margin);
                    if(Surface&&Rise>75.){
                        const auto Axis=(Road.B-Road.A).GetSafeNormal();
                        for(double Offset:{-.89,0.,.89}){
                            const auto At=P+Joint*Offset;
                            Surface->Driving.Visit(At,[&](const NRDriveSpace::FStrip& Street){
                                if(Street.Key==Road.SourceKey||Street.Has(NRDriveSpace::Bridge)||!Street.Inside(At,75.))return;
                                if(FMath::Abs(Street.Dir|Axis)>.81&&Rise<325.)return;
                                const double Required=Street.Z(Street.T(At))+(Street.Has(NRDriveSpace::Embedded)?698.:568.);
                                N.Minimum=FMath::Max(N.Minimum,Required);
                            });
                        }
                    }
                    N.Z=FMath::Max(N.Z,N.Minimum);
                }
            }
            if(Prev!=INDEX_NONE&&Prev!=K){
                // Imported ramp slopes are deliberate. Retain headroom for
                // them, while long flyover spans use the gentler profile.
                const double Authored=FMath::Abs(Rise-Graph[Prev].Rise)/Step;
                const double Rate=bLowRiverBridge?.20:FMath::Max(Road.Fast?.079:.102,FMath::Min(.198,Authored+.023));
                auto Connect=[&](int32 A,int32 B){
                    auto& Links=Graph[A].Links;
                    if(!Links.ContainsByPredicate([&](const FEdge& E){return E.Id==B;}))
                        Links.Add({B,Step,Rate});
                };
                Connect(Prev,K);Connect(K,Prev);
            }
            Prev=K;
            Way.Joints.Add(K);
        }
        if(!Fixed)Ways.Add(MoveTemp(Way));
    }
    // Project height limits along the network by physical path length.
    // Opposite directions of the same mapped joint share a single value.
    void Propagate(bool Floor){
        TArray<FQueuePoint> Queue;
        auto Level=[&](const FJoint& P){return Floor?-P.Minimum:P.Maximum;};
        for(int32 I=0;I<Graph.Num();++I){
            const auto& Q=Graph[I];const double Start=Level(Q);
            for(const auto& E:Q.Links)if(Start+E.Grade*E.Length<Level(Graph[E.Id])){
                Queue.HeapPush(FQueuePoint{I,Start});break;
            }
        }
        while(!Queue.IsEmpty()){
            FQueuePoint A;Queue.HeapPop(A,EAllowShrinking::No);
            const auto& Parent=Graph[A.Id];if(A.Cost>Level(Parent))continue;
            for(const auto& E:Parent.Links){
                auto& N=Graph[E.Id];if(N.Pinned)continue;
                const double Cost=A.Cost+E.Grade*E.Length;
                if(Cost>=Level(N)-.00001)continue;
                if(Floor)N.Minimum=-Cost;
                else N.Maximum=Cost;
                Queue.HeapPush(FQueuePoint{E.Id,Cost});
            }
        }
    }
    void Fair(){
        Propagate(false);Propagate(true);
        for(auto& Q:Graph){
            if(Q.Pinned)continue;
            // Where a short real ramp cannot achieve the nominal grade,
            // distribute its deficit instead of moving the ground anchor.
            if(Q.Minimum>Q.Maximum){
                const double Mid=FMath::Lerp(Q.Maximum,Q.Minimum,.5);
                Q.Minimum=Q.Maximum=Mid;
            }
            Q.Z=FMath::Clamp(Q.Target,Q.Minimum,Q.Maximum);
        }
        for(int32 Pass=0;Pass<60;++Pass){
            double Largest=0.;
            for(int32 I=0;I<Graph.Num();++I){
                auto& Q=Graph[Pass%2?Graph.Num()-1-I:I];
                if(Q.Pinned||Q.Links.IsEmpty())continue;
                double Sum=0.,Weight=0.,L=Q.Minimum,H=Q.Maximum;
                for(const auto& E:Q.Links){
                    const auto& Other=Graph[E.Id];
                    const double W=1./FMath::Max(22.,E.Length);
                    Sum+=Other.Z*W;Weight+=W;
                    L=FMath::Max(L,Other.Z-E.Length*E.Grade);
                    H=FMath::Min(H,Other.Z+E.Length*E.Grade);
                }
                const double Preference=Q.bLowBridge?0.:(Q.Links.Num()==1?.42:.018);
                const double Wanted=FMath::Lerp(Sum/Weight,Q.Target,Preference);
                const double Z=L<=H?FMath::Clamp(Wanted,L,H):FMath::Clamp((L+H)*.5,Q.Minimum,Q.Maximum);
                Largest=FMath::Max(Largest,FMath::Abs(Z-Q.Z));Q.Z=Z;
            }
            if(Largest<.025)break;
        }
    }
    bool SeparateLayers(){
        // Only compare spans already classified on different levels, with
        // source evidence for a real vertical separation. Never infer a
        // bridge from merely intersecting plan coordinates.
        TMap<FIntPoint,TArray<int32>> Nearby;
        for(int32 I=0;I<Graph.Num();++I)if(Graph[I].Rise>170.)
            Nearby.FindOrAdd(Bucket(Graph[I].Position,2400.)).Add(I);
        bool Changed=false;
        for(auto& Q:Graph){
            if(Q.Pinned||Q.Layer<2||Q.Rise<670.)continue;
            const auto At=Bucket(Q.Position,2400.);
            for(int32 Y=-1;Y<=1;++Y)for(int32 X=-1;X<=1;++X){
                const auto* Bin=Nearby.Find(At+FIntPoint(X,Y));if(!Bin)continue;
                for(const int32 I:*Bin){
                    const auto& Below=Graph[I];
                    const double Gap=Q.Rise-Below.Rise;
                    if(Below.Layer>=Q.Layer||Gap<395.)continue;
                    const double Limit=FMath::Min(2280.,FMath::Max(Q.Half,Below.Half)+235.);
                    if((Q.Position-Below.Position).SizeSquared()>Limit*Limit)continue;
                    const double Need=Below.Z+FMath::Min(545.,Gap*.97);
                    if(Need>Q.Minimum+1.&&Need<=Q.Maximum&&Need>Q.Z+.75){
                        Q.Minimum=Need;Changed=true;
                    }
                }
            }
        }
        return Changed;
    }
    void Finish(){
        if(Ways.IsEmpty())return;
        Fair();
        for(int32 Level=0;Level<3&&SeparateLayers();++Level)Fair();
        for(const auto& Way:Ways){
            FProfile Profile;Profile.Source=Way.Source;
            Profile.GroundA=Way.GroundA;Profile.GroundB=Way.GroundB;
            Profile.Curve.Reserve(Way.Joints.Num());
            for(int32 I=0;I<Way.Joints.Num();++I){
                const int32 K=Way.Joints[I];const auto& Q=Graph[K];
                double Rate=0.;
                if(Q.Links.Num()==2){
                    const auto& A=Q.Links[0];const auto& B=Q.Links[1];
                    const double L=(Q.Z-Graph[A.Id].Z)/A.Length;
                    const double R=(Graph[B.Id].Z-Q.Z)/B.Length;
                    const bool Forward=I>0?A.Id==Way.Joints[I-1]:B.Id==Way.Joints[1];
                    if(L*R>0.)Rate=(Forward?1.:-1.)*2.*L*R/(L+R);
                }else if(Q.Links.Num()==1&&!Q.Pinned){
                    const auto& E=Q.Links[0];
                    Rate=(I==0?1.:-1.)*(Graph[E.Id].Z-Q.Z)/E.Length;
                }
                Profile.Curve.Add({Q.Z,Rate*Way.Step});
            }
            Out.Profiles.Add(Way.Source.Get(),MoveTemp(Profile));
        }
    }
};
} // namespace NRViaduct
#include "NRFootbridgePlan.h"
#include "NRFootbridgeLayout.inl"

void ANRGameMode::PrepareViaducts(){
    if(!Viaducts.Dirty)return;
    Viaducts.Dirty=false;
    if(bTunnelLocalGeo||GridN<2||RegionSize<=0.)return;
    // The first survey precedes street formation. Do not freeze estimates
    // for unbuilt spans just because a profile was requested during loading.
    TSet<const FJsonValue*> InstalledRows;
    for(const auto& Pair:ObjectTiles){
        InstalledRows.Append(Pair.Value.PreparedDeckRows);
        if(Pair.Value.Replacement)InstalledRows.Append(Pair.Value.Replacement->VisibleDecks);
    }
    for(auto It=Viaducts.Profiles.CreateIterator();It;++It)
        if(!It.Value().Source.IsValid()||(CorridorGraph.bBuilt&&!InstalledRows.Contains(It.Key())))It.RemoveCurrent();
    auto Ground=[&](FVector2D P){return GroundHeight(P.X,P.Y);};
    NRViaduct::FBuilder Builder{Viaducts,Ground,&FlatBridgeDatums,&CorridorGraph};
    // A late vector page can carry an approach that was missing when
    // the original river masks were read. Index only mapped ground ends
    // close to a portal, in the same tangent frame as the earthworks.
    struct FEnd {FVector2D P,Axis;};
    TMap<FIntPoint,TArray<FEnd,TInlineAllocator<3>>> ApproachEnds;
    if(RoadFormation){
        for(const auto& Sheet:RoadFormation->Sheets)if(Sheet)
            for(const auto& L:Sheet->Landings){
                const auto Cell=NRViaduct::FBuilder::Bucket(L.Joint,96.);
                for(int32 Y=-1;Y<=1;++Y)for(int32 X=-1;X<=1;++X)
                    ApproachEnds.FindOrAdd(Cell+FIntPoint(X,Y));
            }
        if(!ApproachEnds.IsEmpty()){
            auto Put=[&](FVector2D P,FVector2D End){
                if(auto* Bin=ApproachEnds.Find(NRViaduct::FBuilder::Bucket(P,96.)))
                    Bin->Add({P,(End-P).GetSafeNormal()});
            };
            for(const auto& Sheet:RoadFormation->Sheets)if(Sheet)
                for(const auto& R:Sheet->Roads){Put(R.A,R.B);Put(R.B,R.A);}
        }
    }
    auto Connects=[&](FVector2D P,FVector2D End){
        const auto Center=NRViaduct::FBuilder::Bucket(P,96.);
        const auto Axis=(End-P).GetSafeNormal();
        for(int32 Y=-1;Y<=1;++Y)for(int32 X=-1;X<=1;++X)
            if(const auto* Group=ApproachEnds.Find(Center+FIntPoint(X,Y)))
                for(const auto& E:*Group)if((E.P-P).SizeSquared()<28.*28.&&FVector2D::DotProduct(E.Axis,Axis)<-.57)return true;
        return false;
    };
    // Installed deck profiles become immutable anchors. An adjacent page
    // may complete a ramp, but cannot move a bridge carrying live traffic.
    for(int32 Section=0;Section<TileWidth*TileWidth;++Section){
        const auto* Tile=ObjectTiles.Find(Section);
        if(!Tile||WaitingForFormation(Section))continue;
        for(const auto& Row:Tile->Roads){
            const TSharedPtr<FJsonObject>* Source=nullptr;
            if(!Row.IsValid()||!Row->TryGetObject(Source)||!Source||!Source->IsValid()||
               !(*Source)->HasField(TEXT("riseA")))continue;
            NRRoadRuntime::FSpan Road;
            if(Road.Read(Row)&&Road.Deck&&!Road.Foot&&!CorridorGraph.OwnsRow(Row.Get())){
                if(const auto* Fixed=Viaducts.Find(Row.Get())){
                    Road.BlendA=Fixed->GroundA;Road.BlendB=Fixed->GroundB;
                }else if(Road.InferredDeckHeight&&!Road.Foot){
                    Road.BindLandings(RiverRoadSupports);
                    if(Road.PortalA&&Road.Rise0<=35.)Road.BlendA|=Connects(Road.A,Road.B);
                    if(Road.PortalB&&Road.Rise1<=35.)Road.BlendB|=Connects(Road.B,Road.A);
                }
                Builder.Add(Row,Road);
            }
        }
    }
    Builder.Finish();

    TArray<NRViaduct::FWalkSpan> Walk;
    for (const auto& Section:ObjectTiles) for (const auto& Row:Section.Value.RoadsInUse()) {
        NRRoadRuntime::FSpan R;
        if (R.Read(Row) && R.Foot && !CorridorGraph.OwnsRow(Row.Get()))
            Walk.Add({Row,R});
    }
    if (Walk.IsEmpty()) return;

    // Locate real motor-road envelopes before fitting pedestrian crossings.
    // Use their current graded height, not the raw DEM below the footbridge.
    struct FUnderRoad{FVector2D A,B;double Half,Finish;};
    TArray<FUnderRoad> UnderRoads;
    TMap<FIntPoint,TArray<int32>> RoadBins;
    const auto RoadCell=[](FVector2D P){return FIntPoint(FMath::FloorToInt(P.X/1600.),FMath::FloorToInt(P.Y/1600.));};
    if(!Walk.IsEmpty())for(const auto& TileEntry:ObjectTiles)for(const auto& V:TileEntry.Value.RoadsInUse()){
        NRRoadRuntime::FSpan R;
        if(!R.Read(V)||R.Deck||R.Tube||R.NonMotor||R.Foot||R.Grade||R.Length<100.||R.Width<3.1)continue;
        const double Half=R.Width*50.+15.;
        const int32 Index=UnderRoads.Add({R.A,R.B,Half,5.+R.Width*.16});
        const FIntPoint Min=RoadCell(FVector2D(FMath::Min(R.A.X,R.B.X)-Half,FMath::Min(R.A.Y,R.B.Y)-Half));
        const FIntPoint Max=RoadCell(FVector2D(FMath::Max(R.A.X,R.B.X)+Half,FMath::Max(R.A.Y,R.B.Y)+Half));
        for(int32 I=Min.X;I<=Max.X;++I)for(int32 J=Min.Y;J<=Max.Y;++J)RoadBins.FindOrAdd(FIntPoint(I,J)).Add(Index);
    }
    const auto AboveRoad=[&](FVector2D P,const FVector2D& WalkAxis,bool Crossing,double& Out){
        bool Found=false;
        double DeckZ=0.,Gap=0.;
        const bool OnDeck=CorridorGraph.Paved.Sample(P,0.,DeckZ,Gap,true);
        CorridorGraph.Driving.Visit(P,[&](const NRDriveSpace::FStrip& Road){
            if(Road.Has(NRDriveSpace::Bridge)||!Road.Inside(P,20.))return;
            if(Crossing&&FMath::Abs(Road.Dir|WalkAxis)>.88)return;
            Out=FMath::Max(Out,Road.Z(Road.T(P)));Found=true;
        });
        if(OnDeck&&!Crossing) {Out=FMath::Max(Out,DeckZ);Found=true;}
        if(const auto* Bucket=RoadBins.Find(RoadCell(P)))for(int32 I:*Bucket){
            const auto& R=UnderRoads[I];const auto D=R.B-R.A;
            if(Crossing&&FMath::Abs(FVector2D::DotProduct(D.GetSafeNormal(),WalkAxis))>.78)continue;
            const double U=FMath::Clamp(FVector2D::DotProduct(P-R.A,D)/D.SizeSquared(),0.,1.);
            if((R.A+D*U-P).SizeSquared()>R.Half*R.Half)continue;
            Out=FMath::Max(Out,OnDeck?DeckZ:Ground(P)+R.Finish);Found=true;
        }
        if (Crossing&&CorridorGraph.RailNear(P,145.)) { Out=FMath::Max(Out,OnDeck?DeckZ:Ground(P)+5.); Found=true; }
        return Found;
    };
    // Only a mapped lateral river walk may inherit a motor bridge profile.
    struct FMotorBridge{FVector2D A,B,Dir;double Half;int32 Grade;const FJsonValue* Key;double Rise0,Rise1;double Length;};
    TArray<FMotorBridge> MotorBridges;
    for(const auto& Section:ObjectTiles)for(const auto& Row:Section.Value.RoadsInUse()){
        NRRoadRuntime::FSpan R;
        if(!R.Read(Row)||!R.Deck||R.Foot||R.Steps||R.Grade>1||R.Length<40.)continue;
        MotorBridges.Add({R.A,R.B,(R.B-R.A)/R.Length,R.Width*50.,R.Grade,R.SourceKey,R.Rise0,R.Rise1,R.Length});
    }
    auto MatchBridgeSidewalk=[&](FVector2D P,FVector2D WalkDir,int32 Grade,double WalkHalf,double& OutZ)->bool{
        double Best=1.e12;bool Found=false;
        for(const auto& M:MotorBridges){
            if(M.Grade!=Grade||FMath::Abs(FVector2D::DotProduct(M.Dir,WalkDir))<.78)continue;
            const double Along=FVector2D::DotProduct(P-M.A,M.Dir);
            if(Along<-130.||Along>M.Length+130.)continue;
            const double T=FMath::Clamp(Along/M.Length,0.,1.);
            const FVector2D Mid=FMath::Lerp(M.A,M.B,T);
            const double D=FVector2D::Distance(P,Mid);
            if(D<M.Half-50.||D>M.Half+WalkHalf+190.||D>=Best||!CorridorGraph.IsOverWater(Mid,300.))continue;
            Best=D;
            const double Base=Ground(Mid)+FMath::Lerp(M.Rise0,M.Rise1,T);
            double DeckZ=0.,Gap=0.;
            OutZ=CorridorGraph.Paved.Sample(Mid,12.,DeckZ,Gap)?DeckZ+7.:Viaducts.Level(M.Key,T,Base)+12.;
            Found=true;
        }
        return Found;
    };
    // Synthetic stair flights are a last resort. Use only footprints in
    // cells near terminals, independent of when building meshes stream in.
    TMap<FIntPoint,TArray<FBox2D>> NearWalls;
    for(const auto& W:Walk)if(W.Road.InferredDeckHeight&&!W.Road.Steps)
        for(const auto& P:{W.Road.A,W.Road.B}) {
            const auto C=RoadCell(P);
            for(int32 X=-2;X<=2;++X)for(int32 Y=-2;Y<=2;++Y)NearWalls.FindOrAdd(C+FIntPoint(X,Y));
        }
    if(!NearWalls.IsEmpty())for (const auto& TileEntry:ObjectTiles)for(const auto& V:TileEntry.Value.Buildings){
        const TSharedPtr<FJsonObject>* Obj=nullptr;
        const TArray<TSharedPtr<FJsonValue>>* Ring=nullptr;
        if(!V.IsValid()||!V->TryGetObject(Obj)||!Obj||!Obj->IsValid()||
           !(*Obj)->TryGetArrayField(TEXT("ring"),Ring)||!Ring||Ring->Num()<3)continue;
        FBox2D Box(ForceInit);
        for(const auto& Pt:*Ring){FVector2D Xy;if(Point(Pt,Xy))Box+=Xy;}
        if(!Box.bIsValid)continue;
        const auto Min=RoadCell(Box.Min),Max=RoadCell(Box.Max);
        if(Max.X-Min.X>60||Max.Y-Min.Y>60)continue;
        for(int32 X=Min.X;X<=Max.X;++X)for(int32 Y=Min.Y;Y<=Max.Y;++Y)
            if(auto* Here=NearWalls.Find({X,Y}))Here->Add(Box);
    }
    auto WallAt=[&](FVector2D P) {
        if(const auto* Here=NearWalls.Find(RoadCell(P)))for(const auto& B:*Here)if(B.IsInside(P))return true;
        return false;
    };
    NRViaduct::FitWalkways(Walk,Viaducts,CorridorGraph,Ground,AboveRoad,MatchBridgeSidewalk,WallAt);
}
