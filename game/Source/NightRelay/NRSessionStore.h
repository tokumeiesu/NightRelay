#pragma once
#include "Kismet/KismetSystemLibrary.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "InputCoreTypes.h"
#include "NRAvatar.h"
namespace NRSession {
inline FString ProfileFile(const TCHAR* Name){
    const FString Folder=FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_SAVE_DIR"));
    return FPaths::Combine(Folder.IsEmpty()?FPaths::Combine(FPaths::ProjectSavedDir(),TEXT("SaveGames")):Folder,Name);
}
inline bool SaveObject(const TCHAR* File,TSharedRef<FJsonObject> Root){
    const auto Path=ProfileFile(File),Temp=Path+TEXT(".tmp");
    IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path),true);
    FString Text;
    const auto Writer=TJsonWriterFactory<>::Create(&Text);
    if(!FJsonSerializer::Serialize(Root,Writer)||!FFileHelper::SaveStringToFile(Text,*Temp,FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))return false;
    return IFileManager::Get().Move(*Path,*Temp,true,false);
}
inline TSharedPtr<FJsonObject> ReadObject(const TCHAR* File,int32 Max=131072){
    const auto Path=ProfileFile(File);const int64 Size=IFileManager::Get().FileSize(*Path);
    if(Size<=0||Size>Max)return {};
    FString Text;TSharedPtr<FJsonObject> Root;
    if(!FFileHelper::LoadFileToString(Text,*Path)||!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),Root))return {};
    return Root;
}
inline int32 ReadChoice(const TSharedPtr<FJsonObject>& Row,const TCHAR* Key,int32 Upper){
    double D=0.;
    return Row&&Row->TryGetNumberField(Key,D)&&FMath::IsFinite(D)&&D>=0&&D<=Upper&&D==double(int32(D))?int32(D):0;
}
inline int32 ActiveSlot(){return ReadChoice(ReadObject(TEXT("session-slot-v2.json"),1024),TEXT("slot"),3);}
inline FString SlotFile(const TCHAR* Name,int32 Slot){
    return Slot==0?FString(Name):FString::Printf(TEXT("slot-%d-%s"),Slot,Name);
}
inline constexpr int32 AutoSaveIntervals[]={0,15,30,60,120,300,600};
inline constexpr int32 AutoSaveCount=UE_ARRAY_COUNT(AutoSaveIntervals);
inline FString AutoSaveFile(int32 Slot){return SlotFile(TEXT("autosave-v1.json"),Slot);}
inline int32 ReadAutoSaveChoice(int32 Slot){
    const auto Root=ReadObject(*AutoSaveFile(Slot),1024);
    double N=0.;
    if(Root&&Root->TryGetNumberField(TEXT("choice"),N)&&FMath::IsFinite(N)&&
       N>=0.&&N<AutoSaveCount&&N==std::floor(N))return int32(N);
    return 3;
}
inline int32 AutoSaveSeconds(int32 Slot){return AutoSaveIntervals[ReadAutoSaveChoice(Slot)];}
inline bool SetAutoSaveChoice(int32 Slot,int32 Choice){
    if(Choice<0||Choice>=AutoSaveCount)return false;
    auto Root=MakeShared<FJsonObject>();Root->SetNumberField(TEXT("choice"),Choice);
    return SaveObject(*AutoSaveFile(Slot),Root);
}
inline FString AppearanceFile(int32 Slot){return SlotFile(TEXT("appearance-v2.json"),Slot);}
inline bool UsedSlot(int32 Slot){
    const auto MetadataName=SlotFile(TEXT("startup-profile-v1.json"),Slot);
    const auto Metadata=ReadObject(*MetadataName,2048);bool Deleted=false;
    if(Metadata&&Metadata->TryGetBoolField(TEXT("deleted"),Deleted)&&Deleted)return false;
    // Do not fabricate a fake "既存プレイヤー" slot on first launch when no files exist.
    if(Metadata&&!Deleted)return true;
    for(const auto& File:{AppearanceFile(Slot),SlotFile(TEXT("NightRelay-state-v1.json"),Slot),SlotFile(TEXT("NightRelay-life-v1.json"),Slot)})
        if(IFileManager::Get().FileExists(*ProfileFile(*File)))return true;
    return false;
}
inline bool SelectSlot(int32 Slot){
    auto Row=MakeShared<FJsonObject>();Row->SetNumberField(TEXT("slot"),Slot);
    return SaveObject(TEXT("session-slot-v2.json"),Row);
}
inline FNRFaceShape ReadFace(const TSharedPtr<FJsonObject>& Row){
    FNRFaceShape F;F.Model=ReadChoice(Row,TEXT("face"),FNRFaceShape::Models-1);
    const TArray<TSharedPtr<FJsonValue>>* Values=nullptr;
    if(Row&&Row->TryGetArrayField(TEXT("gnm"),Values)&&Values){
        for(int32 K=0;K<FNRFaceShape::Channels&&K<Values->Num();K++){
            double V=0.;
            if((*Values)[K]&&(*Values)[K]->TryGetNumber(V)&&FMath::IsFinite(V))
                F.Value[K]=FMath::RoundToInt(FMath::Clamp(V,-10.,10.));
        }
    }
    if(Row&&Row->TryGetArrayField(TEXT("studio1"),Values)&&Values){
        for(int32 I=0;I<FNRGenome::Count&&I<Values->Num();I++){
            double V=0.;
            if((*Values)[I]&&(*Values)[I]->TryGetNumber(V))F.Genome.Put(I,float(V));
        }
    }
    return F;
}
inline bool PutAppearance(int32 Slot,int32 Face,int32 Outfit,int32 Height=2,int32 Build=2,int32 Skin=1,int32 Hair=0,int32 Cloth=0,const FNRFaceShape* Shape=nullptr){
    auto Row=MakeShared<FJsonObject>();
    Row->SetNumberField(TEXT("face"),FMath::Clamp(Shape?Shape->Model:Face,0,FNRFaceShape::Models-1));
    if(Shape){
        TArray<TSharedPtr<FJsonValue>> Values;
        for(int32 V:Shape->Value)Values.Add(MakeShared<FJsonValueNumber>(FMath::Clamp(V,-10,10)));
        Row->SetArrayField(TEXT("gnm"),Values);
        Values.Reset(FNRGenome::Count);
        for(float V:Shape->Genome.X)Values.Add(MakeShared<FJsonValueNumber>(FMath::RoundToInt(V*1000.f)*.001));
        Row->SetArrayField(TEXT("studio1"),Values);
    }
    Row->SetNumberField(TEXT("outfit"),Outfit);
    Row->SetNumberField(TEXT("height"),FMath::Clamp(Height,0,4));
    Row->SetNumberField(TEXT("build"),FMath::Clamp(Build,0,4));
    Row->SetNumberField(TEXT("skin"),FMath::Clamp(Skin,0,3));
    Row->SetNumberField(TEXT("hair"),FMath::Clamp(Hair,0,4));
    Row->SetNumberField(TEXT("cloth"),FMath::Clamp(Cloth,0,4));
    const auto File=AppearanceFile(Slot);return SaveObject(*File,Row);
}
}
