#include "NRBreakage.h"
#include "NRGameMode.h"
#include "NRCharacter.h"
#include "NRAudio.h"
#include "ProceduralMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/BoxComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Materials/MaterialInterface.h"
namespace NRImpact {
#include "NRBuildingOpenings.inl"
}

// A feature's lifetime is independent of the transient mesh that draws it.
// Only affected sections retain an original, and the actor's source, bounds,
// collision profile and UV channels are never replaced by a debris actor.
namespace NRImpact {
constexpr double Leave=16500.,Return=12200.,RepairAfter=75.;
static bool Structural(EPart K){return K==EPart::Wall||K==EPart::Facade;}
static bool Green(EPart K){return K==EPart::Trunk||K==EPart::Plant;}
static bool Street(EPart K){return K==EPart::Street||K==EPart::Light||K==EPart::Sign||K==EPart::Barrier;}
static float Resistance(EPart K){
    switch(K){
        case EPart::Glass:return 7.f;
        case EPart::Light:return 18.f;
        case EPart::Sign:return 30.f;
        case EPart::Plant:return 12.f;
        case EPart::Trunk:return 100.f;
        case EPart::Barrier:return 67.f;
        case EPart::Street:return 54.f;
        case EPart::Door:return 36.f;
        case EPart::Prop:case EPart::Interior:return 49.f;
        case EPart::Parked:return 231.f;
        default:return 164.f;
    }
}
static bool Related(EPart A,EPart B){
    if(A==B)return true;
    if(Green(A)||Green(B))return Green(A)&&Green(B);
    if(Structural(A))return Structural(B)||B==EPart::Glass||B==EPart::Interior||B==EPart::Door;
    if(Street(A))return Street(B)||B==EPart::Glass;
    if(A==EPart::Prop)return B==EPart::Interior||B==EPart::Door||B==EPart::Prop||B==EPart::Glass;
    if(A==EPart::Door||A==EPart::Interior)return B==EPart::Interior||B==EPart::Door||B==EPart::Glass||B==EPart::Prop;
    return false;
}
struct FDent {
    int32 Number=0;
    FVector2D Geo=FVector2D::ZeroVector;
    FVector P=FVector::ZeroVector,Normal=FVector::ForwardVector;
    double Elevation=0.,Born=0.,AwayAt=-1.,Half=0.,Below=0.,Above=0.,Depth=0.;
    float Energy=0;
    EPart Kind=EPart::Prop;
    bool Resident=false,Broken=false;
    FBox Bounds()const{
        const FVector Extent(Half+Depth,Half+Depth,.5*(Below+Above));
        return FBox::BuildAABB(P+FVector(0,0,.5*(Above-Below)),Extent);
    }
    bool Contains(const FVector& Location,double Margin=0.)const{
        const auto A=Location-P;
        return A.Z<Above+Margin&&A.Z>-Below-Margin&&
            FMath::Abs(FVector::DotProduct(Normal,A))<=Depth+Margin&&
            FMath::Abs(FVector::DotProduct(FVector::CrossProduct(FVector::UpVector,Normal),A))<=Half+Margin;
    }
};
#include "NRImpactIndex.inl"
struct FChunk {FBox Box{ForceInit};int32 Start=0,Stop=0;};
struct FPiece {
    TWeakObjectPtr<UPrimitiveComponent> Part;
    EPart Kind=EPart::Street;
    int32 Slot=0;
    TSharedPtr<FProcMeshSection> Source;
    TArray<FChunk> Chunks;
    TArray<int32> Last;
    int32 N=-1,I=-1;
    uint32 Serial=0;
    uint64 Visit=0;
    FCells Coverage;
    ECollisionEnabled::Type SavedCollision=ECollisionEnabled::NoCollision;
    bool SavedVisible=true;
    bool Replaced(const FProcMeshSection& S)const{return N!=S.ProcVertexBuffer.Num()||I!=S.ProcIndexBuffer.Num();}
    void Index(const FProcMeshSection& S){
        Chunks.Reset();N=S.ProcVertexBuffer.Num();I=S.ProcIndexBuffer.Num();
        // Consecutive batches are normally one or two pieces of street furniture.
        for(int32 K=0;K<I;){
            auto& A=Chunks.AddDefaulted_GetRef();A.Start=K;A.Stop=FMath::Min(I,K+108);
            while(K<A.Stop)A.Box+=S.ProcVertexBuffer[S.ProcIndexBuffer[K++]].Position;
        }
    }
};
struct FSprout {
    TWeakObjectPtr<UInstancedStaticMeshComponent> Group;
    FPrimitiveInstanceId Instance;
    FVector P,Size;
    bool Tree=false;
    uint64 Visit=0;
    FBox Box()const{
        const double X=Tree?FMath::Clamp(Size.X*.055,8.,34.):Size.X*.43;
        const double Y=Tree?X:Size.Y*.43,H=Size.Z*(Tree?.4:.43);
        return FBox::BuildAABB(P+FVector(0,0,H),FVector(X,Y,H));
    }
};
struct FDebris {
    TWeakObjectPtr<UProceduralMeshComponent> Mesh;
    FVector Velocity,Spin,StartScale;
    double Life=0.;
    bool Asleep=false;
};
static FNRImpactScene* Scene(UWorld* World,bool Make=false);
}
struct FNRImpactScene {
    TMap<TWeakObjectPtr<UPrimitiveComponent>,TArray<NRImpact::FPiece>> Geometry;
    TSparseArray<NRImpact::FSprout> Garden;
    NRImpact::TImpactGrid<NRImpact::FPartKey> Parts;
    NRImpact::TImpactGrid<int32> Sprouts;
    uint64 QueryId=0;
    double CollectAt=0.;
    TSet<NRImpact::FPartKey> Affected;
    void Collect(FVector From,FVector To,double Pad,NRImpact::FImpactCandidates& Out,bool Vegetation=true){
        const uint64 Id=++QueryId;
        Parts.Visit(From,To,Pad,[&](NRImpact::FPartKey Key){
            auto* G=Geometry.Find(Key);
            if(!G||G->IsEmpty()||(*G)[0].Visit==Id)return;
            (*G)[0].Visit=Id;Out.Parts.Add(Key);
        });
        if(Vegetation)Sprouts.Visit(From,To,Pad,[&](int32 Index){
            if(!Garden.IsValidIndex(Index)||Garden[Index].Visit==Id)return;
            Garden[Index].Visit=Id;Out.Plants.Add(Index);
        });
    }
    TArray<NRImpact::FDent> Dents;
    TArray<NRImpact::FDebris> Debris;
    TArray<TWeakObjectPtr<UProceduralMeshComponent>> IdleShards;
    double PoolUntil=0.;
    int32 Sequence=0;
    uint32 Revision=1;
    double Clean=0.,LastSound=-1.;
    bool Updating=false;
    TWeakObjectPtr<UMaterialInterface> Metal,Clear;
};
namespace NRImpact {
static FNRImpactScene* Scene(UWorld* World,bool Make){
    if(!World||!IsInGameThread())return nullptr;
    auto* GM=World->GetAuthGameMode<ANRGameMode>();if(!GM)return nullptr;
    if(!GM->Impacts&&Make)GM->Impacts=MakeShared<FNRImpactScene>();
    return GM->Impacts.Get();
}
static void Patch(FNRImpactScene& S,FPiece& Piece){
    auto* C=Piece.Part.Get();
    if(!C||S.Updating)return;
    auto* Mesh=Cast<UProceduralMeshComponent>(C);
    auto* Section=Mesh?Mesh->GetProcMeshSection(Piece.Slot):nullptr;
    if(Mesh&&!Section)return;
    TGuardValue<bool> Guard(S.Updating,true);
    const auto ToWorld=C->GetComponentTransform();
    if(Section&&Piece.N>=0&&Piece.Replaced(*Section)){
        Piece.Source.Reset();Piece.Last.Reset();Piece.Chunks.Reset();Piece.N=-1;Piece.I=-1;
    }
    const auto* Original=Piece.Source?Piece.Source.Get():Section;
    const FBox Bounds=Original?Original->SectionLocalBox.TransformBy(ToWorld):C->Bounds.GetBox();
    TArray<int32> Cuts;
    for(const auto& D:S.Dents){
        if(!D.Resident||!D.Broken||!Related(D.Kind,Piece.Kind)||!D.Bounds().Intersect(Bounds))continue;
        if(!Section&&!D.Contains(Bounds.GetCenter(),Piece.Kind==EPart::Parked?90.:32.))continue;
        Cuts.Add(D.Number);
    }
    Piece.Serial=S.Revision;
    if(!Cuts.IsEmpty())S.Affected.Add(Piece.Part);
    if(Cuts==Piece.Last)return;
    if(!Mesh){
        if(Piece.Last.IsEmpty()){
            Piece.SavedVisible=C->IsVisible();Piece.SavedCollision=C->GetCollisionEnabled();
        }
        if(Piece.Kind==EPart::Parked&&C->GetOwner()){
            auto* Car=C->GetOwner();Car->SetActorHiddenInGame(!Cuts.IsEmpty());Car->SetActorEnableCollision(Cuts.IsEmpty());
        }else{
            C->SetVisibility(Cuts.IsEmpty()&&Piece.SavedVisible,true);
            C->SetCollisionEnabled(Cuts.IsEmpty()?Piece.SavedCollision:ECollisionEnabled::NoCollision);
        }
        Piece.Last=MoveTemp(Cuts);return;
    }
    if(Section->ProcVertexBuffer.IsEmpty()&&!Piece.Source)return;
    // Appending damage cuts just the extra bay. Repairs, streaming and a
    // re-opened doorway always restart with the undamaged source triangles.
    const bool Append=Piece.Source&&Cuts.Num()>=Piece.Last.Num()&&
        !Piece.Last.ContainsByPredicate([&](int32 Number){return !Cuts.Contains(Number);});
    if(!Piece.Source)Piece.Source=MakeShared<FProcMeshSection>(*Section);
    auto Result=Append?*Section:*Piece.Source;
    Result.bSectionVisible=Section->bSectionVisible;Result.bEnableCollision=Section->bEnableCollision;
    bool Changed=false;
    for(const auto& D:S.Dents)if(Cuts.Contains(D.Number)&&(!Append||!Piece.Last.Contains(D.Number))){
        NROpenings::FBay B{D.P,D.Normal,FVector::CrossProduct(FVector::UpVector,D.Normal),D.Half,D.Above};
        Changed|=NROpenings::Carve(Result,ToWorld,B,D.Depth,D.Depth,D.Below);
    }
    if(Changed||(!Append&&!Piece.Last.IsEmpty())){
        Piece.N=Result.ProcVertexBuffer.Num();Piece.I=Result.ProcIndexBuffer.Num();
        Piece.Chunks.Reset();
        // Collision has to disappear in the same tick as broken glass, a
        // trunk or the fence. Limit synchronous cooking to the damaged part.
        const bool WasAsync=Mesh->bUseAsyncCooking;
        Mesh->bUseAsyncCooking=false;
        Mesh->SetProcMeshSection(Piece.Slot,Result);
        Mesh->bUseAsyncCooking=WasAsync;
    }
    Piece.Last=MoveTemp(Cuts);
    if(!Append&&!Changed)Piece.Source.Reset();
}
void Register(UPrimitiveComponent* C,EPart Kind,int32 Slot){
    if(!IsValid(C))return;
    auto* S=Scene(C->GetWorld(),true);if(!S||S->Updating)return;
    auto& Group=S->Geometry.FindOrAdd(C);
    FPiece* P=Group.FindByPredicate([Slot](const auto& A){return A.Slot==Slot;});
    const bool New=Group.IsEmpty();
    if(!P)P=&Group.AddDefaulted_GetRef();
    auto& Index=Group[0].Coverage;
    // Doors can slide along either axis without crossing their loose bounds.
    const FCells Area(C->Bounds.GetBox().ExpandBy(Kind==EPart::Door?375.:8.));
    if(New||!(Index==Area)){
        if(!New)S->Parts.Remove(C,Index);
        Index=Area;S->Parts.Add(C,Index);
    }
    P->Part=C;P->Slot=Slot;P->Kind=Kind;P->Serial=0;
    if(!S->Dents.IsEmpty()||P->Source)Patch(*S,*P);
    else P->Serial=S->Revision;
}
void Resection(UPrimitiveComponent* C){
    if(!C)return;
    auto* S=Scene(C->GetWorld());if(!S||S->Updating)return;
    if(auto* Group=S->Geometry.Find(C))for(auto& P:*Group){
        P.Chunks.Reset();P.N=-1;P.I=-1;P.Last.Reset();P.Source.Reset();
        if(!S->Dents.IsEmpty())Patch(*S,P);
    }
}
int32 Plant(UInstancedStaticMeshComponent* Mesh,FPrimitiveInstanceId Id,FVector P,FVector Size,bool Tree){
    if(!Mesh||!Id.IsValid())return INDEX_NONE;
    if(auto* S=Scene(Mesh->GetWorld(),true)){
        const int32 Index=S->Garden.Add(FSprout{Mesh,Id,P,Size,Tree});
        S->Sprouts.Add(Index,FCells(S->Garden[Index].Box()));
        return Index;
    }
    return INDEX_NONE;
}
void RetirePlant(UInstancedStaticMeshComponent* Mesh,FPrimitiveInstanceId Id,int32 Index){
    if(!Mesh||Index<0)return;
    auto* S=Scene(Mesh->GetWorld());if(!S||!S->Garden.IsValidIndex(Index))return;
    const auto& Seed=S->Garden[Index];
    if(Seed.Group.Get()!=Mesh||!(Seed.Instance==Id))return;
    S->Sprouts.Remove(Index,FCells(Seed.Box()));S->Garden.RemoveAt(Index,1);
}
bool Missing(UWorld* World,const FVector& P,EPart Kind){
    if(auto* S=Scene(World))for(const auto& D:S->Dents)
        if(D.Resident&&D.Broken&&Related(D.Kind,Kind)&&D.Contains(P,Green(Kind)?12.:3.))return true;
    return false;
}
static void RestoreSource(FNRImpactScene& S,FPiece& P){
    if(!P.Source)return;
    auto* C=Cast<UProceduralMeshComponent>(P.Part.Get());
    if(auto* R=C?C->GetProcMeshSection(P.Slot):nullptr;R&&!P.Replaced(*R)){
        P.Source->bSectionVisible=R->bSectionVisible;P.Source->bEnableCollision=R->bEnableCollision;
        TGuardValue<bool> Guard(S.Updating,true);C->SetProcMeshSection(P.Slot,*P.Source);
    }
    P.Last.Reset();P.Source.Reset();P.N=P.I=-1;P.Chunks.Reset();P.Serial=0;
}
bool HasBreak(UPrimitiveComponent* C,int32 Slot){
    if(!C)return false;
    auto* S=Scene(C->GetWorld());const auto* Group=S?S->Geometry.Find(C):nullptr;
    if(Group)for(const auto& Piece:*Group)if(Piece.Slot==Slot&&Piece.Source){
        auto* Mesh=Cast<UProceduralMeshComponent>(C);auto* R=Mesh?Mesh->GetProcMeshSection(Slot):nullptr;
        return R&&!Piece.Replaced(*R);
    }
    return false;
}
void BeforeOpenings(UPrimitiveComponent* C){
    if(!C)return;
    if(auto* S=Scene(C->GetWorld());S&&!S->Updating)
        if(auto* Group=S->Geometry.Find(C))for(auto& P:*Group)RestoreSource(*S,P);
}
static bool SegmentBox(const FVector& A,const FVector& B,const FBox& Bounds,double& Near){
    const auto D=B-A;double Far=1.;Near=0.;
    for(int32 K=0;K<3;K++){
        if(FMath::Abs(D[K])<1.e-7){
            if(A[K]<Bounds.Min[K]||A[K]>Bounds.Max[K])return false;
        }else{
            double L=(Bounds.Min[K]-A[K])/D[K],H=(Bounds.Max[K]-A[K])/D[K];
            if(L>H)Swap(L,H);Near=FMath::Max(L,Near);Far=FMath::Min(H,Far);
            if(Near>Far)return false;
        }
    }
    return true;
}
static bool Triangle(const FVector& A,const FVector& D,const FVector& P,const FVector& Q,const FVector& R,double& T,FVector& N){
    const auto E=Q-P,F=R-P;
    const FVector C=FVector::CrossProduct(D,F);
    const double Det=FVector::DotProduct(E,C);
    if(FMath::Abs(Det)<1.e-7)return false;
    const double U=FVector::DotProduct(A-P,C)/Det;
    if(U<0||U>1)return false;
    const FVector O=FVector::CrossProduct(A-P,E);
    const double V=FVector::DotProduct(D,O)/Det;
    if(V<0||U+V>1.)return false;
    T=FVector::DotProduct(F,O)/Det;
    if(T<0.||T>1.)return false;
    N=FVector::CrossProduct(E,F).GetSafeNormal();
    if(FVector::DotProduct(N,D)>0.)N=-N;
    return true;
}
// Trace render batches that intentionally have no pawn collision. The ray is
// shortened by the caller's physics hit so props behind a wall cannot be hit.
static bool Sweep(FNRImpactScene& S,const FImpactCandidates& List,FVector Start,FVector End,FHitResult& Hit,double Best,bool Car){
    if(Start.Equals(End,.01))return false;
    bool Changed=false;double Near;
    auto Record=[&](UPrimitiveComponent* C,int32 Slot,double T,FVector N,int32 Item=-1){
        const auto Position=FMath::Lerp(Start,End,T);
        const auto D=(End-Start).GetSafeNormal();
        if(N.IsNearlyZero())N=-D;
        Hit=FHitResult(C->GetOwner(),C,Position,N);Hit.bBlockingHit=true;
        Hit.TraceStart=Start;Hit.TraceEnd=End;Hit.Distance=FVector::Dist(Position,Start);
        Hit.ImpactPoint=Hit.Location=Position;Hit.ImpactNormal=Hit.Normal=N;Hit.Time=float(T);
        Hit.Item=Item;Hit.ElementIndex=uint8(FMath::Clamp(Slot,0,255));Hit.FaceIndex=INDEX_NONE;
        Best=T;Changed=true;
    };
    for(const auto& Key:List.Parts){
        auto* C=Key.Get();
        if(!C||!C->IsRegistered()||!C->IsVisible()||!C->GetOwner()||C->GetOwner()->IsHidden()||
            !SegmentBox(Start,End,C->Bounds.GetBox(),Near)||Near>Best)continue;
        auto* Mesh=Cast<UProceduralMeshComponent>(C);
        if(!Mesh)continue;
        const auto Transform=C->GetComponentTransform();
        const auto A=Transform.InverseTransformPosition(Start),B=Transform.InverseTransformPosition(End);
        auto* Parts=S.Geometry.Find(Key);if(!Parts)continue;
        for(auto& Part:*Parts){
            if(Car&&(Structural(Part.Kind)||Part.Kind==EPart::Interior))continue;
            auto* P=Mesh->GetProcMeshSection(Part.Slot);
            if(!P||!P->bSectionVisible||P->ProcIndexBuffer.IsEmpty()||
                !SegmentBox(A,B,P->SectionLocalBox,Near)||Near>Best)continue;
            if(Part.Chunks.IsEmpty()||Part.Replaced(*P))Part.Index(*P);
            const auto& V=P->ProcVertexBuffer;const auto& Ind=P->ProcIndexBuffer;
            for(const auto& Tile:Part.Chunks){
                if(!SegmentBox(A,B,Tile.Box,Near)||Near>Best)continue;
                for(int32 I=Tile.Start;I+2<Tile.Stop;I+=3){
                    double Time;FVector N;
                    if(!Triangle(A,B-A,V[Ind[I]].Position,V[Ind[I+1]].Position,V[Ind[I+2]].Position,Time,N)||Time>Best)continue;
                    N=Transform.TransformVectorNoScale(N).GetSafeNormal();
                    if((Structural(Part.Kind)||Part.Kind==EPart::Interior)&&FMath::Abs(N.Z)>.72)continue;
                    Record(C,Part.Slot,Time,N,Part.Slot);
                }
            }
        }
    }
    for(int32 I:List.Plants){
        if(!S.Garden.IsValidIndex(I))continue;
        const auto& Seed=S.Garden[I];auto* C=Seed.Group.Get();
        if(!C||!C->IsValidId(Seed.Instance))continue;
        if(!SegmentBox(Start,End,Seed.Box(),Near)||Near>Best)continue;
        if(Missing(C->GetWorld(),Seed.P,EPart::Plant))continue;
        Record(C,0,Near,-(End-Start).GetSafeNormal(),I);
    }
    return Changed;
}
bool Trace(UWorld* World,FVector Start,FVector End,FHitResult& Hit){
    auto* S=Scene(World);if(!S)return false;
    const double Limit=Hit.bBlockingHit?FMath::Clamp(double(Hit.Time),0.,1.):1.;
    FImpactCandidates List;
    S->Collect(Start,FMath::Lerp(Start,End,Limit),0.,List);
    return Sweep(*S,List,Start,End,Hit,Limit,false);
}
static void Sound(UWorld* World,FNRImpactScene& S,FVector P,EPart Part,float Force){
    double Now=World->GetTimeSeconds();
    if(Now-S.LastSound<.058)return;S.LastSound=Now;
    constexpr int32 Rate=24000;
    const bool Glass=Part==EPart::Glass||Part==EPart::Door;
    const bool Steel=Street(Part)||Part==EPart::Parked;
    const double Duration=Steel?.56:Glass?.45:.32;
    FRandomStream Seed(S.Sequence+413);
    TArray<int16> Signal;Signal.SetNumUninitialized(FMath::RoundToInt(Duration*Rate));
    double Memory=0.,Fast=0.;
    for(int32 J=0;J<Signal.Num();J++){
        const double T=double(J)/Rate,X=Seed.FRandRange(-1.f,1.f);
        Memory+=.092*(X-Memory);Fast+=.5*(X-Fast);
        const double Attack=FMath::Min(1.,T*1600.),Crash=(Glass?X-Fast:Steel?Fast:Memory*2.4)*FMath::Exp(-T*17.);
        const double Ring=Steel?.19*FMath::Sin(T*1367.+.14*FMath::Sin(T*720.))*FMath::Exp(-T*9.):0.;
        const double Grain=Glass?FMath::Square(FMath::Sin(T*168.))*FMath::Exp(-T*8.)*.43*(Fast-X):0.;
        Signal[J]=int16(FMath::Clamp(Attack*(Crash+Ring+Grain),-1.,1.)*29100.);
    }
    NRAudio::EmitPCM(World,World,P,Signal,Rate,FMath::Clamp(.29f+.003f*Force,.34f,.86f));
}
static void Fragments(UWorld* World,FNRImpactScene& S,EPart Kind,FVector P,FVector Dir,FVector N,float Power,bool Heavy){
    if(!S.Metal.IsValid())S.Metal=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/NightRelayGenerated/M_Surface.M_Surface"));
    if(!S.Clear.IsValid())S.Clear=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/NightRelayGenerated/M_NRTransitGlass.M_NRTransitGlass"));
    const bool Glass=Kind==EPart::Glass||Kind==EPart::Door;
    const bool Pole=Street(Kind)||Kind==EPart::Trunk;
    FRandomStream Rand(S.Sequence*619+int32(P.X));
    const int32 Count=FMath::Min(88-S.Debris.Num(),Heavy?(Glass?13:8):2);
    S.PoolUntil=World->GetTimeSeconds()+32.;
    for(int32 L=0;L<Count;L++){
        UProceduralMeshComponent* Mesh=nullptr;
        while(!Mesh&&!S.IdleShards.IsEmpty())Mesh=S.IdleShards.Pop(EAllowShrinking::No).Get();
        if(!Mesh){
            auto* Holder=World->SpawnActor<AActor>();if(!Holder)break;
            Mesh=NewObject<UProceduralMeshComponent>(Holder);
            Holder->SetRootComponent(Mesh);Holder->AddInstanceComponent(Mesh);Mesh->SetCanEverAffectNavigation(false);
            Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);Mesh->RegisterComponent();
        }
        auto* Owner=Mesh->GetOwner();if(!Owner)continue;
        Mesh->SetCastShadow(!Glass&&Heavy);
        const bool Stem=Heavy&&Pole&&L==0;
        const double Radius=Heavy?Rand.FRandRange(4,15):Rand.FRandRange(1,3);
        const double Span=Stem?Rand.FRandRange(45,118):Radius*Rand.FRandRange(.7f,1.8f);
        const FVector Scale(Radius,Glass?.55:Radius*.59,Span);
        TArray<FVector> V,Nrm;TArray<int32> Tri;TArray<FVector2D> UV;TArray<FColor> Col;TArray<FProcMeshTangent> T;
        const FLinearColor C=Green(Kind)?(Stem?FLinearColor(.12,.061,.026):FLinearColor(.096,.25,.061)):
            (Glass?FLinearColor(.34,.64,.71):Structural(Kind)?FLinearColor(.46,.405,.34):FLinearColor(.108,.127,.16));
        FVector Top[3],Bottom[3];
        for(int32 J=0;J<3;J++){
            const double A=J*2.*PI/3.+Rand.FRandRange(-.16f,.16f);
            Top[J]=Scale*FVector(FMath::Cos(A),1.,FMath::Sin(A));
            Bottom[J]=Top[J]*FVector(.94,-1.,.89);
        }
        auto Face=[&](FVector A,FVector B,FVector D){
            const FVector FaceNormal=FVector::CrossProduct(D-A,B-A).GetSafeNormal();
            if(FVector::DotProduct(FaceNormal,A)<0.)Swap(B,D);
            const auto Normal=FVector::CrossProduct(D-A,B-A).GetSafeNormal();
            for(auto Q:{A,B,D}){
                Tri.Add(V.Add(Q));UV.Add({Q.X*.02,Q.Z*.02});Nrm.Add(Normal);Col.Add((C*Rand.FRandRange(.72f,1.11f)).ToFColor(false));
            }
        };
        Face(Top[0],Top[1],Top[2]);Face(Bottom[0],Bottom[1],Bottom[2]);
        for(int32 J=0;J<3;J++){const int32 K=(J+1)%3;
            Face(Top[J],Top[K],Bottom[K]);Face(Bottom[K],Bottom[J],Top[J]);}
        if(Mesh->GetNumSections())Mesh->UpdateMeshSection(0,V,Nrm,UV,Col,T);
        else Mesh->CreateMeshSection(0,V,Tri,Nrm,UV,Col,T,false);
        Mesh->SetMaterial(0,Glass&&S.Clear.IsValid()?S.Clear.Get():S.Metal.Get());
        Owner->SetActorTransform(FTransform(FQuat::Identity,P+N*7.+FVector::UpVector*(Stem?Span:5.)));
        Owner->SetActorHiddenInGame(false);
        auto& Part=S.Debris.AddDefaulted_GetRef();Part.Mesh=Mesh;
        Part.Velocity=(Dir*.48+N*.56+Rand.VRand()*.7+FVector::UpVector*.75)*FMath::Clamp(double(Power)*3.,190.,980.);
        Part.Spin=Rand.VRand()*Rand.FRandRange(160,540);Part.StartScale=FVector::OneVector;
        Part.Life=Heavy?Rand.FRandRange(4.2,8.4):1.4;
    }
}
static void MoveFragments(UWorld* W,FNRImpactScene& S,float Elapsed){
    const double D=FMath::Min(.05,double(Elapsed));
    FCollisionQueryParams Query(SCENE_QUERY_STAT(NRDamageChips),true);
    for(int32 I=S.Debris.Num()-1;I>=0;I--){
        auto& P=S.Debris[I];auto* M=P.Mesh.Get();
        P.Life-=Elapsed;
        if(!M||P.Life<=0){
            if(M&&M->GetOwner()){
                M->GetOwner()->SetActorHiddenInGame(true);S.IdleShards.Add(M);
            }
            S.Debris.RemoveAtSwap(I,1,EAllowShrinking::No);continue;
        }
        if(P.Life<.51)M->SetWorldScale3D(P.StartScale*(P.Life/.51));
        if(P.Asleep)continue;
        auto At=M->GetComponentLocation();
        P.Velocity.Z-=980.*D;
        auto Next=At+P.Velocity*D;
        FHitResult Hit;
        if(W->LineTraceSingleByChannel(Hit,At,Next-FVector(0,0,1.3),ECC_WorldStatic,Query)){
            Next=Hit.ImpactPoint+Hit.ImpactNormal*2.;
            P.Velocity=P.Velocity.MirrorByVector(Hit.ImpactNormal)*.36;P.Spin*=.36;
            if(Hit.ImpactNormal.Z>.51&&P.Velocity.SizeSquared()<FMath::Square(71.)){
                P.Asleep=true;M->SetWorldRotation(FRotator(0.,M->GetComponentRotation().Yaw,90.));
            }
        }
        M->SetWorldLocation(Next);
        if(!P.Asleep)M->AddWorldRotation(FRotator(P.Spin.X*D,P.Spin.Y*D,P.Spin.Z*D));
    }
}
static void ShapeDent(FDent& D,bool Vehicle){
    D.Half=D.Depth=68.;D.Below=112.;D.Above=136.;
    if(Structural(D.Kind)){D.Half=Vehicle?148.:79.;D.Depth=88.;D.Below=Vehicle?121.:88.;D.Above=Vehicle?156.:98.;}
    if(D.Kind==EPart::Door){D.Half=112.;D.Depth=54.;D.Below=244.;D.Above=243.;}
    if(D.Kind==EPart::Glass){D.Half=77.;D.Depth=19.;D.Below=D.Above=105.;}
    if(Street(D.Kind)){D.Half=Vehicle?126.:64.;D.Depth=D.Half;D.Above=936.;D.Below=815.;}
    if(D.Kind==EPart::Barrier){D.Below=148.;D.Above=245.;}
    if(Green(D.Kind)){D.Half=D.Depth=D.Kind==EPart::Trunk?37.:56.;D.Below=30.;D.Above=1300.;}
    if(D.Kind==EPart::Parked){D.Half=D.Depth=125.;D.Below=D.Above=115.;}
}
bool Apply(UWorld* World,const FHitResult& Hit,const FVector& Direction,float Energy,bool Vehicle){
    auto* S=Scene(World,true);auto* C=Hit.GetComponent();
    auto* GM=World?World->GetAuthGameMode<ANRGameMode>():nullptr;
    if(!C||!S||S->Updating||!GM||!GM->GroundGameplayReady()||Energy<1.f||Hit.ImpactPoint.ContainsNaN()||
        C->ComponentHasTag(TEXT("NRDriveTerrain"))||C->ComponentHasTag(TEXT("NRRoadDeck")))return false;
    auto Kind=EPart::Prop;
    FVector Point=Hit.ImpactPoint;
    auto* Group=S->Geometry.Find(C);
    if(auto* Instance=Cast<UInstancedStaticMeshComponent>(C);Instance&&S->Garden.IsValidIndex(Hit.Item)&&S->Garden[Hit.Item].Group.Get()==Instance){
        const auto& Seed=S->Garden[Hit.Item];
        Point=Seed.P;Kind=Seed.Tree?EPart::Trunk:EPart::Plant;
    }else if(Group&&Group->Num()){
        Kind=(*Group)[0].Kind;
        for(const auto& Row:*Group)if(Row.Slot==int32(Hit.ElementIndex))Kind=Row.Kind;
        if(Kind==EPart::Parked)Point=C->Bounds.Origin;
    }else if(C->ComponentHasTag(TEXT("NRMappedBuilding"))||C->ComponentHasTag(TEXT("NROpenSurvey"))){
        Kind=EPart::Wall;Register(C,Kind);
    }else return false;
    if(Structural(Kind)&&FMath::Abs(Hit.ImpactNormal.Z)>.74)return false;
    auto Normal=Hit.ImpactNormal.GetSafeNormal2D();
    if(Normal.IsNearlyZero())Normal=(-Direction).GetSafeNormal2D();
    if(Normal.IsNearlyZero())Normal=FVector::ForwardVector;
    FDent* D=nullptr;
    for(auto& Other:S->Dents){
        if(!Other.Resident||Other.Kind!=Kind)continue;
        if(Other.Broken&&Other.Contains(Point))return true;
        if(!Other.Broken&&FVector::DistSquared(Other.P,Point)<FMath::Square(Structural(Kind)?98.:73.)){D=&Other;break;}
    }
    if(!D){
        D=&S->Dents.AddDefaulted_GetRef();D->Kind=Kind;D->Number=++S->Sequence;
        D->P=Point;D->Geo=GM->GeographicPosition(Point);D->Elevation=GM->GeographicElevation(Point);
        D->Normal=Normal;D->Resident=true;
    }
    D->Born=World->GetTimeSeconds();D->Energy+=Energy;
    D->Broken=D->Energy>=Resistance(Kind);
    const bool Broke=D->Broken;
    if(Broke){
        ShapeDent(*D,Vehicle);
        const auto Area=D->Bounds();
        ++S->Revision;
        FImpactCandidates List;
        S->Collect(Area.GetCenter(),Area.GetCenter(),Area.GetExtent().X+4.,List,false);
        for(const auto& Key:List.Parts)if(auto* Part=Key.Get();Part&&Part->Bounds.GetBox().Intersect(Area))
            if(auto* Pieces=S->Geometry.Find(Key))for(auto& Row:*Pieces)if(Related(Kind,Row.Kind))Patch(*S,Row);
    }
    Fragments(World,*S,Kind,Hit.ImpactPoint,Direction,Normal,Energy,Broke);
    if(Broke)Sound(World,*S,Hit.ImpactPoint,Kind,Energy);
    return Broke;
}
void Bumper(AActor* Vehicle,FVector From,FVector To,FQuat Heading,FVector HalfExtent,double SpeedMeters){
    if(!Vehicle||FMath::Abs(SpeedMeters)<2.2||To.Equals(From,.01))return;
    UWorld* W=Vehicle->GetWorld();
    auto* S=Scene(W);if(!S)return;
    const auto Axis=(To-From).GetSafeNormal2D(),Side=Heading.GetAxisY();
    const auto Nose=Axis*(HalfExtent.X-2.);
    FImpactCandidates List;
    S->Collect(From+Nose,To+Nose+Axis*7.,HalfExtent.Y+6.,List);
    if(List.Parts.IsEmpty()&&List.Plants.IsEmpty())return;
    for(int32 I=0;I<7;I++){
        const auto Start=From+Nose+Side*(HalfExtent.Y*(I-3)/3.)-FVector(0,0,HalfExtent.Z*.32);
        const auto End=Start+(To-From)+Axis*7.;
        FHitResult Contact;
        if(Sweep(*S,List,Start,End,Contact,1.,true)){
            const float Energy=float(FMath::Clamp(SpeedMeters*SpeedMeters*2.26,10.,850.));
            Apply(W,Contact,Axis,Energy,true);
            return;
        }
    }
}
void Tick(ANRGameMode* Game,APawn* Pawn,float Delta){
    if(!Game||!Game->Impacts)return;
    auto& S=*Game->Impacts;UWorld* W=Game->GetWorld();
    if(!S.Debris.IsEmpty())MoveFragments(W,S,Delta);
    const double Now=W->GetTimeSeconds();
    if(Now>S.PoolUntil&&!S.IdleShards.IsEmpty()){
        if(auto* Idle=S.IdleShards.Pop(EAllowShrinking::No).Get();Idle&&Idle->GetOwner())Idle->GetOwner()->Destroy();
    }
    if(!Pawn||!Game->GroundGameplayReady()||Now<S.Clean)return;
    S.Clean=Now+.28;
    const uint32 Old=S.Revision;
    const auto Origin=Pawn->GetActorLocation();
    for(int32 I=S.Dents.Num()-1;I>=0;I--){
        auto& D=S.Dents[I];
        FVector Local;
        const bool WasHere=D.Resident;
        D.Resident=Game->LocalPosition(D.Geo,Local);
        if(D.Resident){Local.Z=Game->LocalElevation(D.Elevation);D.P=Local;}
        if(D.Resident!=WasHere)++S.Revision;
        const double Dist=D.Resident?FVector::DistSquared2D(Origin,D.P):DBL_MAX;
        if(Dist>Leave*Leave&&D.AwayAt<0)D.AwayAt=Now;
        // Short trips do not reset damage. Never respawn in front of a
        // player waiting at the point of impact, even after many minutes.
        const bool ReturnTrip=D.AwayAt>=0.&&Dist<Return*Return;
        const bool Repair=ReturnTrip&&Now-D.Born>=RepairAfter&&Now-D.AwayAt>=5.;
        if(Repair||(!D.Broken&&Now-D.Born>=RepairAfter)||
            (D.AwayAt>=0.&&Now-D.AwayAt>1800.&&Dist>Leave*Leave)){
            S.Dents.RemoveAtSwap(I,1,EAllowShrinking::No);++S.Revision;continue;
        }
        if(ReturnTrip)D.AwayAt=-1.;
    }
    // Revisit damaged components and newly occupied cells only when a
    // geographic dent enters/leaves this window or reaches its repair time.
    if(Old!=S.Revision){
        auto Touched=MoveTemp(S.Affected);
        S.Affected.Reset();
        for(const auto& D:S.Dents)if(D.Broken&&D.Resident){
            FImpactCandidates Local;
            S.Collect(D.P,D.P,D.Half+D.Depth+4.,Local,false);
            for(const auto& K:Local.Parts)Touched.Add(K);
        }
        for(const auto& Key:Touched)if(auto* Pieces=S.Geometry.Find(Key))
            for(auto& P:*Pieces)Patch(S,P);
    }
    if(Now>=S.CollectAt){
        S.CollectAt=Now+2.2;
        for(auto It=S.Geometry.CreateIterator();It;++It)if(!It.Key().IsValid()){
            if(!It.Value().IsEmpty())S.Parts.Remove(It.Key(),It.Value()[0].Coverage);
            S.Affected.Remove(It.Key());It.RemoveCurrent();
        }
        for(auto It=S.Garden.CreateIterator();It;++It){
            auto* Group=It->Group.Get();if(Group&&Group->IsValidId(It->Instance))continue;
            S.Sprouts.Remove(It.GetIndex(),FCells(It->Box()));It.RemoveCurrent();
        }
    }
}
}
