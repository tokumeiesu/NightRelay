#pragma once
#include "CoreMinimal.h"
#include "NRCompanion.h"
#include "NRGameMode.h"
#include "NRGameplayUI.h"
#include "NRStoryMod.h"
#include "Widgets/Input/SEditableTextBox.h"

// Slate UI inspired by user references:
// - Tab 0 (Image 1): Palworld-style Box Storage + Indoor Base Worker Assignment + Detail Card
// - Tab 1 (Image 5): Genshin-style 4-Slot Team Setup Screen
// - Tab 2 (Image 3): Inventory / Equipment (incl. Grapple & Glider slots) / Player Stats Hub
namespace NRCompanionUI {

struct FState {
    TWeakObjectPtr<UGameViewportClient> Viewport;
    TWeakObjectPtr<ANRGameMode> GM;
    TSharedPtr<SWidget> Widget;
    bool bOpen = false;
    int32 Tab = 0; // 0=Box/Base, 1=Team, 2=Inventory/Stats
};
inline FState& State() { static FState S; return S; }
inline bool IsOpen() { return State().bOpen; }

inline void Close() {
    auto& S = State();
    if (S.Viewport.IsValid() && S.Widget.IsValid()) {
        S.Viewport->RemoveViewportWidgetContent(S.Widget.ToSharedRef());
    }
    if (S.GM.IsValid() && S.GM->GetWorld()) {
        if (auto* PC = S.GM->GetWorld()->GetFirstPlayerController()) {
            PC->bShowMouseCursor = false;
            FInputModeGameOnly In;
            PC->SetInputMode(In);
        }
    }
    S.Widget.Reset();
    S.bOpen = false;
}

inline void OpenHub(ANRGameMode* GM, int32 Tab = 0);

inline void BuildBoxAndBaseTab(TSharedRef<SVerticalBox> Body) {
    using namespace NRGameplayUI;
    auto& C = NRCompanion::Get();
    const auto* M = NRStoryMod::ActiveMod();

    // Indoor Base header bar
    Body->AddSlot().AutoHeight().Padding(0, 0, 0, 8)
    [SNew(SBorder).BorderImage(Box(FLinearColor(.04f,.10f,.18f,.95f), 10.f, FLinearColor(.30f,.78f,.86f,.7f), 1.f)).Padding(FMargin(12, 8))
        [SNew(SHorizontalBox)
            + SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
            [Txt(FString::Printf(TEXT("屋内拠点: %s  |  配置: %d / %d 体  |  作業倍率: %.2fx  |  スフィア: %d個"),
                *C.BaseName, NRCompanion::BaseWorkerCount(), C.BaseMaxWorkers, NRCompanion::IndoorWorkMultiplier(), C.Spheres),
                13, FLinearColor(.38f,.96f,.80f), true)]
            + SHorizontalBox::Slot().AutoWidth().Padding(4, 0)
            [SNew(SBox).WidthOverride(156.f).HeightOverride(30.f)
                [SNew(SButton).ButtonStyle(Btn(FLinearColor(.10f,.26f,.38f,.95f), FLinearColor(.16f,.38f,.54f,1.f), FLinearColor(.06f,.18f,.26f,1.f), FLinearColor(.38f,.96f,.80f,.9f), 7.f))
                    .HAlign(HAlign_Center).VAlign(VAlign_Center)
                    .OnClicked_Lambda([]() {
                        if (State().GM.IsValid() && State().GM->GetWorld()) {
                            if (auto* PC = State().GM->GetWorld()->GetFirstPlayerController()) {
                                if (APawn* P = PC->GetPawn()) {
                                    const FVector2D Geo = State().GM->GeographicPosition(P->GetActorLocation());
                                    auto& St = NRCompanion::Get();
                                    St.bHasIndoorBase = true;
                                    St.BaseLat = Geo.X; St.BaseLon = Geo.Y; St.BaseRadiusM = 28.0;
                                    St.BaseName = State().GM->AtHome() ? TEXT("自宅アパート（屋内）") : (State().GM->InsideBuilding() ? TEXT("指定建物（屋内）") : TEXT("指定ビル（屋内範囲）"));
                                    NRCompanion::Save();
                                    NREconomy::Get().Toast(TEXT("現在の建物を屋内拠点として登録しました（お供の作業範囲＝建物内）"), FPlatformTime::Seconds(), 3.8);
                                }
                            }
                        }
                        if (State().GM.IsValid()) OpenHub(State().GM.Get(), 0);
                        return FReply::Handled();
                    })[Txt(TEXT("現在の建物を拠点指定"), 12, FLinearColor::White, true)]]]
            + SHorizontalBox::Slot().AutoWidth().Padding(4, 0)
            [SNew(SBox).WidthOverride(122.f).HeightOverride(30.f)
                [SNew(SButton).ButtonStyle(Btn(FLinearColor(.16f,.24f,.18f,.95f), FLinearColor(.24f,.38f,.28f,1.f), FLinearColor(.10f,.16f,.12f,1.f), FLinearColor(.96f,.78f,.30f,.9f), 7.f))
                    .HAlign(HAlign_Center).VAlign(VAlign_Center)
                    .OnClicked_Lambda([]() {
                        auto& Ec = NREconomy::Get();
                        if (Ec.HandCash >= 1000) { Ec.HandCash -= 1000; NRCompanion::Get().Spheres += 5; NREconomy::Save(); NRCompanion::Save(); }
                        if (State().GM.IsValid()) OpenHub(State().GM.Get(), 0);
                        return FReply::Handled();
                    })[Txt(TEXT("球補充 +5 (¥1000)"), 12, FLinearColor(1.f,.86f,.36f), true)]]]
            + SHorizontalBox::Slot().AutoWidth().Padding(4, 0)
            [SNew(SBox).WidthOverride(110.f).HeightOverride(30.f)
                [SNew(SButton).ButtonStyle(Btn(FLinearColor(.42f,.18f,.34f,.95f), FLinearColor(.58f,.26f,.46f,1.f), FLinearColor(.28f,.12f,.22f,1.f), FLinearColor(.95f,.55f,.92f,.9f), 7.f))
                    .HAlign(HAlign_Center).VAlign(VAlign_Center)
                    .IsEnabled(M != nullptr && !M->Entities.IsEmpty())
                    .OnClicked_Lambda([]() {
                        if (const auto* Mod = NRStoryMod::ActiveMod(); Mod && !Mod->Entities.IsEmpty()) {
                            NRCompanion::CaptureWild(FMath::RandRange(0, Mod->Entities.Num() - 1), 0.25f, FPlatformTime::Seconds());
                        }
                        if (State().GM.IsValid()) OpenHub(State().GM.Get(), 0);
                        return FReply::Handled();
                    })[Txt(TEXT("試捕獲(同意不要)"), 11, FLinearColor::White, true)]]]]];

    // Filter / Sort row
    auto SortRow = SNew(SHorizontalBox);
    SortRow->AddSlot().FillWidth(1.f).Padding(0, 0, 8, 0)
    [SNew(SBox).HeightOverride(28.f)
        [SNew(SEditableTextBox).HintText(FText::FromString(TEXT("お供を検索...")))
            .Text(FText::FromString(C.BoxSearch))
            .OnTextChanged_Lambda([](const FText& T) { NRCompanion::Get().BoxSearch = T.ToString(); })]];
    const TCHAR* SortNames[] = {TEXT("Lv順"), TEXT("作業速度"), TEXT("属性")};
    for (int32 SIdx = 0; SIdx < 3; ++SIdx) {
        const bool Act = (C.BoxSort == SIdx);
        SortRow->AddSlot().AutoWidth().Padding(3, 0)
        [SNew(SBox).WidthOverride(76.f).HeightOverride(28.f)
            [SNew(SButton).ButtonStyle(Btn(Act ? FLinearColor(.96f,.78f,.30f,1.f) : FLinearColor(.08f,.12f,.20f,.95f),
                FLinearColor(.20f,.28f,.40f,1.f), FLinearColor(.05f,.08f,.14f,1.f), Act ? FLinearColor(.96f,.78f,.30f,1.f) : FLinearColor(.30f,.38f,.50f,.6f), 6.f))
                .HAlign(HAlign_Center).VAlign(VAlign_Center)
                .OnClicked_Lambda([SIdx]() { NRCompanion::Get().BoxSort = SIdx; if (State().GM.IsValid()) OpenHub(State().GM.Get(), 0); return FReply::Handled(); })
                [Txt(SortNames[SIdx], 11, Act ? FLinearColor(.08f,.09f,.12f) : FLinearColor::White, Act)]]];
    }
    Body->AddSlot().AutoHeight().Padding(0, 0, 0, 8)[SortRow];

    // Build filtered/sorted index list
    TArray<int32> Indices;
    for (int32 I = 0; I < C.Roster.Num(); ++I) {
        if (!C.BoxSearch.IsEmpty() && !C.Roster[I].Name.Contains(C.BoxSearch) && !C.Roster[I].Element.Contains(C.BoxSearch)) continue;
        Indices.Add(I);
    }
    Indices.Sort([&](int32 A, int32 B) {
        if (C.BoxSort == 1) return C.Roster[A].WorkSpeed > C.Roster[B].WorkSpeed;
        if (C.BoxSort == 2) return C.Roster[A].Element < C.Roster[B].Element;
        return C.Roster[A].Level > C.Roster[B].Level;
    });

    // Dual-pane layout: Left = Box & Crew list, Right = Palworld-style Detail Card
    auto LeftList = SNew(SVerticalBox);
    if (Indices.IsEmpty()) {
        LeftList->AddSlot().AutoHeight().Padding(8)[Txt(TEXT("まだお供がいません。\n・フィールドで [Q] スフィア投擲（同意不要）\n・または上の「試捕獲」ボタンで追加できます。"), 13, FLinearColor(.75f,.82f,.92f))];
    } else {
        for (int32 K = 0; K < Indices.Num() && K < 12; ++K) {
            const int32 RawIdx = Indices[K];
            const auto& P = C.Roster[RawIdx];
            const bool Sel = (C.SelectedBoxIdx == RawIdx);
            const FString Tag = P.Assignment == 100 ? TEXT("[拠点作業]") : (P.Assignment >= 0 ? FString::Printf(TEXT("[手持ち%d]"), P.Assignment + 1) : TEXT("[BOX]"));
            LeftList->AddSlot().AutoHeight().Padding(0, 2)
            [SNew(SBox).HeightOverride(38.f)
                [SNew(SButton).ButtonStyle(Btn(Sel ? FLinearColor(.12f,.30f,.44f,.96f) : FLinearColor(.06f,.09f,.16f,.92f),
                    FLinearColor(.16f,.26f,.38f,1.f), FLinearColor(.04f,.07f,.12f,1.f), Sel ? FLinearColor(.38f,.96f,.80f,1.f) : FLinearColor(.25f,.34f,.48f,.55f), 8.f))
                    .HAlign(HAlign_Left).VAlign(VAlign_Center)
                    .OnClicked_Lambda([RawIdx]() { NRCompanion::Get().SelectedBoxIdx = RawIdx; if (State().GM.IsValid()) OpenHub(State().GM.Get(), 0); return FReply::Handled(); })
                    [SNew(SBox).Padding(FMargin(10, 0))[Txt(FString::Printf(TEXT("Lv.%d  %s  (%s)  %s  作業:%d"), P.Level, *P.Name, *P.Element, *Tag, P.WorkSpeed), 12, FLinearColor::White, Sel)]]]];
        }
    }

    auto RightDetail = SNew(SVerticalBox);
    if (C.Roster.IsValidIndex(C.SelectedBoxIdx)) {
        const auto& P = C.Roster[C.SelectedBoxIdx];
        const int32 RawIdx = C.SelectedBoxIdx;
        RightDetail->AddSlot().AutoHeight()[Txt(FString::Printf(TEXT("LEVEL %d   %s"), P.Level, *P.Name), 18, FLinearColor::White, true)];
        RightDetail->AddSlot().AutoHeight().Padding(0, 4)[Txt(FString::Printf(TEXT("属性: %s  |  騎乗: %s  |  適正: %s"), *P.Element, *P.RideType, *P.WorkRole), 12, FLinearColor(.38f,.96f,.80f))];
        RightDetail->AddSlot().AutoHeight().Padding(0, 4)[Txt(FString::Printf(TEXT("HP: %d / %d   |   SAN: %d / 100   |   満腹: %d / 100"), P.Hp, P.MaxHp, P.San, P.Food), 13, FLinearColor(1.f,.86f,.36f), true)];
        RightDetail->AddSlot().AutoHeight().Padding(0, 3)[Txt(FString::Printf(TEXT("攻撃: %d  |  防御: %d  |  作業速度: %d"), P.Attack, P.Defense, P.WorkSpeed), 13, FLinearColor(.92f,.95f,1.f))];
        RightDetail->AddSlot().AutoHeight().Padding(0, 4)[Txt(FString::Printf(TEXT("現在の作業: %s"), *P.CurrentTask), 12, FLinearColor(.80f,.86f,.94f))];
        RightDetail->AddSlot().AutoHeight().Padding(0, 3)[Txt(FString::Printf(TEXT("パートナースキル: %s"), *P.PartnerSkill), 12, FLinearColor(.68f,.84f,1.f))];
        RightDetail->AddSlot().AutoHeight().Padding(0, 3, 0, 10)[Txt(FString::Printf(TEXT("パッシブ: [%s]"), *P.PassiveSkill), 12, FLinearColor(.95f,.75f,.35f), true)];

        auto AssignBtn = [&](const TCHAR* Label, int32 TargetAssign, FLinearColor Fill) {
            return SNew(SBox).HeightOverride(32.f).Padding(0, 2)
                [SNew(SButton).ButtonStyle(Btn(Fill, Fill * 1.15f, Fill * 0.85f, FLinearColor::White, 7.f))
                    .HAlign(HAlign_Center).VAlign(VAlign_Center)
                    .OnClicked_Lambda([RawIdx, TargetAssign]() {
                        auto& St = NRCompanion::Get();
                        if (!St.Roster.IsValidIndex(RawIdx)) return FReply::Handled();
                        if (TargetAssign == 100 && NRCompanion::BaseWorkerCount() >= St.BaseMaxWorkers && St.Roster[RawIdx].Assignment != 100) {
                            NREconomy::Get().Toast(TEXT("屋内拠点の配置枠が満杯です"), FPlatformTime::Seconds(), 2.5);
                        } else {
                            if (TargetAssign >= 0 && TargetAssign < 5) {
                                for (auto& Other : St.Roster) if (Other.Assignment == TargetAssign) Other.Assignment = -1;
                            }
                            St.Roster[RawIdx].Assignment = TargetAssign;
                            St.Roster[RawIdx].CurrentTask = TargetAssign == 100 ? TEXT("屋内作業中") : (TargetAssign >= 0 ? TEXT("手持ち編成") : TEXT("ボックス待機"));
                            NRCompanion::Save();
                        }
                        if (State().GM.IsValid()) OpenHub(State().GM.Get(), 0);
                        return FReply::Handled();
                    })[Txt(Label, 12, FLinearColor::White, true)]];
        };
        RightDetail->AddSlot().AutoHeight()[AssignBtn(TEXT("屋内拠点へ配置（建物内作業）"), 100, FLinearColor(.10f,.38f,.30f,.95f))];
        RightDetail->AddSlot().AutoHeight()[AssignBtn(TEXT("手持ちスロット 1 へ編成"), 0, FLinearColor(.14f,.30f,.52f,.95f))];
        RightDetail->AddSlot().AutoHeight()[AssignBtn(TEXT("ボックスへ戻す"), -1, FLinearColor(.20f,.24f,.32f,.95f))];
        RightDetail->AddSlot().AutoHeight().Padding(0, 4)
        [SNew(SBox).HeightOverride(30.f)
            [SNew(SButton).ButtonStyle(Btn(FLinearColor(.42f,.28f,.10f,.95f), FLinearColor(.58f,.38f,.14f,1.f), FLinearColor(.30f,.20f,.08f,1.f), FLinearColor(.96f,.78f,.30f,.9f), 7.f))
                .HAlign(HAlign_Center).VAlign(VAlign_Center)
                .OnClicked_Lambda([RawIdx]() {
                    auto& St = NRCompanion::Get();
                    if (St.Roster.IsValidIndex(RawIdx)) {
                        St.Roster[RawIdx].Food = 100; St.Roster[RawIdx].San = 100; St.Roster[RawIdx].Hp = St.Roster[RawIdx].MaxHp;
                        NRCompanion::Save();
                    }
                    if (State().GM.IsValid()) OpenHub(State().GM.Get(), 0);
                    return FReply::Handled();
                })[Txt(TEXT("給餌・SAN/HP 全回復"), 12, FLinearColor(1.f,.90f,.46f), true)]]];
    } else {
        RightDetail->AddSlot().AutoHeight().Padding(10)[Txt(TEXT("左のボックスからお供を選択してください。"), 13, FLinearColor(.75f,.82f,.92f))];
    }

    Body->AddSlot().AutoHeight()
    [SNew(SHorizontalBox)
        + SHorizontalBox::Slot().FillWidth(1.2f).Padding(0, 0, 10, 0)
        [SNew(SBorder).BorderImage(Box(FLinearColor(.04f,.06f,.11f,.94f), 10.f, FLinearColor(.25f,.34f,.48f,.65f), 1.f)).Padding(10.f)[LeftList]]
        + SHorizontalBox::Slot().FillWidth(1.f)
        [SNew(SBorder).BorderImage(Box(FLinearColor(.05f,.08f,.14f,.96f), 10.f, FLinearColor(.38f,.96f,.80f,.75f), 1.2f)).Padding(14.f)[RightDetail]]];
}

inline void BuildTeamTab(TSharedRef<SVerticalBox> Body) {
    using namespace NRGameplayUI;
    const auto* M = NRStoryMod::ActiveMod();
    if (!M) return;
    auto& C = NRCompanion::Get();
    Body->AddSlot().AutoHeight().Padding(0, 0, 0, 10)
    [Txt(TEXT("チーム編成（原神風 最大4人切替 / 元素共鳴ボーナス）"), 16, FLinearColor(.38f,.96f,.80f), true)];
    auto Row = SNew(SHorizontalBox);
    for (int32 Slot = 0; Slot < 4; ++Slot) {
        const bool HasCh = M->Characters.IsValidIndex(Slot);
        const bool Act = (C.ActiveCharSlot == Slot);
        const FString Name = HasCh ? M->Characters[Slot].Name : TEXT("空きスロット");
        const FString Elem = HasCh ? M->Characters[Slot].Element : TEXT("-");
        const FString Skill = HasCh ? M->Characters[Slot].AbilityName : TEXT("ストーリー進行で解放");
        Row->AddSlot().FillWidth(1.f).Padding(6, 0)
        [SNew(SBorder).BorderImage(Box(Act ? FLinearColor(.08f,.22f,.30f,.96f) : FLinearColor(.05f,.08f,.14f,.92f), 12.f,
            Act ? FLinearColor(1.f,.82f,.32f,1.f) : FLinearColor(.28f,.36f,.50f,.65f), 1.8f)).Padding(14.f)
            [SNew(SVerticalBox)
                + SVerticalBox::Slot().AutoHeight()[Txt(FString::Printf(TEXT("SLOT %d  %s"), Slot + 1, Act ? TEXT("[操作中]") : TEXT("")), 12, Act ? FLinearColor(1.f,.86f,.36f) : FLinearColor(.7f,.8f,.9f), true)]
                + SVerticalBox::Slot().AutoHeight().Padding(0, 10)[Txt(Name, 17, FLinearColor::White, true)]
                + SVerticalBox::Slot().AutoHeight().Padding(0, 4)[Txt(FString::Printf(TEXT("属性: %s"), *Elem), 13, FLinearColor(.38f,.96f,.80f))]
                + SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 14)[Txt(Skill, 12, FLinearColor(.80f,.86f,.94f))]
                + SVerticalBox::Slot().AutoHeight()
                [SNew(SBox).HeightOverride(34.f)
                    [SNew(SButton).ButtonStyle(Btn(Act ? FLinearColor(.20f,.28f,.32f,.9f) : FLinearColor(.96f,.78f,.30f,1.f),
                        FLinearColor(1.f,.86f,.42f,1.f), FLinearColor(.84f,.66f,.20f,1.f), FLinearColor::White, 8.f))
                        .IsEnabled(HasCh && !Act)
                        .HAlign(HAlign_Center).VAlign(VAlign_Center)
                        .OnClicked_Lambda([Slot]() {
                            auto& CS = NRCompanion::Get();
                            CS.ActiveCharSlot = Slot;
                            if (State().GM.IsValid() && State().GM->GetWorld()) {
                                if (auto* PC = State().GM->GetWorld()->GetFirstPlayerController()) {
                                    if (auto* Ch = Cast<ANRCharacter>(PC->GetPawn())) {
                                        auto Snap = Ch->Snapshot();
                                        Snap.outfit = Slot % 4;
                                        Ch->Restore(Snap);
                                        Ch->SelectGun(CS.CharGun[Slot]);
                                    }
                                }
                            }
                            NRCompanion::Save();
                            if (State().GM.IsValid()) OpenHub(State().GM.Get(), 1);
                            return FReply::Handled();
                        })[Txt(Act ? TEXT("出撃中") : TEXT("切替"), 13, Act ? FLinearColor(.75f,.85f,.9f) : FLinearColor(.08f,.09f,.12f), true)]]]]];
    }
    Body->AddSlot().AutoHeight()[Row];
}

inline void BuildInventoryTab(TSharedRef<SVerticalBox> Body) {
    using namespace NRGameplayUI;
    const auto& C = NRCompanion::Get();
    const auto& Ec = NREconomy::Get();
    auto Left = SNew(SVerticalBox);
    Left->AddSlot().AutoHeight().Padding(0, 0, 0, 6)[Txt(TEXT("インベントリ / 貴重品"), 15, FLinearColor(.38f,.96f,.80f), true)];
    Left->AddSlot().AutoHeight().Padding(0, 3)[Txt(FString::Printf(TEXT("• 共鳴スフィア: %d 個  ([Q] 投擲・同意不要捕獲)"), C.Spheres), 13, FLinearColor::White)];
    Left->AddSlot().AutoHeight().Padding(0, 3)[Txt(FString::Printf(TEXT("• 手持ち現金: %s  /  銀行: %s"), *NREconomy::FormatYen(Ec.HandCash), *NREconomy::FormatYen(Ec.BankBalance)), 13, FLinearColor(1.f,.86f,.36f))];
    Left->AddSlot().AutoHeight().Padding(0, 3)[Txt(FString::Printf(TEXT("• 経営ポイント: %d  (改装・メニュー・拠点拡張)"), Ec.BusinessPoints), 13, FLinearColor(.95f,.62f,.92f))];
    Left->AddSlot().AutoHeight().Padding(0, 8, 0, 4)[Txt(TEXT("マウスホイール切替ホットバー:"), 13, FLinearColor(.38f,.96f,.80f), true)];
    for (int32 I = 0; I < NRCompanion::kHotbarCount; ++I) {
        Left->AddSlot().AutoHeight().Padding(0, 1)[Txt(FString::Printf(TEXT("%s %d. %s [%s]"), I == C.HotbarIndex ? TEXT("▶") : TEXT("  "), I + 1, NRCompanion::kHotbar[I].Name, NRCompanion::kHotbar[I].Tag), 12, I == C.HotbarIndex ? FLinearColor(1.f,.86f,.36f) : FLinearColor(.80f,.86f,.94f), I == C.HotbarIndex)];
    }

    auto Right = SNew(SVerticalBox);
    Right->AddSlot().AutoHeight().Padding(0, 0, 0, 6)[Txt(FString::Printf(TEXT("PLAYER LEVEL  %d   (XP %d / %d)"), C.PlayerLevel, C.PlayerXp, C.PlayerLevel * 100), 17, FLinearColor(1.f,.86f,.36f), true)];
    Right->AddSlot().AutoHeight().Padding(0, 3)[Txt(TEXT("装備スロット:  頭 / 胴 / シールド / グライダー / アクセ"), 13, FLinearColor(.68f,.84f,1.f))];
    Right->AddSlot().AutoHeight().Padding(0, 3)[Txt(FString::Printf(TEXT("• 最大HP: 100   • スタミナ: 100   • 攻撃: %d"), 100 + C.PlayerLevel * 8), 13, FLinearColor::White)];
    Right->AddSlot().AutoHeight().Padding(0, 3)[Txt(FString::Printf(TEXT("• 防御: %d   • 作業速度倍率: %.2fx"), 80 + C.PlayerLevel * 6, NRCompanion::IndoorWorkMultiplier()), 13, FLinearColor(.38f,.96f,.80f))];
    Right->AddSlot().AutoHeight().Padding(0, 10)[Txt(TEXT("操作ガイド:\n• [F] 共通インタラクト（乗降/ドア/施設/拠点/イベント）\n• [E] お供の召喚/撤収   • [Q] スフィア投擲 / ワイヤー\n• マウスホイール: 武器・ワイヤー装置切替"), 12, FLinearColor(.82f,.88f,.95f))];

    Body->AddSlot().AutoHeight()
    [SNew(SHorizontalBox)
        + SHorizontalBox::Slot().FillWidth(1.f).Padding(0, 0, 10, 0)
        [SNew(SBorder).BorderImage(Box(FLinearColor(.04f,.07f,.12f,.95f), 10.f, FLinearColor(.25f,.34f,.48f,.65f), 1.f)).Padding(14.f)[Left]]
        + SHorizontalBox::Slot().FillWidth(1.f)
        [SNew(SBorder).BorderImage(Box(FLinearColor(.05f,.08f,.14f,.95f), 10.f, FLinearColor(.96f,.78f,.30f,.65f), 1.f)).Padding(14.f)[Right]]];
}

inline void OpenHub(ANRGameMode* GM, int32 Tab) {
    using namespace NRGameplayUI;
    if (!GM || !GM->GetWorld()) return;
    NRGameplayUI::CloseAll();
    Close();
    NRStoryMod::ScanAndLoad(false);
    NRCompanion::SyncWithMod();
    auto* PC = GM->GetWorld()->GetFirstPlayerController();
    auto* VP = GM->GetWorld()->GetGameViewport();
    if (!PC || !VP) return;

    auto& S = State();
    S.GM = GM; S.Viewport = VP; S.bOpen = true; S.Tab = FMath::Clamp(Tab, 0, 2);

    auto Body = SNew(SVerticalBox);
    if (!NRCompanion::Enabled()) {
        Body->AddSlot().AutoHeight().Padding(0, 24)
        [SNew(SBorder).BorderImage(Box(FLinearColor(.06f,.08f,.14f,.95f), 12.f, FLinearColor(.95f,.55f,.35f,.75f), 1.2f)).Padding(24.f)
            [Txt(TEXT("ストーリーMODが読み込まれていません。\n\nMOD未読込時はお供キャラクター・クエスト・専用イベントは存在しません（純オープンワールド）。\n[F3] ストーリー / MOD管理、またはランチャーの「ストーリーMOD管理 (.nrstory)」から選択してください。"), 15, FLinearColor::White)]];
    } else if (S.Tab == 0) {
        BuildBoxAndBaseTab(Body);
    } else if (S.Tab == 1) {
        BuildTeamTab(Body);
    } else {
        BuildInventoryTab(Body);
    }

    auto Tabs = SNew(SHorizontalBox);
    const TCHAR* Names[] = {TEXT("ボックス・拠点配置"), TEXT("パーティ編成 (4人)"), TEXT("インベントリ・装備・能力")};
    for (int32 I = 0; I < 3; ++I) {
        const bool Act = (S.Tab == I);
        Tabs->AddSlot().FillWidth(1.f).Padding(3, 0)
        [SNew(SBox).HeightOverride(38.f)
            [SNew(SButton).ButtonStyle(Btn(Act ? FLinearColor(.96f,.78f,.30f,1.f) : FLinearColor(.08f,.11f,.18f,.95f),
                Act ? FLinearColor(1.f,.86f,.42f,1.f) : FLinearColor(.14f,.20f,.30f,1.f),
                FLinearColor(.05f,.08f,.12f,1.f), Act ? FLinearColor(.96f,.78f,.30f,1.f) : FLinearColor(.30f,.38f,.50f,.6f), 8.f))
                .HAlign(HAlign_Center).VAlign(VAlign_Center)
                .OnClicked_Lambda([I]() { if (State().GM.IsValid()) OpenHub(State().GM.Get(), I); return FReply::Handled(); })
                [Txt(Names[I], 14, Act ? FLinearColor(.08f,.09f,.12f) : FLinearColor::White, Act)]]];
    }

    S.Widget = SNew(SOverlay)
        + SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
        [SNew(SBox).WidthOverride(920.f)
            [SNew(SBorder).BorderImage(Box(FLinearColor(.025f,.045f,.085f,.96f), 18.f, FLinearColor(.28f,.44f,.56f,.85f), 1.5f)).Padding(22.f)
                [SNew(SVerticalBox)
                    + SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 12)
                    [SNew(SHorizontalBox)
                        + SHorizontalBox::Slot().FillWidth(1.f)[Txt(TEXT("COMPANION BOX & PARTY  —  [F1] お供・拠点・編成"), 19, FLinearColor(.38f,.96f,.80f), true)]
                        + SHorizontalBox::Slot().AutoWidth()
                        [SNew(SBox).WidthOverride(36.f).HeightOverride(34.f)
                            [SNew(SButton).ButtonStyle(Btn(FLinearColor(.14f,.18f,.26f,.95f), FLinearColor(.28f,.32f,.42f,1.f), FLinearColor(.08f,.10f,.14f,1.f), FLinearColor(.5f,.58f,.7f,.6f), 8.f))
                                .HAlign(HAlign_Center).VAlign(VAlign_Center)
                                .OnClicked_Lambda([]() { Close(); return FReply::Handled(); })[Txt(TEXT("×"), 18, FLinearColor::White, true)]]]]
                    + SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 12)[Tabs]
                    + SVerticalBox::Slot().AutoHeight()[Body]]]];

    VP->AddViewportWidgetContent(S.Widget.ToSharedRef(), 1215);
    PC->bShowMouseCursor = true;
    FInputModeUIOnly In; In.SetWidgetToFocus(S.Widget);
    PC->SetInputMode(In);
}

} // namespace NRCompanionUI
