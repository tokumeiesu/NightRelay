#pragma once
#include "CoreMinimal.h"
#include "NREconomy.h"
#include "NRGameMode.h"
#include "NRSlateHUD.h"
#include "NRWeather.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

// Clean interactive Slate overlays for:
// 1. Time & Weather Radial Dial (Image 4 style — triggered by clicking clock or F4)
// 2. Unified Economy/Work Hub (Bank, Home Safe, Business Sim, Real Estate, Cafe Minigame, Taxi) — [B] or Phone
namespace NRGameplayUI {

struct FUIState {
    TWeakObjectPtr<UGameViewportClient> Viewport;
    TWeakObjectPtr<ANRGameMode> GM;
    TSharedPtr<SWidget> Widget;
    TArray<TSharedPtr<FSlateBrush>> Brushes;
    TArray<TSharedPtr<FButtonStyle>> Styles;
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

inline const FSlateBrush* Box(FLinearColor Fill, float R = 10.f, FLinearColor Out = FLinearColor::Transparent, float T = 0.f) {
    auto B = MakeShared<FSlateRoundedBoxBrush>(Fill, R);
    if (T > 0.f && Out.A > 0.f) B->OutlineSettings = FSlateBrushOutlineSettings(R, FSlateColor(Out), T);
    State().Brushes.Add(B);
    return &B.Get();
}
inline const FButtonStyle* Btn(FLinearColor N, FLinearColor H, FLinearColor P, FLinearColor O, float R = 10.f) {
    auto S = MakeShared<FButtonStyle>(FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("Button"));
    S->SetNormal(*Box(N, R, O, 1.2f));
    S->SetHovered(*Box(H, R, FLinearColor(O.R, O.G, O.B, 1.f), 1.6f));
    S->SetPressed(*Box(P, R, O, 1.2f));
    State().Styles.Add(S);
    return &S.Get();
}
inline TSharedRef<SWidget> Txt(const FString& T, int32 Size = 15, FLinearColor Col = FLinearColor(.94f,.96f,1.f), bool Bold = false) {
    return SNew(STextBlock).Text(FText::FromString(T)).ColorAndOpacity(Col).Font(NRSlateHUD::GetFont(Size, Bold));
}
inline void CloseAll() {
    auto& S = State();
    if (S.Viewport.IsValid() && S.Widget.IsValid()) {
        S.Viewport->RemoveViewportWidgetContent(S.Widget.ToSharedRef());
    }
    if (S.GM.IsValid()) {
        if (auto* PC = S.GM->GetWorld()->GetFirstPlayerController()) {
            PC->bShowMouseCursor = false;
            FInputModeGameOnly GMInput;
            PC->SetInputMode(GMInput);
        }
    }
    S.Widget.Reset();
    S.Brushes.Reset();
    S.Styles.Reset();
    S.bClockOpen = false;
    S.bHubOpen = false;
}

// Custom draggable 24h circular dial matching Image 4
class SRingDial final : public SLeafWidget {
public:
    SLATE_BEGIN_ARGS(SRingDial) {}
    SLATE_END_ARGS()
    void Construct(const FArguments&) {}
    virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(320.f, 320.f); }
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
        // Top (12:00 / Noon) = 0 deg, clockwise 24h clock
        float Ang = FMath::Atan2(D.X, -D.Y);
        if (Ang < 0.f) Ang += 2.f * PI;
        const float Hour = FMath::Fmod(12.f + Ang * 12.f / PI, 24.f);
        State().TargetHour = FMath::RoundToFloat(Hour * 2.f) * 0.5f;
    }
    virtual int32 OnPaint(const FPaintArgs&, const FGeometry& G, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override {
        const FVector2D C = G.GetLocalSize() * 0.5f;
        const float R = 122.f;
        auto Pt = [&](float H, float Rad) -> FVector2D {
            const float A = (H - 12.f) * PI / 12.f;
            return C + FVector2D(FMath::Sin(A) * Rad, -FMath::Cos(A) * Rad);
        };
        // Outer dark bezel
        TArray<FVector2D> Ring;
        for (int32 I = 0; I <= 64; ++I) Ring.Add(C + FVector2D(FMath::Cos(I * 2.f * PI / 64.f), FMath::Sin(I * 2.f * PI / 64.f)) * (R + 18.f));
        FSlateDrawElement::MakeLines(Out, Layer, G.ToPaintGeometry(), Ring, ESlateDrawEffect::None, FLinearColor(.08f,.10f,.16f,.95f), true, 36.f);
        // Active magenta/cyan arc from StartHour to TargetHour
        const float SH = State().StartHour;
        float Span = FMath::Fmod(State().TargetHour - SH + 24.f, 24.f);
        if (Span < 0.25f) Span = 24.f;
        TArray<FVector2D> Arc;
        for (int32 I = 0; I <= 48; ++I) Arc.Add(Pt(SH + Span * I / 48.f, R));
        FSlateDrawElement::MakeLines(Out, Layer + 1, G.ToPaintGeometry(), Arc, ESlateDrawEffect::None, FLinearColor(.95f,.06f,.48f,1.f), true, 16.f);
        // Tick marks
        for (int32 H = 0; H < 24; ++H) {
            FSlateDrawElement::MakeLines(Out, Layer + 2, G.ToPaintGeometry(), {Pt(float(H), R - 16.f), Pt(float(H), R - (H % 6 == 0 ? 27.f : 21.f))},
                ESlateDrawEffect::None, H % 6 == 0 ? FLinearColor(1.f,.92f,.4f,1.f) : FLinearColor(.6f,.68f,.78f,.55f), true, H % 6 == 0 ? 2.5f : 1.2f);
        }
        // Start & Target knobs
        auto DrawKnob = [&](float H, FLinearColor Col) {
            const FVector2D P = Pt(H, R);
            TArray<FVector2D> K;
            for (int32 I = 0; I <= 16; ++I) K.Add(P + FVector2D(FMath::Cos(I * 2.f * PI / 16.f), FMath::Sin(I * 2.f * PI / 16.f)) * 10.f);
            FSlateDrawElement::MakeLines(Out, Layer + 3, G.ToPaintGeometry(), K, ESlateDrawEffect::None, Col, true, 6.f);
        };
        DrawKnob(SH, FLinearColor(.96f,.92f,.18f,1.f));
        DrawKnob(State().TargetHour, FLinearColor(1.f,1.f,1.f,1.f));
        return Layer + 4;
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

    auto BuildWeatherBtn = [&](const TCHAR* Label, int32 Id) -> TSharedRef<SWidget> {
        const bool Act = (S.SelectedWeather == Id);
        const FLinearColor Fill = Act ? FLinearColor(.11f,.54f,.88f,.95f) : FLinearColor(.10f,.12f,.18f,.92f);
        const FLinearColor Border = Act ? FLinearColor(.35f,.92f,1.f,1.f) : FLinearColor(.30f,.36f,.48f,.65f);
        return SNew(SBox).WidthOverride(150.f).HeightOverride(44.f)
            [SNew(SButton).ButtonStyle(Btn(Fill, Fill * 1.15f, Fill * 0.9f, Border, 22.f))
                .HAlign(HAlign_Center).VAlign(VAlign_Center)
                .OnClicked_Lambda([Id]() {
                    State().SelectedWeather = Id;
                    if (State().GM.IsValid()) OpenClockDial(State().GM.Get(), true);
                    return FReply::Handled();
                })
                [Txt(Label, 15, FLinearColor::White, Act)]];
    };

    S.Widget = SNew(SOverlay)
        + SOverlay::Slot().HAlign(HAlign_Fill).VAlign(VAlign_Fill)
        [SNew(SBorder).BorderImage(Box(FLinearColor(.02f,.05f,.14f,.58f), 0.f)).Padding(24.f)
            [SNew(SVerticalBox)
                + SVerticalBox::Slot().AutoHeight()
                [SNew(SHorizontalBox)
                    + SHorizontalBox::Slot().AutoWidth()[Txt(TEXT("時間調整・天気"), 24, FLinearColor::White, true)]
                    + SHorizontalBox::Slot().FillWidth(1.f)[SNew(SSpacer)]
                    + SHorizontalBox::Slot().AutoWidth()
                    [SNew(SBox).WidthOverride(42.f).HeightOverride(42.f)
                        [SNew(SButton).ButtonStyle(Btn(FLinearColor(.10f,.12f,.18f,.85f), FLinearColor(.25f,.28f,.38f,1.f), FLinearColor(.06f,.08f,.12f,1.f), FLinearColor(.5f,.55f,.65f,.6f), 21.f))
                            .HAlign(HAlign_Center).VAlign(VAlign_Center)
                            .OnClicked_Lambda([]() { CloseAll(); return FReply::Handled(); })
                            [Txt(TEXT("×"), 20, FLinearColor::White, true)]]]]
                + SVerticalBox::Slot().FillHeight(1.f).HAlign(HAlign_Center).VAlign(VAlign_Center)
                [SNew(SOverlay)
                    + SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)[SNew(SRingDial)]
                    + SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
                    [SNew(SVerticalBox)
                        + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
                        [SNew(STextBlock).Font(NRSlateHUD::GetFont(13, true)).ColorAndOpacity(FLinearColor(.95f,.55f,.75f))
                            .Text_Lambda([]() {
                                return FText::FromString(State().TargetHour < State().StartHour ? TEXT("翌日") : TEXT("本日"));
                            })]
                        + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 6)
                        [SNew(STextBlock).Font(NRSlateHUD::GetFont(22, true)).ColorAndOpacity(FLinearColor::White)
                            .Text_Lambda([]() {
                                const int32 A = FMath::FloorToInt(State().StartHour * 60.f) % 1440;
                                const int32 B = FMath::FloorToInt(State().TargetHour * 60.f) % 1440;
                                return FText::FromString(FString::Printf(TEXT("%02d:%02d  >  %02d:%02d"), A/60, A%60, B/60, B%60));
                            })]
                        + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
                        [Txt(TEXT("円環をドラッグして時刻を選択"), 12, FLinearColor(.7f,.78f,.88f))]]]
                + SVerticalBox::Slot().AutoHeight().Padding(0, 12)
                [SNew(SBorder).BorderImage(Box(FLinearColor(.04f,.06f,.11f,.92f), 16.f, FLinearColor(.25f,.32f,.45f,.6f), 1.f)).Padding(16.f)
                    [SNew(SHorizontalBox)
                        + SHorizontalBox::Slot().AutoWidth().Padding(6,0)[BuildWeatherBtn(TEXT("ランダム"), 0)]
                        + SHorizontalBox::Slot().AutoWidth().Padding(6,0)[BuildWeatherBtn(TEXT("晴れ"), 1)]
                        + SHorizontalBox::Slot().AutoWidth().Padding(6,0)[BuildWeatherBtn(TEXT("雨"), 2)]
                        + SHorizontalBox::Slot().AutoWidth().Padding(6,0)[BuildWeatherBtn(TEXT("雪"), 3)]
                        + SHorizontalBox::Slot().FillWidth(1.f)[SNew(SSpacer)]
                        + SHorizontalBox::Slot().AutoWidth().Padding(8,0)
                        [SNew(SBox).WidthOverride(140.f).HeightOverride(44.f)
                            [SNew(SButton).ButtonStyle(Btn(FLinearColor(.96f,.78f,.30f,1.f), FLinearColor(1.f,.85f,.42f,1.f), FLinearColor(.84f,.66f,.20f,1.f), FLinearColor(.96f,.78f,.30f,1.f), 22.f))
                                .HAlign(HAlign_Center).VAlign(VAlign_Center)
                                .OnClicked_Lambda([]() {
                                    auto& St = State();
                                    if (St.GM.IsValid()) {
                                        St.GM->SetHour(St.TargetHour);
                                        // Map 0=Random, 1=Clear, 2=Rain, 3=Snow -> NRWeather (0=Auto, 1=Clear, 3=Rain, 4=Snow)
                                        const int32 WMap[] = {0, 1, 3, 4};
                                        NRWeather::SetMode(WMap[FMath::Clamp(St.SelectedWeather, 0, 3)]);
                                    }
                                    CloseAll();
                                    return FReply::Handled();
                                })
                                [Txt(TEXT("確定"), 17, FLinearColor(.08f,.09f,.12f,1.f), true)]]]]]]];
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

    // Header summary strip
    Body->AddSlot().AutoHeight().Padding(0, 0, 0, 12)
    [SNew(SBorder).BorderImage(Box(FLinearColor(.04f,.07f,.13f,.95f), 10.f, FLinearColor(.20f,.38f,.50f,.6f), 1.f)).Padding(12.f)
        [SNew(SHorizontalBox)
            + SHorizontalBox::Slot().FillWidth(1.f)[Txt(FString::Printf(TEXT("手持ち: %s"), *NREconomy::FormatYen(E.HandCash)), 16, FLinearColor(1.f,.82f,.32f), true)]
            + SHorizontalBox::Slot().FillWidth(1.f)[Txt(FString::Printf(TEXT("銀行(保護): %s"), *NREconomy::FormatYen(E.BankBalance)), 15, FLinearColor(.38f,.96f,.80f), true)]
            + SHorizontalBox::Slot().FillWidth(1.f)[Txt(FString::Printf(TEXT("自宅金庫(保護): %s"), *NREconomy::FormatYen(E.HomeSafe)), 15, FLinearColor(.68f,.84f,1.f), true)]
            + SHorizontalBox::Slot().AutoWidth()[Txt(FString::Printf(TEXT("経営P: %d"), E.BusinessPoints), 15, FLinearColor(.95f,.55f,.92f), true)]]];

    if (Tab == 0) {
        Body->AddSlot().AutoHeight().Padding(0, 6)[Txt(TEXT("※ 死亡（WASTED）・逮捕（BUSTED）時に失うのは「手持ち現金」のみです。銀行と自宅金庫の資産は保護されます。"), 13, FLinearColor(.80f,.86f,.94f))];
        auto Row = [&](const FString& Label, int64 Amt, bool ToBank, bool Deposit) {
            Body->AddSlot().AutoHeight().Padding(0, 5)
            [SNew(SBox).HeightOverride(44.f)[SNew(SButton).ButtonStyle(Btn(FLinearColor(.06f,.14f,.24f,.95f), FLinearColor(.10f,.24f,.38f,1.f), FLinearColor(.04f,.10f,.18f,1.f), FLinearColor(.30f,.78f,.86f,.8f), 10.f))
                .HAlign(HAlign_Center).VAlign(VAlign_Center)
                .OnClicked_Lambda([Amt, ToBank, Deposit]() {
                    auto& Ec = NREconomy::Get();
                    int64& Pool = ToBank ? Ec.BankBalance : Ec.HomeSafe;
                    if (Deposit) {
                        const int64 Move = Amt < 0 ? Ec.HandCash : FMath::Min(Ec.HandCash, Amt);
                        Ec.HandCash -= Move; Pool += Move;
                    } else {
                        const int64 Move = Amt < 0 ? Pool : FMath::Min(Pool, Amt);
                        Pool -= Move; Ec.HandCash += Move;
                    }
                    NREconomy::Save();
                    if (State().GM.IsValid()) OpenEconomyHub(State().GM.Get(), 0);
                    return FReply::Handled();
                })[Txt(Label, 15, FLinearColor::White, true)]]];
        };
        Row(TEXT("手持ち全額 → 銀行へ預ける"), -1, true, true);
        Row(TEXT("銀行から ¥10,000 引き出す"), 10000, true, false);
        Row(TEXT("手持ち ¥10,000 → 自宅金庫へ保管"), 10000, false, true);
        Row(TEXT("手持ち全額 → 自宅金庫へ保管"), -1, false, true);
        Row(TEXT("自宅金庫から ¥10,000 取り出す"), 10000, false, false);
    } else if (Tab == 1) {
        Body->AddSlot().AutoHeight().Padding(0, 4)[Txt(FString::Printf(TEXT("ナイト・カフェ 1号店  |  改装 Lv.%d/10  |  メニュー Lv.%d/6"), E.ShopLevel, E.MenuTier), 18, FLinearColor::White, true)];
        Body->AddSlot().AutoHeight().Padding(0, 4)[Txt(FString::Printf(TEXT("実時間放置効率: %s / 時  |  未回収収益: %s"), *NREconomy::FormatYen(FMath::RoundToInt64(E.ShopHourlyRate())), *NREconomy::FormatYen(FMath::FloorToInt64(E.PendingShopYen))), 15, FLinearColor(.38f,.96f,.80f))];
        auto Action = [&](const FString& Label, TFunction<void()> Fn) {
            Body->AddSlot().AutoHeight().Padding(0, 5)
            [SNew(SBox).HeightOverride(44.f)[SNew(SButton).ButtonStyle(Btn(FLinearColor(.08f,.18f,.28f,.95f), FLinearColor(.14f,.28f,.44f,1.f), FLinearColor(.06f,.12f,.20f,1.f), FLinearColor(.96f,.78f,.30f,.8f), 10.f))
                .HAlign(HAlign_Center).VAlign(VAlign_Center)
                .OnClicked_Lambda([Fn = MoveTemp(Fn)]() { Fn(); NREconomy::Save(); if (State().GM.IsValid()) OpenEconomyHub(State().GM.Get(), 1); return FReply::Handled(); })
                [Txt(Label, 15, FLinearColor::White, true)]]];
        };
        Action(TEXT("放置収益を銀行へ回収（保護＋経営P獲得）"), []() { NREconomy::Get().CollectShop(true); });
        Action(TEXT("放置収益を手持ちで回収（＋経営P獲得）"), []() { NREconomy::Get().CollectShop(false); });
        Action(FString::Printf(TEXT("店を改装する（消費: %d 経営P → 効率 +45%%）"), E.RenovateCostPts()), []() { NREconomy::Get().Renovate(); });
        Action(FString::Printf(TEXT("新メニューを追加（消費: %d 経営P → 効率 +55%%）"), E.MenuCostPts()), []() { NREconomy::Get().UpgradeMenu(); });
        Action(TEXT("今すぐカフェ仕事で経営Pと手持ちを稼ぐ →"), []() { if (State().GM.IsValid()) OpenEconomyHub(State().GM.Get(), 3); });
    } else if (Tab == 2) {
        Body->AddSlot().AutoHeight().Padding(0, 4)[Txt(FString::Printf(TEXT("家賃収入合計: %s / 時  |  未回収家賃: %s"), *NREconomy::FormatYen(FMath::RoundToInt64(E.RentHourlyRate())), *NREconomy::FormatYen(FMath::FloorToInt64(E.PendingRentYen))), 15, FLinearColor(.38f,.96f,.80f))];
        Body->AddSlot().AutoHeight().Padding(0, 4)
        [SNew(SBox).HeightOverride(38.f)[SNew(SButton).ButtonStyle(Btn(FLinearColor(.08f,.24f,.20f,.95f), FLinearColor(.12f,.36f,.30f,1.f), FLinearColor(.06f,.16f,.14f,1.f), FLinearColor(.38f,.96f,.80f,1.f), 8.f))
            .HAlign(HAlign_Center).VAlign(VAlign_Center)
            .OnClicked_Lambda([]() { NREconomy::Get().CollectRent(true); NREconomy::Save(); if (State().GM.IsValid()) OpenEconomyHub(State().GM.Get(), 2); return FReply::Handled(); })
            [Txt(TEXT("未回収の家賃を銀行へまとめて入金"), 14, FLinearColor::White, true)]]];
        for (int32 I = 0; I < 5; ++I) {
            const int64 Price = NREconomy::FState::MarketPrice(I, NowUtc);
            const double Pct = NREconomy::FState::MarketDeltaPct(I, NowUtc);
            const bool Ow = E.Owned[I];
            Body->AddSlot().AutoHeight().Padding(0, 3)
            [SNew(SBorder).BorderImage(Box(Ow ? FLinearColor(.05f,.16f,.18f,.92f) : FLinearColor(.06f,.08f,.14f,.92f), 8.f, Ow ? FLinearColor(.38f,.96f,.80f,.7f) : FLinearColor(.25f,.32f,.45f,.5f), 1.f)).Padding(FMargin(12, 8))
                [SNew(SHorizontalBox)
                    + SHorizontalBox::Slot().FillWidth(1.f)[Txt(FString::Printf(TEXT("%s  %s"), NREconomy::kProperties[I].Name, Ow ? TEXT("[所有中]") : TEXT("")), 14, FLinearColor::White, true)]
                    + SHorizontalBox::Slot().AutoWidth().Padding(8,0)[Txt(FString::Printf(TEXT("%s (%+.1f%%)"), *NREconomy::FormatYen(Price), Pct), 14, Pct >= 0 ? FLinearColor(.38f,.96f,.72f) : FLinearColor(1.f,.45f,.45f))]
                    + SHorizontalBox::Slot().AutoWidth().Padding(8,0)[Txt(FString::Printf(TEXT("家賃 %s/時"), *NREconomy::FormatYen(FMath::RoundToInt64(NREconomy::kProperties[I].RentPerHour))), 13, FLinearColor(.80f,.86f,.94f))]
                    + SHorizontalBox::Slot().AutoWidth()
                    [SNew(SBox).WidthOverride(88.f).HeightOverride(30.f)
                        [SNew(SButton).ButtonStyle(Btn(Ow ? FLinearColor(.55f,.18f,.20f,.95f) : FLinearColor(.96f,.78f,.30f,1.f), Ow ? FLinearColor(.75f,.24f,.26f,1.f) : FLinearColor(1.f,.86f,.42f,1.f), FLinearColor(.3f,.1f,.1f,1.f), FLinearColor::White, 6.f))
                            .HAlign(HAlign_Center).VAlign(VAlign_Center)
                            .OnClicked_Lambda([I, Ow]() {
                                auto& Ec = NREconomy::Get();
                                const int64 Now = FDateTime::UtcNow().ToUnixTimestamp();
                                if (Ow) Ec.SellProperty(I, Now); else Ec.BuyProperty(I, Now);
                                NREconomy::Save();
                                if (State().GM.IsValid()) OpenEconomyHub(State().GM.Get(), 2);
                                return FReply::Handled();
                            })[Txt(Ow ? TEXT("売却") : TEXT("購入"), 13, Ow ? FLinearColor::White : FLinearColor(.08f,.09f,.12f), true)]]]]];
        }
    } else if (Tab == 3) {
        if (!E.bCafePlaying) {
            E.bCafePlaying = true;
            E.CafeOrderIdx = FMath::RandRange(0, 3);
            E.CafeOrderDeadline = NowSec + 8.0;
        }
        Body->AddSlot().AutoHeight().Padding(0, 6)[Txt(FString::Printf(TEXT("現在の注文: 【 %s 】   連続成功: %d 回"), NREconomy::kCafeItems[E.CafeOrderIdx], E.CafeStreak), 22, FLinearColor(1.f,.86f,.36f), true)];
        Body->AddSlot().AutoHeight().Padding(0, 4)[Txt(TEXT("注文と同じメニューを素早くタップして提供！手持ち現金＋経営ポイントを獲得できます。"), 13, FLinearColor(.80f,.86f,.94f))];
        auto Grid = SNew(SHorizontalBox);
        for (int32 I = 0; I < 4; ++I) {
            Grid->AddSlot().FillWidth(1.f).Padding(5, 8)
            [SNew(SBox).HeightOverride(84.f)[SNew(SButton).ButtonStyle(Btn(FLinearColor(.08f,.16f,.26f,.96f), FLinearColor(.14f,.30f,.46f,1.f), FLinearColor(.05f,.10f,.18f,1.f), FLinearColor(.38f,.96f,.80f,.8f), 12.f))
                .HAlign(HAlign_Center).VAlign(VAlign_Center)
                .OnClicked_Lambda([I]() {
                    auto& Ec = NREconomy::Get();
                    const double T = FPlatformTime::Seconds();
                    if (I == Ec.CafeOrderIdx) {
                        const bool Fast = (T <= Ec.CafeOrderDeadline);
                        Ec.CafeStreak++;
                        const int64 Pay = 1400 + Ec.CafeStreak * 300 + (Fast ? 800 : 0) + Ec.MenuTier * 250;
                        const int32 Pts = Fast ? 4 : 2;
                        Ec.HandCash += Pay; Ec.TotalEarned += Pay; Ec.BusinessPoints += Pts;
                        State().StatusMsg = FString::Printf(TEXT("提供成功！ +%s / +%d 経営P %s"), *NREconomy::FormatYen(Pay), Pts, Fast ? TEXT("(PERFECT)") : TEXT(""));
                    } else {
                        Ec.CafeStreak = 0;
                        State().StatusMsg = TEXT("注文ミス！連続ボーナスがリセットされました");
                    }
                    Ec.CafeOrderIdx = FMath::RandRange(0, 3);
                    Ec.CafeOrderDeadline = T + 7.5;
                    NREconomy::Save();
                    if (State().GM.IsValid()) OpenEconomyHub(State().GM.Get(), 3);
                    return FReply::Handled();
                })[Txt(NREconomy::kCafeItems[I], 16, FLinearColor::White, true)]]];
        }
        Body->AddSlot().AutoHeight()[Grid];
        if (!State().StatusMsg.IsEmpty()) Body->AddSlot().AutoHeight().Padding(0, 8)[Txt(State().StatusMsg, 15, FLinearColor(.38f,.96f,.80f), true)];
    } else if (Tab == 4) {
        Body->AddSlot().AutoHeight().Padding(0, 6)[Txt(E.bTaxiActive ? FString::Printf(TEXT("乗客を案内中！報酬: %s（目的地へ到達すると自動精算）"), *NREconomy::FormatYen(E.TaxiReward)) : TEXT("タクシー配車待機中（開始すると近くの乗客と目的地が設定されます）"), 16, FLinearColor::White, true)];
        Body->AddSlot().AutoHeight().Padding(0, 8)
        [SNew(SBox).HeightOverride(48.f)[SNew(SButton).ButtonStyle(Btn(FLinearColor(.96f,.78f,.30f,1.f), FLinearColor(1.f,.86f,.42f,1.f), FLinearColor(.84f,.66f,.20f,1.f), FLinearColor(.96f,.78f,.30f,1.f), 10.f))
            .HAlign(HAlign_Center).VAlign(VAlign_Center)
            .OnClicked_Lambda([]() {
                auto& Ec = NREconomy::Get();
                if (State().GM.IsValid()) {
                    if (auto* PC = State().GM->GetWorld()->GetFirstPlayerController()) {
                        if (APawn* P = PC->GetPawn()) {
                            const FVector Dir = FRotator(0, FMath::FRandRange(0.f, 360.f), 0).Vector();
                            const float Dist = FMath::FRandRange(18000.f, 52000.f);
                            Ec.bTaxiActive = true;
                            Ec.TaxiTarget = P->GetActorLocation() + Dir * Dist;
                            Ec.TaxiReward = FMath::RoundToInt64(Dist * 0.16) + 2500;
                            Ec.TaxiStartTime = FPlatformTime::Seconds();
                            Ec.Toast(FString::Printf(TEXT("タクシー配車開始！目的地 %.0fm / 報酬 %s"), Dist * 0.01f, *NREconomy::FormatYen(Ec.TaxiReward)), Ec.TaxiStartTime, 5.0);
                        }
                    }
                }
                CloseAll();
                return FReply::Handled();
            })[Txt(E.bTaxiActive ? TEXT("新しい乗客を受注し直す") : TEXT("タクシーの仕事を開始"), 16, FLinearColor(.08f,.09f,.12f), true)]]];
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
    const TCHAR* Names[] = {TEXT("銀行・自宅金庫"), TEXT("経営シム"), TEXT("不動産投資"), TEXT("カフェ仕事"), TEXT("タクシー")};
    for (int32 I = 0; I < 5; ++I) {
        const bool Act = (S.HubTab == I);
        Tabs->AddSlot().FillWidth(1.f).Padding(3, 0)
        [SNew(SBox).HeightOverride(38.f)[SNew(SButton).ButtonStyle(Btn(Act ? FLinearColor(.96f,.78f,.30f,1.f) : FLinearColor(.08f,.11f,.18f,.95f), Act ? FLinearColor(1.f,.86f,.42f,1.f) : FLinearColor(.14f,.20f,.30f,1.f), FLinearColor(.05f,.08f,.12f,1.f), Act ? FLinearColor(.96f,.78f,.30f,1.f) : FLinearColor(.30f,.38f,.50f,.6f), 8.f))
            .HAlign(HAlign_Center).VAlign(VAlign_Center)
            .OnClicked_Lambda([I]() { if (State().GM.IsValid()) OpenEconomyHub(State().GM.Get(), I); return FReply::Handled(); })
            [Txt(Names[I], 14, Act ? FLinearColor(.08f,.09f,.12f) : FLinearColor::White, Act)]]];
    }

    S.Widget = SNew(SOverlay)
        + SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
        [SNew(SBox).WidthOverride(860.f)
            [SNew(SBorder).BorderImage(Box(FLinearColor(.03f,.05f,.09f,.96f), 18.f, FLinearColor(.28f,.44f,.56f,.85f), 1.5f)).Padding(22.f)
                [SNew(SVerticalBox)
                    + SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 12)
                    [SNew(SHorizontalBox)
                        + SHorizontalBox::Slot().FillWidth(1.f)[Txt(TEXT("NIGHT RELAY OS  —  資産・仕事・ビジネス"), 20, FLinearColor(.38f,.96f,.80f), true)]
                        + SHorizontalBox::Slot().AutoWidth()
                        [SNew(SBox).WidthOverride(36.f).HeightOverride(34.f)[SNew(SButton).ButtonStyle(Btn(FLinearColor(.14f,.18f,.26f,.95f), FLinearColor(.28f,.32f,.42f,1.f), FLinearColor(.08f,.10f,.14f,1.f), FLinearColor(.5f,.58f,.7f,.6f), 8.f))
                            .HAlign(HAlign_Center).VAlign(VAlign_Center)
                            .OnClicked_Lambda([]() { CloseAll(); return FReply::Handled(); })[Txt(TEXT("×"), 18, FLinearColor::White, true)]]]]
                    + SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 14)[Tabs]
                    + SVerticalBox::Slot().AutoHeight()[Body]]]];

    VP->AddViewportWidgetContent(S.Widget.ToSharedRef(), 1200);
    PC->bShowMouseCursor = true;
    FInputModeUIOnly In; In.SetWidgetToFocus(S.Widget);
    PC->SetInputMode(In);
}

} // namespace NRGameplayUI
