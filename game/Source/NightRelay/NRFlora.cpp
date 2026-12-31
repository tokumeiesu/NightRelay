#include "NRFlora.h"
#include "NRBreakage.h"
#include "NRGameModeInternal.h"
#include "Async/Async.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Engine/StaticMesh.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Materials/MaterialInterface.h"
#include "Misc/FileHelper.h"
#include "MeshDescription.h"
#include "StaticMeshAttributes.h"

namespace NRFlora {
struct FStoredVertex {
    float P[3];int8 N[4];uint8 RGBA[4];
};
static_assert(sizeof(FStoredVertex)==20);
using FSource=TSharedPtr<FMeshDescription>;
static FSource Load(const FString& Path,bool Grass){
    TArray<uint8> Bytes;
    if(!FFileHelper::LoadFileToArray(Bytes,*Path)||Bytes.Num()<12||Bytes.Num()>12000000||FMemory::Memcmp(Bytes.GetData(),"NRF1",4))return {};
    uint32 V=0,I=0;FMemory::Memcpy(&V,Bytes.GetData()+4,4);FMemory::Memcpy(&I,Bytes.GetData()+8,4);
    if(V<3||V>220000||I<3||I>900000||I%3||12+int64(V)*20+int64(I)*4!=Bytes.Num())return {};
    const auto* P=reinterpret_cast<const FStoredVertex*>(Bytes.GetData()+12);
    const auto* Tri=reinterpret_cast<const uint32*>(P+V);
    auto Desc=MakeShared<FMeshDescription>();
    FStaticMeshAttributes Attribute(*Desc);Attribute.Register();
    auto Points=Attribute.GetVertexPositions();auto Colors=Attribute.GetVertexInstanceColors();
    auto Normals=Attribute.GetVertexInstanceNormals();auto Tangents=Attribute.GetVertexInstanceTangents();
    auto Signs=Attribute.GetVertexInstanceBinormalSigns();auto UV=Attribute.GetVertexInstanceUVs();UV.SetNumChannels(1);
    const auto Group=Desc->CreatePolygonGroup();
    Attribute.GetPolygonGroupMaterialSlotNames()[Group]=TEXT("Plant");
    Desc->ReserveNewVertices(V);Desc->ReserveNewVertexInstances(V);Desc->ReserveNewTriangles(I/3);
    TArray<FVertexInstanceID> Ids;Ids.Reserve(V);
    for(uint32 K=0;K<V;K++){
        const auto& Q=P[K];
        const FVector3f Position(Q.P[0],Q.P[1],Q.P[2]);
        if(Position.ContainsNaN()||Position.GetAbsMax()>1000.f)return {};
        const auto Vertex=Desc->CreateVertex();Points[Vertex]=Position;
        const auto Id=Desc->CreateVertexInstance(Vertex);Ids.Add(Id);
        auto N=FVector3f(Q.N[0],Q.N[1],Q.N[2]).GetSafeNormal();
        if(N.IsNearlyZero())N=FVector3f(0,0,1);
        Normals[Id]=N;
        Tangents[Id]=FVector3f::CrossProduct(N,FMath::Abs(N.Z)<.95f?FVector3f(0,0,1):FVector3f(0,1,0)).GetSafeNormal();
        Signs[Id]=1.f;
        const auto* Col=Q.RGBA;
        const auto C=FLinearColor::FromSRGBColor(FColor(Col[0],Col[1],Col[2]));
        const bool Bark=Col[3]==51;
        Colors[Id]=FVector4f(C.R,C.G,C.B,Bark?.20f:Grass?.08f:.135f);
        UV.Set(Id,0,FVector2f((Position.X+Position.Y)*.044f+.5f,FMath::Clamp(Position.Z*.01f,0.f,1.f)));
    }
    for(uint32 J=0;J<I;J+=3){
        const uint32 A=Tri[J],B=Tri[J+1],C=Tri[J+2];
        if(A>=V||B>=V||C>=V)return {};
        if(A==B||B==C||A==C)continue;
        const FVertexInstanceID Corners[]={Ids[A],Ids[B],Ids[C]};
        Desc->CreateTriangle(Group,MakeArrayView(Corners));
    }
    return Desc;
}
static bool IsTree(ENRPlant P){return P==ENRPlant::Acer||P==ENRPlant::Alnus;}
static bool IsShrub(ENRPlant P){return P==ENRPlant::Abelia||P==ENRPlant::Cistus||P==ENRPlant::Agave||P==ENRPlant::Campsis;}
struct FEntry {
    FNRSeed Seed;
    FPrimitiveInstanceId Id;
    int32 Batch=-1,Impact=INDEX_NONE;
};
struct FPlot {
    TWeakObjectPtr<AActor> Owner;
    TWeakPtr<FNRPlantLease> Token;
    bool Scoped=false;
    TArray<FEntry> Members;
};
struct FResource {
    TFuture<FSource> Task;
    TWeakObjectPtr<UInstancedStaticMeshComponent> Group;
    bool Missing=false;
};
}
struct FNRFloraScene::FImpl {
    TArray<NRFlora::FPlot> Plots;
    TMap<int32,NRFlora::FResource> Meshes;
    TWeakObjectPtr<AActor> Hub;
    TWeakObjectPtr<UMaterialInterface> Kit;
    int32 Plot=0,Item=0,Active=0;
    double Wake=0.;
    void Request(int32 Code,ENRPlant Species){
        if(Active>=2||Meshes.Contains(Code))return;
        const FString File=FPaths::Combine(NRGameModeInternal::WorldDir(),TEXT("living-479/flora"),
            FString::Printf(TEXT("%02d-%d-%d.nrf"),Code/6,(Code/3)%2,Code%3));
        const bool Grass=!NRFlora::IsTree(Species)&&!NRFlora::IsShrub(Species);
        auto& R=Meshes.Add(Code);
        R.Task=Async(EAsyncExecution::ThreadPool,[File,Grass](){return NRFlora::Load(File,Grass);});++Active;
    }
    void Publish(){
        if(!Hub.IsValid()||!Kit.IsValid())return;
        for(auto& Pair:Meshes){
            auto& R=Pair.Value;
            if(!R.Task.IsValid()||!R.Task.IsReady())continue;
            auto Desc=R.Task.Get();R.Task=TFuture<NRFlora::FSource>();--Active;
            if(!Desc){R.Missing=true;continue;}
            const auto Species=ENRPlant(Pair.Key/6);
            auto* M=NewObject<UStaticMesh>(Hub.Get(),NAME_None,RF_Transient);
            FStaticMaterial PlantMat(Kit.Get(),TEXT("Plant"));
            PlantMat.UVChannelData=FMeshUVChannelInfo(100.f);
            M->GetStaticMaterials().Add(PlantMat);
            UStaticMesh::FBuildMeshDescriptionsParams Options;
            Options.bFastBuild=true;Options.bBuildSimpleCollision=false;Options.bAllowCpuAccess=false;
            Options.bCommitMeshDescription=false;Options.bMarkPackageDirty=false;
            TArray<const FMeshDescription*> Src;Src.Add(Desc.Get());
            if(!M->BuildFromMeshDescriptions(Src,Options)){R.Missing=true;continue;}
            auto* C=NewObject<UInstancedStaticMeshComponent>(Hub.Get(),NAME_None,RF_Transient);
            Hub->AddInstanceComponent(C);C->SetupAttachment(Hub->GetRootComponent());
            C->SetMobility(EComponentMobility::Movable);C->SetStaticMesh(M);C->SetMaterial(0,Kit.Get());
            C->SetCanEverAffectNavigation(false);C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            C->SetGenerateOverlapEvents(false);C->SetCastShadow(Pair.Key%3<2&&(NRFlora::IsTree(Species)||NRFlora::IsShrub(Species)));
            const int32 End=NRFlora::IsTree(Species)?79000:NRFlora::IsShrub(Species)?24600:9300;
            C->SetCullDistances(End*9/10,End);C->SetBoundsScale(1.1f);C->RegisterComponent();
            R.Group=C;
            break; // at most one static mesh publication per frame
        }
    }
};

FNRFloraScene::~FNRFloraScene(){Clear();}
void FNRFloraScene::Clear(){
    if(State&&IsInGameThread())if(auto* Hub=State->Hub.Get())Hub->Destroy();
    State.Reset();
}
void FNRFloraScene::Submit(AActor* Owner,FNRPlanting&& Batch,const TSharedPtr<FNRPlantLease>& Token){
    if(!IsValid(Owner)||Batch.Items.IsEmpty())return;
    if(!State)State=MakeShared<FImpl>();
    auto& Plot=State->Plots.AddDefaulted_GetRef();Plot.Owner=Owner;Plot.Scoped=Token.IsValid();Plot.Token=Token;
    Plot.Members.Reserve(Batch.Items.Num());
    for(const auto& Seed:Batch.Items){auto& Item=Plot.Members.AddDefaulted_GetRef();Item.Seed=Seed;}
    Batch.Items.Reset();State->Wake=0.;
}
void FNRFloraScene::Pump(UWorld* World,FVector Viewer){
    if(!World||!State||State->Plots.IsEmpty())return;
    using namespace NRFlora;
    auto& S=*State;
    if(!S.Hub.IsValid()){
        auto* Hub=World->SpawnActor<AActor>();if(!Hub)return;
        auto* Pivot=NewObject<USceneComponent>(Hub);
        Hub->SetRootComponent(Pivot);Hub->AddInstanceComponent(Pivot);Pivot->RegisterComponent();
        S.Hub=Hub;
        S.Kit=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/NightRelayGenerated/M_NRUnderstory.M_NRUnderstory"));
    }
    if(S.Active)S.Publish();
    const double Now=FPlatformTime::Seconds();
    if(Now<S.Wake)return;
    const FVector3f At(Viewer);
    const double Deadline=Now+.00112;
    int32 Touched=0,Edits=0;
    auto Retire=[&](FEntry& Entry){
        if(auto* Pair=S.Meshes.Find(Entry.Batch)){
            if(auto* Group=Pair->Group.Get();Group&&Group->IsValidId(Entry.Id)){
                NRImpact::RetirePlant(Group,Entry.Id,Entry.Impact);
                Group->RemoveInstanceById(Entry.Id);
            }
        }
        Entry.Id=FPrimitiveInstanceId{};Entry.Batch=-1;Entry.Impact=INDEX_NONE;
    };
    while(S.Plot<S.Plots.Num()){
        auto& Plot=S.Plots[S.Plot];
        const bool Dead=!Plot.Owner.IsValid()||(Plot.Scoped&&!Plot.Token.IsValid());
        if(Dead){
            // Whole-cell eviction, including old street layers. Preserve stable
            // instance IDs belonging to every other cell even on swap-removal.
            TMap<int32,TArray<FPrimitiveInstanceId>> Gone;
            for(const auto& Entry:Plot.Members)if(Entry.Id.IsValid()){
                Gone.FindOrAdd(Entry.Batch).Add(Entry.Id);
                if(Entry.Impact>=0)if(auto* R=S.Meshes.Find(Entry.Batch))
                    NRImpact::RetirePlant(R->Group.Get(),Entry.Id,Entry.Impact);
            }
            for(auto& Row:Gone)if(auto* R=S.Meshes.Find(Row.Key))if(auto* C=R->Group.Get())C->RemoveInstancesById(Row.Value,false);
            S.Plots.RemoveAtSwap(S.Plot,1,EAllowShrinking::No);S.Item=0;
            if(FPlatformTime::Seconds()>Deadline)return;
            continue;
        }
        while(S.Item<Plot.Members.Num()){
            if((++Touched%64==0&&FPlatformTime::Seconds()>Deadline)||Edits>=112||Touched>8000)return;
            auto& Entry=Plot.Members[S.Item++];const auto& Seed=Entry.Seed;
            const bool Tree=IsTree(Seed.Species),Shrub=IsShrub(Seed.Species);
            const float Distance=FVector3f::DistSquared2D(At,Seed.Base);
            const float Max=Tree?79000.f:Shrub?24600.f:9300.f;
            if(Distance>Max*Max||((Tree||Shrub)&&NRImpact::Missing(World,FVector(Seed.Base),NRImpact::EPart::Plant))){
                if(Entry.Id.IsValid()){Retire(Entry);Edits++;}
                continue;
            }
            const float High=(Tree?6400.f:Shrub?2550.f:1200.f)*(Entry.Batch>=0&&Entry.Batch%3==0?1.12f:1.f);
            const float Mid=(Tree?18500.f:Shrub?8400.f:3700.f)*(Entry.Batch>=0&&Entry.Batch%3==1?1.12f:1.f);
            const int32 Lod=Distance<High*High?0:Distance<Mid*Mid?1:2;
            const int32 Desired=int32(Seed.Species)*6+Seed.Variant*3+Lod;
            if(Desired==Entry.Batch)continue;
            S.Request(Desired,Seed.Species);
            const auto* Resource=S.Meshes.Find(Desired);
            if(!Resource||!Resource->Group.IsValid())continue;
            if(Entry.Id.IsValid())Retire(Entry);
            const FTransform Transform(FRotator(0.,Seed.Yaw,0.),FVector(Seed.Base),FVector(Seed.Size)*.01);
            Entry.Id=Resource->Group->AddInstanceById(Transform,true);
            if((Tree||Shrub)&&Lod<2)Entry.Impact=NRImpact::Plant(Resource->Group.Get(),Entry.Id,FVector(Seed.Base),FVector(Seed.Size),Tree);
            Entry.Batch=Desired;++Edits;
        }
        S.Item=0;++S.Plot;
    }
    S.Plot=0;S.Wake=Now+(S.Active?.032:.18);
}
