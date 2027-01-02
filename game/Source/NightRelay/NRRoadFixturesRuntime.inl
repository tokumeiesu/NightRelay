// Mapped positions with an independent fictional signal clock. Dimensions
// and timing are visual approximations, never live traffic data. Only
// the walking surface of a boarding platform gets query collision.
#include "NRRoadScenery.inl"
// Keep a bounded set of batches. Adding hundreds of sections to one
// procedural mesh recreates its growing scene proxy on every update.
struct ANRGameMode::FFixtureBuffers {
    FNRMeshData Layers[7];
    uint64 DeckGeneration=MAX_uint64,GroundStamp=MAX_uint64;
    NRSheet::FIndex FlatHardware;
    uint32 Layout=MAX_uint32;
    void Flush(UProceduralMeshComponent* Root,UMaterialInterface* Material,int32 Slot,FNRMeshData& Additional,bool Last){
        auto& Batch=Layers[Slot];
        if(!Additional.I.IsEmpty())Batch.Append(MoveTemp(Additional));
        if(!Material||Batch.I.IsEmpty()||(!Last&&Batch.V.Num()<18432))return;
        auto* Holder=Root->GetOwner();if(!IsValid(Holder))return;
        auto* Part=NewObject<UProceduralMeshComponent>(Holder);
        Holder->AddInstanceComponent(Part);Part->SetupAttachment(Root);
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);Part->SetCastShadow(false);
        Part->SetCanEverAffectNavigation(false);Part->SetVisibility(Root->IsVisible());
        Part->SetMaterial(0,Material);Part->RegisterComponent();
        if(Slot==0)NRSheet::Resolve(Batch,FlatHardware,.085);
        Batch.Section(Part,0,false);Batch=FNRMeshData{};
        if(Slot==6)return; // Railway hardware belongs to the persistent track.
        NRImpact::Register(Part,Slot==5?NRImpact::EPart::Glass:Slot==4?NRImpact::EPart::Light:
            Slot>0?NRImpact::EPart::Sign:NRImpact::EPart::Street);
    }
};
void ANRGameMode::ClearMappedRoadFixtures(bool Wait){
    ++RoadFixtureRequestEpoch;FixtureBuffers.Reset();
    ClearStreetScenery();
    TransitScene.RefreshLinks(TMap<FString,FNRStopLink>());
    auto Destroy=[](TWeakObjectPtr<UProceduralMeshComponent>& Slot){
        if(auto* M=Slot.Get())if(auto* FixtureActor=M->GetOwner())FixtureActor->Destroy();Slot.Reset();
    };
    Destroy(RoadFixtureLive);Destroy(RoadFixtureBuild);StreetSignals.Reset();NextSignals.Reset();
    if(Wait&&RoadFixtureRead.IsValid()){RoadFixtureRead.Wait();RoadFixtureRead=TFuture<FRoadFixtureInput>();}
    RoadFixtureTile=FIntPoint(-1,-1);RoadFixtureStamp=FDateTime();RoadFixtureSource.Empty();RoadFixtureStatus.Empty();RoadFixtureAccess.Empty();
    RoadWarningRows.Reset();RoadWarningRevision=0;
    StreetParkingVisits.Reset();RoadFixtureRows.Reset();RoadFixturePending.Reset();RoadFixtureIndex=RoadFixtureSection=RoadFixtureParts=RoadFixtureDrawn=RoadFixtureVisible=0;
    RoadFixtureReadAt=RoadFixtureRecheckAt=FixtureDeckSnapped=FixturePageView=0.;FixturePageOrigin=FVector2D(999.,999.);bRoadFixtureHasFocus=bFixtureWantsDeck=false;
    RoadFixtureSpanAt=1;RoadFixtureModuleAt=RoadFixtureRowEmitted=0;bRoadFixtureRowDrawn=false;
    CachedBridgeDecks.Reset();RoadFixtureBuiltSignature=0;RoadFixtureNextRebuildAt=0.;bRoadFixtureDirty=false;
}
bool ANRGameMode::ParkingRejoinOnLayer(const FVector& Car,const FVector2D& Heading,int8 Grade) const{
    if(!HasTerrain()||TileWidth<1||bEarthPreview)return false;
    const double Span=RegionSize*100./TileWidth;
    const int32 SX=FMath::FloorToInt(Car.Y/Span+TileWidth*.5),SY=FMath::FloorToInt(-Car.X/Span+TileWidth*.5);
    if(SX<0||SY<0||SX>=TileWidth||SY>=TileWidth)return false;
    const auto* Objects=ObjectTiles.Find(SY*TileWidth+SX);
    if(!Objects||Objects->RoadVisuals.IsEmpty())return false;
    bool Match=false,Other=false;
    for(const auto& Value:Objects->RoadsInUse()){
        const TSharedPtr<FJsonObject>* O=nullptr;double Layer=0.;NRRoadRuntime::FSpan R;
        if(!Value.IsValid()||!Value->TryGetObject(O)||!O||!O->IsValid()||!R.Read(Value)||R.Length<60.||R.Foot)continue;
        (*O)->TryGetNumberField(TEXT("level"),Layer);
        const FVector2D Dir=(R.B-R.A)/R.Length;
        if(FMath::Abs(FVector2D::DotProduct(Dir,Heading))<.91)continue;
        const double T=FMath::Clamp(FVector2D::DotProduct(FVector2D(Car)-R.A,Dir)/R.Length,0.,1.);
        const FVector2D Mid=FMath::Lerp(R.A,R.B,T);
        if(FVector2D::DistSquared(Mid,FVector2D(Car))>FMath::Square(FMath::Clamp(R.Width*46.,120.,520.)))continue;
        const double Height=Viaducts.Level(R.SourceKey,T,GroundHeight(Mid.X,Mid.Y)+R.OffsetAt(T))+5.+R.Width*.16;
        if(FMath::Abs(Car.Z-Height-78.)>130.)continue;
        if(Layer==Grade&&R.Deck==(Grade>0))Match=true;else Other=true;
    }
    return Match&&!Other;
}
bool ANRGameMode::SampleMappedRoadDeck(const FVector& Pt,int8 Grade,double Bearing,FVector& Out,const FString* RequiredWay){
        const FCollisionQueryParams Query(SCENE_QUERY_STAT(NRMappedRoadDeckPaint),true);
        if(Grade<=0||!NRRoadFixture::GoodBearing(Bearing)||!HasTerrain()||!TileWidth)return false;
        const double Span=RegionSize*100./TileWidth;
        const int32 SX=FMath::FloorToInt(Pt.Y/Span+TileWidth*.5),SY=FMath::FloorToInt(-Pt.X/Span+TileWidth*.5);
        if(SX<0||SY<0||SX>=TileWidth||SY>=TileWidth)return false;
        const auto* Cell=ObjectTiles.Find(SY*TileWidth+SX);if(!Cell||Cell->RoadVisuals.IsEmpty())return false;
        const auto F=NRRoadFixture::Facing(Bearing);
        double Best=FMath::Square(255.),Expected=0.;bool Found=false,Ambiguous=false;
        const FVector2D At(Pt.X,Pt.Y);
        for(const auto& Value:Cell->RoadsInUse()){
            const TSharedPtr<FJsonObject>* O=nullptr;double Layer=0.;
            if(!Value.IsValid()||!Value->TryGetObject(O)||!O||!O->IsValid()||!(*O)->TryGetNumberField(TEXT("level"),Layer)||Layer!=Grade)continue;
            FString Way;
            if(RequiredWay&&(!(*O)->TryGetStringField(TEXT("deckWay"),Way)||Way!=*RequiredWay))continue;
            NRRoadRuntime::FSpan R;if(!R.Read(Value)||!R.Deck||R.Foot)continue;
            const FVector2D D=(R.B-R.A)/R.Length;
            if(FMath::Abs(D.X*F.x+D.Y*F.y)<.9)continue;
            const double T=FMath::Clamp(FVector2D::DotProduct(At-R.A,D)/R.Length,0.,1.);
            const FVector2D C=FMath::Lerp(R.A,R.B,T);
            const double DS=(C-At).SizeSquared();
            if(DS>FMath::Square(255.)||DS>FMath::Square(R.Width*45.))continue;
            const double Height=Viaducts.Level(R.SourceKey,T,GroundHeight(C.X,C.Y)+R.OffsetAt(T))+5.+R.Width*.16;
            if(Found&&FMath::Abs(Height-Expected)>65.)Ambiguous=true;
            if(DS<=Best){Best=DS;Expected=Height;Found=true;}
        }
        if(!Found||Ambiguous)return false;
        for(const auto& D:Cell->RoadVisuals)if(auto* Mesh=D.Get();Mesh&&Mesh->ComponentHasTag(TEXT("NRRoadDeck"))){
            const double Band=RequiredWay?135.:48.;
            const double Jitters[]={0.,-5.,5.,-14.,14.};
            for(const double Nudge:Jitters){
                if(Nudge!=0.&&!RequiredWay)break;
                FHitResult Hit;const FVector AtZ(Pt.X+F.x*Nudge,Pt.Y+F.y*Nudge,Expected);
                if(Mesh->LineTraceComponent(Hit,AtZ+FVector(0,0,Band),AtZ-FVector(0,0,Band),Query)&&Hit.ImpactNormal.Z>.76){
                    Out=FVector(Pt.X,Pt.Y,Hit.ImpactPoint.Z);return true;
                }
            }
        }
        return false;
}

void ANRGameMode::TickMappedRoadFixtures(APawn* Pawn){
    using Fixture=NRRoadFixture::Kind;using Sign=NRRoadFixture::Sign;
    if(!Pawn||!GroundGameplayReady()||bObservedFullScene){
        if(RoadFixtureTile.X>=0)ClearMappedRoadFixtures();
        return;
    }
    const FVector Focus=Pawn->GetActorLocation();
    const auto LL=GeographicPosition(Focus);const auto Merc=NRWorldContext::WebMercator14(LL.X,LL.Y);const auto Tile=NRWorldContext::At(Merc.x,Merc.y);
    if(!Tile.valid()){if(RoadFixtureTile.X>=0)ClearMappedRoadFixtures();return;}
    const FIntPoint Key(Tile.x,Tile.y);const double Now=FPlatformTime::Seconds();
    if(RoadFixtureTile!=Key){auto Persist=RoadFixtureLive;const bool Near=RoadFixtureTile.X>=0&&NRRoadFixture::HoldPreviousTile(RoadFixtureTile.X-Key.X,RoadFixtureTile.Y-Key.Y)&&FVector::DistSquared2D(RoadFixtureFocus,Focus)<FMath::Square(17000.);
        auto Previous=MoveTemp(StreetSignals);
        if(Near)RoadFixtureLive.Reset();ClearMappedRoadFixtures();
        if(Near){RoadFixtureLive=Persist;StreetSignals=MoveTemp(Previous);}
        RoadFixtureTile=Key;}
    TickStreetScenery(Focus);
    const FString Directory=FPaths::Combine(WorldDir(),TEXT("road-fixtures-v1"));
    const FString Path=FPaths::Combine(Directory,FString::Printf(TEXT("14-%d-%d.json"),Key.X,Key.Y));
    int32 ScreenX=1280,ScreenY=720;
    if(const auto* PC=GetWorld()->GetFirstPlayerController())PC->GetViewportSize(ScreenX,ScreenY);
    const double ProjectScale=FMath::Clamp(double(ScreenY),360.,2160.)*.72;
    const double PageView=FMath::Clamp(ProjectScale*1.48,390.,1850.);
    // The queue, partial polyline cursor and hidden actor belong to one immutable
    // page. Keep at most one newer page in the future until that actor publishes.
    // A tile transition clears the queue and invalidates late A -> B -> A results.
    const bool bPageInFlight=RoadFixturePending.IsValidIndex(RoadFixtureIndex);
    if(!bPageInFlight&&RoadFixtureRead.IsValid()&&RoadFixtureRead.IsReady()){
        auto In=RoadFixtureRead.Get();RoadFixtureRead=TFuture<FRoadFixtureInput>();
        if(In.Tile==Key&&RoadFixtureReadEpoch==RoadFixtureRequestEpoch){
            if(In.bValid){
                RoadFixturePending.Reset(); RoadFixtureIndex=0;
                RoadFixtureSpanAt=1;RoadFixtureModuleAt=RoadFixtureRowEmitted=0;bRoadFixtureRowDrawn=false;
                ++RoadFixturePageSerial;
                RoadFixtureStamp=In.Stamp;RoadFixtureSource=MoveTemp(In.Source);RoadFixtureRows=MoveTemp(In.Rows);RoadFixtureAccess=MoveTemp(In.AccessHint);StreetParkingVisits=MoveTemp(In.ParkingVisits);
                TMap<FString,FNRStopLink> Links;
                for(const auto& R:RoadFixtureRows)if(R.StopLink.Linked)Links.Add(R.Id,R.StopLink);
                TransitScene.RefreshLinks(MoveTemp(Links));
                bRoadFixtureHasFocus=false;
            }else if(RoadFixtureRows.IsEmpty()){
                RoadFixtureStatus=In.bReadable?TEXT("road fixtures: invalid cache") : TEXT("road fixtures: waiting for mapped data");
            }
        }
    }
    if(Now>=RoadFixtureReadAt&&!RoadFixtureRead.IsValid()){
        RoadFixtureReadAt=Now+3.;
        const auto Stamp=IFileManager::Get().GetTimeStamp(*Path);
        double DL=LL.Y-FixturePageOrigin.Y;DL-=360.*std::round(DL/360.);
        const bool RefreshPage=FMath::Square((LL.X-FixturePageOrigin.X)*111195.)+
            FMath::Square(DL*111195.*FMath::Cos(FMath::DegreesToRadians(LL.X)))>FMath::Square(90.)||
            FMath::Abs(PageView-FixturePageView)>90.;
        if(Stamp!=RoadFixtureStamp||RoadFixtureStatus.IsEmpty()||RefreshPage){
          FixturePageOrigin=LL;FixturePageView=PageView;
          RoadFixtureReadEpoch=RoadFixtureRequestEpoch;
          RoadFixtureRead=Async(EAsyncExecution::ThreadPool,[Directory,Key,Stamp,LL,PageView](){
            FRoadFixtureInput Out;Out.Tile=Key;Out.Stamp=Stamp;auto& FS=IFileManager::Get();
            TSet<FString> Seen,VisitSeen;
            const auto Centre=NRWorldContext::WebMercator14(LL.X,LL.Y);
            const double TileMetres=2445.985*FMath::Cos(FMath::DegreesToRadians(LL.X));
            for(int DY=-1;DY<=1;++DY)for(int DX=-1;DX<=1;++DX){
              const FIntPoint FileKey((Key.X+DX+16384)%16384,Key.Y+DY);
              if(FileKey.Y<0||FileKey.Y>=16384)continue;
              const double EdgeE=FMath::Clamp(Centre.x,double(Key.X+DX),Key.X+DX+1.)-Centre.x;
              const double EdgeN=FMath::Clamp(Centre.y,double(FileKey.Y),FileKey.Y+1.)-Centre.y;
              if(FMath::Square(EdgeE*TileMetres)+FMath::Square(EdgeN*TileMetres)>FMath::Square(PageView+25.))continue;
              const FString ReceiptFile=FPaths::Combine(Directory,FString::Printf(TEXT("14-%d-%d.json"),FileKey.X,FileKey.Y));
              const FDateTime FileStamp=FS.GetTimeStamp(*ReceiptFile);
              const int64 Size=FS.FileSize(*ReceiptFile);if(Size<=0)continue;
              if(FileKey==Key)Out.bReadable=true;
            const FString ReceiptPath=ReceiptFile+TEXT(".sha256");const int64 ReceiptSize=FS.FileSize(*ReceiptPath);
            TArray<uint8> Bytes;FString Hash,Text;
            if(Size>640*1024||ReceiptSize<64||ReceiptSize>128||!FFileHelper::LoadFileToArray(Bytes,*ReceiptFile)||Bytes.Num()!=Size||
               !FFileHelper::LoadFileToString(Hash,*ReceiptPath)||FS.GetTimeStamp(*ReceiptFile)!=FileStamp)continue;
            Hash.TrimStartAndEndInline();
            if(!NRSHA256::Matches(NRSHA256::Hash(Bytes.GetData(),std::size_t(Bytes.Num())),*Hash,Hash.Len()))continue;
            FFileHelper::BufferToString(Text,Bytes.GetData(),Bytes.Num());
            TSharedPtr<FJsonObject> Doc;const TSharedPtr<FJsonObject>* Scope=nullptr;const TArray<TSharedPtr<FJsonValue>>* Rows=nullptr;
            double Schema=0.,Z=0.,X=0.,Y=0.;FString Credit;
            if(!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),Doc)||!Doc.IsValid()||
                !Doc->TryGetNumberField(TEXT("schema"),Schema)||Schema!=1.||
                !Doc->TryGetObjectField(TEXT("tile"),Scope)||!Scope||!Scope->IsValid()||
                !(*Scope)->TryGetNumberField(TEXT("z"),Z)||Z!=14.||!(*Scope)->TryGetNumberField(TEXT("x"),X)||X!=FileKey.X||
                !(*Scope)->TryGetNumberField(TEXT("y"),Y)||Y!=FileKey.Y||
                !Doc->TryGetStringField(TEXT("source"),Credit)||Credit.Len()>240||Credit.TrimStartAndEnd().IsEmpty()||
                Credit.Contains(TEXT("\r"))||Credit.Contains(TEXT("\n"))||
                !Doc->TryGetArrayField(TEXT("fixtures"),Rows)||!Rows||Rows->Num()>NRRoadFixture::FileMaxRows)continue;
            if(Out.Source.IsEmpty()||FileKey==Key)Out.Source=Credit;
            TArray<TSharedPtr<FJsonValue>> Paged;
            if(NRStreetPages::Select(ReceiptFile,Doc,TEXT("fixtures"),FileKey,LL,PageView,Paged))Rows=&Paged;
            Out.bValid=true;
            for(const auto& Item:*Rows){
                const TSharedPtr<FJsonObject>* Row=nullptr;const TArray<TSharedPtr<FJsonValue>>* Shape=nullptr;
                FString Kind,Type;FRoadFixtureRow F;
                if(!Item.IsValid()||!Item->TryGetObject(Row)||!Row||!Row->IsValid()||
                   !(*Row)->TryGetStringField(TEXT("id"),F.Id)||F.Id.IsEmpty()||F.Id.Len()>160||
                   F.Id.Contains(TEXT("\r"))||F.Id.Contains(TEXT("\n"))||Seen.Contains(F.Id)||
                   !(*Row)->TryGetStringField(TEXT("kind"),Kind)||!(*Row)->TryGetArrayField(TEXT("shape"),Shape)||!Shape)continue;
                F.Kind=Kind==TEXT("street-context")?Fixture::StreetContext:Kind==TEXT("signal")?Fixture::Signal:Kind==TEXT("sign")?Fixture::Sign:
                    Kind==TEXT("guardrail")?Fixture::Guardrail:Kind==TEXT("curb")?Fixture::Curb:
                    Kind==TEXT("threshold")?Fixture::Threshold:Kind==TEXT("tactile")?Fixture::Tactile:
                    Kind==TEXT("toll")?Fixture::Toll:Kind==TEXT("guide-entry")?Fixture::GuideEntry:
                    Kind==TEXT("guide-return")?Fixture::GuideReturn:Kind==TEXT("guide-board")?Fixture::GuideBoard:
                    Kind==TEXT("railway")?Fixture::Railway:Kind==TEXT("tram-flush")?Fixture::TramFlush:
                    Kind==TEXT("mono")?Fixture::Mono:Kind==TEXT("level-crossing")?Fixture::LevelCrossing:Kind==TEXT("parking-aisle")?Fixture::ParkingAisle:
                    Kind==TEXT("parking-row")?Fixture::ParkingRow:Fixture::Invalid;
                if(F.Kind==Fixture::ParkingRow){
                    double Count=0.;
                    if(Shape->Num()!=4||!(*Row)->TryGetNumberField(TEXT("bays"),Count)||!FMath::IsFinite(Count)||
                       Count<0.||Count>10.||Count!=FMath::FloorToDouble(Count))continue;
                    F.Lanes=uint8(Count);
                    (*Row)->TryGetBoolField(TEXT("observed"),F.bMarkedSpace);
                    FString Designation;
                    if(F.bMarkedSpace&&F.Lanes==1&&(*Row)->TryGetStringField(TEXT("designation"),Designation)&&
                       (Designation==TEXT("accessible")||Designation==TEXT("charging")||Designation==TEXT("reserved")))F.Use=MoveTemp(Designation);
                }
                if(F.Kind==Fixture::Sign||F.Kind==Fixture::GuideBoard){
                    (*Row)->TryGetStringField(TEXT("country"),F.RegionCode);
                    F.RegionCode=F.RegionCode.Left(2);
                    if(F.Kind==Fixture::Sign){
                        #include "NRPostedPlateInput.inl"
                        FString DrivingSide;(*Row)->TryGetStringField(TEXT("side"),DrivingSide);
                        F.bLeft=DrivingSide==TEXT("left");
                        (*Row)->TryGetStringField(TEXT("type"),F.Symbol);F.Symbol=F.Symbol.Left(18);
                        (*Row)->TryGetBoolField(TEXT("control"),F.bMappedControl);
                        if((*Row)->HasField(TEXT("limitPost")))F.Use=TEXT("limit-post");
                    }
                }
                if(F.Kind==Fixture::Sign){
                    double SignLevel=0.;
                    if((*Row)->TryGetNumberField(TEXT("layer"),SignLevel)&&FMath::IsFinite(SignLevel)&&
                       SignLevel>=-5.&&SignLevel<=5.&&SignLevel==FMath::FloorToDouble(SignLevel))
                        F.Grade=int8(SignLevel);
                }
                if(F.Kind==Fixture::StreetContext){
                    if(!(*Row)->TryGetStringField(TEXT("use"),F.Use)||F.Use.Len()>24)continue;
                    double W=0.;
                    if((*Row)->TryGetNumberField(TEXT("widthM"),W)&&FMath::IsFinite(W)&&W>=.4&&W<=240.)F.MappedHeight=W;
                    if(F.Use==TEXT("dam")||F.Use==TEXT("weir")||F.Use==TEXT("reservoir")){
                        double HydroM=0.;
                        if((*Row)->TryGetNumberField(TEXT("heightM"),HydroM)&&HydroM>=.25&&HydroM<=340.)F.HydroRise=HydroM;
                        if((*Row)->TryGetNumberField(TEXT("crestM"),HydroM)&&HydroM>=-425.&&HydroM<=8200.)F.HydroLevel=HydroM;
                        (*Row)->TryGetStringField(TEXT("finish"),F.Symbol);F.Symbol=F.Symbol.Left(12);
                    }
                    if(F.Use==TEXT("green")||F.Use.StartsWith(TEXT("boundary-"))||F.Use.EndsWith(TEXT("-area"))){
                        (*Row)->TryGetStringField(TEXT("finish"),F.Symbol);
                        F.Symbol=F.Symbol.Left(12);
                        F.StreetWidth=FMath::IsFinite(W)&&W>=.06&&W<=3.?float(W):0.f;
                        double H=0.;
                        F.MappedHeight=(*Row)->TryGetNumberField(TEXT("boundaryM"),H)&&FMath::IsFinite(H)&&H>=.25&&H<=5.?H:-1.;
                    }
                }
                if(F.Kind==Fixture::GuideBoard||F.Kind==Fixture::Railway||F.Kind==Fixture::TramFlush||
                   F.Kind==Fixture::Mono||F.Kind==Fixture::LevelCrossing){
                    double Layer=0.,Gauge=0.,SafeHeight=0.,Distance=0.;FString Colour,Side;
                    if(!(*Row)->TryGetNumberField(TEXT("grade"),Layer)||!FMath::IsFinite(Layer)||Layer<(F.Kind==Fixture::Railway?-8.:0.)||
                       Layer>(F.Kind==Fixture::Railway?8.:5.)||Layer!=FMath::FloorToDouble(Layer)||(F.Kind==Fixture::Mono&&Layer==0.)||
                       ((F.Kind==Fixture::TramFlush||F.Kind==Fixture::LevelCrossing)&&Layer!=0.))continue;
                    F.Grade=int8(Layer);
                    if(F.Kind==Fixture::GuideBoard){
                        if(!(*Row)->TryGetStringField(TEXT("label"),F.Label)||F.Label.Len()>62||F.Label.TrimStartAndEnd().IsEmpty()||
                           F.Label.Contains(TEXT("\n"))||F.Label.Contains(TEXT("\r")))continue;
                        (*Row)->TryGetStringField(TEXT("color"),Colour);(*Row)->TryGetStringField(TEXT("use"),F.Use);
                        (*Row)->TryGetStringField(TEXT("side"),Side);F.bLeft=Side==TEXT("left");
                        if(F.Use==TEXT("paint:turn")){
                            double LaneCountValue=0.;
                            if((*Row)->TryGetNumberField(TEXT("totalLanes"),LaneCountValue)&&LaneCountValue>=1.&&LaneCountValue<=14.)F.Lanes=uint8(LaneCountValue);
                        }else if(F.Use==TEXT("paint:gore")){
                            double LengthM=0.,SpanM=0.;
                            if(!(*Row)->TryGetNumberField(TEXT("splitM"),LengthM)||!(*Row)->TryGetNumberField(TEXT("spanM"),SpanM)||
                                !(LengthM>=3.&&LengthM<=13.&&SpanM>=1.&&SpanM<=3.5))continue;
                            F.MappedHeight=LengthM;F.StreetWidth=float(SpanM);
                        }
                        if(F.Use.StartsWith(TEXT("transit:"))){
                            double Level=1.;
                            if((*Row)->TryGetNumberField(TEXT("shelter"),Level)&&Level>=1.&&Level<=3.)F.Shelter=uint8(Level);
                            F.StopLink.Read(**Row,F.Id,F.Use,F.Label,F.bLeft);
                            const TSharedPtr<FJsonObject>* Station=nullptr;
                            if((F.Use==TEXT("transit:rail")||F.Use==TEXT("transit:metro"))&&(*Row)->TryGetObjectField(TEXT("stationGeom"),Station)&&Station&&Station->IsValid()){
                                const TArray<TSharedPtr<FJsonValue>>* Pos=nullptr;double StationLon=0.,StationLat=0.,StationLayer=0.,H=0.,Axis=0.,Hand=0.;
                                if((*Station)->TryGetArrayField(TEXT("position"),Pos)&&Pos&&Pos->Num()==2&&(*Pos)[0]->TryGetNumber(StationLon)&&(*Pos)[1]->TryGetNumber(StationLat)&&
                                   NRReality::ValidLocation(StationLat,StationLon)&&(*Station)->TryGetNumberField(TEXT("grade"),StationLayer)&&StationLayer>=-8.&&StationLayer<=5.&&StationLayer==FMath::FloorToDouble(StationLayer)&&
                                   (*Station)->TryGetNumberField(TEXT("heightM"),H)&&H>=0.&&H<=34.&&(*Station)->TryGetNumberField(TEXT("bearing"),Axis)&&NRRoadFixture::GoodBearing(Axis)&&
                                   (*Station)->TryGetNumberField(TEXT("hand"),Hand)&&FMath::Abs(Hand)==1.){
                                    F.bStationGeometry=true;F.StationGeo=FVector2D(StationLat,StationLon);F.StationGrade=int8(StationLayer);
                                    F.StationRise=H*100.;F.StationAxis=Axis;F.StationHand=Hand;
                                }
                            }

                        }
                        FString Arrow;(*Row)->TryGetStringField(TEXT("arrow"),Arrow);
                        auto Field=[&](const TCHAR* KeyName,FString& Target){
                            if((*Row)->TryGetStringField(KeyName,Target)){
                                Target=Target.Left(60);Target.ReplaceInline(TEXT("\n"),TEXT(" "));Target.ReplaceInline(TEXT("\r"),TEXT(" "));
                            }
                        };
                        Field(TEXT("local"),F.Primary);Field(TEXT("secondary"),F.Secondary);Field(TEXT("route"),F.Route);
                        Field(TEXT("exit"),F.ExitName);Field(TEXT("number"),F.ExitNumber);
                        Field(TEXT("extra"),F.Extra);Field(TEXT("extraRoute"),F.ExtraRoute);Field(TEXT("extraNumber"),F.ExtraNumber);
                        Field(TEXT("extraSecondary"),F.ExtraSecondary);Field(TEXT("straight"),F.Straight);
                        (*Row)->TryGetBoolField(TEXT("highway"),F.bHighway);
                        FString Other;Field(TEXT("extraArrow"),Other);
                        F.ExtraArrow=Other==TEXT("left")?-1:Other==TEXT("right")?1:0;
                        F.Arrow=Arrow==TEXT("left")?-1:Arrow==TEXT("right")?1:0;
                        F.Detail=Colour==TEXT("green")?1:Colour==TEXT("yellow")?2:3;
                        if((*Row)->TryGetNumberField(TEXT("distanceM"),Distance)&&FMath::IsFinite(Distance)&&Distance>0.&&Distance<=10000.)F.DistanceM=int16(Distance);
                    }else{
                        if((*Row)->TryGetNumberField(TEXT("gaugeMM"),Gauge)&&FMath::IsFinite(Gauge)&&Gauge>=600.&&Gauge<=1800.)F.GaugeM=float(Gauge*.001);
                        if((*Row)->TryGetNumberField(TEXT("wireHeightM"),SafeHeight)&&FMath::IsFinite(SafeHeight)&&SafeHeight>=3.&&SafeHeight<=9.5)F.WireHeight=float(SafeHeight);
                        if((*Row)->TryGetNumberField(TEXT("heightM"),SafeHeight)&&FMath::IsFinite(SafeHeight)&&SafeHeight>=3.&&SafeHeight<=34.)F.MappedHeight=SafeHeight;
                        auto TrackEnd=[&](const TCHAR* Name,const TCHAR* Fade,FVector2D& Miter,float& Run){
                            const TArray<TSharedPtr<FJsonValue>>* Pair=nullptr;double U=0.,V=0.,L=0.;
                            if((*Row)->TryGetArrayField(Name,Pair)&&Pair&&Pair->Num()==2&&(*Pair)[0].IsValid()&&(*Pair)[1].IsValid()&&
                               (*Pair)[0]->TryGetNumber(U)&&(*Pair)[1]->TryGetNumber(V)&&U*U+V*V>=.95&&U*U+V*V<1.7)Miter={U,V};
                            if((*Row)->TryGetNumberField(Fade,L)&&L>=0.&&L<=8.)Run=float(L*100.);
                        };
                        TrackEnd(TEXT("railRightA"),TEXT("transitionA"),F.RailA,F.BlendA);
                        TrackEnd(TEXT("railRightB"),TEXT("transitionB"),F.RailB,F.BlendB);
                        FString RailMode;(*Row)->TryGetStringField(TEXT("railKind"),RailMode);
                        F.bStreetRail=RailMode==TEXT("tram")||RailMode==TEXT("light_rail");
                        (*Row)->TryGetBoolField(TEXT("railSegregated"),F.bRailSegregated);
                        (*Row)->TryGetBoolField(TEXT("wire"),F.bWire);(*Row)->TryGetBoolField(TEXT("crossing"),F.bCrossing);
                        (*Row)->TryGetBoolField(TEXT("lights"),F.bLights);(*Row)->TryGetBoolField(TEXT("barrier"),F.bBarrier);
                    }
                }
                if(F.Kind==Fixture::Toll||F.Kind==Fixture::GuideEntry||F.Kind==Fixture::GuideReturn){
                    double Layer=-1.;if(!(*Row)->TryGetNumberField(TEXT("grade"),Layer)||Layer<0.||Layer>5.||Layer!=FMath::FloorToDouble(Layer)||
                       (F.Kind!=Fixture::Toll&&Layer!=0.))continue;
                    F.Grade=int8(Layer);
                    if(F.Kind==Fixture::Toll){
                        double Lanes=0.;
                        if((*Row)->TryGetNumberField(TEXT("lanes"),Lanes)&&Lanes>=1&&Lanes<=16)F.Lanes=uint8(Lanes);
                        (*Row)->TryGetStringField(TEXT("type"),Type);F.bGantry=Type==TEXT("gantry");
                        double Axis=0.;
                        if((*Row)->TryGetNumberField(TEXT("axisBearing"),Axis)&&NRRoadFixture::GoodBearing(Axis)){
                            F.Bearing=Axis;F.bBidirectionalToll=true;
                        }
                        (*Row)->TryGetStringField(TEXT("name"),F.Label);F.Label=F.Label.Left(28);
                        FString Payment;(*Row)->TryGetStringField(TEXT("payment"),Payment);F.Detail=Payment==TEXT("electronic-only")?2:Payment==TEXT("electronic")?1:0;}
                }
                if(F.Kind==Fixture::ParkingAisle){
                    FString Surface;double Layer=1.;
                    if(!(*Row)->TryGetNumberField(TEXT("grade"),Layer)||Layer!=0.||!(*Row)->TryGetStringField(TEXT("surface"),Surface)||
                        !(Surface==TEXT("asphalt")||Surface==TEXT("paved")||Surface==TEXT("concrete")||
                          Surface==TEXT("concrete:lanes")||Surface==TEXT("paving_stones")))continue;
                    F.Detail=Surface.StartsWith(TEXT("concrete"))?2:Surface==TEXT("paving_stones")?3:1;
                }
                if(!NRRoadFixture::ValidShape(F.Kind,Shape->Num()))continue;
                FString Profile,Placement;(*Row)->TryGetStringField(TEXT("profile"),Profile);
                if(F.Kind==Fixture::Tactile){if(!(*Row)->TryGetStringField(TEXT("placement"),Placement)||Placement!=TEXT("explicit-sidewalk"))continue;F.Detail=(Profile==TEXT("warning")||Profile==TEXT("inferred-warning"))?1:(Profile==TEXT("guidance")||Profile==TEXT("inferred-guidance"))?2:0;}
                else if(F.Kind==Fixture::Curb){
                    F.Detail=Profile==TEXT("lowered")?3:Profile==TEXT("flush-level")?4:Profile==TEXT("low-level")?5:0;
                    if((*Row)->TryGetStringField(TEXT("placement"),Placement)&&Placement==TEXT("mapped-crossing-end")){
                        if(F.Detail<4)continue;
                        F.Detail+=2;
                    }
                }
                const bool HasBearing=(*Row)->TryGetNumberField(TEXT("bearing"),F.Bearing);
                if(F.StopLink.Linked)F.Bearing=F.StopLink.Axis;
                if((HasBearing&&!NRRoadFixture::GoodBearing(F.Bearing))||(F.Kind==Fixture::Curb&&F.Detail>=6&&!HasBearing))continue;
                if(F.Kind==Fixture::Curb&&(*Row)->TryGetNumberField(TEXT("heightM"),F.MappedHeight)&&(!FMath::IsFinite(F.MappedHeight)||F.MappedHeight<(F.Detail==5||F.Detail==7?.005:.02)||F.MappedHeight>(F.Detail==5||F.Detail==7?.04:.32)))continue;
                if(F.Kind==Fixture::Sign&&(*Row)->TryGetStringField(TEXT("type"),Type))
                    F.Sign=Type==TEXT("stop-jp")?Sign::StopJP:Type==TEXT("stop-jp-b")?Sign::StopJPB:Type==TEXT("slow-jp-a")?Sign::SlowJPA:Type==TEXT("slow-jp-b")?Sign::SlowJPB:Type==TEXT("stop-line-sign-jp")?Sign::StopLineSignJP:Type==TEXT("stop-us")?Sign::StopUS:Type==TEXT("stop")?Sign::Stop:Type==TEXT("yield")?Sign::Yield:Type==TEXT("no-entry")?Sign::NoEntry:Type==TEXT("speed-round")?Sign::SpeedRound:Type==TEXT("speed-us")?Sign::SpeedUS:Sign::Generic;
                if(F.Sign==Sign::SpeedRound||F.Sign==Sign::SpeedUS){
                    double Speed=0.;
                    if(!(*Row)->TryGetNumberField(TEXT("speed"),Speed)||!FMath::IsFinite(Speed)||Speed<5.||Speed>160.||FMath::RoundToDouble(Speed)!=Speed)F.Sign=Sign::Generic;
                    else F.Label=FString::FromInt(int32(Speed));
                }
                if(F.Kind==Fixture::Signal||F.Kind==Fixture::LevelCrossing){
                    FString Land,Lay,Side;double Width=0.,Setback=0.;
                    (*Row)->TryGetStringField(TEXT("country"),Land);(*Row)->TryGetStringField(TEXT("layout"),Lay);
                    (*Row)->TryGetStringField(TEXT("side"),Side);(*Row)->TryGetStringField(TEXT("placement"),F.Use);
                    if(F.Use==TEXT("unresolved"))continue;
                    F.Country=Land==TEXT("JP")?1:(Land==TEXT("US")||Land==TEXT("CA"))?2:
                        (Land==TEXT("KR")||Land==TEXT("TW"))?3:(Land==TEXT("GB")||Land==TEXT("IE"))?4:
                        (Land==TEXT("AU")||Land==TEXT("NZ"))?5:0;
                    F.bLeft=Side==TEXT("left")||(Side.IsEmpty()&&F.Country==1);
                    F.Layout=Lay==TEXT("horizontal")?1:Lay==TEXT("vertical")?2:0;
                    (*Row)->TryGetBoolField(TEXT("pedestrian"),F.bPedestrian);
                    (*Row)->TryGetBoolField(TEXT("button"),F.bCallButton);
                    if(!(*Row)->TryGetBoolField(TEXT("arm"),F.bCantilever))F.bCantilever=F.Country==1||F.Country==3;
                    if((*Row)->TryGetNumberField(TEXT("roadWidth"),Width)&&Width>=2.&&Width<=30.)F.StreetWidth=float(Width*100.);
                    if((*Row)->TryGetNumberField(TEXT("setback"),Setback)&&Setback>=0.&&Setback<=19.)F.Setback=float(Setback*100.);
                }
                F.Bounds=FVector4(90.,1.e9,-90.,-1.e9);bool Valid=true;
                const double ReceiptCenterLongitude=(double(Key.X)+.5)/16384.*360.-180.;
                bool Owned=false;
                for(const auto& Point:*Shape){
                    const TArray<TSharedPtr<FJsonValue>>* UV=nullptr;double Lon=0.,Lat=0.;
                    if(!Point.IsValid()||!Point->TryGetArray(UV)||!UV||UV->Num()!=2||!(*UV)[0].IsValid()||!(*UV)[1].IsValid()||
                        !(*UV)[0]->TryGetNumber(Lon)||!(*UV)[1]->TryGetNumber(Lat)||!NRReality::ValidLocation(Lat,Lon)||FMath::Abs(Lat)>85.){Valid=false;break;}
                    const auto C=NRWorldContext::WebMercator14(Lat,Lon);const double DeltaX=(C.x-FileKey.X-.5)-16384.*std::round((C.x-FileKey.X-.5)/16384.);
                    Owned|=NRWorldContext::At(C.x,C.y)==NRWorldContext::Tile{FileKey.X,FileKey.Y};
                    if(FMath::Abs(DeltaX)>1.1||FMath::Abs(C.y-FileKey.Y-.5)>1.1){Valid=false;break;}
                    const double LocalLon=Lon-ReceiptCenterLongitude-360.*std::round((Lon-ReceiptCenterLongitude)/360.);
                    F.Bounds.X=FMath::Min(F.Bounds.X,Lat);F.Bounds.Y=FMath::Min(F.Bounds.Y,LocalLon);
                    F.Bounds.Z=FMath::Max(F.Bounds.Z,Lat);F.Bounds.W=FMath::Max(F.Bounds.W,LocalLon);
                    F.Shape.Add(FVector2D(Lat,Lon));
                }
                if(Valid&&Owned){
                    if(F.StopLink.Linked){
                        const auto Delta=F.StopLink.Center-F.Shape[0];
                        const double D=111195.*FVector2D(Delta.X,Delta.Y*FMath::Cos(FMath::DegreesToRadians(F.Shape[0].X))).Size();
                        if(D>(F.StopLink.Mode==TEXT("bus")?21.:90.))F.StopLink=FNRStopLink();
                    }
                    Seen.Add(F.Id);Out.Rows.Add(MoveTemp(F));
                }
            }
            const TSharedPtr<FJsonObject>* Access=nullptr;
            if(Doc->TryGetObjectField(TEXT("access"),Access)&&Access&&Access->IsValid()){
                const TArray<TSharedPtr<FJsonValue>>* Grounds=nullptr,* Gates=nullptr,* Counts=nullptr;
                int32 LaneRoads=0,Tolls=0,KnownElectronic=0;
                if((*Access)->TryGetArrayField(TEXT("laneCounts"),Counts)&&Counts&&Counts->Num()<=85)LaneRoads=Counts->Num();
                if((*Access)->TryGetArrayField(TEXT("tolls"),Gates)&&Gates&&Gates->Num()<=20)for(const auto& Q:*Gates){
                    const TSharedPtr<FJsonObject>* A=nullptr;FString Payment;
                    if(!Q.IsValid()||!Q->TryGetObject(A)||!A||!A->IsValid())continue;
                    ++Tolls;if((*A)->TryGetStringField(TEXT("payment"),Payment)&&(Payment==TEXT("electronic")||Payment==TEXT("electronic-only")))++KnownElectronic;
                }
                if((*Access)->TryGetArrayField(TEXT("grounds"),Grounds)&&Grounds&&Grounds->Num()<=8)for(const auto& Q:*Grounds){
                    const TSharedPtr<FJsonObject>* A=nullptr;const TArray<TSharedPtr<FJsonValue>>* Entry=nullptr,* Return=nullptr;FString Label;
                    if(!Q.IsValid()||!Q->TryGetObject(A)||!A||!A->IsValid()||!(*A)->TryGetArrayField(TEXT("enters"),Entry)||
                       !(*A)->TryGetArrayField(TEXT("returns"),Return)||!Entry||!Return||Entry->Num()>3||Return->Num()>3)continue;
                    if(!(*A)->TryGetStringField(TEXT("nameEn"),Label)||Label.IsEmpty())(*A)->TryGetStringField(TEXT("name"),Label);Label=Label.Left(36);Label.ReplaceInline(TEXT("\r"),TEXT(" "));Label.ReplaceInline(TEXT("\n"),TEXT(" "));
                    const TArray<TSharedPtr<FJsonValue>>* Visits=nullptr;
                    if((*A)->TryGetArrayField(TEXT("visits"),Visits)&&Visits&&Visits->Num()<=4){
                        for(const auto& EntryRow:*Visits){
                            const TSharedPtr<FJsonObject>* Row=nullptr;const TArray<TSharedPtr<FJsonValue>>* Geometry=nullptr;
                            FMappedParkingVisit Visit; FString Method,SourceWay;double Bay=0.;
                            if(!EntryRow.IsValid()||!EntryRow->TryGetObject(Row)||!Row||!Row->IsValid()||
                               !(*Row)->TryGetStringField(TEXT("id"),Visit.Id)||Visit.Id.Len()>100||VisitSeen.Contains(Visit.Id)||
                               !(*Row)->TryGetStringField(TEXT("sourceWay"),SourceWay)||!SourceWay.IsNumeric()||
                               !(*Row)->TryGetStringField(TEXT("method"),Method)||Method!=TEXT("mapped-parking-aisle-v1")||
                               !(*Row)->TryGetStringField(TEXT("name"),Visit.Name)||Visit.Name.IsEmpty()||Visit.Name.Len()>72||
                               !(*Row)->TryGetNumberField(TEXT("bay"),Bay)||!FMath::IsFinite(Bay)||Bay!=FMath::FloorToDouble(Bay)||
                               !(*Row)->TryGetArrayField(TEXT("geometry"),Geometry)||!Geometry||Geometry->Num()<5||Geometry->Num()>202||
                               Bay<2||Bay>=Geometry->Num()-2)continue;
                            Visit.StopIndex=int32(Bay);bool Valid=true;double Length=0.;
                            for(const auto& V:*Geometry){
                                const TArray<TSharedPtr<FJsonValue>>* Co=nullptr;double Lat=0.,Lon=0.,Layer=0.;
                                if(!V.IsValid()||!V->TryGetArray(Co)||!Co||Co->Num()!=3||!(*Co)[0]->TryGetNumber(Lon)||
                                   !(*Co)[1]->TryGetNumber(Lat)||!NRReality::ValidLocation(Lat,Lon)||FMath::Abs(Lat)>85.||
                                   !(*Co)[2]->TryGetNumber(Layer)||!FMath::IsFinite(Layer)||Layer<0.||Layer>5.||Layer!=FMath::FloorToDouble(Layer)){
                                    Valid=false;break;
                                }
                                const double Span=Visit.Path.IsEmpty()?0.:NRWorldContext::DistanceMeters(Visit.Path.Last().X,Visit.Path.Last().Y,Lat,Lon);
                                if((!Visit.Path.IsEmpty()&&Span<.05)||Span>751.||Length+Span>5600.){Valid=false;break;}
                                Length+=Span;Visit.Path.Emplace(Lat,Lon);Visit.Grades.Add(int8(Layer));
                            }
                            if(Valid&&Visit.Path.Num()==Geometry->Num()&&Visit.Grades[Visit.StopIndex]==0){
                                const auto Stop=Visit.Path[Visit.StopIndex];const auto At=NRWorldContext::WebMercator14(Stop.X,Stop.Y);
                                double VisitTileOffset=At.x-FileKey.X-.5;VisitTileOffset-=16384.*std::round(VisitTileOffset/16384.);
                                if(FMath::Abs(VisitTileOffset)>1.1||FMath::Abs(At.y-FileKey.Y-.5)>1.1||
                                   NRWorldContext::DistanceMeters(LL.X,LL.Y,Stop.X,Stop.Y)>1900.)continue;
                                VisitSeen.Add(Visit.Id);Out.ParkingVisits.Add(MoveTemp(Visit));
                            }
                        }
                    }
                    if(FileKey!=Key||!Out.AccessHint.IsEmpty())continue;
                    Out.AccessHint=FString::Printf(TEXT("%s | ENTRY %s (blue) / REJOIN %s (green)"),Label.IsEmpty()?TEXT("rest area"):*Label,Entry->Num()?TEXT("mapped"):TEXT("unknown"),Return->Num()?TEXT("mapped"):TEXT("unknown"));
                }
                // Do not present a count from all roads as the count in the
                // player's current lane. Charges and conditions are not live.
                if(FileKey==Key&&Out.AccessHint.IsEmpty()&&(Tolls||LaneRoads))Out.AccessHint=FString::Printf(TEXT("Mapped nearby: toll %d (%d ETC confirmed) | lane-count data: %d roads"),Tolls,KnownElectronic,LaneRoads);
            }
            }
            return Out;
          });
        }
    }
    if(RoadFixtureSource.IsEmpty()&&(!StreetScenery.IsValid()||
        (StreetScenery->CommittedNotices.IsEmpty()&&RoadWarningRows.IsEmpty())))return;
    const bool Building=RoadFixtureIndex<RoadFixturePending.Num();
    const uint32 LivePub=StreetScenery.IsValid()?StreetScenery->Published:0;
    const bool FirstSites=RoadsideRevision==0&&LivePub>0;
    const bool NewSites=LivePub!=RoadsideRevision||
        (StreetScenery.IsValid()&&StreetScenery->NoticeRevision!=RoadWarningRevision);
    const bool SurfaceChanged=FixtureBuffers&&(FixtureBuffers->DeckGeneration!=PavingGeneration||
        FixtureBuffers->Layout!=CorridorGraph.LayoutRevision||FixtureBuffers->GroundStamp!=GroundMeshRevision);
    const bool bUpdatedDeck=(SurfaceChanged||(bFixtureWantsDeck&&FixtureDeckChanged>FixtureDeckSnapped))&&
        Now>=FixtureDeckSnapped+2.2&&(Now>=FixtureDeckChanged+.45||Now>=FixtureDeckSnapped+5.);
    const bool MovedFar=bRoadFixtureHasFocus&&FVector::DistSquared2D(RoadFixtureFocus,Focus)>FMath::Square(NRRoadFixture::RebuildMetres*100.);
    if(FirstSites||bUpdatedDeck||MovedFar||NewSites)bRoadFixtureDirty=true;
    if((NewSites||bUpdatedDeck)&&!Building)RoadFixtureNextRebuildAt=FMath::Min(RoadFixtureNextRebuildAt,Now);
    // Reconsider posts skipped during the first terrain-only pass only after a complete new street snapshot.
    const uint32 WantSig=HashCombineFast(GetTypeHash(Key),HashCombineFast(GetTypeHash(RoadFixtureRows.Num()),GetTypeHash(RoadFixtureStamp.GetTicks())));
    if(!Building&&(!bRoadFixtureHasFocus||(bRoadFixtureDirty&&Now>=RoadFixtureNextRebuildAt)||RoadFixtureBuiltSignature!=WantSig)){
        if(auto* M=RoadFixtureBuild.Get())if(auto* A=M->GetOwner())A->Destroy();
        RoadFixtureBuild.Reset();RoadFixturePending.Reset();NextSignals.Reset();
        RoadsideReserved.Reset();RoadsideRevision=LivePub;
        RoadFixtureBuiltSignature=WantSig;
        RoadFixtureFocus=Focus;bRoadFixtureHasFocus=true;bRoadFixtureDirty=false;RoadFixtureNextRebuildAt=Now+12.0;RoadFixtureRecheckAt=Now+18.;FixtureDeckSnapped=Now;bFixtureWantsDeck=false;
        RoadFixtureIndex=RoadFixtureSection=RoadFixtureParts=RoadFixtureDrawn=0;
        RoadFixtureSpanAt=1;RoadFixtureModuleAt=RoadFixtureRowEmitted=0;bRoadFixtureRowDrawn=false;
        // Snapshot vehicular bridge decks once per rebuild (avoids O(N*M) scan inside SampleBridgeDeckForRail -> eliminates 155ms hitches).
        if(!FixtureBuffers)FixtureBuffers=MakeShared<FFixtureBuffers>();
        for(auto& Layer:FixtureBuffers->Layers)Layer=FNRMeshData{};
        FixtureBuffers->GroundStamp=GroundMeshRevision;FixtureBuffers->FlatHardware={};
        if(FixtureBuffers->DeckGeneration!=PavingGeneration||FixtureBuffers->Layout!=CorridorGraph.LayoutRevision){
        FixtureBuffers->Layout=CorridorGraph.LayoutRevision;FixtureBuffers->DeckGeneration=PavingGeneration;
        CachedBridgeDecks.Reset();
        for(const auto& TilePair:ObjectTiles)for(const auto& Val:TilePair.Value.RoadsInUse()){
            NRRoadRuntime::FSpan Road;
            if(!Road.Read(Val)||!Road.Deck||Road.Foot||Road.Steps||Road.Length<40.)continue;
            CachedBridgeDecks.Add({Road.A,Road.B,(Road.B-Road.A)/Road.Length,Road.Length,Road.Width*50.,Road.Rise0,Road.Rise1,Road.Grade,Road.SourceKey});
        }
        }
        const double ActiveCenterLongitude=(double(Key.X)+.5)/16384.*360.-180.;
        const double Lon=LL.Y-ActiveCenterLongitude-360.*std::round((LL.Y-ActiveCenterLongitude)/360.);
        const double East=111195.*FMath::Cos(FMath::DegreesToRadians(LL.X));
        struct FNear{double Dist;int32 Index;};TArray<FNear> Nearby;
        const auto VisibleSize=[](Fixture Kind){
            switch(Kind){
             case Fixture::Sign:return 1.32;
             case Fixture::Mono:return 3.5;
             case Fixture::GuideBoard:case Fixture::Toll:return 3.0;
             case Fixture::LevelCrossing:case Fixture::Signal:return 1.9;
             case Fixture::Railway:case Fixture::TramFlush:return 1.1;
             case Fixture::ParkingRow:return 1.5;
             case Fixture::Curb:case Fixture::Tactile:return .22;
             default:return .7;
            }
        };
        for(int32 I=0;I<RoadFixtureRows.Num();++I){
            const auto& B=RoadFixtureRows[I].Bounds;
            const double D=FMath::Square((FMath::Clamp(LL.X,B.X,B.Z)-LL.X)*111195.)+FMath::Square((FMath::Clamp(Lon,B.Y,B.W)-Lon)*East);
            const auto& VisibleFixtureRow=RoadFixtureRows[I];
            // The street painter owns these rows when a drive graph is
            // active. A lamp/sign rebuild must not add a second copy.
            if(StreetScenery.IsValid()&&!CorridorGraph.Driving.Strips.IsEmpty()&&
               (VisibleFixtureRow.Use==TEXT("paint:turn")||VisibleFixtureRow.Use==TEXT("paint:gore")))continue;
            if((VisibleFixtureRow.Kind==Fixture::TramFlush||RoadEmbeddedRailIds.Contains(VisibleFixtureRow.Id))&&
               !CorridorGraph.TrackPlans.Contains(VisibleFixtureRow.Id))continue; // Embedded rails publish with the paved street.
            if(VisibleFixtureRow.Kind==Fixture::StreetContext||VisibleFixtureRow.Kind==Fixture::ParkingRow||VisibleFixtureRow.Use.StartsWith(TEXT("retail:")))continue;
            if((VisibleFixtureRow.Kind==Fixture::GuideBoard||VisibleFixtureRow.Kind==Fixture::Signal||VisibleFixtureRow.Kind==Fixture::Sign)&&D>FMath::Square(NRStreets::Range*.01))continue;
            const double Limit=FMath::Min(PageView,VisibleSize(VisibleFixtureRow.Kind)*ProjectScale/1.20+18.);
            if(D<FMath::Square(Limit))
                Nearby.Add({VisibleFixtureRow.Use==TEXT("transit:rail")?-1.e8+D:D*(VisibleFixtureRow.Kind==Fixture::Sign?.35:VisibleFixtureRow.bCrossing?.45:1.),I});
        }
        Nearby.Sort([](const FNear& A,const FNear& B){return A.Dist==B.Dist?A.Index<B.Index:A.Dist<B.Dist;});
        for(int32 I=0;I<Nearby.Num();++I){
            const int32 FixtureAt=Nearby[I].Index;RoadFixturePending.Add(FixtureAt);
            const auto& VisibleFixtureRow=RoadFixtureRows[FixtureAt];
            bFixtureWantsDeck|=VisibleFixtureRow.Grade>0&&(VisibleFixtureRow.Kind==Fixture::GuideBoard||VisibleFixtureRow.Kind==Fixture::Toll);
        }
        #include "NRSupplementalPosts.inl"
        RoadFixtureStatus=FString::Printf(TEXT("road fixtures: %s | %d nearby, %d displayed (approx.)"),
            *RoadFixtureSource,RoadFixturePending.Num(),RoadFixtureVisible);
    }
    if(RoadFixtureIndex>=RoadFixturePending.Num()&&RoadFixturePending.IsEmpty()){
        // Keep existing live fixtures/tram stops on transient empty streaming windows.
        return;
    }
    if(RoadFixtureIndex>=RoadFixturePending.Num())return;
    if(!SurfaceMaterial)SurfaceMaterial=Surface();
    if(!SurfaceMaterial)return;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(NRRoadFixtureTerrain),true,Pawn);
    if(bEarthPreview&&EarthBuildings)Query.AddIgnoredActor(EarthBuildings.Get());
    const double Deadline=Now+Pacing.Slice(.0015,.00043);RoadFixtureParts=0; // Per-frame work can yield; the remaining rows stay queued.
    // Resolve at the actual post, not the centerline, player's elevation or
    // original DEM. Reject roofs, traffic, shadows and inactive replacement meshes.
    auto Footing=[&](const FVector& XY,double Expected,bool Upper,FVector& P,double& Normal){
        if(!FMath::IsFinite(Expected))return false;
        FCollisionQueryParams Local=Query;
        const double Search=bEarthPreview?1800.:Upper?93.:208.;
        const FVector At(XY.X,XY.Y,Expected),Rise(0.,0.,Search);
        for(int32 Attempt=0;Attempt<9;Attempt++){
            FHitResult Hit;
            if(!GetWorld()->LineTraceSingleByChannel(Hit,At+Rise,At-Rise,ECC_Visibility,Local))break;
            auto* Source=Hit.GetComponent();if(!Source)break;
            const bool Surface=bEarthPreview?Hit.GetActor()==EarthTerrain.Get():
                Source->ComponentHasTag(TEXT("NRDriveTerrain"))||Source->ComponentHasTag(TEXT("NRRoadDeck"))||
                Source->ComponentHasTag(TEXT("NRGroundPaving"))||Source->ComponentHasTag(TEXT("NRStreetWalk"));
            if(Surface&&Source->IsVisible()&&Hit.GetActor()&&!Hit.GetActor()->IsHidden()&&
               Source->GetCollisionEnabled()!=ECollisionEnabled::NoCollision&&
               !Source->ComponentHasTag(TEXT("NRRoadDraft"))&&
               !Hit.bStartPenetrating&&FMath::IsFinite(Hit.ImpactNormal.Z)&&Hit.ImpactNormal.Z>=.73&&
               !Hit.ImpactPoint.ContainsNaN()){
                Normal=Hit.ImpactNormal.Z;P=Hit.ImpactPoint;return true;
            }
            Local.AddIgnoredComponent(Source);
        }
        return false;
    };
    auto Ground=[&](const FVector& XY,FVector& P,double& Normal){
        double Z=bEarthPreview?RoadFixtureFocus.Z:GroundHeight(XY.X,XY.Y),Walk=0.;
        if(!bEarthPreview&&CorridorGraph.WalkAt(FVector2D(XY),Z,Walk,1.)&&FMath::Abs(Walk-Z)<176.)Z=Walk;
        return Footing(XY,Z,false,P,Normal);
    };
    auto DeckGround=[&](const FVector& Pt,int8 Grade,double Bearing,FVector& Out){return SampleMappedRoadDeck(Pt,Grade,Bearing,Out);};
    struct FGuideText{FVector Pos,Facing;FString Text;float Size;FColor Colour;};
    TArray<FGuideText> TextRows;
    auto TerrainAt=[&](const FVector& Where,FVector& Out){
        if(!HasTerrain()||TileWidth<1||bEarthPreview)return false;
        const double Wide=RegionSize*100./TileWidth;
        const int32 SX=FMath::FloorToInt(Where.Y/Wide+TileWidth*.5),SY=FMath::FloorToInt(-Where.X/Wide+TileWidth*.5);
        if(SX<0||SY<0||SX>=TileWidth||SY>=TileWidth)return false;
        const int32 Cell=SY*TileWidth+SX;
        if(!TerrainTiles.Contains(Cell)||FarTerrain.Contains(Cell))return false;
        Out=Where;Out.Z=GroundHeight(Where.X,Where.Y);return !Out.ContainsNaN();
    };
    struct FFixtureSurface{FVector2D Mid=FVector2D::ZeroVector;double Width=0.;double Z=0.;};
    auto ReadMatchedRoad=[&](const FVector& Point,const FVector& Heading,int8 Grade,bool NeedCoverage,FFixtureSurface& Result){
        if(!HasTerrain()||TileWidth<1||bEarthPreview)return false;
        const double Span=RegionSize*100./TileWidth;
        const int32 SX=FMath::FloorToInt(Point.Y/Span+TileWidth*.5),SY=FMath::FloorToInt(-Point.X/Span+TileWidth*.5);
        if(SX<0||SY<0||SX>=TileWidth||SY>=TileWidth)return false;
        const auto* TileObject=ObjectTiles.Find(SY*TileWidth+SX);if(!TileObject||TileObject->RoadVisuals.IsEmpty())return false;
        const FVector2D Aim(Point);double Best=FMath::Square(240.);bool Matched=false,Conflict=false;
        for(const auto& Value:TileObject->RoadsInUse()){
            const TSharedPtr<FJsonObject>* O=nullptr;double Layer=0.;NRRoadRuntime::FSpan R;
            if(!Value.IsValid()||!Value->TryGetObject(O)||!O||!O->IsValid()||!R.Read(Value)||R.Length<60.||R.Foot)continue;
            (*O)->TryGetNumberField(TEXT("level"),Layer);
            if(Layer!=Grade||R.Deck!=(Grade>0))continue;
            const FVector2D D=(R.B-R.A)/R.Length;
            if(!Heading.IsNearlyZero()&&FMath::Abs(D.X*Heading.X+D.Y*Heading.Y)<.90)continue;
            const double T=FMath::Clamp(FVector2D::DotProduct(Aim-R.A,D)/R.Length,0.,1.);
            const FVector2D M=FMath::Lerp(R.A,R.B,T);
            const double DS=(M-Aim).SizeSquared();
            const double Limit=NeedCoverage?FMath::Clamp(R.Width*49.,120.,1450.):240.;
            if(DS>FMath::Square(Limit)||(!NeedCoverage&&DS>Best+900.))continue;
            const double Alt=Viaducts.Level(R.SourceKey,T,GroundHeight(M.X,M.Y)+R.OffsetAt(T))+5.+R.Width*.16;
            if(!NeedCoverage&&Matched&&FMath::Abs(Result.Z-Alt)>70.&&FMath::Abs(DS-Best)<=2500.)Conflict=true;
            if(!Matched||DS<=Best){Best=DS;Result={M,R.Width,Alt};Matched=true;}
        }
        return Matched&&!Conflict;
    };
    auto UpperDeckClear=[&](const FVector& Base,double Height){
        // Check all nearby committed decks, not just the initially matched
        // carrier span. A crossing deck must not cut through the board.
        FHitResult Hit;
        for(const auto& Pair:ObjectTiles)for(const auto& Weak:Pair.Value.RoadVisuals)
            if(auto* Mesh=Weak.Get();Mesh&&Mesh->ComponentHasTag(TEXT("NRRoadDeck"))&&
              Mesh->Bounds.GetBox().ExpandBy(2.).IsInsideOrOn(FVector(Base.X,Base.Y,Mesh->Bounds.Origin.Z))&&
              Mesh->LineTraceComponent(Hit,Base+FVector(0,0,Height+15.),Base+FVector(0,0,18.),Query))
                return false;
        return true;
    };
    FNRMeshData Data,TrackData;
    struct FHardwareScope {
        FNRMeshData& A;FNRMeshData& B;
        FHardwareScope(FNRMeshData& First,FNRMeshData& Second):A(First),B(Second){Swap(A,B);}
        ~FHardwareScope(){Swap(A,B);}
    };
    const FVector Up=FVector::UpVector;
    const FLinearColor Steel(.32f,.35f,.37f),Housing(.045f,.052f,.058f),Concrete(.38f,.37f,.34f),EdgeTint(.29f,.30f,.31f);
    auto Quad=[&](const FVector& A,const FVector& B,const FVector& C,const FVector& D,const FLinearColor& Tint){
        const FVector Tangent=(B-A).GetSafeNormal(), N=FVector::CrossProduct(B-A,D-A).GetSafeNormal();
        if(N.IsNearlyZero())return;
        const int32 I=Data.V.Num();
        Data.Vertex(A,N,FVector2D(0,0),Tint,Tangent);Data.Vertex(B,N,FVector2D(1,0),Tint,Tangent);
        Data.Vertex(C,N,FVector2D(1,1),Tint,Tangent);Data.Vertex(D,N,FVector2D(0,1),Tint,Tangent);
        Data.I.Append({I,I+2,I+1,I,I+3,I+2});
    };
    // A little prism follows the sampled grade between its ends, rather than
    // using a long horizontal box that floats over the real street.
    // Follow a very short ray into the crossing and stop at the actual
    // committed ground asphalt. Deck meshes cannot serve as an apron anchor.
    auto CrossingPavement=[&](const FVector& A,const FVector& F,FVector& Edge,double& Run){
        if(bEarthPreview)return false;
        constexpr double Limit=450.;
        const auto B=A+F*Limit,S=FVector::CrossProduct(Up,F)*.5;
        const NRRoadPaint::Quad Probe{{{{A.X-S.X,A.Y-S.Y},0.},{{A.X+S.X,A.Y+S.Y},0.},
                                      {{B.X-S.X,B.Y-S.Y},0.},{{B.X+S.X,B.Y+S.Y},0.}}};
        FBox2D Range(ForceInit);for(const auto& Pt:Probe)Range+=FVector2D(Pt.xy.x,Pt.xy.y);
        Run=Limit+1.;
        for(const auto& Pair:ObjectTiles)for(const auto& Weak:Pair.Value.RoadVisuals){
            auto* M=Weak.Get();if(!M||!M->ComponentHasTag(TEXT("NRGroundPaving"))||!M->IsMeshSectionVisible(0))continue;
            const auto Box=M->Bounds.GetBox();if(!Range.Intersect(FBox2D(FVector2D(Box.Min),FVector2D(Box.Max))))continue;
            const auto* Surface=M->GetProcMeshSection(0);if(!Surface)continue;
            const auto& V=Surface->ProcVertexBuffer;const auto& I=Surface->ProcIndexBuffer;
            const auto& Transform=M->GetComponentTransform();
            for(int32 K=2;K<I.Num();K+=3){
                const auto A0=I[K-2],B0=I[K-1],C0=I[K];
                if(!V.IsValidIndex(A0)||!V.IsValidIndex(B0)||!V.IsValidIndex(C0))continue;
                const auto U=Transform.TransformPosition(V[A0].Position),Q=Transform.TransformPosition(V[B0].Position),W=Transform.TransformPosition(V[C0].Position);
                FBox2D TriBounds(ForceInit);TriBounds+=FVector2D(U);TriBounds+=FVector2D(Q);TriBounds+=FVector2D(W);
                if(!Range.Intersect(TriBounds))continue;
                const NRRoadPaint::Triangle Tri{{{{U.X,U.Y},U.Z},{{Q.X,Q.Y},Q.Z},{{W.X,W.Y},W.Z}}};
                for(const auto& Pt:NRRoadPaint::OnPavement(Probe,Tri)){
                    const double T=(Pt.xy.x-A.X)*F.X+(Pt.xy.y-A.Y)*F.Y;
                    if(T<-.1||T>=Run||FMath::Abs(Pt.z-A.Z)>31.)continue;
                    Run=T;Edge=A+F*T;Edge.Z=Pt.z;
                }
            }
        }
        return Run<=Limit;
    };
    auto Prism=[&](const FVector& A,const FVector& B,FVector Across,double Height,const FLinearColor& C){
        if(RoadFixtureParts>=NRRoadFixture::MaxParts||Height<=0.||FVector::DistSquared2D(A,B)<1.)return;
        const auto U=Up*Height;const FVector P[]={A-Across,B-Across,B+Across,A+Across,A-Across+U,B-Across+U,B+Across+U,A+Across+U};
        Quad(P[3],P[2],P[1],P[0],C);Quad(P[4],P[5],P[6],P[7],C);
        Quad(P[0],P[1],P[5],P[4],C);Quad(P[1],P[2],P[6],P[5],C);
        Quad(P[2],P[3],P[7],P[6],C);Quad(P[3],P[0],P[4],P[7],C);++RoadFixtureParts;
    };
    auto Piece=[&](const FVector& Center,const FVector& F,const FVector& S,double Length,double Width,double Height,const FLinearColor& C){
        Prism(Center-F*(Length*.5),Center+F*(Length*.5),S*(Width*.5),Height,C);
    };
    auto Kerb=[&](const FVector& A,const FVector& B,const FVector& S,double Half,double HA,double HB){
        if(RoadFixtureParts>=NRRoadFixture::MaxParts)return;
        auto Ring=[&](const FVector& E,double H,int32 I){ const double X[]={-Half,Half,Half,Half-2.4,-Half+2.4,-Half}; const double Z[]={0.,0.,FMath::Max(.5,H-2.4),H,H,FMath::Max(.5,H-2.4)}; return E+S*X[I]+Up*Z[I];};
        for(int32 I=0;I<6;++I){const int32 J=(I+1)%6;Quad(Ring(A,HA,J),Ring(B,HB,J),Ring(B,HB,I),Ring(A,HA,I),I==3?Concrete:FLinearColor(.32f,.32f,.31f));}
        for(int32 I=1;I<5;++I){Quad(Ring(A,HA,0),Ring(A,HA,I+1),Ring(A,HA,I),Ring(A,HA,I),Concrete);Quad(Ring(B,HB,0),Ring(B,HB,I),Ring(B,HB,I+1),Ring(B,HB,I+1),Concrete);}
        ++RoadFixtureParts;
    };
    auto Tactile=[&](const FVector& A,const FVector& B,const FVector& F,const FVector& S,uint8 Kind){
        const FLinearColor Gold(.70f,.46f,.032f),Top(.88f,.65f,.072f);Prism(A,B,S*15.,1.6,Gold);
        const double Len=FVector::Dist2D(A,B);if(Kind==0||Len<21.)return;
        for(double L:{-.25,0.,.25}){
            const FVector M=(A+B)*.5+S*(L*31.)+Up*1.6;
            if(Kind==2)Piece(M,F,S,Len*.8,2.8,.95,Top);
            else for(double T:{-.25,0.,.25}){const FVector C=M+F*(T*Len);const int32 First=Data.V.Num();
                Data.Vertex(C+Up*.9,Up,FVector2D::ZeroVector,Top,F);
                for(int32 J=0;J<=8;++J){const double Ang=PI*J/4.;Data.Vertex(C+1.65*(F*FMath::Cos(Ang)+S*FMath::Sin(Ang)),Up,FVector2D::ZeroVector,Top,F);
                    if(J>0)Data.I.Append({First,First+J+1,First+J});}
            }
        }
    };
    auto Plate=[&](const FVector& C,const FVector& Right,int32 N,double Width,double Height,double Phase,const FLinearColor& Front){
        if(RoadFixtureParts>=NRRoadFixture::MaxParts)return;
        const auto Dir=FVector::CrossProduct(Right,Up).GetSafeNormal();
        auto Ring=[&](int32 K){const double T=Phase+2.*PI*double(K)/N;return C+Right*(FMath::Cos(T)*Width*.5)+Up*(FMath::Sin(T)*Height*.5);};
        for(int32 K=0;K<N;++K){
            const auto A=Ring(K),B=Ring((K+1)%N);const int32 I=Data.V.Num();
            Data.Vertex(C,Dir,FVector2D::ZeroVector,Front,Right);Data.Vertex(A,Dir,FVector2D::ZeroVector,Front,Right);Data.Vertex(B,Dir,FVector2D::ZeroVector,Front,Right);
            Data.Vertex(C-Dir*2.,-Dir,FVector2D::ZeroVector,Steel,Right);Data.Vertex(B-Dir*2.,-Dir,FVector2D::ZeroVector,Steel,Right);Data.Vertex(A-Dir*2.,-Dir,FVector2D::ZeroVector,Steel,Right);
            Data.I.Append({I,I+2,I+1,I+3,I+5,I+4});Quad(B,A,A-Dir*2.,B-Dir*2.,Steel);
        }
        ++RoadFixtureParts;
    };
    auto Legend=[&](const FVector& C,const FVector& Across,bool JP){
        const FLinearColor White(.88f,.88f,.85f);
        auto Stroke=[&](double X,double Y,double U,double V){const FVector A=C+Across*X+Up*Y,B=C+Across*U+Up*V;
            const FVector R=FVector::CrossProduct(B-A,FVector::CrossProduct(Across,Up)).GetSafeNormal()*1.03;Quad(A+R,B+R,B-R,A-R,White);};
        auto Draw=[&](double X,double Y,std::initializer_list<FVector2D> P){for(auto A=P.begin(); A!=P.end()&&A+1!=P.end();++A)Stroke(X+A->X,Y+A->Y,X+(A+1)->X,Y+(A+1)->Y);};
        auto Stop=[&](double y,double k){auto D=[&](double x,std::initializer_list<FVector2D> P){for(auto A=P.begin();A!=P.end()&&A+1!=P.end();++A)Stroke(k*(x+A->X),y+k*A->Y,k*(x+(A+1)->X),y+k*(A+1)->Y);};
            D(-14,{{7,6},{1,6},{0,5},{0,0},{7,0},{7,-6},{0,-6}});D(-6,{{0,6},{7,6}});D(-6,{{3.5,6},{3.5,-6}});
            D(2,{{0,-6},{0,6},{7,6},{7,-6},{0,-6}});D(10,{{0,-6},{0,6},{7,6},{7,0},{0,0}});};
        if(!JP){Stop(0.,1.);return;}
        Draw(-12,4,{{0,-2},{8,-2}});Draw(-12,4,{{2,-2},{2,4}});Draw(-12,4,{{5,-2},{5,7}});Draw(-12,4,{{5,2},{8,2}});
        Draw(-3,4,{{0,5},{8,5}});Draw(-3,4,{{1,3},{8,3}});Draw(-3,4,{{5,7},{5,0},{3,-2},{1,-2},{1,0},{5,0},{8,-2}});
        Draw(6,4,{{1,0},{3,2},{2,3},{0,3}});Draw(6,4,{{3,7},{3,-2}});Draw(6,4,{{3,1},{6,4},{8,4},{7,0},{8,-2},{9,0}});
        Stop(-6.,.45);
    };
    FNRMeshData TransitGlass,EnamelFaces,StationDeck,BridgeTramDeck,Diodes;
    auto* DiodeMaterial=NamedMaterial(TEXT("M_NRSignal"));
    #include "NRRoadsidePlacement.inl"
    #include "NRRoadBoardKit.inl"
    #include "NRPostedPlates.inl"
    #include "NRSignalOptics.inl"
    bool Worked=false;
    auto FinishRow=[&](){if(bRoadFixtureRowDrawn)++RoadFixtureDrawn;bRoadFixtureRowDrawn=false;RoadFixtureSpanAt=1;RoadFixtureModuleAt=RoadFixtureRowEmitted=0;++RoadFixtureIndex;};
    for(int32 Count=0;RoadFixtureIndex<RoadFixturePending.Num()&&Count<NRRoadFixture::Quota(ContextFrameMs)&&
           (Count==0||FPlatformTime::Seconds()<Deadline)&&RoadFixtureParts<NRRoadFixture::MaxParts;++Count){
        const int32 RowIndex=RoadFixturePending[RoadFixtureIndex];
        const int32 Extra=RowIndex<0?-1-RowIndex:INDEX_NONE;
        if(RowIndex<0?!RoadWarningRows.IsValidIndex(Extra):!RoadFixtureRows.IsValidIndex(RowIndex)){FinishRow();continue;}
        const auto& Row=RowIndex<0?RoadWarningRows[Extra]:RoadFixtureRows[RowIndex];
        if(Row.Shape.Num()<(NRRoadFixture::PointFeature(Row.Kind)?1:2)){FinishRow();continue;}
        const bool bRailBatch=Row.Kind==Fixture::Railway||Row.Kind==Fixture::TramFlush||Row.Kind==Fixture::Mono;
        const int32 Old=bRailBatch?TrackData.I.Num():Data.I.Num();
        if(NRRoadFixture::PointFeature(Row.Kind)){
            FinishRow();Worked=true;
            FVector XY,G=FVector::ZeroVector;double GroundNormal=0.;
            const bool bSmallPost=Row.Kind==Fixture::Sign||Row.Kind==Fixture::Signal; 
            const bool bGuideNeedsPlacement=Row.Kind==Fixture::GuideBoard||Row.Kind==Fixture::Toll||Row.Kind==Fixture::LevelCrossing||bSmallPost;
            if(!LocalPosition(Row.Shape[0],XY)||FVector::DistSquared2D(XY,RoadFixtureFocus)>FMath::Square(PageView*100.)||(!bGuideNeedsPlacement&&!Ground(XY,G,GroundNormal)))continue;
            const bool Bearing=NRRoadFixture::GoodBearing(Row.Bearing);
            const auto Dir=NRRoadFixture::Facing(Bearing?Row.Bearing:0.);
            FVector F(Dir.x,Dir.y,0.);
            if(Bearing){
                const auto P=Row.Shape[0];const double Lat=P.X+Dir.x/111195.;
                double Lon=P.Y+Dir.y/(111195.*FMath::Max(.08,FMath::Cos(FMath::DegreesToRadians(P.X))));
                if(Lon>180.)Lon-=360.;else if(Lon< -180.)Lon+=360.;
                FVector Tip;if(LocalPosition(FVector2D(Lat,Lon),Tip))F=(Tip-XY).GetSafeNormal2D();
                if(F.IsNearlyZero())continue;
            }
            double PostHand=Row.bLeft?1.:-1.;FVector Mate=FVector::ZeroVector;
            if(Row.Use==TEXT("paint:turn")||Row.Use==TEXT("paint:gore")){
                #include "NRTurnArrows.inl"
                if(Data.I.Num()>Old)++RoadFixtureDrawn;
                continue;
            }
            TOptional<FVector> PostRailCap;
            if(bSmallPost){
                if(!Bearing)F=FVector::ZeroVector;
                if(!FindStreetSite(Row,XY+F*Row.Setback,F,G,false,false,false,true,PostHand,Mate,false,&PostRailCap))continue;
            }
            FVector S=FVector::CrossProduct(Up,F).GetSafeNormal();
            if(Row.Kind==Fixture::GuideBoard){
                if(Row.Use.StartsWith(TEXT("street:"))){
                    #include "NRSidewalkFurniture.inl"
                }else{
                    #include "NRRoadGuide.inl"
                }
            }else if(Row.Kind==Fixture::LevelCrossing){
                // Also protect already-cached pages while their worker snapshots refresh.
                bool EmbeddedNear=false,SeparateNear=false;
                for(const auto& TrackRow:RoadFixtureRows){
                    const bool Embedded=TrackRow.Kind==Fixture::TramFlush||RoadEmbeddedRailIds.Contains(TrackRow.Id);
                    if(!Embedded&&!(TrackRow.Kind==Fixture::Railway&&TrackRow.bCrossing))continue;
                    if(TrackRow.Grade)continue;
                    for(int32 I=1;I<TrackRow.Shape.Num();++I){
                        FVector U,V;
                        if(!LocalPosition(TrackRow.Shape[I-1],U)||!LocalPosition(TrackRow.Shape[I],V))continue;
                        const FVector2D D=FVector2D(V-U),R=FVector2D(XY-U);
                        const auto Q=D*FMath::Clamp(FVector2D::DotProduct(R,D)/FMath::Max(1.,D.SizeSquared()),0.,1.);
                        if((Q-R).SizeSquared()<FMath::Square(235.)){
                            EmbeddedNear|=Embedded||TrackRow.bStreetRail;SeparateNear|=!Embedded&&!TrackRow.bStreetRail;
                        }
                    }
                    if(EmbeddedNear&&SeparateNear)break;
                }
                if(EmbeddedNear&&!SeparateNear)continue;
                #include "NRCrossingPost.inl"
            }else if(Row.Kind==Fixture::Toll){
                #include "NRTollPlaza.inl"
            }else if(Row.Kind==Fixture::Signal){
                #include "NRSignalHead.inl"
            }else if(!Row.Plates.IsEmpty()){
                InstallPostedPlates(Row,G,F,S,PostRailCap);
            }else{
                Piece(G,F,S,8.,8.,204.,Steel);
                const auto Type=NRRoadFixture::VisibleSign(Row.Sign,Bearing);const FVector C=G+F*5.+Up*202.;
                #include "NRRegionalControl.inl"
                if(Type==Sign::StopJPB||Type==Sign::SlowJPA||Type==Sign::SlowJPB){
                    const bool bSlow=Type!=Sign::StopJPB,bEnglish=Type==Sign::SlowJPA;
                    const FLinearColor Red(.53f,.027f,.031f),Paper(.89f,.89f,.86f);
                    Plate(C,S,3,80.,69.3,-PI/2.,bSlow?Red:Paper);
                    Plate(C+F*.7+Up*.6,S,3,68.,58.9,-PI/2.,bSlow?Paper:Red);
                    const FVector TextAt=C+F*1.7+Up*(bEnglish?17.:16.);
                    const FColor Ink=bSlow?FColor(25,58,115):FColor::White;
                    TextRows.Add({TextAt,F,bSlow?TEXT("徐行"):TEXT("止まれ"),bSlow?15.f:12.f,Ink});
                    if(bEnglish)TextRows.Add({C+F*1.7+Up*1.,F,TEXT("SLOW"),10.f,Ink});
                }else if(Type==Sign::StopLineSignJP){
                    // Posted location sign (406-2), not permission to paint a stop bar.
                    Plate(C,S,4,89.,50.,PI/4.,FLinearColor(.018f,.075f,.30f));
                    TextRows.Add({C+F*1.7+Up*13.,F,TEXT("停止線"),18.f,FColor::White});
                }else if(Type==Sign::StopJP||Type==Sign::StopUS){const bool JP=Type==Sign::StopJP;const int Sides=JP?3:8;const double Phase=JP?-PI/2.:PI/8.;
                    Plate(C,S,Sides,JP?67.:62.,JP?62.:62.,Phase,FLinearColor(.88f,.88f,.85f));
                    Plate(C+F*.7,S,Sides,JP?60.:56.,JP?55.:56.,Phase,FLinearColor(.51f,.034f,.028f));Legend(C+F*1.4,S,JP);
                }else if(Type==Sign::Stop){
                    Plate(C,S,8,73.,73.,PI/8.,Porcelain);
                    Plate(C+F*.8,S,8,67.,67.,PI/8.,FLinearColor(.54f,.019f,.017f));
                    Letter(C+F*2.,F,Row.RegionCode==TEXT("BR")?TEXT("PARE"):Row.RegionCode==TEXT("MX")?TEXT("ALTO"):TEXT("STOP"),53.,17.);
                }else if(Type==Sign::Yield){
                    Plate(C,S,3,91.,91.,-PI/2.,FLinearColor(.58f,.012f,.009f));
                    Plate(C+F*.8,S,3,66.,66.,-PI/2.,Porcelain);
                    if(Row.RegionCode==TEXT("GB")||Row.RegionCode==TEXT("AU"))Letter(C+F*2.+Up*6.,F,TEXT("GIVE WAY"),42.,8.,FColor::Black);
                    else if(Row.RegionCode==TEXT("US"))Letter(C+F*2.+Up*6.,F,TEXT("YIELD"),40.,10.,FColor(164,26,24));
                }
                else if(Type==Sign::NoEntry){
                    Plate(C,S,24,63.,63.,0.,FLinearColor(.57f,.032f,.028f));
                    Quad(C+F*.9-S*22.-Up*5.,C+F*.9+S*22.-Up*5.,C+F*.9+S*22.+Up*5.,C+F*.9-S*22.+Up*5.,FLinearColor(.87f,.86f,.83f));
                }
                else if(Type==Sign::SpeedRound||Type==Sign::SpeedUS){
                    const bool Circle=Type==Sign::SpeedRound;
                    const FLinearColor Paper(.86f,.86f,.84f),Border(.57f,.032f,.025f);
                    Plate(C,S,Circle?24:4,Circle?62.:79.,Circle?62.:92.,Circle?0.:PI/4.,Circle?Border:Paper);
                    if(Circle)Plate(C+F*.6,S,24,52.,52.,0.,Paper);
                    TextRows.Add({C+F*1.5+Up*(Circle?15.:13.),F,Row.Label,Circle?28.f:25.f,FColor::Black});
                }
                else if(Type==Sign::Yield)Plate(C,S,3,65.,60.,-PI/2.,FLinearColor(.53f,.22f,.22f));
                else Plate(C,S,4,61.,53.,PI/4.,FLinearColor(.29f,.30f,.31f));
            }
            if(Data.I.Num()>Old)++RoadFixtureDrawn;
        }else{
            if(Row.Kind==Fixture::ParkingAisle){
                FVector U,V;
                if(Row.Shape.Num()==2&&LocalPosition(Row.Shape[0],U)&&LocalPosition(Row.Shape[1],V)){
                    const FVector F=(V-U).GetSafeNormal2D(),S=FVector::CrossProduct(Up,F);
                    const double Span=RegionSize*100./TileWidth;
                    const FVector Center=(U+V)*.5;
                    const int32 Col=FMath::FloorToInt(Center.Y/Span+TileWidth*.5),Line=FMath::FloorToInt(-Center.X/Span+TileWidth*.5);
                    if(!F.IsNearlyZero()&&Col>=0&&Col<TileWidth&&Line>=0&&Line<TileWidth&&
                       !ResidentPhotoMaterials.Contains(Line*TileWidth+Col)){
                        FFixtureSurface Start,Middle,End;
                        if(ReadMatchedRoad(U,F,0,false,Start)&&ReadMatchedRoad(V,F,0,false,End)&&
                           ReadMatchedRoad(Center,F,0,false,Middle)&&FMath::Abs(Middle.Z-(Start.Z+End.Z)*.5)<20.&&
                           FMath::Abs(Start.Width-End.Width)<.8&&Middle.Width>=2.5&&Middle.Width<=13.){
                            const FVector A(Start.Mid,Start.Z+3.),B(End.Mid,End.Z+3.);
                            const double L=FVector::Dist2D(A,B),W=Middle.Width*50.;
                            if(L>80.&&L<1480.){
                                // Thin, unpainted asphalt shoulder and drainage-dark seam.
                                // Fit inside the authored road mesh; no raised geometry or collision.
                                const FLinearColor Edge=Row.Detail==2?FLinearColor(.228f,.222f,.207f):FLinearColor(.116f,.108f,.098f);
                                const FLinearColor Seam(.064f,.061f,.055f);
                                for(double D:{-1.,1.}){
                                    const FVector P0=S*(D*(W-38.)),P1=S*(D*(W-8.)),Fold=S*(D*(W-13.));
                                    if(D>0){
                                        Quad(A+P0,B+P0,B+P1,A+P1,Edge);Quad(A+Fold,B+Fold,B+P1,A+P1,Seam);
                                    }else{
                                        Quad(B+P0,A+P0,A+P1,B+P1,Edge);Quad(B+Fold,A+Fold,A+P1,B+P1,Seam);
                                    }
                                }
                            }
                        }
                    }
                }
                if(Data.I.Num()>Old){bRoadFixtureRowDrawn=true;
                    if(FApp::IsUnattended()&&FParse::Param(FCommandLine::Get(),TEXT("NRCityClose"))&&RoadFixtureDrawn<72)
                        UE_LOG(LogTemp,Display,TEXT("NightRelay mapped paved parking aisle | %s | aisle shoulder detail"),*Row.Id);}
                FinishRow();Worked=true;continue;
            }
            if(bRailBatch){
                FHardwareScope Hardware(Data,TrackData);
                #include "NRTrackHardware.inl"
                if(Row.Grade<0){FinishRow();Worked=true;continue;}
                if(RoadEmbeddedRailIds.Contains(Row.Id)){FinishRow();Worked=true;continue;}
                const bool Beam=Row.Kind==Fixture::Mono,InPavement=Row.Kind==Fixture::TramFlush;
                // Helper: seat elevated tram/light-rail spans (e.g. Tamae-bashi) flush on
                // parallel road bridge deck(s) instead of lifting them +5.55m onto viaduct piers.
                auto SampleBridgeDeckForRail=[&](const FVector2D& Pt,const FVector2D& RailDir,int32 Grade,double& OutZ,double& OutSpanHalfL,double& OutSpanHalfR)->bool{
                    if(Beam||!(InPavement||Row.bStreetRail))return false;
                    const FVector2D RailRight(-RailDir.Y,RailDir.X);
                    bool HasL=false,HasR=false,Direct=false;
                    double BestDL=1.e9,BestDR=1.e9,ZL=0.,ZR=0.,EdgeL=0.,EdgeR=0.,ZDir=0.;
                    double BestAny=1.e9,ZAny=0.;bool HasAny=false;
                    for(const auto& Road:CachedBridgeDecks){
                        if(FMath::Abs(Road.Grade-Grade)>1)continue;
                        if(FMath::Abs(FVector2D::DotProduct(Road.Dir,RailDir))<.70)continue;
                        const double Along=FMath::Clamp(FVector2D::DotProduct(Pt-Road.A,Road.Dir),0.,Road.Length);
                        const FVector2D Closest=Road.A+Road.Dir*Along;
                        const double Lat=FVector2D::DotProduct(Closest-Pt,RailRight);
                        const double Dist=FMath::Abs(Lat),Half=Road.Half;
                        const double EndGap=FMath::Abs(FVector2D::DotProduct(Pt-Closest,RailDir));
                        if(EndGap>180.||Dist>2600.)continue;
                        const double T=Along/Road.Length;
                        const double Base=GroundHeight(Closest.X,Closest.Y)+FMath::Lerp(Road.Rise0,Road.Rise1,T);
                        const double Z=Viaducts.Level(Road.Key,T,Base)+5.+Road.Half*.0032;
                        if(Dist<=Half+280.){Direct=true;ZDir=Z;OutSpanHalfL=OutSpanHalfR=Row.GaugeM*50.+90.;}
                        if(Dist<BestAny&&Dist<=Half+1250.){HasAny=true;BestAny=Dist;ZAny=Z;}
                        if(Lat<0.&&Dist<BestDL){HasL=true;BestDL=Dist;ZL=Z;EdgeL=FMath::Max(0.,Dist-Half);}
                        if(Lat>0.&&Dist<BestDR){HasR=true;BestDR=Dist;ZR=Z;EdgeR=FMath::Max(0.,Dist-Half);}
                    }
                    if(HasL&&HasR&&BestDL+BestDR<=3800.){
                        OutZ=FMath::Lerp(ZL,ZR,BestDL/FMath::Max(1.,BestDL+BestDR));
                        OutSpanHalfL=FMath::Min(950.,EdgeL+55.);
                        OutSpanHalfR=FMath::Min(950.,EdgeR+55.);
                        return true;
                    }
                    if(Direct){OutZ=ZDir;return true;}
                    if(Grade>0&&HasAny){OutZ=ZAny;OutSpanHalfL=OutSpanHalfR=Row.GaugeM*50.+95.;return true;}
                    return false;
                };
                for(int32 J=1;J<Row.Shape.Num();++J){
                    FVector A0,B0,U,V;
                    if(!LocalPosition(Row.Shape[J-1],A0)||!LocalPosition(Row.Shape[J],B0)||!TerrainAt(A0,U)||!TerrainAt(B0,V))continue;
                    const FVector SegDir3=(V-U).GetSafeNormal2D();
                    const FVector2D SegDir2(SegDir3.X,SegDir3.Y);
                    const bool bTramCandidate=!Beam&&!Row.bRailSegregated&&(InPavement||Row.bStreetRail);
                    if(bTramCandidate&&(Row.Grade==0||CorridorGraph.IsOverWater(FVector2D((U+V)*.5),600.))&&!SegDir2.IsNearlyZero()&&CorridorGraph.CoversRail(FVector2D(U),FVector2D(V),SegDir2))continue;
                    double BridgeZA=0.,BridgeZB=0.,PadLA=0.,PadRA=0.,PadLB=0.,PadRB=0.;
                    bool bCorridorDeckRail=false;
                    bool bBridgeEmbedded=!SegDir2.IsNearlyZero()&&
                        SampleBridgeDeckForRail(FVector2D(U),SegDir2,Row.Grade,BridgeZA,PadLA,PadRA)&&
                        SampleBridgeDeckForRail(FVector2D(V),SegDir2,Row.Grade,BridgeZB,PadLB,PadRB);
                    if(!bBridgeEmbedded&&bTramCandidate&&Row.Grade==0&&!SegDir2.IsNearlyZero()){
                        double CZA=0.,CZB=0.;
                        const bool bHA=CorridorGraph.SampleDeckSurface(FVector2D(U),SegDir2,5.0,CZA);
                        const bool bHB=CorridorGraph.SampleDeckSurface(FVector2D(V),SegDir2,5.0,CZB);
                        if(bHA&&bHB){BridgeZA=CZA;BridgeZB=CZB;bBridgeEmbedded=true;bCorridorDeckRail=true;}
                    }
                    const auto Alt=[&](FVector& P){
                        if(Row.Grade>0&&!bBridgeEmbedded)P.Z+=100.*(Row.MappedHeight>0.?Row.MappedHeight:(Beam?4.4:3.8)+1.75*Row.Grade);
                    };
                    Alt(U);Alt(V);
                    if(bBridgeEmbedded){U.Z=BridgeZA;V.Z=BridgeZB;}
                    if(InPavement&&!bBridgeEmbedded){
                        if(!StreetScenery.IsValid()||!StreetScenery->Published)continue;
                        double ZA=0.,ZB=0.,Gap=0.;const auto& Surface=StreetScenery->Pavement;
                        if(!Surface.Sample(FVector2D(U),20.,ZA,Gap)||Gap>12.||!Surface.Sample(FVector2D(V),20.,ZB,Gap)||Gap>12.)continue;
                        U.Z=ZA;V.Z=ZB;
                    }
                    const FVector F=(V-U).GetSafeNormal2D(),S=FVector::CrossProduct(Up,F).GetSafeNormal();
                    const double L=FVector::Dist2D(U,V);
                    if(F.IsNearlyZero()||L<2.||L>3200.||FMath::Abs(V.Z-U.Z)>.46*L+3.||
                       FVector::DistSquared2D((U+V)*.5,RoadFixtureFocus)>FMath::Square(PageView*100.+700.))continue;
                    if(Beam){
                        const FLinearColor Stone(.47f,.50f,.52f),Shadow(.28f,.30f,.32f);
                        Prism(U-Up*52.,V-Up*52.,S*53.,75.,Stone);
                        for(double D:{-1.,1.})Prism(U-Up*33.+S*(D*54.),V-Up*33.+S*(D*54.),S*3.,20.,Shadow);
                        if(L>=720.&&Row.Id.EndsWith(TEXT(":0"))){
                            const FVector M=(U+V)*.5;FVector Floor;
                            if(TerrainAt(M,Floor)&&M.Z-Floor.Z>285.){
                                Piece(Floor,F,S,116.,143.,M.Z-Floor.Z-43.,Stone);
                                Piece(M-Up*103.,F,S,155.,282.,61.,Stone);
                            }
                        }
                    }else{
                        if(bBridgeEmbedded){
                            if(bCorridorDeckRail){
                                const FVector2D R(S);
                                const auto Joint=[&](FVector2D V0){ return (R|V0)>.82?V0:R; };
                                NRTransportRail::FAxis Axis{FVector2D(U),FVector2D(V),SegDir2,Joint(Row.RailA),Joint(Row.RailB),
                                    L,FMath::Clamp(double(Row.GaugeM)*50.,30.,90.),true,Row.bWire,false};
                                NRCorridorBuild::EmbeddedTrack(CorridorGraph.Paved,Data,Axis,Row.WireHeight>0.?Row.WireHeight*100.:525.);
                                continue;
                            }
                            // NEVER spawn a separate floating/stepping BridgeTramDeck slab!
                            // Verify live NRRoadDeck slab exists directly beneath each rail point and seat thin rails flush on it.
                            FCollisionQueryParams DeckQ(SCENE_QUERY_STAT(NRUnifiedRailSnap),true);
                            FHitResult HitA,HitB;
                            auto SnapToDeck=[&](FVector& P,FHitResult& Hit)->bool{
                                if(!GetWorld()->LineTraceSingleByChannel(Hit,P+Up*120.,P-Up*160.,ECC_Visibility,DeckQ))return false;
                                auto* Comp=Cast<UProceduralMeshComponent>(Hit.GetComponent());
                                if(!Comp||!Comp->ComponentHasTag(TEXT("NRRoadDeck")))return false;
                                P.Z=Hit.ImpactPoint.Z;return true;
                            };
                            if(!SnapToDeck(U,HitA)||!SnapToDeck(V,HitB))continue;
                            const FLinearColor Head(.58f,.62f,.65f,1.f),Groove(.028f,.030f,.034f,1.f);
                            const double HG=FMath::Clamp(double(Row.GaugeM)*50.,45.,85.);
                            for(double Hand:{-1.,1.}){
                                const FVector Off=S*(Hand*HG);
                                NRRoadRuntime::Panel(Data,U+Off-S*3.4+Up*2.0,V+Off-S*3.4+Up*2.0,V+Off+S*3.4+Up*2.0,U+Off+S*3.4+Up*2.0,Head);
                                NRRoadRuntime::Panel(Data,U+Off-S*6.2+Up*0.9,V+Off-S*6.2+Up*0.9,V+Off-S*3.4+Up*0.9,U+Off-S*3.4+Up*0.9,Groove);
                            }
                            continue;
                        }else if(Row.Grade>0){
                            const double BedWidth=Row.GaugeM*50.+53.;
                            const FLinearColor Slab(.32f,.34f,.35f),PierStone(.43f,.45f,.45f);
                            // The running head sits above a contiguous supporting slab,
                            // not a line of unsupported floating sleepers.
                            Prism(U-Up*64.,V-Up*64.,S*BedWidth,59.,Slab);
                            if(L>=540.&&Row.Id.EndsWith(TEXT(":0"))){
                                const auto Mid=(U+V)*.5;
                                FVector Foot;
                                if(TerrainAt(Mid,Foot)&&Mid.Z-Foot.Z>255.&&Mid.Z-Foot.Z<2600.){
                                    // Default nearer the rail centre so the supports do
                                    // not expand into perpendicular crossings.
                                    const double Height=Mid.Z-Foot.Z-62.;
                                    bool Blocked=false;double RoadZ=0.,Gap=0.;
                                    if(StreetScenery.IsValid()&&StreetScenery->Published&&
                                       StreetScenery->Pavement.Sample(FVector2D(Mid),85.,RoadZ,Gap)&&Gap<70.)Blocked=true;
                                    if(!Blocked){
                                        Piece(Foot,F,S,118.,98.,Height,PierStone);
                                        Piece(Mid-Up*68.,F,S,141.,BedWidth*1.72,45.,PierStone);
                                    }
                                }
                            }
                        }
                        #include "NRRunningTrack.inl"
                        if(Row.bWire){
                            const double H=100.*(Row.WireHeight>0.f?Row.WireHeight:((InPavement||bBridgeEmbedded)?5.25:5.7));
                            const FVector Z=Up*H;
                            Prism(U+Z,V+Z,S*1.1,1.3,Housing);
                            Prism(U+Z+Up*43.,V+Z+Up*43.,S*.7,.9,Steel);
                            if(!Row.bCrossing&&Row.BlendA>520.f&&Row.BlendB>520.f&&L>=750.&&Row.Id.EndsWith(TEXT(":0"))){
                                const FVector M=(U+V)*.5;
                                auto PoleClear=[&](const FVector& P){
                                    if(StreetScenery.IsValid()&&StreetScenery->Published){
                                        double PZ=0.,PG=0.;
                                        if(StreetScenery->Pavement.Sample(FVector2D(P),30.,PZ,PG)&&PG<20.)return false;
                                    }
                                    for(const auto& OtherRow:RoadFixtureRows){
                                        if((OtherRow.Kind!=Fixture::Railway&&OtherRow.Kind!=Fixture::TramFlush)||OtherRow.Grade!=Row.Grade||OtherRow.Id==Row.Id)continue;
                                        const double ClearDist=OtherRow.GaugeM*50.+55.;
                                        for(int32 QIdx=1;QIdx<OtherRow.Shape.Num();++QIdx){
                                            FVector OA,OB;
                                            if(!LocalPosition(OtherRow.Shape[QIdx-1],OA)||!LocalPosition(OtherRow.Shape[QIdx],OB))continue;
                                            const FVector2D OD(OB-OA),OR(P-OA);
                                            const double OT=FMath::Clamp(FVector2D::DotProduct(OR,OD)/FMath::Max(1.,OD.SizeSquared()),0.,1.);
                                            if((OD*OT-OR).SizeSquared()<ClearDist*ClearDist)return false;
                                        }
                                    }
                                    return true;
                                };
                                double PoleSign=0.;
                                if(PoleClear(M+S*197.))PoleSign=1.;
                                else if(PoleClear(M-S*197.))PoleSign=-1.;
                                if(PoleSign!=0.){
                                    Piece(M+S*(197.*PoleSign),F,S,12.,12.,H+72.,Steel);
                                    Piece(M+Up*(H+45.)+S*(97.*PoleSign),F,S,9.,209.,8.,Steel);
                                    Piece(M+Z,F,S,4.,4.,51.,Housing);
                                }
                            }
                        }
                    }
                }
                if(Data.I.Num()>Old){
                    bRoadFixtureRowDrawn=true;
                    if(FApp::IsUnattended()&&FParse::Param(FCommandLine::Get(),TEXT("NRCityClose"))&&RoadFixtureDrawn<48)
                        UE_LOG(LogTemp,Display,TEXT("NightRelay mapped rail | %s | %s | gauge %.3f m | wire %d | grade %d"),
                            *Row.Id,Beam?TEXT("monorail"):(InPavement||Row.bCrossing)?TEXT("embedded rail"):TEXT("ballasted or deck rail"),double(Row.GaugeM),int(Row.bWire),int(Row.Grade));
                }
                FinishRow();Worked=true;continue;
            }
            const auto Profile=NRRoadFixture::Profile(Row.Kind);bool Yield=false;
            for(int32 J=RoadFixtureSpanAt;J<Row.Shape.Num()&&RoadFixtureRowEmitted<NRRoadFixture::MaxSpans;++J){
                const int32 FirstModule=J==RoadFixtureSpanAt?RoadFixtureModuleAt:0;
                RoadFixtureSpanAt=J;RoadFixtureModuleAt=0;
                FVector A,B;
                if(!LocalPosition(Row.Shape[J-1],A)||!LocalPosition(Row.Shape[J],B)||FVector::DistSquared2D(A,B)>FMath::Square(65000.))continue;
                const auto L=NRRoadFixture::Around({(A.X-RoadFixtureFocus.X)/100.,(A.Y-RoadFixtureFocus.Y)/100.},
                    {(B.X-RoadFixtureFocus.X)/100.,(B.Y-RoadFixtureFocus.Y)/100.});
                if(!L.valid)continue;
                const auto U=FMath::Lerp(A,B,L.a),V=FMath::Lerp(A,B,L.b);const double Len=FVector::Dist2D(U,V);
                const FVector Dir=(V-U).GetSafeNormal2D(),Side=FVector::CrossProduct(Up,Dir).GetSafeNormal();
                if(Dir.IsNearlyZero())continue;
                const double Module=Row.Kind==Fixture::Tactile?31.:Row.Kind==Fixture::Curb?92.:Row.Kind==Fixture::Threshold?180.:310.;
                const int32 N=Row.Kind==Fixture::Tactile?NRRoadFixture::TactileModuleCount(Len):FMath::Clamp(FMath::CeilToInt(Len/Module),1,740);
                // Work the portions nearest the player first, never stretch a
                // strip to cover skipped, unsupported or distant source points.
                const double TCenter=FMath::Clamp(FVector::DotProduct(RoadFixtureFocus-U,Dir)/Len,0.,1.);
                const int32 First=FMath::Clamp(int32(TCenter*N),0,N-1);
                for(int32 K=FirstModule;K<2*N&&K<2*NRRoadFixture::MaxSpans&&RoadFixtureRowEmitted<NRRoadFixture::MaxSpans;++K){
                    if(Worked&&FPlatformTime::Seconds()>=Deadline){RoadFixtureModuleAt=K;Yield=true;break;}
                    Worked=true;
                    const int32 At=First+(K%2?-(K+1)/2:K/2);if(At<0||At>=N)continue;
                    const auto P=FMath::Lerp(U,V,double(At)/N),Q=FMath::Lerp(U,V,double(At+1)/N);
                    FVector G0,G1,Mid;double N0=0.,N1=0.,NM=0.;
                    if(!Ground(P,G0,N0)||!Ground(Q,G1,N1)||!Ground((P+Q)*.5,Mid,NM)||
                       !NRRoadFixture::Grade((G1.Z-G0.Z)/100.,FVector::Dist2D(G0,G1)/100.,N0,N1)||
                       FMath::Abs(Mid.Z-(G0.Z+G1.Z)*.5)>19.)continue;
                    // Source kerbs, warning tiles and guardrails are the
                    // last consumers of the same finished carriageway mask.
                    // Explicitly lowered seams may touch its boundary.
                    if(Row.Kind==Fixture::Guardrail||Row.Kind==Fixture::Curb||Row.Kind==Fixture::Tactile){
                        const bool Seam=Row.Kind==Fixture::Curb&&Row.Detail>=4;
                        const double Margin=Seam?-16.:Row.Kind==Fixture::Tactile?14.:6.;
                        bool Blocked=false;
                        for(const FVector& Foot:{G0,Mid,G1}){
                            if(CorridorGraph.Driving.Occupied(FVector2D(Foot),Foot.Z,Margin,134.)){Blocked=true;break;}
                        }
                        if(Blocked)continue;
                        double WalkFloor=0.;
                        if(CorridorGraph.WalkAt(FVector2D(Mid),Mid.Z,WalkFloor,3.)&&FMath::Abs(Mid.Z-WalkFloor)<36.){
                            // The integrated slab already includes the
                            // continuous kerb and guidance strip.
                            if((Row.Kind==Fixture::Curb&&!Seam)||
                               (Row.Kind==Fixture::Tactile&&Row.Detail!=1))continue;
                        }
                        if(!Seam&&Row.Kind!=Fixture::Tactile&&StreetScenery.IsValid()){
                            for(const auto& Opening:StreetScenery->CommittedOpenings){
                                if(FMath::Abs(Opening.Z-Mid.Z)<142.&&NRStreetFlow::Gap(FVector2D(Opening),FVector2D(G0),FVector2D(G1))<211.){
                                    Blocked=true;break;
                                }
                            }
                            if(Blocked)continue;
                        }
                    }
                    const auto Lift=Up*(100.*Profile.clearance);
                    if(Row.Kind==Fixture::Curb){
                        const FVector D=(G1-G0).GetSafeNormal();
                        if(Row.Detail>=4){
                            const bool bFlush=Row.Detail==4||Row.Detail==6;
                            const double ExplicitHeight=100.*NRRoadFixture::ExplicitCurbHeight(bFlush,Row.MappedHeight);
                            if(Row.Detail>=6){
                                const auto Aim=NRRoadFixture::Facing(Row.Bearing);
                                const FVector IntoRoad(Aim.x,Aim.y,0.);
                                FVector E0,E1,Middle;double Run0=0.,Run1=0.,MiddleNormal=0.;
                                if(!CrossingPavement(G0,IntoRoad,E0,Run0)||!CrossingPavement(G1,IntoRoad,E1,Run1)||
                                   FMath::Abs(Run0-Run1)>130.||!Ground((G0+G1+E0+E1)*.25,Middle,MiddleNormal)||
                                   FMath::Abs(Middle.Z-(G0.Z+G1.Z+E0.Z+E1.Z)*.25)>33.||
                                   !UpperDeckClear(G0,170.)||!UpperDeckClear(G1,170.))continue;
#if !UE_BUILD_SHIPPING
                                if(CurbWalkStart>0.&&CurbWalkPhase==0){
                                    FString WantedCurb;
                                    if(FParse::Value(FCommandLine::Get(),TEXT("NRCurbWalkId="),WantedCurb)&&
                                       Row.Id==WantedCurb&&FVector::Dist2D(G0,G1)>=42.){
                                        CurbWalkSeam=(G0+G1)*.5;CurbWalkEdge=(E0+E1)*.5;CurbWalkDir=IntoRoad;
                                        FVector Inner,Outer;double ARun=0.,BRun=0.;
                                        const FVector RoadProbe=CurbWalkEdge+IntoRoad*105.,SideProbe=CurbWalkSeam-IntoRoad*105.;
                                        bCurbWalkMapped=CrossingPavement(RoadProbe,IntoRoad,Inner,ARun)&&ARun<=5.&&
                                            (!CrossingPavement(SideProbe,IntoRoad,Outer,BRun)||BRun>45.);
                                    }
                                }
#endif
                                const auto ASeam=G0+Up*(1.35+ExplicitHeight),BSeam=G1+Up*(1.35+ExplicitHeight);
                                const FLinearColor StoneSeam(.43f,.425f,.40f);
                                if(FMath::Max(Run0,Run1)>15.){
                                    // Stay inside the sourced pedestrian approach. This
                                    // is a visual join, never a collision ramp or survey.
                                    Quad(ASeam,BSeam,E1,E0,StoneSeam);
                                }else{
                                    const FVector Across=IntoRoad*8.;
                                    Quad(E0-Across,E1-Across,E1+Across,E0+Across,StoneSeam);
                                }
                            }else if(bFlush){
                                const auto Across=Side*8.;
                                const auto ASeam=G0+Up*1.35,BSeam=G1+Up*1.35;
                                Quad(ASeam-Across,BSeam-Across,BSeam+Across,ASeam+Across,FLinearColor(.52f,.49f,.45f));
                            }else Kerb(G0+Lift+D*.48,G1+Lift-D*.48,Side,9.,ExplicitHeight,ExplicitHeight);
                            if(FApp::IsUnattended()&&FParse::Param(FCommandLine::Get(),TEXT("NRCityClose"))&&At==First&&RoadFixtureDrawn<90)
                                UE_LOG(LogTemp,Display,TEXT("NightRelay mapped curb transition | %s | %s | %s"),*Row.Id,bFlush?TEXT("flush"):TEXT("lowered"),
                                    Row.Detail>=6?TEXT("mapped crossing endpoint"):TEXT("mapped curb way"));
                        }else{
                            const double H=Row.MappedHeight>0.?Row.MappedHeight:Profile.height;const bool Low=Row.Detail==3;
                            Kerb(G0+Lift+D*.48,G1+Lift-D*.48,Side,50.*Profile.width,100.*NRRoadFixture::KerbHeight(H,Low,double(At)/N),100.*NRRoadFixture::KerbHeight(H,Low,double(At+1)/N));
                        }
                    }else if(Row.Kind==Fixture::Tactile){
                        if(StreetScenery.IsValid()&&StreetScenery->CommittedPads.ContainsByPredicate([&](const FVector& Center){
                            return FVector::DistSquared2D(Center,Mid)<FMath::Square(137.)&&FMath::Abs(Center.Z-Mid.Z)<76.;
                        }))continue;
                        FVector Inside;double Slope=0.;bool Fit=FVector::Dist2D(G0,G1)>25.;
                        for(double Edge:{-16.,16.})Fit=Fit&&Ground((P+Q)*.5+Side*Edge,Inside,Slope)&&FMath::Abs(Inside.Z-Mid.Z)<7.;
                        if(!Fit)continue;const FVector D=(G1-G0).GetSafeNormal();Tactile(G0+Lift+D*.4,G1+Lift-D*.4,Dir,Side,Row.Detail);
                    }else if(Row.Kind==Fixture::GuideEntry||Row.Kind==Fixture::GuideReturn){
                        const FLinearColor Tint=Row.Kind==Fixture::GuideEntry?FLinearColor(.049f,.36f,.95f):FLinearColor(.065f,.75f,.44f);
                        const FVector Head=(G1-G0).GetSafeNormal();
                        const FVector C=(G0+G1)*.5+Lift;
                        if(FVector::Dist2D(G0,G1)>=95.){
                            // Open chevron (not roadway paint) points in the
                            // source way's permitted travel direction.
                            const FVector Tip=C+Head*42.;
                            Quad(C-Head*23.-Side*65.,Tip,Tip-Head*14.,C-Head*23.-Side*49.,Tint);
                            Quad(Tip,C-Head*23.+Side*65.,C-Head*23.+Side*49.,Tip-Head*14.,Tint);
                        }
                    }else if(Row.Kind==Fixture::Guardrail){
                        NRRoadRuntime::FlutedRail(Data,G0+Lift,G1+Lift,Side,1,3.);
                        NRRoadRuntime::FlutedRail(Data,G0+Lift,G1+Lift,Side,-1,3.);
                        Piece(G0,Dir,Side,8.,7.,74.,Steel);
                        if(At%2==0)NRRoadRuntime::Stud(Data,G0+Up*76.,Dir,Side,5.);
                    }else Prism(G0+Lift,G1+Lift,Side*(50.*Profile.width),100.*Profile.height,EdgeTint);
                    ++RoadFixtureRowEmitted;
                }
                if(Yield)break;
            }
            bRoadFixtureRowDrawn|=Data.I.Num()>Old;
            if(Yield)break;
            FinishRow();
        }
    }
    const bool LastSlice=RoadFixtureIndex>=RoadFixturePending.Num();
    if((LastSlice&&RoadFixtureBuild.IsValid())||!Diodes.I.IsEmpty()||!TransitGlass.I.IsEmpty()||!TextRows.IsEmpty()||!TrackData.I.IsEmpty()||!Data.I.IsEmpty()||!Printed[0].I.IsEmpty()||!Printed[1].I.IsEmpty()||!EnamelFaces.I.IsEmpty()||!StationDeck.I.IsEmpty()||!BridgeTramDeck.I.IsEmpty()){ 
        if(!RoadFixtureBuild.IsValid())if(auto* M=MakeMesh(GetWorld())){
            M->SetCollisionEnabled(ECollisionEnabled::NoCollision);M->SetCastShadow(false);
            M->SetCanEverAffectNavigation(false);M->SetVisibility(false);RoadFixtureBuild=M;
        }
        if(auto* M=RoadFixtureBuild.Get()){
            if(!FixtureBuffers)FixtureBuffers=MakeShared<FFixtureBuffers>();
            FixtureBuffers->Flush(M,SurfaceMaterial.Get(),0,Data,LastSlice);
            FixtureBuffers->Flush(M,SurfaceMaterial.Get(),6,TrackData,LastSlice);
            if(!StationDeck.I.IsEmpty()){
                if(!RoadFixtureLive.IsValid())M->SetVisibility(true,true);
                auto* Deck=NewObject<UProceduralMeshComponent>(M->GetOwner());
                M->GetOwner()->AddInstanceComponent(Deck);Deck->SetupAttachment(M);
                Deck->SetCanEverAffectNavigation(false);Deck->SetCollisionEnabled(ECollisionEnabled::NoCollision);
                Deck->SetCollisionResponseToAllChannels(ECR_Ignore);Deck->SetCollisionResponseToChannel(ECC_Pawn,ECR_Block);
                Deck->ComponentTags.Add(TEXT("NRStationDeck"));Deck->SetVisibility(false);
                Deck->bUseComplexAsSimpleCollision=true;Deck->bUseAsyncCooking=false;Deck->RegisterComponent();
                StationDeck.Section(Deck,0,true);Deck->SetMaterial(0,SurfaceMaterial);
                if(!RoadFixtureLive.IsValid()){
                    Deck->SetVisibility(true);Deck->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
                    if(FApp::IsUnattended())UE_LOG(LogTemp,Display,TEXT("NightRelay station platform first publication"));
                }
            }
            if(!BridgeTramDeck.I.IsEmpty()){
                auto* TramDeck=NewObject<UProceduralMeshComponent>(M->GetOwner());
                M->GetOwner()->AddInstanceComponent(TramDeck);TramDeck->SetupAttachment(M);
                TramDeck->SetCanEverAffectNavigation(false);TramDeck->SetCollisionEnabled(ECollisionEnabled::NoCollision);
                TramDeck->ComponentTags.Add(TEXT("NRRoadDeck"));TramDeck->ComponentTags.Add(TEXT("NRBridgeTramDeck"));TramDeck->SetVisibility(false);
                TramDeck->bUseComplexAsSimpleCollision=true;TramDeck->bUseAsyncCooking=false;TramDeck->RegisterComponent();
                BridgeTramDeck.Section(TramDeck,0,true);TramDeck->SetMaterial(0,SurfaceMaterial);
                if(!RoadFixtureLive.IsValid()){
                    TramDeck->SetVisibility(true);TramDeck->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
                }
            }
            for(int32 Sheet=0;Sheet<2;++Sheet)if(!Printed[Sheet].I.IsEmpty()||LastSlice){
                auto* Atlas=NamedMaterial(Sheet?TEXT("M_NRJapanGuides"):TEXT("M_NRJapanSigns"));
                FixtureBuffers->Flush(M,Atlas?Atlas:SurfaceMaterial.Get(),Sheet+1,Printed[Sheet],LastSlice);
            }
            if(LastSlice||!EnamelFaces.I.IsEmpty()){
                auto* SignMat=NamedMaterial(TEXT("M_NREnamel"));
                FixtureBuffers->Flush(M,SignMat?SignMat:SurfaceMaterial.Get(),3,EnamelFaces,LastSlice);
            }
            FixtureBuffers->Flush(M,DiodeMaterial,4,Diodes,LastSlice);
            if(LastSlice||!TransitGlass.I.IsEmpty())FixtureBuffers->Flush(M,NamedMaterial(TEXT("M_NRTransitGlass")),5,TransitGlass,LastSlice);
            if(auto* FixtureOwner=M->GetOwner())for(const auto& Name:TextRows){
                bool NonASCII=false;for(const TCHAR Ch:Name.Text){if(Ch>127){NonASCII=true;break;}}
                if(NonASCII){
                    // Engine runtime composite font supplies CJK and other fallback glyphs.
                    // The labels are static; repaint once and cap simultaneous offscreen targets.
                    TInlineComponentArray<UWidgetComponent*> Existing;FixtureOwner->GetComponents(Existing);
                    if(Existing.Num()>=24)continue;
                    auto* Face=NewObject<UWidgetComponent>(FixtureOwner);
                    FixtureOwner->AddInstanceComponent(Face);Face->SetupAttachment(M);
                    Face->SetCollisionEnabled(ECollisionEnabled::NoCollision);Face->SetCanEverAffectNavigation(false);
                    const double Scale=FMath::Clamp(Name.Size/32.,.14,1.12);
                    Face->SetDrawSize(FVector2D(FMath::Clamp(Name.Text.Len()*44+32,160,1024),Name.Text.Contains(TEXT("\n"))?128:72));Face->SetPivot(FVector2D(.5,.5));
                    Face->SetRelativeTransform(FTransform(FRotationMatrix::MakeFromXZ(Name.Facing,Up).Rotator(),Name.Pos,FVector(Scale)));
                    Face->SetBlendMode(EWidgetBlendMode::Transparent);Face->SetManuallyRedraw(true);
                    Face->SetSlateWidget(SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Center)
                        [SNew(STextBlock).Font(NRSlateHUD::GetFont(32,true)).Text(FText::FromString(Name.Text))
                        .Justification(ETextJustify::Center).ColorAndOpacity(FSlateColor(FLinearColor(Name.Colour)))]);
                    Face->SetVisibility(false);Face->RegisterComponent();Face->RequestRedraw();
                    UE_LOG(LogTemp,Verbose,TEXT("NightRelay procedural sign | %s"),*Name.Text);
                    continue;
                }
                auto* Label=NewObject<UTextRenderComponent>(FixtureOwner);
                FixtureOwner->AddInstanceComponent(Label);Label->SetupAttachment(M);
                Label->SetCollisionEnabled(ECollisionEnabled::NoCollision);
                Label->SetRelativeLocation(Name.Pos);
                Label->SetRelativeRotation(FRotationMatrix::MakeFromXZ(Name.Facing,Up).Rotator());
                Label->SetText(FText::FromString(Name.Text));Label->SetHorizontalAlignment(EHTA_Center);
                Label->SetVerticalAlignment(EVRTA_TextCenter);Label->SetWorldSize(Name.Size);
                Label->SetTextRenderColor(Name.Colour);Label->SetVisibility(false);Label->RegisterComponent();
                UE_LOG(LogTemp,Verbose,TEXT("NightRelay procedural sign | %s"),*Name.Text);
                if(FApp::IsUnattended()&&FParse::Param(FCommandLine::Get(),TEXT("NRCityClose")))
                    UE_LOG(LogTemp,Display,TEXT("NightRelay sign face cm | X %.2f Y %.2f Z %.2f | N %.4f %.4f"),Name.Pos.X,Name.Pos.Y,Name.Pos.Z,Name.Facing.X,Name.Facing.Y);
            }
        }
    }
    if(RoadFixtureIndex>=RoadFixturePending.Num()){
        // A page can arrive before its bridge or kerb. Do not tear down
        // valid signs while an incomplete replacement has no support.
        if(!RoadFixtureBuild.IsValid()&&RoadFixtureLive.IsValid()&&
           (!StreetScenery.IsValid()||StreetScenery->Phase||NewSites||bFixtureWantsDeck)){
            bRoadFixtureDirty=true;RoadFixtureNextRebuildAt=Now+1.35;
            return;
        }
        if(auto* M=RoadFixtureLive.Get())if(auto* FixtureActor=M->GetOwner())FixtureActor->Destroy();
        RoadFixtureLive=RoadFixtureBuild;RoadFixtureBuild.Reset();
        if(RoadFixtureLive.IsValid())StreetSignals=MoveTemp(NextSignals);else StreetSignals.Reset();
        if(auto* M=RoadFixtureLive.Get()){
            auto* BuiltOwner=M->GetOwner();if(!IsValid(BuiltOwner))return;
            TInlineComponentArray<UProceduralMeshComponent*> Parts;BuiltOwner->GetComponents(Parts);
            for(auto* Deck:Parts){
                if(Deck->ComponentHasTag(TEXT("NRStationDeck")))Deck->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
                else if(Deck->ComponentHasTag(TEXT("NRBridgeTramDeck")))Deck->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
            }
            M->SetVisibility(true,true);
        }
        RoadFixtureVisible=RoadFixtureLive.IsValid()?RoadFixtureDrawn:0;
        RoadFixtureStatus=FString::Printf(TEXT("road fixtures: %d/%d mapped, shape approx. | %s"),RoadFixtureVisible,RoadFixturePending.Num(),*RoadFixtureSource);
        UE_LOG(LogTemp,Display,TEXT("NightRelay %s"),*RoadFixtureStatus);
    }
}
