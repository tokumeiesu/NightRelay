#pragma once
#include "CoreMinimal.h"
#include "Dom/JsonObject.h"
#include "Misc/DateTime.h"
#include "NREconomy.h"
#include "NRSessionStore.h"
#include "NRStoryMod.h"

// Palworld-style no-consent companion capture, Box Storage, Indoor Building Base assignment,
// Mouse-Wheel hotbar (weapons + Spider-Man grapple tool), and Genshin-style 4-slot party state.
// STRICT RULE: When no Story MOD is loaded, companions, wild spawns, and quests do NOT exist.
namespace NRCompanion {

struct FInstance {
    FString Uid;
    FString EntityId;
    FString Name;
    FString Element;
    FString RideType;
    FString WorkRole;
    FString PartnerSkill;
    FString PassiveSkill;
    int32 Level = 1;
    int32 Hp = 100;
    int32 MaxHp = 100;
    int32 San = 100;      // 0..100 sanity inside indoor base
    int32 Food = 100;     // 0..100 hunger bar
    int32 Attack = 40;
    int32 Defense = 35;
    int32 WorkSpeed = 100;
    int32 Assignment = -1; // -1=Box, 0..4=Party slot, 100=Indoor Base
    FString CurrentTask = TEXT("待機");
};

struct FHotbarItem {
    const TCHAR* Name;
    const TCHAR* Tag;
    int32 EquipSlot; // 0=Hands, 1=Torch, 2=Gun/Melee, 3=GrappleDevice
    int32 GunIdx;
};

static inline constexpr int32 kHotbarCount = 9;
static inline const FHotbarItem kHotbar[kHotbarCount] = {
    {TEXT("素手"),         TEXT("HAND"),    0, 0},
    {TEXT("ライト"),       TEXT("TORCH"),   1, 0},
    {TEXT("拳銃"),         TEXT("PISTOL"),  2, 0},
    {TEXT("カービン"),     TEXT("RIFLE"),   2, 1},
    {TEXT("ショットガン"), TEXT("SG"),      2, 2},
    {TEXT("精密ライフル"), TEXT("SNIPER"),  2, 3},
    {TEXT("サーベル"),     TEXT("SABER"),   2, 4},
    {TEXT("バトン"),       TEXT("BATON"),   2, 5},
    {TEXT("ワイヤー装置"), TEXT("SWING"),   3, 0},
};

struct FState {
    FString BoundModId;
    int32 LoadedSlot = -1;
    int32 HotbarIndex = 2;
    int32 ActivePartyIdx = 0;      // 0..4 companion mini-wheel
    int32 ActiveCharSlot = 0;      // 0..3 Genshin-style character switch
    // Per-character persistent combat slots (HP/Stamina/Weapon)
    double CharHp[4] = {100., 100., 100., 100.};
    float CharStamina[4] = {100.f, 100.f, 100.f, 100.f};
    int32 CharGun[4] = {0, 4, 3, 5};
    bool bSummoned = false;
    bool bMounted = false;
    int32 Spheres = 15;
    int32 SelectedBoxIdx = 0;
    FString BoxSearch;
    int32 BoxSort = 0;             // 0=Level, 1=WorkSpeed, 2=Element
    // Indoor Base scoped strictly inside a designated building
    bool bHasIndoorBase = false;
    FString BaseName = TEXT("未指定");
    double BaseLat = 0.0;
    double BaseLon = 0.0;
    double BaseRadiusM = 28.0;     // Interior building boundary only
    int32 BaseMaxWorkers = 6;
    int32 PlayerLevel = 1;
    int32 PlayerXp = 0;
    int64 LastTickUtc = 0;
    TArray<FInstance> Roster;
    // Contextual floating [F] interact prompt in world space
    bool bHasInteractPrompt = false;
    FVector InteractWorldPos = FVector::ZeroVector;
    FString InteractLabel;
    FString InteractKind; // vehicle / door / anchor / base / shop
};

inline FState& Get() {
    static FState S;
    return S;
}

inline bool Enabled() {
    return NRStoryMod::ActiveMod() != nullptr;
}

inline FString SaveFile(const FString& ModId) {
    return NRSession::SlotFile(*FString::Printf(TEXT("companions-%s-v1.json"), *ModId), NRSession::ActiveSlot());
}

inline int32 BaseWorkerCount() {
    int32 N = 0;
    for (const auto& C : Get().Roster) if (C.Assignment == 100) ++N;
    return N;
}

inline double IndoorWorkMultiplier() {
    if (!Enabled() || !Get().bHasIndoorBase) return 1.0;
    double Bonus = 0.0;
    for (const auto& C : Get().Roster) {
        if (C.Assignment == 100) {
            const double SanFactor = 0.45 + 0.75 * (double(C.San) / 100.0);
            Bonus += (double(C.WorkSpeed) / 100.0) * 0.25 * SanFactor;
        }
    }
    return 1.0 + Bonus;
}

inline FInstance* SummonedCompanion() {
    auto& S = Get();
    if (!Enabled()) return nullptr;
    for (auto& C : S.Roster) {
        if (C.Assignment == S.ActivePartyIdx) return &C;
    }
    for (auto& C : S.Roster) {
        if (C.Assignment >= 0 && C.Assignment < 5) return &C;
    }
    return nullptr;
}

inline void Save() {
    const auto* M = NRStoryMod::ActiveMod();
    if (!M) return;
    auto& S = Get();
    auto Root = MakeShared<FJsonObject>();
    Root->SetNumberField(TEXT("spheres"), S.Spheres);
    Root->SetNumberField(TEXT("playerLevel"), S.PlayerLevel);
    Root->SetNumberField(TEXT("playerXp"), S.PlayerXp);
    Root->SetNumberField(TEXT("activePartyIdx"), S.ActivePartyIdx);
    Root->SetNumberField(TEXT("activeCharSlot"), S.ActiveCharSlot);
    Root->SetBoolField(TEXT("hasIndoorBase"), S.bHasIndoorBase);
    Root->SetStringField(TEXT("baseName"), S.BaseName);
    Root->SetNumberField(TEXT("baseLat"), S.BaseLat);
    Root->SetNumberField(TEXT("baseLon"), S.BaseLon);
    Root->SetNumberField(TEXT("baseRadiusM"), S.BaseRadiusM);
    Root->SetNumberField(TEXT("lastTickUtc"), double(S.LastTickUtc));
    TArray<TSharedPtr<FJsonValue>> Arr;
    for (const auto& C : S.Roster) {
        auto O = MakeShared<FJsonObject>();
        O->SetStringField(TEXT("uid"), C.Uid);
        O->SetStringField(TEXT("entityId"), C.EntityId);
        O->SetStringField(TEXT("name"), C.Name);
        O->SetStringField(TEXT("element"), C.Element);
        O->SetStringField(TEXT("rideType"), C.RideType);
        O->SetStringField(TEXT("workRole"), C.WorkRole);
        O->SetStringField(TEXT("partnerSkill"), C.PartnerSkill);
        O->SetStringField(TEXT("passiveSkill"), C.PassiveSkill);
        O->SetNumberField(TEXT("level"), C.Level);
        O->SetNumberField(TEXT("hp"), C.Hp);
        O->SetNumberField(TEXT("maxHp"), C.MaxHp);
        O->SetNumberField(TEXT("san"), C.San);
        O->SetNumberField(TEXT("food"), C.Food);
        O->SetNumberField(TEXT("attack"), C.Attack);
        O->SetNumberField(TEXT("defense"), C.Defense);
        O->SetNumberField(TEXT("workSpeed"), C.WorkSpeed);
        O->SetNumberField(TEXT("assignment"), C.Assignment);
        O->SetStringField(TEXT("task"), C.CurrentTask);
        Arr.Add(MakeShared<FJsonValueObject>(O));
    }
    Root->SetArrayField(TEXT("roster"), Arr);
    NRSession::SaveObject(*SaveFile(M->ModId), Root);
}

inline void SyncWithMod() {
    auto& S = Get();
    const auto* M = NRStoryMod::ActiveMod();
    const int32 Slot = NRSession::ActiveSlot();
    const FString CurMod = M ? M->ModId : FString();
    if (S.BoundModId == CurMod && S.LoadedSlot == Slot) return;
    S.BoundModId = CurMod;
    S.LoadedSlot = Slot;
    S.bSummoned = false;
    S.bMounted = false;
    S.Roster.Reset();
    S.bHasIndoorBase = false;
    S.BaseName = TEXT("未指定");
    S.LastTickUtc = FDateTime::UtcNow().ToUnixTimestamp();
    if (!M) return; // Strict MOD=none isolation: zero companions!

    if (auto Root = NRSession::ReadObject(*SaveFile(M->ModId), 262144)) {
        double N = 0; FString Str;
        if (Root->TryGetNumberField(TEXT("spheres"), N)) S.Spheres = FMath::Max(0, int32(N));
        if (Root->TryGetNumberField(TEXT("playerLevel"), N)) S.PlayerLevel = FMath::Clamp(int32(N), 1, 99);
        if (Root->TryGetNumberField(TEXT("playerXp"), N)) S.PlayerXp = FMath::Max(0, int32(N));
        if (Root->TryGetNumberField(TEXT("activePartyIdx"), N)) S.ActivePartyIdx = FMath::Clamp(int32(N), 0, 4);
        if (Root->TryGetNumberField(TEXT("activeCharSlot"), N)) S.ActiveCharSlot = FMath::Clamp(int32(N), 0, 3);
        Root->TryGetBoolField(TEXT("hasIndoorBase"), S.bHasIndoorBase);
        if (Root->TryGetStringField(TEXT("baseName"), Str)) S.BaseName = Str;
        Root->TryGetNumberField(TEXT("baseLat"), S.BaseLat);
        Root->TryGetNumberField(TEXT("baseLon"), S.BaseLon);
        Root->TryGetNumberField(TEXT("baseRadiusM"), S.BaseRadiusM);
        if (Root->TryGetNumberField(TEXT("lastTickUtc"), N)) S.LastTickUtc = FMath::RoundToInt64(N);
        const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
        if (Root->TryGetArrayField(TEXT("roster"), Arr) && Arr) {
            for (const auto& V : *Arr) {
                const TSharedPtr<FJsonObject>* O = nullptr;
                if (!V.IsValid() || !V->TryGetObject(O) || !O || !O->IsValid()) continue;
                FInstance C;
                (*O)->TryGetStringField(TEXT("uid"), C.Uid);
                (*O)->TryGetStringField(TEXT("entityId"), C.EntityId);
                (*O)->TryGetStringField(TEXT("name"), C.Name);
                (*O)->TryGetStringField(TEXT("element"), C.Element);
                (*O)->TryGetStringField(TEXT("rideType"), C.RideType);
                (*O)->TryGetStringField(TEXT("workRole"), C.WorkRole);
                (*O)->TryGetStringField(TEXT("partnerSkill"), C.PartnerSkill);
                (*O)->TryGetStringField(TEXT("passiveSkill"), C.PassiveSkill);
                if ((*O)->TryGetNumberField(TEXT("level"), N)) C.Level = FMath::Clamp(int32(N), 1, 99);
                if ((*O)->TryGetNumberField(TEXT("hp"), N)) C.Hp = int32(N);
                if ((*O)->TryGetNumberField(TEXT("maxHp"), N)) C.MaxHp = FMath::Max(1, int32(N));
                if ((*O)->TryGetNumberField(TEXT("san"), N)) C.San = FMath::Clamp(int32(N), 0, 100);
                if ((*O)->TryGetNumberField(TEXT("food"), N)) C.Food = FMath::Clamp(int32(N), 0, 100);
                if ((*O)->TryGetNumberField(TEXT("attack"), N)) C.Attack = int32(N);
                if ((*O)->TryGetNumberField(TEXT("defense"), N)) C.Defense = int32(N);
                if ((*O)->TryGetNumberField(TEXT("workSpeed"), N)) C.WorkSpeed = FMath::Max(10, int32(N));
                if ((*O)->TryGetNumberField(TEXT("assignment"), N)) C.Assignment = int32(N);
                if ((*O)->TryGetStringField(TEXT("task"), Str)) C.CurrentTask = Str;
                S.Roster.Add(MoveTemp(C));
            }
        }
    }
}

// Palworld-style capture: NO consent required from the creature.
inline bool CaptureWild(int32 EntityIdx, float TargetHpRatio, double NowSec) {
    const auto* M = NRStoryMod::ActiveMod();
    if (!M || M->Entities.IsEmpty()) return false;
    auto& S = Get();
    if (S.Spheres <= 0) {
        NREconomy::Get().Toast(TEXT("スフィアがありません（[F1] ボックス/補充で入手可能）"), NowSec, 3.0);
        return false;
    }
    S.Spheres--;
    const int32 Idx = FMath::Clamp(EntityIdx, 0, M->Entities.Num() - 1);
    const auto& Def = M->Entities[Idx];
    const float Chance = FMath::Clamp(0.38f + (1.f - FMath::Clamp(TargetHpRatio, 0.f, 1.f)) * 0.60f, 0.25f, 0.98f);
    if (FMath::FRand() > Chance) {
        NREconomy::Get().Toast(FString::Printf(TEXT("捕獲失敗！%s がスフィアを弾いた（残り %d）"), *Def.Name, S.Spheres), NowSec, 3.0);
        Save();
        return false;
    }
    static const TCHAR* Passives[] = {TEXT("勤勉"), TEXT("幸運"), TEXT("迅速"), TEXT("堅固"), TEXT("職人肌"), TEXT("夜行性")};
    FInstance Inst;
    Inst.Uid = FGuid::NewGuid().ToString(EGuidFormats::Short);
    Inst.EntityId = Def.Id;
    Inst.Name = Def.Name;
    Inst.Element = Def.Element;
    Inst.RideType = Def.RideType;
    Inst.WorkRole = Def.WorkRole;
    Inst.PartnerSkill = Def.CombatRole;
    Inst.PassiveSkill = Passives[FMath::RandRange(0, 5)];
    Inst.Level = FMath::Clamp(S.PlayerLevel + FMath::RandRange(-1, 2), 1, 99);
    Inst.MaxHp = 120 + Inst.Level * 38;
    Inst.Hp = Inst.MaxHp;
    Inst.Attack = 38 + Inst.Level * 11;
    Inst.Defense = 30 + Inst.Level * 9;
    Inst.WorkSpeed = FMath::RandRange(90, 145);
    // Put into first free party slot (0..4), otherwise Box (-1)
    bool Used[5] = {false, false, false, false, false};
    for (const auto& E : S.Roster) if (E.Assignment >= 0 && E.Assignment < 5) Used[E.Assignment] = true;
    Inst.Assignment = -1;
    for (int32 Slot = 0; Slot < 5; ++Slot) if (!Used[Slot]) { Inst.Assignment = Slot; break; }
    Inst.CurrentTask = (Inst.Assignment >= 0) ? TEXT("手持ち編成") : TEXT("ボックス待機");
    S.Roster.Add(Inst);
    S.PlayerXp += 45;
    if (S.PlayerXp >= S.PlayerLevel * 100) { S.PlayerXp -= S.PlayerLevel * 100; S.PlayerLevel++; }
    NRStoryMod::Get().Progress.CapturedEntities.Add(Def.Id);
    NRStoryMod::SaveProgress();
    Save();
    NREconomy::Get().Toast(FString::Printf(TEXT("捕獲成功！%s Lv.%d（%s / 残りスフィア %d）"),
        *Inst.Name, Inst.Level, Inst.Assignment >= 0 ? TEXT("手持ちへ") : TEXT("ボックスへ"), S.Spheres), NowSec, 4.0);
    return true;
}

inline void TickIndoorBase(int64 NowUtc) {
    auto& S = Get();
    if (!Enabled() || !S.bHasIndoorBase) { S.LastTickUtc = NowUtc; return; }
    if (S.LastTickUtc <= 0) { S.LastTickUtc = NowUtc; return; }
    const int64 Elapsed = FMath::Clamp<int64>(NowUtc - S.LastTickUtc, 0, 86400);
    if (Elapsed < 15) return;
    S.LastTickUtc = NowUtc;
    const double Hours = double(Elapsed) / 3600.0;
    double ExtraYen = 0.0;
    for (auto& C : S.Roster) {
        if (C.Assignment == 100) {
            C.Food = FMath::Clamp(C.Food - int32(FMath::RoundToInt(Hours * 8.0)), 10, 100);
            C.San = FMath::Clamp(C.San + (C.Food > 35 ? 2 : -4), 15, 100);
            C.CurrentTask = C.WorkRole.IsEmpty() ? TEXT("屋内作業中") : C.WorkRole;
            ExtraYen += 1800.0 * (double(C.WorkSpeed) / 100.0) * (0.45 + 0.75 * double(C.San) / 100.0) * Hours;
        }
    }
    if (ExtraYen > 0.0) NREconomy::Get().PendingShopYen += ExtraYen;
}

} // namespace NRCompanion
