void ANRGameMode::UpdateMappedLandscape(){
    const double Now=FPlatformTime::Seconds();
    if(Now<LandscapeNext||!HasTerrain()||bEarthPreview||bTunnelLocalGeo||CenterX<0||TileWidth<1)return;
    auto* PC=GetWorld()->GetFirstPlayerController();if(!PC||!PC->GetPawn())return;
    const FVector Pos=PC->GetPawn()->GetActorLocation();
    if(!LandscapePending.Num()){
        LandscapeNext=Now+1.5;
        const auto M=Mercator(GeographicPosition(Pos).X,GeographicPosition(Pos).Y);
        int32 Dx=int32(M.X)-CenterX;if(Dx>8192)Dx-=16384;if(Dx< -8192)Dx+=16384;
        const int32 Dy=int32(M.Y)-CenterY,Half=TileWidth/2;
        const int32 Current=(Dy+Half)*TileWidth+(Dx+Half);
        if(FMath::Abs(Dx)>Half||FMath::Abs(Dy)>Half||!TerrainTiles.Contains(Current)||FarTerrain.Contains(Current))return;
        const int32 TX=(int32(M.X)+16384)%16384,TY=int32(M.Y);
        const auto TileName=FString::Printf(TEXT("14-%d-%d.json"),TX,TY);
        FString File=FPaths::Combine(WorldDir(),TEXT("mapped-landscape-v2"),TileName);
        bool bLegacy=!IFileManager::Get().FileExists(*File);
        const bool bNatureOnly=LandscapeBuilt.Contains(Current)&&(!LandscapeLegacy.Contains(Current)||bLegacy);
        if(bNatureOnly&&bLegacy)return;
        if(bLegacy)File=FPaths::Combine(WorldDir(),TEXT("mapped-landscape-v1"),TileName);
        const FDateTime Stamp=IFileManager::Get().GetTimeStamp(*File);
        if(bNatureOnly&&NatureCacheSeen.FindRef(Current)==Stamp)return;
        const auto Size=IFileManager::Get().FileSize(*File);if(Size<10||Size>2300000)return;
        FString Digest;TArray<uint8> Bytes;
        if(!FFileHelper::LoadFileToString(Digest,*(File+TEXT(".sha256")))||Digest.TrimStartAndEnd().Len()!=64||
           !FFileHelper::LoadFileToArray(Bytes,*File)||Bytes.Num()!=Size||
           !NRSHA256::Matches(NRSHA256::Hash(Bytes.GetData(),std::size_t(Bytes.Num())),*Digest.TrimStartAndEnd(),64))return;
        FUTF8ToTCHAR Text(reinterpret_cast<const ANSICHAR*>(Bytes.GetData()),Bytes.Num());
        TSharedPtr<FJsonObject> Doc;const TArray<TSharedPtr<FJsonValue>>* Rows=nullptr;
        const TSharedPtr<FJsonObject>* Tile=nullptr;double Schema=0,X=0,Y=0;FString Credit;
        if(!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(FString(Text.Length(),Text.Get())),Doc)||!Doc.IsValid()||
           !Doc->TryGetNumberField(TEXT("schema"),Schema)||Schema!=(bLegacy?1.:2.)||!Doc->TryGetStringField(TEXT("source"),Credit)||!Credit.Contains(TEXT("ODbL"))||
           !Doc->TryGetObjectField(TEXT("tile"),Tile)||!Tile||!Tile->IsValid()||
           !(*Tile)->TryGetNumberField(TEXT("x"),X)||!(*Tile)->TryGetNumberField(TEXT("y"),Y)||X!=TX||Y!=TY||
           !Doc->TryGetArrayField(TEXT("rows"),Rows)||!Rows||Rows->Num()>13000)return;
        NatureCacheSeen.Add(Current,Stamp);
        ReadLandforms(Current,Doc);
        if(bNatureOnly)return;
        struct FOrderedLandscape {double D;TSharedPtr<FJsonValue> Row;};
        TArray<FOrderedLandscape> Ordered;Ordered.Reserve(Rows->Num());
        const FVector2D PlayerGeo=GeographicPosition(Pos);
        const double C=FMath::Cos(FMath::DegreesToRadians(PlayerGeo.X));
        for(const auto& Item:*Rows){
            const TArray<TSharedPtr<FJsonValue>> *Row=nullptr,*Coords=nullptr,*First=nullptr;
            if(!Item.IsValid()||!Item->TryGetArray(Row)||!Row||Row->Num()<3||!(*Row)[2]->TryGetArray(Coords)||!Coords||Coords->Num()!=2)continue;
            if((*Coords)[0]->TryGetArray(First)&&First&&First->Num()==2)Coords=First;
            double LA=0,LO=0;
            if(!(*Coords)[0]->TryGetNumber(LO)||!(*Coords)[1]->TryGetNumber(LA)||!FMath::IsFinite(LO)||!FMath::IsFinite(LA))continue;
            const double Delta=FMath::Fmod(LO-PlayerGeo.Y+540.,360.)-180.;
            const double D=FMath::Square(LA-PlayerGeo.X)+FMath::Square(Delta*C);
            Ordered.Add({D,Item});
        }
        Ordered.StableSort([](const FOrderedLandscape& A,const FOrderedLandscape& B){return A.D<B.D;});
        if(!bLegacy&&LandscapeLegacy.Remove(Current)>0){
            if(const auto* Old=VegetationActors.Find(Current);Old&&IsValid(Old->Get()))Old->Get()->Destroy();
            VegetationActors.Remove(Current);
        }
        if(bLegacy)LandscapeLegacy.Add(Current);
        LandscapeBuilt.Add(Current);LandscapePending.Reserve(Ordered.Num());for(auto& R:Ordered)LandscapePending.Add(MoveTemp(R.Row));
        LandscapeSection=Current;LandscapeAt=0;
        LandscapeCounts.Reset();LandscapePavingBatches=0;
        UE_LOG(LogTemp,Display,TEXT("NightRelay mapped landscape input | tile %d/%d | %d evidence rows | %s"),TX,TY,Rows->Num(),*Credit);
    }
    LandscapeNext=Now+.035;
    if(LandscapePending.IsEmpty())return;
    auto& LandscapeOwner=VegetationActors.FindOrAdd(LandscapeSection);
    if(!IsValid(LandscapeOwner.Get()))LandscapeOwner=GetWorld()->SpawnActor<AActor>();
    if(!LandscapeOwner)return;
    const auto Point=[&](const TSharedPtr<FJsonValue>& Value,FVector& Out){
        const TArray<TSharedPtr<FJsonValue>>* A=nullptr;double Lo=0,La=0;
        return Value.IsValid()&&Value->TryGetArray(A)&&A&&A->Num()==2&&(*A)[0]->TryGetNumber(Lo)&&(*A)[1]->TryGetNumber(La)&&
            FMath::IsFinite(Lo)&&FMath::IsFinite(La)&&FMath::Abs(Lo)<=180.&&FMath::Abs(La)<85.&&LocalPosition(FVector2D(La,Lo),Out);
    };
    const auto Ground=[&](FVector& P){
        if(!FMath::IsFinite(P.X)||!FMath::IsFinite(P.Y)||FMath::Max(FMath::Abs(P.X),FMath::Abs(P.Y))>RegionSize*50.-2.)return false;
        const double Z=GroundHeight(P.X,P.Y);FHitResult Hit;
        FCollisionQueryParams Q(SCENE_QUERY_STAT(NRMappedLandscape),true,PC->GetPawn());
        if(!GetWorld()->LineTraceSingleByChannel(Hit,FVector(P.X,P.Y,Z+320.),FVector(P.X,P.Y,Z-40.),ECC_Visibility,Q)||
            !Hit.GetComponent()||!Hit.GetComponent()->ComponentHasTag(TEXT("NRDriveTerrain"))||Hit.ImpactNormal.Z<.74)return false;
        P.Z=Hit.ImpactPoint.Z;return true;
    };
    const auto Mesh=[&](const TCHAR* Name,const TCHAR* Mat,int32 Cull,bool bShadow=false){
        const FName ComponentName(bShadow?*(FString(Name)+TEXT("_NearShadow")):Name);
        UHierarchicalInstancedStaticMeshComponent* C=FindObject<UHierarchicalInstancedStaticMeshComponent>(LandscapeOwner.Get(),*ComponentName.ToString());
        if(IsValid(C))return C;
        const FString Path=FString::Printf(TEXT("/Game/NightRelayGenerated/%s.%s"),Name,Name);
        auto* Asset=LoadObject<UStaticMesh>(nullptr,*Path);
        if(!Asset)return static_cast<UHierarchicalInstancedStaticMeshComponent*>(nullptr);
        C=NewObject<UHierarchicalInstancedStaticMeshComponent>(LandscapeOwner.Get(),ComponentName);
        if(!LandscapeOwner->GetRootComponent())LandscapeOwner->SetRootComponent(C);else C->SetupAttachment(LandscapeOwner->GetRootComponent());
        LandscapeOwner->AddInstanceComponent(C);C->SetStaticMesh(Asset);
        if(Mat&&*Mat)if(auto* Material=NamedMaterial(Mat))C->SetMaterial(0,Material);
        C->SetCollisionEnabled(ECollisionEnabled::NoCollision);C->SetCanEverAffectNavigation(false);
        C->SetCastShadow(bShadow);C->SetCullDistances(Cull/2,Cull);C->RegisterComponent();return C;
    };
    FNRMeshData Walk,WalkAsphalt,Grass,Solar;FNRPlanting Vegetation;
    const double Deadline=FPlatformTime::Seconds()+Pacing.Slice(.0017,.00037);
    const auto Number=[](const TArray<TSharedPtr<FJsonValue>>& P,int32 I,double Def,double Min,double Max){
        double V=0.;return P.IsValidIndex(I)&&P[I]->TryGetNumber(V)&&FMath::IsFinite(V)&&V>=Min&&V<=Max?V:Def;
    };
    int32 Built=0;
    for(;LandscapeAt<LandscapePending.Num()&&Built<36;++LandscapeAt,++Built){
        if(Built>0&&FPlatformTime::Seconds()>Deadline)break;
        const TArray<TSharedPtr<FJsonValue>>* A=nullptr;
        if(!LandscapePending[LandscapeAt].IsValid()||!LandscapePending[LandscapeAt]->TryGetArray(A)||!A||A->Num()<3)continue;
        const auto& Row=*A;FString Kind,Id;if(!Row[0]->TryGetString(Kind)||!Row[1]->TryGetString(Id))continue;
        if(Kind==TEXT("sidewalk")){
            const TArray<TSharedPtr<FJsonValue>>* L=nullptr;FVector F,G;
            if(!Row[2]->TryGetArray(L)||!L||L->Num()!=2||!Point((*L)[0],F)||!Point((*L)[1],G))continue;
            const double Length=FVector::Dist2D(F,G);
            if(Length<12.||Length>550.)continue;
            if(FMath::Max(FMath::Abs(F.X),FMath::Abs(F.Y))>RegionSize*50.-2.||
               FMath::Max(FMath::Abs(G.X),FMath::Abs(G.Y))>RegionSize*50.-2.)continue;
            const double H=50.*Number(Row,3,1.6,.65,8.);
            // Hand mapped sidewalk geometry solely into the unified road corridor pass
            // so sidewalks are always anchored to the live graded road/terrain datum
            // and never float over cut slopes after RoadFormation updates.
            RegisterStreetWalk(F,G,H);
            ++LandscapeCounts.FindOrAdd(Kind);continue;
        }
        FVector P;if(!Point(Row[2],P)||!Ground(P))continue;
        const uint32 Seed=GetTypeHash(Id);
        if(Kind==TEXT("cultivation")){
            #include "NRCultivation.inl"
        }else if(Kind==TEXT("tree")||Kind==TEXT("forest")){
            FString Type,Evidence;
            if(Row.IsValidIndex(4))Row[4]->TryGetString(Type);
            if(Row.IsValidIndex(5))Row[5]->TryGetString(Evidence);
            const bool Forest=Kind==TEXT("forest");
            const bool Exact=Evidence==TEXT("mapped-tree-point");
            if((Forest&&Evidence!=TEXT("mapped-woodland-area"))||
               (!Forest&&!Exact&&Evidence!=TEXT("mapped-tree-row")))continue;
            // These are cooked, independently licensed mesh slots, not
            const double Form=double((Seed>>12)%100u)/99.;
            const double H=Number(Row,3,(Forest?7.5:5.9)+Form*(Forest?5.2:3.4),2.,38.)*100.;
            Vegetation.Tree(P,H,H*(Type==TEXT("needleleaf")?.39:.54+.21*Form),Seed);
            if(Forest&&FVector::DistSquared2D(P,Pos)<FMath::Square(32000.)){
                for(int32 J=0;J<4;J++){
                    const uint32 K=HashCombineFast(Seed,uint32(J+17));
                    FVector Root=P+FRotator(0,K%360u,0).Vector()*(143.+K%335u);
                    if(!Ground(Root)||FMath::Abs(Root.Z-P.Z)>280.)continue;
                    Vegetation.Add(J==0?ENRPlant::Cistus:ENRPlant::Abelia,Root,142.,131.,58.+K%89u,K%360u,K);
                }
            }
        }else if(Kind==TEXT("grass")||Kind==TEXT("field")||Kind==TEXT("rice")||Kind==TEXT("solar")){
            const bool Meadow=Kind==TEXT("grass"),Cover=Kind!=TEXT("solar")&&Number(Row,3,0.,0.,1.)>.5;
            const bool PV=Kind==TEXT("solar"),Rice=Kind==TEXT("rice");
            const double X=PV?Number(Row,3,0.,2.,145.)*50.:Number(Row,4,0.,5.,10.)*(Cover?44.:23.);
            const double Y=PV?Number(Row,4,0.,1.,145.)*50.:X;
            if(X<=0.||Y<=0.)continue;
            const double Axis=PV?Number(Row,6,0.,-180.,180.):90.;
            const FVector D=FRotator(0.,90.-Axis,0.).Vector(),S=FVector::CrossProduct(FVector::UpVector,D);
            const FLinearColor Color=PV?FLinearColor(.026f,.045f,.077f):Rice?FLinearColor(.126f,.153f,.087f):Meadow?FLinearColor(.143f,.213f,.091f):FLinearColor(.208f,.148f,.097f);
            FVector Q[]={P-D*X-S*Y,P+D*X-S*Y,P-D*X+S*Y,P+D*X+S*Y};
            if(!Ground(Q[0])||!Ground(Q[1])||!Ground(Q[2])||!Ground(Q[3]))continue;
            FVector Foot[4]={Q[0],Q[1],Q[2],Q[3]};
            if(PV){
                bool Flat=true;for(const auto& V:Q)Flat&=FMath::Abs(V.Z-P.Z)<80.;if(!Flat)continue;
                const double H=Number(Row,5,1.3,.3,5.)*100.;
                for(int32 J=0;J<4;++J)Q[J].Z=P.Z+H+(J>=2?20.:0.);
                const int32 I=Solar.V.Num();
                const double ModuleU=2.*X/113.,ModuleV=2.*Y/188.;
                const FVector N=FVector::CrossProduct(Q[1]-Q[0],Q[2]-Q[0]).GetSafeNormal();
                for(int32 J=0;J<4;++J)Solar.Vertex(Q[J]+N*.55,N,FVector2D((J%2)*ModuleU,(J/2)*ModuleV),Color,D);
                Solar.I.Append({I,I+2,I+1,I+1,I+2,I+3});
            }
            // The terrain shader owns the ground. Only the 3D canopy is instanced.
            if(Cover&&FVector::DistSquared2D(P,Pos)<FMath::Square(15000.)){
                const int32 Columns=Meadow?5:Rice?4:3;
                for(int32 J=0;J<Columns*Columns;++J){
                    const uint32 K=HashCombineFast(Seed,uint32(J+17));
                    const double U=(Meadow?double(K%127u)/126.:(double(J%Columns)+.5)/Columns)*1.64-.82;
                    const double V=(Meadow?double((K>>8)%127u)/126.:(double(J/Columns)+.5)/Columns)*1.64-.82;
                    FVector B=P+D*(U*X)+S*(V*Y);if(!Ground(B))continue;B.Z+=2.;
                    const double H=(Meadow?14.:Rice?29.:18.)+double((K>>16)%19u);
                    Vegetation.Add(Meadow?(K%3u?ENRPlant::Cynodon:ENRPlant::Lolium):
                        Rice?ENRPlant::Cyperus:ENRPlant::Setaria,B-FVector(0,0,4.),83.,77.,H,K%360u,K);
                }
            }
            if(PV)for(double U:{.22,.78}){
                const FVector Bottom=FMath::Lerp(FMath::Lerp(Foot[0],Foot[1],U),FMath::Lerp(Foot[2],Foot[3],U),.5);
                const FVector Top=FMath::Lerp(FMath::Lerp(Q[0],Q[1],U),FMath::Lerp(Q[2],Q[3],U),.5);
                const int32 O=Solar.V.Num();const FLinearColor Metal(.16f,.17f,.18f);
                for(const auto& P0:{Bottom-D*4.,Bottom+D*4.,Top-D*4.,Top+D*4.})Solar.Vertex(P0,S,FVector2D::ZeroVector,Metal,D);
                Solar.I.Append({O,O+1,O+2,O+1,O+3,O+2,O,O+2,O+1,O+1,O+2,O+3});
            }

        }else if(Kind==TEXT("greenhouse")){
            auto* C=Mesh(TEXT("SM_NRTunnelGreenhouse"),TEXT("M_NRPolyhouse"),69000);if(!C)continue;
            const double X=Number(Row,3,0.,2.,145.),Y=Number(Row,4,0.,2.,145.),Z=Number(Row,5,3.6,2.,14.);
            if(X<=0.||Y<=0.)continue;
            const double Axis=Number(Row,6,0.,-180.,180.);const auto Dir=FRotator(0,90.-Axis,0).Vector();
            const FVector Side=FVector::CrossProduct(FVector::UpVector,Dir);
            bool Clear=true;for(double S:{-.47,.47})for(double T:{-.47,.47}){FVector Foot=P+Dir*(S*X*100.)+Side*(T*Y*100.);if(!Ground(Foot)||FMath::Abs(Foot.Z-P.Z)>60.)Clear=false;}
            if(!Clear)continue;
            C->AddInstance(FTransform(FRotator(0,90.-Axis,0),P,FVector(X*.1,Y/6.,Z/3.15)),true);
        }else continue;
        ++LandscapeCounts.FindOrAdd(Kind);
    }
    Grove.Submit(LandscapeOwner.Get(),MoveTemp(Vegetation));
    if(!Walk.I.IsEmpty()||!WalkAsphalt.I.IsEmpty()||!Grass.I.IsEmpty()||!Solar.I.IsEmpty()){
        auto* C=FindObject<UProceduralMeshComponent>(LandscapeOwner.Get(),TEXT("NRMappedWalkSurface"));
        if(!C){
            C=NewObject<UProceduralMeshComponent>(LandscapeOwner.Get(),TEXT("NRMappedWalkSurface"));
            if(!LandscapeOwner->GetRootComponent())LandscapeOwner->SetRootComponent(C);else C->SetupAttachment(LandscapeOwner->GetRootComponent());
            LandscapeOwner->AddInstanceComponent(C);C->SetCollisionEnabled(ECollisionEnabled::NoCollision);C->SetCastShadow(false);
            C->SetCanEverAffectNavigation(false);C->RegisterComponent();
        }
        const auto Surf=[&](FNRMeshData& Paving,const TCHAR* Name){if(Paving.I.IsEmpty())return;
            const int32 Id=LandscapePavingBatches++;Paving.Section(C,Id,false);
            if(auto* Mat=NamedMaterial(Name))C->SetMaterial(Id,Mat);};
        Surf(Walk,TEXT("M_NRStreetKit"));Surf(WalkAsphalt,TEXT("M_Road"));
        Surf(Grass,TEXT("M_Surface"));Surf(Solar,TEXT("M_NRSolarGlass"));
    }
    if(LandscapeAt>=LandscapePending.Num()){
        UE_LOG(LogTemp,Display,TEXT("NightRelay mapped landscape cooked | tile section %d | tree %d forest %d grass %d field %d rice %d flooded %d greenhouse %d sidewalk %d solar %d | missing vegetation assets %d"),
            LandscapeSection,LandscapeCounts.FindRef(TEXT("tree")),LandscapeCounts.FindRef(TEXT("forest")),LandscapeCounts.FindRef(TEXT("grass")),LandscapeCounts.FindRef(TEXT("field")),
            LandscapeCounts.FindRef(TEXT("rice")),LandscapeCounts.FindRef(TEXT("flooded-rice")),LandscapeCounts.FindRef(TEXT("greenhouse")),LandscapeCounts.FindRef(TEXT("sidewalk")),LandscapeCounts.FindRef(TEXT("solar")),LandscapeCounts.FindRef(TEXT("tree-material-missing")));
        LandscapePending.Reset();
    }
}
