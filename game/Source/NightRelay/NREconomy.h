#pragma once
#include "CoreMinimal.h"
#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "Misc/DateTime.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "NRSessionStore.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

namespace NREconomy {

struct FPropertyDef {
    const TCHAR* Id;
    const TCHAR* Name;
    int64 BasePrice;
    double RentPerHour;
    double Freq;
    double Phase;
};

static inline const FPropertyDef kProperties[5] = {
    {TEXT("nakano_apt"), TEXT("アパート中野"), 120000, 3500.0, 0.00021, 0.2},
    {TEXT("wangan_res"), TEXT("湾岸レジデンス"), 280000, 9000.0, 0.00017, 1.4},
    {TEXT("ginza_off"),  TEXT("銀座オフィス"),   650000, 24000.0, 0.00013, 2.7},
    {TEXT("shibuya_b"),  TEXT("渋谷商業ビル"),   1400000, 58000.0, 0.00011, 4.1},
    {TEXT("marunouchi"), TEXT("丸の内タワー"),   3500000, 160000.0, 0.00009, 5.3},
};

struct FState {
    int64 HandCash = 15000;      // Lost on WASTED / BUSTED!
    int64 BankBalance = 0;       // Protected!
    int64 HomeSafe = 0;          // Protected!
    int32 BusinessPoints = 20;   // Earned actively; spent on Renovate & Menu upgrades
    int32 ShopLevel = 1;         // 1..10
    int32 MenuTier = 1;          // 1..6
    double PendingShopYen = 0.0;
    double PendingRentYen = 0.0;
    bool Owned[5] = {false, false, false, false, false};
    int64 LastUtcSec = 0;
    int64 TotalEarned = 0;

    // Runtime-only jobs & wanted/overlay state
    bool bTaxiActive = false;
    FVector TaxiTarget = FVector::ZeroVector;
    int64 TaxiReward = 0;
    double TaxiStartTime = 0.0;

    bool bShakedownCooldownReady(double Now) const { return Now >= NextShakedownAt; }
    double NextShakedownAt = 0.0;

    int32 ActiveStars = 0;
    double EscapeTimer = 0.0;     // Seconds remaining out of LOS to clear wanted
    bool bEscaping = false;
    double ArrestMeter = 0.0;     // 0..1 while police stay close & player slow
    int32 OverlayKind = 0;        // 0=None, 1=WASTED, 2=BUSTED
    double OverlayUntil = 0.0;
    int64 LastLostCash = 0;
    FString Notice;
    double NoticeUntil = 0.0;

    // Cafe minigame runtime
    int32 CafeOrderIdx = 0;
    double CafeOrderDeadline = 0.0;
    int32 CafeStreak = 0;
    bool bCafePlaying = false;

    double ShopHourlyRate() const {
        const double RenMult = 1.0 + (ShopLevel - 1) * 0.45;
        const double MenuMult = 1.0 + (MenuTier - 1) * 0.55;
        return 4200.0 * RenMult * MenuMult;
    }

    int32 RenovateCostPts() const { return 10 + (ShopLevel - 1) * 12; }
    int32 MenuCostPts() const { return 15 + (MenuTier - 1) * 18; }

    static int64 MarketPrice(int32 Idx, int64 UtcSec) {
        if (Idx < 0 || Idx >= 5) return 0;
        const auto& P = kProperties[Idx];
        const double Wave = 0.82 + 0.36 * (0.5 + 0.5 * FMath::Sin(double(UtcSec) * P.Freq + P.Phase));
        const double Trend = 1.0 + 0.08 * FMath::Cos(double(UtcSec) * P.Freq * 0.37 + P.Phase);
        return FMath::RoundToInt64(double(P.BasePrice) * Wave * Trend / 1000.0) * 1000;
    }

    static double MarketDeltaPct(int32 Idx, int64 UtcSec) {
        const int64 NowP = MarketPrice(Idx, UtcSec);
        const int64 PrevP = MarketPrice(Idx, UtcSec - 600);
        if (PrevP <= 0) return 0.0;
        return (double(NowP - PrevP) / double(PrevP)) * 100.0;
    }

    double RentHourlyRate() const {
        double Sum = 0.0;
        for (int32 I = 0; I < 5; ++I) if (Owned[I]) Sum += kProperties[I].RentPerHour;
        return Sum;
    }

    void Toast(const FString& Msg, double Now, double Dur = 3.5) {
        Notice = Msg;
        NoticeUntil = Now + Dur;
    }

    void TickRealtime(int64 NowUtc) {
        if (LastUtcSec <= 0) { LastUtcSec = NowUtc; return; }
        const int64 Elapsed = FMath::Clamp<int64>(NowUtc - LastUtcSec, 0, 7 * 86400);
        if (Elapsed <= 0) return;
        const double Hours = double(Elapsed) / 3600.0;
        PendingShopYen += ShopHourlyRate() * Hours;
        PendingRentYen += RentHourlyRate() * Hours;
        LastUtcSec = NowUtc;
    }

    int64 CollectShop(bool ToBank) {
        const int64 Amt = FMath::FloorToInt64(PendingShopYen);
        if (Amt <= 0) return 0;
        PendingShopYen -= double(Amt);
        if (ToBank) BankBalance += Amt; else HandCash += Amt;
        TotalEarned += Amt;
        BusinessPoints += FMath::Clamp(int32(Amt / 3000) + 1, 1, 12);
        return Amt;
    }

    int64 CollectRent(bool ToBank) {
        const int64 Amt = FMath::FloorToInt64(PendingRentYen);
        if (Amt <= 0) return 0;
        PendingRentYen -= double(Amt);
        if (ToBank) BankBalance += Amt; else HandCash += Amt;
        TotalEarned += Amt;
        return Amt;
    }

    bool Renovate() {
        if (ShopLevel >= 10) return false;
        const int32 Cost = RenovateCostPts();
        if (BusinessPoints < Cost) return false;
        BusinessPoints -= Cost;
        ShopLevel++;
        return true;
    }

    bool UpgradeMenu() {
        if (MenuTier >= 6) return false;
        const int32 Cost = MenuCostPts();
        if (BusinessPoints < Cost) return false;
        BusinessPoints -= Cost;
        MenuTier++;
        return true;
    }

    bool BuyProperty(int32 Idx, int64 NowUtc) {
        if (Idx < 0 || Idx >= 5 || Owned[Idx]) return false;
        const int64 Price = MarketPrice(Idx, NowUtc);
        if (HandCash >= Price) { HandCash -= Price; Owned[Idx] = true; return true; }
        if (BankBalance >= Price) { BankBalance -= Price; Owned[Idx] = true; return true; }
        if (HandCash + BankBalance >= Price) {
            const int64 FromHand = HandCash;
            HandCash = 0;
            BankBalance -= (Price - FromHand);
            Owned[Idx] = true;
            return true;
        }
        return false;
    }

    int64 SellProperty(int32 Idx, int64 NowUtc) {
        if (Idx < 0 || Idx >= 5 || !Owned[Idx]) return 0;
        const int64 Price = MarketPrice(Idx, NowUtc);
        Owned[Idx] = false;
        BankBalance += Price;
        return Price;
    }

    int64 LoseHandCashOnly() {
        const int64 Lost = HandCash;
        HandCash = 0;
        LastLostCash = Lost;
        // BankBalance, HomeSafe, Owned[] (RealEstate) stay 100% protected!
        return Lost;
    }
};

inline FState& Get() {
    static FState Instance;
    return Instance;
}

inline FString SaveFileName() {
    return NRSession::SlotFile(TEXT("economy-v1.json"), NRSession::ActiveSlot());
}

inline void Save() {
    auto& S = Get();
    const int64 NowUtc = FDateTime::UtcNow().ToUnixTimestamp();
    S.TickRealtime(NowUtc);
    auto Root = MakeShared<FJsonObject>();
    Root->SetNumberField(TEXT("handCash"), double(S.HandCash));
    Root->SetNumberField(TEXT("bankBalance"), double(S.BankBalance));
    Root->SetNumberField(TEXT("homeSafe"), double(S.HomeSafe));
    Root->SetNumberField(TEXT("businessPoints"), S.BusinessPoints);
    Root->SetNumberField(TEXT("shopLevel"), S.ShopLevel);
    Root->SetNumberField(TEXT("menuTier"), S.MenuTier);
    Root->SetNumberField(TEXT("pendingShopYen"), S.PendingShopYen);
    Root->SetNumberField(TEXT("pendingRentYen"), S.PendingRentYen);
    Root->SetNumberField(TEXT("lastUtcSec"), double(S.LastUtcSec));
    Root->SetNumberField(TEXT("totalEarned"), double(S.TotalEarned));
    TArray<TSharedPtr<FJsonValue>> OwnArr;
    for (int32 I = 0; I < 5; ++I) OwnArr.Add(MakeShared<FJsonValueBoolean>(S.Owned[I]));
    Root->SetArrayField(TEXT("owned"), OwnArr);
    const FString File = SaveFileName();
    NRSession::SaveObject(*File, Root);
}

inline void Load() {
    auto& S = Get();
    S = FState{};
    const FString File = SaveFileName();
    auto Root = NRSession::ReadObject(*File, 65536);
    if (!Root.IsValid()) {
        S.LastUtcSec = FDateTime::UtcNow().ToUnixTimestamp();
        return;
    }
    double V = 0;
    if (Root->TryGetNumberField(TEXT("handCash"), V)) S.HandCash = FMath::Max<int64>(0, FMath::RoundToInt64(V));
    if (Root->TryGetNumberField(TEXT("bankBalance"), V)) S.BankBalance = FMath::Max<int64>(0, FMath::RoundToInt64(V));
    if (Root->TryGetNumberField(TEXT("homeSafe"), V)) S.HomeSafe = FMath::Max<int64>(0, FMath::RoundToInt64(V));
    if (Root->TryGetNumberField(TEXT("businessPoints"), V)) S.BusinessPoints = FMath::Max(0, int32(V));
    if (Root->TryGetNumberField(TEXT("shopLevel"), V)) S.ShopLevel = FMath::Clamp(int32(V), 1, 10);
    if (Root->TryGetNumberField(TEXT("menuTier"), V)) S.MenuTier = FMath::Clamp(int32(V), 1, 6);
    if (Root->TryGetNumberField(TEXT("pendingShopYen"), V)) S.PendingShopYen = FMath::Max(0.0, V);
    if (Root->TryGetNumberField(TEXT("pendingRentYen"), V)) S.PendingRentYen = FMath::Max(0.0, V);
    if (Root->TryGetNumberField(TEXT("lastUtcSec"), V)) S.LastUtcSec = FMath::RoundToInt64(V);
    if (Root->TryGetNumberField(TEXT("totalEarned"), V)) S.TotalEarned = FMath::Max<int64>(0, FMath::RoundToInt64(V));
    const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
    if (Root->TryGetArrayField(TEXT("owned"), Arr) && Arr) {
        for (int32 I = 0; I < 5 && I < Arr->Num(); ++I) {
            if ((*Arr)[I].IsValid()) S.Owned[I] = (*Arr)[I]->AsBool();
        }
    }
    S.TickRealtime(FDateTime::UtcNow().ToUnixTimestamp());
}

inline FString FormatYen(int64 V) {
    FString Str = FString::Printf(TEXT("%lld"), FMath::Abs(V));
    FString Out;
    int32 Count = 0;
    for (int32 I = Str.Len() - 1; I >= 0; --I) {
        if (Count > 0 && Count % 3 == 0) Out = TEXT(",") + Out;
        Out = FString::Chr(Str[I]) + Out;
        Count++;
    }
    return (V < 0 ? TEXT("-¥") : TEXT("¥")) + Out;
}

static inline const TCHAR* kCafeItems[4] = {
    TEXT("エスプレッソ"), TEXT("厚切りトースト"), TEXT("ベリーパフェ"), TEXT("抹茶ラテ")
};

} // namespace NREconomy
