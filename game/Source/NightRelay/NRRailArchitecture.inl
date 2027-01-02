    // Index the solved profile once, including joins. Stations, moving trains
    // and portal excavation use this exact rail-head height.
    TArray<FIntPoint> SpanNodes;
    void IndexService(){
        SpanNodes.Reserve(Nodes.Num());
        for(int32 I=0;I<Nodes.Num();++I)for(int32 J:Nodes[I].Links)if(J>I){
            const auto& A=Nodes[I];const auto& B=Nodes[J];
            SpanNodes.Emplace(I,J);
            Graph.Railway.Add({FVector(A.P,A.Target),FVector(B.P,B.Target),A.Tram||B.Tram,
                A.Metro||B.Metro,A.Elevated||B.Elevated,(A.Tunnel&&!A.Surface)||(B.Tunnel&&!B.Surface),
                A.Layer==0?B.Layer:A.Layer});
        }
    }
    static constexpr double TrainClear=NRTransportRail::FPlatform::TrainClear;
    #include "NRRailStationFit.inl"
    // Reserve the platform side of a station bore; the opposite wall and the
    // tunnel crown stay in place up to the adjoining platform canopy.
    TMap<FIntPoint,TArray<int32>> PlatformBins;
    int32 Hall(FVector P,FVector N)const{
        const auto& Net=Graph.Railway;
        if(const auto* List=PlatformBins.Find(Net.Bin(FVector2D(P))))for(int32 J:*List){
            const auto& H=Net.Platforms[J];
            if(!H.Underground)continue;
            const auto Row=H.Section(H.Along(P));
            const auto Rail=H.RailAt(H.Along(P));
            if(FVector::DistSquared2D(Rail,P)>FMath::Square(149.)||FMath::Abs(P.Z-Rail.Z)>117.)continue;
            return (Row.Out|N)>0.?1:-1;
        }
        return 0;
    }
    void Tunnel(const FStation& A,const FStation& B,NRRoadRuntime::FBatch& Batch){
        using NRRoadRuntime::Beam;
        using NRRoadRuntime::Panel;
        const auto Up=FVector::UpVector;
        const auto P=A.Head,Q=B.Head,F=(Q-P).GetSafeNormal2D();
        const auto L=FVector(A.Right,0.),R=FVector(B.Right,0.);
        const auto Mid=(P+Q)*.5;
        const double Clearance=FMath::Max(630.,FMath::Max(A.Subway?0.:28.,B.Subway?0.:28.)+630.);
        const int32 Opening=Hall(Mid,L);
        const double Half=235.;
        const auto Lining=FLinearColor(.215f,.223f,.24f),Base=FLinearColor(.095f,.102f,.107f);
        const auto Glow=FLinearColor(.74f,.85f,.85f);
        const double Over=Ground(FVector2D(Mid))-Mid.Z;
        const double Low=FMath::Min3(Over,Ground(FVector2D(P))-P.Z,Ground(FVector2D(Q))-Q.Z);
        if(Low<Clearance+310.||Opening)
            Graph.Railway.Aperture(P,Q,L*(Half+6.),R*(Half+6.),-51.,Clearance+30.,Low<Clearance+82.);
        Panel(Batch.Concrete,P-L*Half-Up*19.,Q-R*Half-Up*19.,Q+R*Half-Up*19.,P+L*Half-Up*19.,Base);
        // Cross-section is stitched by the same joint mitres as the rails.
        const double ArcX[]={-235.,-235.,-208.,-130.,0.,130.,208.,235.,235.};
        const double ArcZ[]={-24.,407.,510.,598.,Clearance,598.,510.,407.,-24.};
        for(int K=0;K<8;++K){
            if((Opening<0&&K<=1)||(Opening>0&&K>=6))continue;
            const auto S0=L*ArcX[K]+Up*ArcZ[K],S1=L*ArcX[K+1]+Up*ArcZ[K+1];
            const auto T0=R*ArcX[K]+Up*ArcZ[K],T1=R*ArcX[K+1]+Up*ArcZ[K+1];
            Panel(Batch.Barrier,P+S0,Q+T0,Q+T1,P+S1,Lining,true);
            if(Over<Clearance+95.){
                const auto OutA=(L*ArcX[K]+Up*(ArcZ[K]-342.)).GetSafeNormal()*19.;
                const auto OutB=(L*ArcX[K+1]+Up*(ArcZ[K+1]-342.)).GetSafeNormal()*19.;
                Panel(Batch.Trim,P+S0+OutA,Q+T0+OutA,Q+T1+OutB,P+S1+OutB,Lining);
            }
        }
        if(Opening){
            const double X=Opening*197.;
            const auto A0=P+L*X,B0=Q+R*X;
            Panel(Batch.Barrier,A0+Up*452.,B0+Up*452.,B0+Up*536.,A0+Up*536.,Lining,Opening<0);
            Panel(Batch.Trim,A0+Up*446.,B0+Up*446.,B0+Up*452.,A0+Up*452.,Glow,Opening<0);
        }
        for(int Hand:{-1,1})if(Opening!=Hand){
            Beam(Batch.Trim,P+L*(Hand*229.)+Up*128.,Q+R*(Hand*229.)+Up*128.,L*5.,7.,Base);
            if(FMath::Abs(FMath::Fmod(Mid.X+Mid.Y,1430.))<245.)
                Beam(Batch.Trim,P+L*(Hand*219.)+Up*352.,Q+R*(Hand*219.)+Up*352.,L*6.,8.,Glow);
        }
        if(A.Tunnel==B.Tunnel||Opening)return;
        const auto Mouth=A.Tunnel?Q:P,Side=A.Tunnel?R:L;
        const auto Cap=FLinearColor(.32f,.33f,.345f);
        for(double Sign:{-1.,1.}){
            const auto Foot=Mouth+Side*(Sign*(Half+32.))-Up*47.;
            Beam(Batch.Barrier,Foot-F*49.,Foot+F*49.,Side*32.,Clearance+81.,Cap,true);
            Beam(Batch.Trim,Foot-F*51.+Up*120.,Foot+F*51.+Up*120.,Side*33.,43.,FLinearColor(.9f,.56f,.12f),true);
        }
        const auto H=Mouth+Up*(Clearance+5.);
        Beam(Batch.Barrier,H-F*52.,H+F*52.,Side*(Half+73.),47.,Cap,true);
    }
    void Buffer(int32 Id,NRRoadRuntime::FBatch& Batch){
        using NRRoadRuntime::Beam;
        const auto& N=Nodes[Id];if(N.Links.Num()!=1||(!N.Buffer&&(!N.Elevated||N.Seam)))return;
        const FVector P(N.P,N.Target),Up=FVector::UpVector;
        const FVector F((N.P-Nodes[N.Links[0]].P).GetSafeNormal(),0.);
        const auto W=FVector::CrossProduct(Up,F);
        const FLinearColor Steel(.105f,.11f,.135f),Signal(.78f,.105f,.047f);
        if(N.Elevated){
            Beam(Batch.Barrier,P-F*43.-Up*87.,P+F*5.-Up*87.,W*(N.Gauge+58.),71.,FLinearColor(.24f,.26f,.27f),true);
            const double Drop=P.Z-Ground(N.P);
            if(Drop>=205.&&Drop<5400.&&!Graph.Driving.Occupied(N.P,P.Z-Drop,120.,Drop))
                Beam(Batch.Barrier,P-F*160.-Up*(Drop+16.),P-F*56.-Up*(Drop+16.),W*76.,Drop-64.,FLinearColor(.31f,.32f,.33f),true);
        }
        // Mapped buffer stops are final. A marker for an elevated open end
        // is only used within a station, never at the edge of a clip tile.
        if(!N.Buffer&&!Graph.Railway.Platforms.ContainsByPredicate([&](const auto& H){return FVector::DistSquared2D(P,H.Track)<FMath::Square(15500.);}))return;
        const auto At=P-F*54.;
        for(double S:{-1.,1.}){
            const auto Post=At+W*(S*N.Gauge);
            Beam(Batch.Barrier,Post-F*17.,Post+F*17.,W*8.,93.,Steel,true);
            Beam(Batch.Trim,Post-F*45.+Up*73.,Post-F*14.+Up*73.,W*15.,17.,Steel,true);
        }
        Beam(Batch.Barrier,At-F*18.+Up*69.,At+F*5.+Up*69.,W*(N.Gauge+32.),27.,Signal,true);
        Beam(Batch.Trim,At-F*20.+Up*76.,At-F*18.+Up*76.,W*43.,12.,FLinearColor(.87f,.83f,.72f),true);
    }
    #include "NRStationEnvelope.inl"
    bool Steps(const NRTransportRail::FStop& Stop,int32 Id,NRRoadRuntime::FBatch& Batch){
        using NRRoadRuntime::Panel;
        using NRRoadRuntime::Beam;
        auto& Net=Graph.Railway;const auto& H=Net.Platforms[Id];
        const auto Up=FVector::UpVector;
        FVector P(Stop.Point,Ground(Stop.Point)+4.);
        if(!Stop.Entry){
            const double Offset=FMath::Clamp((P-H.Center)|H.Facing,-H.Half+400.,H.Half-400.);
            if(((P-H.Center)|H.Side)<690.)P=H.Center+H.Facing*Offset+H.Side*1060.;
            P.Z=Ground(FVector2D(P))+4.;
        }
        // Keep an open stair mouth out of the carriageway. A stair that
        // would cross the track runs parallel to the platform instead.
        const auto Original=P;
        FVector Down;double Best=DBL_MAX;
        for(double Offset:{0.,245.,-245.,490.,-490.,735.,-735.}){
            auto Top=Original+H.Side*Offset;
            Top.Z=Ground(FVector2D(Top))+4.;
            const double Drop=Top.Z-H.Center.Z;
            if(Drop<305.||Drop>9000.)continue;
            for(auto D:{-FVector(Stop.Out,0.),H.Facing,-H.Facing,H.Side,-H.Side}){
                D=D.GetSafeNormal2D();if(D.IsNearlyZero())continue;
                const auto End=Top+D*(Drop*1.75);
                const double Span=FMath::Abs((End-H.Center)|H.Facing);
                const double Across=(End-H.Center)|H.Side;
                double Score=FMath::Abs(Offset)*7.+FMath::Max(0.,Span-H.Half+350.)+FMath::Abs(Across-H.Width*.5-100.);
                if(Score>=Best||Across<161.)continue;
                const auto Land=End+D*135.-Up*Drop;
                const double Along=FMath::Clamp(H.Along(Land),-H.Half+170.,H.Half-170.);
                const auto Goal=H.At(Along,H.Width*.5+107.);
                if(!PassageClear(Top,Land+D*124.,128.)||!PassageClear(Land,Goal,117.))continue;
                if(FVector::Dist2D(Land,Goal)>16000.)continue;
                bool Free=true;
                for(double L:{25.,202.,415.,606.}){
                    const auto Q=Top+D*L;
                    if(Graph.Driving.Occupied(FVector2D(Q),Q.Z,132.,187.)||
                       FMath::Abs(Q.Z-Ground(FVector2D(Q)))>125.){Free=false;break;}
                }
                if(!Free)continue;
                P=Top;Down=D;Best=Score;
            }
        }
        if(Best==DBL_MAX)return false;
        for(const auto& E:Net.Access)if(FVector::Dist2D(E.Value.Entrance,P)<270.)return E.Value.Station==Id;
        const auto W=FVector::CrossProduct(Up,Down);
        const double Drop=P.Z-H.Center.Z;
        const int32 N=FMath::Max(2,FMath::CeilToInt(Drop/16.5));
        const double Gap=Drop/N,Pitch=1.75*Gap;
        const auto Foot=P+Down*(N*Pitch)-Up*Drop;
        Net.Access.Add(Stop.Id,{P,Foot,-Down,Stop.Name,Id});
        Net.Aperture(P,Foot,W*115.,W*115.,-42.,326.);
        Net.Floor(P,Foot,115.);
        const FLinearColor Tile(.295f,.31f,.316f),Concrete(.225f,.245f,.26f),
            Line(.846f,.582f,.074f),Steel(.378f,.409f,.43f),Lamp(.81f,.89f,.83f),Teal(.036f,.225f,.26f);
        // Continuous walkable slope behind the individual visual treads.
        Panel(Batch.Concrete,P-W*113.,Foot-W*113.,Foot+W*113.,P+W*113.,Concrete);
        for(int32 K=0;K<N;++K){
            const auto A=P+(Down*Pitch-Up*Gap)*K+Up*.75,B=A+Down*Pitch;
            Panel(Batch.Trim,A-W*112.,B-W*112.,B+W*112.,A+W*112.,Tile);
            Panel(Batch.Trim,B-W*112.,B-W*112.-Up*Gap,B+W*112.-Up*Gap,B+W*112.,Concrete);
            Beam(Batch.Trim,B-Down*3.,B,W*112.,.61,(K<2||K>=N-2)?Line:Steel);
        }
        for(double S:{-1.,1.}){
            const auto Side=W*(S*115.);
            const double Mouth=FMath::Min(1.,224./Drop);
            const auto Turn=FMath::Lerp(P,Foot,Mouth);
            // Low cheeks at the glass street canopy rise into a full-height
            // retaining wall only once the stair is below street grade.
            const auto Cap0=P+Side+Up*89.,Cap1=Turn+Side+Up*313.;
            const auto Bottom0=P+Side-Up*31.,Bottom1=Turn+Side-Up*31.;
            Panel(Batch.Barrier,Bottom0-W*5.,Bottom1-W*5.,Cap1-W*5.,Cap0-W*5.,Concrete);
            Panel(Batch.Barrier,Bottom1+W*5.,Bottom0+W*5.,Cap0+W*5.,Cap1+W*5.,Concrete);
            Panel(Batch.Trim,Cap0-W*5.,Cap1-W*5.,Cap1+W*5.,Cap0+W*5.,Steel);
            Panel(Batch.Barrier,Bottom0+W*5.,Bottom0-W*5.,Cap0-W*5.,Cap0+W*5.,Concrete);
            Beam(Batch.Barrier,Bottom1,Foot+Side-Up*31.,W*5.,344.,Concrete,true);
            Beam(Batch.Trim,P+Side*.91+Up*89.,Foot+Side*.91+Up*89.,W*3.,6.,Steel,true);
            Beam(Batch.Trim,P+Side*.95+Up*136.,Foot+Side*.95+Up*136.,W*1.,13.,Teal);
        }
        const auto Cover=FMath::Lerp(P,Foot,FMath::Min(1.,330./Drop));
        if(Drop>331.)Beam(Batch.Barrier,Cover+Up*298.,Foot+Up*298.,W*121.,19.,Tile,true);
        for(double Ht=390.;Ht<Drop;Ht+=303.){
            const auto Light=FMath::Lerp(P,Foot,Ht/Drop)+Up*290.;
            Beam(Batch.Trim,Light-Down*7.,Light+Down*7.,W*55.,6.,Lamp,true);
        }
        const auto Landing=Foot+Down*135.;
        Net.Floor(Foot,Landing+Down*127.,130.);
        const double To=FMath::Clamp(H.Along(Landing),-H.Half+170.,H.Half-170.);
        const auto Goal=H.At(To,H.Width*.5+107.);
        AccessRuns.Add(Id,FAccessRun{P,Foot,Landing,Goal});
        Beam(Batch.Concrete,Foot-Up*27.,Landing+Down*124.-Up*27.,W*128.,27.,Tile,true);
        Beam(Batch.Barrier,Foot+Up*298.,Landing+Down*124.+Up*298.,W*130.,19.,Tile,true);
        const auto Delta=Goal-Landing;
        const double Dist=Delta.Size2D();
        if(Dist>27.){
            const auto Axis=Delta.GetSafeNormal2D(),Lateral=FVector::CrossProduct(Up,Axis);
            const auto A=Landing+Up*.55,B=Goal+Up*.55;
            Beam(Batch.Concrete,A-Up*26.,B-Up*26.,Lateral*114.,26.,Tile,true);
            Beam(Batch.Barrier,A+Up*299.,B+Up*299.,Lateral*117.,18.,Concrete,true);
            Net.Aperture(A,B,Lateral*114.,Lateral*114.,-29.,316.);
            Net.Floor(A,B,116.);
            if(Dist>245.){
                for(double S:{-1.,1.}){
                    const auto J=Lateral*(S*115.);
                    const auto Return=A+Axis*FMath::Min(128.,Dist*.29);
                    const auto Entry=B-Axis*FMath::Min(96.,Dist*.23);
                    Beam(Batch.Barrier,Return+J,Entry+J,Lateral*4.,299.,Concrete,true);
                    Beam(Batch.Trim,Return+J*.96+Up*151.,Entry+J*.96+Up*151.,Lateral*1.,15.,Teal);
                }
                for(double D=165.;D<Dist-130.;D+=413.){
                    const auto Light=A+Axis*D+Up*291.;
                    Beam(Batch.Trim,Light-Axis*51.,Light+Axis*51.,Lateral*9.,7.,Lamp,true);
                }
            }
        }
        return true;
    }
    template<class Flush> void Stations(NRRoadRuntime::FBatch& Batch,Flush FlushBatch){
        using namespace NRTransportRail;
        auto& Net=Graph.Railway;
        TArray<const FStop*> Stops;
        for(const auto& Pair:Graph.TramTiles)for(const auto& Stop:Pair.Value.Stops)Stops.Add(&Stop);
        Stops.Sort([](const FStop& A,const FStop& B){return A.Entry==B.Entry?A.Id<B.Id:!A.Entry;});
        TMultiMap<FString,int32> ByStation;
        TMap<int32,const FStop*> Roots;
        TSet<int32> Served;
        TSet<FString> Admitted;
        for(const auto* Row:Stops){
            const auto& S=*Row;
            if(Admitted.Contains(S.Id))continue;
            Admitted.Add(S.Id);
            const auto From=S.HasAnchor?S.Anchor:S.Point;
            int32 Target=INDEX_NONE;
            // A common parent can include an elevated line, two metro levels
            // and entrances with no grade. Only an entrance can reuse a parent.
            if(S.Entry&&!S.Parent.IsEmpty()){
                double Best=DBL_MAX;
                for(auto It=ByStation.CreateConstKeyIterator(S.Parent);It;++It){
                    const auto& Candidate=Net.Platforms[It.Value()];
                    if(Candidate.Tram!=S.Tram||(S.Grade<0&&S.Grade!=Candidate.Grade))continue;
                    const FVector Request(From,0.);
                    const double Distance=FVector::Dist2D(Candidate.At(Candidate.Along(Request)),Request);
                    if(Distance<Best&&Distance<16200.){Best=Distance;Target=It.Value();}
                }
            }
            if(Target==INDEX_NONE){
                FPin Pin;
                const double Radius=S.Entry?16200.:S.HasAnchor?2900.:9300.;
                if(!Net.Nearest(From,Radius,Pin,FVector2D::ZeroVector,S.Tram?1:0,S.Metro?1:-1,DBL_MAX,S.Grade<0?S.Grade:-100,
                    S.Grade<0||S.Entry?1:-1,S.Grade<0))continue;
                const int32 TrackLevel=Net.Spans[Pin.Index].Grade;
                if(!Pin.Tunnel){
                    if(S.Entry||Pin.Distance>7400.)continue;
                    FPlatform H;H.Track=Pin.P;H.Facing=Pin.Heading.GetSafeNormal2D();
                    H.Name=S.Name;H.Key=S.Id;H.Tram=S.Tram;H.Side=FVector::CrossProduct(FVector::UpVector,H.Facing);
                    if(((FVector(S.Point,0.)-Pin.P)|H.Side)<0.)H.Side=-H.Side;
                    H.Half=S.Tram?1020.:2640.;H.Width=S.Tram?192.:280.;H.Center=Pin.P+H.Side*(S.Tram?236.:301.)+FVector::UpVector*(S.Tram?21.:95.);
                    if(!Net.Platforms.ContainsByPredicate([&](const auto& Other){
                        return !Other.Underground&&Other.Tram==H.Tram&&FVector::Dist2D(Other.Track,H.Track)<(S.Tram?2230.:5110.)&&FMath::Abs(Other.Track.Z-H.Track.Z)<160.;
                    }))Net.Platforms.Add(MoveTemp(H));
                    continue;
                }
                if(Pin.P.Z>Ground(FVector2D(Pin.P))-398.)continue;
                for(int32 K=0;K<Net.Platforms.Num();++K){
                    const auto& H=Net.Platforms[K];
                    const auto D=Pin.P-H.Track;
                    if(!H.Underground||H.Grade!=TrackLevel||H.Tram!=S.Tram||FMath::Abs(D.Z)>155.||FMath::Abs(D|H.Side)>176.||
                        FMath::Abs(D|H.Facing)>H.Half+1375.||FMath::Abs(Pin.Heading|H.Facing)<.83)continue;
                    Target=K;break;
                }
                if(Target==INDEX_NONE){
                    FPlatform H;H.Name=S.Name;H.Key=S.Id;H.Track=Pin.P;H.Underground=true;H.Tram=S.Tram;H.Grade=TrackLevel;
                    H.Facing=Pin.Heading.GetSafeNormal2D();
                    H.Side=FVector::CrossProduct(FVector::UpVector,H.Facing);
                    if(((FVector(S.Point,0.)-Pin.P)|H.Side)<0.){H.Side=-H.Side;H.Facing=-H.Facing;}
                    // Prefer the outside of a double track even if the map
                    // marker is in the four-foot or between running lines.
                    FPin Mate;
                    if(Net.Nearest(FVector2D(H.Track+H.Side*410.),289.,Mate,FVector2D(H.Facing),0,-1,H.Track.Z)&&
                        FMath::Abs(Mate.P.Z-H.Track.Z)<200.&&FVector::Dist2D(Mate.P,H.Track)>200.){
                        H.Side=-H.Side;H.Facing=-H.Facing;
                    }
                    H.Half=Pin.Metro?4370.:5620.;H.Width=345.;
                    if(!FitStation(H,Pin))continue;
                    Target=Net.Platforms.Add(H);
                    // Fit the ceiling after the access ramps are known.
                    FBox2D Area(ForceInit);
                    for(const auto& R:H.Curve)Area+=FVector2D(R.Center-R.Out*(TrainClear+H.Width*.5));
                    const auto Bounds=Area.ExpandBy(320.);
                    const auto Lo=Net.Bin(Bounds.Min),Hi=Net.Bin(Bounds.Max);
                    for(int32 X=Lo.X;X<=Hi.X;++X)for(int32 Y=Lo.Y;Y<=Hi.Y;++Y)
                        PlatformBins.FindOrAdd(FIntPoint(X,Y)).Add(Target);
                }
                if(!S.Parent.IsEmpty())ByStation.AddUnique(S.Parent,Target);
            }
            if(S.Entry){
                if(Steps(S,Target,Batch)){Served.Add(Target);Net.Managed.Add(S.Id);}
            }else{Net.Managed.Add(S.Id);Roots.Add(Target,&S);}
            if(Batch.Count()>73500)FlushBatch();
        }
        for(const auto& I:Roots)if(!Served.Contains(I.Key)){
            if(!Steps(*I.Value,I.Key,Batch))Net.Managed.Remove(I.Value->Id);
            if(Batch.Count()>73500)FlushBatch();
        }
        for(const auto& H:Net.Platforms)if(H.Underground){
            Concourse(H,Batch);if(Batch.Count()>73500)FlushBatch();
        }
    }
    void GapHardware(const FStation& A,const FStation& B,double Gauge,bool Live,double Height,NRRoadRuntime::FBatch& Batch){
        using NRRoadRuntime::Beam;
        if(A.Embedded)return;
        const auto F=(B.Head-A.Head).GetSafeNormal2D(),Up=FVector::UpVector,W=FVector::CrossProduct(Up,F);
        if(!A.Flush&&!B.Flush){
            const int32 Count=FMath::Max(1,FMath::RoundToInt(FVector::Dist2D(A.Head,B.Head)/63.));
            for(int32 K=0;K<Count;++K){
                const auto T=FMath::Lerp(A.Head,B.Head,(K+.5)/Count)-Up*17.;
                Beam(Batch.Trim,T-F*10.,T+F*10.,W*(Gauge+30.),5.2,FLinearColor(.186f,.137f,.095f),true);
            }
        }
        if(Live)for(double Z:{Height,Height+43.})
            Beam(Batch.Trim,A.Head+Up*Z,B.Head+Up*Z,W*1.06,1.1,FLinearColor(.129f,.135f,.14f));
    }
