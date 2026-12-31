// The atlas and the small radar query the same spatial index. DrawHUD
// never opens a road file or walks a regional JSON array to draw a frame.
struct FNRMapRoadIndex {
    static constexpr double CellSize=9200.;
    static FIntPoint Cell(FVector2D P){return {FMath::FloorToInt32(P.X/CellSize),FMath::FloorToInt32(P.Y/CellSize)};}
    struct FPage {
        TArray<FNRMapStroke> Lines;
        TMap<FIntPoint,TArray<int32>> Buckets;
        TArray<uint32> Seen;
        TWeakPtr<FJsonValue> First,Last;
        int32 Index=0,Count=0;
        uint32 Stamp=0;
        FBox2D Box=FBox2D(ForceInit);
        void Append(FVector2D A,FVector2D B,FNRMapStroke Style){
            const double Length=(A-B).Size();
            if(!FMath::IsFinite(Length)||Length<4.||Length>520000.)return;
            Style.Line=FVector4(A.X,A.Y,B.X,B.Y);
            const int32 K=Lines.Add(Style);
            Seen.Add(0);Box+=A;Box+=B;
            const int32 Steps=FMath::Max(1,FMath::CeilToInt(Length/(.45*CellSize)));
            auto Prev=Cell(A);
            Buckets.FindOrAdd(Prev).Add(K);
            for(int32 I=1;I<=Steps;++I){
                const auto N=Cell(FMath::Lerp(A,B,double(I)/Steps));
                if(N!=Prev){Buckets.FindOrAdd(N).Add(K);Prev=N;}
            }
        }
        template<typename Consumer>
        void Gather(FVector2D Centre,double Radius,Consumer&& Emit){
            if(Lines.IsEmpty()||!Box.ExpandBy(Radius).IsInsideOrOn(Centre))return;
            auto Visit=[&](int32 IndexInPage){
                const auto& Item=Lines[IndexInPage];
                const auto& P=Item.Line;
                NRHUDMath::P A{P.Y-Centre.Y,Centre.X-P.X},B{P.W-Centre.Y,Centre.X-P.Z};
                if(!NRHUDMath::Clip(A,B,Radius))return;
                auto Hit=Item;
                Hit.Line=FVector4(A.x,A.y,B.x,B.y);
                Emit(Hit);
            };
            const auto Reach=FVector2D(Radius+CellSize*.5,Radius+CellSize*.5);
            const auto A=Cell(Centre-Reach),B=Cell(Centre+Reach);
            if((B.X-A.X+1)*(B.Y-A.Y+1)>Buckets.Num()*2){
                for(int32 I=0;I<Lines.Num();++I)Visit(I);
                return;
            }
            if(++Stamp==0){for(auto& V:Seen)V=0;++Stamp;}
            for(int32 Y=A.Y;Y<=B.Y;++Y)for(int32 X=A.X;X<=B.X;++X)
                if(const auto* Cells=Buckets.Find(FIntPoint(X,Y)))for(const int32 I:*Cells){
                    if(Seen[I]==Stamp)continue;
                    Seen[I]=Stamp;Visit(I);
                }
        }
    };
    struct FLoaded {
        FString File;
        TArray<FNRMapStroke> Lines;
        bool Ready=false;
    };
    int32 OriginX=INDEX_NONE,OriginY=INDEX_NONE;
    TMap<int32,FPage> Local;
    FPage Earth,Pending,Infrastructure,Building;
    FPage Hydro;
    uint64 HydroKey=MAX_uint64;
    int32 HydroCursor=0;
    uint64 InfrastructureKey=0;
    int32 BoreIndex=0,BorePoint=1,TrackIndex=0;
    bool Refreshing=false;
    static void ReadReference(const FJsonObject& Object,FNRMapStroke& Style){
        FString Value;
        if(!Object.TryGetStringField(TEXT("roadRef"),Value)&&!Object.TryGetStringField(TEXT("ref"),Value))return;
        if(Value.IsEmpty()||Value.Len()>16)return;
        bool Digit=false;
        for(const auto Ch:Value){
            if(Ch<32||(Ch>=127&&Ch<=159)||(Ch>=0x202a&&Ch<=0x202e)||(Ch>=0x2066&&Ch<=0x2069))return;
            Digit|=Ch>='0'&&Ch<='9';
        }
        if(Digit)Style.Reference=MoveTemp(Value);
    }
    TFuture<FLoaded> Fetch;
    FLoaded Loading;
    FString WantedFile,ResultFile;
    double Retry=0.;
    int32 Cursor=0;

    // Pool jobs capture file names only. Cesium/world coordinate conversion
    // stays on the game thread in small slices once the immutable data arrives.
    static FLoaded Read(const FString& File){
        FLoaded Data;Data.File=File;
        const int64 Bytes=IFileManager::Get().FileSize(*File);
        if(Bytes<1||Bytes>=24ll*1024*1024)return Data;
        FString Text;TSharedPtr<FJsonObject> Doc;const TArray<TSharedPtr<FJsonValue>>* Edges=nullptr;
        if(!FFileHelper::LoadFileToString(Text,*File)||
           !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),Doc)||!Doc.IsValid()||
           !Doc->TryGetArrayField(TEXT("edges"),Edges)||!Edges)return Data;
        int32 N=0;
        for(const auto& Edge:*Edges){
            if(++N>30000||Data.Lines.Num()>=18000)break;
            const TSharedPtr<FJsonObject>* Obj=nullptr;const TArray<TSharedPtr<FJsonValue>>* Shape=nullptr;
            if(!Edge||!Edge->TryGetObject(Obj)||!Obj||!Obj->IsValid()||
               !(*Obj)->TryGetArrayField(TEXT("shape"),Shape)||!Shape)continue;
            double Width=0.,Level=0.;bool Bridge=false,Tunnel=false;
            (*Obj)->TryGetBoolField(TEXT("bridge"),Bridge);
            (*Obj)->TryGetBoolField(TEXT("tunnel"),Tunnel);
            FNRMapStroke Style;
            ReadReference(**Obj,Style);
            if((*Obj)->TryGetNumberField(TEXT("width"),Width)&&FMath::IsFinite(Width)&&Width>=1.&&Width<=42.)
                Style.Width=float(Width);
            if(!(*Obj)->TryGetNumberField(TEXT("level"),Level))(*Obj)->TryGetNumberField(TEXT("layer"),Level);
            if(!FMath::IsFinite(Level))Level=0.;
            Style.Grade=Tunnel?int8(-1):Bridge?int8(FMath::Clamp(Level,1.,5.)):int8(FMath::Clamp(Level,-5.,5.));
            FVector2D Previous=FVector2D::ZeroVector;
            bool Valid=false;
            for(const auto& P:*Shape){
                if(Data.Lines.Num()>=18000)break;
                const TArray<TSharedPtr<FJsonValue>>* XY=nullptr;
                double Lat=0.,Lon=0.;
                if(!P||!P->TryGetArray(XY)||!XY||XY->Num()!=2||
                   !(*XY)[0]->TryGetNumber(Lon)||!(*XY)[1]->TryGetNumber(Lat)||!NRReality::ValidLocation(Lat,Lon)){
                    Valid=false;continue;
                }
                if(Valid){
                    Style.Line=FVector4(Previous.X,Previous.Y,Lat,Lon);Data.Lines.Add(Style);
                }
                Previous={Lat,Lon};Valid=true;
            }
        }
        Data.Ready=true;return Data;
    }
    void AdvanceEarth(const ANRGameMode& Game,double Limit){
        if(Fetch.IsValid()&&Fetch.IsReady()){
            auto Data=Fetch.Get();
            Fetch=TFuture<FLoaded>();
            if(Data.File==WantedFile&&Data.Ready){
                Loading=MoveTemp(Data);Pending=FPage{};Cursor=0;
            }
        }
        if(Loading.Ready){
            while(Cursor<Loading.Lines.Num()){
                if(!(Cursor%12)&&FPlatformTime::Seconds()>Limit)return;
                const auto& Style=Loading.Lines[Cursor++];
                const auto& P=Style.Line;
                FVector A,B;
                if(Game.LocalPosition({P.X,P.Y},A)&&Game.LocalPosition({P.Z,P.W},B))
                    Pending.Append(FVector2D(A),FVector2D(B),Style);
            }
            if(Loading.File==WantedFile){Earth=MoveTemp(Pending);ResultFile=Loading.File;}
            Loading=FLoaded{};
        }
        const double Now=FPlatformTime::Seconds();
        if(!Fetch.IsValid()&&!WantedFile.IsEmpty()&&Now>=Retry){
            const auto File=WantedFile;Retry=Now+(File==ResultFile?12.:3.5);
            Fetch=Async(EAsyncExecution::ThreadPool,[File]{return Read(File);});
        }
    }
};

void ANRGameMode::AdvanceMapRoads(bool Expanded){
    if(!MapRoadIndex)MapRoadIndex=MakeShared<FNRMapRoadIndex>();
    auto& Index=*MapRoadIndex;
    const double Limit=FPlatformTime::Seconds()+(Expanded?.00082:.00034);
    if(bEarthPreview){Index.AdvanceEarth(*this,Limit);return;}
    if(CenterX!=Index.OriginX||CenterY!=Index.OriginY){
        Index.Infrastructure=FNRMapRoadIndex::FPage{};Index.Building=FNRMapRoadIndex::FPage{};
        Index.InfrastructureKey=0;Index.Refreshing=false;
        Index.Hydro=FNRMapRoadIndex::FPage{};Index.HydroKey=MAX_uint64;
        Index.Local.Reset();Index.OriginX=CenterX;Index.OriginY=CenterY;
    }
    if(Index.HydroKey!=RoadFixturePageSerial){
        Index.HydroKey=RoadFixturePageSerial;Index.HydroCursor=0;Index.Hydro=FNRMapRoadIndex::FPage{};
    }
    const int32 HydroEnd=FMath::Min(Index.HydroCursor+(Expanded?760:260),RoadFixtureRows.Num());
    for(;Index.HydroCursor<HydroEnd;++Index.HydroCursor){
        const auto& HydroRow=RoadFixtureRows[Index.HydroCursor];
        if(HydroRow.Kind!=NRRoadFixture::Kind::StreetContext||(HydroRow.Use!=TEXT("dam")&&HydroRow.Use!=TEXT("weir")))continue;
        FNRMapStroke Crest;Crest.Dam=true;Crest.Width=float(FMath::Clamp(HydroRow.MappedHeight,1.,12.));
        for(int32 I=1;I<HydroRow.Shape.Num();++I){
            FVector A,B;
            if(LocalPosition(HydroRow.Shape[I-1],A)&&LocalPosition(HydroRow.Shape[I],B))Index.Hydro.Append(FVector2D(A),FVector2D(B),Crest);
        }
    }
    // Publish atlas/radar structures as a unit after the corridor revision
    // arrives. Inferred tunnels have no raw negative layer to read.
    if(Index.InfrastructureKey!=MapStructureSerial){
        Index.Building=FNRMapRoadIndex::FPage{};Index.InfrastructureKey=MapStructureSerial;
        Index.BoreIndex=Index.TrackIndex=0;Index.BorePoint=1;Index.Refreshing=true;
    }
    if(Index.Refreshing){
        const auto& Paths=CorridorGraph.Bores;
        const auto& Tracks=CorridorGraph.RailCovers;
        int32 Budget=Expanded?540:170;
        while(Index.BoreIndex<int32(Paths.size())&&Budget-->0){
            const auto& Way=Paths[Index.BoreIndex];
            if(!Way.inferred||Index.BorePoint>=int32(Way.points.size())){
                ++Index.BoreIndex;Index.BorePoint=1;continue;
            }
            const auto& A=Way.points[Index.BorePoint-1];const auto& B=Way.points[Index.BorePoint++];
            FNRMapStroke Stroke;
            Stroke.Grade=-1;Stroke.Width=float(Way.width*.01);Stroke.OneWay=Way.oneWay;
            Index.Building.Append({A.x,A.y},{B.x,B.y},Stroke);
        }
        while(Index.TrackIndex<Tracks.Num()&&Budget-->0){
            const auto& Track=Tracks[Index.TrackIndex++];
            FNRMapStroke Stroke;Stroke.Rail=true;Stroke.Width=1.5f;
            Index.Building.Append(Track.A,Track.B,Stroke);
        }
        if(Index.BoreIndex>=int32(Paths.size())&&Index.TrackIndex>=Tracks.Num()){
            Index.Infrastructure=MoveTemp(Index.Building);Index.Refreshing=false;
        }
    }
    for(auto It=Index.Local.CreateIterator();It;++It)
        if(!ObjectTiles.Contains(It.Key()))It.RemoveCurrent();
    // Share the frame allowance fairly among incoming pages: a large lot
    // must not hide the first streets on the next page.
    TArray<int32,TInlineAllocator<32>> Pending;
    for(const auto& Pair:ObjectTiles){
        const auto& Rows=Pair.Value.RoadsInUse();
        if(Rows.IsEmpty()){Index.Local.Remove(Pair.Key);continue;}
        auto& Page=Index.Local.FindOrAdd(Pair.Key);
        if(Page.Count!=Rows.Num()||Page.First.Pin()!=Rows[0]||Page.Last.Pin()!=Rows.Last()){
            Page=FNRMapRoadIndex::FPage{};
            Page.Count=Rows.Num();Page.First=Rows[0];Page.Last=Rows.Last();
        }
        if(Page.Index<Rows.Num())Pending.Add(Pair.Key);
    }
    int32 Work=0;
    while(!Pending.IsEmpty()&&FPlatformTime::Seconds()<Limit){
        Index.Cursor%=Pending.Num();
        const int32 Key=Pending[Index.Cursor];
        const auto& Rows=ObjectTiles.FindChecked(Key).RoadsInUse();
        auto& Page=Index.Local.FindChecked(Key);
        const int32 End=FMath::Min(Page.Index+18,Rows.Num());
        while(Page.Index<End){
            const auto& Entry=Rows[Page.Index++];
            NRRoadRuntime::FSpan R;
            const TSharedPtr<FJsonObject>* Row=nullptr;
            if(!Entry||!Entry->TryGetObject(Row)||!Row||!Row->IsValid())continue;
            FNRMapStroke Style;
            FNRMapRoadIndex::ReadReference(**Row,Style);
            bool Underground=false;FString Form;double SignedLayer=0.;
            (*Row)->TryGetBoolField(TEXT("tunnel"),Underground);
            (*Row)->TryGetStringField(TEXT("structure"),Form);
            if(!(*Row)->TryGetNumberField(TEXT("level"),SignedLayer))(*Row)->TryGetNumberField(TEXT("layer"),SignedLayer);
            Underground|=Form==TEXT("tunnel")||(FMath::IsFinite(SignedLayer)&&SignedLayer<0.);
            if(!R.Read(Entry)){
                // The map requires a centreline, not a fitted pair of portals.
                if(!Underground&&((*Row)->HasField(TEXT("width"))||!Form.IsEmpty()||SignedLayer!=0.))continue;
                const auto* A=(*Row)->Values.Find(TEXT("a"));const auto* B=(*Row)->Values.Find(TEXT("b"));
                double WidthM=0.;
                if((*Row)->TryGetNumberField(TEXT("width"),WidthM)&&WidthM>=1.&&WidthM<=42.)Style.Width=float(WidthM);
                Style.Grade=Underground?-1:0;
                if(A&&B&&Point(*A,R.A)&&Point(*B,R.B))Page.Append(R.A,R.B,Style);
                continue;
            }
            Style.Width=float(R.Width);
            Style.Grade=(R.Tube||Underground)?-1:R.Deck?int8(FMath::Clamp(R.Grade,1,5)):0;
            Style.Express=R.Fast;Style.Pedestrian=R.NonMotor||R.Sidewalk||R.Foot||R.Steps;
            Style.Motor=!Style.Pedestrian&&!R.Tube;Style.OneWay=R.OneWay;Style.Lanes=uint8(R.DeckLanes);
            Page.Append(R.A,R.B,Style);
        }
        if(Page.Index==Page.Count)Pending.RemoveAtSwap(Index.Cursor,1,EAllowShrinking::No);
        else ++Index.Cursor;
        if(++Work>=60)break;
    }
}

void ANRGameMode::MiniRoads(const FVector& Center,double Radius,TArray<FNRMapStroke>& Out)const{
    Out.Reset();
    if(!MapRoadIndex||!GroundGameplayReady())return;
    auto& Index=*MapRoadIndex;
    const bool Radar=Radius<37000.;
    const int32 MaxLines=Radar?1750:3800;
    const double Inv=1./FMath::Max(1.,Radius*Radius);
    const auto Rank=[&](const FNRMapStroke& S){
        const auto& L=S.Line;
        const double X=L.Z-L.X,Y=L.W-L.Y;
        const double T=FMath::Clamp(-(L.X*X+L.Y*Y)/FMath::Max(1.,X*X+Y*Y),0.,1.);
        return (FMath::Square(L.X+T*X)+FMath::Square(L.Y+T*Y))*Inv-.0068*S.Priority();
    };
    auto Weaker=[&](const FNRMapStroke& A,const FNRMapStroke& B){return Rank(A)>Rank(B);};
    bool Heap=false;
    auto Emit=[&](FNRMapStroke Stroke){
        if(Stroke.Pedestrian&&Radius>98500.)return;
        if(Out.Num()<MaxLines){Out.Add(Stroke);return;}
        // Build the bounded heap only if this viewport actually overflows.
        if(!Heap){Out.Heapify(Weaker);Heap=true;}
        if(!Weaker(Out[0],Stroke))return;
        FNRMapStroke Discard;Out.HeapPop(Discard,Weaker,EAllowShrinking::No);
        Out.HeapPush(Stroke,Weaker);
    };
    if(bEarthPreview){
        const auto LL=GeographicPosition(Center),Grid=Mercator(LL.X,LL.Y);
        const auto File=FPaths::Combine(WorldDir(),TEXT("overture-vectors-v3"),FString::Printf(
            TEXT("14-%d-%d.json.traffic.json"),int32(Grid.X),int32(Grid.Y)));
        if(File!=Index.WantedFile){
            Index.WantedFile=File;Index.Retry=0.;
            if(Index.Loading.File!=File)Index.Loading=FNRMapRoadIndex::FLoaded{};
        }
        Index.Earth.Gather(FVector2D(Center),Radius,Emit);
    }else{
        for(auto& Each:Index.Local)Each.Value.Gather(FVector2D(Center),Radius,Emit);
        Index.Infrastructure.Gather(FVector2D(Center),Radius,Emit);
        Index.Hydro.Gather(FVector2D(Center),Radius,Emit);
    }
    // Paint lower decks first after spatial selection.
    Out.Sort([](const FNRMapStroke& A,const FNRMapStroke& B){
        if(A.Dam!=B.Dam)return A.Dam;
        if(A.Rail!=B.Rail)return !A.Rail;
        if(A.Tunnel()!=B.Tunnel())return !A.Tunnel();
        if(A.Grade!=B.Grade)return A.Grade<B.Grade;
        return A.Width<B.Width;
    });
}
bool ANRGameMode::TryBusLane(const FVector& At,const FVector& Heading,int32 Side,FVector& Out)const{
    if(Heading.IsNearlyZero()||!FMath::IsFinite(At.X)||!FMath::IsFinite(At.Y))return false;
    TArray<FNRMapStroke> Candidates;MiniRoads(At,1050.,Candidates);
    double Best=980.;bool Found=false;
    for(const auto& R:Candidates){
        if(!R.Motor||R.Tunnel()||R.Width<3.05||R.Width>25.)continue;
        const FVector A(-R.Line.Y,R.Line.X,0.),B(-R.Line.W,R.Line.Z,0.);
        const FVector D=B-A;const double L=D.Size2D();if(L<25.)continue;
        const double Dot=FVector::DotProduct(D/L,Heading);
        if(FMath::Abs(Dot)<.92||(R.OneWay&&Dot<.92))continue;
        const double T=FMath::Clamp(-FVector::DotProduct(A,D)/(L*L),0.,1.);
        const FVector Base=A+D*T;if(Base.Size2D()>340.)continue;
        const int32 Count=R.Lanes?R.Lanes:R.OneWay?1:2;
        if(Count<1||(!R.OneWay&&(Count<2||Count%2)))continue;
        const double LaneWidth=R.Width*100./Count;
        if(LaneWidth<270.)continue;
        const FVector Right(-Heading.Y,Heading.X,0.);
        const FVector Shift=Base+Right*(Side*(R.Width*50.-LaneWidth*.5));
        const double Score=Shift.Size2D()+Base.Size2D()*.25;
        if(Score>=Best)continue;
        Best=Score;Out=At+Shift;Found=true;
    }
    return Found;
}
