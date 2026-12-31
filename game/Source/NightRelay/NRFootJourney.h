#pragma once
#include "CoreMinimal.h"

// Only the local final leg uses this grid. Cell samples come from the same
// published street window as the surrounding walkways and vehicle accesses.
// No reference to a live mesh, retail actor or road tile survives a frame.
struct FNRFootSearch {
    struct FNode {
        double Cost=DBL_MAX;
        int32 Prev=INDEX_NONE;
        float Weight=-1.f;
        bool Closed=false;
    };
    struct FQueueItem { double Rank,Cost;int32 Index; };
    struct FEarlier {
        bool operator()(const FQueueItem& A,const FQueueItem& B)const{
            return A.Rank==B.Rank?A.Cost>B.Cost:A.Rank<B.Rank;
        }
    };
    enum class EProgress:uint8 { Searching,Ready,Missing };
    TArray<FNode> Grid;
    TArray<FQueueItem> Open;
    FVector2D Start=FVector2D::ZeroVector,Goal=FVector2D::ZeroVector,Offset=FVector2D::ZeroVector;
    int32 W=0,H=0,Expanded=0;
    uint32 Revision=0;
    double Step=70.,Since=0.;
    bool Live()const{return W>0;}
    void Clear(){W=H=0;Grid.Reset();Open.Reset();}
    FVector2D At(int32 K)const{return Offset+FVector2D(double(K%W)*Step,double(K/W)*Step);}
    bool Begin(FVector2D A,FVector2D B,uint32 Key,double Now){
        Clear();Expanded=0;Revision=Key;Start=A;Goal=B;Since=Now;
        const double Span=(A-B).Size();
        if(!FMath::IsFinite(Span)||Span<170.||Span>21900.)return false;
        Step=Span<7400.?58.:Span<13300.?70.:84.;
        const int32 Border=FMath::CeilToInt(FMath::Clamp(Span*.34,1240.,3370.)/Step);
        const int32 DX=FMath::RoundToInt((B.X-A.X)/Step),DY=FMath::RoundToInt((B.Y-A.Y)/Step);
        const int32 L=Border+FMath::Max(-DX,0),T=Border+FMath::Max(-DY,0);
        Offset=A-FVector2D(L*Step,T*Step);
        W=2*Border+FMath::Abs(DX)+1;H=2*Border+FMath::Abs(DY)+1;
        Grid.SetNum(W*H);
        const int32 First=T*W+L;
        Grid[First].Cost=0.;Grid[First].Weight=1.f;
        Open.HeapPush(FQueueItem{Span,0.,First},FEarlier{});
        return true;
    }
    template<typename Evaluate>
    EProgress Advance(Evaluate&& Sample,TArray<FVector2D>& Out){
        const double Limit=FPlatformTime::Seconds()+.00064;
        auto Weight=[&](int32 I){
            auto& N=Grid[I];
            if(N.Weight<0.f)N.Weight=Sample(At(I));
            return N.Weight;
        };
        const int32 Directions[][2]={{1,0},{0,1},{-1,0},{0,-1},{1,1},{-1,1},{1,-1},{-1,-1}};
        int32 Batch=0;
        while(!Open.IsEmpty()&&Expanded<23000){
            if((++Batch&7)==0&&FPlatformTime::Seconds()>=Limit)return EProgress::Searching;
            FQueueItem Item;Open.HeapPop(Item,FEarlier{},EAllowShrinking::No);
            auto& Prev=Grid[Item.Index];
            if(Prev.Closed||Item.Cost>Prev.Cost)continue;
            Prev.Closed=true;++Expanded;
            const auto P=At(Item.Index);
            if((P-Goal).SizeSquared()<FMath::Square(Step*.82)){
                Out.Reset();
                int32 I=Item.Index,Last=INDEX_NONE;
                while(I!=INDEX_NONE){
                    const int32 Next=Grid[I].Prev;
                    if(Last==INDEX_NONE||Next==INDEX_NONE||I-Next!=Last-I)Out.Add(At(I));
                    Last=I;I=Next;
                }
                for(int32 J=0;J<Out.Num()/2;++J)Swap(Out[J],Out[Out.Num()-1-J]);
                if(Out.Num()>=2)Out.Last()=Goal;
                return Out.Num()>=2?EProgress::Ready:EProgress::Missing;
            }
            const int32 X=Item.Index%W,Y=Item.Index/W;
            for(const auto& D:Directions){
                const int32 U=X+D[0],V=Y+D[1];
                if(U<0||U>=W||V<0||V>=H)continue;
                const int32 Neighbour=V*W+U;
                auto& Next=Grid[Neighbour];
                if(Next.Closed||Weight(Neighbour)<=0.f)continue;
                const bool Diagonal=D[0]!=0&&D[1]!=0;
                if(Diagonal&&(Weight(Y*W+U)<=0.f||Weight(V*W+X)<=0.f))continue;
                const bool Turn=Prev.Prev!=INDEX_NONE&&Item.Index-Prev.Prev!=Neighbour-Item.Index;
                const double Cost=Prev.Cost+Step*(Diagonal?1.41421356:1.)*(Prev.Weight+Next.Weight)*.5+(Turn?26.:0.);
                if(Cost>=Next.Cost)continue;
                Next.Cost=Cost;Next.Prev=Item.Index;
                Open.HeapPush(FQueueItem{Cost+1.078*(At(Neighbour)-Goal).Size(),Cost,Neighbour},FEarlier{});
            }
        }
        return EProgress::Missing;
    }
};

struct FNRShopJourney {
    enum class ELeg:uint8 { None,Approach,Door,Inside,Return,Depart };
    ELeg Leg=ELeg::None;
    FVector2D Door=FVector2D::ZeroVector;
    FString Store;
    bool ViaLot=false;
    double Retry=0.,LastProbe=0.;
    int32 Edge=1;
    uint32 Drawn=0;
    FNRFootSearch Walk;
    bool HasStore()const{return Leg!=ELeg::None;}
    bool Pedestrian()const{return Leg==ELeg::Door||Leg==ELeg::Return;}
    bool Returning()const{return Leg==ELeg::Return;}
    void Change(ELeg Next){
        Leg=Next;Walk.Clear();Drawn=0;Edge=1;Retry=LastProbe=0.;
    }
    void Reset(){Change(ELeg::None);Door=FVector2D::ZeroVector;Store.Reset();ViaLot=false;}
};
