#pragma once
#include "CoreMinimal.h"
#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "Misc/DateTime.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "NREconomy.h"
#include "NRGameModeInternal.h"
#include "NRSessionStore.h"
#include "NRSHA256.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

// Declarative, sandboxed Story MOD (.nrstory / Data/Stories/<modId>/) loader.
// Keeps open-world base and story/assets/cast/entities cleanly decoupled.
namespace NRStoryMod {

struct FAnchorDef {
    FString Id;
    FString Label;
    FString Kind;       // safehouse / bureau / clue / district / anomaly_zone / hub
    double Lat = 0.0;
    double Lon = 0.0;
    double AltOffsetM = 0.0;
    double YawDeg = 0.0;
    double RadiusM = 35.0;
    FString EventId;    // Dialogue ID or event trigger ID
    FString ChapterId;
    FString ModelRel;   // Optional assets/*.glb path validated inside pack root
    bool bRepeatable = false;
};

struct FCharacterDef {
    FString Id;
    FString Name;
    FString Role;
    FString Bio;
    FString Element;
    FString AbilityName;
    bool bPlayable = false;
};

struct FHabitatRule {
    FString Label;
    double CenterLat = 0.0;
    double CenterLon = 0.0;
    double RadiusKm = 0.0; // >0 = circle check
    bool bHasBox = false;
    double LatMin = -90.0, LatMax = 90.0, LonMin = -180.0, LonMax = 180.0;
    FString TimeOfDay = TEXT("any"); // any | day | night
};

struct FEntityDef {
    FString Id;
    FString Name;
    FString Element;
    FString CaptureMode; // weaken / commune / both
    FString RideType;    // none / ground / climb / water / fly
    FString WorkRole;
    FString CombatRole;
    FString Summary;
    FString RegionLabel = TEXT("全域");
    TArray<FHabitatRule> Habitats; // Empty = global fallback for legacy MODs
};

struct FChoiceDef {
    FString Label;
    FString NextDialogue;
    FString CompleteQuest;
    FString SetChapter;
    FString SetObjective;
    TArray<FString> SetFlags;
    int64 AddCash = 0;
    int32 AddBp = 0;
    FString ToastMsg;
};

struct FDialogueDef {
    FString Id;
    FString Speaker;
    FString Text;
    TArray<FChoiceDef> Choices;
};

struct FObjectiveDef {
    FString Id;
    FString Text;
    FString AnchorId;
};

struct FChapterDef {
    FString Id;
    FString ActLabel;
    FString Title;
    FString Summary;
    FString NextChapter;
    TArray<FObjectiveDef> Objectives;
};

struct FModPack {
    FString ModId;
    FString Title;
    FString Version;
    FString Author;
    FString License;
    FString Description;
    FString EconomyPolicy = TEXT("standard"); // standard | sandbox
    FString RootDir;
    FString PackageHash; // SHA-256 hex over sorted JSON definitions
    bool bValid = false;
    FString ErrorReason;
    FString EntryChapter;
    FString EntryDialogue;
    double StartLat = 35.7061;
    double StartLon = 139.6658;
    TArray<FString> RecommendedRegions;
    TArray<FAnchorDef> Anchors;
    TArray<FCharacterDef> Characters;
    TArray<FEntityDef> Entities;
    TArray<FChapterDef> Chapters;
    TMap<FString, FDialogueDef> Dialogues;
};

struct FProgress {
    FString ActiveChapterId;
    FString ActiveObjectiveId;
    FString ActiveDialogueId;
    TSet<FString> Flags;
    TSet<FString> CompletedQuests;
    TSet<FString> VisitedAnchors;
    // Reserved for Phase S2 (party) & Phase S3 (anomaly capture)
    TArray<FString> PartyIds;
    TArray<FString> CapturedEntities;
};

struct FRuntime {
    bool bScanned = false;
    int32 LoadedSlot = -1;
    TArray<FModPack> Mods;
    int32 ActiveIndex = INDEX_NONE;
    FProgress Progress;
    double NextAnchorPoll = 0.0;
    FString NearbyAnchorId;
    FString NearbyAnchorLabel;
    double NearbyAnchorDistM = -1.0;
    bool bDirty = false;
};

inline FRuntime& Get() {
    static FRuntime Instance;
    return Instance;
}

inline const FModPack* ActiveMod() {
    const auto& R = Get();
    return R.Mods.IsValidIndex(R.ActiveIndex) ? &R.Mods[R.ActiveIndex] : nullptr;
}

inline bool IsSafeId(const FString& S) {
    if (S.IsEmpty() || S.Len() > 64) return false;
    for (TCHAR Ch : S) {
        const bool Ok = (Ch >= 'a' && Ch <= 'z') || (Ch >= 'A' && Ch <= 'Z') ||
                        (Ch >= '0' && Ch <= '9') || Ch == '-' || Ch == '_';
        if (!Ok) return false;
    }
    return true;
}

inline bool IsSafeRelPath(const FString& Rel) {
    if (Rel.IsEmpty() || Rel.Len() > 200) return false;
    if (Rel.StartsWith(TEXT("/")) || Rel.StartsWith(TEXT("\\")) || Rel.Contains(TEXT(":"))) return false;
    if (Rel.Contains(TEXT(".."))) return false;
    return true;
}

inline bool ContainsForbiddenExt(const FString& DirPath) {
    static const TCHAR* BadExts[] = {
        TEXT(".dll"), TEXT(".exe"), TEXT(".bat"), TEXT(".cmd"),
        TEXT(".ps1"), TEXT(".sh"), TEXT(".py"), TEXT(".js"),
        TEXT(".mjs"), TEXT(".so"), TEXT(".dylib"), TEXT(".msi")
    };
    TArray<FString> Found;
    IFileManager::Get().FindFilesRecursive(Found, *DirPath, TEXT("*.*"), true, false);
    for (const FString& F : Found) {
        const FString Low = F.ToLower();
        for (const TCHAR* Ext : BadExts) {
            if (Low.EndsWith(Ext)) return true;
        }
    }
    return false;
}

inline bool ContainsMonetizationKey(const FString& RawJson) {
    const FString Low = RawJson.ToLower();
    static const TCHAR* Blocked[] = {
        TEXT("\"realmoney\""), TEXT("\"iap\""), TEXT("\"microtransaction\""),
        TEXT("\"cryptowallet\""), TEXT("\"paywall\""), TEXT("\"checkouturl\"")
    };
    for (const TCHAR* K : Blocked) {
        if (Low.Contains(K)) return true;
    }
    return false;
}

inline TSharedPtr<FJsonObject> ReadJsonFile(const FString& FilePath, FString* OutRaw = nullptr) {
    const int64 Size = IFileManager::Get().FileSize(*FilePath);
    if (Size <= 0 || Size > 2 * 1024 * 1024) return nullptr;
    FString Text;
    if (!FFileHelper::LoadFileToString(Text, *FilePath)) return nullptr;
    if (ContainsMonetizationKey(Text)) return nullptr;
    if (OutRaw) *OutRaw = Text;
    TSharedPtr<FJsonObject> Obj;
    if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Obj) || !Obj.IsValid()) return nullptr;
    return Obj;
}

inline TArray<FString> StoryRoots() {
    TArray<FString> Out;
    const FString Env = FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_STORIES_DIR"));
    if (!Env.IsEmpty()) Out.Add(Env);
    const FString LocalApp = FPlatformMisc::GetEnvironmentVariable(TEXT("LOCALAPPDATA"));
    if (!LocalApp.IsEmpty()) {
        Out.Add(FPaths::Combine(LocalApp, TEXT("NightRelay/Stories")));
        Out.Add(FPaths::Combine(LocalApp, TEXT("NightRelay/Game/Data/Stories")));
    }
    const FString Launch = FPaths::ConvertRelativePathToFull(FPaths::LaunchDir());
    Out.Add(FPaths::Combine(Launch, TEXT("Data/Stories")));
    Out.Add(FPaths::ConvertRelativePathToFull(FPaths::Combine(Launch, TEXT("../Data/Stories"))));
    Out.Add(FPaths::ConvertRelativePathToFull(FPaths::Combine(Launch, TEXT("../../Data/Stories"))));
    Out.Add(FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectDir(), TEXT("Stories"))));
    Out.Add(FPaths::ConvertRelativePathToFull(FPaths::Combine(NRGameModeInternal::WorldDir(), TEXT("../Stories"))));
    return Out;
}

inline FString ProgressFileName(const FString& ModId) {
    return NRSession::SlotFile(*FString::Printf(TEXT("story-%s-v1.json"), *ModId), NRSession::ActiveSlot());
}

inline void LoadProgress() {
    auto& R = Get();
    R.Progress = FProgress{};
    const FModPack* M = ActiveMod();
    if (!M) return;
    R.Progress.ActiveChapterId = M->EntryChapter;
    if (M->Chapters.Num() > 0 && M->Chapters[0].Objectives.Num() > 0) {
        R.Progress.ActiveObjectiveId = M->Chapters[0].Objectives[0].Id;
    }
    for (const auto& Ch : M->Characters) {
        if (Ch.bPlayable && R.Progress.PartyIds.Num() < 4) R.Progress.PartyIds.Add(Ch.Id);
    }
    const FString File = ProgressFileName(M->ModId);
    auto Root = NRSession::ReadObject(*File, 131072);
    if (!Root.IsValid()) return;
    FString Str;
    if (Root->TryGetStringField(TEXT("activeChapterId"), Str) && !Str.IsEmpty()) R.Progress.ActiveChapterId = Str;
    if (Root->TryGetStringField(TEXT("activeObjectiveId"), Str)) R.Progress.ActiveObjectiveId = Str;
    if (Root->TryGetStringField(TEXT("activeDialogueId"), Str)) R.Progress.ActiveDialogueId = Str;
    auto ReadStrSet = [&](const TCHAR* Key, TSet<FString>& OutSet) {
        const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
        if (Root->TryGetArrayField(Key, Arr) && Arr) {
            for (const auto& V : *Arr) if (V.IsValid()) OutSet.Add(V->AsString());
        }
    };
    auto ReadStrArr = [&](const TCHAR* Key, TArray<FString>& OutArr) {
        const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
        if (Root->TryGetArrayField(Key, Arr) && Arr) {
            OutArr.Reset();
            for (const auto& V : *Arr) if (V.IsValid()) OutArr.Add(V->AsString());
        }
    };
    ReadStrSet(TEXT("flags"), R.Progress.Flags);
    ReadStrSet(TEXT("completedQuests"), R.Progress.CompletedQuests);
    ReadStrSet(TEXT("visitedAnchors"), R.Progress.VisitedAnchors);
    ReadStrArr(TEXT("partyIds"), R.Progress.PartyIds);
    ReadStrArr(TEXT("capturedEntities"), R.Progress.CapturedEntities);
    R.bDirty = false;
}

inline void SaveProgress() {
    auto& R = Get();
    const FModPack* M = ActiveMod();
    if (!M) return;
    auto Root = MakeShared<FJsonObject>();
    Root->SetNumberField(TEXT("schema"), 1);
    Root->SetStringField(TEXT("modId"), M->ModId);
    Root->SetStringField(TEXT("packageHash"), M->PackageHash);
    Root->SetStringField(TEXT("activeChapterId"), R.Progress.ActiveChapterId);
    Root->SetStringField(TEXT("activeObjectiveId"), R.Progress.ActiveObjectiveId);
    Root->SetStringField(TEXT("activeDialogueId"), R.Progress.ActiveDialogueId);
    Root->SetStringField(TEXT("savedAt"), FDateTime::UtcNow().ToIso8601());
    auto WriteSet = [&](const TCHAR* Key, const TSet<FString>& Set) {
        TArray<TSharedPtr<FJsonValue>> Arr;
        for (const FString& S : Set) Arr.Add(MakeShared<FJsonValueString>(S));
        Root->SetArrayField(Key, Arr);
    };
    auto WriteArr = [&](const TCHAR* Key, const TArray<FString>& InArr) {
        TArray<TSharedPtr<FJsonValue>> Arr;
        for (const FString& S : InArr) Arr.Add(MakeShared<FJsonValueString>(S));
        Root->SetArrayField(Key, Arr);
    };
    WriteSet(TEXT("flags"), R.Progress.Flags);
    WriteSet(TEXT("completedQuests"), R.Progress.CompletedQuests);
    WriteSet(TEXT("visitedAnchors"), R.Progress.VisitedAnchors);
    WriteArr(TEXT("partyIds"), R.Progress.PartyIds);
    WriteArr(TEXT("capturedEntities"), R.Progress.CapturedEntities);
    const FString File = ProgressFileName(M->ModId);
    NRSession::SaveObject(*File, Root);
    R.bDirty = false;
}

inline FModPack LoadPackFromDir(const FString& Dir) {
    FModPack P;
    P.RootDir = Dir;
    FString ManifestRaw;
    const FString ManifestPath = FPaths::Combine(Dir, TEXT("story.json"));
    auto M = ReadJsonFile(ManifestPath, &ManifestRaw);
    if (!M.IsValid()) {
        P.ErrorReason = TEXT("story.json が読み込めないか禁止項目が含まれています");
        return P;
    }
    if (!M->TryGetStringField(TEXT("modId"), P.ModId) || !IsSafeId(P.ModId)) {
        P.ErrorReason = TEXT("modId が不正です（半角英数・-_ のみ）");
        return P;
    }
    if (ContainsForbiddenExt(Dir)) {
        P.ErrorReason = TEXT("実行可能ファイルが含まれるため拒否しました");
        return P;
    }
    M->TryGetStringField(TEXT("title"), P.Title);
    if (P.Title.IsEmpty()) P.Title = P.ModId;
    M->TryGetStringField(TEXT("version"), P.Version);
    M->TryGetStringField(TEXT("author"), P.Author);
    M->TryGetStringField(TEXT("license"), P.License);
    M->TryGetStringField(TEXT("description"), P.Description);
    FString Policy;
    if (M->TryGetStringField(TEXT("economyPolicy"), Policy)) {
        P.EconomyPolicy = (Policy == TEXT("sandbox")) ? TEXT("sandbox") : TEXT("standard");
    }
    M->TryGetStringField(TEXT("entryChapter"), P.EntryChapter);
    M->TryGetStringField(TEXT("entryDialogue"), P.EntryDialogue);
    M->TryGetNumberField(TEXT("startLat"), P.StartLat);
    M->TryGetNumberField(TEXT("startLon"), P.StartLon);
    const TArray<TSharedPtr<FJsonValue>>* RegArr = nullptr;
    if (M->TryGetArrayField(TEXT("recommendedRegions"), RegArr) && RegArr) {
        for (const auto& V : *RegArr) if (V.IsValid()) P.RecommendedRegions.Add(V->AsString());
    }

    FString HashConcat = ManifestRaw;

    // anchors.json
    FString Raw;
    if (auto Obj = ReadJsonFile(FPaths::Combine(Dir, TEXT("anchors.json")), &Raw)) {
        HashConcat += TEXT("\n--anchors--\n") + Raw;
        const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
        if (Obj->TryGetArrayField(TEXT("anchors"), Arr) && Arr) {
            for (const auto& V : *Arr) {
                const TSharedPtr<FJsonObject>* AO = nullptr;
                if (!V.IsValid() || !V->TryGetObject(AO) || !AO || !AO->IsValid()) continue;
                FAnchorDef A;
                (*AO)->TryGetStringField(TEXT("id"), A.Id);
                (*AO)->TryGetStringField(TEXT("label"), A.Label);
                (*AO)->TryGetStringField(TEXT("kind"), A.Kind);
                (*AO)->TryGetNumberField(TEXT("lat"), A.Lat);
                (*AO)->TryGetNumberField(TEXT("lon"), A.Lon);
                (*AO)->TryGetNumberField(TEXT("altOffsetM"), A.AltOffsetM);
                (*AO)->TryGetNumberField(TEXT("yawDeg"), A.YawDeg);
                (*AO)->TryGetNumberField(TEXT("radiusM"), A.RadiusM);
                (*AO)->TryGetStringField(TEXT("event"), A.EventId);
                (*AO)->TryGetStringField(TEXT("chapter"), A.ChapterId);
                (*AO)->TryGetBoolField(TEXT("repeatable"), A.bRepeatable);
                FString Model;
                if ((*AO)->TryGetStringField(TEXT("model"), Model) && IsSafeRelPath(Model)) A.ModelRel = Model;
                if (IsSafeId(A.Id) && FMath::Abs(A.Lat) <= 85.0 && FMath::Abs(A.Lon) <= 180.0) {
                    A.RadiusM = FMath::Clamp(A.RadiusM, 3.0, 2000.0);
                    P.Anchors.Add(MoveTemp(A));
                }
            }
        }
    }

    // characters.json
    if (auto Obj = ReadJsonFile(FPaths::Combine(Dir, TEXT("characters.json")), &Raw)) {
        HashConcat += TEXT("\n--characters--\n") + Raw;
        const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
        if (Obj->TryGetArrayField(TEXT("characters"), Arr) && Arr) {
            for (const auto& V : *Arr) {
                const TSharedPtr<FJsonObject>* CO = nullptr;
                if (!V.IsValid() || !V->TryGetObject(CO) || !CO || !CO->IsValid()) continue;
                FCharacterDef C;
                (*CO)->TryGetStringField(TEXT("id"), C.Id);
                (*CO)->TryGetStringField(TEXT("name"), C.Name);
                (*CO)->TryGetStringField(TEXT("role"), C.Role);
                (*CO)->TryGetStringField(TEXT("bio"), C.Bio);
                (*CO)->TryGetStringField(TEXT("element"), C.Element);
                (*CO)->TryGetStringField(TEXT("ability"), C.AbilityName);
                (*CO)->TryGetBoolField(TEXT("playable"), C.bPlayable);
                if (!C.Id.IsEmpty()) P.Characters.Add(MoveTemp(C));
            }
        }
    }

    // entities.json (anomalies / companions)
    if (auto Obj = ReadJsonFile(FPaths::Combine(Dir, TEXT("entities.json")), &Raw)) {
        HashConcat += TEXT("\n--entities--\n") + Raw;
        const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
        if (Obj->TryGetArrayField(TEXT("entities"), Arr) && Arr) {
            for (const auto& V : *Arr) {
                const TSharedPtr<FJsonObject>* EO = nullptr;
                if (!V.IsValid() || !V->TryGetObject(EO) || !EO || !EO->IsValid()) continue;
                FEntityDef E;
                (*EO)->TryGetStringField(TEXT("id"), E.Id);
                (*EO)->TryGetStringField(TEXT("name"), E.Name);
                (*EO)->TryGetStringField(TEXT("element"), E.Element);
                (*EO)->TryGetStringField(TEXT("captureMode"), E.CaptureMode);
                (*EO)->TryGetStringField(TEXT("rideType"), E.RideType);
                (*EO)->TryGetStringField(TEXT("workRole"), E.WorkRole);
                (*EO)->TryGetStringField(TEXT("combatRole"), E.CombatRole);
                (*EO)->TryGetStringField(TEXT("summary"), E.Summary);
                (*EO)->TryGetStringField(TEXT("regionLabel"), E.RegionLabel);
                const TArray<TSharedPtr<FJsonValue>>* HArr = nullptr;
                if ((*EO)->TryGetArrayField(TEXT("habitats"), HArr) && HArr) {
                    for (const auto& HV : *HArr) {
                        const TSharedPtr<FJsonObject>* HO = nullptr;
                        if (!HV.IsValid() || !HV->TryGetObject(HO) || !HO || !HO->IsValid()) continue;
                        FHabitatRule H;
                        (*HO)->TryGetStringField(TEXT("label"), H.Label);
                        (*HO)->TryGetStringField(TEXT("timeOfDay"), H.TimeOfDay);
                        if (H.TimeOfDay.IsEmpty()) H.TimeOfDay = TEXT("any");
                        (*HO)->TryGetNumberField(TEXT("centerLat"), H.CenterLat);
                        (*HO)->TryGetNumberField(TEXT("centerLon"), H.CenterLon);
                        (*HO)->TryGetNumberField(TEXT("radiusKm"), H.RadiusKm);
                        if ((*HO)->HasField(TEXT("latMin")) && (*HO)->HasField(TEXT("latMax")) &&
                            (*HO)->HasField(TEXT("lonMin")) && (*HO)->HasField(TEXT("lonMax"))) {
                            H.bHasBox = true;
                            (*HO)->TryGetNumberField(TEXT("latMin"), H.LatMin);
                            (*HO)->TryGetNumberField(TEXT("latMax"), H.LatMax);
                            (*HO)->TryGetNumberField(TEXT("lonMin"), H.LonMin);
                            (*HO)->TryGetNumberField(TEXT("lonMax"), H.LonMax);
                        }
                        E.Habitats.Add(MoveTemp(H));
                    }
                }
                if (!E.Id.IsEmpty()) P.Entities.Add(MoveTemp(E));
            }
        }
    }

    // chapters/*.json
    const FString ChapDir = FPaths::Combine(Dir, TEXT("chapters"));
    if (IFileManager::Get().DirectoryExists(*ChapDir)) {
        TArray<FString> ChapFiles;
        IFileManager::Get().FindFiles(ChapFiles, *FPaths::Combine(ChapDir, TEXT("*.json")), true, false);
        ChapFiles.Sort();
        for (const FString& FN : ChapFiles) {
            if (auto Obj = ReadJsonFile(FPaths::Combine(ChapDir, FN), &Raw)) {
                HashConcat += TEXT("\n--chapter:") + FN + TEXT("--\n") + Raw;
                const TArray<TSharedPtr<FJsonValue>>* ChArr = nullptr;
                if (Obj->TryGetArrayField(TEXT("chapters"), ChArr) && ChArr) {
                    for (const auto& V : *ChArr) {
                        const TSharedPtr<FJsonObject>* CO = nullptr;
                        if (!V.IsValid() || !V->TryGetObject(CO) || !CO || !CO->IsValid()) continue;
                        FChapterDef Ch;
                        (*CO)->TryGetStringField(TEXT("id"), Ch.Id);
                        (*CO)->TryGetStringField(TEXT("act"), Ch.ActLabel);
                        (*CO)->TryGetStringField(TEXT("title"), Ch.Title);
                        (*CO)->TryGetStringField(TEXT("summary"), Ch.Summary);
                        (*CO)->TryGetStringField(TEXT("nextChapter"), Ch.NextChapter);
                        const TArray<TSharedPtr<FJsonValue>>* ObjArr = nullptr;
                        if ((*CO)->TryGetArrayField(TEXT("objectives"), ObjArr) && ObjArr) {
                            for (const auto& OV : *ObjArr) {
                                const TSharedPtr<FJsonObject>* OO = nullptr;
                                if (!OV.IsValid() || !OV->TryGetObject(OO) || !OO || !OO->IsValid()) continue;
                                FObjectiveDef O;
                                (*OO)->TryGetStringField(TEXT("id"), O.Id);
                                (*OO)->TryGetStringField(TEXT("text"), O.Text);
                                (*OO)->TryGetStringField(TEXT("anchor"), O.AnchorId);
                                if (!O.Id.IsEmpty()) Ch.Objectives.Add(MoveTemp(O));
                            }
                        }
                        if (!Ch.Id.IsEmpty()) P.Chapters.Add(MoveTemp(Ch));
                    }
                }
                const TArray<TSharedPtr<FJsonValue>>* DArr = nullptr;
                if (Obj->TryGetArrayField(TEXT("dialogues"), DArr) && DArr) {
                    for (const auto& V : *DArr) {
                        const TSharedPtr<FJsonObject>* DO = nullptr;
                        if (!V.IsValid() || !V->TryGetObject(DO) || !DO || !DO->IsValid()) continue;
                        FDialogueDef D;
                        (*DO)->TryGetStringField(TEXT("id"), D.Id);
                        (*DO)->TryGetStringField(TEXT("speaker"), D.Speaker);
                        (*DO)->TryGetStringField(TEXT("text"), D.Text);
                        const TArray<TSharedPtr<FJsonValue>>* CArr = nullptr;
                        if ((*DO)->TryGetArrayField(TEXT("choices"), CArr) && CArr) {
                            for (const auto& CV : *CArr) {
                                const TSharedPtr<FJsonObject>* ChO = nullptr;
                                if (!CV.IsValid() || !CV->TryGetObject(ChO) || !ChO || !ChO->IsValid()) continue;
                                FChoiceDef C;
                                (*ChO)->TryGetStringField(TEXT("label"), C.Label);
                                (*ChO)->TryGetStringField(TEXT("next"), C.NextDialogue);
                                (*ChO)->TryGetStringField(TEXT("completeQuest"), C.CompleteQuest);
                                (*ChO)->TryGetStringField(TEXT("setChapter"), C.SetChapter);
                                (*ChO)->TryGetStringField(TEXT("setObjective"), C.SetObjective);
                                (*ChO)->TryGetStringField(TEXT("toast"), C.ToastMsg);
                                double Num = 0.0;
                                if ((*ChO)->TryGetNumberField(TEXT("addCash"), Num)) {
                                    C.AddCash = FMath::RoundToInt64(Num);
                                }
                                if ((*ChO)->TryGetNumberField(TEXT("addBp"), Num)) {
                                    C.AddBp = FMath::Clamp(int32(Num), 0, 500);
                                }
                                const TArray<TSharedPtr<FJsonValue>>* FArr = nullptr;
                                if ((*ChO)->TryGetArrayField(TEXT("setFlags"), FArr) && FArr) {
                                    for (const auto& FV : *FArr) if (FV.IsValid()) C.SetFlags.Add(FV->AsString());
                                }
                                D.Choices.Add(MoveTemp(C));
                            }
                        }
                        if (!D.Id.IsEmpty()) P.Dialogues.Add(D.Id, MoveTemp(D));
                    }
                }
            }
        }
    }

    FTCHARToUTF8 Utf8(*HashConcat);
    const auto Dig = NRSHA256::Hash(reinterpret_cast<const std::uint8_t*>(Utf8.Get()), std::size_t(Utf8.Length()));
    FString HexStr; HexStr.Reserve(64);
    for (std::uint8_t B : Dig) HexStr += FString::Printf(TEXT("%02x"), B);
    P.PackageHash = MoveTemp(HexStr);
    P.bValid = true;
    return P;
}

inline void ScanAndLoad(bool bForce = false) {
    auto& R = Get();
    const int32 CurSlot = NRSession::ActiveSlot();
    if (R.bScanned && !bForce && R.LoadedSlot == CurSlot) return;
    R.bScanned = true;
    R.LoadedSlot = CurSlot;
    R.Mods.Reset();
    R.ActiveIndex = INDEX_NONE;

    TSet<FString> SeenIds;
    for (const FString& Root : StoryRoots()) {
        if (!IFileManager::Get().DirectoryExists(*Root)) continue;
        TArray<FString> SubDirs;
        IFileManager::Get().FindFiles(SubDirs, *FPaths::Combine(Root, TEXT("*")), false, true);
        SubDirs.Sort();
        for (const FString& Sub : SubDirs) {
            const FString Full = FPaths::Combine(Root, Sub);
            if (!IFileManager::Get().FileExists(*FPaths::Combine(Full, TEXT("story.json")))) continue;
            FModPack Pack = LoadPackFromDir(Full);
            if (Pack.bValid && SeenIds.Contains(Pack.ModId)) continue;
            if (Pack.bValid) SeenIds.Add(Pack.ModId);
            R.Mods.Add(MoveTemp(Pack));
        }
    }

    // Strict MOD isolation: NO story is forced when none is selected ("none" = pure open world).
    FString DesiredMod = TEXT("none");
    if (auto Sel = NRSession::ReadObject(TEXT("story-active-v1.json"), 4096)) {
        FString Pick;
        if (Sel->TryGetStringField(TEXT("modId"), Pick) && (Pick == TEXT("none") || IsSafeId(Pick))) DesiredMod = Pick;
    }

    if (DesiredMod != TEXT("none")) {
        for (int32 I = 0; I < R.Mods.Num(); ++I) {
            if (R.Mods[I].bValid && R.Mods[I].ModId == DesiredMod) { R.ActiveIndex = I; break; }
        }
    }
    LoadProgress();
    UE_LOG(LogTemp, Display, TEXT("NightRelay StoryMod scanned %d pack(s); active=%s"),
        R.Mods.Num(), ActiveMod() ? *ActiveMod()->ModId : TEXT("none"));
}

inline void UnloadMod() {
    auto& R = Get();
    R.ActiveIndex = INDEX_NONE;
    R.Progress = FProgress{};
    R.NearbyAnchorId.Reset();
    R.NearbyAnchorLabel.Reset();
    R.NearbyAnchorDistM = -1.0;
    auto Sel = MakeShared<FJsonObject>();
    Sel->SetStringField(TEXT("modId"), TEXT("none"));
    NRSession::SaveObject(TEXT("story-active-v1.json"), Sel);
}

inline bool SelectMod(const FString& ModId) {
    if (ModId == TEXT("none")) { UnloadMod(); return true; }
    auto& R = Get();
    for (int32 I = 0; I < R.Mods.Num(); ++I) {
        if (R.Mods[I].bValid && R.Mods[I].ModId == ModId) {
            R.ActiveIndex = I;
            auto Sel = MakeShared<FJsonObject>();
            Sel->SetStringField(TEXT("modId"), ModId);
            Sel->SetStringField(TEXT("packageHash"), R.Mods[I].PackageHash);
            NRSession::SaveObject(TEXT("story-active-v1.json"), Sel);
            LoadProgress();
            return true;
        }
    }
    return false;
}

inline double HaversineKm(double Lat1, double Lon1, double Lat2, double Lon2) {
    const double R = 6371.0;
    const double DLat = FMath::DegreesToRadians(Lat2 - Lat1);
    const double DLon = FMath::DegreesToRadians(Lon2 - Lon1);
    const double A = FMath::Square(FMath::Sin(DLat * 0.5)) +
        FMath::Cos(FMath::DegreesToRadians(Lat1)) * FMath::Cos(FMath::DegreesToRadians(Lat2)) *
        FMath::Square(FMath::Sin(DLon * 0.5));
    return 2.0 * R * FMath::Atan2(FMath::Sqrt(A), FMath::Sqrt(FMath::Max(0.0, 1.0 - A)));
}

inline bool EntityMatchesLocation(const FEntityDef& E, double Lat, double Lon, float Hour) {
    if (E.Habitats.IsEmpty()) return true;
    const bool bIsDay = (Hour >= 6.0f && Hour < 18.0f);
    for (const auto& H : E.Habitats) {
        if (H.TimeOfDay == TEXT("day") && !bIsDay) continue;
        if (H.TimeOfDay == TEXT("night") && bIsDay) continue;
        bool bGeoOk = false;
        if (H.RadiusKm > 0.0) {
            if (HaversineKm(Lat, Lon, H.CenterLat, H.CenterLon) <= H.RadiusKm) bGeoOk = true;
        }
        if (H.bHasBox) {
            if (Lat >= H.LatMin && Lat <= H.LatMax && Lon >= H.LonMin && Lon <= H.LonMax) bGeoOk = true;
        }
        if (!H.bHasBox && H.RadiusKm <= 0.0) bGeoOk = true;
        if (bGeoOk) return true;
    }
    return false;
}

inline TArray<int32> EligibleEntitiesAt(double Lat, double Lon, float Hour) {
    TArray<int32> Out;
    const FModPack* M = ActiveMod();
    if (!M) return Out;
    for (int32 I = 0; I < M->Entities.Num(); ++I) {
        if (EntityMatchesLocation(M->Entities[I], Lat, Lon, Hour)) Out.Add(I);
    }
    return Out;
}

inline const FChapterDef* CurrentChapter() {
    const FModPack* M = ActiveMod();
    if (!M) return nullptr;
    for (const auto& Ch : M->Chapters) {
        if (Ch.Id == Get().Progress.ActiveChapterId) return &Ch;
    }
    return M->Chapters.Num() > 0 ? &M->Chapters[0] : nullptr;
}

inline const FObjectiveDef* CurrentObjective() {
    const FChapterDef* Ch = CurrentChapter();
    if (!Ch) return nullptr;
    for (const auto& O : Ch->Objectives) {
        if (O.Id == Get().Progress.ActiveObjectiveId) return &O;
    }
    return Ch->Objectives.Num() > 0 ? &Ch->Objectives[0] : nullptr;
}

inline bool ApplyChoice(const FChoiceDef& Choice, double NowSec) {
    auto& R = Get();
    const FModPack* M = ActiveMod();
    if (!M) return false;
    for (const FString& Fl : Choice.SetFlags) R.Progress.Flags.Add(Fl);
    if (!Choice.CompleteQuest.IsEmpty()) R.Progress.CompletedQuests.Add(Choice.CompleteQuest);
    if (!Choice.SetChapter.IsEmpty()) R.Progress.ActiveChapterId = Choice.SetChapter;
    if (!Choice.SetObjective.IsEmpty()) R.Progress.ActiveObjectiveId = Choice.SetObjective;
    if (Choice.AddCash != 0 || Choice.AddBp != 0) {
        auto& Ec = NREconomy::Get();
        // Enforce fair in-game economy bounds in standard mode (zero infinite money exploits).
        const int64 CapCash = (M->EconomyPolicy == TEXT("standard")) ? 50000LL : 5000000LL;
        const int64 Grant = FMath::Clamp<int64>(Choice.AddCash, 0, CapCash);
        if (Grant > 0) { Ec.HandCash += Grant; Ec.TotalEarned += Grant; }
        if (Choice.AddBp > 0) Ec.BusinessPoints += FMath::Clamp(Choice.AddBp, 0, (M->EconomyPolicy == TEXT("standard")) ? 50 : 500);
        NREconomy::Save();
    }
    if (!Choice.ToastMsg.IsEmpty()) NREconomy::Get().Toast(Choice.ToastMsg, NowSec, 4.5);
    R.Progress.ActiveDialogueId = Choice.NextDialogue;
    SaveProgress();
    return !R.Progress.ActiveDialogueId.IsEmpty();
}

template <typename TGameMode>
inline void EvaluateAnchors(TGameMode* GM, const FVector& PlayerPos, double NowSec) {
    auto& R = Get();
    if (!GM || NowSec < R.NextAnchorPoll) return;
    R.NextAnchorPoll = NowSec + 0.35;
    const FModPack* M = ActiveMod();
    if (!M || M->Anchors.IsEmpty()) {
        R.NearbyAnchorId.Reset();
        R.NearbyAnchorLabel.Reset();
        R.NearbyAnchorDistM = -1.0;
        return;
    }
    double BestM = 1.e12;
    const FAnchorDef* Best = nullptr;
    for (const auto& A : M->Anchors) {
        FVector LocalPos;
        if (!GM->LocalPosition(FVector2D(A.Lat, A.Lon), LocalPos)) continue;
        const double DistM = FVector::Dist2D(PlayerPos, LocalPos) * 0.01;
        if (DistM < BestM) { BestM = DistM; Best = &A; }
        if (DistM <= A.RadiusM && (A.bRepeatable || !R.Progress.VisitedAnchors.Contains(A.Id))) {
            R.Progress.VisitedAnchors.Add(A.Id);
            if (!A.EventId.IsEmpty() && M->Dialogues.Contains(A.EventId)) {
                R.Progress.ActiveDialogueId = A.EventId;
                NREconomy::Get().Toast(FString::Printf(TEXT("イベント到達: %s（[F3] で会話・詳細）"), *A.Label), NowSec, 5.0);
            } else {
                NREconomy::Get().Toast(FString::Printf(TEXT("地点発見: %s"), *A.Label), NowSec, 4.0);
            }
            SaveProgress();
        }
    }
    if (Best) {
        R.NearbyAnchorId = Best->Id;
        R.NearbyAnchorLabel = Best->Label;
        R.NearbyAnchorDistM = BestM;
    }
}

} // namespace NRStoryMod
