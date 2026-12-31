#pragma once
#include "CoreMinimal.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace NRRuntimePaths {

inline bool IsHex64(const FString& Value) {
    if (Value.Len() != 64) return false;
    for (const TCHAR C : Value) {
        if (!((C >= '0' && C <= '9') || (C >= 'a' && C <= 'f'))) return false;
    }
    return true;
}

inline void SetIfEmpty(const TCHAR* Key, const FString& Value) {
    if (Value.IsEmpty()) return;
    if (FPlatformMisc::GetEnvironmentVariable(Key).IsEmpty()) {
        FPlatformMisc::SetEnvironmentVar(Key, *Value);
    }
}

inline FString FirstExistingFile(const TArray<FString>& Candidates) {
    for (const FString& P : Candidates) {
        if (FPaths::FileExists(P)) return FPaths::ConvertRelativePathToFull(P);
    }
    return FString();
}

inline FString FirstExistingDir(const TArray<FString>& Candidates) {
    for (const FString& P : Candidates) {
        if (IFileManager::Get().DirectoryExists(*P)) return FPaths::ConvertRelativePathToFull(P);
    }
    return FString();
}

// Resolve bundled runtimes, tools, and user-writable world/save paths when
// launched directly (Steam / EGS / itch.io / Microsoft Store) without Manager.
// Never overrides environment variables already provided by Manager or CLI.
inline void Initialize() {
    TArray<FString> Bases;
    FString Cur = FPaths::ConvertRelativePathToFull(FPaths::LaunchDir());
    for (int32 Depth = 0; Depth < 4 && !Cur.IsEmpty(); ++Depth) {
        if (!Bases.Contains(Cur)) Bases.Add(Cur);
        FString Next = FPaths::ConvertRelativePathToFull(FPaths::Combine(Cur, TEXT("..")));
        FPaths::CollapseRelativeDirectories(Next);
        if (Next == Cur || Next.IsEmpty()) break;
        Cur = Next;
    }

    TArray<FString> NodeCandidates;
    TArray<FString> PythonCandidates;
    TArray<FString> OpenLibsCandidates;
    TArray<FString> OvertureCandidates;
    TArray<FString> ToolsCandidates;
    TArray<FString> DevWorldCandidates;
    TArray<FString> DevSaveCandidates;

    for (const FString& B : Bases) {
        NodeCandidates.Add(FPaths::Combine(B, TEXT("SDK/node/node.exe")));
        NodeCandidates.Add(FPaths::Combine(B, TEXT("node/node.exe")));
        NodeCandidates.Add(FPaths::Combine(B, TEXT("NightRelay/Runtime/node/node.exe")));

        PythonCandidates.Add(FPaths::Combine(B, TEXT("SDK/Overture/Scripts/python.exe")));
        PythonCandidates.Add(FPaths::Combine(B, TEXT("python/python.exe")));
        PythonCandidates.Add(FPaths::Combine(B, TEXT("NightRelay/Runtime/python/python.exe")));

        OpenLibsCandidates.Add(FPaths::Combine(B, TEXT("SDK/OpenEarth479/python")));
        OpenLibsCandidates.Add(FPaths::Combine(B, TEXT("python-libs")));
        OpenLibsCandidates.Add(FPaths::Combine(B, TEXT("NightRelay/Runtime/python-libs")));

        OvertureCandidates.Add(FPaths::Combine(B, TEXT("SDK/Overture/Scripts/overturemaps.exe")));
        OvertureCandidates.Add(FPaths::Combine(B, TEXT("python/Scripts/overturemaps.exe")));

        ToolsCandidates.Add(FPaths::Combine(B, TEXT("tools")));
        ToolsCandidates.Add(FPaths::Combine(B, TEXT("NightRelay/tools")));
        ToolsCandidates.Add(FPaths::Combine(B, TEXT("game/tools")));

        const FString ActiveFile = FPaths::Combine(B, TEXT("active.json"));
        if (FPaths::FileExists(ActiveFile)) {
            FString JsonText;
            TSharedPtr<FJsonObject> ActiveObj;
            if (FFileHelper::LoadFileToString(JsonText, *ActiveFile) &&
                FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(JsonText), ActiveObj) &&
                ActiveObj.IsValid()) {
                FString Id;
                if (ActiveObj->TryGetStringField(TEXT("id"), Id) && IsHex64(Id)) {
                    ToolsCandidates.Add(FPaths::Combine(B, TEXT("History/Versions"), Id, TEXT("game/tools")));
                }
            }
        }

        DevWorldCandidates.Add(FPaths::Combine(B, TEXT("Data/World")));
        DevSaveCandidates.Add(FPaths::Combine(B, TEXT("Data/SaveGames")));
    }

    const FString NodeExe = FirstExistingFile(NodeCandidates);
    const FString PythonExe = FirstExistingFile(PythonCandidates);
    const FString OpenLibs = FirstExistingDir(OpenLibsCandidates);
    const FString OvertureExe = FirstExistingFile(OvertureCandidates);

    FString ToolsDir;
    for (const FString& Dir : ToolsCandidates) {
        if (FPaths::FileExists(FPaths::Combine(Dir, TEXT("runtime-map.mjs")))) {
            ToolsDir = FPaths::ConvertRelativePathToFull(Dir);
            break;
        }
    }

    FString WorldDir = FirstExistingDir(DevWorldCandidates);
    FString SaveDir = FirstExistingDir(DevSaveCandidates);
    if (WorldDir.IsEmpty() || SaveDir.IsEmpty()) {
        FString LocalRoot = FPlatformMisc::GetEnvironmentVariable(TEXT("LOCALAPPDATA"));
        if (LocalRoot.IsEmpty()) {
            LocalRoot = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir());
        } else {
            LocalRoot = FPaths::Combine(LocalRoot, TEXT("NightRelay"));
        }
        if (WorldDir.IsEmpty()) {
            WorldDir = FPaths::Combine(LocalRoot, TEXT("World"));
            IFileManager::Get().MakeDirectory(*WorldDir, true);
            IFileManager::Get().MakeDirectory(*FPaths::Combine(WorldDir, TEXT("transit")), true);
        }
        if (SaveDir.IsEmpty()) {
            SaveDir = FPaths::Combine(LocalRoot, TEXT("SaveGames"));
            IFileManager::Get().MakeDirectory(*SaveDir, true);
        }
    }

    SetIfEmpty(TEXT("NIGHTRELAY_NODE"), NodeExe);
    SetIfEmpty(TEXT("NIGHTRELAY_GEO_PYTHON"), PythonExe);
    SetIfEmpty(TEXT("NIGHTRELAY_OPEN_LIBS"), OpenLibs);
    SetIfEmpty(TEXT("NIGHTRELAY_OVERTURE_CLI"), OvertureExe);
    if (!ToolsDir.IsEmpty()) {
        SetIfEmpty(TEXT("NIGHTRELAY_MAP_WORKER"), FPaths::Combine(ToolsDir, TEXT("runtime-map.mjs")));
        SetIfEmpty(TEXT("NIGHTRELAY_TRANSIT_WORKER"), FPaths::Combine(ToolsDir, TEXT("transit-data.py")));
        SetIfEmpty(TEXT("NIGHTRELAY_ATLAS_WORKER"), FPaths::Combine(ToolsDir, TEXT("map-atlas.mjs")));
    }
    SetIfEmpty(TEXT("NIGHTRELAY_WORLD_DIR"), WorldDir);
    SetIfEmpty(TEXT("NIGHTRELAY_SAVE_DIR"), SaveDir);
    SetIfEmpty(TEXT("NIGHTRELAY_NONCOMMERCIAL"), TEXT("0"));
    SetIfEmpty(TEXT("NIGHTRELAY_CACHE_MAX_GB"), TEXT("16"));

    UE_LOG(LogTemp, Display,
        TEXT("NightRelay runtime paths | node=%d py=%d libs=%d tools=%d world=%s"),
        !FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_NODE")).IsEmpty() ? 1 : 0,
        !FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_GEO_PYTHON")).IsEmpty() ? 1 : 0,
        !FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_OPEN_LIBS")).IsEmpty() ? 1 : 0,
        !FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_MAP_WORKER")).IsEmpty() ? 1 : 0,
        *FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_WORLD_DIR")));
}

} // namespace NRRuntimePaths
