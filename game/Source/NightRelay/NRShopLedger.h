#pragma once
#include "CoreMinimal.h"
#include "Dom/JsonObject.h"

// This section of the player's local save is applied only after the pawn
// successfully returns to a walkable spot. A streamed shop never owns stock.
struct FNRShopLedger {
    int32 Drinks=0,Meals=0,Credits=100;
    TMap<FString,int32> Goods;
    void Write(FJsonObject& Root)const{
        const auto Bag=MakeShared<FJsonObject>();
        Bag->SetNumberField(TEXT("credits"),Credits);
        Bag->SetNumberField(TEXT("drinks"),Drinks);
        Bag->SetNumberField(TEXT("meals"),Meals);
        const auto Items=MakeShared<FJsonObject>();
        for(const auto& Pair:Goods)if(Pair.Value>0)Items->SetNumberField(Pair.Key,Pair.Value);
        Bag->SetObjectField(TEXT("items"),Items);Root.SetObjectField(TEXT("bag"),Bag);
    }
    static bool Read(const FJsonObject& Root,TOptional<FNRShopLedger>& Result){
        Result.Reset();
        if(!Root.HasField(TEXT("bag")))return true;
        const TSharedPtr<FJsonObject>* Bag=nullptr,*Items=nullptr;
        if(!Root.TryGetObjectField(TEXT("bag"),Bag)||!Bag||!Bag->IsValid()||
           !(*Bag)->TryGetObjectField(TEXT("items"),Items)||!Items||!Items->IsValid()||(*Items)->Values.Num()>64)return false;
        const auto Number=[](const FJsonObject& Source,const FString& Key,int32 Max,int32& Out){
            double V=0.;
            if(!Source.TryGetNumberField(Key,V)||!FMath::IsFinite(V)||V<0.||V>Max||V!=std::floor(V))return false;
            Out=int32(V);return true;
        };
        FNRShopLedger Value;
        if(!Number(**Bag,TEXT("credits"),10000,Value.Credits)||!Number(**Bag,TEXT("drinks"),9,Value.Drinks)||
           !Number(**Bag,TEXT("meals"),9,Value.Meals))return false;
        for(const auto& Pair:(*Items)->Values){
            const FString Key(*Pair.Key);
            int32 Amount=0;
            if(Key.IsEmpty()||Key.Len()>48||Key.Contains(TEXT("\n"))||Key.Contains(TEXT("\r"))||
               !Number(**Items,Key,9,Amount))return false;
            if(Amount)Value.Goods.Add(Key,Amount);
        }
        Result=MoveTemp(Value);return true;
    }
};
struct FNRShopScreen{
    struct FRow{FString Name;int32 Price=0,Count=0,Limit=0;};
    FString Name,Message;
    TArray<FRow,TInlineAllocator<5>> Items;
    int32 Selection=0,Credits=0;
    double Distance=0.;
    bool AtCounter=false;
};
