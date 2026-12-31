// Keep the signed source axes for a whole map window, independent of camera
// distance and of the rolling near-field fixture renderer.
namespace NRTransportRail {
template<class FProject>
static bool LoadTile(const FString& Path, const FString& Receipt, FIntPoint Tile,
                     FVector2D Centre, double Range, FProject Project, FSourceTile& Out) {
    const auto Doc=NRStreetPages::SignedDoc(Path,Receipt);
    const TSharedPtr<FJsonObject>* Scope=nullptr;
    const TArray<TSharedPtr<FJsonValue>>* Rows=nullptr;
    double Schema=0.,X=0.,Y=0.,Z=0.;
    FString Source;
    if (!Doc || !Doc->TryGetNumberField(TEXT("schema"),Schema) || Schema!=1. ||
        !Doc->TryGetObjectField(TEXT("tile"),Scope) || !Scope || !Scope->IsValid() ||
        !(*Scope)->TryGetNumberField(TEXT("z"),Z) || Z!=14. ||
        !(*Scope)->TryGetNumberField(TEXT("x"),X) || X!=Tile.X ||
        !(*Scope)->TryGetNumberField(TEXT("y"),Y) || Y!=Tile.Y ||
        !Doc->TryGetStringField(TEXT("source"),Source) || Source.IsEmpty() || Source.Len()>240 ||
        !Doc->TryGetArrayField(TEXT("fixtures"),Rows) || !Rows || Rows->Num()>NRRoadFixture::FileMaxRows) return false;
    TArray<TSharedPtr<FJsonValue>> Paged;
    bool Complete=true;
    if(NRStreetPages::Select(Path,Doc,TEXT("fixtures"),Tile,Centre,Range,Paged,&Complete)){
        if(!Complete)return false; // Keep the previously published track until the complete page set arrives.
        Rows=&Paged;
    }
    for (const auto& Value:*Rows) {
        const TSharedPtr<FJsonObject>* O=nullptr;
        const TArray<TSharedPtr<FJsonValue>>* Shape=nullptr;
        double Grade=0.,Gauge=1435.;
        bool Segregated=false,Wire=false;
        FString Kind,Mode;
        if (!Value || !Value->TryGetObject(O) || !O || !O->IsValid()) continue;
        const auto& J=**O;
        if(J.TryGetStringField(TEXT("kind"),Kind)&&Kind==TEXT("guide-board")){
            FString Use;
            if(!J.TryGetStringField(TEXT("use"),Use)||
               !(Use==TEXT("transit:metro")||Use==TEXT("transit:rail")||Use==TEXT("transit:entrance")||Use==TEXT("transit:tram")||Use==TEXT("transit:lrt"))||
               !J.TryGetArrayField(TEXT("shape"),Shape)||!Shape||Shape->IsEmpty()||Out.Stops.Num()>=1536)continue;
            FStop Stop;Stop.Tram=Use==TEXT("transit:tram")||Use==TEXT("transit:lrt");Stop.Entry=Use==TEXT("transit:entrance");Stop.Metro=Stop.Entry||Use==TEXT("transit:metro");
            auto Position=[&](const TArray<TSharedPtr<FJsonValue>>* Pair,FVector2D& P){
                double X0,Y0;
                return Pair&&Pair->Num()==2&&(*Pair)[0]&&(*Pair)[1]&&(*Pair)[0]->TryGetNumber(X0)&&
                       (*Pair)[1]->TryGetNumber(Y0)&&FMath::IsFinite(X0)&&FMath::IsFinite(Y0)&&FMath::Abs(X0)<=180.&&
                       FMath::Abs(Y0)<=85.1&&Project(FVector2D(Y0,X0),P);
            };
            const TArray<TSharedPtr<FJsonValue>>* Pair=nullptr;
            if(!(*Shape)[0]||!(*Shape)[0]->TryGetArray(Pair)||!Position(Pair,Stop.Point))continue;
            if(!J.TryGetStringField(TEXT("id"),Stop.Id)||Stop.Id.Len()>160)continue;
            J.TryGetStringField(TEXT("label"),Stop.Name);Stop.Name=Stop.Name.Left(70);
            J.TryGetStringField(TEXT("stationKey"),Stop.Parent);
            Stop.HasAnchor=J.TryGetArrayField(TEXT("stationCenter"),Pair)&&Position(Pair,Stop.Anchor);
            double Axis=0.,Layer=0.;J.TryGetNumberField(TEXT("bearing"),Axis);J.TryGetNumberField(TEXT("stationLevel"),Layer);
            const TSharedPtr<FJsonObject>* Meta=nullptr;
            if(J.TryGetObjectField(TEXT("stationGeom"),Meta)&&Meta&&Meta->IsValid()){
                Stop.HasAnchor=(*Meta)->TryGetArrayField(TEXT("position"),Pair)&&Position(Pair,Stop.Anchor);
                (*Meta)->TryGetNumberField(TEXT("grade"),Layer);
            }
            Stop.Grade=FMath::IsFinite(Layer)?int32(FMath::Clamp(Layer,-8.,8.)):0;
            if(FMath::IsFinite(Axis))Stop.Out={FMath::Cos(FMath::DegreesToRadians(Axis)),FMath::Sin(FMath::DegreesToRadians(Axis))};
            Out.Stops.Add(MoveTemp(Stop));continue;
        }
        if (!J.TryGetStringField(TEXT("kind"),Kind) ||
            (Kind!=TEXT("tram-flush")&&Kind!=TEXT("railway"))||
            !J.TryGetNumberField(TEXT("grade"),Grade)||!FMath::IsFinite(Grade)||
            Grade < -8.||Grade>8.||Grade!=FMath::FloorToDouble(Grade)||
            !J.TryGetArrayField(TEXT("shape"),Shape) || !Shape || Shape->Num()<2 || Shape->Num()>256) continue;
        J.TryGetStringField(TEXT("railKind"),Mode);
        J.TryGetBoolField(TEXT("railSegregated"),Segregated);
        FTrackSource Track;
        if(!J.TryGetStringField(TEXT("id"),Track.Id)||Track.Id.IsEmpty()||Track.Id.Len()>320)continue;
        Track.Grade=int32(Grade);
        Track.Tram=Kind==TEXT("tram-flush")||Mode==TEXT("tram")||Mode==TEXT("light_rail");
        Track.Subway=Mode==TEXT("subway");
        Track.Tunnel=Grade<0.;Track.Shared=Grade==0.&&Track.Tram&&!Segregated;
        J.TryGetBoolField(TEXT("bufferA"),Track.EndA);J.TryGetBoolField(TEXT("bufferB"),Track.EndB);
        J.TryGetBoolField(TEXT("seam"),Track.Seam);J.TryGetBoolField(TEXT("covered"),Track.Covered);
        if(!J.TryGetStringField(TEXT("sourceWay"),Track.Way)){
            int32 At=Track.Id.Find(TEXT(":track:"));if(At>0)Track.Way=Track.Id.Left(At);
        }
        if(Track.Way.Len()>112)Track.Way.Reset();
        J.TryGetBoolField(TEXT("crossing"),Track.Crossing);
        double H=0.;
        if(J.TryGetNumberField(TEXT("depthM"),H)&&H>=2.&&H<=120.)Track.Depth=H*100.;
        if(J.TryGetNumberField(TEXT("heightM"),H)&&H>=3.&&H<=34.)Track.Height=100.*H;
        Track.WireHeight=Track.Tram?525.:570.;
        if(J.TryGetNumberField(TEXT("wireHeightM"),H)&&H>=3.&&H<=9.5)Track.WireHeight=100.*H;
        J.TryGetNumberField(TEXT("gaugeMM"),Gauge);
        if (!FMath::IsFinite(Gauge) || Gauge<600. || Gauge>1800.) Gauge=1435.;
        J.TryGetBoolField(TEXT("wire"),Wire);
        auto Joint=[&](const TCHAR* Key) {
            const TArray<TSharedPtr<FJsonValue>>* Pair=nullptr;
            double A=0.,B=0.;
            if (J.TryGetArrayField(Key,Pair) && Pair && Pair->Num()==2 &&
                (*Pair)[0] && (*Pair)[1] && (*Pair)[0]->TryGetNumber(A) &&
                (*Pair)[1]->TryGetNumber(B) && A*A+B*B<1.7) return FVector2D(A,B);
            return FVector2D::ZeroVector;
        };
        Track.HalfGauge=Gauge*.05;Track.Wire=Wire;
        Track.RightA=Joint(TEXT("railRightA"));Track.RightB=Joint(TEXT("railRightB"));
        bool TrackGeometryComplete=true;
        FVector2D Prev=FVector2D::ZeroVector;
        bool HavePrev=false;
        for (int32 K=0; K<Shape->Num(); ++K) {
            const auto& V=(*Shape)[K];
            const TArray<TSharedPtr<FJsonValue>>* Pair=nullptr;
            double Lon=0.,Lat=0.;
            FVector2D P;
            if (!V || !V->TryGetArray(Pair) || !Pair || Pair->Num()!=2 ||
                !(*Pair)[0] || !(*Pair)[1] || !(*Pair)[0]->TryGetNumber(Lon) ||
                !(*Pair)[1]->TryGetNumber(Lat) || !FMath::IsFinite(Lon) || !FMath::IsFinite(Lat) ||
                !Project(FVector2D(Lat,Lon),P)) { HavePrev=false;TrackGeometryComplete=false;continue; }
            if(HavePrev&&(P-Prev).SizeSquared()>FMath::Square(36000.))TrackGeometryComplete=false;
            Track.Points.Add(P);
            if (HavePrev&&Track.Shared&&Out.Lines.Num()<35000&&Grade<=1.&& (P-Prev).SizeSquared()<=FMath::Square(12000.)) {
                Out.Lines.Add({Prev,P,(P-Prev).GetSafeNormal(),
                    K==1?Joint(TEXT("railRightA")):FVector2D::ZeroVector,
                    K==Shape->Num()-1?Joint(TEXT("railRightB")):FVector2D::ZeroVector,
                    (P-Prev).Size(),Gauge*.05,true,Wire,Grade>0.});
            }

            Prev=P; HavePrev=true;
        }
        if(TrackGeometryComplete&&Track.Points.Num()==Shape->Num())Out.Tracks.Add(MoveTemp(Track));
        if(Out.Tracks.Num()>=45000)break;
    }
    Out.Receipt=Receipt;
    return true;
}

template<class FProject>
static void Gather(NRCorridorGraph::FState& Graph, FIndex& Index, const FString& Root,
                   int32 CX, int32 CY, int32 Width, FVector2D Centre, double Size, FProject Project) {
    if (CX>=0) for (int32 Sec=0; Sec<Width*Width; ++Sec) {
        const FIntPoint Tile((CX+Sec%Width-Width/2+16384)%16384,CY+Sec/Width-Width/2);
        const FString Path=FPaths::Combine(Root,TEXT("road-fixtures-v1"),
            FString::Printf(TEXT("14-%d-%d.json"),Tile.X,Tile.Y));
        auto& Cached=Graph.TramTiles.FindOrAdd(Tile);
        const FString ReceiptPath=Path+TEXT(".sha256");
        const int64 Bytes=IFileManager::Get().FileSize(*ReceiptPath);
        FString Hash;
        if (Bytes>=64 && Bytes<=128 && FFileHelper::LoadFileToString(Hash,*ReceiptPath)) {
            Hash.TrimStartAndEndInline();
            if (Hash!=Cached.Receipt) {
                FSourceTile Next;
                if (LoadTile(Path,Hash,Tile,Centre,Size*.78+380.,Project,Next)) Cached=MoveTemp(Next);
            }
        }
        for (const auto& L:Cached.Lines)
            Index.Add(L.A,L.B,L.HalfGauge,true,L.bWire,L.bBridge,L.RightA,L.RightB);
    }
    for (const auto& Tram:Graph.LoadedTrams) {
        auto Corner=[&](int32 I) {
            if (I<=0 || I>=Tram.Pts.Num()-1) return FVector2D::ZeroVector;
            const auto A=(Tram.Pts[I]-Tram.Pts[I-1]).GetSafeNormal();
            const auto B=(Tram.Pts[I+1]-Tram.Pts[I]).GetSafeNormal();
            const auto D=(A+B)/FMath::Max(1.,1.+(A|B));
            return FVector2D(-D.Y,D.X);
        };
        for (int32 I=1; I<Tram.Pts.Num(); ++I)
            Index.Add(Tram.Pts[I-1],Tram.Pts[I],71.75,false,false,false,Corner(I-1),Corner(I));
    }
}
} // namespace NRTransportRail
