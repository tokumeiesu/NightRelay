#pragma once
#include "CoreMinimal.h"
#include "Dom/JsonObject.h"

namespace NRTransportRail { struct FRoute; }
// Coordinates in storage are lon,lat. Game code uses latitude first.
struct FNRStopLink {
    FString Id,Mode,Origin,Destination,End;
    FVector2D Center=FVector2D::ZeroVector;
    TArray<FVector2D> Path;
    TArray<double> Distance;
    TSharedPtr<const NRTransportRail::FRoute> Profile;
    double Axis=0.,Hand=1.,Width=6.,EndWidth=6.;
    bool ReturnTrip=false,Left=false,Linked=false;
    bool Read(const FJsonObject& Row,const FString& Tag,const FString& Use,const FString& Name,bool LeftSide){
        const TSharedPtr<FJsonObject>* O=nullptr;
        if(!Row.TryGetObjectField(TEXT("stopSite"),O)||!O||!O->IsValid())return false;
        auto Geo=[](const TArray<TSharedPtr<FJsonValue>>& A,FVector2D& Out){
            return A.Num()==2&&A[0].IsValid()&&A[1].IsValid()&&A[0]->TryGetNumber(Out.Y)&&A[1]->TryGetNumber(Out.X)&&
              FMath::IsFinite(Out.X)&&FMath::IsFinite(Out.Y)&&FMath::Abs(Out.Y)<=180.&&FMath::Abs(Out.X)<=85.;
        };
        const TArray<TSharedPtr<FJsonValue>> *P=nullptr,*Line=nullptr;
        if(!(*O)->TryGetArrayField(TEXT("track"),P)||!P||!Geo(*P,Center)||
           !(*O)->TryGetNumberField(TEXT("axis"),Axis)||!FMath::IsFinite(Axis)||Axis<0.||Axis>=360.||
           !(*O)->TryGetNumberField(TEXT("hand"),Hand)||FMath::Abs(Hand)!=1.||
           !(*O)->TryGetNumberField(TEXT("width"),Width)||!FMath::IsFinite(Width)||Width<3.||Width>28.)return false;
        if(Use==TEXT("transit:bus"))Mode=TEXT("bus");
        else if(Use==TEXT("transit:rail"))Mode=TEXT("rail");
        else if(Use==TEXT("transit:tram")||Use==TEXT("transit:lrt"))Mode=TEXT("tram");
        else return false;
        Linked=true;Left=LeftSide;Id=Tag;Origin=Name;
        if(!(*O)->TryGetArrayField(TEXT("path"),Line)||!Line||Line->Num()<2||Line->Num()>220||
           !(*O)->TryGetStringField(TEXT("to"),Destination)||Destination.IsEmpty()||Destination.Len()>60||
           !(*O)->TryGetStringField(TEXT("end"),End)||!End.IsNumeric()||End.Len()>18)return true;
        End=TEXT("osm:n")+End+TEXT(":transit-stop");
        (*O)->TryGetBoolField(TEXT("returnTrip"),ReturnTrip);
        ReturnTrip&=Mode!=TEXT("bus");
        if(!(*O)->TryGetNumberField(TEXT("endWidth"),EndWidth)||!FMath::IsFinite(EndWidth)||EndWidth<3.||EndWidth>28.)EndWidth=Width;
        const double East=111195.*FMath::Cos(FMath::DegreesToRadians(Center.X));
        TArray<FVector2D> Points;TArray<double> Chain;
        double L=0.;
        for(const auto& Value:*Line){
            const TArray<TSharedPtr<FJsonValue>>* Pair=nullptr;FVector2D Q;
            if(!Value.IsValid()||!Value->TryGetArray(Pair)||!Pair||!Geo(*Pair,Q))return true;
            const auto Delta=Q-(Points.IsEmpty()?Center:Points.Last());
            const double Step=FVector2D(Delta.X*111195.,Delta.Y*East).Size();
            if(Points.IsEmpty()?Step>1.:Step<.005||Step>1801.)return true;
            L+=Step;if(L>2450.)return true;
            Points.Add(Q);Chain.Add(L);
        }
        if(L>=50.){Path=MoveTemp(Points);Distance=MoveTemp(Chain);}
        return true;
    }
};
