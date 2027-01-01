// Combine partial providers in the same local frame. A row with chainA
// says nothing about the lateral streets in the rest of a tile.
namespace NRTransportInput {
struct FFetchWay{
    FSpan Span;
    int32 Quality=0;
    bool Underground=false;
    bool Read(const FRow& Row){
        if(!Row.IsValid()||Row->Type!=EJson::Object||!Row->AsObject().IsValid())return false;
        const auto& O=*Row->AsObject();
        O.TryGetBoolField(TEXT("tunnel"),Underground);
        FString Form;O.TryGetStringField(TEXT("structure"),Form);
        Underground|=Form==TEXT("tunnel");
        if(Underground){
            const auto* A=O.Values.Find(TEXT("a"));const auto* B=O.Values.Find(TEXT("b"));
            if(!A||!B||!Point(*A,Span.A)||!Point(*B,Span.B)||!O.TryGetNumberField(TEXT("width"),Span.Width)||
               !FMath::IsFinite(Span.Width)||Span.Width<1.||Span.Width>30.)return false;
            double Z=0.;O.TryGetNumberField(TEXT("level"),Z);
            if(!FMath::IsFinite(Z)||Z< -6.||Z>0.)return false;
            Span.Grade=int32(Z);Span.Length=(Span.B-Span.A).Size();
            if(Span.Length<5.||Span.Length>500000.)return false;
            Quality=20000000;
        }else{
            if(!Span.Read(Row))return false;
            Quality=Ranking(Span,O);
        }
        return true;
    }
};
static bool MergeSceneRoads(const TArray<FRow>& Active,const TArray<FRow>& Incoming,
                            bool Final,TArray<FRow>& Combined){
    if(Incoming.IsEmpty()||Active.IsEmpty()||Active.Num()>20000)return false;
    Combined=Active;
    TMap<FIntPoint,TArray<int32,TInlineAllocator<6>>> Cells;
    TArray<FFetchWay> Ways;
    Ways.Reserve(Active.Num()+Incoming.Num());
    const auto Bin=[](FVector2D P){
        return FIntPoint(FMath::FloorToInt(P.X/1600.),FMath::FloorToInt(P.Y/1600.));
    };
    auto Walk=[&](const FSpan& Span,auto Visit){
        const int32 Steps=FMath::Clamp(FMath::CeilToInt(Span.Length/1120.),1,448);
        for(int32 I=0;I<Steps;++I)Visit(Bin(FMath::Lerp(Span.A,Span.B,(double(I)+.5)/Steps)));
    };
    auto Register=[&](const FFetchWay& Item){
        const int32 Index=Ways.Add(Item);
        if(Item.Span.Length>=5.&&Item.Quality>0)
            Walk(Item.Span,[&](FIntPoint Cell){Cells.FindOrAdd(Cell).Add(Index);});
    };
    for(const auto& Row:Active){
        FFetchWay Piece;
        if(!Piece.Read(Row))Piece.Quality=0;
        Register(Piece);
    }
    bool Changed=false;
    TArray<int32> Visited;Visited.Init(-1,Active.Num()+Incoming.Num());
    for(int32 I=0;I<Incoming.Num();++I){
        const auto& Row=Incoming[I];
        FFetchWay Item;
        // A profiled group is inseparable. Only the primary survey or
        // the full tunnel handover may introduce one, never a loose fragment.
        if(!Item.Read(Row)||Row->AsObject()->HasField(TEXT("tunnelGroup")))continue;
        const auto& Span=Item.Span;
        const auto D=(Span.B-Span.A)/Span.Length;
        int32 Exact=INDEX_NONE;
        TArray<FVector2D,TInlineAllocator<8>> Blocks;
        Walk(Span,[&](FIntPoint Cell){
            for(int32 X=-1;X<=1&&Exact<0;++X)for(int32 Y=-1;Y<=1&&Exact<0;++Y){
                const auto* Local=Cells.Find(Cell+FIntPoint(X,Y));
                if(!Local)continue;
                for(int32 K:*Local){
                    if(Visited[K]==I)continue;
                    Visited[K]=I;
                    const auto& Old=Ways[K];const auto& S=Old.Span;
                    if(Old.Underground!=Item.Underground){
                        if(S.Deck||S.NonMotor||Span.Deck||Span.NonMotor)continue;
                        const double T=FMath::Min(54.,Span.Length*.15);
                        if(((Span.A-S.A).Size()<=T&&(Span.B-S.B).Size()<=T)||
                           ((Span.A-S.B).Size()<=T&&(Span.B-S.A).Size()<=T)){Exact=K;break;}
                        // A single long, surface-only preview can cover several
                        // sections of a later tunnel. Compare its covered
                        // intervals without joining the two graph levels.
                        if(!Old.Underground||Final)continue;
                    }else{
                        const FPhysicalWay A(Span,0,0),B(S,0,0);
                        if(A.Layer!=B.Layer)continue;
                        if(A.Coincides(B)){Exact=K;break;}
                    }
                    if(S.Deck||S.Steps||Span.Length<82.||S.Length<82.||FMath::Abs((S.B-S.A)|D)<S.Length*.993)continue;
                    const double U=(S.A-Span.A)|D,V=(S.B-Span.A)|D;
                    const double L=FMath::Max(0.,FMath::Min(U,V)),R=FMath::Min(Span.Length,FMath::Max(U,V));
                    if(R<=L)continue;
                    auto Offset=[&](double At){
                        return (Span.A+D*At-FMath::Lerp(S.A,S.B,(At-U)/(V-U))).Size();
                    };
                    if(Offset(L)<=38.&&Offset(R)<=38.)Blocks.Add({L,R});
                }
            }
        });
        if(Exact>=0){
            auto& Prior=Ways[Exact];
            if(Final&&Item.Quality>Prior.Quality){
                MergeMetadata(*Row->AsObject(),*Combined[Exact]->AsObject());
                Combined[Exact]=Row;Prior=Item;Changed=true;
            }
            continue;
        }
        if(!Blocks.IsEmpty()){
            Blocks.Sort([](FVector2D A,FVector2D B){return A.X<B.X;});
            double Reach=0.;
            for(const auto& Range:Blocks){
                if(Range.X>Reach+26.)break;
                Reach=FMath::Max(Reach,Range.Y);
            }
            if(Reach>=Span.Length-26.)continue;
        }
        if(Combined.Num()>=20000)continue;
        Combined.Add(Row);Register(Item);Changed=true;
    }
    return Changed;
}
} // namespace NRTransportInput
