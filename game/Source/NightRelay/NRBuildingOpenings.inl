// Doorways and glazed bays share the collision triangles of the streamed walls.
// Every replacement is derived from the original section, even with multiple
// tenants. Surviving faces retain their photo UVs and procedural façade IDs.
namespace NROpenings {
#include "NRSectionCut.inl"
inline void CutDetail(UProceduralMeshComponent* Mesh,const TArray<FBay>& Bays){
    if(!Mesh||Bays.IsEmpty())return;
    NRImpact::BeforeOpenings(Mesh);
    for(int32 I=0;I<Mesh->GetNumSections();++I){
        const auto* Input=Mesh->GetProcMeshSection(I);if(!Input)continue;
        auto Space=Mesh->GetComponentTransform();
        const auto Box=Input->SectionLocalBox.TransformBy(Space);
        if(!Box.IsValid||!Bays.ContainsByPredicate([&](const FBay& Bay){return Box.Intersect(Bay.Bounds());}))continue;
        auto S=*Input;FSectionRuns Runs;Runs.Build(S);
        if(Runs.Cut(S,Space,Bays))Mesh->SetProcMeshSection(I,S);
    }
    NRImpact::Resection(Mesh);
}
struct FWall{
    TMap<TWeakObjectPtr<AActor>,FBay> Bays;
    struct FOriginal{FProcMeshSection Base;FSectionRuns Runs;int32 PublishedVertices=0,PublishedIndices=0;
        uint32 PublishedShape=0;};
    TMap<int32,FOriginal> Originals;
    int32 Count=0;
    static uint32 ShapeOf(const FProcMeshSection& S){
        const auto& V=S.ProcVertexBuffer;const auto& I=S.ProcIndexBuffer;
        uint32 Sig=HashCombineFast(GetTypeHash(S.SectionLocalBox.Min),GetTypeHash(S.SectionLocalBox.Max));
        for(int32 K=0;K<7&&I.Num();++K){
            const auto N=I[(I.Num()-1)*K/6];Sig=HashCombineFast(Sig,GetTypeHash(N));
            if(V.IsValidIndex(N))Sig=HashCombineFast(Sig,GetTypeHash(V[N].Position));
        }
        return Sig;
    }
    void Install(UProceduralMeshComponent* Mesh,bool Force){
        const int32 Slots=Mesh->GetNumSections();
        if(Count!=Slots)Force=true;
        if(Force)NRImpact::BeforeOpenings(Mesh);
        const FTransform World=Mesh->GetComponentTransform();
        TArray<FBay> Touching;
        for(int32 I=0;I<Slots;++I){
            auto* Current=Mesh->GetProcMeshSection(I);if(!Current)continue;
            auto* Orig=Originals.Find(I);
            if(!Force&&NRImpact::HasBreak(Mesh,I))continue;
            const bool Replaced=Orig&&(Orig->PublishedVertices!=Current->ProcVertexBuffer.Num()||
                Orig->PublishedIndices!=Current->ProcIndexBuffer.Num()||Orig->PublishedShape!=ShapeOf(*Current));
            if(Replaced){Originals.Remove(I);Orig=nullptr;Force=true;}
            if(!Force&&!Replaced&&I<Count)continue;
            if(!Orig&&(Bays.IsEmpty()||Current->ProcIndexBuffer.IsEmpty()))continue;
            const auto& Source=Orig?Orig->Base:*Current;
            const auto Bounds=Source.SectionLocalBox.TransformBy(World);
            Touching.Reset();
            for(const auto& Pair:Bays)if(Pair.Key.IsValid()&&Bounds.Intersect(Pair.Value.Bounds()))Touching.Add(Pair.Value);
            if(Touching.IsEmpty()&&!Orig)continue;
            auto Result=Source;
            FSectionRuns NewRuns;
            if(!Orig)NewRuns.Build(Source);
            const bool Changed=(Orig?Orig->Runs:NewRuns).Cut(Result,World,Touching);
            if(!Changed&&!Orig)continue;
            Result.bSectionVisible=Current->bSectionVisible;
            if(!Orig){Orig=&Originals.Add(I);Orig->Base=*Current;Orig->Runs=MoveTemp(NewRuns);}
            Orig->PublishedVertices=Result.ProcVertexBuffer.Num();Orig->PublishedIndices=Result.ProcIndexBuffer.Num();
            Orig->PublishedShape=ShapeOf(Result);
            Mesh->SetProcMeshSection(I,Result);
            if(!Changed)Originals.Remove(I);
        }
        if(Force||Count!=Slots)NRImpact::Resection(Mesh);
        Count=Slots;
    }
};
#include "NRFacadeClaims.inl"
struct FRegistry{
    FReservations Reservations;
    TMap<TWeakObjectPtr<UProceduralMeshComponent>,FWall> Walls;
    using FWeak=TWeakObjectPtr<UProceduralMeshComponent>;
    TMap<FWeak,TArray<FWeak>> Mirrors;
    void Mirror(UProceduralMeshComponent* Shell,UProceduralMeshComponent* Tile){
        if(!Shell||!Tile||Shell==Tile)return;
        Mirrors.FindOrAdd(Shell).AddUnique(Tile);
        if(auto* Row=Walls.Find(Shell)){
            const auto Active=Row->Bays;
            auto& Replica=Walls.FindOrAdd(Tile);
            // A high-detail source tile can serve dozens of proxy buildings.
            for(const auto& Part:Active)if(Part.Key.IsValid())Replica.Bays.Add(Part.Key,Part.Value);
            Replica.Install(Tile,true);
        }
    }
    void AddGroup(UProceduralMeshComponent* Mesh,const TArray<TPair<AActor*,FBay>>& Parts){
        if(!Mesh||Parts.IsEmpty())return;
        for(const auto& Part:Parts)Reservations.Claim(Part.Key,Part.Value);
        auto Apply=[&](UProceduralMeshComponent* Target){
            auto& Row=Walls.FindOrAdd(Target);
            for(auto It=Row.Bays.CreateIterator();It;++It)if(!It.Key().IsValid())It.RemoveCurrent();
            for(const auto& Part:Parts)if(Part.Key)Row.Bays.Add(Part.Key,Part.Value);
            Row.Install(Target,true);
        };
        Apply(Mesh);
        if(auto* Others=Mirrors.Find(Mesh))for(auto& M:*Others)if(M.IsValid())Apply(M.Get());
    }
    void Add(UProceduralMeshComponent* Mesh,AActor* Tenant,const FBay& Bay){
        if(!Mesh||!Tenant)return;
        Reservations.Claim(Tenant,Bay);
        auto& Row=Walls.FindOrAdd(Mesh);Row.Bays.Add(Tenant,Bay);Row.Install(Mesh,true);
        if(auto* Parts=Mirrors.Find(Mesh))for(const auto& Tile:*Parts)if(auto* Part=Tile.Get()){
            auto& Replica=Walls.FindOrAdd(Part);Replica.Bays.Add(Tenant,Bay);Replica.Install(Part,true);
        }
    }
    void Refresh(bool All=false){
        Reservations.Refresh(All);
        for(auto It=Mirrors.CreateIterator();It;++It){
            It.Value().RemoveAll([](const auto& Part){return !Part.IsValid();});
            if(All||!It.Key().IsValid()||It.Value().IsEmpty())It.RemoveCurrent();
        }
        for(auto It=Walls.CreateIterator();It;++It){
            auto* M=It.Key().Get();if(!M){It.RemoveCurrent();continue;}
            auto& Row=It.Value();bool Changed=false;
            for(auto Tenant=Row.Bays.CreateIterator();Tenant;++Tenant)
                if(All||!Tenant.Key().IsValid()){Tenant.RemoveCurrent();Changed=true;}
            Row.Install(M,Changed);
            if(Row.Bays.IsEmpty())It.RemoveCurrent();
        }
    }
};
}
