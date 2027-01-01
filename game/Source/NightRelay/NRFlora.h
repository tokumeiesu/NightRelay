#pragma once
#include "CoreMinimal.h"
class AActor;
class UWorld;
class UMaterialInterface;

// Scene units are cm, the local file uses a 100 cm normalised envelope.
enum class ENRPlant:uint8 {
    Abelia,Acer,Agave,Allium,Alnus,Ammophila,Campsis,Cistus,Cynodon,Cyperus,Digitaria,Lolium,Ophiopogon,Setaria,Zoysia
};
struct FNRSeed {
    FVector3f Base,Size;float Yaw;
    ENRPlant Species;
    uint8 Variant;
};
struct FNRPlanting {
    TArray<FNRSeed> Items;
    void Add(ENRPlant Species,FVector P,double Width,double Depth,double Height,double Yaw,uint32 Key){
        if(P.ContainsNaN()||Width<1.||Depth<1.||Height<1.||Items.Num()>=28000)return;
        Items.Add({FVector3f(P),FVector3f(float(Width),float(Depth),float(Height)),float(Yaw),Species,uint8((Key>>4)&1u)});
    }
    void Tree(FVector P,double Height,double Width,uint32 Key){
        const double Ratio=double((Key>>12)%17u)*.01+.92;
        Add((Key%11u)<6u?ENRPlant::Acer:ENRPlant::Alnus,P-FVector(0,0,7.),Width,Width*Ratio,Height,Key%360,Key);
    }
    void Hedge(FVector A,FVector B,double Width,double Height,uint32 Hash){
        const double Len=FVector::Dist2D(A,B);
        const int32 Count=FMath::Clamp(FMath::CeilToInt(Len/FMath::Clamp(Width*1.06,54.,116.)),1,24);
        const double Yaw=(B-A).Rotation().Yaw;
        for(int32 K=0;K<Count;K++){
            const uint32 Key=HashCombineFast(Hash,uint32(K));
            const auto P=FMath::Lerp(A,B,(K+.5)/Count)-FVector(0,0,4.);
            Add(Key%13u==0?ENRPlant::Cistus:ENRPlant::Abelia,P,FMath::Max(39.,1.39*Len/Count),
                Width,Height*(.98+(Key%103u)*.001),Yaw+(Key%2u?180.:0.),Key);
        }
    }
};
struct FNRPlantLease {};
struct FNRFloraScene {
    struct FImpl;
    TSharedPtr<FImpl> State;
    ~FNRFloraScene();
    void Clear();
    void Submit(AActor* Owner,FNRPlanting&& Batch,const TSharedPtr<FNRPlantLease>& Token={});
    void Pump(UWorld* World,FVector Viewer);
};
