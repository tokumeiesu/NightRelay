// Detailed kits are independent of contact geometry. Stream a single combined
// draw section per finish per block, retire distant blocks, keep the source mesh.
struct ANRGameMode::FCityStudio{
    struct FBlock {
        TArray<NRCityArchitecture::FHouse> Rows;
        TWeakObjectPtr<UProceduralMeshComponent> Detail;
        TArray<NRCityArchitecture::FGlow> Lamps;
        uint32 Signature=0;
        bool Close=false;
        double Ready=0.;
        void Drop(){
            if(auto* M=Detail.Get())if(auto* A=M->GetOwner())A->Destroy();
            Detail.Reset();Lamps.Reset();Signature=0;
        }
    };
    // One immutable geometry job at a time. All actor/material access stays
    // on the game thread. A changed shop, source, or LOD invalidates the
    // result before publication and the last complete block remains visible.
    struct FPrepared{
        FProcMeshSection Finish[4];
        TArray<NRCityArchitecture::FGlow> Lamps;
        int32 Size=0;
    };
    TFuture<TSharedPtr<FPrepared>> Pending;
    FIntPoint PendingKey=FIntPoint::ZeroValue;
    uint32 PendingSignature=0;
    void Begin(FIntPoint Key,uint32 Sig,bool Close,const TArray<const NRCityArchitecture::FHouse*>& Input){
        TArray<NRCityArchitecture::FHouse> Houses;
        Houses.Reserve(Input.Num());
        for(const auto* H:Input){
            auto& Copy=Houses.Add_GetRef(*H);
            Copy.ShopSpaces.RemoveAll([](const auto& Space){return !Space.Actor.IsValid();});
            Copy.ProjectOpenings(Openings.Reservations);
            Copy.Source.Reset();Copy.ContactShell.Reset();
            for(auto& Space:Copy.ShopSpaces)Space.Actor.Reset();
        }
        PendingKey=Key;PendingSignature=Sig;
        Pending=Async(EAsyncExecution::ThreadPool,[Snapshot=MoveTemp(Houses),Close]()mutable -> TSharedPtr<FPrepared>{
        TArray<const NRCityArchitecture::FHouse*> Work;
        for(const auto& H:Snapshot)Work.Add(&H);
        NRCityArchitecture::FParts Kit;
        // Give each street frontage a pass before spending the rest of the
        // block on returns, roofs and alleys. Stable order across stream loads.
        Work.StableSort([](const NRCityArchitecture::FHouse& A,const NRCityArchitecture::FHouse& B){
            if(A.ShopSpaces.Num()!=B.ShopSpaces.Num())return A.ShopSpaces.Num()>B.ShopSpaces.Num();
            if(A.Plan.Seed!=B.Plan.Seed)return A.Plan.Seed<B.Plan.Seed;
            return A.Center.X!=B.Center.X?A.Center.X<B.Center.X:A.Center.Y<B.Center.Y;
        });
        struct FSideOrder {int32 I;double Score;};
        struct FRow {TArray<FSideOrder,TInlineAllocator<8>> Sides;};
        TArray<FRow> Order;
        int32 Rounds=0;
        for(const auto* H:Work){
            auto& Row=Order.AddDefaulted_GetRef();
            for(int32 I=0;I<H->Base.Num();++I){
                if(H->Protected.IsValidIndex(I)&&H->Protected[I])continue;
                const auto& P=H->Base[I];const auto& Q=H->Base[(I+1)%H->Base.Num()];
                const double L=FVector::Dist2D(P,Q);
                if(L<85.||L>16500.)continue;
                const double Score=I==H->Plan.Front?1.e8:H->Plan.Shared(I)?L-1.e6:L;
                Row.Sides.Add({I,Score});
            }
            Row.Sides.Sort([](const FSideOrder& A,const FSideOrder& B){return A.Score>B.Score;});
            Rounds=FMath::Max(Rounds,Row.Sides.Num());
        }
        const int32 Budget=Close?33000:24900;
        for(int32 R=0;R<Rounds&&Kit.Count()<Budget;++R){
            int32 Left=0;
            for(const auto& Row:Order)if(Row.Sides.IsValidIndex(R))++Left;
            for(int32 J=0;J<Work.Num()&&Kit.Count()<Budget;++J){
                if(!Order[J].Sides.IsValidIndex(R))continue;
                const int32 Share=(Budget-Kit.Count())/FMath::Max(1,Left--);
                const int32 Quota=FMath::Min(Share,R==0?(Close?6150:3600):(Close?4200:1840));
                if(Quota>=180)Kit.Side(*Work[J],Order[J].Sides[R].I,Close,Quota);
            }
            if(R==0)for(const auto* H:Work){
                if(Kit.Count()>Budget-520)break;
                Kit.Finish(*H,Close);
            }
        }
        auto Out=MakeShared<FPrepared>();
        Out->Size=Kit.Count();Out->Lamps=MoveTemp(Kit.Lamps);
        FNRMeshData::Pack(MoveTemp(Kit.Shell),Out->Finish[0],true);
        FNRMeshData::Pack(MoveTemp(Kit.Metal),Out->Finish[1],false);
        FNRMeshData::Pack(MoveTemp(Kit.Glass),Out->Finish[2],false);
        FNRMeshData::Pack(MoveTemp(Kit.Signs),Out->Finish[3],false);
        for(auto& Part:Out->Finish)if(!Part.ProcIndexBuffer.IsEmpty()){
            for(const auto& H:Snapshot)for(const auto& Bay:H.ShopSpaces)
                NROpenings::Carve(Part,FTransform::Identity,Bay.Opening);
        }
        return Out;
        });
    }
    NROpenings::FRegistry Openings;
    TMap<FIntPoint,FBlock> Blocks;
    TSet<FIntPoint> Active;
    // A station, hospital or industrial shed can span many blocks. Keep the
    // owning row in one place and index just the extra neighbouring keys.
    TMap<FIntPoint,TArray<FIntPoint>> Wide;
    TSet<FIntPoint> Oversize;
    template<class T> void Around(const FVector2D& Point,T&& Fn)const{
        const FIntPoint Cell=At(Point);
        auto Read=[&](FIntPoint K){if(const auto* B=Blocks.Find(K))for(const auto& H:B->Rows)
            if(H.Source.IsValid()&&H.Source->IsVisible()&&IsValid(H.Source->GetOwner())&&!H.Source->GetOwner()->IsHidden()&&
               (H.Center-Point).SizeSquared()<=FMath::Square(H.Radius+750.))Fn(H);
        };
        for(int32 U=-1;U<=1;++U)for(int32 V=-1;V<=1;++V)Read(Cell+FIntPoint(U,V));
        if(const auto* Extra=Wide.Find(Cell))for(auto K:*Extra)if(!Oversize.Contains(K))Read(K);
        for(auto K:Oversize)if(FMath::Abs(K.X-Cell.X)>1||FMath::Abs(K.Y-Cell.Y)>1)Read(K);
    }
    TSet<TWeakObjectPtr<UProceduralMeshComponent>> Shadowed;
    TArray<TWeakObjectPtr<APointLight>> Lights;
    double Next=0.,NextLighting=0.,NextPrune=0.,NextWidePrune=0.;
    static constexpr double Span=3800.;
    static FIntPoint At(FVector2D V){return {FMath::FloorToInt32(V.X/Span),FMath::FloorToInt32(V.Y/Span)};}
    void Add(NRCityArchitecture::FHouse&& House,UProceduralMeshComponent* Mesh){
        if(!Mesh||House.Base.Num()<3||House.Base.Num()>256||House.Base.Num()!=House.Cornice.Num())return;
        House.Source=Mesh;
        House.Shape();
        const auto Cell=At(House.Center);
        const double Range=House.Radius+750.;
        if(Range>Span*9.)Oversize.Add(Cell);
        else if(Range>Span){
            const FIntPoint Lo=At(House.Center-FVector2D(Range,Range)),Hi=At(House.Center+FVector2D(Range,Range));
            for(int32 U=Lo.X;U<=Hi.X;++U)for(int32 V=Lo.Y;V<=Hi.Y;++V)
                if(FMath::Abs(U-Cell.X)>1||FMath::Abs(V-Cell.Y)>1)Wide.FindOrAdd(FIntPoint(U,V)).AddUnique(Cell);
        }
        auto& Block=Blocks.FindOrAdd(Cell);
        if(Block.Ready<=0.)Block.Ready=FPlatformTime::Seconds()+.07;
        Block.Rows.Add(MoveTemp(House));
    }
    void Retire(){
        Openings.Refresh(true);
        for(auto& Pair:Blocks)Pair.Value.Drop();
        for(auto& Lamp:Lights)if(Lamp.IsValid())Lamp->Destroy();
    }
};
void ANRGameMode::AttachSurveySurface(UProceduralMeshComponent* C,UProceduralMeshComponent* Layer){
    if(CityStudio&&C&&Layer)CityStudio->Openings.Mirror(C,Layer);
}
void ANRGameMode::ClearCityArchitecture(){
    LeaveBuilding(false);ReleaseHome();ClearRetail();
    if(CityStudio){CityStudio->Retire();CityStudio.Reset();}
}
void ANRGameMode::InitCityMaterials(){
    if(!CityStudio)CityStudio=MakeShared<FCityStudio>();
    auto Dynamic=[this](const TCHAR* Key)->UMaterialInstanceDynamic*{
        auto* Parent=NamedMaterial(Key);if(!Parent)return nullptr;
        auto* MID=UMaterialInstanceDynamic::Create(Parent,this);
        if(MID)MID->SetScalarParameterValue(TEXT("NRNight"),CityNight);
        return MID;
    };
    if(!MappedFacadeMaterial)MappedFacadeMaterial=Dynamic(TEXT("M_NRMappedFacade"));
    if(!CityGlassMaterial)CityGlassMaterial=Dynamic(TEXT("M_NRGlazing"));
    if(!CityCladdingMaterial)CityCladdingMaterial=Dynamic(TEXT("M_NRCladding"));
    if(!CityHardwareMaterial)CityHardwareMaterial=NamedMaterial(TEXT("M_NRCityHardware"));
    if(!CityRoofMaterial)CityRoofMaterial=Dynamic(TEXT("M_NRRoof"));
    if(!CitySignMaterial)CitySignMaterial=Dynamic(TEXT("M_NRSign"));
    if(!CityAsphaltMaterial)CityAsphaltMaterial=Dynamic(TEXT("M_NRAsphalt"));
}

void ANRGameMode::TickCityArchitecture(APawn* Pawn){
    if(!CityStudio||!Pawn||bEarthPreview||!HasTerrain())return;
    auto& Studio=*CityStudio;
    const double Now=FPlatformTime::Seconds();
    if(Now<Studio.Next)return;
    Studio.Openings.Refresh();
    Studio.Next=Now+(ContextFrameMs>35.?.081:.036);
    const auto Location=Pawn->GetActorLocation();
    const FVector2D Focus(Location);
    const FIntPoint Cell=FCityStudio::At(Focus);
    constexpr double Size=FCityStudio::Span;
    constexpr double Range=15400.;
    const bool Finished=Studio.Pending.IsValid()&&Studio.Pending.IsReady();
    TSharedPtr<FCityStudio::FPrepared> Prepared;
    if(Finished){
        Prepared=Studio.Pending.Get();
        Studio.Pending=TFuture<TSharedPtr<FCityStudio::FPrepared>>();
    }
    auto Distance=[&](FIntPoint Key){
        const FVector2D Mid((Key.X+.5)*Size,(Key.Y+.5)*Size);
        return (Focus-Mid).SizeSquared();
    };
    if(Studio.NextPrune<=Now){
        Studio.NextPrune=Now+8.;
        for(auto It=Studio.Blocks.CreateIterator();It;++It){
            auto& B=It.Value();
            B.Rows.RemoveAll([](const auto& H){return !H.Source.IsValid();});
            if(B.Rows.IsEmpty()){B.Drop();Studio.Active.Remove(It.Key());It.RemoveCurrent();}
        }
    }
    if(!Studio.Wide.IsEmpty()&&Now>=Studio.NextWidePrune){
        Studio.NextWidePrune=Now+20.;
        for(auto It=Studio.Wide.CreateIterator();It;++It){
            It.Value().RemoveAll([&](FIntPoint K){return !Studio.Blocks.Contains(K);});
            if(It.Value().IsEmpty())It.RemoveCurrent();
        }
        for(auto It=Studio.Oversize.CreateIterator();It;++It)if(!Studio.Blocks.Contains(*It))It.RemoveCurrent();
    }
    for(auto It=Studio.Active.CreateIterator();It;++It){
        if(Distance(*It)<=FMath::Square(Range+3800.))continue;
        if(auto* Block=Studio.Blocks.Find(*It))Block->Drop();
        It.RemoveCurrent();
    }
    TSet<TWeakObjectPtr<UProceduralMeshComponent>> Shadows;
    FCityStudio::FBlock* Selected=nullptr;
    FIntPoint SelectedKey(0,0);uint32 SelectedSig=0;double Best=1.e16;bool SelectedNear=false;
    TArray<const NRCityArchitecture::FHouse*> Work;
    auto Visible=[](const auto& H){return H.Source.IsValid()&&H.Source->IsVisible()&&H.Source->GetOwner()&&!H.Source->GetOwner()->IsHidden();};
    // A registered survey, rectified facade, or photographed wall reserves its
    // footprint. Do not float reconstructed windows in front of those pixels.
    for(int32 X=-7;X<=7;++X)for(int32 Y=-7;Y<=7;++Y){
        const auto K=Cell+FIntPoint(X,Y);
        auto* B=Studio.Blocks.Find(K);if(!B)continue;
        const double Dist=Distance(K);
        if(Dist>FMath::Square(24500.))continue;
        for(const auto& H:B->Rows)if(!H.Composite&&Visible(H))Shadows.Add(H.Source);
        if(Dist>FMath::Square(Range)&&!Studio.Active.Contains(K))continue;
        if(Now<B->Ready)continue;
        const bool Close=Dist<FMath::Square(B->Close?8100.:7100.);
        uint32 Sig=Close?7u:11u;
        TArray<const NRCityArchitecture::FHouse*,TInlineAllocator<16>> Live;
        for(const auto& H:B->Rows){
            if(!Visible(H))continue;
            if(!H.Composite){
                if(SuppressedRegionalWalls.Contains(H.Source)||H.Source->ComponentHasTag(TEXT("NROpenSurvey")))continue;
                bool Replaced=false;
                for(const auto& R:B->Rows)if(R.Composite&&Visible(R)&&
                    (R.Center-H.Center).SizeSquared()<FMath::Square(FMath::Min(210.,.27*H.Radius))&&
                    FMath::Abs(R.Radius-H.Radius)<H.Radius*.4){Replaced=true;break;}
                if(Replaced)continue;
            }
            if(H.ContactShell.IsValid()&&!SuppressedRegionalWalls.Contains(H.ContactShell))continue;
            Sig=HashCombineFast(Sig,HashCombineFast(GetTypeHash(H.Source),H.Plan.Seed));
            for(const auto& Bay:H.ShopSpaces)if(Bay.Actor.IsValid())Sig=HashCombineFast(Sig,GetTypeHash(Bay.Actor));
            if(const uint32 Stamp=Studio.Openings.Reservations.Stamp(H.Center,H.Radius))
                Sig=HashCombineFast(Sig,Stamp);
            Live.Add(&H);
        }
        if(Live.IsEmpty()){
            if(B->Signature){B->Drop();Studio.Active.Remove(K);}continue;
        }
        if(!Sig)Sig=1u;
        if(Prepared&&K==Studio.PendingKey&&Sig==Studio.PendingSignature&&B->Signature!=Sig){
            auto* M=Prepared->Size?MakeMesh(GetWorld()):nullptr;
            if(!Prepared->Size||M){
                if(M){
                    M->bUseAsyncCooking=true;M->SetCanEverAffectNavigation(false);
                    M->SetCastShadow(Close);M->SetCullDistance(21600.f);
                    UMaterialInterface* Mats[]={CityCladdingMaterial.Get(),CityHardwareMaterial.Get(),CityGlassMaterial.Get(),CitySignMaterial.Get()};
                    int32 Slot=0;
                    // Install the only colliding surface last to avoid cooking
                    // it repeatedly while the other finish sections arrive.
                    for(int32 Part:{1,2,3,0}){
                        const auto& Section=Prepared->Finish[Part];if(Section.ProcIndexBuffer.IsEmpty())continue;
                        M->SetMaterial(Slot,Mats[Part]?Mats[Part]:SurfaceMaterial.Get());
                        M->SetProcMeshSection(Slot,Section);
                        NRImpact::Register(M,Part==2?NRImpact::EPart::Glass:NRImpact::EPart::Facade,Slot++);
                    }
                }
                B->Drop();B->Detail=M;B->Signature=Sig;B->Close=Close;
                B->Ready=0.;B->Lamps=MoveTemp(Prepared->Lamps);Studio.Active.Add(K);
            }
        }
        if(!Studio.Pending.IsValid()&&B->Signature!=Sig&&Dist<Best){
            Selected=B;SelectedKey=K;SelectedSig=Sig;Best=Dist;SelectedNear=Close;
            Work.Reset();Work.Append(Live.GetData(),Live.Num());
        }
    }
    for(const auto& M:Studio.Shadowed)if(M.IsValid()&&!Shadows.Contains(M))M->SetCastShadow(false);
    for(const auto& M:Shadows)if(M.IsValid()&&!Studio.Shadowed.Contains(M))M->SetCastShadow(true);
    Studio.Shadowed=MoveTemp(Shadows);
    if(Selected&&CityCladdingMaterial&&CityGlassMaterial){
        if(!Studio.Pending.IsValid())Studio.Begin(SelectedKey,SelectedSig,SelectedNear,Work);
    }
    if(Now<Studio.NextLighting)return;
    Studio.NextLighting=Now+.23;
    TArray<NRCityArchitecture::FGlow> Sources;
    if(CityNight>.015f){
        for(const auto& K:Studio.Active)if(const auto* B=Studio.Blocks.Find(K))
            for(const auto& L:B->Lamps)if(FVector::DistSquared(Location,L.P)<FMath::Square(4800.))Sources.Add(L);
        Sources.Sort([&](const auto& A,const auto& B){return FVector::DistSquared(Location,A.P)<FVector::DistSquared(Location,B.P);});
    }
    const int32 Total=FMath::Min(Sources.Num(),10);
    for(int32 I=0;I<FMath::Max(Studio.Lights.Num(),Total);++I){
        if(I>=Total){if(auto* L=Studio.Lights[I].Get())L->GetLightComponent()->SetVisibility(false);continue;}
        if(!Studio.Lights.IsValidIndex(I))Studio.Lights.AddDefaulted();
        auto* Lamp=Studio.Lights[I].Get();
        if(!Lamp){
            Lamp=GetWorld()->SpawnActor<APointLight>();
            if(!Lamp)continue;
            Studio.Lights[I]=Lamp;
            Lamp->GetLightComponent()->SetMobility(EComponentMobility::Movable);
            Lamp->GetLightComponent()->SetCastShadows(false);
        }
        const auto& L=Sources[I];Lamp->SetActorLocation(L.P);
        if(auto* Bulb=Cast<UPointLightComponent>(Lamp->GetLightComponent())){
            Bulb->SetVisibility(true);Bulb->SetLightColor(L.Tint);
            Bulb->SetAttenuationRadius(480.f);Bulb->SetSourceRadius(21.f);
            Bulb->SetIntensity(L.Power*CityNight*FMath::Clamp(1.f-float(FVector::Distance(Location,L.P))/4800.f,0.f,1.f));
        }
    }
}

void ANRGameMode::StartCityLighting(){
    CityMoon=GetWorld()->SpawnActor<ADirectionalLight>();
    if(CityMoon){
        auto* Fill=CityMoon->GetLightComponent();
        Fill->SetMobility(EComponentMobility::Movable);
        Fill->SetCastShadows(false);
        Fill->SetLightColor(FLinearColor(.51f,.66f,1.f));
        Fill->SetIntensity(0.f);
        CityMoon->SetActorRotation(FRotator(-38.f,218.f,0.f));
    }
    CitySky=GetWorld()->SpawnActor<ASkyLight>();
    if(CitySky){
        auto* Dome=CitySky->GetLightComponent();Dome->SetMobility(EComponentMobility::Movable);
        Dome->SetLowerHemisphereColor(FLinearColor(.034f,.032f,.029f));
    }
    if(Sun)if(auto* Disc=Cast<UDirectionalLightComponent>(Sun->GetLightComponent())){
        Disc->SetLightSourceAngle(1.78f);Disc->SetLightSourceSoftAngle(.84f);
    }
    CityHaze=GetWorld()->SpawnActor<AExponentialHeightFog>();
    if(CityHaze){
        auto* Fog=CityHaze->GetComponent();
        Fog->SetMobility(EComponentMobility::Movable);
        Fog->SetStartDistance(3600.f);
        Fog->SetFogHeightFalloff(.17f);Fog->SetFogMaxOpacity(.62f);
    }
    CityGrade=GetWorld()->SpawnActor<APostProcessVolume>();
    if(CityGrade){
        CityGrade->bUnbound=true;CityGrade->Priority=-1.f;
        auto& S=CityGrade->Settings;
        S.bOverride_ScreenSpaceReflectionIntensity=true;S.ScreenSpaceReflectionIntensity=100.f;
        S.bOverride_ScreenSpaceReflectionQuality=true;S.ScreenSpaceReflectionQuality=88.f;
        S.bOverride_ScreenSpaceReflectionMaxRoughness=true;S.ScreenSpaceReflectionMaxRoughness=.76f;
        S.bOverride_BloomIntensity=true;
        S.bOverride_VignetteIntensity=true;S.VignetteIntensity=.127f;
        S.bOverride_MotionBlurAmount=true;S.MotionBlurAmount=.16f;
        S.bOverride_AutoExposureBias=true;
        S.bOverride_AutoExposureSpeedUp=true;S.AutoExposureSpeedUp=3.7f;
        S.bOverride_AutoExposureSpeedDown=true;S.AutoExposureSpeedDown=1.45f;
        S.bOverride_AmbientOcclusionIntensity=true;S.AmbientOcclusionIntensity=.87f;
        S.bOverride_AmbientOcclusionRadius=true;S.AmbientOcclusionRadius=78.f;
        S.bOverride_ColorContrast=true;S.ColorContrast=FVector4(1.018,1.017,1.012,1.045);
        S.bOverride_ColorSaturation=true;S.ColorSaturation=FVector4(1.,.99,.985,.98);
    }
    NextCityLighting=0.;TickCityLighting();
}
void ANRGameMode::TickCityLighting(){
    const double Now=FPlatformTime::Seconds();
    if(Now<NextCityLighting)return;
    NextCityLighting=Now+.18;
    const float Rain=NRWeather::Intensity(this);
    const float Angle=(Hour-6.f)*15.f;
    const float Alt=FMath::Sin(FMath::DegreesToRadians(Angle));
    const float Day=FMath::SmoothStep(-.115f,.16f,Alt);
    const float High=FMath::SmoothStep(.04f,.70f,Alt);
    CityNight=1.f-FMath::SmoothStep(-.095f,.21f,Alt);
    if(Sun){
        Sun->SetActorRotation(FRotator(-Angle,35.f,0));
        auto* Light=Sun->GetLightComponent();
        Light->SetLightColor(FMath::Lerp(FLinearColor(1.f,.54f,.31f),FLinearColor(1.f,.938f,.855f),High));
        Light->SetIntensity(6.35f*FMath::Max(0.f,Alt)*(1.f-.73f*Rain));
    }
    if(CityMoon){
        // Soft, shadowless bounce for movable meshes and the unbaked
        // streamed city. Keep the fill opposite the incident sun.
        auto* Bounce=CityMoon->GetLightComponent();
        Bounce->SetLightColor(FMath::Lerp(FLinearColor(.54f,.71f,1.f),FLinearColor(.73f,.852f,1.f),Day));
        Bounce->SetIntensity(.17f*CityNight+(.25f+.54f*High)*Day);
        CityMoon->SetActorRotation(FRotator(-32.f,Alt>0.f&&Hour>12.f?35.f:215.f,0.f));
    }
    if(CitySky){
        auto* Sky=CitySky->GetLightComponent();
        Sky->SetIntensity((.36f+1.55f*Day)*(1.f-.26f*Rain));
        Sky->SetLightColor(FMath::Lerp(FLinearColor::White,FLinearColor(.69f,.816f,1.f),Rain));
        const int32 Interval=FMath::FloorToInt(Hour*3.f);
        if(Interval!=SkyInterval){SkyInterval=Interval;Sky->RecaptureSky();}
    }
    if(CityHaze){
        auto* Fog=CityHaze->GetComponent();
        Fog->SetFogDensity(.010f+.006f*(1.f-High)+.046f*Rain);
        Fog->SetFogInscatteringColor(FMath::Lerp(FLinearColor(.017f,.028f,.061f),FLinearColor(.385f,.51f,.647f),Day));
    }
    if(CityGrade){
        CityGrade->Settings.BloomIntensity=.23f+.39f*CityNight+.075f*Rain;
        CityGrade->Settings.ScreenSpaceReflectionMaxRoughness=.68f+.16f*Rain;
        CityGrade->Settings.AutoExposureBias=-.23f-.19f*CityNight;
    }
    for(auto* Mat:{Cast<UMaterialInstanceDynamic>(MappedFacadeMaterial.Get()),CityCladdingMaterial.Get(),
                   CityRoofMaterial.Get(),CityGlassMaterial.Get(),CitySignMaterial.Get(),CityAsphaltMaterial.Get()})
        if(Mat)Mat->SetScalarParameterValue(TEXT("NRNight"),CityNight);
}
