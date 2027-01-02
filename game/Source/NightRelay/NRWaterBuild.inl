namespace NRSurfaceQuery {
inline FIntPoint Bucket(const FVector& P){
    return FIntPoint(FMath::FloorToInt(P.X/3200.),FMath::FloorToInt(P.Y/3200.));
}
template<class Record>
void Index(const FProcMeshSection* Sec,Record& Patch){
    const auto& Indices=Sec->ProcIndexBuffer;const auto& Vertices=Sec->ProcVertexBuffer;
    for(int K=0;K+2<Indices.Num();K+=3){
        const auto& A=Vertices[Indices[K]].Position;
        const auto& B=Vertices[Indices[K+1]].Position;
        const auto& C=Vertices[Indices[K+2]].Position;
        const auto Lo=NRSurfaceQuery::Bucket(A.ComponentMin(B).ComponentMin(C));
        const auto Hi=NRSurfaceQuery::Bucket(A.ComponentMax(B).ComponentMax(C));
        if(int64(Hi.X-Lo.X+1)*(Hi.Y-Lo.Y+1)>64){Patch.Large.Add(K);continue;}
        for(int X=Lo.X;X<=Hi.X;X++)for(int Y=Lo.Y;Y<=Hi.Y;Y++)
            Patch.Cells.FindOrAdd(FIntPoint(X,Y)).Add(K);
    }
}
}

struct ANRGameMode::FWaterBuild {
    FDateTime Stamp;
    FProcMeshSection Surface,Bed;
    FWaterPatch Lookup;
    template<class Vertex>
    static void Sheet(FNRMeshData& Channels,const TArray<NRRiver::Section>& Shapes,FVector2D Tile,double Span,int32 Resolution,Vertex&& Add){
        TMap<FIntPoint,int32> Vertices;
        auto Point=[&](const FVector2D& UV){
            const FIntPoint Key(FMath::RoundToInt(UV.X*1.e9),FMath::RoundToInt(UV.Y*1.e9));
            if(const auto* I=Vertices.Find(Key))return *I;
            const double U=Key.X*1.e-9,V=Key.Y*1.e-9;
            const int32 Index=Channels.V.Num();
            Add(FVector2D(U,V),Tile.X+(.5-V)*Span,Tile.Y+(U-.5)*Span);
            Vertices.Add(Key,Index);
            return Index;
        };
        for(const auto& S:Shapes){
            NRContour::Tessellate(S,Resolution,[&](const NRContour::FLoop& Loop){
                const int32 A=Point(Loop[0]);
                for(int32 J=2;J<Loop.Num();++J){
                    const double Area=NRContour::Cross(Loop[0],Loop[J-1],Loop[J]);
                    if(FMath::Abs(Area)<1.e-16)continue;
                    const int32 B=Point(Loop[J-1]),C=Point(Loop[J]);
                    if(A==B||A==C||B==C)continue;
                    if(Area<0.)Channels.I.Append({A,B,C});else Channels.I.Append({A,C,B});
                }
            });
        }
    }
    static bool Profiles(const FJsonObject& Root,const FString& Name,TArray<NRRiver::Section>& Out){
        const TArray<TSharedPtr<FJsonValue>>* Rows=nullptr;
        if(!Root.TryGetArrayField(Name,Rows)||!Rows||Rows->IsEmpty()||Rows->Num()>12500)return false;
        TArray<NRRiver::Section> Next;
        Next.Reserve(Rows->Num());
        double Area=0.,Width=0.;
        for(const auto& Token:*Rows){
            const TArray<TSharedPtr<FJsonValue>>* Values=nullptr;double F[6]={};
            if(!Token.IsValid()||!Token->TryGetArray(Values)||!Values||Values->Num()!=6)return false;
            for(int32 J=0;J<6;++J)if(!(*Values)[J].IsValid()||!(*Values)[J]->TryGetNumber(F[J])||
                !FMath::IsFinite(F[J])||F[J]<0.||F[J]>1.)return false;
            NRRiver::Section Reach{F[0],F[1],F[2],F[3],F[4],F[5]};
            if(!Reach.valid())return false;
            const double W=.5*(F[3]-F[2]+F[5]-F[4]);
            Area+=W*(F[1]-F[0]);Width+=W+FMath::Abs(F[4]-F[2])+F[1]-F[0];
            // Reject abusive overlap as a whole so no row is dropped in isolation.
            if(Area>3.||Width>1000.)return false;
            Next.Add(Reach);
        }
        Out=MoveTemp(Next);
        return true;
    }
    static bool Strips(const FJsonObject& Root,TArray<NRRiver::Section> (&Fallback)[4]){
        const TArray<TSharedPtr<FJsonValue>>* Rows=nullptr;
        if(!Root.TryGetArrayField(TEXT("strips"),Rows)||!Rows||Rows->Num()>16000)return false;
        double Area=0.;
        for(const auto& Token:*Rows){
            const TArray<TSharedPtr<FJsonValue>>* Values=nullptr;double F[5]={};
            if(!Token.IsValid()||!Token->TryGetArray(Values)||!Values||Values->Num()!=5)return false;
            for(int32 J=0;J<5;++J)if(!(*Values)[J].IsValid()||!(*Values)[J]->TryGetNumber(F[J])||
                !FMath::IsFinite(F[J])||F[J]<0.||F[J]>(J==4?3.:1.))return false;
            if(F[2]<=F[0]||F[3]<=F[1]||F[4]!=int32(F[4]))return false;
            Area+=(F[2]-F[0])*(F[3]-F[1]);if(Area>5.)return false;
            Fallback[int32(F[4])].Add({F[1],F[3],F[0],F[2],F[0],F[2]});
        }
        return true;
    }
};
