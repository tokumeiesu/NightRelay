#pragma once
#include "CoreMinimal.h"
#include "NRGameMode.h"
#include "NRGameplayUI.h"
#include "NRStoryMod.h"

// Slate overlay for Phase S1:
// - [F3] Story / Anchor / Cast & Anomaly Catalog / MOD Manager Hub
// - Interactive Dialogue Viewer with declarative branching choices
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
    using namespace NRGameplayUI;
    const auto* M = NRStoryMod::ActiveMod();
    if (!M) {
        Body->AddSlot().AutoHeight().Padding(0, 10)[Txt(TEXT("有効なストーリーMODが見つかりません。MOD管理タブから確認してください。"), 15, FLinearColor(.95f,.55f,.55f))];
        return;
    }
    const auto* Ch = NRStoryMod::CurrentChapter();
    const auto* Obj = NRStoryMod::CurrentObjective();
    const auto& Pr = NRStoryMod::Get().Progress;

    Body->AddSlot().AutoHeight().Padding(0, 4)
    [Txt(FString::Printf(TEXT("%s  [%s / %s]"), *M->Title, *M->Version, M->EconomyPolicy == TEXT("standard") ? TEXT("公式経済ルール") : TEXT("カスタム経済")), 20, FLinearColor(1.f,.86f,.36f), true)];
    if (!M->Description.IsEmpty()) {
        Body->AddSlot().AutoHeight().Padding(0, 2, 0, 8)[Txt(M->Description, 13, FLinearColor(.80f,.86f,.94f))];
    }
    if (Ch) {
        Body->AddSlot().AutoHeight().Padding(0, 6)
        [SNew(SBorder).BorderImage(Box(FLinearColor(.05f,.11f,.19f,.95f), 10.f, FLinearColor(.30f,.78f,.86f,.65f), 1.f)).Padding(14.f)
            [SNew(SVerticalBox)
                + SVerticalBox::Slot().AutoHeight()[Txt(FString::Printf(TEXT("%s : %s"), *Ch->ActLabel, *Ch->Title), 17, FLinearColor(.38f,.96f,.80f), true)]
                + SVerticalBox::Slot().AutoHeight().Padding(0, 4)[Txt(Ch->Summary, 13, FLinearColor(.88f,.92f,.98f))]
                + SVerticalBox::Slot().AutoHeight().Padding(0, 8)[Txt(Obj ? FString::Printf(TEXT("現在の目標: %s"), *Obj->Text) : TEXT("現在の目標: 自由探索"), 15, FLinearColor(1.f,.86f,.36f), true)]]];
    }
    Body->AddSlot().AutoHeight().Padding(0, 8)
    [Txt(FString::Printf(TEXT("進行フラグ: %d 件  |  発見済み地点: %d / %d  |  捕獲済み怪異(S3): %d"),
        Pr.Flags.Num(), Pr.VisitedAnchors.Num(), M->Anchors.Num(), Pr.CapturedEntities.Num()), 13, FLinearColor(.75f,.82f,.92f))];

    const FString StartId = !Pr.ActiveDialogueId.IsEmpty() ? Pr.ActiveDialogueId : M->EntryDialogue;
    if (!StartId.IsEmpty() && M->Dialogues.Contains(StartId)) {
        Body->AddSlot().AutoHeight().Padding(0, 10)
        [SNew(SBox).HeightOverride(46.f)
            [SNew(SButton).ButtonStyle(Btn(FLinearColor(.96f,.78f,.30f,1.f), FLinearColor(1.f,.86f,.42f,1.f), FLinearColor(.84f,.66f,.20f,1.f), FLinearColor(.96f,.78f,.30f,1.f), 10.f))
                .HAlign(HAlign_Center).VAlign(VAlign_Center)
                .OnClicked_Lambda([StartId]() {
                    if (State().GM.IsValid()) OpenDialogue(State().GM.Get(), StartId);
                    return FReply::Handled();
                })
                [Txt(Pr.ActiveDialogueId.IsEmpty() ? TEXT("▶ 導入イベントを再生 / 開始") : TEXT("▶ 会話イベントを開く"), 16, FLinearColor(.08f,.09f,.12f), true)]]];
    }
}

inline void BuildAnchorsTab(TSharedRef<SVerticalBox> Body) {
    using namespace NRGameplayUI;
    const auto* M = NRStoryMod::ActiveMod();
    if (!M || M->Anchors.IsEmpty()) {
        Body->AddSlot().AutoHeight().Padding(0, 8)[Txt(TEXT("座標付きアンカーがありません。"), 14, FLinearColor(.8f,.85f,.92f))];
        return;
    }
    const auto& Visited = NRStoryMod::Get().Progress.VisitedAnchors;
    for (const auto& A : M->Anchors) {
        const bool Done = Visited.Contains(A.Id);
        const double Lat = A.Lat, Lon = A.Lon;
        const FString Ev = A.EventId;
        Body->AddSlot().AutoHeight().Padding(0, 4)
        [SNew(SBorder).BorderImage(Box(Done ? FLinearColor(.05f,.16f,.18f,.92f) : FLinearColor(.06f,.09f,.15f,.92f), 8.f, Done ? FLinearColor(.38f,.96f,.80f,.7f) : FLinearColor(.25f,.34f,.48f,.6f), 1.f)).Padding(FMargin(12, 8))
            [SNew(SHorizontalBox)
                + SHorizontalBox::Slot().FillWidth(1.f)
                [SNew(SVerticalBox)
                    + SVerticalBox::Slot().AutoHeight()[Txt(FString::Printf(TEXT("%s  %s"), *A.Label, Done ? TEXT("[訪問済]") : TEXT("")), 15, FLinearColor::White, true)]
                    + SVerticalBox::Slot().AutoHeight()[Txt(FString::Printf(TEXT("%.4f, %.4f  /  種別: %s  /  半径 %.0fm"), Lat, Lon, *A.Kind, A.RadiusM), 12, FLinearColor(.75f,.82f,.92f))]]
                + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(4,0)
                [SNew(SBox).WidthOverride(108.f).HeightOverride(34.f)
                    [SNew(SButton).ButtonStyle(Btn(FLinearColor(.09f,.26f,.38f,.95f), FLinearColor(.14f,.38f,.54f,1.f), FLinearColor(.06f,.18f,.26f,1.f), FLinearColor(.38f,.96f,.80f,.8f), 8.f))
                        .HAlign(HAlign_Center).VAlign(VAlign_Center)
                        .OnClicked_Lambda([Lat, Lon]() {
                            if (State().GM.IsValid()) {
                                State().GM->RequestRegion(Lat, Lon, true);
                                NREconomy::Get().Toast(FString::Printf(TEXT("ストーリー座標へ移動開始 (%.4f, %.4f)"), Lat, Lon), FPlatformTime::Seconds(), 3.5);
                            }
                            Close();
                            return FReply::Handled();
                        })
                        [Txt(TEXT("座標へ移動"), 13, FLinearColor::White, true)]]]
                + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(4,0)
                [SNew(SBox).WidthOverride(88.f).HeightOverride(34.f)
                    [SNew(SButton).ButtonStyle(Btn(FLinearColor(.96f,.78f,.30f,1.f), FLinearColor(1.f,.86f,.42f,1.f), FLinearColor(.84f,.66f,.20f,1.f), FLinearColor(.96f,.78f,.30f,1.f), 8.f))
                        .HAlign(HAlign_Center).VAlign(VAlign_Center)
                        .IsEnabled(!Ev.IsEmpty() && M->Dialogues.Contains(Ev))
                        .OnClicked_Lambda([Ev]() {
                            if (State().GM.IsValid()) OpenDialogue(State().GM.Get(), Ev);
                            return FReply::Handled();
                        })
                        [Txt(TEXT("イベント"), 13, FLinearColor(.08f,.09f,.12f), true)]]]]];
    }
}

inline void BuildCatalogTab(TSharedRef<SVerticalBox> Body) {
    using namespace NRGameplayUI;
    const auto* M = NRStoryMod::ActiveMod();
    if (!M) return;
    Body->AddSlot().AutoHeight().Padding(0, 4)[Txt(TEXT("登場人物 / パーティ予定枠（Phase S2 キャラ切替対応予定）"), 15, FLinearColor(.38f,.96f,.80f), true)];
    for (const auto& C : M->Characters) {
        Body->AddSlot().AutoHeight().Padding(0, 3)
        [SNew(SBorder).BorderImage(Box(FLinearColor(.06f,.09f,.15f,.90f), 8.f, FLinearColor(.25f,.34f,.48f,.55f), 1.f)).Padding(FMargin(10, 6))
            [Txt(FString::Printf(TEXT("%s（%s） | 属性:%s | 異能:%s %s — %s"),
                *C.Name, *C.Role, *C.Element, *C.AbilityName, C.bPlayable ? TEXT("[切替対象]") : TEXT("[NPC]"), *C.Bio), 12, FLinearColor(.92f,.95f,1.f))]];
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
    Body->AddSlot().AutoHeight().Padding(0, 10, 0, 4)[Txt(TEXT("怪異 / お供カタログ（地域限定出現・同意不要捕獲）"), 15, FLinearColor(1.f,.86f,.36f), true)];
    for (const auto& E : M->Entities) {
        const bool Here = bHasGeo && NRStoryMod::EntityMatchesLocation(E, CurLat, CurLon, CurHour);
        Body->AddSlot().AutoHeight().Padding(0, 3)
        [SNew(SBorder).BorderImage(Box(Here ? FLinearColor(.05f,.14f,.18f,.92f) : FLinearColor(.08f,.07f,.14f,.90f), 8.f,
            Here ? FLinearColor(.38f,.96f,.80f,.75f) : FLinearColor(.45f,.32f,.58f,.55f), 1.f)).Padding(FMargin(10, 6))
            [Txt(FString::Printf(TEXT("%s %s | 属性:%s | 出現:%s | 騎乗:%s | 労働:%s"),
                Here ? TEXT("[出現可]") : TEXT("[地域外]"), *E.Name, *E.Element, *E.RegionLabel, *E.RideType, *E.WorkRole), 12, Here ? FLinearColor(.88f,1.f,.94f) : FLinearColor(.75f,.75f,.85f))]];
    }
}

inline void BuildModsTab(TSharedRef<SVerticalBox> Body) {
    using namespace NRGameplayUI;
    auto& R = NRStoryMod::Get();
    Body->AddSlot().AutoHeight().Padding(0, 4)[Txt(TEXT("検出済みストーリーMOD（Data/Stories/ または %LOCALAPPDATA%\\NightRelay\\Stories\\）"), 13, FLinearColor(.80f,.86f,.94f))];
    Body->AddSlot().AutoHeight().Padding(0, 6)
    [SNew(SHorizontalBox)
        + SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 8, 0)
        [SNew(SBox).WidthOverride(150.f).HeightOverride(34.f)
            [SNew(SButton).ButtonStyle(Btn(FLinearColor(.09f,.22f,.32f,.95f), FLinearColor(.14f,.34f,.48f,1.f), FLinearColor(.05f,.14f,.22f,1.f), FLinearColor(.38f,.96f,.80f,.8f), 8.f))
                .HAlign(HAlign_Center).VAlign(VAlign_Center)
                .OnClicked_Lambda([]() {
                    NRStoryMod::ScanAndLoad(true);
                    if (State().GM.IsValid()) OpenStoryHub(State().GM.Get(), 3);
                    return FReply::Handled();
                })[Txt(TEXT("再スキャン"), 13, FLinearColor::White, true)]]]
        + SHorizontalBox::Slot().AutoWidth()
        [SNew(SBox).WidthOverride(260.f).HeightOverride(34.f)
            [SNew(SButton).ButtonStyle(Btn(NRStoryMod::ActiveMod() ? FLinearColor(.40f,.18f,.20f,.95f) : FLinearColor(.18f,.24f,.30f,.9f),
                FLinearColor(.55f,.24f,.28f,1.f), FLinearColor(.26f,.10f,.12f,1.f), FLinearColor(.95f,.55f,.55f,.8f), 8.f))
                .HAlign(HAlign_Center).VAlign(VAlign_Center)
                .OnClicked_Lambda([]() {
                    NRStoryMod::UnloadMod();
                    if (State().GM.IsValid()) OpenStoryHub(State().GM.Get(), 3);
                    return FReply::Handled();
                })[Txt(TEXT("MODなし（純オープンワールド）"), 13, FLinearColor::White, true)]]]];

    for (int32 I = 0; I < R.Mods.Num(); ++I) {
        const auto& P = R.Mods[I];
        const bool IsAct = (I == R.ActiveIndex);
        const FString Id = P.ModId;
        Body->AddSlot().AutoHeight().Padding(0, 4)
        [SNew(SBorder).BorderImage(Box(IsAct ? FLinearColor(.06f,.19f,.20f,.95f) : FLinearColor(.06f,.08f,.14f,.92f), 8.f,
            !P.bValid ? FLinearColor(.95f,.30f,.30f,.8f) : (IsAct ? FLinearColor(.38f,.96f,.80f,.9f) : FLinearColor(.25f,.32f,.45f,.6f)), 1.2f)).Padding(FMargin(12, 8))
            [SNew(SHorizontalBox)
                + SHorizontalBox::Slot().FillWidth(1.f)
                [SNew(SVerticalBox)
                    + SVerticalBox::Slot().AutoHeight()[Txt(FString::Printf(TEXT("%s  (%s v%s)  %s"),
                        *P.Title, *P.ModId, *P.Version, IsAct ? TEXT("[有効]") : TEXT("")), 14, P.bValid ? FLinearColor::White : FLinearColor(1.f,.55f,.55f), true)]
                    + SVerticalBox::Slot().AutoHeight()[Txt(P.bValid
                        ? FString::Printf(TEXT("作者:%s  |  経済:%s  |  SHA-256:%s..."), *P.Author, *P.EconomyPolicy, *P.PackageHash.Left(12))
                        : FString::Printf(TEXT("拒否理由: %s"), *P.ErrorReason), 11, FLinearColor(.75f,.82f,.92f))]]
                + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
                [SNew(SBox).WidthOverride(92.f).HeightOverride(32.f)
                    [SNew(SButton).ButtonStyle(Btn(IsAct ? FLinearColor(.20f,.28f,.32f,.8f) : FLinearColor(.96f,.78f,.30f,1.f),
                        FLinearColor(1.f,.86f,.42f,1.f), FLinearColor(.84f,.66f,.20f,1.f), FLinearColor::White, 7.f))
                        .IsEnabled(P.bValid && !IsAct)
                        .HAlign(HAlign_Center).VAlign(VAlign_Center)
                        .OnClicked_Lambda([Id]() {
                            NRStoryMod::SelectMod(Id);
                            if (State().GM.IsValid()) OpenStoryHub(State().GM.Get(), 3);
                            return FReply::Handled();
                        })[Txt(IsAct ? TEXT("使用中") : TEXT("切替"), 13, IsAct ? FLinearColor(.7f,.8f,.85f) : FLinearColor(.08f,.09f,.12f), true)]]]]];
    }
}

inline void OpenStoryHub(ANRGameMode* GM, int32 Tab) {
    using namespace NRGameplayUI;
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
        Tabs->AddSlot().FillWidth(1.f).Padding(3, 0)
        [SNew(SBox).HeightOverride(38.f)
            [SNew(SButton).ButtonStyle(Btn(Act ? FLinearColor(.96f,.78f,.30f,1.f) : FLinearColor(.08f,.11f,.18f,.95f),
                Act ? FLinearColor(1.f,.86f,.42f,1.f) : FLinearColor(.14f,.20f,.30f,1.f),
                FLinearColor(.05f,.08f,.12f,1.f), Act ? FLinearColor(.96f,.78f,.30f,1.f) : FLinearColor(.30f,.38f,.50f,.6f), 8.f))
                .HAlign(HAlign_Center).VAlign(VAlign_Center)
                .OnClicked_Lambda([I]() { if (State().GM.IsValid()) OpenStoryHub(State().GM.Get(), I); return FReply::Handled(); })
                [Txt(Names[I], 14, Act ? FLinearColor(.08f,.09f,.12f) : FLinearColor::White, Act)]]];
    }

    S.Widget = SNew(SOverlay)
        + SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
        [SNew(SBox).WidthOverride(880.f)
            [SNew(SBorder).BorderImage(Box(FLinearColor(.03f,.05f,.09f,.96f), 18.f, FLinearColor(.28f,.44f,.56f,.85f), 1.5f)).Padding(22.f)
                [SNew(SVerticalBox)
                    + SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 12)
                    [SNew(SHorizontalBox)
                        + SHorizontalBox::Slot().FillWidth(1.f)[Txt(TEXT("NIGHT RELAY STORY  —  ストーリー / ロケーション / MOD"), 20, FLinearColor(.38f,.96f,.80f), true)]
                        + SHorizontalBox::Slot().AutoWidth()
                        [SNew(SBox).WidthOverride(36.f).HeightOverride(34.f)
                            [SNew(SButton).ButtonStyle(Btn(FLinearColor(.14f,.18f,.26f,.95f), FLinearColor(.28f,.32f,.42f,1.f), FLinearColor(.08f,.10f,.14f,1.f), FLinearColor(.5f,.58f,.7f,.6f), 8.f))
                                .HAlign(HAlign_Center).VAlign(VAlign_Center)
                                .OnClicked_Lambda([]() { Close(); return FReply::Handled(); })
                                [Txt(TEXT("×"), 18, FLinearColor::White, true)]]]]
                    + SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 14)[Tabs]
                    + SVerticalBox::Slot().AutoHeight()[Body]]]];

    VP->AddViewportWidgetContent(S.Widget.ToSharedRef(), 1210);
    PC->bShowMouseCursor = true;
    FInputModeUIOnly In; In.SetWidgetToFocus(S.Widget);
    PC->SetInputMode(In);
}

inline void OpenDialogue(ANRGameMode* GM, const FString& DialogueId) {
    using namespace NRGameplayUI;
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
        ChoicesBox->AddSlot().AutoHeight().Padding(0, 4)
        [SNew(SBox).HeightOverride(42.f)
            [SNew(SButton).ButtonStyle(Btn(FLinearColor(.96f,.78f,.30f,1.f), FLinearColor(1.f,.86f,.42f,1.f), FLinearColor(.84f,.66f,.20f,1.f), FLinearColor(.96f,.78f,.30f,1.f), 10.f))
                .HAlign(HAlign_Center).VAlign(VAlign_Center)
                .OnClicked_Lambda([]() {
                    NRStoryMod::Get().Progress.ActiveDialogueId.Reset();
                    NRStoryMod::SaveProgress();
                    Close();
                    return FReply::Handled();
                })[Txt(TEXT("閉じる"), 15, FLinearColor(.08f,.09f,.12f), true)]]];
    } else {
        for (int32 I = 0; I < D->Choices.Num(); ++I) {
            const NRStoryMod::FChoiceDef Ch = D->Choices[I];
            ChoicesBox->AddSlot().AutoHeight().Padding(0, 4)
            [SNew(SBox).HeightOverride(42.f)
                [SNew(SButton).ButtonStyle(Btn(FLinearColor(.08f,.18f,.28f,.95f), FLinearColor(.14f,.30f,.46f,1.f), FLinearColor(.05f,.12f,.20f,1.f), FLinearColor(.38f,.96f,.80f,.8f), 10.f))
                    .HAlign(HAlign_Left).VAlign(VAlign_Center)
                    .OnClicked_Lambda([Ch]() {
                        const bool HasNext = NRStoryMod::ApplyChoice(Ch, FPlatformTime::Seconds());
                        if (HasNext && State().GM.IsValid()) OpenDialogue(State().GM.Get(), NRStoryMod::Get().Progress.ActiveDialogueId);
                        else Close();
                        return FReply::Handled();
                    })
                    [SNew(SBox).Padding(FMargin(14, 0))[Txt(FString::Printf(TEXT("▸ %s"), *Ch.Label), 14, FLinearColor::White, true)]]]];
        }
    }

    S.Widget = SNew(SOverlay)
        + SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(24.f, 0.f, 24.f, 44.f)
        [SNew(SBox).WidthOverride(840.f)
            [SNew(SBorder).BorderImage(Box(FLinearColor(.03f,.05f,.10f,.95f), 16.f, FLinearColor(.38f,.96f,.80f,.8f), 1.5f)).Padding(22.f)
                [SNew(SVerticalBox)
                    + SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)[Txt(D->Speaker, 17, FLinearColor(1.f,.86f,.36f), true)]
                    + SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 14)
                    [SNew(STextBlock).Text(FText::FromString(D->Text)).ColorAndOpacity(FLinearColor(.95f,.97f,1.f)).Font(NRSlateHUD::GetFont(15, false)).AutoWrapText(true)]
                    + SVerticalBox::Slot().AutoHeight()[ChoicesBox]]]];

    VP->AddViewportWidgetContent(S.Widget.ToSharedRef(), 1220);
    PC->bShowMouseCursor = true;
    FInputModeUIOnly In; In.SetWidgetToFocus(S.Widget);
    PC->SetInputMode(In);
}

} // namespace NRStoryUI
