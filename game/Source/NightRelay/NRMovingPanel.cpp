#include "NRMovingPanel.h"
#include "NRGameMode.h"
#include "NRHardware.h"
#include "Engine/World.h"
#include "Engine/StaticMesh.h"
#include "Components/SkeletalMeshComponent.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "Rendering/SkeletalMeshLODRenderData.h"
#include "Rendering/SkinWeightVertexBuffer.h"
#include "StaticMeshResources.h"
#include "ProceduralMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/BoxComponent.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInterface.h"

namespace NRPanel {
namespace Clip {
#include "NRSectionCut.inl"
}
UBoxComponent* Block(USceneComponent* Parent,FVector Center,FVector Extent,bool Physics){
    if(!Parent)return nullptr;
    AActor* A=Parent->GetOwner();
    auto* B=NewObject<UBoxComponent>(A);
    A->AddInstanceComponent(B);B->SetMobility(EComponentMobility::Movable);
    B->SetupAttachment(Parent);B->SetRelativeLocation(Center);
    B->InitBoxExtent(Extent);B->SetCanEverAffectNavigation(false);
    B->SetCollisionObjectType(ECC_WorldDynamic);B->SetGenerateOverlapEvents(false);
    B->SetCollisionEnabled(Physics?ECollisionEnabled::QueryAndPhysics:ECollisionEnabled::QueryOnly);
    B->SetCollisionResponseToAllChannels(ECR_Ignore);
    for(auto Channel:{ECC_Pawn,ECC_Visibility,ECC_PhysicsBody,ECC_Vehicle})B->SetCollisionResponseToChannel(Channel,ECR_Block);
    B->ComponentTags.Add(TEXT("NRMovingPanel"));B->RegisterComponent();
    return B;
}
static UProceduralMeshComponent* Part(USceneComponent* Parent){
    auto* A=Parent->GetOwner();
    auto* P=NewObject<UProceduralMeshComponent>(A);
    A->AddInstanceComponent(P);P->SetMobility(EComponentMobility::Movable);P->SetupAttachment(Parent);
    P->SetCollisionEnabled(ECollisionEnabled::NoCollision);P->SetCanEverAffectNavigation(false);
    P->ComponentTags.Add(TEXT("NRSegmentedSkin"));P->RegisterComponent();
    return P;
}
struct FPiece{
    FProcMeshSection Fixed;
    TArray<FProcMeshSection> Moving;
    UMaterialInterface* Finish=nullptr;
    int32 Slot=0;
    bool Split(const FTransform& MeshSpace,const TArray<FOpening>& Ports){
        Moving.SetNum(Ports.Num());
        bool Touched=false;
        for(int32 I=0;I<Ports.Num();I++){
            const FBox& Box=Ports[I].Box;
            if(!Fixed.SectionLocalBox.TransformBy(MeshSpace).Intersect(Box))continue;
            const auto P=Box.GetCenter(),E=Box.GetExtent();
            const Clip::FBay Bay{P,FVector::ForwardVector,FVector::RightVector,E.Y,E.Z};
            const int32 Before=Moving[I].ProcIndexBuffer.Num();
            if(Clip::Carve(Fixed,MeshSpace,Bay,E.X,E.X,E.Z,&Moving[I])&&Moving[I].ProcIndexBuffer.Num()>Before){
                Touched=true;
                // Keep the extracted index count until every port is accounted for.
            }
        }
        return Touched;
    }
    void AddPanels(USceneComponent* Reference,const FTransform& MeshSpace,
        const TArray<FOpening>& Ports,TArray<UProceduralMeshComponent*>& Out){
        for(int32 I=0;I<Ports.Num();++I){
            auto& Panel=Moving[I];auto* Pivot=Ports[I].Pivot;
            if(!Pivot||Panel.ProcIndexBuffer.IsEmpty())continue;
            const FTransform ToLocal=MeshSpace*Reference->GetComponentTransform().GetRelativeTransform(Pivot->GetComponentTransform());
            Panel.SectionLocalBox=FBox(ForceInit);
            for(auto& Q:Panel.ProcVertexBuffer){
                Q.Position=ToLocal.TransformPosition(Q.Position);
                Q.Normal=ToLocal.TransformVectorNoScale(Q.Normal).GetSafeNormal();
                Q.Tangent.TangentX=ToLocal.TransformVectorNoScale(Q.Tangent.TangentX).GetSafeNormal();
                Panel.SectionLocalBox+=Q.Position;
            }
            if(!Out[I])Out[I]=Part(Pivot);
            const int32 Index=Out[I]->GetNumSections();
            Panel.bEnableCollision=false;
            Out[I]->SetProcMeshSection(Index,Panel);
            Out[I]->SetMaterial(Index,Finish);
        }
    }
};
bool Separate(UProceduralMeshComponent* Mesh,USceneComponent* Reference,const TArray<FOpening>& Ports){
    if(!Mesh||!Reference||Ports.IsEmpty())return false;
    bool Cut=false;
    const auto Relative=Mesh->GetComponentTransform().GetRelativeTransform(Reference->GetComponentTransform());
    TArray<UProceduralMeshComponent*> Panels;Panels.SetNumZeroed(Ports.Num());
    for(int32 K=0;K<Mesh->GetNumSections();K++){
        auto* Source=Mesh->GetProcMeshSection(K);if(!Source)continue;
        FPiece Piece;Piece.Fixed=*Source;Piece.Finish=Mesh->GetMaterial(K);
        if(!Piece.Split(Relative,Ports))continue;
        Piece.AddPanels(Reference,Relative,Ports,Panels);
        Mesh->SetProcMeshSection(K,Piece.Fixed);Cut=true;
    }
    return Cut;
}
// A static source asset remains shared and unchanged. Resolve only sections
// of the instance that overlap the aperture, preserving material indices,
// hard edges, vertex paint, normal-map handedness and all four UV sets.
static bool ReadSection(const FStaticMeshLODResources& L,const FStaticMeshSection& Src,FProcMeshSection& Dest){
    const auto& B=L.VertexBuffers;
    const auto& Pos=B.PositionVertexBuffer;const auto& Attr=B.StaticMeshVertexBuffer;
    const auto& Colour=B.ColorVertexBuffer;
    const auto Index=L.IndexBuffer.GetArrayView();
    if(Src.NumTriangles==0)return true;
    if(uint64(Src.FirstIndex)+uint64(Src.NumTriangles)*3>uint64(Index.Num())||Src.MaxVertexIndex<Src.MinVertexIndex||
       Src.MaxVertexIndex>=Pos.GetNumVertices()||Src.MaxVertexIndex>=Attr.GetNumVertices())return false;
    const int32 Channels=int32(Attr.GetNumTexCoords());
    Dest.ProcVertexBuffer.Reserve(Src.MaxVertexIndex-Src.MinVertexIndex+1);
    for(uint32 J=Src.MinVertexIndex;J<=Src.MaxVertexIndex;++J){
        auto& V=Dest.ProcVertexBuffer.AddDefaulted_GetRef();
        V.Position=FVector(Pos.VertexPosition(J));const auto Z=Attr.VertexTangentZ(J);V.Normal=FVector(Z.X,Z.Y,Z.Z);
        const auto X=FVector(Attr.VertexTangentX(J));
        V.Tangent=FProcMeshTangent(X,(FVector::CrossProduct(V.Normal,X)|FVector(Attr.VertexTangentY(J)))<0.);
        V.Color=J<Colour.GetNumVertices()?Colour.VertexColor(J):FColor::White;
        if(Channels>0)V.UV0=FVector2D(Attr.GetVertexUV(J,0));
        if(Channels>1)V.UV1=FVector2D(Attr.GetVertexUV(J,1));
        if(Channels>2)V.UV2=FVector2D(Attr.GetVertexUV(J,2));
        if(Channels>3)V.UV3=FVector2D(Attr.GetVertexUV(J,3));
        Dest.SectionLocalBox+=V.Position;
    }
    Dest.ProcIndexBuffer.Reserve(Src.NumTriangles*3);
    for(uint32 J=0;J<Src.NumTriangles*3;++J){
        const uint32 K=Index[Src.FirstIndex+J];
        if(K<Src.MinVertexIndex||K>Src.MaxVertexIndex)return false;
        Dest.ProcIndexBuffer.Add(K-Src.MinVertexIndex);
    }
    return true;
}
// A train can have many identical coaches. Reuse their cut buffers, with
// weak asset keys and a hard memory limit. Materials, visibility and moving
// hardware remain per actor. Never retain a component or its world here.
namespace {
struct FCoachShape{
    TWeakObjectPtr<UStaticMesh> Asset;
    FTransform Space;
    TArray<FBox> Volumes;
    TArray<FPiece> Parts;
    TBitArray<> Hit;
    int64 Bytes=0;
    uint64 Used=0;
};
struct FShapePool {
    static constexpr int64 Capacity=72ll*1024*1024;
    TArray<TSharedPtr<FCoachShape>> Pool;
    uint64 Stamp=0;
    TSharedPtr<FCoachShape> Find(UStaticMesh* Asset,const FTransform& Space,const TArray<FOpening>& Ports){
        for(auto& Item:Pool){
            if(Item->Asset.Get()!=Asset||!Item->Space.Equals(Space,.00001)||Item->Volumes.Num()!=Ports.Num())continue;
            bool Same=true;
            for(int32 K=0;K<Ports.Num();++K)if(!Item->Volumes[K].Min.Equals(Ports[K].Box.Min,.001)||
                !Item->Volumes[K].Max.Equals(Ports[K].Box.Max,.001)){Same=false;break;}
            if(Same){Item->Used=++Stamp;return Item;}
        }
        return {};
    }
    TSharedPtr<FCoachShape> Store(UStaticMesh* Asset,const FTransform& Space,const TArray<FOpening>& Ports,TArray<FPiece>&& Parts){
        auto Item=MakeShared<FCoachShape>();
        Item->Asset=Asset;Item->Space=Space;Item->Used=++Stamp;Item->Hit.Init(false,Ports.Num());
        for(const auto& V:Ports)Item->Volumes.Add(V.Box);
        Item->Parts=MoveTemp(Parts);
        Item->Bytes=sizeof(FCoachShape)+Item->Parts.GetAllocatedSize();
        for(auto& Piece:Item->Parts){
            for(int32 I=0;I<Piece.Moving.Num();++I)if(!Piece.Moving[I].ProcIndexBuffer.IsEmpty())Item->Hit[I]=true;
            Piece.Moving.Empty();Piece.Finish=nullptr;
            Piece.Fixed.bEnableCollision=false;
            Item->Bytes+=Piece.Fixed.ProcVertexBuffer.GetAllocatedSize()+Piece.Fixed.ProcIndexBuffer.GetAllocatedSize();
        }
        if(Item->Bytes<=Capacity){
            int64 Total=Item->Bytes;
            for(int32 I=Pool.Num()-1;I>=0;--I){
                if(!Pool[I]->Asset.IsValid())Pool.RemoveAtSwap(I);
                else Total+=Pool[I]->Bytes;
            }
            while((Total>Capacity||Pool.Num()>=96)&&!Pool.IsEmpty()){
                int32 Oldest=0;
                for(int32 I=1;I<Pool.Num();++I)if(Pool[I]->Used<Pool[Oldest]->Used)Oldest=I;
                Total-=Pool[Oldest]->Bytes;Pool.RemoveAtSwap(Oldest);
            }
            Pool.Add(Item);
        }
        return Item;
    }
};
}
bool Separate(const TArray<UStaticMeshComponent*>& Bodies,USceneComponent* Reference,const TArray<FOpening>& Ports){
    if(!Reference||Ports.IsEmpty())return false;
    struct FConversion {
        UStaticMeshComponent* Original=nullptr;
        FTransform Space;
        TArray<FPiece> Sections;
        TSharedPtr<FCoachShape> Shared;
    };
    static FShapePool Templates;
    const bool Reuse=IsInGameThread()&&!Ports.ContainsByPredicate([](const FOpening& P){return P.Pivot!=nullptr;});
    TArray<FConversion> Changes;TBitArray<> Hit(false,Ports.Num());
    for(auto* Source:Bodies){
        if(!Source||!Source->GetStaticMesh())continue;
        UStaticMesh* Asset=Source->GetStaticMesh();
        FConversion Change;Change.Original=Source;
        Change.Space=Source->GetComponentTransform().GetRelativeTransform(Reference->GetComponentTransform());
        const auto Bounds=Asset->GetBoundingBox().TransformBy(Change.Space);
        if(!Ports.ContainsByPredicate([&](const FOpening& P){return P.Box.Intersect(Bounds);}))continue;
        if(Reuse){
            Change.Shared=Templates.Find(Asset,Change.Space,Ports);
            if(Change.Shared){
                for(int32 K=0;K<Ports.Num();++K)if(Change.Shared->Hit[K])Hit[K]=true;
                Changes.Add(MoveTemp(Change));continue;
            }
        }
        const auto* Render=Asset->GetRenderData();
        if(!Render||Render->LODResources.IsEmpty()||(!Asset->bAllowCPUAccess&&!GIsEditor))return false;
        const auto& L=Render->LODResources[0];
        if(!L.IndexBuffer.GetAllowCPUAccess()||!L.VertexBuffers.PositionVertexBuffer.GetVertexData())return false;
        bool Changed=false;
        for(const auto& Sec:L.Sections){
            if(!Sec.NumTriangles)continue;
            auto& Piece=Change.Sections.AddDefaulted_GetRef();
            Piece.Slot=Sec.MaterialIndex;Piece.Finish=Source->GetMaterial(Piece.Slot);
            if(!ReadSection(L,Sec,Piece.Fixed))return false;
            const auto SectionBounds=Piece.Fixed.SectionLocalBox.TransformBy(Change.Space);
            if(!SectionBounds.IsValid)continue;
            if(Piece.Split(Change.Space,Ports)){
                Changed=true;
                for(int32 K=0;K<Ports.Num();++K)if(!Piece.Moving[K].ProcIndexBuffer.IsEmpty())Hit[K]=true;
            }
        }
        if(Changed){
            if(Reuse)Change.Shared=Templates.Store(Asset,Change.Space,Ports,MoveTemp(Change.Sections));
            Changes.Add(MoveTemp(Change));
        }
    }
    if(Changes.IsEmpty()||Hit.Find(false)!=INDEX_NONE)return false;
    TArray<UProceduralMeshComponent*> Panels;Panels.SetNumZeroed(Ports.Num());
    for(auto& Change:Changes){
        auto* Body=Part(Reference);
        Body->SetRelativeTransform(Change.Space);
        if(Change.Shared)for(const auto& Piece:Change.Shared->Parts){
            if(Piece.Fixed.ProcIndexBuffer.IsEmpty())continue;
            const int32 K=Body->GetNumSections();
            Body->SetProcMeshSection(K,Piece.Fixed);Body->SetMaterial(K,Change.Original->GetMaterial(Piece.Slot));
        }
        for(auto& Piece:Change.Sections){
            if(Piece.Moving.Num())Piece.AddPanels(Reference,Change.Space,Ports,Panels);
            if(Piece.Fixed.ProcIndexBuffer.IsEmpty())continue;
            const int32 K=Body->GetNumSections();
            Piece.Fixed.bEnableCollision=false;
            Body->SetProcMeshSection(K,Piece.Fixed);Body->SetMaterial(K,Piece.Finish);
        }
        // Keep the original transform as a hierarchy node. Remove its mesh so
        // SetVisibility(...,true) on a parent can never bring back the wall.
        Change.Original->SetStaticMesh(nullptr);
    }
    return true;
}
}

namespace NRPanel {
USceneComponent* FactoryDoor(AActor* Vehicle){
    if(!Vehicle)return nullptr;
    TInlineComponentArray<USceneComponent*> List;Vehicle->GetComponents(List);
    const auto* GM=Vehicle->GetWorld()->GetAuthGameMode<ANRGameMode>();
    const bool Right=GM&&GM->RightHandCab();
    USceneComponent* Preferred=nullptr;USceneComponent* Opposite=nullptr;
    for(auto* C:List)if(C&&C!=Vehicle->GetRootComponent()&&C->Mobility==EComponentMobility::Movable){
        if(C->ComponentHasTag(TEXT("NRDriverDoor")))return C;
        const FString N=C->GetName();
        if(!C->ComponentHasTag(TEXT("NRSlidingDoor"))&&!N.Contains(TEXT("Door_FL"))&&!N.Contains(TEXT("Door_FR")))continue;
        const auto Offset=Vehicle->GetActorTransform().InverseTransformPosition(C->GetComponentLocation());
        const bool R=FMath::Abs(Offset.Y)>14.?Offset.Y>0.:N.Contains(TEXT("Door_FR"));
        if(R==Right)Preferred=C;else Opposite=C;
    }
    if(Preferred||Opposite)return Preferred?Preferred:Opposite;
    return nullptr;
}
void FVehicleOverlay::Show(bool On){
    auto* Model=Body.Get();auto* Cut=Skin.Get();
    if(!Model||!Cut||On==Active)return;
    if(On){Pawn=Model->GetCollisionResponseToChannel(ECC_Pawn);Visibility=Model->GetCollisionResponseToChannel(ECC_Visibility);}
    Model->SetCollisionResponseToChannel(ECC_Pawn,On?ECR_Ignore:Pawn);
    Model->SetCollisionResponseToChannel(ECC_Visibility,On?ECR_Ignore:Visibility);
    Model->SetVisibility(!On,false);Cut->SetVisibility(On,true);
    for(auto& PartRef:Guards)if(auto* B=PartRef.Get())B->SetCollisionEnabled(On?ECollisionEnabled::QueryOnly:ECollisionEnabled::NoCollision);
    Active=On;
}
TSharedPtr<FVehicleOverlay> Prepare(USkeletalMeshComponent* Body,bool Shuttle){
    if(!Body||!Body->GetOwner())return {};
    auto* Data=Body->GetSkeletalMeshRenderData();
    if(!Data||Data->LODRenderData.IsEmpty())return {};
    const auto& L=Data->LODRenderData[0];
    if(!L.MultiSizeIndexContainer.IsIndexBufferValid()||!L.MultiSizeIndexContainer.GetIndexBuffer()->GetNeedsCPUAccess())return {};
    auto* W=Body->GetSkinWeightBuffer(0);
    const auto& Buffers=L.StaticVertexBuffers;
    const auto& Attr=Buffers.StaticMeshVertexBuffer;
    if(!W||!W->GetNeedsCPUAccess()||!Buffers.PositionVertexBuffer.GetVertexData()||
       !Attr.GetAllowCPUAccess()||!Attr.GetTangentData()||(Attr.GetNumTexCoords()&&!Attr.GetTexCoordData()))return {};
    TArray<uint32> Indices;
    L.MultiSizeIndexContainer.GetIndexBuffer(Indices);
    TArray<FMatrix44f> Matrices;
    Body->GetCurrentRefToLocalMatrices(Matrices,0);
    if(Matrices.IsEmpty()||Indices.IsEmpty())return {};
    TArray<FVector3f> Posed;
    USkinnedMeshComponent::ComputeSkinnedPositions(Body,Posed,Matrices,L,*W);
    if(!Posed.Num()||uint32(Posed.Num())!=Attr.GetNumVertices())return {};
    FBox Bound(ForceInit);
    for(const auto& P:Posed)Bound+=FVector(P);
    const double Length=Bound.GetSize().X,Width=Bound.GetSize().Y;
    if(Length<270.||Width<125.||Width>365.||Bound.GetSize().Z<87.)return {};
    auto Gate=MakeShared<FVehicleOverlay>();Gate->Body=Body;Gate->Sliding=Shuttle;
    Gate->Span=FMath::Max(FMath::Abs(Bound.Max.X),FMath::Abs(Bound.Min.X))+58.;
    Gate->GroundZ=Bound.Min.Z;
    const double At=Bound.GetCenter().X+Length*(Shuttle?.343:.033);
    const double Half=Shuttle?60.:FMath::Clamp(Length*.12,45.,66.);
    const double Left=Bound.Min.Y,Z=Bound.Min.Z;
    const auto* Region=Body->GetWorld()->GetAuthGameMode<ANRGameMode>();
    const bool Right=Region&&Region->RightHandCab();
    const double Outside=Right?Bound.Max.Y:Left,Inward=Right?-1.:1.;
    Gate->Stroke=Half*2.+5.;
    Gate->Outside={At+(Shuttle?1.:-1.)*(Half-17.),Outside-5.*Inward,Z+(Shuttle?115.:89.)};
    Gate->Chair={At-5.,Outside+Width*.277*Inward,Z+(Shuttle?72.:12.)};
    const FBox Door(FVector(At-Half,Right?Outside-Width*.245:Outside-4.,Z+(Shuttle?31.:19.)),
                    FVector(At+Half,Right?Outside+4.:Outside+Width*.245,FMath::Min(Bound.Max.Z-6.,Z+(Shuttle?258.:147.))));
    Gate->Hinge=FVector(Door.Max.X,Outside+3.*Inward,Door.GetCenter().Z);
    auto* Cut=Part(Body);Gate->Skin=Cut;auto* Actor=Body->GetOwner();
    int32 K=0;
    for(const auto& S:L.RenderSections){
        if(!S.IsValid()||uint64(S.BaseIndex)+uint64(S.NumTriangles)*3>uint64(Indices.Num()))continue;
        const uint32 First=S.BaseVertexIndex,End=First+S.GetNumVertices();
        if(End>uint32(Posed.Num())||First>=End)continue;
        FProcMeshSection Fixed;Fixed.bEnableCollision=false;
        Fixed.ProcVertexBuffer.Reserve(End-First);Fixed.ProcIndexBuffer.Reserve(S.NumTriangles*3);
        for(uint32 J=First;J<End;J++){
            auto& V=Fixed.ProcVertexBuffer.AddDefaulted_GetRef();V.Position=FVector(Posed[J]);Fixed.SectionLocalBox+=V.Position;
            const auto N=Attr.VertexTangentZ(J);V.Normal=FVector(N.X,N.Y,N.Z);
            const FVector T(Attr.VertexTangentX(J));
            V.Tangent=FProcMeshTangent(T,(FVector::CrossProduct(V.Normal,T)|FVector(Attr.VertexTangentY(J)))<0.);
            V.Color=FColor::White;
            if(Attr.GetNumTexCoords()>0)V.UV0=FVector2D(Attr.GetVertexUV(J,0));
            if(Attr.GetNumTexCoords()>1)V.UV1=FVector2D(Attr.GetVertexUV(J,1));
            if(Attr.GetNumTexCoords()>2)V.UV2=FVector2D(Attr.GetVertexUV(J,2));
            if(Attr.GetNumTexCoords()>3)V.UV3=FVector2D(Attr.GetVertexUV(J,3));
        }
        for(uint32 J=0;J<S.NumTriangles*3;J++){
            const uint32 Vertex=Indices[S.BaseIndex+J];
            if(Vertex<First||Vertex>=End){Cut->DestroyComponent();return {};}
            Fixed.ProcIndexBuffer.Add(Vertex-First);
        }
        Cut->SetProcMeshSection(K,Fixed);Cut->SetMaterial(K++,Body->GetMaterial(S.MaterialIndex));
    }
    auto* Rail=NewObject<USceneComponent>(Actor);Actor->AddInstanceComponent(Rail);Gate->Leaf=Rail;
    Rail->SetMobility(EComponentMobility::Movable);Rail->SetupAttachment(Cut);Rail->SetRelativeLocation(Gate->Hinge);Rail->RegisterComponent();
    if(!Separate(Cut,Body,{{Door,Rail}})){Rail->DestroyComponent();Cut->DestroyComponent();return {};}
    const auto SkinCenter=FVector(At,Outside+5.*Inward,Door.GetCenter().Z);
    Gate->Guards.Add(Block(Rail,SkinCenter-Gate->Hinge,FVector(Half,7.,Door.GetExtent().Z)));
    NRHardware::FParts Hardware;
    const auto Metal=NRHardware::Alloy(FLinearColor(.38f,.41f,.46f));
    Hardware.Cushion({0.,0.,0.},{15.4,2.6,2.1},.77,Metal);
    for(double X:{-6.,6.})Hardware.Beam({X,0.,0.},{X,Inward*5.6,0.},1.81,1.86,Metal);
    if(auto* Part=Hardware.Attach(Actor,Rail)){
        Gate->Grip=Part;Part->SetRelativeLocation(Gate->Outside-Gate->Hinge);
    }
    NRHardware::FParts Card;
    const auto Inside=Gate->Outside-Gate->Hinge+FVector(28.,18.*Inward,2.);
    Card.Cushion(SkinCenter-Gate->Hinge+FVector(0.,5.*Inward,-Door.GetExtent().Z*.39),
        {Half*1.89,4.,Door.GetExtent().Z*.93},1.2,NRHardware::Hide(FLinearColor(.035f,.047f,.063f)));
    Card.Beam(Inside-FVector(8.,0.,0.),Inside+FVector(8.,0.,0.),2.3,2.16,Metal);
    Card.Attach(Actor,Rail);
    auto Guard=[&](FVector Lo,FVector Hi){
        if(Lo.X<Hi.X&&Lo.Y<Hi.Y&&Lo.Z<Hi.Z)Gate->Guards.Add(Block(Cut,(Lo+Hi)*.5,(Hi-Lo)*.5));
    };
    Guard(Bound.Min,{Door.Min.X,Bound.Max.Y,Bound.Max.Z});
    Guard({Door.Max.X,Bound.Min.Y,Z},Bound.Max);
    if(Right)Guard({Door.Min.X,Left,Z},{Door.Max.X,Left+12.,Bound.Max.Z});
    else Guard({Door.Min.X,Left+Width-12.,Z},{Door.Max.X,Bound.Max.Y,Bound.Max.Z});
    Guard({Door.Min.X,Left,Z},{Door.Max.X,Bound.Max.Y,Door.Min.Z});
    Guard({Door.Min.X,Left,Door.Max.Z},{Door.Max.X,Bound.Max.Y,Bound.Max.Z});
    Gate->Active=true;Gate->Pawn=Body->GetCollisionResponseToChannel(ECC_Pawn);
    Gate->Visibility=Body->GetCollisionResponseToChannel(ECC_Visibility);Gate->Show(false);
    return Gate;
}
}
