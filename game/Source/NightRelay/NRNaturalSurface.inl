#include "NRHabitat.inl"
// Same public tile and coverage as the landscape reader. Caches are
// region-local. Visual details are bounded around the active pawn.
struct ANRGameMode::FNaturalSurfaceState {
    struct FEdge {FVector Point;double Drop=0.,Width=0.,Bearing=361.;bool Fall=false;};
    struct FRegion {
        TArray<uint8> Grid;TArray<FEdge> Edges;
        NRBiome::FRaster Map,Observation;
        uint32 Version=0,Done=0;
    };
    struct FStand {
        TSharedPtr<FNRPlantLease> Bed;
        uint32 Stamp=0;
    };
    TMap<FIntPoint,FStand> Stands;
    TFuture<NRBiome::FResult> Bake;
    int32 Baking=INDEX_NONE;
    uint32 Revision=0;
    struct FPatch {TWeakObjectPtr<UProceduralMeshComponent> Component;TSharedPtr<FNRPlantLease> Bed;int LOD=0;uint32 Stamp=0;};
    TMap<int32,FRegion> Regions;
    TMap<FIntPoint,FPatch> Patches;
    TWeakObjectPtr<UMaterialInterface> Kit;
    uint32 Stamp=1;
    double Next=0.;
    static constexpr int Side=512;
    static constexpr double Pitch=1600.;
};
void ANRGameMode::ClearNature(){
    NatureCacheSeen.Reset();
    if(Nature){
        for(auto& Item:Nature->Patches)if(auto* Mesh=Item.Value.Component.Get())Mesh->GetOwner()->Destroy();
        Nature.Reset();
    }
}
void ANRGameMode::TerrainParameters(UMaterialInstanceDynamic* Ground)const{
    if(!Ground)return;
    Ground->SetScalarParameterValue(TEXT("PhotoWeight"),0.f);
    Ground->SetScalarParameterValue(TEXT("NRGround"),float(RegionSize/FMath::Max(1,TileWidth)));
    const double Latitude=FMath::RadiansToDegrees(std::atan(std::sinh(UE_DOUBLE_PI*(1.-2.*(CenterY+.5)/16384.))));
    const double Snow=FMath::Clamp(4930.-FMath::Pow(FMath::Abs(Latitude)/65.,1.66)*3610.,350.,5050.);
    // This line is an artistic altitude transition, not a weather report.
    Ground->SetScalarParameterValue(TEXT("NRSnowDatum"),float(Snow-ReferenceHeight));
}
void ANRGameMode::UpdateHabitat(int32 Section,TArray<uint8>&& Cells,bool bMapped){
    if(Cells.Num()!=NRBiome::Count||!TerrainTiles.Contains(Section))return;
    if(!Nature)Nature=MakeShared<FNaturalSurfaceState>();
    auto& R=Nature->Regions.FindOrAdd(Section);
    (bMapped?R.Map:R.Observation)=MakeShared<TArray<uint8>,ESPMode::ThreadSafe>(MoveTemp(Cells));
    R.Version=++Nature->Revision;Nature->Next=0.;
}
void ANRGameMode::ReadLandforms(int32 Section,const TSharedPtr<FJsonObject>& Doc){
    if(!Doc||!TerrainTiles.Contains(Section))return;
    const TSharedPtr<FJsonObject>* Field=nullptr;double Version=0.;
    if(!Doc->TryGetObjectField(TEXT("landform"),Field)||!Field||!Field->IsValid()||
       !(*Field)->TryGetNumberField(TEXT("v"),Version)||Version!=1.)return;
    using State=FNaturalSurfaceState;
    if(!Nature)Nature=MakeShared<State>();
    auto& Area=Nature->Regions.FindOrAdd(Section);
    TArray<uint8> Coverage;Area.Edges.Reset();Nature->Stamp++;
    double Size=0.;FString Encoded;TArray<uint8> Compressed;
    constexpr int Side=State::Side;
    if((*Field)->TryGetNumberField(TEXT("side"),Size)&&Size==Side&&
       (*Field)->TryGetStringField(TEXT("bytes"),Encoded)&&Encoded.Len()<=420000&&
       FBase64::Decode(Encoded,Compressed)&&Compressed.Num()>3){
        Coverage.SetNumZeroed(Side*Side);
        if(FCompression::UncompressMemory(NAME_Zlib,Coverage.GetData(),Coverage.Num(),Compressed.GetData(),Compressed.Num()))
            UpdateHabitat(Section,MoveTemp(Coverage),true);
    }
    const TArray<TSharedPtr<FJsonValue>>* Edges=nullptr;
    if(!(*Field)->TryGetArrayField(TEXT("events"),Edges)||!Edges||Edges->Num()>1024)return;
    for(const auto& Row:*Edges){
        const TArray<TSharedPtr<FJsonValue>>* Values=nullptr;
        if(!Row||!Row->TryGetArray(Values)||!Values||Values->Num()!=6)continue;
        double A[6]={};bool Good=true;
        for(int j=0;j<6;j++)Good&=(*Values)[j].IsValid()&&(*Values)[j]->TryGetNumber(A[j])&&FMath::IsFinite(A[j]);
        FVector At;
        if(!Good||(A[0]!=1.&&A[0]!=2.)||A[3]<0.||A[3]>420.||A[4]<0.||A[4]>500.||
            FMath::Abs(A[5])>361.||!LocalPosition(FVector2D(A[2],A[1]),At))continue;
        Area.Edges.Add({At,A[3]*100.,A[4]*100.,A[5],A[0]==1.});
    }
}
namespace NRUnderstory {
using V=FVector;
using C=FLinearColor;
using T=FVector2D;
static void Boulder(FNRMeshData& D,V Center,V Radii,FRandomStream& Rand,C Albedo,V Axis=V::ForwardVector,int Count=7){
    const auto Side=V(-Axis.Y,Axis.X,0.);
    double Yaw=Rand.FRand()*2.*UE_DOUBLE_PI;
    const double Skew=Rand.FRandRange(-.46f,.46f);
    int First=D.V.Num();
    for(int Layer=0;Layer<4;Layer++){
        const double Scale=Layer==0?.89:Layer==1?1.:Layer==2?.77:.17;
        const double Z=Layer==0?-.66:Layer==1?.03:Layer==2?.71:1.;
        for(int J=0;J<Count;J++){
            const double Theta=Yaw+J*(2.*UE_DOUBLE_PI/Count);
            const double Size=Scale*Rand.FRandRange(.8f,1.19f),U=FMath::Cos(Theta)*Size,W=FMath::Sin(Theta)*Size;
            V At=Center+Axis*(Radii.X*(U+Skew*Z))+Side*(W*Radii.Y)+V(0,0,Radii.Z*(Z+Rand.FRandRange(-.095f,.092f)));
            const auto N=(Axis*(U/Radii.X)+Side*(W/Radii.Y)+V(0,0,(Z+.17)/Radii.Z)).GetSafeNormal();
            C Dye=Albedo*float((.66+.31*Z)*Rand.FRandRange(.88f,1.17f));Dye.A=.43f;
            D.Vertex(At,N,{(At.X+At.Y)*.007,At.Z*.01},Dye,Side);
            if(Layer){
                const int K=First+Layer*Count+J,L=First+Layer*Count+(J+1)%Count;
                D.I.Append({K-Count,K,L-Count,L-Count,K,L});
            }
        }
    }
    First+=3*Count;
    for(int K=2;K<Count;K++)D.I.Append({First,First+K,First+K-1});
}

// Water ribbons bend over an upstream lip, narrow under gravity and finally
// break into the plunge pool. This changes neither river collision nor depth.
static void Cascade(FNRMeshData& D,V Top,V Toe,V Order,double Width,FRandomStream& Rand){
    const auto Side=V(-Order.Y,Order.X,0.);
    const int Strips=FMath::Clamp(FMath::RoundToInt(Width/35.),5,46);
    const double Drop=Top.Z-Toe.Z;
    for(int I=0;I<Strips;I++){
        double Offset=(double(I)+.5)/Strips-.5;
        const double Half=Width/Strips*(I%4?.63:.46);
        const double Phase=Rand.FRand()*4.,Scale=Rand.FRandRange(.87f,1.05f);
        auto Start=Top+Side*(Offset*Width)+Order*Rand.FRandRange(-24.f,24.f);
        auto End=Toe+Side*(Offset*Width*Scale);
        const int K=D.V.Num();
        for(int H=0;H<=13;H++){
            const double U=H/13.;
            V At=FMath::Lerp(Start,End,U);At.Z=Top.Z-Drop*U*U;
            At+=Order*(FMath::Sin(U*UE_DOUBLE_PI)*FMath::Min(96.,.079*Drop));
            const auto N=(Order*U*2.9+V::UpVector*(1.-U)).GetSafeNormal();
            const double Spread=Half*(1.23-.45*U+.38*FMath::Pow(U,5.));
            const C Tint(.134f,.321f,.375f,.74f);
            D.Vertex(At-Side*Spread,N,{Phase,U*Drop*.01},Tint,Side);
            D.Vertex(At+Side*Spread,N,{Phase+Spread*.015,U*Drop*.01},Tint,Side);
            if(H){const int B=K+2*H;D.I.Append({B-2,B,B-1,B-1,B,B+1});}
        }
    }
    for(int I=0;I<Strips*3;I++){
        const auto At=Toe+Side*(Width*Rand.FRandRange(-.63f,.63f))+Order*Rand.FRandRange(-24.f,117.f)+V(0.,0.,Rand.FRandRange(1.f,8.f));
        const int K=D.V.Num();
        for(int H=0;H<9;H++){
            const double T0=H*UE_DOUBLE_PI*.25;
            const double R=Rand.FRandRange(14.f,49.f);
            V P=H?At+(Order*FMath::Cos(T0)+Side*FMath::Sin(T0))*R:At+V(0,0,5.);
            D.Vertex(P,V::UpVector,{P.X*.01,P.Y*.01},C(.31f,.43f,.457f,.93f),Order);
            if(H>1)D.I.Append({K,K+H,K+H-1});
        }
        D.I.Append({K,K+1,K+8});
    }
}
}
void ANRGameMode::TickNature(){
    if(!HasTerrain()||bEarthPreview||bTunnelLocalGeo||TileWidth<1||CenterX<0||RegionSize<1.)return;
    using State=FNaturalSurfaceState;
    using V=FVector;using C=FLinearColor;
    if(!Nature)Nature=MakeShared<State>();
    auto& Cache=*Nature;
    if(Cache.Bake.IsValid()&&Cache.Bake.IsReady()){
        auto Done=Cache.Bake.Get();Cache.Bake=TFuture<NRBiome::FResult>();
        auto* R=Cache.Regions.Find(Cache.Baking);
        auto* Ground=CityGroundMaterials.Find(Cache.Baking);
        if(R&&Done.Version==R->Version&&TerrainTiles.Contains(Cache.Baking)){
            R->Grid=MoveTemp(Done.Codes);R->Done=Done.Version;
            if(Ground&&IsValid(Ground->Get())){
                if(auto* Mask=UploadPhotoPixels(Done.Pixels,State::Side,State::Side)){
                    Mask->AddressX=Mask->AddressY=TA_Clamp;Mask->Filter=TF_Bilinear;Mask->UpdateResource();
                    (*Ground)->SetTextureParameterValue(TEXT("NRLandMask"),Mask);
                    (*Ground)->SetScalarParameterValue(TEXT("NRLandCover"),1.f);
                }
            }
            Cache.Next=0.;
        }
        Cache.Baking=INDEX_NONE;
    }
    if(!Cache.Bake.IsValid())for(auto& Entry:Cache.Regions){
        auto& R=Entry.Value;
        if(R.Done==R.Version||!TerrainTiles.Contains(Entry.Key))continue;
        Cache.Baking=Entry.Key;
        Cache.Bake=Async(EAsyncExecution::ThreadPool,[A=R.Map,B=R.Observation,Token=R.Version](){
            return NRBiome::Bake(A,B,Token);
        });
        break;
    }
    const double Now=FPlatformTime::Seconds();
    if(Now<Cache.Next)return;
    auto* PC=GetWorld()->GetFirstPlayerController();
    APawn* Pawn=PC?static_cast<APawn*>(PC->GetPawn()):nullptr;if(!Pawn)return;
    const V Focus=Pawn->GetActorLocation();const double Pitch=State::Pitch;
    Cache.Next=Now+.038;
    const double Span=RegionSize*100./TileWidth,Limit=RegionSize*50.-150.;
    if(Span<=0.||Limit<=0.)return;
    const auto KeyOf=[&](V At){return FIntPoint(FMath::FloorToInt(At.X/Pitch),FMath::FloorToInt(At.Y/Pitch));};
    const FIntPoint HomeCell=KeyOf(Focus);
    auto CellCenter=[&](FIntPoint Key){return V((Key.X+.5)*Pitch,(Key.Y+.5)*Pitch,0.);};
    const bool Aloft=Focus.Z-GroundHeight(Focus.X,Focus.Y,true)>15800.;
    const double Radius=Aloft?0.:Pawn->GetVelocity().Size2D()>2400.?5120.:7560.;
#include "NRWoodland.inl"
    TArray<FIntPoint,TInlineAllocator<136>> Candidates;
    const auto Eligible=[&](FIntPoint K){
        const auto At=CellCenter(K);
        return FMath::Max(FMath::Abs(At.X),FMath::Abs(At.Y))<Limit&&V::DistSquared2D(At,Focus)<Radius*Radius;
    };
    for(int X=-5;X<=5;X++)for(int Y=-5;Y<=5;Y++){
        const auto K=HomeCell+FIntPoint(X,Y);if(Eligible(K))Candidates.Add(K);
    }
    // Keep actual mapped waterfalls and long cliff faces visible well beyond
    // the radius for grass, with a hard ceiling on procedural draw sections.
    for(const auto& Region:Cache.Regions)for(const auto& StreamEdge:Region.Value.Edges){
        if(Candidates.Num()>=132)break;
        const double Reach=StreamEdge.Fall?76000.:29000.;
        if(V::DistSquared2D(StreamEdge.Point,Focus)<Reach*Reach)Candidates.AddUnique(KeyOf(StreamEdge.Point));
    }
    for(auto It=Cache.Patches.CreateIterator();It;++It){
        if(!Candidates.Contains(It.Key())){
            if(auto* M=It.Value().Component.Get())M->GetOwner()->Destroy();
            It.RemoveCurrent();
        }
    }
    if(Candidates.IsEmpty()){Cache.Next=Now+(MoreForest?.043:.22);return;}
    Candidates.Sort([&](FIntPoint A,FIntPoint B){return V::DistSquared2D(CellCenter(A),Focus)<V::DistSquared2D(CellCenter(B),Focus);});
    const double Start=FPlatformTime::Seconds();
    int Score=0;
    for(const auto Key:Candidates){
        const auto Core=CellCenter(Key);
        if(FMath::Max(FMath::Abs(Core.X),FMath::Abs(Core.Y))>Limit)continue;
        const auto Range=V::Dist2D(Core,Focus);
        const int LOD=Range<2480.?1:Range<4860.?2:Range<Radius?3:4;
        const int Col=FMath::FloorToInt((Core.Y+RegionSize*50.)/Span),Row=FMath::FloorToInt((RegionSize*50.-Core.X)/Span);
        const int Section=Row*TileWidth+Col;
        if(!TerrainTiles.Contains(Section))continue;
        const uint32 Stamp=AreaStamp(Key,Pitch);
        auto& Patch=Cache.Patches.FindOrAdd(Key);
        if(Patch.Stamp==Stamp&&Patch.LOD==LOD)continue;
        Patch.LOD=LOD;Patch.Stamp=Stamp;
        if(auto* Old=Patch.Component.Get())Old->GetOwner()->Destroy();
        Patch.Component.Reset();Patch.Bed.Reset();
        const int32 Seed=int32(HashCombineFast(GetTypeHash(Key),HashCombineFast(uint32(CenterX),uint32(CenterY))));
        FRandomStream Rand(Seed);
        FNRMeshData SurfaceDetail;FNRPlanting CoverPlants;
        const auto Elevate=[&](V At){return GroundHeight(At.X,At.Y,true);};
        auto Gradient=[&](V At,double H){
            return V(Elevate(At+V(H,0,0))-Elevate(At-V(H,0,0)),
                     Elevate(At+V(0,H,0))-Elevate(At-V(0,H,0)),0.)/(2.*H);
        };
        for(const auto& Region:Cache.Regions)for(const auto& Feature:Region.Value.Edges){
            V At=Feature.Point;
            if(KeyOf(At)!=Key)continue;
            V Slope=Gradient(At,585.);
            V Down=Feature.Bearing>360.?V::ZeroVector:FRotator(0,Feature.Bearing,0).Vector();
            if(!Feature.Fall&&!Down.IsNearlyZero())Down=V(-Down.Y,Down.X,0.);
            if(Slope.Size2D()>.028)Down=-Slope.GetSafeNormal2D();
            if(Down.IsNearlyZero())Down=V::ForwardVector;
            const V Along(-Down.Y,Down.X,0.);
            const double SpanAt=Feature.Drop>0?FMath::Clamp(Feature.Drop*.42,165.,1290.):518.;
            V Peak=At-Down*SpanAt,Base=At+Down*SpanAt;
            Peak.Z=Elevate(Peak);Base.Z=Elevate(Base);
            double Level=0.;bool Wide=false;
            if(Feature.Fall&&SwimSurface(Base,Level,Wide))Base.Z=FMath::Max(Base.Z,Level);
            const double Displaced=FMath::Clamp(Feature.Drop>0.?Feature.Drop:Peak.Z-Base.Z,Feature.Fall?164.:95.,4500.);
            if(Peak.Z-Base.Z<Displaced*.87){Peak.Z=Base.Z+Displaced;Peak+=Down*(SpanAt*.64);}
            double Width=Feature.Width>0.?Feature.Width:Feature.Fall?FMath::Clamp(Displaced*.43,156.,1350.):1140.;
            Width=FMath::Clamp(Width,70.,4100.);
            const int Columns=FMath::Clamp(FMath::CeilToInt(Width/178.),3,20);
            for(int I=0;I<=Columns;I++){
                V AtRock=Peak+Along*(Width*(double(I)/Columns-.5))+V(0,0,-Displaced*.51);
                const double Top=Rand.FRandRange(.48f,.60f);
                if(Feature.Fall)AtRock-=Down*107.;
                NRUnderstory::Boulder(SurfaceDetail,AtRock,V(133.,Width/Columns*.77,Displaced*Top),Rand,
                    C(.17f,.158f,.143f),Down,8);
            }
            if(Feature.Fall){
                Peak.Z+=18.;Base.Z+=4.;
                NRUnderstory::Cascade(SurfaceDetail,Peak,Base,Down,Width,Rand);
            }
        }
        if(LOD<4){
            const int32 Samples=LOD==1?165:LOD==2?74:31;
            FCollisionQueryParams Probe(SCENE_QUERY_STAT(NRGroundCover),true,Pawn);
            for(int I=0;I<Samples;I++){
                V P=Core+V(Rand.FRandRange(-.5f,.5f)*Pitch,Rand.FRandRange(-.5f,.5f)*Pitch,0.);
                if(FMath::Max(FMath::Abs(P.X),FMath::Abs(P.Y))>=Limit)continue;
                int Type=HabitatAt(P);
                if(Type==NRBiome::Dune)Type=NRBiome::Sand;
                if(Type>=NRBiome::Snow||Type==NRBiome::Soil||(!Type&&I>8))continue;
                const auto Slope=Gradient(P,143.);
                if(!Type&&Slope.SizeSquared2D()>.76*.76)Type=NRBiome::Rock;
                if(!Type)continue;
                P.Z=Elevate(P);
                if(!Plantable(P,Type==NRBiome::Brush?63.:29.))continue;
                // GroundHeight already includes the cut/fill design.
                if(LOD<3){
                    FHitResult Contact;
                    if(GetWorld()->LineTraceSingleByChannel(Contact,P+V(0,0,274),P-V(0,0,312),ECC_Visibility,Probe)){
                        if(!Contact.GetComponent()||!Contact.GetComponent()->ComponentHasTag(TEXT("NRDriveTerrain")))continue;
                        P.Z=Contact.ImpactPoint.Z;
                    }
                }
                if(Type<=NRBiome::Wood){
                    if(Slope.SizeSquared2D()>1.05)continue;
                    const uint32 Sample=HashCombineFast(uint32(Seed),uint32(I));
                    const double Angle=double(Sample%360u);
                    const bool Shrub=Type==NRBiome::Brush&&Sample%3u==0u;
                    const bool Shade=Type==NRBiome::Wood;
                    const double H=Rand.FRandRange(.74f,1.26f)*(Shrub?87.:Shade?36.:Type==NRBiome::Brush?57.:23.);
                    const double W=Rand.FRandRange(.77f,1.32f)*(Shrub?136.:Shade?74.:Type==NRBiome::Brush?81.:86.);
                    using S=ENRPlant;
                    S Kind=S::Zoysia;
                    if(Shrub)Kind=Sample%5u==0u?S::Campsis:Sample%2u?S::Abelia:S::Cistus;
                    else if(Shade)Kind=Sample%4u==0u?S::Cyperus:S::Ophiopogon;
                    else if(Sample%23u==0u)Kind=S::Allium;
                    else if(Type==NRBiome::Brush)Kind=Sample%2u?S::Setaria:S::Digitaria;
                    else if(HabitatAt(P+V(400.,0,0))==NRBiome::Sand)Kind=S::Ammophila;
                    else if(HabitatAt(P-V(400.,0,0))==NRBiome::Dune)Kind=S::Agave;
                    else Kind=Sample%7u<3u?S::Lolium:Sample%7u==5u?S::Cynodon:S::Zoysia;
                    const double Sink=FMath::Min(9.,1.3+W*.14*Slope.Size2D());
                    CoverPlants.Add(Kind,P-V(0,0,Sink),W,W*Rand.FRandRange(.78f,1.14f),H,Angle,Sample);
                    if(LOD==1&&!Shrub&&Sample%3u!=0u){
                        const V D=FRotator(0.,Angle+40.,0.).Vector()*29.;
                        CoverPlants.Add(Shade?S::Ophiopogon:S::Cynodon,P+D+V(0,0,V::DotProduct(D,Slope)-Sink),
                            W*.78,W*.92,H*.71,Angle+113.,Sample+123u);
                    }
                }else{
                    const int Stones=Type==6?(LOD==1?7:2):1;
                    if(Type==5&&Rand.FRand()>.16f)continue;
                    for(int J=0;J<Stones;J++){
                        const double R=Rand.FRandRange(.45f,1.3f)*(Type==5?6.:Type==6?9.:Type==7?24.:55.);
                        V At=P+V(Rand.FRandRange(-38.f,38.f),Rand.FRandRange(-38.f,38.f),-R*.15);
                        At.Z+=V::DotProduct(Slope,At-P);
                        auto Stone=Type==5?C(.52f,.42f,.28f):Type==6?C(.231f,.209f,.193f):C(.18f,.168f,.149f);
                        NRUnderstory::Boulder(SurfaceDetail,At,V(R*1.36,R,R*Rand.FRandRange(.58f,1.19f)),Rand,
                            Stone*Rand.FRandRange(.49f,1.57f),V::ForwardVector,LOD==1?7:5);
                    }
                }
            }
        }
        if(!CoverPlants.Items.IsEmpty()){
            Patch.Bed=MakeShared<FNRPlantLease>();
            Grove.Submit(this,MoveTemp(CoverPlants),Patch.Bed);
        }
        if(!SurfaceDetail.I.IsEmpty()){
            if(!Cache.Kit.IsValid()){
                Cache.Kit=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/NightRelayGenerated/M_NRUnderstory.M_NRUnderstory"),nullptr,LOAD_NoWarn);
                if(!Cache.Kit.IsValid())Cache.Kit=SurfaceMaterial.Get();
            }
            if(auto* Mesh=MakeMesh(GetWorld())){
                Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
                Mesh->SetCanEverAffectNavigation(false);Mesh->SetGenerateOverlapEvents(false);
                Mesh->SetCastShadow(LOD==1&&SurfaceDetail.V.Num()<19500);
                Mesh->SetBoundsScale(1.04f);Mesh->SetMaterial(0,Cache.Kit.Get());
                SurfaceDetail.Section(Mesh,0,false);
                Patch.Component=Mesh;
            }
        }
        if(++Score>=6||FPlatformTime::Seconds()-Start>.00175)break;
    }
    if(!Score&&!MoreForest)Cache.Next=Now+.14;
}
