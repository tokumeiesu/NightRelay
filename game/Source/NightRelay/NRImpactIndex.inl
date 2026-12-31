// Geometry in a streamed tile is usually stationary for its entire life.
// Store one reference per occupied bucket at the finest affordable level.
// This leaves wide facade batches in a coarser index without expanding
// them into thousands of small cells. The exact test still uses the mesh.
using FPartKey=TWeakObjectPtr<UPrimitiveComponent>;
struct FCells {
    FIntPoint First=FIntPoint::ZeroValue,Last=FIntPoint::ZeroValue;
    int32 Level=-1;
    static constexpr double Step(int32 L){return L==0?1400.:L==1?8400.:50400.;}
    static FIntPoint Id(FVector V,int32 L){
        const double Unit=Step(L);
        return FIntPoint(FMath::FloorToInt(V.X/Unit),FMath::FloorToInt(V.Y/Unit));
    }
    FCells()=default;
    explicit FCells(const FBox& Box){
        if(!Box.IsValid||Box.Min.ContainsNaN()||Box.Max.ContainsNaN())return;
        for(int32 L=0;L<3;L++){
            First=Id(Box.Min,L);Last=Id(Box.Max,L);
            if(Last.X-First.X<=3&&Last.Y-First.Y<=3){Level=L;return;}
        }
    }
    bool operator==(const FCells& B)const{return Level==B.Level&&First==B.First&&Last==B.Last;}
    template<typename F> void Each(F Fn)const{
        if(Level<0)return;
        for(int32 U=First.X;U<=Last.X;U++)for(int32 V=First.Y;V<=Last.Y;V++)Fn(FIntPoint(U,V));
    }
};
template<class K> struct TImpactGrid {
    TMap<FIntPoint,TArray<K>> Tiles[3];
    TArray<K> Broad;
    void Add(K Key,const FCells& B){
        if(B.Level<0){Broad.Add(Key);return;}
        B.Each([&](FIntPoint Cell){Tiles[B.Level].FindOrAdd(Cell).Add(Key);});
    }
    void Remove(K Key,const FCells& B){
        if(B.Level<0){Broad.RemoveSingleSwap(Key,EAllowShrinking::No);return;}
        B.Each([&](FIntPoint Cell){
            auto& Layer=Tiles[B.Level];
            if(auto* Row=Layer.Find(Cell)){
                Row->RemoveSingleSwap(Key,EAllowShrinking::No);
                if(Row->IsEmpty())Layer.Remove(Cell);
            }
        });
    }
    template<class Fn> void Visit(FVector Start,FVector End,double Pad,Fn Take)const{
        if(Start.ContainsNaN()||End.ContainsNaN())return;
        const auto Lo=Start.ComponentMin(End)-FVector(Pad),Hi=Start.ComponentMax(End)+FVector(Pad);
        for(const auto& Key:Broad)Take(Key);
        for(int32 L=0;L<3;L++){
            const auto& Layer=Tiles[L];if(Layer.IsEmpty())continue;
            const auto A=FCells::Id(Lo,L),B=FCells::Id(Hi,L);
            auto Read=[&](FIntPoint P){if(const auto* Row=Layer.Find(P))for(const auto& Item:*Row)Take(Item);};
            if(B.X-A.X<9||B.Y-A.Y<9||Pad>0.){
                for(int32 X=A.X;X<=B.X;X++)for(int32 Y=A.Y;Y<=B.Y;Y++)Read(FIntPoint(X,Y));
            }else{
                // Clip a long shot into short runs, never a huge square of cells.
                const int32 Runs=FMath::Max(B.X-A.X,B.Y-A.Y)+1;
                auto From=FCells::Id(Start,L);
                for(int32 J=1;J<=Runs;++J){
                    const auto To=FCells::Id(FMath::Lerp(Start,End,double(J)/Runs),L);
                    for(int32 X=FMath::Min(From.X,To.X);X<=FMath::Max(From.X,To.X);X++)
                        for(int32 Y=FMath::Min(From.Y,To.Y);Y<=FMath::Max(From.Y,To.Y);Y++)Read(FIntPoint(X,Y));
                    From=To;
                }
            }
        }
    }
};
struct FImpactCandidates {
    TArray<FPartKey,TInlineAllocator<24>> Parts;
    TArray<int32,TInlineAllocator<48>> Plants;
};
