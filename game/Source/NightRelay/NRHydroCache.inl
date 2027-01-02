// Each asynchronous tile owns its own reference cells. The HUD keeps a separate cache.
struct ANRGameMode::FHydroCache {
    FString Directory,WaterGridKey,OceanMaskKey,LakeGridKey;
    TArray<double> WaterGrid; TSet<int32> OceanIndices; TMap<int32,FVector2D> LakeGrid;
    double WaterGridRetry=0.,OceanMaskRetry=0.,LakeGridRetry=0.;
    explicit FHydroCache(const FString& Path):Directory(Path){}
    bool WaterBed(const FVector2D& Geo,double& Bed,bool* Ocean){
        if(Ocean)*Ocean=false;
        if(!FMath::IsFinite(Geo.X)||!FMath::IsFinite(Geo.Y)||FMath::Abs(Geo.X)>90||FMath::Abs(Geo.Y)>180)return false;
        const double L=FMath::Fmod(Geo.Y+360.,360.);
        const int32 Y=FMath::Clamp(FMath::FloorToInt((Geo.X+90.)*8.),0,1439),X=FMath::Clamp(FMath::FloorToInt(L*8.),0,2879);
        const FString Key=FString::Printf(TEXT("%d-%d"),Y,X);
        const double Now=FPlatformTime::Seconds();
        if(Key!=WaterGridKey||(WaterGrid.IsEmpty()&&Now>=WaterGridRetry)){WaterGridKey=Key;WaterGrid.Reset();WaterGridRetry=Now+5;
        const FString Path=FPaths::Combine(Directory,TEXT("etopo-2022"),Key+TEXT(".json"));
        FString Text;
        TSharedPtr<FJsonObject> O;
        double Schema=0,GX=0,GY=0,N=0;
        FString Datum,Source;
        const TArray<TSharedPtr<FJsonValue>>* Values=nullptr;
        if(IFileManager::Get().FileSize(*Path)>0&&IFileManager::Get().FileSize(*Path)<65536&&FFileHelper::LoadFileToString(Text,*Path)&&FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),O)&&O.IsValid()&&O->TryGetNumberField(TEXT("schema"),Schema)&&Schema==1&&O->TryGetNumberField(TEXT("x"),GX)&&GX==X&&O->TryGetNumberField(TEXT("y"),GY)&&GY==Y&&O->TryGetNumberField(TEXT("n"),N)&&N==30&&O->TryGetStringField(TEXT("datum"),Datum)&&Datum==TEXT("EGM2008")&&O->TryGetStringField(TEXT("source"),Source)&&Source==TEXT("NOAA NCEI ETOPO 2022 (DOI:10.25921/fd45-gt74)")&&O->TryGetArrayField(TEXT("bed"),Values)&&Values->Num()==900){for(const auto& V:*Values){double Z=0;
        if(!V.IsValid()||!V->TryGetNumber(Z)||!FMath::IsFinite(Z)||Z< -12000||Z>10000){WaterGrid.Reset();break;}WaterGrid.Add(Z);}}}
        if(WaterGrid.Num()!=900)return false;
        const int32 I=FMath::Clamp(FMath::FloorToInt((Geo.X+90.)*240.)-Y*30,0,29),J=FMath::Clamp(FMath::FloorToInt(L*240.)-X*30,0,29);Bed=WaterGrid[I*30+J];
        if(Ocean&&FMath::Abs(Geo.X)<=85){const auto M=Mercator(Geo.X,Geo.Y);
        const FString Mask=FString::Printf(TEXT("ocean-14-%d-%d"),FMath::Clamp(int32(M.X),0,16383),FMath::Clamp(int32(M.Y),0,16383));
        const FString MaskKey=Key+Mask;
        if(MaskKey!=OceanMaskKey||Now>=OceanMaskRetry){OceanMaskKey=MaskKey;OceanMaskRetry=Now+5.;OceanIndices.Reset();
        const FString Path=FPaths::Combine(Directory,TEXT("etopo-2022"),Mask+TEXT(".json"));
        FString Text,Quality,Datum;
        TSharedPtr<FJsonObject> O;
        const TArray<TSharedPtr<FJsonValue>>* A=nullptr;
        double GX=0,GY=0,S=0,V=0;
        if(IFileManager::Get().FileSize(*Path)>0&&IFileManager::Get().FileSize(*Path)<16384&&FFileHelper::LoadFileToString(Text,*Path)&&FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),O)&&O.IsValid()&&O->TryGetNumberField(TEXT("schema"),V)&&V==1&&O->TryGetNumberField(TEXT("x"),GX)&&GX==X&&O->TryGetNumberField(TEXT("y"),GY)&&GY==Y&&O->TryGetStringField(TEXT("quality"),Quality)&&Quality==TEXT("approximate-mean-ocean-reference")&&O->TryGetStringField(TEXT("datum"),Datum)&&Datum==TEXT("EGM2008")&&O->TryGetNumberField(TEXT("surfaceMeters"),S)&&S==0&&O->TryGetArrayField(TEXT("indices"),A)&&A->Num()<=900){for(const auto& P:*A){double N=0;
        if(!P.IsValid()||!P->TryGetNumber(N)||!FMath::IsFinite(N)||N<0||N>=900||N!=std::floor(N)){OceanIndices.Reset();break;}OceanIndices.Add(int32(N));}}}*Ocean=Bed<0&&OceanIndices.Contains(I*30+J);}
        return true;}
    bool LakeReference(const FVector2D& Geo,double& Surface,double& MeanDepth){
        if(!FMath::IsFinite(Geo.X)||!FMath::IsFinite(Geo.Y)||FMath::Abs(Geo.X)>85||FMath::Abs(Geo.Y)>180)return false;
        const double L=FMath::Fmod(Geo.Y+360.,360.);
        const int32 Y=FMath::Clamp(FMath::FloorToInt((Geo.X+90.)*8.),0,1439),X=FMath::Clamp(FMath::FloorToInt(L*8.),0,2879);
        const auto M=Mercator(Geo.X,Geo.Y);
        const FString Key=FString::Printf(TEXT("14-%d-%d-%d-%d"),FMath::Clamp(int32(M.X),0,16383),FMath::Clamp(int32(M.Y),0,16383),Y,X);
        const double Now=FPlatformTime::Seconds();
        if(Key!=LakeGridKey||Now>=LakeGridRetry){LakeGridKey=Key;LakeGridRetry=Now+10;LakeGrid.Reset();
        const FString Path=FPaths::Combine(Directory,TEXT("hydrolakes-v1"),Key+TEXT(".json"));
        FString Text,Source,Quality;
        TSharedPtr<FJsonObject> O;
        const TArray<TSharedPtr<FJsonValue>>* Values=nullptr;
        double V=0,GX=0,GY=0;
        if(IFileManager::Get().FileSize(*Path)>0&&IFileManager::Get().FileSize(*Path)<65536&&FFileHelper::LoadFileToString(Text,*Path)&&FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),O)&&O.IsValid()&&O->TryGetNumberField(TEXT("schema"),V)&&V==1&&O->TryGetNumberField(TEXT("x"),GX)&&GX==X&&O->TryGetNumberField(TEXT("y"),GY)&&GY==Y&&O->TryGetStringField(TEXT("source"),Source)&&Source==TEXT("HydroLAKES v1.0 / Messager et al. 2016 / CC BY 4.0")&&O->TryGetStringField(TEXT("quality"),Quality)&&Quality==TEXT("lake-wide-reference-not-local-sounding")&&O->TryGetArrayField(TEXT("values"),Values)&&Values->Num()<=900){for(const auto& Val:*Values){const TArray<TSharedPtr<FJsonValue>>* A=nullptr;
        double I=0,S=0,D=0,Id=0;
        if(!Val.IsValid()||!Val->TryGetArray(A)||A->Num()!=4||!(*A)[0].IsValid()||!(*A)[1].IsValid()||!(*A)[2].IsValid()||!(*A)[3].IsValid()||!(*A)[0]->TryGetNumber(I)||!(*A)[1]->TryGetNumber(S)||!(*A)[2]->TryGetNumber(D)||!(*A)[3]->TryGetNumber(Id)||!FMath::IsFinite(I)||I<0||I>=900||I!=std::floor(I)||!FMath::IsFinite(S)||S< -600||S>6000||!FMath::IsFinite(D)||D<=0||D>2000||!FMath::IsFinite(Id)||Id<1||LakeGrid.Contains(int32(I))){LakeGrid.Reset();break;}LakeGrid.Add(int32(I),FVector2D(S,D));}}}
        const int32 I=FMath::Clamp(FMath::FloorToInt((Geo.X+90.)*240.)-Y*30,0,29),J=FMath::Clamp(FMath::FloorToInt(L*240.)-X*30,0,29);
        if(const auto* Value=LakeGrid.Find(I*30+J)){Surface=Value->X;MeanDepth=Value->Y;
        return true;}
        return false;}
};
