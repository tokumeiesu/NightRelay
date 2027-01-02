#pragma once
#include "CoreMinimal.h"
#include "NRDesignTokens.h"
#include "NREconomy.h"
#include "NRGameMode.h"
#include "NRSlateHUD.h"
#include "NRWeather.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Rendering/DrawElements.h"
#include "Widgets/SLeafWidget.h"

// Restyled onto unified NRUI ("Nocturnal Frosted Glass + Tactical Hairline Grid"):
// 1. Time & Weather Radial Dial (F4 / click HUD clock)
// 2. NIGHT RELAY OS Economy / Business / Real Estate / Cafe / Taxi Hub (F2 / B)
namespace NRGameplayUI {

struct FUIState {
    TWeakObjectPtr<UGameViewportClient> Viewport;
    TWeakObjectPtr<ANRGameMode> GM;
    TSharedPtr<SWidget> Widget;
    bool bClockOpen = false;
    bool bHubOpen = false;
    int32 HubTab = 0; // 0=Bank/Safe, 1=Business, 2=RealEstate, 3=CafeMinigame, 4=Taxi
    float StartHour = 10.f;
    float TargetHour = 18.f;
    int32 SelectedWeather = 1; // 0=Random, 1=Clear, 2=Rain, 3=Snow
    FString StatusMsg;
};
inline FUIState& State() { static FUIState S; return S; }
inline bool IsAnyOpen() { return State().bClockOpen || State().bHubOpen; }

// Compatibility wrappers pointing at the unified design system
inline const FSlateBrush* Box(FLinearColor Fill, float R = NRUI::Radius::Card, FLinearColor Out = FLinearColor::Transparent, float T = 0.f) {
    return NRUI::Rounded(Fill, R, Out, T);
}
inline const FButtonStyle* Btn(FLinearColor N, FLinearColor H, FLinearColor P, FLinearColor O, float R = NRUI::Radius::Control) {
    return NRUI::MakeButtonStyle(N, H, P, O, FLinearColor(O.R, O.G, O.B, 1.f), R);
}
inline TSharedRef<SWidget> Txt(const FString& T, int32 Size = 14, FLinearColor Col = NRUI::Color::TextPrimary, bool Bold = false) {
    return NRUI::Text(T, float(Size), Col, Bold);
}

inline void CloseAll() {
    auto& S = State();
    if (S.Viewport.IsValid() && S.Widget.IsValid()) {
        S.Viewport->RemoveViewportWidgetContent(S.Widget.ToSharedRef());
    }
    if (S.GM.IsValid() && S.GM->GetWorld()) {
        if (auto* PC = S.GM->GetWorld()->GetFirstPlayerController()) {
            PC->bShowMouseCursor = false;
            FInputModeGameOnly GMInput;
            PC->SetInputMode(GMInput);
        }
    }
    S.Widget.Reset();
    NRUI::Pool().Reset();
    S.bClockOpen = false;
    S.bHubOpen = false;
}

class SRingDial final : public SLeafWidget {
public:
    SLATE_BEGIN_ARGS(SRingDial) {}
    SLATE_END_ARGS()
    void Construct(const FArguments&) {}
    virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(340.f, 340.f); }
    virtual FReply OnMouseButtonDown(const FGeometry& G, const FPointerEvent& E) override {
        UpdateFromPointer(G, E);
        return FReply::Handled().CaptureMouse(SharedThis(this));
    }
    virtual FReply OnMouseMove(const FGeometry& G, const FPointerEvent& E) override {
        if (!HasMouseCapture()) return FReply::Unhandled();
        UpdateFromPointer(G, E);
        return FReply::Handled();
    }
    virtual FReply OnMouseButtonUp(const FGeometry&, const FPointerEvent&) override {
        return FReply::Handled().ReleaseMouseCapture();
    }
    void UpdateFromPointer(const FGeometry& G, const FPointerEvent& E) {
        const FVector2D Local = G.AbsoluteToLocal(E.GetScreenSpacePosition());
        const FVector2D Center = G.GetLocalSize() * 0.5f;
        const FVector2D D = Local - Center;
        if (D.SizeSquared() < 16.f) return;
        float Ang = FMath::Atan2(D.X, -D.Y);
        if (Ang < 0.f) Ang += 2.f * PI;
        const float Hour = FMath::Fmod(12.f + Ang * 12.f / PI, 24.f);
        State().TargetHour = FMath::RoundToFloat(Hour * 2.f) * 0.5f;
    }
    virtual int32 OnPaint(const FPaintArgs&, const FGeometry& G, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override {
        const FVector2D C = G.GetLocalSize() * 0.5f;
        const float R = 128.f;
        auto Pt = [&](float H, float Rad) -> FVector2D {
            const float A = (H - 12.f) * PI / 12.f;
            return C + FVector2D(FMath::Sin(A) * Rad, -FMath::Cos(A) * Rad);
        };
        // Outer recessed glass track
        TArray<FVector2D> Track;
        for (int32 I = 0; I <= 72; ++I) Track.Add(C + FVector2D(FMath::Cos(I * 2.f * PI / 72.f), FMath::Sin(I * 2.f * PI / 72.f)) * R);
        FSlateDrawElement::MakeLines(Out, Layer, G.ToPaintGeometry(), Track, ESlateDrawEffect::None, FLinearColor(0.06f, 0.08f, 0.13f, 0.92f), true, 26.f);
        // Subtle outer hairline
        TArray<FVector2D> OuterRim;
        for (int32 I = 0; I <= 72; ++I) OuterRim.Add(C + FVector2D(FMath::Cos(I * 2.f * PI / 72.f), FMath::Sin(I * 2.f * PI / 72.f)) * (R + 14.f));
        FSlateDrawElement::MakeLines(Out, Layer + 1, G.ToPaintGeometry(), OuterRim, ESlateDrawEffect::None, FLinearColor(1.f, 1.f, 1.f, 0.14f), true, 1.2f);
        // Active champagne-gold arc from StartHour to TargetHour
        const float SH = State().StartHour;
        float Span = FMath::Fmod(State().TargetHour - SH + 24.f, 24.f);
        if (Span < 0.25f) Span = 24.f;
        TArray<FVector2D> Arc;
        for (int32 I = 0; I <= 56; ++I) Arc.Add(Pt(SH + Span * I / 56.f, R));
        FSlateDrawElement::MakeLines(Out, Layer + 2, G.ToPaintGeometry(), Arc, ESlateDrawEffect::None, NRUI::Color::AccentGold, true, 10.f);
        // Crisp clock ticks
        for (int32 H = 0; H < 24; ++H) {
            const bool Major = (H % 6 == 0);
            FSlateDrawElement::MakeLines(Out, Layer + 3, G.ToPaintGeometry(),
                {Pt(float(H), R - 18.f), Pt(float(H), R - (Major ? 28.f : 22.f))},
                ESlateDrawEffect::None,
                Major ? NRUI::Color::AccentTeal : FLinearColor(1.f, 1.f, 1.f, 0.22f),
                true, Major ? 2.2f : 1.0f);
        }
        // Start & target knobs
        auto DrawKnob = [&](float H, FLinearColor Col, float Rad) {
            const FVector2D P = Pt(H, R);
            TArray<FVector2D> K;
            for (int32 I = 0; I <= 20; ++I) K.Add(P + FVector2D(FMath::Cos(I * 2.f * PI / 20.f), FMath::Sin(I * 2.f * PI / 20.f)) * Rad);
            FSlateDrawElement::MakeLines(Out, Layer + 4, G.ToPaintGeometry(), K, ESlateDrawEffect::None, Col, true, 6.f);
        };
        DrawKnob(SH, NRUI::Color::TextSecondary, 7.f);
        DrawKnob(State().TargetHour, FLinearColor::White, 10.f);
        return Layer + 5;
    }
};

inline void OpenClockDial(ANRGameMode* GM, bool KeepState = false) {
    if (!GM || !GM->GetWorld()) return;
    const float PrevStart = State().StartHour;
    const float PrevTarget = State().TargetHour;
    const int32 PrevWeather = State().SelectedWeather;
    CloseAll();
    auto* PC = GM->GetWorld()->GetFirstPlayerController();
    auto* VP = GM->GetWorld()->GetGameViewport();
    if (!PC || !VP) return;
    auto& S = State();
    S.GM = GM; S.Viewport = VP; S.bClockOpen = true;
    S.StartHour = KeepState ? PrevStart : GM->GetHour();
    S.TargetHour = KeepState ? PrevTarget : FMath::Fmod(S.StartHour + 4.f, 24.f);
    if (KeepState) S.SelectedWeather = PrevWeather;

    auto WeatherChip = [&](const TCHAR* Label, int32 Id) -> TSharedRef<SWidget> {
        const bool Act = (S.SelectedWeather == Id);
        return SNew(SBox).WidthOverride(122.f).HeightOverride(38.f)
            [SNew(SButton)
                .ButtonStyle(NRUI::MakeButtonStyle(
                    Act ? FLinearColor(0.29f, 0.87f, 0.87f, 0.22f) : NRUI::Color::SurfaceCard,
                    NRUI::Color::SurfaceHover, NRUI::Color::SurfacePress,
                    Act ? NRUI::Color::AccentTeal : NRUI::Color::Hairline,
                    NRUI::Color::AccentTeal, NRUI::Radius::Pill))
                .HAlign(HAlign_Center).VAlign(VAlign_Center)
                .OnClicked_Lambda([Id]() {
                    State().SelectedWeather = Id;
                    if (State().GM.IsValid()) OpenClockDial(State().GM.Get(), true);
                    return FReply::Handled();
                })
                [NRUI::Text(Label, 13.f, Act ? NRUI::Color::AccentTeal : NRUI::Color::TextPrimary, Act)]];
    };

    auto Body = SNew(SVerticalBox)
        + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 4.f, 0.f, 16.f)
        [SNew(SOverlay)
            + SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)[SNew(SRingDial)]
            + SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
            [SNew(SVerticalBox)
                + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
                [SNew(STextBlock).Font(NRSlateHUD::GetFont(11.f, true)).ColorAndOpacity(NRUI::Color::AccentGold)
                    .Text_Lambda([]() { return FText::FromString(State().TargetHour < State().StartHour ? TEXT("NEXT DAY  翌日") : TEXT("TODAY  本日")); })]
                + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 6.f)
                [SNew(STextBlock).Font(NRSlateHUD::GetFont(24.f, true)).ColorAndOpacity(NRUI::Color::TextPrimary)
                    .Text_Lambda([]() {
                        const int32 A = FMath::FloorToInt(State().StartHour * 60.f) % 1440;
                        const int32 B = FMath::FloorToInt(State().TargetHour * 60.f) % 1440;
                        return FText::FromString(FString::Printf(TEXT("%02d:%02d  →  %02d:%02d"), A / 60, A % 60, B / 60, B % 60));
                    })]
                + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
                [NRUI::Text(TEXT("円環をドラッグして時刻を調整"), 11.f, NRUI::Color::TextMuted)]]]
        + SVerticalBox::Slot().AutoHeight()
        [NRUI::GlassCard(
            SNew(SHorizontalBox)
                + SHorizontalBox::Slot().AutoWidth().Padding(4.f, 0.f)[WeatherChip(TEXT("ランダム"), 0)]
                + SHorizontalBox::Slot().AutoWidth().Padding(4.f, 0.f)[WeatherChip(TEXT("晴れ"), 1)]
                + SHorizontalBox::Slot().AutoWidth().Padding(4.f, 0.f)[WeatherChip(TEXT("雨"), 2)]
                + SHorizontalBox::Slot().AutoWidth().Padding(4.f, 0.f)[WeatherChip(TEXT("雪"), 3)]
                + SHorizontalBox::Slot().FillWidth(1.f)[SNew(SSpacer)]
                + SHorizontalBox::Slot().AutoWidth().Padding(8.f, 0.f)
                [SNew(SBox).WidthOverride(132.f)
                    [NRUI::PrimaryBtn(TEXT("確定"), []() {
                        auto& St = State();
                        if (St.GM.IsValid()) {
                            St.GM->SetHour(St.TargetHour);
                            const int32 WMap[] = {0, 1, 3, 4};
                            NRWeather::SetMode(WMap[FMath::Clamp(St.SelectedWeather, 0, 3)]);
                        }
                        CloseAll();
                        return FReply::Handled();
                    }, 38.f)]],
            FMargin(12.f), NRUI::Color::SurfacePanel, NRUI::Color::Hairline, NRUI::Radius::Card)];

    S.Widget = NRUI::ModalShell(
        TEXT("ENVIRONMENT CONTROL"), TEXT("時間・天候の設定"), 760.f,
        NRUI::Keycap(TEXT("F4"), NRUI::Color::AccentTeal),
        SNew(SSpacer), Body, []() { CloseAll(); }, NRUI::Color::AccentTeal);

    VP->AddViewportWidgetContent(S.Widget.ToSharedRef(), 1200);
    PC->bShowMouseCursor = true;
    FInputModeUIOnly In; In.SetWidgetToFocus(S.Widget);
    PC->SetInputMode(In);
}

inline void OpenEconomyHub(ANRGameMode* GM, int32 Tab = 0);

inline void BuildHubContent(TSharedRef<SVerticalBox> Body) {
    auto& E = NREconomy::Get();
    const int64 NowUtc = FDateTime::UtcNow().ToUnixTimestamp();
    E.TickRealtime(NowUtc);
    const int32 Tab = State().HubTab;
    const double NowSec = FPlatformTime::Seconds();

    // 4-tile KPI summary row
    auto Metric = [](const TCHAR* Eyebrow, const FString& Val, FLinearColor Accent) -> TSharedRef<SWidget> {
        return NRUI::GlassCard(
            SNew(SVerticalBox)
                + SVerticalBox::Slot().AutoHeight()[NRUI::Text(Eyebrow, 10.f, NRUI::Color::TextMuted, true)]
                + SVerticalBox::Slot().AutoHeight().Padding(0.f, 3.f, 0.f, 0.f)[NRUI::Text(Val, 17.f, Accent, true)],
            FMargin(14.f, 10.f), NRUI::Color::SurfacePanel, NRUI::Color::Hairline, NRUI::Radius::Card);
    };
    Body->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 14.f)
    [SNew(SHorizontalBox)
        + SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 6.f, 0.f)[Metric(TEXT("HAND CASH  手持ち"), NREconomy::FormatYen(E.HandCash), NRUI::Color::AccentGold)]
        + SHorizontalBox::Slot().FillWidth(1.f).Padding(3.f, 0.f)[Metric(TEXT("BANK  保護口座"), NREconomy::FormatYen(E.BankBalance), NRUI::Color::AccentMint)]
        + SHorizontalBox::Slot().FillWidth(1.f).Padding(3.f, 0.f)[Metric(TEXT("HOME SAFE  自宅金庫"), NREconomy::FormatYen(E.HomeSafe), NRUI::Color::AccentTeal)]
        + SHorizontalBox::Slot().FillWidth(0.75f).Padding(6.f, 0.f, 0.f, 0.f)[Metric(TEXT("BIZ POINTS  経営P"), FString::Printf(TEXT("%d PT"), E.BusinessPoints), NRUI::Color::AccentViolet)]];

    if (Tab == 0) {
        Body->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f)
        [NRUI::GlassCard(NRUI::Text(TEXT("死亡（wasted）・逮捕（busted）時に失うのは「手持ち現金」のみです。銀行と自宅金庫の資産は保護されます。"), 12.f, NRUI::Color::TextSecondary, false, true),
            FMargin(14.f, 9.f), FLinearColor(0.227f, 0.839f, 0.620f, 0.08f), FLinearColor(0.227f, 0.839f, 0.620f, 0.30f))];
        auto Row = [&](const TCHAR* Title, const TCHAR* Sub, int64 Amt, bool ToBank, bool Deposit, bool Primary) {
            auto Inner = SNew(SHorizontalBox)
                + SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
                [SNew(SVerticalBox)
                    + SVerticalBox::Slot().AutoHeight()[NRUI::Text(Title, 14.f, NRUI::Color::TextPrimary, true)]
                    + SVerticalBox::Slot().AutoHeight()[NRUI::Text(Sub, 11.f, NRUI::Color::TextMuted)]]
                + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
                [SNew(SBox).WidthOverride(108.f)
                    [Primary
                        ? NRUI::PrimaryBtn(Deposit ? TEXT("預け入れる") : TEXT("引き出す"), [Amt, ToBank, Deposit]() {
                            auto& Ec = NREconomy::Get();
                            int64& Pool = ToBank ? Ec.BankBalance : Ec.HomeSafe;
                            if (Deposit) { const int64 M = Amt < 0 ? Ec.HandCash : FMath::Min(Ec.HandCash, Amt); Ec.HandCash -= M; Pool += M; }
                            else { const int64 M = Amt < 0 ? Pool : FMath::Min(Pool, Amt); Pool -= M; Ec.HandCash += M; }
                            NREconomy::Save();
                            if (State().GM.IsValid()) OpenEconomyHub(State().GM.Get(), 0);
                            return FReply::Handled();
                        }, 32.f)
                        : NRUI::SecondaryBtn(Deposit ? TEXT("保管する") : TEXT("取り出す"), [Amt, ToBank, Deposit]() {
                            auto& Ec = NREconomy::Get();
                            int64& Pool = ToBank ? Ec.BankBalance : Ec.HomeSafe;
                            if (Deposit) { const int64 M = Amt < 0 ? Ec.HandCash : FMath::Min(Ec.HandCash, Amt); Ec.HandCash -= M; Pool += M; }
                            else { const int64 M = Amt < 0 ? Pool : FMath::Min(Pool, Amt); Pool -= M; Ec.HandCash += M; }
                            NREconomy::Save();
                            if (State().GM.IsValid()) OpenEconomyHub(State().GM.Get(), 0);
                            return FReply::Handled();
                        }, 32.f)]];
            Body->AddSlot().AutoHeight().Padding(0.f, 4.f)[NRUI::GlassCard(Inner, FMargin(14.f, 10.f))];
        };
        Row(TEXT("手持ち全額 → 銀行口座"), TEXT("最も安全・オンライン資産保護"), -1, true, true, true);
        Row(TEXT("銀行口座 → ¥10,000 出金"), TEXT("買い物・投資用の現金を引出"), 10000, true, false, false);
        Row(TEXT("手持ち全額 → 自宅金庫"), TEXT("オフラインでも安全に保管"), -1, false, true, false);
        Row(TEXT("自宅金庫 → ¥10,000 出金"), TEXT("手持ち現金へ戻す"), 10000, false, false, false);
    } else if (Tab == 1) {
        Body->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f)
        [NRUI::GlassCard(
            SNew(SHorizontalBox)
                + SHorizontalBox::Slot().FillWidth(1.f)
                [SNew(SVerticalBox)
                    + SVerticalBox::Slot().AutoHeight()[NRUI::Text(TEXT("ナイト・カフェ 1号店"), 17.f, NRUI::Color::TextPrimary, true)]
                    + SVerticalBox::Slot().AutoHeight().Padding(0.f, 3.f)[NRUI::Text(FString::Printf(TEXT("改装 Lv.%d/10  ・  メニュー Lv.%d/6  ・  効率 %s / 時"),
                        E.ShopLevel, E.MenuTier, *NREconomy::FormatYen(FMath::RoundToInt64(E.ShopHourlyRate()))), 12.f, NRUI::Color::TextSecondary)]]
                + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
                [NRUI::Badge(FString::Printf(TEXT("未回収 %s"), *NREconomy::FormatYen(FMath::FloorToInt64(E.PendingShopYen))), NRUI::Color::AccentMint, 12.f)],
            FMargin(16.f, 12.f), NRUI::Color::SurfacePanel, FLinearColor(0.227f, 0.839f, 0.620f, 0.35f))];
        auto Action = [&](const FString& Label, bool Primary, TFunction<void()> Fn) {
            Body->AddSlot().AutoHeight().Padding(0.f, 4.f)
            [Primary
                ? NRUI::PrimaryBtn(Label, [Fn = MoveTemp(Fn)]() { Fn(); NREconomy::Save(); if (State().GM.IsValid()) OpenEconomyHub(State().GM.Get(), 1); return FReply::Handled(); }, 40.f)
                : NRUI::SecondaryBtn(Label, [Fn = MoveTemp(Fn)]() { Fn(); NREconomy::Save(); if (State().GM.IsValid()) OpenEconomyHub(State().GM.Get(), 1); return FReply::Handled(); }, 38.f, true, NRUI::Color::AccentGold)];
        };
        Action(TEXT("放置収益を銀行口座へ回収（保護＋経営P獲得）"), true, []() { NREconomy::Get().CollectShop(true); });
        Action(FString::Printf(TEXT("店を改装する（消費: %d 経営P → 効率 +45%%）"), E.RenovateCostPts()), false, []() { NREconomy::Get().Renovate(); });
        Action(FString::Printf(TEXT("新メニューを追加（消費: %d 経営P → 効率 +55%%）"), E.MenuCostPts()), false, []() { NREconomy::Get().UpgradeMenu(); });
        Action(TEXT("カフェ調理ミニゲームで経営Pと現金を稼ぐ →"), false, []() { if (State().GM.IsValid()) OpenEconomyHub(State().GM.Get(), 3); });
    } else if (Tab == 2) {
        Body->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f)
        [SNew(SHorizontalBox)
            + SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
            [NRUI::Text(FString::Printf(TEXT("家賃合計 %s / 時   ・   未回収家賃 %s"),
                *NREconomy::FormatYen(FMath::RoundToInt64(E.RentHourlyRate())),
                *NREconomy::FormatYen(FMath::FloorToInt64(E.PendingRentYen))), 13.f, NRUI::Color::AccentMint, true)]
            + SHorizontalBox::Slot().AutoWidth()
            [SNew(SBox).WidthOverride(196.f)
                [NRUI::PrimaryBtn(TEXT("未回収家賃を銀行へ入金"), []() { NREconomy::Get().CollectRent(true); NREconomy::Save(); if (State().GM.IsValid()) OpenEconomyHub(State().GM.Get(), 2); return FReply::Handled(); }, 32.f)]]];
        for (int32 I = 0; I < 5; ++I) {
            const int64 Price = NREconomy::FState::MarketPrice(I, NowUtc);
            const double Pct = NREconomy::FState::MarketDeltaPct(I, NowUtc);
            const bool Ow = E.Owned[I];
            Body->AddSlot().AutoHeight().Padding(0.f, 3.f)
            [NRUI::GlassCard(
                SNew(SHorizontalBox)
                    + SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
                    [SNew(SHorizontalBox)
                        + SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 8.f, 0.f)[NRUI::Text(NREconomy::kProperties[I].Name, 14.f, NRUI::Color::TextPrimary, true)]
                        + SHorizontalBox::Slot().AutoWidth()[Ow ? NRUI::Badge(TEXT("所有中"), NRUI::Color::AccentMint, 10.f) : SNew(SSpacer)]]
                    + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10.f, 0.f)
                    [NRUI::Text(FString::Printf(TEXT("%s  (%+.1f%%)"), *NREconomy::FormatYen(Price), Pct), 13.f, Pct >= 0 ? NRUI::Color::AccentMint : NRUI::Color::AccentCoral, true)]
                    + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10.f, 0.f)
                    [NRUI::Text(FString::Printf(TEXT("家賃 %s/時"), *NREconomy::FormatYen(FMath::RoundToInt64(NREconomy::kProperties[I].RentPerHour))), 12.f, NRUI::Color::TextMuted)]
                    + SHorizontalBox::Slot().AutoWidth()
                    [SNew(SBox).WidthOverride(84.f)
                        [Ow
                            ? NRUI::PrimaryBtn(TEXT("売却"), [I]() { NREconomy::Get().SellProperty(I, FDateTime::UtcNow().ToUnixTimestamp()); NREconomy::Save(); if (State().GM.IsValid()) OpenEconomyHub(State().GM.Get(), 2); return FReply::Handled(); }, 30.f, true, NRUI::Color::AccentCoral, FLinearColor::White)
                            : NRUI::PrimaryBtn(TEXT("購入"), [I]() { NREconomy::Get().BuyProperty(I, FDateTime::UtcNow().ToUnixTimestamp()); NREconomy::Save(); if (State().GM.IsValid()) OpenEconomyHub(State().GM.Get(), 2); return FReply::Handled(); }, 30.f)]],
                FMargin(14.f, 8.f), Ow ? FLinearColor(0.227f, 0.839f, 0.620f, 0.08f) : NRUI::Color::SurfaceCard,
                Ow ? FLinearColor(0.227f, 0.839f, 0.620f, 0.45f) : NRUI::Color::Hairline)];
        }
    } else if (Tab == 3) {
        if (!E.bCafePlaying) { E.bCafePlaying = true; E.CafeOrderIdx = FMath::RandRange(0, 3); E.CafeOrderDeadline = NowSec + 8.0; }
        Body->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 12.f)
        [NRUI::GlassCard(
            SNew(SHorizontalBox)
                + SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[NRUI::Text(FString::Printf(TEXT("注文:  %s"), NREconomy::kCafeItems[E.CafeOrderIdx]), 20.f, NRUI::Color::AccentGold, true)]
                + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[NRUI::Badge(FString::Printf(TEXT("連続 %d"), E.CafeStreak), NRUI::Color::AccentTeal, 12.f)],
            FMargin(18.f, 14.f), NRUI::Color::SurfacePanel, FLinearColor(0.941f, 0.761f, 0.294f, 0.45f))];
        auto Grid = SNew(SHorizontalBox);
        for (int32 I = 0; I < 4; ++I) {
            Grid->AddSlot().FillWidth(1.f).Padding(4.f, 0.f)
            [NRUI::SecondaryBtn(NREconomy::kCafeItems[I], [I]() {
                auto& Ec = NREconomy::Get();
                const double T = FPlatformTime::Seconds();
                if (I == Ec.CafeOrderIdx) {
                    const bool Fast = (T <= Ec.CafeOrderDeadline);
                    Ec.CafeStreak++;
                    const int64 Pay = 1400 + Ec.CafeStreak * 300 + (Fast ? 800 : 0) + Ec.MenuTier * 250;
                    const int32 Pts = Fast ? 4 : 2;
                    Ec.HandCash += Pay; Ec.TotalEarned += Pay; Ec.BusinessPoints += Pts;
                    State().StatusMsg = FString::Printf(TEXT("提供成功  +%s  /  +%d 経営P %s"), *NREconomy::FormatYen(Pay), Pts, Fast ? TEXT("PERFECT") : TEXT(""));
                } else {
                    Ec.CafeStreak = 0;
                    State().StatusMsg = TEXT("注文ミス — 連続ボーナスリセット");
                }
                Ec.CafeOrderIdx = FMath::RandRange(0, 3);
                Ec.CafeOrderDeadline = T + 7.5;
                NREconomy::Save();
                if (State().GM.IsValid()) OpenEconomyHub(State().GM.Get(), 3);
                return FReply::Handled();
            }, 82.f, true, NRUI::Color::AccentMint)];
        }
        Body->AddSlot().AutoHeight()[Grid];
        if (!State().StatusMsg.IsEmpty()) Body->AddSlot().AutoHeight().Padding(0.f, 10.f)[NRUI::Text(State().StatusMsg, 14.f, NRUI::Color::AccentMint, true)];
    } else if (Tab == 4) {
        Body->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 12.f)
        [NRUI::GlassCard(
            NRUI::Text(E.bTaxiActive
                ? FString::Printf(TEXT("乗客を案内中です。報酬 %s（目的地へ近づくと自動精算されます）"), *NREconomy::FormatYen(E.TaxiReward))
                : TEXT("配車リクエスト待機中。開始すると周辺の乗客と目的地が設定されます。"),
                14.f, NRUI::Color::TextPrimary, false, true), FMargin(16.f))];
        Body->AddSlot().AutoHeight()
        [NRUI::PrimaryBtn(E.bTaxiActive ? TEXT("新しい乗客を受注し直す") : TEXT("タクシー配車を開始"), []() {
            auto& Ec = NREconomy::Get();
            if (State().GM.IsValid() && State().GM->GetWorld()) {
                if (auto* PC = State().GM->GetWorld()->GetFirstPlayerController()) {
                    if (APawn* P = PC->GetPawn()) {
                        const FVector Dir = FRotator(0, FMath::FRandRange(0.f, 360.f), 0).Vector();
                        const float Dist = FMath::FRandRange(18000.f, 52000.f);
                        Ec.bTaxiActive = true;
                        Ec.TaxiTarget = P->GetActorLocation() + Dir * Dist;
                        Ec.TaxiReward = FMath::RoundToInt64(Dist * 0.16) + 2500;
                        Ec.TaxiStartTime = FPlatformTime::Seconds();
                        Ec.Toast(FString::Printf(TEXT("タクシー配車開始 %.0fm / 報酬 %s"), Dist * 0.01f, *NREconomy::FormatYen(Ec.TaxiReward)), Ec.TaxiStartTime, 5.0);
                    }
                }
            }
            CloseAll();
            return FReply::Handled();
        }, 44.f)];
    }
}

inline void OpenEconomyHub(ANRGameMode* GM, int32 Tab) {
    if (!GM || !GM->GetWorld()) return;
    CloseAll();
    auto* PC = GM->GetWorld()->GetFirstPlayerController();
    auto* VP = GM->GetWorld()->GetGameViewport();
    if (!PC || !VP) return;
    auto& S = State();
    S.GM = GM; S.Viewport = VP; S.bHubOpen = true; S.HubTab = FMath::Clamp(Tab, 0, 4);

    auto Body = SNew(SVerticalBox);
    BuildHubContent(Body);

    auto Tabs = SNew(SHorizontalBox);
    const TCHAR* Names[] = {TEXT("銀行・金庫"), TEXT("経営シム"), TEXT("不動産"), TEXT("カフェ仕事"), TEXT("タクシー")};
    for (int32 I = 0; I < 5; ++I) {
        const bool Act = (S.HubTab == I);
        Tabs->AddSlot().FillWidth(1.f).Padding(3.f, 0.f)
        [Act
            ? NRUI::PrimaryBtn(Names[I], [I]() { if (State().GM.IsValid()) OpenEconomyHub(State().GM.Get(), I); return FReply::Handled(); }, 34.f)
            : NRUI::SecondaryBtn(Names[I], [I]() { if (State().GM.IsValid()) OpenEconomyHub(State().GM.Get(), I); return FReply::Handled(); }, 34.f)];
    }

    S.Widget = NRUI::ModalShell(
        TEXT("NIGHT RELAY OS  •  IN-GAME ECONOMY"), TEXT("資産・経営・ビジネス"), 880.f,
        NRUI::Keycap(TEXT("F2"), NRUI::Color::AccentGold),
        NRUI::GlassCard(Tabs, FMargin(4.f), NRUI::Color::SurfacePanel, NRUI::Color::Hairline, NRUI::Radius::Card),
        Body, []() { CloseAll(); }, NRUI::Color::AccentGold);

    VP->AddViewportWidgetContent(S.Widget.ToSharedRef(), 1200);
    PC->bShowMouseCursor = true;
    FInputModeUIOnly In; In.SetWidgetToFocus(S.Widget);
    PC->SetInputMode(In);
}

} // namespace NRGameplayUI
