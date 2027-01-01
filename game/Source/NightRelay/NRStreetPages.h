#pragma once
#include "CoreMinimal.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "NRSHA256.h"

namespace NRStreetPages {
inline bool IsDigest(const FString& S){
    if(S.Len()!=64)return false;
    for(TCHAR C:S)if(!((C>=TEXT('0')&&C<=TEXT('9'))||(C>=TEXT('a')&&C<=TEXT('f'))))return false;
    return true;
}
inline TSharedPtr<FJsonObject> SignedDoc(const FString& File,const FString& Digest,int64 Cap=640*1024){
    if(!IsDigest(Digest))return {};
    auto& FS=IFileManager::Get();const int64 N=FS.FileSize(*File);
    if(N<=0||N>Cap)return {};
    TArray<uint8> B;if(!FFileHelper::LoadFileToArray(B,*File)||B.Num()!=N||
        !NRSHA256::Matches(NRSHA256::Hash(B.GetData(),std::size_t(B.Num())),*Digest,Digest.Len()))return {};
    FString Text;FFileHelper::BufferToString(Text,B.GetData(),B.Num());
    TSharedPtr<FJsonObject> O;if(!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),O)||!O.IsValid())return {};
    return O;
}
inline bool IsNear(const TArray<TSharedPtr<FJsonValue>>& Box,FVector2D Geo,double Metres){
    if(Box.Num()!=4)return false;
    double LL[4]={};for(int I=0;I<4;++I)if(!Box[I].IsValid()||!Box[I]->TryGetNumber(LL[I])||!FMath::IsFinite(LL[I]))return false;
    if(LL[0]>LL[2]||LL[1]>LL[3]||LL[2]-LL[0]>.03||LL[3]-LL[1]>.03)return false;
    const double Centre=(LL[0]+LL[2])*.5;
    const double Lon=Geo.Y+360.*FMath::RoundToDouble((Centre-Geo.Y)/360.);
    const double N=(FMath::Clamp(Geo.X,LL[1],LL[3])-Geo.X)*111195.;
    const double E=(FMath::Clamp(Lon,LL[0],LL[2])-Lon)*111195.*FMath::Cos(FMath::DegreesToRadians(Geo.X));
    return N*N+E*E<=Metres*Metres;
}
inline bool Select(const FString& Manifest,const TSharedPtr<FJsonObject>& Root,const FString& Kind,FIntPoint Tile,
                   FVector2D Geo,double Range,TArray<TSharedPtr<FJsonValue>>& Rows,bool* CompleteRail=nullptr){
    const TSharedPtr<FJsonObject>* Spatial=nullptr;const TArray<TSharedPtr<FJsonValue>>* Pages=nullptr;double Revision=0.;
    if(!Root->TryGetObjectField(TEXT("spatial"),Spatial)||!Spatial||!Spatial->IsValid()||
        !(*Spatial)->TryGetNumberField(TEXT("version"),Revision)||Revision!=1.||
        !(*Spatial)->TryGetArrayField(TEXT("pages"),Pages)||!Pages)return false;
    Rows.Reset();
    TSet<FString> RailKeys;
    bool UseIndex=false;
    if(CompleteRail){
        *CompleteRail=true;
        const TArray<TSharedPtr<FJsonValue>>* Hints=nullptr;
        double IndexVersion=0.;
        if((*Spatial)->TryGetNumberField(TEXT("railIndex"),IndexVersion)&&IndexVersion==2.&&
           (*Spatial)->TryGetArrayField(TEXT("railPages"),Hints)&&Hints&&Hints->Num()<=Pages->Num()){
            UseIndex=true;
            for(const auto& U:*Hints){
                FString H;
                if(!U||!U->TryGetString(H)||!IsDigest(H)){UseIndex=false;break;}
                RailKeys.Add(H);
            }
        }
    }
    for(const auto& Page:*Pages){
        const TArray<TSharedPtr<FJsonValue>>* Entry=nullptr,* Box=nullptr;FString Type,Hash;double Length=0.;
        if(!Page.IsValid()||!Page->TryGetArray(Entry)||!Entry||Entry->Num()!=4||
            !(*Entry)[0]->TryGetString(Type)||Type!=Kind||!(*Entry)[1]->TryGetArray(Box)||!Box||
            !IsNear(*Box,Geo,Range)||!(*Entry)[2]->TryGetString(Hash)||!IsDigest(Hash)||
            !(*Entry)[3]->TryGetNumber(Length)||Length<1||Length>384||Length!=FMath::FloorToDouble(Length))continue;
        if(UseIndex&&!RailKeys.Contains(Hash))continue;
        const auto O=SignedDoc(FPaths::Combine(Manifest+TEXT(".pages"),Hash+TEXT(".json")),Hash);
        const TSharedPtr<FJsonObject>* Key=nullptr;const TArray<TSharedPtr<FJsonValue>>* Buffer=nullptr;
        double X=-1.,Y=-1.,Z=0.,Schema=0.;FString Subkind;
        if(!O||!O->TryGetNumberField(TEXT("schema"),Schema)||Schema!=1.||!O->TryGetStringField(TEXT("kind"),Subkind)||Subkind!=Kind||
            !O->TryGetObjectField(TEXT("tile"),Key)||!Key||!Key->IsValid()||
            !(*Key)->TryGetNumberField(TEXT("x"),X)||X!=Tile.X||!(*Key)->TryGetNumberField(TEXT("y"),Y)||Y!=Tile.Y||
            !(*Key)->TryGetNumberField(TEXT("z"),Z)||Z!=14.||
            !O->TryGetArrayField(TEXT("rows"),Buffer)||!Buffer||Buffer->Num()!=int32(Length)){
            if(CompleteRail)*CompleteRail=false;
            continue;
        }
        Rows.Append(*Buffer);
    }
    return true;
}
}
