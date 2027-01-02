// The game thread owns only textures and scheduling. All file reads, source
// selection, receipt checks and JPEG decoding take place on pool workers.
namespace NRAtlas {
// Project many annotations in a common frame. At high zoom even one
// float conversion in the geographic basis can move a street by metres.
struct FView {
    FVector East,North,Center;
    double Lat,Lon,LatRange,LonRange;
    FView(double Phi,double Lambda,double Rim):Lat(Phi),Lon(Lambda){
        const double A=FMath::DegreesToRadians(Phi),B=FMath::DegreesToRadians(Lambda);
        const double S=std::sin(A),C=std::cos(A),T=std::sin(B),D=std::cos(B);
        East={-T,D,0.};North={-S*D,-S*T,C};Center={C*D,C*T,S};
        LatRange=Rim>=1.?180.:FMath::RadiansToDegrees(std::asin(Rim))+.00002;
        LonRange=Rim>=C?180.:FMath::RadiansToDegrees(std::asin(Rim/C))+.00002;
    }
    static FVector Unit(double Latitude,double Longitude){
        const double A=FMath::DegreesToRadians(Latitude),B=FMath::DegreesToRadians(Longitude);
        const double C=std::cos(A);
        return {C*std::cos(B),C*std::sin(B),std::sin(A)};
    }
    bool MaySee(const FVector2D& Geo)const{
        if(FMath::Abs(Geo.X-Lat)>LatRange)return false;
        const double X=FMath::Abs(Geo.Y-Lon);
        return FMath::Min(X,360.-X)<=LonRange;
    }
    FVector Project(const FVector& V)const{
        return {FVector::DotProduct(V,East),FVector::DotProduct(V,North),FVector::DotProduct(V,Center)};
    }
    FVector Project(const FVector2D& V)const{return Project(Unit(V.X,V.Y));}
};
#include "NRAtlasGeography.inl"
struct FTile{
    int32 Z=0,X=0,Y=0;
    FString Key;
    double Priority=0.;
    static FTile Make(int32 Z,int32 X,int32 Y,double P){
        return {Z,X,Y,Z?FString::Printf(TEXT("%d-%d-%d"),Z,X,Y):FString(TEXT("earth")),P};
    }
};
struct FResult{
    FNRDecodedGroundPhoto Pixels;
    FString Credit,Version,Source;
    bool Invalidate=false,Unchanged=false;
};
inline FResult Decode(const FTile& Tile,const FString& Base,IImageWrapperModule& Module,const std::atomic_bool& Stop,
                      const FString& LastVersion,const FString& LastSource,const FString& LastCredit){
    FResult Out;
    const auto& K=Tile.Key;
    const auto Dir=FPaths::Combine(Base,TEXT("map-atlas"));
    auto Load=[&](const FString& Path,const FString& Digest=FString(),const FString& Version=FString(),
                  const FString& Credit=FString()){
        if(Stop.load())return false;
        if(!LastSource.IsEmpty()&&Path==LastSource&&LastVersion==Version&&LastCredit==Credit){
            Out.Unchanged=true;Out.Invalidate=false;return true;
        }
        auto Decoded=DecodeGroundPhoto(Path,false,0,Module,Stop,EImageFormat::JPEG,Digest);
        if(Decoded.Pixels.IsEmpty())return false;
        Out.Pixels=MoveTemp(Decoded);Out.Credit=Credit;Out.Version=Version;Out.Source=Path;return true;
    };
    if(Tile.Z==0){
        // Always keep the equirectangular satellite mosaic beneath detailed imagery.
        Load(FPaths::Combine(Dir,TEXT("earth.jpg")));return Out;
    }
    if(Tile.Z==18){
        const auto Shared=ReadSharedPhoto(FIntPoint(Tile.X/2,Tile.Y/2));
        if(!Shared.Id.IsEmpty()){
            const int32 I=(Tile.X%2)+(Tile.Y%2)*2;
            const FString Photo=FPaths::Combine(Dir,TEXT("shared-")+K+TEXT("-")+Shared.Hashes[I]+TEXT(".jpg"));
            if(Load(Photo,Shared.Hashes[I],Shared.Id,Shared.Credit))return Out;
        }
        Out.Invalidate=!LastVersion.IsEmpty();
    }
    const auto Region=FPaths::Combine(Base,TEXT("regions"),K);
    const auto Ext=FPaths::Combine(Dir,TEXT("external-")+K+TEXT(".jpg"));
    if(Tile.Z>=16){
        FString Credit,Hash;
        if(FFileHelper::LoadFileToString(Credit,*(Ext+TEXT(".credit")))&&!Credit.IsEmpty()&&Credit.Len()<=180&&
           !Credit.Contains(TEXT("\n"))&&!Credit.Contains(TEXT("\r"))&&
           FFileHelper::LoadFileToString(Hash,*(Ext+TEXT(".sha256")))){
            Hash.TrimStartAndEndInline();
            if(Hash.Len()==64&&Load(Ext,Hash,TEXT("external-")+Hash,Credit))return Out;
        }
        if(LastSource==Ext)Out.Invalidate=true;
    }
    for(const FString& Prefix:{FString(TEXT("swiss-")),FString(),FString(TEXT("eox-")),FString(TEXT("s2-"))}){
        if(Prefix==TEXT("eox-")&&FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_NONCOMMERCIAL"))==TEXT("0"))continue;
        if(Load(FPaths::Combine(Dir,Prefix+K+TEXT(".jpg"))))return Out;
    }
    if(Tile.Z>=6&&Tile.Z<8&&Load(FPaths::Combine(Dir,TEXT("nasa-")+K+TEXT(".jpg"))))return Out;
    if(Tile.Z==14){
        if(Load(FPaths::Combine(Region,TEXT("swiss-photo.jpg")))||Load(FPaths::Combine(Region,TEXT("photo.jpg"))))return Out;
        FString Hash,By;
        if(ReadTemporalGroundAtlas(Region,K,Hash,By)&&Load(FPaths::Combine(Region,TEXT("temporal-photo.jpg")),Hash,Hash,By))return Out;
        Out.Invalidate=!LastVersion.IsEmpty();
        Load(FPaths::Combine(Region,TEXT("sentinel-photo.jpg")));
    }
    return Out;
}
struct FJob{
    FTile Tile;
    TFuture<FResult> Result;
};
// Snapshot annotations only when the streamed sources change. The geographical
// search window may straddle +/-180°, so index latitude, then wrap longitude.
struct FNameIndex{
    struct FMark {ANRGameMode::FMapName Value;FVector Unit;};
    TArray<FMark> Shops,Buildings;
    TWeakObjectPtr<ANRGameMode> Owner;
    uint64 Version=0;
    bool HaveBuildings=false;
    void Sync(ANRGameMode* Game,bool NeedBuildings){
        auto Pack=[](TArray<FMark>& To,const TArray<ANRGameMode::FMapName>& Items){
            for(const auto& It:Items)To.Add(FMark{It,FView::Unit(It.Geo.X,It.Geo.Y)});
        };
        auto Compare=[](const FMark& A,const FMark& B){return A.Value.Geo.X<B.Value.Geo.X;};
        if(Owner.Get()!=Game||Version!=Game->MapNamesVersion()){
            Shops.Reset();Buildings.Reset();HaveBuildings=false;
            Owner=Game;Version=Game->MapNamesVersion();
            Pack(Shops,Game->MapPlaceNames());Shops.Sort(Compare);
        }
        if(NeedBuildings&&!HaveBuildings){
            Pack(Buildings,Game->MapContextBuildingNames());
            for(const auto& Tile:Game->MapBuildingNames())Pack(Buildings,Tile.Value);
            Buildings.Sort(Compare);HaveBuildings=true;
        }
    }
    template<class F>void Select(const FView& View,bool Detailed,F Emit)const{
        auto Range=[&](const TArray<FMark>& List){
            int32 Lo=0,Hi=List.Num();
            while(Lo<Hi){
                const int32 Mid=Lo+(Hi-Lo)/2;
                if(List[Mid].Value.Geo.X<View.Lat-View.LatRange)Lo=Mid+1;
                else Hi=Mid;
            }
            for(int32 I=Lo;I<List.Num();++I){
                const auto& Mark=List[I];const auto& Geo=Mark.Value.Geo;
                if(Geo.X>View.Lat+View.LatRange)break;
                if(View.MaySee(Geo))Emit(Mark.Value,View.Project(Mark.Unit));
            }
        };
        Range(Shops);if(Detailed)Range(Buildings);
    }
};
struct FResident{
    int32 Z=0,X=0,Y=0;
    int64 Bytes=0;
    double Used=0.;
    FString Source;
};
}
struct ANRHUD::FAtlasStream{
    TSharedPtr<std::atomic_bool,ESPMode::ThreadSafe> Stop=MakeShared<std::atomic_bool,ESPMode::ThreadSafe>(false);
    TArray<NRAtlas::FJob> Jobs;
    TMap<FString,NRAtlas::FResident> Resident;
    TMap<FString,double> Probe;
    TSet<FString> InFlight,Visible;
    TArray<FVector> RoadUnit;
    TArray<ANRGameMode::FMapPhotoFrame> Ground;
    TArray<FString> GroundCredits;
    bool SharedOnScreen=false;
    const ANRGameMode::FMapPhotoFrame* Shared(int32 Z,int32 X,int32 Y)const{
        if(Z<14)return nullptr;
        const auto Tile=FIntPoint(X>>(Z-14),Y>>(Z-14));
        return Ground.FindByPredicate([&](const auto& Frame){
            return Frame.Key==Tile&&Frame.EffectiveZoom>=Z&&Frame.Texture.IsValid();
        });
    }
    double EarliestRoadProbe=0., NextMemoryBudget=0.;
    bool ConserveMemory=false;
    TMap<FString,double> TextWidth;
    NRAtlas::FNameIndex Names;
    NRAtlas::FGeoCache Geography;
    FString StopName;
    bool HasParking=false,HasSpot=false;
    FVector2D StopAnchor={-900.,-900.};
    double NextStop=0.;
    bool AllowNC=FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_NONCOMMERCIAL"))!=TEXT("0");
    FString Target,Responses;
    void* ToWorker=nullptr;
    void* FromWorker=nullptr;
    bool Receiving=false;
    uint32 PacketId=0;
    int32 Footprint=0,Filled=0,Retries=0;
    double NextWarm=0.,ReplyTime=0.;
    TSet<FString> Committed;
    void CloseWorker(){
#if PLATFORM_DESKTOP
        if(ToWorker||FromWorker)FPlatformProcess::ClosePipe(FromWorker,ToWorker);
#endif
        FromWorker=ToWorker=nullptr;Responses.Reset();Receiving=false;
    }
    void Receive(){
#if PLATFORM_DESKTOP
        if(!FromWorker)return;
        Responses+=FPlatformProcess::ReadPipe(FromWorker);
        FString Line,Rest;
        while(Responses.Split(TEXT("\n"),&Line,&Rest)){
            Responses=MoveTemp(Rest);Line.TrimEndInline();
            if(Line.StartsWith(TEXT("D "))){
                if(Line.Mid(2)==FString::FromInt(int32(PacketId))){
                    Receiving=false;ReplyTime=FPlatformTime::Seconds();
                }
                continue;
            }
            if(!Line.StartsWith(TEXT("T "))||Line.Len()>44)continue;
            FString Key,Stamp;
            if(!Line.Mid(2).Split(TEXT(" "),&Key,&Stamp)||Stamp!=FString::FromInt(int32(PacketId)))continue;
            if(Key.StartsWith(TEXT("g-"))||Key.StartsWith(TEXT("u-"))){Geography.Ready(Key.Mid(2),Key.StartsWith(TEXT("u-")));continue;}
            if(!Probe.Contains(Key)&&!InFlight.Contains(Key))continue;
            if(InFlight.Contains(Key))Committed.Add(Key);
            else Probe.Add(Key,0.);
        }
        if(Responses.Len()>2048)Responses.Reset();
#endif
    }
    double Changed=0.,LastFrame=0.,LastSpawn=-10.;
    int64 Bytes=0;
    ~FAtlasStream(){
        CloseWorker();Stop->store(true);
        for(auto& Job:Jobs)if(Job.Result.IsValid())Job.Result.Wait();
    }
};
void ANRHUD::StopAtlas(){
    AtlasStream.Reset();
    if(AtlasProc.IsValid()){
        if(FPlatformProcess::IsProcRunning(AtlasProc))FPlatformProcess::TerminateProc(AtlasProc,true);
        FPlatformProcess::CloseProc(AtlasProc);AtlasProc=FProcHandle();
    }
}
void ANRHUD::UpdateAtlas(){
    using namespace NRAtlas;
    if(!AtlasStream)AtlasStream=MakeShared<FAtlasStream>();
    auto& S=*AtlasStream;
    const double Now=FPlatformTime::Seconds();
    const bool Warm=!bMapOpen;
    if(Now>=S.NextMemoryBudget){
        S.NextMemoryBudget=Now+1.;
        const uint64 Free=FPlatformMemory::GetStats().AvailablePhysical;
        constexpr uint64 MiB=1024ull*1024ull;
        // Keep current map tiles; only release atlas pages outside the view.
        if(Free>0&&Free<1536*MiB)S.ConserveMemory=true;
        else if(Free>2560*MiB)S.ConserveMemory=false;
    }
    if(Warm&&Now<S.NextWarm)return;
    if(Warm)S.NextWarm=Now+(S.Jobs.IsEmpty()?1.15:.135);
    S.Receive();
    S.Geography.Pump(S.ConserveMemory);
    if(AtlasProc.IsValid()&&(!FPlatformProcess::IsProcRunning(AtlasProc)||Now-AtlasStarted>65.)){
        S.CloseWorker();
        if(FPlatformProcess::IsProcRunning(AtlasProc))FPlatformProcess::TerminateProc(AtlasProc,true);
        FPlatformProcess::CloseProc(AtlasProc);AtlasProc=FProcHandle();
        // Pick up data committed between the last disk probe and worker exit.
        for(auto& Entry:S.Probe)if(!AtlasTextures.Contains(Entry.Key)||Entry.Key.StartsWith(TEXT("18-")))Entry.Value=0.;
    }
    auto Remove=[&](const FString& K){
        if(auto* Entry=S.Resident.Find(K))S.Bytes-=Entry->Bytes;
        S.Resident.Remove(K);S.Probe.Remove(K);AtlasTextures.Remove(K);
        AtlasBirth.Remove(K);AtlasCredits.Remove(K);AtlasSharedVersions.Remove(K);
    };
    const int32 Z=Warm?14:AtlasZ(DesiredZoom);
    const int32 CurrentZ=Warm?14:AtlasZ(Zoom);
    const double W=Canvas->ClipX,H=Canvas->ClipY;
    // Schedule the *settled* view immediately, without moving the rendered
    // center. Wheel bursts otherwise keep replacing in-flight requests for
    // positions briefly traversed by the anchored zoom animation.
    double RequestLat=ViewLat,RequestLon=NRMapProjection::wrap(ViewLon);
    if(Warm){
        const auto* GM=GetWorld()?GetWorld()->GetAuthGameMode<ANRGameMode>():nullptr;
        FVector2D Here,Ahead;bool Facing=false;
        if(!GM||!GM->GroundGameplayReady()||!GM->TryMapPlayerLocation(GetOwningPawn(),Here,Ahead,Facing))return;
        RequestLat=Here.X;RequestLon=NRMapProjection::wrap(Here.Y);
    }else if(bZoomAnchor&&FMath::Abs(Zoom-DesiredZoom)>.001){
        const double GoalR=NRMapProjection::radius(FMath::Min(W*.36,H*.38),DesiredZoom);
        NRMapProjection::Geo Center{};
        if(NRMapProjection::anchoredCenter({ZoomGeo.X,ZoomGeo.Y},(ZoomScreen.X-W*.5)/GoalR,
           (H*.48-ZoomScreen.Y)/GoalR,{ViewLat,ViewLon},Center)){
            RequestLat=Center.lat;RequestLon=NRMapProjection::wrap(Center.lon);
        }
    }
    const auto M=Mercator(RequestLat,RequestLon)/double(Tiles);
    const auto Focus=FTile::Make(Z,FMath::Clamp(int(M.X*(1<<Z)),0,(1<<Z)-1),FMath::Clamp(int(M.Y*(1<<Z)),0,(1<<Z)-1),0.);
    const FString Key=Z<=2?FString(TEXT("global")):Focus.Key;
    if(!Warm&&Key!=S.Target){S.Changed=Now;S.Target=Key;AtlasNext=0.;S.Retries=0;S.ReplyTime=0.;}
    // Drain completed center tiles first, with a bounded upload budget.
    double Budget=Now+(Warm?.0009:.0023);int32 Uploaded=0;
    // A warm or superseded peripheral decode may finish first. Always
    // move the actual target to the upload head.
    if(!Warm&&S.Jobs.Num()>1){
        const int32 Centre=S.Jobs.IndexOfByPredicate([&](const auto& J){return J.Tile.Key==Key;});
        if(Centre>0)S.Jobs.Swap(0,Centre);
    }
    for(int I=0;I<S.Jobs.Num()&&Uploaded<(Warm?1:5)&&FPlatformTime::Seconds()<Budget;){
        auto& Job=S.Jobs[I];if(!Job.Result.IsReady()){++I;continue;}
        auto Out=Job.Result.Get();const auto Tile=Job.Tile;
        const FString& K=Tile.Key;
        S.InFlight.Remove(K);S.Jobs.RemoveAt(I);
        const bool Received=S.Committed.Remove(K)>0;
        if(Out.Invalidate&&Out.Pixels.Pixels.IsEmpty())Remove(K);
        if(Out.Pixels.Pixels.IsEmpty()){
            S.Probe.Add(K,Received?0.:Now+(Out.Unchanged?3.:(Warm?12.:S.Receiving?.75:2.4)));
            continue;
        }
        auto* T=UploadPhotoPixels(Out.Pixels.Pixels,Out.Pixels.Width,Out.Pixels.Height);if(!T)continue;
        T->AddressX=Tile.Z?TA_Clamp:TA_Wrap;T->AddressY=TA_Clamp;
        T->NeverStream=true;T->Filter=TF_Bilinear;T->UpdateResource();++Uploaded;
        if(!Tile.Z){EarthTexture=T;continue;}
        Remove(K);
        AtlasTextures.Add(K,T);AtlasBirth.Add(K,Now);
        if(!Out.Credit.IsEmpty())AtlasCredits.Add(K,Out.Credit);
        if(!Out.Version.IsEmpty())AtlasSharedVersions.Add(K,Out.Version);
        auto& Info=S.Resident.Add(K);Info={Tile.Z,Tile.X,Tile.Y,Out.Pixels.Pixels.Num(),Now,Out.Source};
        S.Bytes+=Info.Bytes;S.Probe.Add(K,Received?0.:Now+(Tile.Z==18||Tile.Z==14?2.8:28.));
    }
    if(!Warm&&Now<AtlasNext)return;
    if(!Warm)AtlasNext=Now+(S.Jobs.IsEmpty()&&!S.Receiving?.045:.012);
    if(!Warm){S.Footprint=0;S.Filled=0;}
    if(const auto* Game=GetWorld()?GetWorld()->GetAuthGameMode<ANRGameMode>():nullptr)
        Game->MapFrames(S.Ground);
    else S.Ground.Reset();
    TArray<FTile> Wanted;
    TSet<FString> Keep;
    auto Add=[&](FTile T){
        if(Keep.Contains(T.Key))return;
        Keep.Add(T.Key);
        const bool Shared=(Warm||DesiredZoom>=11.3)&&S.Shared(T.Z,T.X,T.Y);
        if(!Warm&&T.Z==Z&&T.Z>=6){++S.Footprint;if(Shared||S.Resident.Contains(T.Key))++S.Filled;}
        if(Shared)return;
        if(auto* Info=S.Resident.Find(T.Key)){
            if(Warm)return;
            Info->Used=Now;
            // Visible holes get the decode slots first. A resident image only
            // needs a background probe, even if its receipt has expired.
            T.Priority+=50.;
        }
        if(!S.InFlight.Contains(T.Key)&&S.Probe.FindRef(T.Key)<=Now)Wanted.Add(MoveTemp(T));
    };
    if(!EarthTexture)Add(FTile::Make(0,0,0,Warm?4.:-2.));
    int32 West=1,East=1,North=1,South=1;
    auto Cover=[&](int32 Level,double Scale,double Priority,int32 Limit,bool Present=false){
        const double Latitude=Present?ViewLat:RequestLat;
        if(Level<6||Level>18||FMath::Abs(Latitude)>=85.)return;
        const int N=1<<Level;
        const auto Grid=(Present?Mercator(ViewLat,ViewLon)/double(Tiles):M)*double(N);const int32 X=FMath::Clamp(int(Grid.X),0,N-1),Y=FMath::Clamp(int(Grid.Y),0,N-1);
        const double Pixels=FMath::Max(1.,2.*UE_DOUBLE_PI*NRMapProjection::radius(FMath::Min(W*.36,H*.38),Scale)*
                                             FMath::Cos(FMath::DegreesToRadians(Latitude))/N);
        auto Count=[&](double Value){return FMath::Clamp(FMath::CeilToInt(Value+.065),0,Limit);};
        const int L=Count(W*.5/Pixels-(Grid.X-X)),R=Count(W*.5/Pixels-1.+(Grid.X-X));
        const int U=Count(H*.48/Pixels-(Grid.Y-Y)),D=Count(H*.52/Pixels-1.+(Grid.Y-Y));
        if(Level==Z&&Priority==0.){West=L;East=R;North=U;South=D;}
        for(int32 J=-U;J<=D;++J)for(int32 I=-L;I<=R;++I){
            if(Y+J<0||Y+J>=N)continue;
            const double Score=Priority+FMath::Square(X+I+.5-Grid.X)+FMath::Square(Y+J+.5-Grid.Y);
            Add(FTile::Make(Level,(X+I+N)%N,Y+J,Score));
        }
    };
    if(Warm){
        // Read only existing local files while the map is closed. Keep the
        // first display's regional coverage hot without initiating network IO.
        Cover(14,12.,0.,1);Cover(12,12.,2.,1);
    }else{
        Cover(Z,DesiredZoom,0.,5);
        if(CurrentZ!=Z||FMath::Abs(DesiredZoom-Zoom)>.1)Cover(CurrentZ,Zoom,2.,3,true);
        if(Z>14)Cover(14,DesiredZoom,.58,3);
        Cover(Z-1,DesiredZoom,1.2,3);Cover(Z-2,DesiredZoom,1.8,2);
        if(Now-S.Changed>.18&&Z>=6&&Z<18)Cover(Z+1,DesiredZoom+1.,12.,1);
    }
    Wanted.Sort([](const auto& A,const auto& B){return A.Priority<B.Priority;});
    if(!Wanted.IsEmpty()&&(!Warm||!S.ConserveMemory)){
        auto* Module=&FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper"));
        const FString Base=WorldDir();
        for(const auto& Tile:Wanted){
            if(S.Jobs.Num()>=(Warm?2:S.ConserveMemory?2:6))break;
            auto* Info=S.Resident.Find(Tile.Key);
            const FString Version=AtlasSharedVersions.FindRef(Tile.Key),Path=Info?Info->Source:FString();
            const auto Stop=S.Stop;
            const auto Credit=AtlasCredits.FindRef(Tile.Key);
            S.InFlight.Add(Tile.Key);
            S.Jobs.Add(FJob{Tile,Async(EAsyncExecution::ThreadPool,[Tile,Base,Module,Stop,Version,Path,Credit]{
                return Decode(Tile,Base,*Module,*Stop,Version,Path,Credit);
            })});
        }
    }
    while(S.Resident.Num()>(S.ConserveMemory?64:128)||S.Bytes>(S.ConserveMemory?40ll:80ll)*1024*1024){
        FString Old;double Time=DBL_MAX;
        for(const auto& Pair:S.Resident)if(!Keep.Contains(Pair.Key)&&Pair.Value.Used<Time){
            Time=Pair.Value.Used;Old=Pair.Key;
        }
        if(Old.IsEmpty())break;
        Remove(Old);
    }
    if(S.Probe.Num()>520)for(auto It=S.Probe.CreateIterator();It;++It)if(!Keep.Contains(It.Key())&&!S.Resident.Contains(It.Key()))It.RemoveCurrent();
#if PLATFORM_DESKTOP
    if(Warm)return;
    // A current orthophoto does not imply that rail, route and boundary
    // data for this viewport have already been requested.
    if(Now-S.LastSpawn<(bDragging||bPinch?.098:.051))return;
    if(Now-S.Changed<.035&&Now-S.LastSpawn<.33)return;
    const FString View=Z<6?Key:FString::Printf(TEXT("%s/%d%d%d%d"),*Key,West,East,North,South);
    if(View==LastAtlas&&Now<AtlasRetry){
        // A missing/failed transfer no longer stalls the whole viewport for
        // 45 seconds. Allow a bounded retry after committed tiles are decoded.
        if(!S.ReplyTime||S.Receiving||S.Filled>=S.Footprint||S.Retries>=2||
            Now-S.ReplyTime<(S.Retries?11.:2.7))return;
        ++S.Retries;
    }else if(View!=LastAtlas)S.Retries=0;
    if(!AtlasProc.IsValid()){
        const FString Node=FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_NODE"));
        const FString Script=FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_ATLAS_WORKER"));
        S.LastSpawn=Now;
        if(!FPaths::FileExists(Node)||!FPaths::FileExists(Script)){S.LastSpawn+=2.;return;}
        void *ReadChild=nullptr,*WriteChild=nullptr;
        if(FPlatformProcess::CreatePipe(ReadChild,S.ToWorker,true)&&FPlatformProcess::CreatePipe(S.FromWorker,WriteChild)){
            const FString Args=FString::Printf(TEXT("\"%s\" --stream"),*Script);
            AtlasProc=FPlatformProcess::CreateProc(*Node,*Args,false,true,true,nullptr,0,nullptr,WriteChild,ReadChild);
        }
        if(ReadChild||WriteChild)FPlatformProcess::ClosePipe(ReadChild,WriteChild);
        if(!AtlasProc.IsValid()){S.CloseWorker();S.LastSpawn+=1.;return;}
    }
    S.PacketId=(S.PacketId%1000000000u)+1u;
    S.Geography.Queue.Reset();
    S.ReplyTime=0.;
    const FString Request=FString::Printf(TEXT("V %u %.8f %.8f %d %d %d %d %d\n"),S.PacketId,RequestLat,RequestLon,Z,West,East,North,South);
    const FTCHARToUTF8 Packet(*Request);
    S.LastSpawn=Now;
    if(!S.ToWorker||!FPlatformProcess::WritePipe(S.ToWorker,reinterpret_cast<const uint8*>(Packet.Get()),Packet.Length())){
        S.CloseWorker();
        FPlatformProcess::CloseProc(AtlasProc);AtlasProc=FProcHandle();LastAtlas.Reset();return;
    }
    LastAtlas=View;S.Receiving=true;AtlasStarted=Now;AtlasRetry=Now+45.;
#endif
}
// At street scale the globe is locally almost planar. Avoid tessellating the
// invisible hemisphere or re-projecting the same four corners of every cell.
void ANRHUD::DrawAtlasLayers(float W,float H,float CX,float CY,double R){
    const bool Full=R>FMath::Sqrt(FMath::Square(W*.5)+FMath::Square(H*.52))+2.;
    TArray<FCanvasUVTri> Tris;
    if(!Full){
        // Sample a continuous orthographic horizon, not the jagged subset of a
        // screen-space grid. Every vertex gets its own geographic projection.
        const bool Textured=EarthTexture&&EarthTexture->GetResource();
        const int32 Segments=FMath::Clamp(FMath::CeilToInt(UE_DOUBLE_PI*FMath::Sqrt(2.*R)),64,192);
        const int32 Rings=Textured?FMath::Clamp(FMath::CeilToInt(R/9.),10,64):1;
        struct FVertex{FVector2D Pixel,UV;};
        const FLinearColor Tint=Textured?FLinearColor::White:FLinearColor(.21f,.48f,.80f,1);
        auto Project=[&](double X,double Y)->FVertex{
            const auto LL=Textured?GlobeInverse(X,Y,ViewLat,ViewLon):FVector2D::ZeroVector;
            return {{CX+R*X,CY-R*Y},{(LL.Y+180.)/360.,(90.-LL.X)/180.}};
        };
        auto Append=[&](const FVertex& A,const FVertex& B,const FVertex& C,bool FadeB,bool FadeC){
            auto U=B.UV,V=C.UV;
            U.X-=std::round(U.X-A.UV.X);V.X-=std::round(V.X-A.UV.X);
            AtlasTri(Tris,A.Pixel,B.Pixel,C.Pixel,A.UV,U,V);
            auto& Triangle=Tris.Last();Triangle.V0_Color=Tint;
            Triangle.V1_Color=Tint;Triangle.V2_Color=Tint;
            if(FadeB)Triangle.V1_Color.A=0.f;
            if(FadeC)Triangle.V2_Color.A=0.f;
        };
        const double Inner=FMath::Max(0.,1.-1./R);
        TArray<FVector2D> Direction;Direction.Reserve(Segments);
        for(int32 K=0;K<Segments;++K){
            const double Angle=2.*UE_DOUBLE_PI*K/Segments;
            Direction.Emplace(FMath::Cos(Angle),FMath::Sin(Angle));
        }
        TArray<FVertex> Last,Next;Last.Reserve(Segments);Next.Reserve(Segments);
        Tris.Reserve(2*Segments*(Rings+1));
        const auto Origin=Project(0.,0.);
        for(int32 Ring=1;Ring<=Rings+1;++Ring){
            const bool Feather=Ring>Rings;
            const double Radius=Feather?1.:Inner*double(Ring)/Rings;
            Next.Reset();
            for(const auto& Dir:Direction)Next.Add(Project(Radius*Dir.X,Radius*Dir.Y));
            for(int32 K=0;K<Segments;++K){
                const int32 J=(K+1)%Segments;
                if(Ring==1)Append(Origin,Next[K],Next[J],false,false);
                else{
                    Append(Last[K],Next[K],Next[J],Feather,Feather);
                    Append(Last[K],Next[J],Last[J],Feather,false);
                }
            }
            Swap(Last,Next);
        }
        const FCanvasTileItem White(FVector2D::ZeroVector,FVector2D(1.,1.),FLinearColor::White);
        FCanvasTriangleItem Item(Tris,Textured?static_cast<const FTexture*>(EarthTexture->GetResource()):White.Texture);
        Item.BlendMode=SE_BLEND_Translucent;
        Canvas->DrawItem(Item);
    }else{
        DrawRect(FLinearColor(.90f,.94f,.98f,1),0.,0.,W,H);
    }
    if(Full&&EarthTexture){
        const int32 Step=Full?(Zoom>=7.?FMath::Max(90,int(W/5)):FMath::Max(18,int(W/30))):FMath::Max(5,int(FMath::Max(W,H)/140));
        const int32 Columns=FMath::CeilToInt(W/Step),Rows=FMath::CeilToInt(H/Step);
        struct FPoint{FVector2D Pixel,UV;bool Inside=false;};
        TArray<FPoint> Vertices;Vertices.SetNum((Columns+1)*(Rows+1));
        Tris.Reserve(2*Columns*Rows);
        for(int32 Y=0;Y<=Rows;++Y)for(int32 X=0;X<=Columns;++X){
            auto& V=Vertices[Y*(Columns+1)+X];
            V.Pixel={FMath::Min(float(X*Step),W),FMath::Min(float(Y*Step),H)};
            const double DX=(V.Pixel.X-CX)/R,DY=(CY-V.Pixel.Y)/R;
            V.Inside=Full||DX*DX+DY*DY<=1.;if(!V.Inside)continue;
            const auto LL=GlobeInverse(DX,DY,ViewLat,ViewLon);
            V.UV={(LL.Y+180.)/360.,(90.-LL.X)/180.};
        }
        auto Add=[&](int32 I,int32 J,int32 K){
            const auto& A=Vertices[I];const auto& B=Vertices[J];const auto& C=Vertices[K];
            if(!A.Inside||!B.Inside||!C.Inside)return;
            auto V=B.UV,T=C.UV;V.X-=std::round(V.X-A.UV.X);T.X-=std::round(T.X-A.UV.X);
            AtlasTri(Tris,A.Pixel,B.Pixel,C.Pixel,A.UV,V,T);
        };
        for(int32 Y=0;Y<Rows;++Y)for(int32 X=0;X<Columns;++X){
            const int32 A=Y*(Columns+1)+X,B=A+1,C=B+Columns+1,D=A+Columns+1;
            Add(A,B,C);Add(A,C,D);
        }
        DrawAtlasTriangles(Canvas,EarthTexture,Tris);
    }
    if(!AtlasStream)return;
    auto& S=*AtlasStream;S.Visible.Reset();S.GroundCredits.Reset();S.SharedOnScreen=false;
    S.Geography.LandVisible=false;
    if(Zoom<3.1)return;
    const auto Central=Mercator(ViewLat,ViewLon)/double(Tiles);
    const double Now=FPlatformTime::Seconds();
    struct FMapLayer {
        int32 Z,X,Y,Detail;
        FString Key;
        UTexture2D* Image;
        const FString* Credit;
    };
    TArray<FMapLayer,TInlineAllocator<40>> VisibleMapLayers;
    const bool UseGround=Zoom>=11.3;
    if(UseGround)for(const auto& Frame:S.Ground){
        if(auto* Image=Frame.Texture.Get()){
            if(Image->GetResource())VisibleMapLayers.Add({14,Frame.Key.X,Frame.Key.Y,Frame.EffectiveZoom,{},Image,&Frame.Credit});
        }
    }
    for(const auto& Pair:S.Resident){
        const auto& T=Pair.Value;
        if(UseGround&&S.Shared(T.Z,T.X,T.Y))continue;
        const double N=double(1<<T.Z);
        const double DX=FMath::Abs(Central.X*N-(T.X+.5));
        const double PX=2.*UE_DOUBLE_PI*R*FMath::Max(.035,FMath::Cos(FMath::DegreesToRadians(ViewLat)))/N;
        if(PX<3.||FMath::Min(DX,N-DX)>.65+W*.67/PX||FMath::Abs(Central.Y*N-(T.Y+.5))>.65+H*.72/PX)continue;
        const int32 Extra=T.Z-AtlasZ(Zoom);
        // A rapid zoom out can jump several levels between frames. Keep
        // reusable children until a nearer ancestor has actually arrived.
        if(Extra>5||(Extra>2&&PX<14.))continue;
        // A child tile is only a temporary bridge until the matching level
        // covers it. Mixing seasons and scales leaves conspicuous rectangles.
        if(Extra>0){
            bool Covered=false;
            for(int32 I=Extra;I>=1;--I){
                const auto Parent=NRAtlas::FTile::Make(T.Z-I,T.X>>I,T.Y>>I,0.);
                if(S.Resident.Contains(Parent.Key)&&Now-AtlasBirth.FindRef(Parent.Key)>.095){Covered=true;break;}
            }
            if(Covered)continue;
        }
        if(auto* Image=AtlasTextures.FindChecked(Pair.Key).Get())
            VisibleMapLayers.Add({T.Z,T.X,T.Y,T.Z,Pair.Key,Image,nullptr});
    }
    #include "NRAtlasLand.inl"
    const int32 NativeLevel=FMath::Min(14,AtlasZ(Zoom));
    auto AboveLand=[&](const FMapLayer& Feature){
        if(Feature.Detail<NativeLevel)return false;
        if(Feature.Credit){
            const auto& Credit=*Feature.Credit;
            return !Credit.Contains(TEXT("Sentinel"))&&!Credit.Contains(TEXT("EOX"))&&!Credit.Contains(TEXT("GIBS"));
        }
        const auto Leaf=FPaths::GetCleanFilename(S.Resident.FindChecked(Feature.Key).Source);
        return !Leaf.StartsWith(TEXT("eox-"))&&!Leaf.StartsWith(TEXT("s2-"))&&!Leaf.StartsWith(TEXT("nasa-"))&&
               !Leaf.StartsWith(TEXT("sentinel-"));
    };
    VisibleMapLayers.Sort([&](const auto& A,const auto& B){
        const bool First=AboveLand(A),Second=AboveLand(B);
        return First==Second?A.Detail<B.Detail:!First;
    });
    bool WithLand=false;
    for(const auto& T:VisibleMapLayers){
        if(!WithLand&&AboveLand(T)){DrawLand();WithLand=true;}
        const auto& Key=T.Key;
        const double Scale=Tiles/double(1<<T.Z);
        const int32 Seg=T.Z>=13?1:T.Z>=10?2:T.Z<=7?8:4;
        struct FProjected{FVector2D P,U;double Z;};
        FProjected Samples[81];
        for(int J=0;J<=Seg;++J)for(int I=0;I<=Seg;++I){
            const double U=double(I)/Seg,V=double(J)/Seg;
            const auto LL=LatLon((T.X+U)*Scale,(T.Y+V)*Scale);
            const auto G=GlobePoint(LL.X,LL.Y,ViewLat,ViewLon);
            Samples[J*(Seg+1)+I]={{CX+R*G.X,CY-R*G.Y},{U,V},G.Z};
        }
        Tris.Reset();
        auto Add=[&](int32 A,int32 B,int32 C){
            const auto& P=Samples[A];const auto& Q=Samples[B];const auto& T0=Samples[C];
            if(P.Z<0||Q.Z<0||T0.Z<0)return;
            if(FMath::Min3(P.P.X,Q.P.X,T0.P.X)>W||FMath::Max3(P.P.X,Q.P.X,T0.P.X)<0.||
               FMath::Min3(P.P.Y,Q.P.Y,T0.P.Y)>H||FMath::Max3(P.P.Y,Q.P.Y,T0.P.Y)<0.)return;
            AtlasTri(Tris,P.P,Q.P,T0.P,P.U,Q.U,T0.U);
        };
        for(int32 J=0;J<Seg;++J)for(int32 I=0;I<Seg;++I){
            const int A=J*(Seg+1)+I,B=A+1,C=B+Seg+1,D=A+Seg+1;
            Add(A,B,C);Add(A,C,D);
        }
        if(Tris.IsEmpty())continue;
        if(T.Credit){
            S.SharedOnScreen=true;
            if(!T.Credit->IsEmpty())S.GroundCredits.AddUnique(*T.Credit);
        }else{
            S.Visible.Add(Key);
            S.Resident.FindChecked(Key).Used=Now;
        }
        const float Alpha=T.Credit?1.f:float(.5+.5*NRMapProjection::fade(3.5*(Now-AtlasBirth.FindRef(Key))));
        if(Alpha<1.f)for(auto& Tri:Tris)Tri.V0_Color.A=Tri.V1_Color.A=Tri.V2_Color.A=Alpha;
        DrawAtlasTriangles(Canvas,T.Image,Tris);
    }
    if(!WithLand)DrawLand();
}
