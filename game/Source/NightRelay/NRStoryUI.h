#pragma once
#include "CoreMinimal.h"
#include "NRDesignTokens.h"
#include "NRGameMode.h"
#include "NRGameplayUI.h"
#include "NRStoryMod.h"

// Restyled onto unified NRUI ("Nocturnal Frosted Glass + Tactical Hairline Grid").
namespace NRStoryUI {

struct FUIState {
    TWeakObjectPtr<UGameViewportClient> Viewport;
    TWeakObjectPtr<ANRGameMode> GM;
    TSharedPtr<SWidget> Widget;
    bool bOpen = false;
    int32 Tab = 0; // 0=Story, 1=Anchors, 2=Cast/Anomalies, 3=MODs
    FString DialogueId;
};
inline FUIState& State() { static FUIState S; return S; }
inline bool IsOpen() { return State().bOpen; }

inline void Close() {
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
    S.bOpen = false;
    S.DialogueId.Reset();
}

inline void OpenStoryHub(ANRGameMode* GM, int32 Tab = 0);
inline void OpenDialogue(ANRGameMode* GM, const FString& DialogueId);

inline void BuildStoryTab(TSharedRef<SVerticalBox> Body) {
    const auto* M = NRStoryMod::ActiveMod();
    if (!M) {
        Body->AddSlot().AutoHeight()
        [NRUI::GlassCard(
            SNew(SVerticalBox)
                + SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)[NRUI::Badge(TEXT("PURE OPEN WORLD"), NRUI::Color::AccentTeal)]
                + SVerticalBox::Slot().AutoHeight()[NRUI::Text(TEXT("ストーリーMODは読み込まれていません。クエスト・お供・野生怪異は非表示です。"), 14.f, NRUI::Color::TextPrimary, true, true)]
                + SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f, 0.f, 10.f)[NRUI::Text(TEXT("「MOD管理」タブまたはランチャーの「ストーリーMOD管理」から有効化できます。"), 12.f, NRUI::Color::TextMuted, false, true)]
                + SVerticalBox::Slot().AutoHeight()[SNew(SBox).WidthOverride(180.f)[NRUI::PrimaryBtn(TEXT("MOD管理を開く"), []() { if (State().GM.IsValid()) OpenStoryHub(State().GM.Get(), 3); return FReply::Handled(); }, 34.f)]],
            FMargin(20.f))];
        return;
    }
    const auto* Ch = NRStoryMod::CurrentChapter();
    const auto* Obj = NRStoryMod::CurrentObjective();
    const auto& Pr = NRStoryMod::Get().Progress;

    Body->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 12.f)
    [NRUI::GlassCard(
        SNew(SVerticalBox)
            + SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)
            [SNew(SHorizontalBox)
                + SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 8.f, 0.f)[NRUI::Badge(M->EconomyPolicy == TEXT("standard") ? TEXT("公式経済準拠") : TEXT("カスタム経済"), NRUI::Color::AccentMint)]
                + SHorizontalBox::Slot().AutoWidth()[NRUI::Badge(FString::Printf(TEXT("v%s"), *M->Version), NRUI::Color::AccentTeal)]]
            + SVerticalBox::Slot().AutoHeight()[NRUI::Text(M->Title, 22.f, NRUI::Color::TextPrimary, true)]
            + SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f)[NRUI::Text(M->Description, 13.f, NRUI::Color::TextSecondary, false, true)],
        FMargin(18.f), NRUI::Color::SurfacePanel, NRUI::Color::HairlineStrong)];

    if (Ch) {
        Body->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 12.f)
        [NRUI::GlassCard(
            SNew(SVerticalBox)
                + SVerticalBox::Slot().AutoHeight()[NRUI::Text(FString::Printf(TEXT("%s  •  %s"), *Ch->ActLabel, *Ch->Title), 15.f, NRUI::Color::AccentTeal, true)]
                + SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f)[NRUI::Text(Ch->Summary, 12.f, NRUI::Color::TextSecondary, false, true)]
                + SVerticalBox::Slot().AutoHeight().Padding(0.f, 10.f, 0.f, 0.f)
                [NRUI::StatBar(Obj ? FString::Printf(TEXT("目標: %s"), *Obj->Text) : TEXT("自由探索"),
                    M->Anchors.IsEmpty() ? 0.f : float(Pr.VisitedAnchors.Num()) / float(M->Anchors.Num()),
                    FString::Printf(TEXT("%d / %d"), Pr.VisitedAnchors.Num(), M->Anchors.Num()), NRUI::Color::AccentGold)],
            FMargin(16.f))];
    }

    const FString StartId = !Pr.ActiveDialogueId.IsEmpty() ? Pr.ActiveDialogueId : M->EntryDialogue;
    if (!StartId.IsEmpty() && M->Dialogues.Contains(StartId)) {
        Body->AddSlot().AutoHeight()
        [NRUI::PrimaryBtn(Pr.ActiveDialogueId.IsEmpty() ? TEXT("▶ 導入イベントを再生 / 開始") : TEXT("▶ 会話イベントを開く"), [StartId]() {
            if (State().GM.IsValid()) OpenDialogue(State().GM.Get(), StartId);
            return FReply::Handled();
        }, 42.f)];
    }
}

inline void BuildAnchorsTab(TSharedRef<SVerticalBox> Body) {
    const auto* M = NRStoryMod::ActiveMod();
    if (!M || M->Anchors.IsEmpty()) {
        Body->AddSlot().AutoHeight()[NRUI::GlassCard(NRUI::Text(TEXT("座標付きロケーションはありません。"), 13.f, NRUI::Color::TextMuted), FMargin(16.f))];
        return;
    }
    const auto& Visited = NRStoryMod::Get().Progress.VisitedAnchors;
    for (const auto& A : M->Anchors) {
        const bool Done = Visited.Contains(A.Id);
        const double Lat = A.Lat, Lon = A.Lon;
        const FString Ev = A.EventId;
        Body->AddSlot().AutoHeight().Padding(0.f, 3.f)
        [NRUI::GlassCard(
            SNew(SHorizontalBox)
                + SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
                [SNew(SVerticalBox)
                    + SVerticalBox::Slot().AutoHeight()
                    [SNew(SHorizontalBox)
                        + SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 8.f, 0.f)[NRUI::Text(A.Label, 14.f, NRUI::Color::TextPrimary, true)]
                        + SHorizontalBox::Slot().AutoWidth()[Done ? NRUI::Badge(TEXT("訪問済"), NRUI::Color::AccentMint, 10.f) : SNew(SSpacer)]]
                    + SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f)
                    [NRUI::Text(FString::Printf(TEXT("%.4f, %.4f  •  %s  •  半径 %.0fm"), Lat, Lon, *A.Kind, A.RadiusM), 11.f, NRUI::Color::TextMuted)]]
                + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(4.f, 0.f)
                [SNew(SBox).WidthOverride(102.f)
                    [NRUI::SecondaryBtn(TEXT("座標へ移動"), [Lat, Lon]() {
                        if (State().GM.IsValid()) {
                            State().GM->RequestRegion(Lat, Lon, true);
                            NREconomy::Get().Toast(FString::Printf(TEXT("ストーリー座標へ移動開始 (%.4f, %.4f)"), Lat, Lon), FPlatformTime::Seconds(), 3.5);
                        }
                        Close();
                        return FReply::Handled();
                    }, 32.f, true, NRUI::Color::AccentTeal)]]
                + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(4.f, 0.f)
                [SNew(SBox).WidthOverride(84.f)
                    [NRUI::PrimaryBtn(TEXT("会話"), [Ev]() {
                        if (State().GM.IsValid()) OpenDialogue(State().GM.Get(), Ev);
                        return FReply::Handled();
                    }, 32.f, !Ev.IsEmpty() && M->Dialogues.Contains(Ev))]],
            FMargin(14.f, 10.f), Done ? FLinearColor(0.227f, 0.839f, 0.620f, 0.08f) : NRUI::Color::SurfaceCard,
            Done ? FLinearColor(0.227f, 0.839f, 0.620f, 0.35f) : NRUI::Color::Hairline)];
    }
}

inline void BuildCatalogTab(TSharedRef<SVerticalBox> Body) {
    const auto* M = NRStoryMod::ActiveMod();
    if (!M) { Body->AddSlot().AutoHeight()[NRUI::GlassCard(NRUI::Text(TEXT("有効なストーリーMODがありません。"), 13.f, NRUI::Color::TextMuted))]; return; }
    Body->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)[NRUI::Text(TEXT("CAST  •  登場人物 / パーティ切替枠"), 11.f, NRUI::Color::AccentTeal, true)];
    for (const auto& C : M->Characters) {
        Body->AddSlot().AutoHeight().Padding(0.f, 2.f)
        [NRUI::GlassCard(
            SNew(SHorizontalBox)
                + SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 10.f, 0.f).VAlign(VAlign_Center)[NRUI::Badge(C.Element, NRUI::Color::AccentGold, 10.f)]
                + SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
                [SNew(SVerticalBox)
                    + SVerticalBox::Slot().AutoHeight()[NRUI::Text(FString::Printf(TEXT("%s  —  %s"), *C.Name, *C.Role), 13.f, NRUI::Color::TextPrimary, true)]
                    + SVerticalBox::Slot().AutoHeight()[NRUI::Text(C.Bio, 11.f, NRUI::Color::TextMuted, false, true)]],
            FMargin(12.f, 8.f))];
    }

    double CurLat = 0.0, CurLon = 0.0; float CurHour = 12.0f; bool bHasGeo = false;
    if (State().GM.IsValid() && State().GM->GetWorld()) {
        CurHour = State().GM->GetHour();
        if (auto* PC = State().GM->GetWorld()->GetFirstPlayerController()) {
            if (APawn* P = PC->GetPawn()) {
                const FVector2D G = State().GM->GeographicPosition(P->GetActorLocation());
                CurLat = G.X; CurLon = G.Y; bHasGeo = true;
            }
        }
    }
    Body->AddSlot().AutoHeight().Padding(0.f, 12.f, 0.f, 6.f)[NRUI::Text(TEXT("ANOMALIES  •  怪異・地域限定生態系"), 11.f, NRUI::Color::AccentGold, true)];
    for (const auto& E : M->Entities) {
        const bool Here = bHasGeo && NRStoryMod::EntityMatchesLocation(E, CurLat, CurLon, CurHour);
        Body->AddSlot().AutoHeight().Padding(0.f, 2.f)
        [NRUI::GlassCard(
            SNew(SHorizontalBox)
                + SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 8.f, 0.f).VAlign(VAlign_Center)
                [NRUI::Badge(Here ? TEXT("出現可") : TEXT("地域外"), Here ? NRUI::Color::AccentMint : NRUI::Color::TextMuted, 10.f)]
                + SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
                [SNew(SVerticalBox)
                    + SVerticalBox::Slot().AutoHeight()[NRUI::Text(FString::Printf(TEXT("%s  [%s]"), *E.Name, *E.Element), 13.f, NRUI::Color::TextPrimary, true)]
                    + SVerticalBox::Slot().AutoHeight()[NRUI::Text(FString::Printf(TEXT("出現域: %s  •  騎乗: %s  •  労働: %s"), *E.RegionLabel, *E.RideType, *E.WorkRole), 11.f, NRUI::Color::TextMuted)]],
            FMargin(12.f, 8.f))];
    }
}

inline void BuildModsTab(TSharedRef<SVerticalBox> Body) {
    auto& R = NRStoryMod::Get();
    Body->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f)
    [SNew(SHorizontalBox)
        + SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 8.f, 0.f)
        [SNew(SBox).WidthOverride(140.f)[NRUI::SecondaryBtn(TEXT("再スキャン"), []() { NRStoryMod::ScanAndLoad(true); if (State().GM.IsValid()) OpenStoryHub(State().GM.Get(), 3); return FReply::Handled(); }, 34.f, true, NRUI::Color::AccentTeal)]]
        + SHorizontalBox::Slot().AutoWidth()
        [SNew(SBox).WidthOverride(240.f)[NRUI::PrimaryBtn(TEXT("MODなし（純オープンワールド）"), []() { NRStoryMod::UnloadMod(); if (State().GM.IsValid()) OpenStoryHub(State().GM.Get(), 3); return FReply::Handled(); }, 34.f, NRStoryMod::ActiveMod() != nullptr, NRUI::Color::AccentCoral, FLinearColor::White)]]];

    for (int32 I = 0; I < R.Mods.Num(); ++I) {
        const auto& P = R.Mods[I];
        const bool IsAct = (I == R.ActiveIndex);
        const FString Id = P.ModId;
        Body->AddSlot().AutoHeight().Padding(0.f, 3.f)
        [NRUI::GlassCard(
            SNew(SHorizontalBox)
                + SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
                [SNew(SVerticalBox)
                    + SVerticalBox::Slot().AutoHeight()
                    [SNew(SHorizontalBox)
                        + SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 8.f, 0.f)[NRUI::Text(FString::Printf(TEXT("%s  v%s"), *P.Title, *P.Version), 14.f, NRUI::Color::TextPrimary, true)]
                        + SHorizontalBox::Slot().AutoWidth()[IsAct ? NRUI::Badge(TEXT("有効"), NRUI::Color::AccentMint, 10.f) : SNew(SSpacer)]]
                    + SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f)
                    [NRUI::Text(P.bValid
                        ? FString::Printf(TEXT("ID: %s  •  作者: %s  •  SHA-256: %s..."), *P.ModId, *P.Author, *P.PackageHash.Left(12))
                        : FString::Printf(TEXT("拒否: %s"), *P.ErrorReason), 11.f, P.bValid ? NRUI::Color::TextMuted : NRUI::Color::AccentCoral)]]
                + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
                [SNew(SBox).WidthOverride(88.f)
                    [IsAct
                        ? NRUI::SecondaryBtn(TEXT("使用中"), []() { return FReply::Handled(); }, 32.f, false)
                        : NRUI::PrimaryBtn(TEXT("有効化"), [Id]() { NRStoryMod::SelectMod(Id); if (State().GM.IsValid()) OpenStoryHub(State().GM.Get(), 3); return FReply::Handled(); }, 32.f, P.bValid)]],
            FMargin(14.f, 10.f), IsAct ? FLinearColor(0.227f, 0.839f, 0.620f, 0.08f) : NRUI::Color::SurfaceCard,
            !P.bValid ? NRUI::Color::AccentCoral : (IsAct ? FLinearColor(0.227f, 0.839f, 0.620f, 0.45f) : NRUI::Color::Hairline))];
    }
}

inline void OpenStoryHub(ANRGameMode* GM, int32 Tab) {
    if (!GM || !GM->GetWorld()) return;
    NRGameplayUI::CloseAll();
    Close();
    NRStoryMod::ScanAndLoad(false);
    auto* PC = GM->GetWorld()->GetFirstPlayerController();
    auto* VP = GM->GetWorld()->GetGameViewport();
    if (!PC || !VP) return;

    auto& S = State();
    S.GM = GM; S.Viewport = VP; S.bOpen = true; S.Tab = FMath::Clamp(Tab, 0, 3);

    auto Body = SNew(SVerticalBox);
    if (S.Tab == 0) BuildStoryTab(Body);
    else if (S.Tab == 1) BuildAnchorsTab(Body);
    else if (S.Tab == 2) BuildCatalogTab(Body);
    else BuildModsTab(Body);

    auto Tabs = SNew(SHorizontalBox);
    const TCHAR* Names[] = {TEXT("ストーリー"), TEXT("座標ロケーション"), TEXT("人物・怪異"), TEXT("MOD管理")};
    for (int32 I = 0; I < 4; ++I) {
        const bool Act = (S.Tab == I);
        Tabs->AddSlot().FillWidth(1.f).Padding(3.f, 0.f)
        [Act
            ? NRUI::PrimaryBtn(Names[I], [I]() { if (State().GM.IsValid()) OpenStoryHub(State().GM.Get(), I); return FReply::Handled(); }, 34.f)
            : NRUI::SecondaryBtn(Names[I], [I]() { if (State().GM.IsValid()) OpenStoryHub(State().GM.Get(), I); return FReply::Handled(); }, 34.f)];
    }

    S.Widget = NRUI::ModalShell(
        TEXT("STORY & .NRSTORY MOD MANAGER"), TEXT("ストーリー・ロケーション・MOD"), 880.f,
        NRUI::Keycap(TEXT("F3"), NRUI::Color::AccentTeal),
        NRUI::GlassCard(Tabs, FMargin(4.f), NRUI::Color::SurfacePanel, NRUI::Color::Hairline, NRUI::Radius::Card),
        Body, []() { Close(); }, NRUI::Color::AccentTeal);

    VP->AddViewportWidgetContent(S.Widget.ToSharedRef(), 1210);
    PC->bShowMouseCursor = true;
    FInputModeUIOnly In; In.SetWidgetToFocus(S.Widget);
    PC->SetInputMode(In);
}

inline void OpenDialogue(ANRGameMode* GM, const FString& DialogueId) {
    if (!GM || !GM->GetWorld()) return;
    NRStoryMod::ScanAndLoad(false);
    const auto* M = NRStoryMod::ActiveMod();
    const auto* D = M ? M->Dialogues.Find(DialogueId) : nullptr;
    if (!D) { Close(); return; }

    NRGameplayUI::CloseAll();
    Close();
    auto* PC = GM->GetWorld()->GetFirstPlayerController();
    auto* VP = GM->GetWorld()->GetGameViewport();
    if (!PC || !VP) return;

    auto& S = State();
    S.GM = GM; S.Viewport = VP; S.bOpen = true; S.DialogueId = DialogueId;

    auto ChoicesBox = SNew(SVerticalBox);
    if (D->Choices.IsEmpty()) {
        ChoicesBox->AddSlot().AutoHeight().Padding(0.f, 4.f)
        [SNew(SBox).WidthOverride(160.f)[NRUI::PrimaryBtn(TEXT("閉じる"), []() {
            NRStoryMod::Get().Progress.ActiveDialogueId.Reset();
            NRStoryMod::SaveProgress();
            Close();
            return FReply::Handled();
        }, 38.f)]];
    } else {
        for (int32 I = 0; I < D->Choices.Num(); ++I) {
            const NRStoryMod::FChoiceDef Ch = D->Choices[I];
            ChoicesBox->AddSlot().AutoHeight().Padding(0.f, 3.f)
            [NRUI::SecondaryBtn(FString::Printf(TEXT("▸  %s"), *Ch.Label), [Ch]() {
                const bool HasNext = NRStoryMod::ApplyChoice(Ch, FPlatformTime::Seconds());
                if (HasNext && State().GM.IsValid()) OpenDialogue(State().GM.Get(), NRStoryMod::Get().Progress.ActiveDialogueId);
                else Close();
                return FReply::Handled();
            }, 40.f, true, NRUI::Color::AccentGold)];
        }
    }

    S.Widget = SNew(SOverlay)
        + SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(24.f, 0.f, 24.f, 40.f)
        [SNew(SBox).WidthOverride(860.f)
            [SNew(SBackgroundBlur).BlurStrength(8.f)
                [NRUI::GlassCard(
                    SNew(SVerticalBox)
                        + SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)
                        [NRUI::Badge(D->Speaker, NRUI::Color::AccentGold, 12.f)]
                        + SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 16.f)
                        [NRUI::Text(D->Text, 15.f, NRUI::Color::TextPrimary, false, true)]
                        + SVerticalBox::Slot().AutoHeight()[ChoicesBox],
                    FMargin(24.f, 20.f), NRUI::Color::SurfaceModal, NRUI::Color::HairlineStrong, NRUI::Radius::Modal)]]];

    VP->AddViewportWidgetContent(S.Widget.ToSharedRef(), 1220);
    PC->bShowMouseCursor = true;
    FInputModeUIOnly In; In.SetWidgetToFocus(S.Widget);
    PC->SetInputMode(In);
}

} // namespace NRStoryUI
