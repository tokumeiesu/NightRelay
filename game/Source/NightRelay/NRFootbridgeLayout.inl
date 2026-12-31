// Connect mapped footbridge pieces in 3D before any stair, rail or support
// geometry is made. Never connect the middle of crossing ways.
namespace NRViaduct {
struct FWalkSpan {
    TSharedPtr<FJsonValue> Row;
    NRRoadRuntime::FSpan Road;
    int32 A=INDEX_NONE,B=INDEX_NONE;
};

template<class FGround,class FOver,class FBridgeWalk,class FWall>
static void FitWalkways(TArray<FWalkSpan>& Walk,FTable& Levels,const NRCorridorGraph::FState& Graph,
                        FGround Ground,FOver Over,FBridgeWalk Sidewalk,FWall WallAt) {
    NRFootbridge::Plan Plan;
    TArray<FVector2D> Position;
    TArray<int32> Grades;
    TMap<FIntPoint,TArray<int32,TInlineAllocator<3>>> Joints;
    auto Joint=[&](FVector2D P,double Rise,int32 Grade,bool Surveyed,bool Portal) {
        const FIntPoint Key=FBuilder::Bucket(P,24.);
        int32 Found=INDEX_NONE;
        double Best=FMath::Square(17.);
        for (int32 Dy=-1;Dy<=1;++Dy) for (int32 Dx=-1;Dx<=1;++Dx)
            if (const auto* Ids=Joints.Find(Key+FIntPoint(Dx,Dy))) for (int32 I:*Ids) {
                const double D=(P-Position[I]).SizeSquared();
                const auto& N=Plan.Nodes[I];
                if (D>=Best || FMath::Abs(N.Rise-Rise)>50.) continue;
                if (Grade!=Grades[I] && (D>4. || Rise<75. || FMath::Abs(N.Rise-Rise)>10.)) continue;
                Found=I; Best=D;
            }
        if (Found!=INDEX_NONE) {
            auto& N=Plan.Nodes[Found];
            N.Portal|=Portal;
            if (Surveyed && !N.Surveyed) { N.Rise=Rise; N.Surveyed=true; }
            return Found;
        }
        const int32 I=Plan.Add(Ground(P),Rise,Surveyed,Portal);
        Position.Add(P); Grades.Add(Grade);
        Joints.FindOrAdd(Key).Add(I);
        return I;
    };
    for (auto& Item:Walk) {
        const auto& R=Item.Road;
        const auto Dir=(R.B-R.A).GetSafeNormal();
        const FVector2D Right(-Dir.Y,Dir.X);
        Item.A=Joint(R.A,R.Rise0,R.Grade,!R.InferredDeckHeight,R.PortalA);
        Item.B=Joint(R.B,R.Rise1,R.Grade,!R.InferredDeckHeight,R.PortalB);
        double Floor=-1.e9,Across=0.;
        if (R.InferredDeckHeight && !R.Steps) {
            const int32 N=FMath::Clamp(FMath::CeilToInt32(R.Length/95.),1,180);
            for (int K=0;K<N;++K) {
                bool Cross=false;
                for(double H:{-.46,0.,.46}) {
                    const auto P=FMath::Lerp(R.A,R.B,(K+.5)/N)+Right*(R.Width*H*100.);
                    double Bottom=-1.e9;
                    if (!Over(P,Dir,true,Bottom))continue;
                    Floor=FMath::Max(Floor,Bottom+(Graph.RailNear(P,175.)?670.:555.));
                    Cross=true;
                }
                if(Cross)Across+=R.Length/N;
            }
        }
        if(Item.A!=Item.B)Plan.Connect(Item.A,Item.B,R.Length,R.Steps,Floor,Across);
    }
    Plan.Solve();
    // Match only a genuine lateral sidewalk on a river bridge. An overhead
    // crossing that has its own stairs is never pulled down to the road.
    TSet<int32> FlightNodes;
    for (const auto& Item:Walk) if (Item.Road.Steps) {
        FlightNodes.Add(Item.A);FlightNodes.Add(Item.B);
    }
    for (const auto& Item:Walk) {
        const auto& R=Item.Road;
        if (R.Steps || !R.InferredDeckHeight || R.Grade>1 ||
            Plan.Nodes[Item.A].Access || Plan.Nodes[Item.B].Access ||
            FlightNodes.Contains(Item.A) || FlightNodes.Contains(Item.B)) continue;
        const auto Dir=(R.B-R.A).GetSafeNormal();
        double A=0.,B=0.;
        if (Sidewalk(R.A,Dir,R.Grade,R.Width*50.,A) && Sidewalk(R.B,Dir,R.Grade,R.Width*50.,B)) {
            Plan.Nodes[Item.A].Z=A;
            Plan.Nodes[Item.B].Z=B;
        }
    }
    TMultiMap<int32,int32> Arms;
    for(int32 I=0;I<Walk.Num();++I){
        const auto& Arm=Walk[I];
        if(Arm.A==Arm.B)continue;
        Arms.Add(Arm.A,I);Arms.Add(Arm.B,I);
    }
    TArray<FVector2D> Piers;
    int32 Added=0,Excluded=0;
    for (const auto& Item:Walk) {
        const auto& R=Item.Road;
        const auto& A=Plan.Nodes[Item.A];
        const auto& B=Plan.Nodes[Item.B];
        FProfile P; P.Source=Item.Row;
        P.Curve.Add({A.Z,B.Z-A.Z}); P.Curve.Add({B.Z,B.Z-A.Z});
        P.EndCapA=A.Landing; P.EndCapB=B.Landing;
        const auto Dir=(R.B-R.A).GetSafeNormal();
        const FVector2D Right(-Dir.Y,Dir.X);
        auto Clear=[&](double T) {
            const auto Base=FMath::Lerp(R.A,R.B,T);
            if (Graph.RailNear(Base,225.) || Graph.IsOverWater(Base,30.) ||
                FMath::Lerp(A.Z,B.Z,T)-Ground(Base)<235.) return false;
            for (const auto& Delta:{FVector2D::ZeroVector,Dir*56.,Dir*(-56.),Right*56.,Right*(-56.)}) {
                double Floor=-1.e9;
                if (Over(Base+Delta,Dir,false,Floor)) return false;
            }
            for (const auto& Prev:Piers) if ((Prev-Base).SizeSquared()<FMath::Square(435.)) return false;
            return true;
        };
        if (R.Pier>=0. && !Clear(R.Pier)) ++Excluded;
        else if (R.Pier>=0.) { P.Support=R.Pier; Piers.Add(FMath::Lerp(R.A,R.B,R.Pier)); }
        if (P.Support<0. &&
            !R.Steps && A.Top && B.Top && !A.Access && !B.Access && (R.Length>760. || A.Landing || B.Landing)) {
            for (double T:{A.Landing?.17:B.Landing?.83:.5,.16,.84,.32,.68}) {
                if (!Clear(T)) continue;
                P.Support=T; Piers.Add(FMath::Lerp(R.A,R.B,T)); ++Added;
                break;
            }
        }
        if (Item.A!=Item.B&&(A.Access||B.Access)) {
            auto Access=[&](bool Start) {
                const auto& N=Start?A:B;
                if (!N.Access)return;
                const auto Mouth=Start?R.A:R.B;
                const auto Out=Start?-Dir:Dir;
                const auto Side=FVector2D(-Out.Y,Out.X);
                const double Width=FMath::Clamp(R.Width*100.,150.,260.);
                // The nose continues to a full-width landing. A flight may
                // turn parallel to either sidewalk or continue straight.
                double Best=1.e30;
                FProfile::FAccess Chosen{};
                for(double Extra:{0.,-Width*.5,-Width,-Width-70.,140.,300.,480.})for(double Turn:{1.,-1.,0.}){
                    if(-Extra>R.Length-100.)continue;
                    const auto Along=Turn==0.?Out:Side*Turn;
                    const auto Normal=FVector2D(-Along.Y,Along.X);
                    const auto Landing=Mouth+Out*(Width*.5+Extra);
                    const auto Lip=Landing+Along*(Width*.5);
                    const double Top=N.Z+5.+R.Width*.16;
                    double Run=FMath::Clamp((Top-Ground(Lip))*1.78+145.,340.,1780.);
                    for(int K=0;K<2;++K)
                        Run=FMath::Clamp((Top-Ground(Lip+Along*Run))*1.78+145.,340.,1780.);
                    const auto Toe=Lip+Along*Run;
                    const double Base=Ground(Toe)+6.;
                    if(Top-Base<40.||Top-Base>1150.)continue;
                    double Score=FMath::Abs(Extra)*.08+(Turn==0.?82.:0.)+FMath::Abs(Base-Ground(Landing))*.6;
                    bool Blocked=false;
                    for(int K=-1;K<=14&&!Blocked;++K) {
                        const auto Pos=K<0?Landing:Lip+Along*(Run*K/14.);
                        for(double F:{-.46,0.,.46}) {
                            const auto Pt=Pos+Normal*(Width*F);
                            double Below=-1.e9;
                            if(Graph.IsOverWater(Pt,20.)||Graph.RailNear(Pt,195.)||
                               Over(Pt,Along,false,Below)){Blocked=true;break;}
                            if(WallAt(Pt)){Blocked=true;break;}
                            if(K>0)Score+=FMath::Max(0.,Ground(Pt)-FMath::Lerp(Top,Base,double(K)/14.)+18.)*2.;
                        }
                    }
                    if(Blocked||Score>=Best)continue;
                    Best=Score;
                    Chosen={Mouth+Out*FMath::Min(Extra,0.),Landing,Toe,Width,Top,Base,Start};
                }
                if(Best<1.e29)P.Access.Add(Chosen);
                else if(Start)P.EndCapA=true;
                else P.EndCapB=true;
            };
            Access(true);Access(false);
        }
        // Store the actual same-level connections. A generic junction flag
        // cannot tell whether the left edge, right edge or neither is open.
        for(bool First:{true,false}){
            const int32 Node=First?Item.A:Item.B;
            const auto& N=Plan.Nodes[Node];
            const auto Anchor=First?R.A:R.B;
            bool Connected=false;
            for(auto It=Arms.CreateConstKeyIterator(Node);It;++It){
                const auto& Arm=Walk[It.Value()];
                if(Arm.Row==Item.Row)continue;
                const auto& Other=Arm.Road;
                const bool AtA=Arm.A==Node;
                const auto NearPoint=AtA?Other.A:Other.B,FarPoint=AtA?Other.B:Other.A;
                if((Anchor-NearPoint).SizeSquared()>FMath::Square(24.)||Other.Length<12.)continue;
                const auto Outward=(FarPoint-NearPoint).GetSafeNormal();
                if(Outward.IsNearlyZero())continue;
                Connected=true;
                P.WalkJoins.Add({NearPoint,Outward,Other.Length,Other.Width*50.,N.Z+5.+Other.Width*.16,First});
            }
            const bool Generated=P.Access.ContainsByPredicate([&](const auto& Entry){return Entry.AtStart==First;});
            if(!Generated&&!Connected&&N.Z-N.Ground>68.){
                if(First)P.EndCapA=true;else P.EndCapB=true;
            }
        }
        Levels.Profiles.Add(Item.Row.Get(),MoveTemp(P));
    }
    UE_LOG(LogTemp,Display,TEXT("NightRelay pedestrian decks | groups %d | spans %d | joints %d | added piers %d | excluded piers %d"),
        Plan.Groups,Walk.Num(),Position.Num(),Added,Excluded);
}
} // namespace NRViaduct
