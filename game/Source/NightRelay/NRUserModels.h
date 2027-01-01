#pragma once

#include "CoreMinimal.h"
#include "AssetRegistry/AssetData.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Dom/JsonObject.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

// Unified, packaged-build-safe discovery for imported Sketchfab user models.
// Checks:
//   1. Content/NightRelayGenerated/UserModelsManifest/manifest.json (staged NonUFS)
//   2. Content/NightRelayGenerated/UserModels/manifest.json (Editor/legacy)
//   3. Cooked AssetRegistry scan under /Game/NightRelayGenerated/UserModels/<Folder>
// Stores only asset path strings (never raw UObject pointers across OpenLevel).
namespace NRUserModels {

struct FModelInfo {
    bool bFound = false;
    FString Source;
    TArray<FString> StaticMeshes;
    TArray<FString> SkeletalMeshes;
    TArray<FString> Animations;
};

inline TMap<FString, FModelInfo>& ManifestCache() {
    static TMap<FString, FModelInfo> Cache;
    return Cache;
}

inline void LoadManifestIfNeeded() {
    static bool bLoaded = false;
    if (bLoaded) return;
    bLoaded = true;

    const FString Candidates[] = {
        FPaths::Combine(FPaths::ProjectContentDir(), TEXT("NightRelayGenerated/UserModelsManifest/manifest.json")),
        FPaths::Combine(FPaths::ProjectContentDir(), TEXT("NightRelayGenerated/UserModels/manifest.json")),
    };
    for (const FString& Path : Candidates) {
        FString JsonText;
        TSharedPtr<FJsonObject> Root;
        if (!FFileHelper::LoadFileToString(JsonText, *Path) ||
            !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(JsonText), Root) || !Root.IsValid()) {
            continue;
        }
        const TSharedPtr<FJsonObject>* ModelsObj = nullptr;
        if (!Root->TryGetObjectField(TEXT("models"), ModelsObj) || !ModelsObj || !ModelsObj->IsValid()) continue;

        for (const auto& Pair : (*ModelsObj)->Values) {
            const TSharedPtr<FJsonObject>* Obj = nullptr;
            if (!Pair.Value.IsValid() || !Pair.Value->TryGetObject(Obj) || !Obj || !Obj->IsValid()) continue;
            FModelInfo Info;
            Info.bFound = true;
            Info.Source = Path;
            auto ReadArr = [&](const TCHAR* Field, TArray<FString>& Out) {
                const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
                if (!(*Obj)->TryGetArrayField(Field, Arr) || !Arr) return;
                for (const auto& V : *Arr) {
                    FString S;
                    if (V.IsValid() && V->TryGetString(S) && !S.IsEmpty()) Out.Add(S);
                }
            };
            ReadArr(TEXT("staticMeshes"), Info.StaticMeshes);
            ReadArr(TEXT("skeletalMeshes"), Info.SkeletalMeshes);
            ReadArr(TEXT("animations"), Info.Animations);
            if (!Info.StaticMeshes.IsEmpty() || !Info.SkeletalMeshes.IsEmpty()) {
                ManifestCache().Add(FString(*Pair.Key), MoveTemp(Info));
            }
        }
        UE_LOG(LogTemp, Display, TEXT("NightRelay user models manifest loaded | %d entries from %s"),
            ManifestCache().Num(), *Path);
        return;
    }
    UE_LOG(LogTemp, Display, TEXT("NightRelay user models manifest not on disk; using cooked AssetRegistry"));
}

inline FModelInfo Find(const FString& Folder) {
    LoadManifestIfNeeded();
    if (const FModelInfo* Existing = ManifestCache().Find(Folder)) {
        return *Existing;
    }

    FModelInfo Out;
    static TSet<FString> LoggedFolders;
    if (FModuleManager::Get().IsModuleLoaded(TEXT("AssetRegistry")) ||
        FModuleManager::Get().LoadModulePtr<FAssetRegistryModule>(TEXT("AssetRegistry")) != nullptr) {
        FAssetRegistryModule& ARM = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry"));
        IAssetRegistry& AR = ARM.Get();
        const FString PackagePath = TEXT("/Game/NightRelayGenerated/UserModels/") + Folder;
        TArray<FAssetData> Assets;
        AR.GetAssetsByPath(FName(*PackagePath), Assets, true);
        for (const FAssetData& AD : Assets) {
            const FName ClassName = AD.AssetClassPath.GetAssetName();
            const FString ObjPath = AD.GetSoftObjectPath().ToString();
            if (ClassName == TEXT("StaticMesh")) {
                Out.StaticMeshes.Add(ObjPath);
            } else if (ClassName == TEXT("SkeletalMesh")) {
                Out.SkeletalMeshes.Add(ObjPath);
            } else if (ClassName == TEXT("AnimSequence")) {
                Out.Animations.Add(ObjPath);
            }
        }
        Out.StaticMeshes.Sort();
        Out.SkeletalMeshes.Sort();
        Out.Animations.Sort();
        if (!Out.StaticMeshes.IsEmpty() || !Out.SkeletalMeshes.IsEmpty()) {
            Out.bFound = true;
            Out.Source = TEXT("AssetRegistry");
            ManifestCache().Add(Folder, Out);
        }
    }

    if (!LoggedFolders.Contains(Folder)) {
        LoggedFolders.Add(Folder);
        if (Out.bFound) {
            UE_LOG(LogTemp, Display, TEXT("NightRelay user model found | %s | static=%d skel=%d anim=%d via=%s"),
                *Folder, Out.StaticMeshes.Num(), Out.SkeletalMeshes.Num(), Out.Animations.Num(), *Out.Source);
        } else {
            UE_LOG(LogTemp, Warning, TEXT("NightRelay user model missing | %s"), *Folder);
        }
    }
    return Out;
}

} // namespace NRUserModels
