#pragma once
#include "CoreMinimal.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "NRSlateHUD.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBackgroundBlur.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

// Unified AAA Design System for NightRelay ("Nocturnal Frosted Glass + Tactical Hairline Grid").
// 90% neutral obsidian glass surfaces, 8% crisp ink hierarchy, 2% semantic accents only.
namespace NRUI {

namespace Color {
    inline const FLinearColor Scrim          (0.012f, 0.018f, 0.032f, 0.62f);
    inline const FLinearColor SurfaceModal   (0.035f, 0.048f, 0.078f, 0.90f);
    inline const FLinearColor SurfacePanel   (0.052f, 0.070f, 0.112f, 0.88f);
    inline const FLinearColor SurfaceCard    (0.072f, 0.095f, 0.148f, 0.84f);
    inline const FLinearColor SurfaceHover   (0.112f, 0.145f, 0.215f, 0.94f);
    inline const FLinearColor SurfacePress   (0.045f, 0.060f, 0.095f, 0.96f);
    inline const FLinearColor Hairline       (1.000f, 1.000f, 1.000f, 0.10f);
    inline const FLinearColor HairlineStrong (1.000f, 1.000f, 1.000f, 0.22f);
    inline const FLinearColor TopSheen       (1.000f, 1.000f, 1.000f, 0.07f);
    inline const FLinearColor TextPrimary    (0.955f, 0.968f, 0.990f, 1.00f);
    inline const FLinearColor TextSecondary  (0.690f, 0.745f, 0.825f, 1.00f);
    inline const FLinearColor TextMuted      (0.470f, 0.525f, 0.615f, 1.00f);
    inline const FLinearColor InkDark        (0.055f, 0.065f, 0.088f, 1.00f);
    // Restrained semantic accents (2% rule)
    inline const FLinearColor AccentGold     (0.941f, 0.761f, 0.294f, 1.00f); // #F0C24B Primary CTA / Active
    inline const FLinearColor AccentGoldHov  (0.990f, 0.835f, 0.420f, 1.00f);
    inline const FLinearColor AccentTeal     (0.290f, 0.871f, 0.871f, 1.00f); // #4ADEDE World / Story / Active
    inline const FLinearColor AccentMint     (0.227f, 0.839f, 0.620f, 1.00f); // #3AD69E Safe / Income / Ready
    inline const FLinearColor AccentCoral    (1.000f, 0.302f, 0.369f, 1.00f); // #FF4D5E Danger / Heat / Unload
    inline const FLinearColor AccentViolet   (0.640f, 0.480f, 0.980f, 1.00f); // #A37AFA Points / Rare
}

namespace Radius {
    inline constexpr float Modal   = 16.f;
    inline constexpr float Card    = 10.f;
    inline constexpr float Control = 7.f;
    inline constexpr float Pill    = 999.f;
}

struct FBrushPool {
    TArray<TSharedPtr<FSlateBrush>> Brushes;
    TArray<TSharedPtr<FButtonStyle>> Styles;
    void Reset() { Brushes.Reset(); Styles.Reset(); }
};
inline FBrushPool& Pool() { static FBrushPool P; return P; }

inline const FSlateBrush* Rounded(FLinearColor Fill, float R = Radius::Card,
    FLinearColor Border = FLinearColor::Transparent, float Thick = 0.f) {
    auto B = MakeShared<FSlateRoundedBoxBrush>(Fill, R);
    if (Thick > 0.f && Border.A > 0.001f) {
        B->OutlineSettings = FSlateBrushOutlineSettings(R, FSlateColor(Border), Thick);
    }
    Pool().Brushes.Add(B);
    return &B.Get();
}

inline const FButtonStyle* MakeButtonStyle(
    FLinearColor Normal, FLinearColor Hover, FLinearColor Press,
    FLinearColor Border, FLinearColor BorderHover, float R = Radius::Control) {
    auto S = MakeShared<FButtonStyle>(FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("Button"));
    S->SetNormal(*Rounded(Normal, R, Border, 1.0f));
    S->SetHovered(*Rounded(Hover, R, BorderHover, 1.2f));
    S->SetPressed(*Rounded(Press, R, BorderHover, 1.0f));
    S->SetDisabled(*Rounded(FLinearColor(Normal.R, Normal.G, Normal.B, 0.35f), R, Color::Hairline, 1.0f));
    Pool().Styles.Add(S);
    return &S.Get();
}

inline TSharedRef<SWidget> Text(const FString& Str, float Size = 14.f,
    FLinearColor Col = Color::TextPrimary, bool bBold = false, bool bWrap = false) {
    return SNew(STextBlock)
        .Text(FText::FromString(Str))
        .ColorAndOpacity(Col)
        .Font(NRSlateHUD::GetFont(Size, bBold))
        .AutoWrapText(bWrap);
}

inline TSharedRef<SWidget> Badge(const FString& Label, FLinearColor Accent, float Size = 11.f) {
    return SNew(SBorder)
        .BorderImage(Rounded(FLinearColor(Accent.R, Accent.G, Accent.B, 0.16f), Radius::Pill,
            FLinearColor(Accent.R, Accent.G, Accent.B, 0.50f), 1.0f))
        .Padding(FMargin(8.f, 2.5f))
        [Text(Label, Size, Accent, true)];
}

inline TSharedRef<SWidget> Keycap(const FString& Key, FLinearColor Accent = Color::TextPrimary) {
    return SNew(SBorder)
        .BorderImage(Rounded(FLinearColor(0.11f, 0.14f, 0.21f, 0.96f), 5.f,
            FLinearColor(Accent.R, Accent.G, Accent.B, 0.45f), 1.0f))
        .Padding(FMargin(7.f, 2.f))
        [Text(Key, 11.f, Accent, true)];
}

inline TSharedRef<SWidget> AccentRule(FLinearColor Col, float Height = 2.f) {
    return SNew(SBox).HeightOverride(Height)
        [SNew(SBorder).BorderImage(Rounded(Col, 1.f))];
}

inline TSharedRef<SWidget> StatBar(const FString& Label, float Fraction, const FString& ValueText,
    FLinearColor FillColor, float Height = 6.f) {
    const float F = FMath::Clamp(Fraction, 0.f, 1.f);
    return SNew(SVerticalBox)
        + SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 3.f)
        [SNew(SHorizontalBox)
            + SHorizontalBox::Slot().FillWidth(1.f)[Text(Label, 11.f, Color::TextSecondary, true)]
            + SHorizontalBox::Slot().AutoWidth()[Text(ValueText, 11.f, Color::TextPrimary, true)]]
        + SVerticalBox::Slot().AutoHeight()
        [SNew(SBox).HeightOverride(Height)
            [SNew(SOverlay)
                + SOverlay::Slot()[SNew(SBorder).BorderImage(Rounded(FLinearColor(1.f, 1.f, 1.f, 0.10f), Height * 0.5f))]
                + SOverlay::Slot()
                [SNew(SHorizontalBox)
                    + SHorizontalBox::Slot().FillWidth(FMath::Max(0.001f, F))
                    [SNew(SBorder).BorderImage(Rounded(FillColor, Height * 0.5f))]
                    + SHorizontalBox::Slot().FillWidth(FMath::Max(0.0001f, 1.f - F))[SNew(SSpacer)]]]];
}

inline TSharedRef<SWidget> GlassCard(TSharedRef<SWidget> Inner, FMargin Pad = FMargin(14.f),
    FLinearColor Fill = Color::SurfaceCard, FLinearColor Border = Color::Hairline, float R = Radius::Card) {
    return SNew(SBorder)
        .BorderImage(Rounded(Fill, R, Border, 1.0f))
        .Padding(Pad)
        [Inner];
}

inline TSharedRef<SWidget> PrimaryBtn(const FString& Label, TFunction<FReply()> OnClick,
    float Height = 38.f, bool bEnabled = true, FLinearColor Fill = Color::AccentGold, FLinearColor TextCol = Color::InkDark) {
    const FLinearColor Hov(FMath::Min(1.f, Fill.R * 1.12f), FMath::Min(1.f, Fill.G * 1.10f), FMath::Min(1.f, Fill.B * 1.08f), 1.f);
    const FLinearColor Prs(Fill.R * 0.86f, Fill.G * 0.86f, Fill.B * 0.86f, 1.f);
    return SNew(SBox).HeightOverride(Height)
        [SNew(SButton)
            .IsEnabled(bEnabled)
            .ButtonStyle(MakeButtonStyle(Fill, Hov, Prs, FLinearColor(Fill.R, Fill.G, Fill.B, 0.85f), FLinearColor::White, Radius::Control))
            .HAlign(HAlign_Center).VAlign(VAlign_Center)
            .OnClicked_Lambda(MoveTemp(OnClick))
            [Text(Label, 13.f, TextCol, true)]];
}

inline TSharedRef<SWidget> SecondaryBtn(const FString& Label, TFunction<FReply()> OnClick,
    float Height = 36.f, bool bEnabled = true, FLinearColor Accent = Color::HairlineStrong) {
    return SNew(SBox).HeightOverride(Height)
        [SNew(SButton)
            .IsEnabled(bEnabled)
            .ButtonStyle(MakeButtonStyle(Color::SurfaceCard, Color::SurfaceHover, Color::SurfacePress,
                Color::Hairline, Accent, Radius::Control))
            .HAlign(HAlign_Center).VAlign(VAlign_Center)
            .OnClicked_Lambda(MoveTemp(OnClick))
            [Text(Label, 13.f, Color::TextPrimary, true)]];
}

inline TSharedRef<SWidget> ModalShell(
    const FString& Eyebrow, const FString& Title, float Width,
    TSharedRef<SWidget> HeaderRight, TSharedRef<SWidget> Tabs,
    TSharedRef<SWidget> Body, TFunction<void()> OnClose, FLinearColor Accent = Color::AccentGold) {
    return SNew(SOverlay)
        // Real frosted-glass viewport scrim + subtle blur
        + SOverlay::Slot().HAlign(HAlign_Fill).VAlign(VAlign_Fill)
        [SNew(SBackgroundBlur).BlurStrength(10.f)
            [SNew(SBorder).BorderImage(Rounded(Color::Scrim, 0.f))]]
        // Centered modal panel with hairline + top sheen
        + SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(24.f)
        [SNew(SBox).WidthOverride(Width)
            [SNew(SOverlay)
                // Soft drop shadow layer
                + SOverlay::Slot().Padding(0.f, 10.f, 0.f, -10.f)
                [SNew(SBorder).BorderImage(Rounded(FLinearColor(0.f, 0.f, 0.f, 0.48f), Radius::Modal))]
                // Actual modal surface
                + SOverlay::Slot()
                [SNew(SBorder).BorderImage(Rounded(Color::SurfaceModal, Radius::Modal, Color::HairlineStrong, 1.0f))
                    [SNew(SVerticalBox)
                        // Top subtle specular line
                        + SVerticalBox::Slot().AutoHeight().Padding(24.f, 0.f)
                        [AccentRule(FLinearColor(Accent.R, Accent.G, Accent.B, 0.72f), 2.f)]
                        + SVerticalBox::Slot().AutoHeight().Padding(26.f, 18.f, 26.f, 22.f)
                        [SNew(SVerticalBox)
                            // Header
                            + SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 14.f)
                            [SNew(SHorizontalBox)
                                + SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
                                [SNew(SVerticalBox)
                                    + SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 2.f)
                                    [Text(Eyebrow, 10.f, Accent, true)]
                                    + SVerticalBox::Slot().AutoHeight()
                                    [Text(Title, 21.f, Color::TextPrimary, true)]]
                                + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8.f, 0.f)
                                [HeaderRight]
                                + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
                                [SNew(SBox).WidthOverride(34.f).HeightOverride(34.f)
                                    [SNew(SButton)
                                        .ButtonStyle(MakeButtonStyle(Color::SurfaceCard, Color::SurfaceHover, Color::SurfacePress,
                                            Color::Hairline, Color::AccentCoral, Radius::Pill))
                                        .HAlign(HAlign_Center).VAlign(VAlign_Center)
                                        .OnClicked_Lambda([OnClose]() { OnClose(); return FReply::Handled(); })
                                        [Text(TEXT("×"), 16.f, Color::TextSecondary, true)]]]]
                            // Segmented Tab Strip
                            + SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 16.f)
                            [Tabs]
                            // Content
                            + SVerticalBox::Slot().AutoHeight()
                            [Body]]]]]];
}

} // namespace NRUI
