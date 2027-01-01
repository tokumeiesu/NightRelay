// Included beside the existing roadway mesh builder to reuse its material,
// local ground sampling and ownership. Visual only; never changes collision.
#include "NRPavementPaint.inl"
void ANRGameMode::ClearRoadPaint(){
    PaintRead=TFuture<FPaintPage>();
    PaintRows.Reset();PaintSeen.Reset();PaintReferences.Reset();++PaintReferenceSerial;
    StreetNation.Reset();StreetTrafficSide.Reset();
    if(auto* Paint=RoadPaintSurface.Get())if(auto* PaintActor=Paint->GetOwner())PaintActor->Destroy();
    RoadPaintSurface.Reset();
    PaintTile=FIntPoint(-1,-1);PaintFileStamp=FDateTime();NextRoadPaintPoll=0.;PaintCursor=PaintSection=0;bPaintPagePending=false;
}
void ANRGameMode::UpdateRoadPaint(const FVector& Player,FIntPoint Tile){
    if(bObservedFullScene){if(PaintTile.X>=0)ClearRoadPaint();return;}
    if(!GroundGameplayReady()||Tile.X<0||Tile.X>=16384||Tile.Y<0||Tile.Y>=16384)return;
    if(!SurfaceMaterial)SurfaceMaterial=Surface();
    if(!SurfaceMaterial)return;
    const double Now=FPlatformTime::Seconds();
    if(Tile!=PaintTile||PaintRegionEpoch!=RegionEpoch){ClearRoadPaint();PaintTile=Tile;PaintRegionEpoch=RegionEpoch;PaintPavingGeneration=PavingGeneration;}
    if(Now<NextRoadPaintPoll&&PaintPavingGeneration==PavingGeneration)return;
    NextRoadPaintPoll=Now+3.;
    const FString File=FPaths::Combine(WorldDir(),TEXT("road-fixtures-v1"),FString::Printf(TEXT("14-%d-%d.json"),Tile.X,Tile.Y));
    auto& FS=IFileManager::Get();
    const FDateTime Stamp=FS.GetTimeStamp(*File),HashStamp=FS.GetTimeStamp(*(File+TEXT(".sha256")));
    const int64 Size=FS.FileSize(*File);
    if(Size<1||Size>1024*1024){if(RoadPaintSurface.IsValid()){ClearRoadPaint();NextRoadPaintPoll=Now+3.;}return;}
    const bool PavingChanged=PaintPavingGeneration!=PavingGeneration;
    const bool Resident=PaintFileStamp==Stamp&&PaintHashStamp==HashStamp&&FVector::DistSquared2D(Player,PaintOrigin)<FMath::Square(6500.);
    const bool Continuing=!PavingChanged&&Resident&&bPaintPagePending;
    if(!PavingChanged&&Resident&&!bPaintPagePending)return;
    if(!Resident){
        if(!PaintRead.IsValid()){
            const auto Geo=GeographicPosition(Player);
            PaintRead=Async(EAsyncExecution::ThreadPool,[File,Size,Stamp,HashStamp,Tile,Player,Geo](){
                FPaintPage Page;
                auto& Reader=IFileManager::Get();
                TSharedPtr<FJsonObject> Root;
        FString Hash,Json;TArray<uint8> Bytes;
        const int64 HashSize=Reader.FileSize(*(File+TEXT(".sha256")));
        if(HashSize<64||HashSize>128||!FFileHelper::LoadFileToString(Hash,*(File+TEXT(".sha256")))||
           !FFileHelper::LoadFileToArray(Bytes,*File)||Bytes.Num()!=Size||Reader.GetTimeStamp(*File)!=Stamp||Reader.GetTimeStamp(*(File+TEXT(".sha256")))!=HashStamp)return Page;
        Hash.TrimStartAndEndInline();
        if(Hash.Len()!=64||!NRSHA256::Matches(NRSHA256::Hash(Bytes.GetData(),std::size_t(Bytes.Num())),*Hash,Hash.Len()))return Page;
        FFileHelper::BufferToString(Json,Bytes.GetData(),Bytes.Num());
        double Schema=0,X=-1,Y=-1,Z=0;FString Source;
        const TSharedPtr<FJsonObject>* Cell=nullptr;const TArray<TSharedPtr<FJsonValue>>* MarksCheck=nullptr;
        if(!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json),Root)||!Root.IsValid()||
           !Root->TryGetNumberField(TEXT("schema"),Schema)||Schema!=1||!Root->TryGetObjectField(TEXT("tile"),Cell)||!Cell||!Cell->IsValid()||
           !(*Cell)->TryGetNumberField(TEXT("x"),X)||X!=Tile.X||!(*Cell)->TryGetNumberField(TEXT("y"),Y)||Y!=Tile.Y||
           !(*Cell)->TryGetNumberField(TEXT("z"),Z)||Z!=14||
           !Root->TryGetStringField(TEXT("source"),Source)||!Source.Contains(TEXT("OpenStreetMap"))||Source.Len()>180||
           !Root->TryGetArrayField(TEXT("marks"),MarksCheck)||!MarksCheck||MarksCheck->Num()>1024)return Page;
                Page.Origin=Player;Page.Stamp=Stamp;Page.HashStamp=HashStamp;
                Root->TryGetStringField(TEXT("trafficCountry"),Page.Nation);
                Root->TryGetStringField(TEXT("trafficSide"),Page.Side);
                if(!NRStreetPages::Select(File,Root,TEXT("marks"),Tile,Geo,340.,Page.Rows))Page.Rows=*MarksCheck;
                Page.bValid=true;
                return Page;
            });
            NextRoadPaintPoll=Now+.04;return;
        }
        if(!PaintRead.IsReady()){NextRoadPaintPoll=Now+.04;return;}
        auto Page=PaintRead.Get();PaintRead=TFuture<FPaintPage>();
        if(!Page.bValid||Page.Stamp!=Stamp||Page.HashStamp!=HashStamp||FVector::DistSquared2D(Page.Origin,Player)>FMath::Square(6500.))return;
        PaintRows=MoveTemp(Page.Rows);StreetNation=MoveTemp(Page.Nation);StreetTrafficSide=MoveTemp(Page.Side);
        PaintOrigin=Page.Origin;
    }
    if(!Continuing){
        if(auto* Paint=RoadPaintSurface.Get())if(auto* PaintActor=Paint->GetOwner())PaintActor->Destroy();
        RoadPaintSurface.Reset();PaintCursor=PaintSection=0;
        PaintSeen.Reset();PaintReferences.Reset();++PaintReferenceSerial;
    }
    const auto* Marks=&PaintRows;
    const int32 OldReferences=PaintReferences.Num();
    FNRMeshData Data;TSet<FString> AgencyCredits;int32 Built=0,BoundCrossings=0,BoundStops=0,BoundZebras=0,Agency=0;
    const double Deadline=FPlatformTime::Seconds()+Pacing.Slice(.003,.00048);
    // The external globe has no local pavement mesh. Only observed linear
    // markings may use its collision surface, never a synthetic crossing.
    auto SampleEarth=[&](NRRoadPaint::XY P,double& Z){
        if(!bEarthPreview){Z=0.;return true;}
        FCollisionQueryParams Query(SCENE_QUERY_STAT(NRObservedPaint),false);
        if(const auto* PC=GetWorld()->GetFirstPlayerController())if(const APawn* Pawn=static_cast<APawn*>(PC->GetPawn()))Query.AddIgnoredActor(Pawn);
        FHitResult Hit;const FVector XY(P.x,P.y,Player.Z);
        if(!GetWorld()->LineTraceSingleByChannel(Hit,XY+FVector(0,0,9000.),XY-FVector(0,0,9000.),ECC_Visibility,Query)||
           !Hit.GetActor()||Hit.GetActor()!=EarthTerrain.Get()||Hit.ImpactNormal.Z<.82)return false;
        Z=Hit.ImpactPoint.Z+3.;return true;
    };
    for(;PaintCursor<Marks->Num();++PaintCursor){
        if(Built>=(bEarthPreview?10:48)||Data.V.Num()>=2400||FPlatformTime::Seconds()>Deadline)break;
        const auto& Row=(*Marks)[PaintCursor];
        const TSharedPtr<FJsonObject>* Mark=nullptr;const TArray<TSharedPtr<FJsonValue>>* Shape=nullptr;
        FString Id,Kind,Tag;
        if(!Row.IsValid()||!Row->TryGetObject(Mark)||!Mark||!Mark->IsValid()||
           !(*Mark)->TryGetStringField(TEXT("id"),Id)||Id.IsEmpty()||Id.Len()>128||PaintSeen.Contains(Id)||
           !(*Mark)->TryGetStringField(TEXT("kind"),Kind)||!(*Mark)->TryGetStringField(TEXT("sourceTag"),Tag)||
           !(*Mark)->TryGetArrayField(TEXT("shape"),Shape)||!Shape||Shape->Num()<1||Shape->Num()>8)continue;
        const bool Site=Kind==TEXT("crossing-omit")||Kind==TEXT("crossing-site");
        if(!Site&&Shape->Num()<2)continue;
        const auto Type=NRRoadPaint::Type(TCHAR_TO_UTF8(*Kind),TCHAR_TO_UTF8(*Tag));
        // Approximated lane/opposing centerlines are rendered natively inside M_NRAsphalt
        // so they never duplicate, Z-fight, or pop in/out when RoadPaintSurface polls.
        if((Type==NRRoadPaint::Kind::None&&!Site)||Type==NRRoadPaint::Kind::LaneApprox||
           Type==NRRoadPaint::Kind::OpposingApprox||Type==NRRoadPaint::Kind::OpposingDeck)continue;
        PaintSeen.Add(Id);
        std::vector<NRRoadPaint::XY> Way;
        bool Valid=true,Owned=false;
        for(const auto& Node:*Shape){
            const TArray<TSharedPtr<FJsonValue>>* Pair=nullptr;double Lon=0,Lat=0;FVector Local;
            if(!Node.IsValid()||!Node->TryGetArray(Pair)||!Pair||Pair->Num()!=2||!(*Pair)[0].IsValid()||!(*Pair)[1].IsValid()||
                !(*Pair)[0]->TryGetNumber(Lon)||!(*Pair)[1]->TryGetNumber(Lat)||!LocalPosition(FVector2D(Lat,Lon),Local)||
                FVector::DistSquared2D(PaintOrigin,Local)>FMath::Square(33000.)){Valid=false;break;}
            const auto M=NRWorldContext::WebMercator14(Lat,Lon);
            Owned|=int32(M.x)==Tile.X&&int32(M.y)==Tile.Y;
            Way.push_back({Local.X,Local.Y});
        }
        if(!Valid||!Owned||Way.empty())continue;
        const FVector2D SiteA(Way.front().x,Way.front().y),SiteB(Way.back().x,Way.back().y);
        bool OnDeck=false;
        (*Mark)->TryGetBoolField(TEXT("deckCrossing"),OnDeck);
        if(Site){
            double Width=0.;
            if(!(*Mark)->TryGetNumberField(TEXT("crosswalkWidthM"),Width)||!(Width>=1.&&Width<=10.))Width=0.;
            if(!bEarthPreview)PaintReferences.Add({SiteA,SiteB,uint8(Kind==TEXT("crossing-omit")?2:(Tag==TEXT("crossing:markings=lines")?6:5)),Width*100.,OnDeck});
            continue;
        }
        std::vector<NRRoadPaint::Quad> Quads;
        double DashPhaseCm=-1.;
        if(!(*Mark)->TryGetNumberField(TEXT("dashPhaseCm"),DashPhaseCm))DashPhaseCm=-1.;
        double PaintWidthCm=-1.;
        if(!(*Mark)->TryGetNumberField(TEXT("paintWidthCm"),PaintWidthCm))PaintWidthCm=-1.;
        using K=NRRoadPaint::Kind;
        const bool Crossing=Type==K::Zebra||Type==K::CrossingLines;
        if(bEarthPreview&&NRRoadPaint::PavementOnly(Type))continue;
        FString Profile;double WalkWidth=-1.;
        (*Mark)->TryGetStringField(TEXT("paintProfile"),Profile);
        if(Crossing&&(!(*Mark)->TryGetNumberField(TEXT("crosswalkWidthM"),WalkWidth)||!(WalkWidth>=.8&&WalkWidth<=12.)))
            WalkWidth=-1.;
        // Retain the location even if the raw mark cannot be clipped to a
        // continuous ribbon. The final local mesh may have arrived later.
        double MappedLevel=1.e12;
        if(Crossing&&!bEarthPreview){
            PaintReferences.Add({SiteA,SiteB,uint8(Type==K::CrossingLines?6:5),WalkWidth*100.,OnDeck});
            const auto Cuts=CorridorGraph.Driving.CrossedStrips(SiteA,SiteB,OnDeck);
            // Resolve split crossings against the final visible road surfaces
            // after streaming. A continuous strip would cover the refuge too.
            if(OnDeck||Cuts.Num()>1)continue;
            if(Cuts.Num()==1){
                const auto& Cut=Cuts[0];
                const auto& Drive=CorridorGraph.Driving.Strips[Cut.Strip];
                if(Drive.Has(NRDriveSpace::Paired)||Drive.Median>45.||
                    (SiteA-SiteB).Size()<Cut.Half*1.70)continue;
                MappedLevel=Cut.Z;
            }
        }
        if(Crossing&&!bEarthPreview&&!NRRoadPaint::FitCrossing(Way,WalkWidth*100.,[&](NRRoadPaint::XY P,double& SurfaceZ) {
            double Gap=0.;
            return CorridorGraph.Paved.Sample({P.x,P.y},0.,SurfaceZ,Gap)&&
                   (MappedLevel>1.e11||FMath::Abs(SurfaceZ-MappedLevel)<144.);
        }))continue;
        if(!NRRoadPaint::Drape(Type,Way,SampleEarth,Quads,DashPhaseCm,PaintWidthCm,WalkWidth*100.,Profile==TEXT("JP-107")))continue;
        const bool Yellow=Type==K::YellowLane||Type==K::YellowEdge||Type==K::DashYellow||Type==K::AgencyYellow;
        const auto Colour=Yellow?FLinearColor(.68f,.4f,0.f,1.f):(CityAsphaltMaterial?FLinearColor(.8f,.8f,0.f,1.f):FLinearColor(.72f,.71f,.68f,1.f));
        if(!bEarthPreview){
            FString MarkKey;
            if(Crossing||Type==K::StopLine){
                auto A=Way.front(),B=Way.back();
                if(A.x>B.x||(A.x==B.x&&A.y>B.y))Swap(A,B);
                MarkKey=FString::Printf(TEXT("paint/%d/%d/%d/%d/%d"),int(Crossing),FMath::RoundToInt32(A.x/35.),
                    FMath::RoundToInt32(A.y/35.),FMath::RoundToInt32(B.x/35.),FMath::RoundToInt32(B.y/35.));
                if(PaintSeen.Contains(MarkKey))continue;
            }
            if(!NRPavementPaint::Project(CorridorGraph.Paved,Quads,Colour,Crossing,Data,Crossing?.68:0.,MappedLevel))continue;
            if(Crossing)PaintReferences.Last()={FVector2D(Way.front().x,Way.front().y),FVector2D(Way.back().x,Way.back().y),1,WalkWidth*100.};
            else if(Type==K::StopLine||Type==K::GoreOutline||Type==K::GoreHatch||Type==K::TurnApproach)
                PaintReferences.Add({SiteA,SiteB,uint8(Type==K::StopLine?3:4),0.});
            if(!MarkKey.IsEmpty())PaintSeen.Add(MoveTemp(MarkKey));
            if(Type==K::StopLine)++BoundStops;
            else if(Type==K::Zebra)++BoundZebras;
            else if(Type==K::CrossingLines)++BoundCrossings;
        }else for(const auto& Q:Quads){
            const int32 Base=Data.V.Num();
            for(const auto& P:Q)Data.Vertex(FVector(P.xy.x,P.xy.y,P.z),FVector::UpVector,FVector2D(P.xy.x*.01,P.xy.y*.01),Colour,FVector::ForwardVector);
            Data.I.Append({Base,Base+1,Base+2,Base+1,Base+3,Base+2});
        }
        ++Built;
        if(Type==NRRoadPaint::Kind::AgencyWhite||Type==NRRoadPaint::Kind::AgencyYellow){
            ++Agency;
            FString Provider;
            if(Tag.StartsWith(TEXT("agency=seattle-sdot;")))Provider=TEXT("City of Seattle / SDOT Longitudinal Markings");
            else if(!(*Mark)->TryGetStringField(TEXT("providerLabel"),Provider)||Provider.Len()>115||Provider.Contains(TEXT("\n"))||Provider.Contains(TEXT("\r")))Provider.Reset();
            if(!Provider.IsEmpty())AgencyCredits.Add(Provider);
        }
    }
    if(OldReferences!=PaintReferences.Num())++PaintReferenceSerial;
    PaintBuiltAt=Now;PaintPavingGeneration=PavingGeneration;PaintFileStamp=Stamp;PaintHashStamp=HashStamp;
    bPaintPagePending=PaintCursor<Marks->Num();
    if(bPaintPagePending)NextRoadPaintPoll=Now+.025;
    else NextRoadPaintPoll=Now+8.;
    if(Data.I.IsEmpty())return;
    if(BoundStops>0)UE_LOG(LogTemp,Display,TEXT("NightRelay: %d mapped stop lines clipped onto ground asphalt"),BoundStops);
    if(BoundZebras>0)UE_LOG(LogTemp,Display,TEXT("NightRelay: %d mapped zebra crosswalks clipped onto ground asphalt"),BoundZebras);
    if(BoundCrossings>0)UE_LOG(LogTemp,Display,TEXT("NightRelay: %d parallel crosswalks clipped onto ground asphalt"),BoundCrossings);
    if(!RoadPaintSurface.IsValid())RoadPaintSurface=MakeMesh(GetWorld());
    if(auto* Paint=RoadPaintSurface.Get()){
        Paint->SetCollisionEnabled(ECollisionEnabled::NoCollision);Paint->SetCanEverAffectNavigation(false);Paint->SetCastShadow(false);
        auto* Batch=NewObject<UProceduralMeshComponent>(Paint->GetOwner());
        Paint->GetOwner()->AddInstanceComponent(Batch);Batch->SetupAttachment(Paint);
        Batch->SetCollisionEnabled(ECollisionEnabled::NoCollision);Batch->SetCanEverAffectNavigation(false);Batch->SetCastShadow(false);
        Batch->SetMaterial(0,CityAsphaltMaterial?static_cast<UMaterialInterface*>(CityAsphaltMaterial.Get()):SurfaceMaterial.Get());
        Batch->RegisterComponent();Data.Section(Batch,0,false);++PaintSection;
        const FString Credit=TEXT("OpenStreetMap contributors (ODbL)");
        if(!VectorSource.Contains(Credit))VectorSource+=(VectorSource.IsEmpty()?TEXT(""):TEXT(" | "))+Credit;
        for(const auto& ProviderCredit:AgencyCredits)if(!VectorSource.Contains(ProviderCredit))VectorSource+=TEXT(" | ")+ProviderCredit;
        UE_LOG(LogTemp,Verbose,TEXT("NightRelay: %d source-mapped roadway paint features, %d agency dash fragments"),Built,Agency);
    }
}
