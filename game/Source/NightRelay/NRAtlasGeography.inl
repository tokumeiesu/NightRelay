// Included in NRAtlas. Only immutable, decoded geometry leaves the worker.
// Each page is addressed by numerical tile id, never by a worker-supplied path.
struct FGeoLine{
    FVector A,B;
    int32 Kind=0,RGB=-1;
};
struct FGeoName{
    FVector At;
    FVector2D Geo;
    FString Value;
    int32 Kind=0;
    double Rank=0.;
};
struct FLandStrip{
    uint16 Top=0,Bottom=0,Left0=0,Right0=0,Left1=0,Right1=0;
    uint8 Paint=0;
};
struct FGeoPage{
    FString Key;
    int32 Zoom=-1;
    FVector2D Center=FVector2D::ZeroVector;
    TArray<FGeoLine> Lines;
    TArray<FLandStrip> Areas;
    FVector Corners[4]{};
    bool LandReady=false;
    TArray<FGeoName> Names;
    double Used=0.;
    bool Valid=false;
};
static int32 GeographyLevel(int32 Zoom){
    return Zoom>=14?14:FMath::Clamp(Zoom-(Zoom<=6?2:1),0,14);
}
static FGeoPage ReadGeography(const FString& Base,const FString& Key){
    FGeoPage Out;Out.Key=Key;
    TArray<FString> Fields;
    if(Key.ParseIntoArray(Fields,TEXT("-"),false)!=3)return Out;
    for(const auto& Field:Fields)if(Field.Len()>5||!Field.IsNumeric())return Out;
    const int32 Zoom=FCString::Atoi(*Fields[0]),X=FCString::Atoi(*Fields[1]),Y=FCString::Atoi(*Fields[2]);
    if(Zoom<0||Zoom>14||X<0||Y<0||X>=(1<<Zoom)||Y>=(1<<Zoom)||
       Key!=FString::Printf(TEXT("%d-%d-%d"),Zoom,X,Y))return Out;
    const auto File=FPaths::Combine(Base,TEXT("map-atlas"),TEXT("geography-v1"),Key+TEXT(".json"));
    const auto Bytes=IFileManager::Get().FileSize(*File);
    if(Bytes<40||Bytes>1500000)return Out;
    FString Text;
    TSharedPtr<FJsonObject> Doc;
    double Schema=0.,Z0=0.,X0=0.,Y0=0.;
    if(!FFileHelper::LoadFileToString(Text,*File)||!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),Doc)||
       !Doc.IsValid()||!Doc->TryGetNumberField(TEXT("schema"),Schema)||Schema!=1.||
       !Doc->TryGetNumberField(TEXT("z"),Z0)||Z0!=Zoom||!Doc->TryGetNumberField(TEXT("x"),X0)||X0!=X||
       !Doc->TryGetNumberField(TEXT("y"),Y0)||Y0!=Y)return Out;
    const TArray<TSharedPtr<FJsonValue>>* Lines=nullptr;
    const TArray<TSharedPtr<FJsonValue>>* Labels=nullptr;
    if(!Doc->TryGetArrayField(TEXT("ways"),Lines)||!Lines||Lines->Num()>7800||
       !Doc->TryGetArrayField(TEXT("labels"),Labels)||!Labels||Labels->Num()>900)return Out;
    const double N=double(1<<Zoom);
    const auto Location=[&](double U,double V){
        return FVector2D(FMath::RadiansToDegrees(std::atan(std::sinh(UE_DOUBLE_PI*(1.-2.*(Y+V/8192.)/N)))),
                         (X+U/8192.)*360./N-180.);
    };
    const auto Unit=[](FVector2D Geo){return FView::Unit(Geo.X,Geo.Y);};
    auto Read=[](const TSharedPtr<FJsonValue>& V,double& A,double Lo,double Hi){
        return V.IsValid()&&V->TryGetNumber(A)&&FMath::IsFinite(A)&&A>=Lo&&A<=Hi;
    };
    Out.Zoom=Zoom;Out.Center=Location(4096.,4096.);Out.Lines.Reserve(Lines->Num());
    Out.Names.Reserve(Labels->Num());
    for(const auto& Value:*Lines){
        const TArray<TSharedPtr<FJsonValue>>* Row=nullptr;
        if(!Value.IsValid()||!Value->TryGetArray(Row)||!Row||Row->Num()!=6)continue;
        double K,U,V,S,T,RGB;
        if(!Read((*Row)[0],K,0.,11.)||!Read((*Row)[1],U,0.,8192.)||!Read((*Row)[2],V,0.,8192.)||
           !Read((*Row)[3],S,0.,8192.)||!Read((*Row)[4],T,0.,8192.)||!Read((*Row)[5],RGB,-1.,16777215.))continue;
        Out.Lines.Add({Unit(Location(U,V)),Unit(Location(S,T)),int32(K),int32(RGB)});
    }
    for(const auto& Value:*Labels){
        const TArray<TSharedPtr<FJsonValue>>* Row=nullptr;
        if(!Value.IsValid()||!Value->TryGetArray(Row)||!Row||Row->Num()!=5)continue;
        double K,U,V,Rank;FString Name;
        if(!Read((*Row)[0],K,0.,7.)||!Read((*Row)[1],U,0.,8192.)||!Read((*Row)[2],V,0.,8192.)||
           !(*Row)[3].IsValid()||!(*Row)[3]->TryGetString(Name)||Name.IsEmpty()||Name.Len()>86||
           !Read((*Row)[4],Rank,0.,1000.))continue;
        bool Safe=true;
        for(auto Ch:Name)if(Ch<32||(Ch>=127&&Ch<=159)||(Ch>=0x202a&&Ch<=0x202e)||(Ch>=0x2066&&Ch<=0x2069))Safe=false;
        if(!Safe)continue;
        const auto LL=Location(U,V);
        Out.Names.Add({Unit(LL),LL,MoveTemp(Name),int32(K),Rank});
    }
    Out.LandReady=Zoom<8;
    if(Zoom>=8){
        const FString Path=FPaths::Combine(Base,TEXT("map-atlas"),TEXT("geography-v1"),Key+TEXT(".land"));
        const int64 Size=IFileManager::Get().FileSize(*Path);
        TArray<uint8> Raw;
        if(Size>=16&&Size<=624016&&FFileHelper::LoadFileToArray(Raw,*Path)&&Raw.Num()==Size){
            auto U16=[&](int32 Offset)->uint16{return uint16(Raw[Offset])|(uint16(Raw[Offset+1])<<8);};
            const int32 Count=U16(10);
            if(FMemory::Memcmp(Raw.GetData(),"NRL1",4)==0&&U16(4)==Zoom&&U16(6)==X&&U16(8)==Y&&
               U16(12)==16384&&Count*13+16==Raw.Num()){
                Out.Areas.Reserve(Count);
                for(int32 J=0;J<4;J++)Out.Corners[J]=Unit(Location((J&1)*8192.,(J>>1)*8192.));
                for(int32 J=16;J<Raw.Num();J+=13){
                    const FLandStrip Band={U16(J+1),U16(J+3),U16(J+5),U16(J+7),U16(J+9),U16(J+11),Raw[J]};
                    if(!Band.Paint||Band.Paint>13||Band.Top>=Band.Bottom||Band.Bottom>16384||
                       Band.Left0>Band.Right0||Band.Left1>Band.Right1||Band.Right0>16384||Band.Right1>16384)continue;
                    Out.Areas.Add(Band);
                }
                Out.LandReady=true;
            }
        }
    }
    Out.Valid=true;
    return Out;
}
struct FGeoCache{
    struct FPending{FString Key;TFuture<FGeoPage> Job;};
    TMap<FString,FGeoPage> Pages;
    TArray<FPending> Pending;
    TArray<FString> Queue;
    bool Visible=false,LandVisible=false;
    void Ready(const FString& Key,bool Updated=false){
        if(Key.Len()>19||Queue.Num()>=40)return;
        if(auto* Page=Pages.Find(Key)){
            Page->Used=FPlatformTime::Seconds();
            if(Page->Valid&&Page->LandReady&&!Updated)return;
        }
        if(Updated||!Pending.ContainsByPredicate([&](const auto& Request){return Request.Key==Key;}))Queue.AddUnique(Key);
    }
    void Pump(bool Conserve){
        const double Now=FPlatformTime::Seconds();
        for(int32 I=Pending.Num()-1;I>=0;--I){
            if(!Pending[I].Job.IsReady())continue;
            auto Page=Pending[I].Job.Get();Pending.RemoveAtSwap(I,1,EAllowShrinking::No);
            if(Page.Valid){
                Page.Used=Now;const auto Id=Page.Key;
                Pages.Add(Id,MoveTemp(Page));
            }
        }
        while(Pages.Num()>(Conserve?10:34)){
            FString Key;double Earliest=1.e30;
            for(const auto& Entry:Pages)if(Entry.Value.Used<Earliest){
                Key=Entry.Key;Earliest=Entry.Value.Used;
            }
            if(Key.IsEmpty())break;
            Pages.Remove(Key);
        }
        while(!Queue.IsEmpty()&&Pending.Num()<(Conserve?1:2)){
            const int32 Next=Queue.IndexOfByPredicate([&](const auto& Id){
                return !Pending.ContainsByPredicate([&](const auto& Work){return Work.Key==Id;});
            });
            if(Next==INDEX_NONE)break;
            const FString K=Queue[Next],Base=WorldDir();Queue.RemoveAt(Next,1,EAllowShrinking::No);
            Pending.Add(FPending{K,Async(EAsyncExecution::ThreadPool,[Base,K]{return ReadGeography(Base,K);})});
        }
    }
};
