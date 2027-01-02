#pragma once
#include "CoreMinimal.h"
#include "NRCompanion.h"
#include "NRDesignTokens.h"
#include "NRGameMode.h"
#include "NRGameplayUI.h"
#include "NRStoryMod.h"
#include "Widgets/Input/SEditableTextBox.h"

// Restyled onto unified NRUI ("Nocturnal Frosted Glass + Tactical Hairline Grid"):
// - Tab 0: Palworld-style Box Storage + Indoor Base Worker Assignment + Detail Card
// - Tab 1: Genshin-style 4-Slot Live Character Team Setup
// - Tab 2: Inventory / Equipment / Player Stats Hub
namespace NRCompanionUI {

struct FState {
    TWeakObjectPtr<UGameViewportClient> Viewport;
    TWeakObjectPtr<ANRGameMode> GM;
    TSharedPtr<SWidget> Widget;
    bool bOpen = false;
    int32 Tab = 0;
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
    NRUI::Pool().Reset();
    S.bOpen = false;
}

inline void OpenHub(ANRGameMode* GM, int32 Tab = 0);

inline FLinearColor ElemTint(const FString& Elem) {
    if (Elem == TEXT("雷")) return NRUI::Color::AccentGold;
    if (Elem == TEXT("風")) return NRUI::Color::AccentMint;
    if (Elem == TEXT("光")) return FLinearColor(1.f, 0.96f, 0.78f);
    if (Elem == TEXT("重力")) return NRUI::Color::AccentViolet;
    if (Elem == TEXT("氷")) return NRUI::Color::AccentTeal;
    return NRUI::Color::AccentTeal;
}

inline void BuildBoxAndBaseTab(TSharedRef<SVerticalBox> Body) {
    auto& C = NRCompanion::Get();
    const auto* M = NRStoryMod::ActiveMod();

    // Clean top indoor base summary bar
    Body->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f)
    [NRUI::GlassCard(
        SNew(SHorizontalBox)
            + SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
            [SNew(SVerticalBox)
                + SVerticalBox::Slot().AutoHeight()[NRUI::Text(TEXT("INDOOR BASE  •  指定建物内ワークスペース"), 9.f, NRUI::Color::AccentMint, true)]
                + SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f)
                [NRUI::Text(FString::Printf(TEXT("%s   ・   稼働 %d/%d 体   ・   効率 %.2fx   ・   スフィア %d"),
                    *C.BaseName, NRCompanion::BaseWorkerCount(), C.BaseMaxWorkers, NRCompanion::IndoorWorkMultiplier(), C.Spheres), 13.f, NRUI::Color::TextPrimary, true)]]
            + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(4.f, 0.f)
            [SNew(SBox).WidthOverride(146.f)[NRUI::SecondaryBtn(TEXT("この建物を拠点指定"), []() {
                if (State().GM.IsValid() && State().GM->GetWorld()) {
                    if (auto* PC = State().GM->GetWorld()->GetFirstPlayerController()) {
                        if (APawn* P = PC->GetPawn()) {
                            const FVector2D Geo = State().GM->GeographicPosition(P->GetActorLocation());
                            auto& St = NRCompanion::Get();
                            St.bHasIndoorBase = true;
                            St.BaseLat = Geo.X; St.BaseLon = Geo.Y; St.BaseRadiusM = 28.0;
                            St.BaseName = State().GM->AtHome() ? TEXT("自宅アパート（屋内）") : (State().GM->InsideBuilding() ? TEXT("指定建物（屋内）") : TEXT("指定ビル（屋内範囲）"));
                            NRCompanion::Save();
                            NREconomy::Get().Toast(TEXT("現在の建物を屋内拠点に登録しました"), FPlatformTime::Seconds(), 3.2);
                        }
                    }
                }
                if (State().GM.IsValid()) OpenHub(State().GM.Get(), 0);
                return FReply::Handled();
            }, 32.f, true, NRUI::Color::AccentMint)]]
            + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(4.f, 0.f)
            [SNew(SBox).WidthOverride(112.f)[NRUI::SecondaryBtn(TEXT("+5球 (¥1000)"), []() {
                auto& Ec = NREconomy::Get();
                if (Ec.HandCash >= 1000) { Ec.HandCash -= 1000; NRCompanion::Get().Spheres += 5; NREconomy::Save(); NRCompanion::Save(); }
                if (State().GM.IsValid()) OpenHub(State().GM.Get(), 0);
                return FReply::Handled();
            }, 32.f, true, NRUI::Color::AccentGold)]]
            + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(4.f, 0.f)
            [SNew(SBox).WidthOverride(102.f)[NRUI::PrimaryBtn(TEXT("試捕獲"), []() {
                if (const auto* Mod = NRStoryMod::ActiveMod(); Mod && !Mod->Entities.IsEmpty()) {
                    NRCompanion::CaptureWild(FMath::RandRange(0, Mod->Entities.Num() - 1), 0.25f, FPlatformTime::Seconds());
                }
                if (State().GM.IsValid()) OpenHub(State().GM.Get(), 0);
                return FReply::Handled();
            }, 32.f, M != nullptr && !M->Entities.IsEmpty())]],
        FMargin(14.f, 10.f), NRUI::Color::SurfacePanel, FLinearColor(0.227f, 0.839f, 0.620f, 0.35f))];

    // Search + Sort row
    auto SortRow = SNew(SHorizontalBox);
    SortRow->AddSlot().FillWidth(1.f).Padding(0.f, 0.f, 8.f, 0.f)
    [SNew(SBox).HeightOverride(30.f)
        [SNew(SEditableTextBox).HintText(FText::FromString(TEXT("ボックス内を検索...")))
            .Text(FText::FromString(C.BoxSearch))
            .OnTextChanged_Lambda([](const FText& T) { NRCompanion::Get().BoxSearch = T.ToString(); })]];
    const TCHAR* SortNames[] = {TEXT("Lv順"), TEXT("作業速度"), TEXT("属性")};
    for (int32 SIdx = 0; SIdx < 3; ++SIdx) {
        const bool Act = (C.BoxSort == SIdx);
        SortRow->AddSlot().AutoWidth().Padding(3.f, 0.f)
        [SNew(SBox).WidthOverride(74.f)
            [Act
                ? NRUI::PrimaryBtn(SortNames[SIdx], [SIdx]() { NRCompanion::Get().BoxSort = SIdx; if (State().GM.IsValid()) OpenHub(State().GM.Get(), 0); return FReply::Handled(); }, 30.f)
                : NRUI::SecondaryBtn(SortNames[SIdx], [SIdx]() { NRCompanion::Get().BoxSort = SIdx; if (State().GM.IsValid()) OpenHub(State().GM.Get(), 0); return FReply::Handled(); }, 30.f)]];
    }
    Body->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f)[SortRow];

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

    auto LeftList = SNew(SVerticalBox);
    if (Indices.IsEmpty()) {
        LeftList->AddSlot().AutoHeight().Padding(10.f)
        [NRUI::Text(TEXT("まだお供が登録されていません。\nフィールドで [Q] スフィア投擲（同意不要）、または右上の「試捕獲」で追加できます。"), 13.f, NRUI::Color::TextMuted, false, true)];
    } else {
        for (int32 K = 0; K < Indices.Num() && K < 10; ++K) {
            const int32 RawIdx = Indices[K];
            const auto& P = C.Roster[RawIdx];
            const bool Sel = (C.SelectedBoxIdx == RawIdx);
            const FLinearColor ECol = ElemTint(P.Element);
            const FString RoleTag = P.Assignment == 100 ? TEXT("拠点") : (P.Assignment >= 0 ? FString::Printf(TEXT("手持ち%d"), P.Assignment + 1) : TEXT("BOX"));
            LeftList->AddSlot().AutoHeight().Padding(0.f, 2.f)
            [SNew(SBox).HeightOverride(40.f)
                [SNew(SButton)
                    .ButtonStyle(NRUI::MakeButtonStyle(
                        Sel ? FLinearColor(0.29f, 0.87f, 0.87f, 0.14f) : NRUI::Color::SurfacePanel,
                        NRUI::Color::SurfaceHover, NRUI::Color::SurfacePress,
                        Sel ? NRUI::Color::AccentTeal : NRUI::Color::Hairline, NRUI::Color::AccentTeal, NRUI::Radius::Control))
                    .HAlign(HAlign_Fill).VAlign(VAlign_Center)
                    .OnClicked_Lambda([RawIdx]() { NRCompanion::Get().SelectedBoxIdx = RawIdx; if (State().GM.IsValid()) OpenHub(State().GM.Get(), 0); return FReply::Handled(); })
                    [SNew(SHorizontalBox)
                        + SHorizontalBox::Slot().AutoWidth().Padding(8.f, 0.f, 8.f, 0.f).VAlign(VAlign_Center)[NRUI::Badge(P.Element, ECol, 10.f)]
                        + SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[NRUI::Text(FString::Printf(TEXT("Lv.%d  %s"), P.Level, *P.Name), 13.f, NRUI::Color::TextPrimary, Sel)]
                        + SHorizontalBox::Slot().AutoWidth().Padding(4.f, 0.f, 8.f, 0.f).VAlign(VAlign_Center)[NRUI::Badge(RoleTag, P.Assignment == 100 ? NRUI::Color::AccentMint : NRUI::Color::TextSecondary, 10.f)]]]];
        }
    }

    auto RightDetail = SNew(SVerticalBox);
    if (C.Roster.IsValidIndex(C.SelectedBoxIdx)) {
        const auto& P = C.Roster[C.SelectedBoxIdx];
        const int32 RawIdx = C.SelectedBoxIdx;
        const FLinearColor ECol = ElemTint(P.Element);
        RightDetail->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)
        [SNew(SHorizontalBox)
            + SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[NRUI::Text(P.Name, 19.f, NRUI::Color::TextPrimary, true)]
            + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[NRUI::Badge(FString::Printf(TEXT("LV %d"), P.Level), ECol, 11.f)]];
        RightDetail->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f)
        [NRUI::Text(FString::Printf(TEXT("騎乗: %s  •  適正: %s  •  %s"), *P.RideType, *P.WorkRole, *P.CurrentTask), 11.f, NRUI::Color::TextSecondary)];

        RightDetail->AddSlot().AutoHeight().Padding(0.f, 3.f)[NRUI::StatBar(TEXT("HP"), float(P.Hp) / float(FMath::Max(1, P.MaxHp)), FString::Printf(TEXT("%d / %d"), P.Hp, P.MaxHp), NRUI::Color::AccentMint)];
        RightDetail->AddSlot().AutoHeight().Padding(0.f, 3.f)[NRUI::StatBar(TEXT("SAN"), float(P.San) / 100.f, FString::Printf(TEXT("%d / 100"), P.San), NRUI::Color::AccentTeal)];
        RightDetail->AddSlot().AutoHeight().Padding(0.f, 3.f, 0.f, 10.f)[NRUI::StatBar(TEXT("FOOD"), float(P.Food) / 100.f, FString::Printf(TEXT("%d%%"), P.Food), NRUI::Color::AccentGold)];

        RightDetail->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f)
        [SNew(SHorizontalBox)
            + SHorizontalBox::Slot().FillWidth(1.f)[NRUI::Text(FString::Printf(TEXT("ATK  %d"), P.Attack), 12.f, NRUI::Color::TextPrimary, true)]
            + SHorizontalBox::Slot().FillWidth(1.f)[NRUI::Text(FString::Printf(TEXT("DEF  %d"), P.Defense), 12.f, NRUI::Color::TextPrimary, true)]
            + SHorizontalBox::Slot().FillWidth(1.f)[NRUI::Text(FString::Printf(TEXT("WORK  %d"), P.WorkSpeed), 12.f, NRUI::Color::AccentMint, true)]];

        RightDetail->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f)
        [SNew(SHorizontalBox)
            + SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 6.f, 0.f)[NRUI::Badge(P.PartnerSkill, NRUI::Color::AccentTeal, 10.f)]
            + SHorizontalBox::Slot().AutoWidth()[NRUI::Badge(P.PassiveSkill, NRUI::Color::AccentGold, 10.f)]];

        auto Assign = [&](const TCHAR* Label, int32 Target, bool Primary, FLinearColor Col = NRUI::Color::AccentMint) {
            return Primary
                ? NRUI::PrimaryBtn(Label, [RawIdx, Target]() {
                    auto& St = NRCompanion::Get();
                    if (!St.Roster.IsValidIndex(RawIdx)) return FReply::Handled();
                    if (Target == 100 && NRCompanion::BaseWorkerCount() >= St.BaseMaxWorkers && St.Roster[RawIdx].Assignment != 100) {
                        NREconomy::Get().Toast(TEXT("屋内拠点の配置枠が満杯です"), FPlatformTime::Seconds(), 2.5);
                    } else {
                        if (Target >= 0 && Target < 5) for (auto& O : St.Roster) if (O.Assignment == Target) O.Assignment = -1;
                        St.Roster[RawIdx].Assignment = Target;
                        St.Roster[RawIdx].CurrentTask = Target == 100 ? TEXT("屋内作業中") : (Target >= 0 ? TEXT("手持ち編成") : TEXT("ボックス待機"));
                        NRCompanion::Save();
                    }
                    if (State().GM.IsValid()) OpenHub(State().GM.Get(), 0);
                    return FReply::Handled();
                }, 32.f, true, Col)
                : NRUI::SecondaryBtn(Label, [RawIdx, Target]() {
                    auto& St = NRCompanion::Get();
                    if (St.Roster.IsValidIndex(RawIdx)) {
                        if (Target >= 0 && Target < 5) for (auto& O : St.Roster) if (O.Assignment == Target) O.Assignment = -1;
                        St.Roster[RawIdx].Assignment = Target;
                        St.Roster[RawIdx].CurrentTask = Target >= 0 ? TEXT("手持ち編成") : TEXT("ボックス待機");
                        NRCompanion::Save();
                    }
                    if (State().GM.IsValid()) OpenHub(State().GM.Get(), 0);
                    return FReply::Handled();
                }, 30.f);
        };
        RightDetail->AddSlot().AutoHeight().Padding(0.f, 2.f)[Assign(TEXT("屋内拠点へ配置"), 100, true, NRUI::Color::AccentMint)];
        RightDetail->AddSlot().AutoHeight().Padding(0.f, 2.f)[SNew(SHorizontalBox)
            + SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 3.f, 0.f)[Assign(TEXT("手持ち 1"), 0, false)]
            + SHorizontalBox::Slot().FillWidth(1.f).Padding(3.f, 0.f, 0.f, 0.f)[Assign(TEXT("ボックス"), -1, false)]];
        RightDetail->AddSlot().AutoHeight().Padding(0.f, 4.f)
        [NRUI::SecondaryBtn(TEXT("給餌・SAN / HP 回復"), [RawIdx]() {
            auto& St = NRCompanion::Get();
            if (St.Roster.IsValidIndex(RawIdx)) { St.Roster[RawIdx].Food = 100; St.Roster[RawIdx].San = 100; St.Roster[RawIdx].Hp = St.Roster[RawIdx].MaxHp; NRCompanion::Save(); }
            if (State().GM.IsValid()) OpenHub(State().GM.Get(), 0);
            return FReply::Handled();
        }, 30.f, true, NRUI::Color::AccentGold)];
    } else {
        RightDetail->AddSlot().AutoHeight().Padding(10.f)[NRUI::Text(TEXT("左リストからお供を選択してください。"), 13.f, NRUI::Color::TextMuted)];
    }

    Body->AddSlot().AutoHeight()
    [SNew(SHorizontalBox)
        + SHorizontalBox::Slot().FillWidth(1.25f).Padding(0.f, 0.f, 10.f, 0.f)[NRUI::GlassCard(LeftList, FMargin(10.f))]
        + SHorizontalBox::Slot().FillWidth(1.f)[NRUI::GlassCard(RightDetail, FMargin(16.f), NRUI::Color::SurfacePanel, NRUI::Color::HairlineStrong)]];
}

inline void BuildTeamTab(TSharedRef<SVerticalBox> Body) {
    const auto* M = NRStoryMod::ActiveMod();
    if (!M) return;
    auto& C = NRCompanion::Get();
    auto Row = SNew(SHorizontalBox);
    for (int32 Slot = 0; Slot < 4; ++Slot) {
        const bool HasCh = M->Characters.IsValidIndex(Slot);
        const bool Act = (C.ActiveCharSlot == Slot);
        const FString Name = HasCh ? M->Characters[Slot].Name : TEXT("空き枠");
        const FString Elem = HasCh ? M->Characters[Slot].Element : TEXT("—");
        const FLinearColor ECol = HasCh ? ElemTint(Elem) : NRUI::Color::TextMuted;
        Row->AddSlot().FillWidth(1.f).Padding(5.f, 0.f)
        [NRUI::GlassCard(
            SNew(SVerticalBox)
                + SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)
                [SNew(SHorizontalBox)
                    + SHorizontalBox::Slot().FillWidth(1.f)[NRUI::Keycap(FString::Printf(TEXT("%d"), Slot + 1), Act ? NRUI::Color::AccentGold : NRUI::Color::TextSecondary)]
                    + SHorizontalBox::Slot().AutoWidth()[Act ? NRUI::Badge(TEXT("操作中"), NRUI::Color::AccentGold, 10.f) : NRUI::Badge(Elem, ECol, 10.f)]]
                + SVerticalBox::Slot().AutoHeight().Padding(0.f, 10.f, 0.f, 4.f)[NRUI::Text(Name, 17.f, NRUI::Color::TextPrimary, true)]
                + SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 12.f)[NRUI::Text(HasCh ? M->Characters[Slot].AbilityName : TEXT("物語進行で解放"), 11.f, NRUI::Color::TextSecondary, false, true)]
                + SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 12.f)[NRUI::StatBar(TEXT("HP"), float(C.CharHp[Slot]) * 0.01f, FString::Printf(TEXT("%.0f"), C.CharHp[Slot]), NRUI::Color::AccentMint, 5.f)]
                + SVerticalBox::Slot().AutoHeight()
                [Act
                    ? NRUI::SecondaryBtn(TEXT("出撃中"), []() { return FReply::Handled(); }, 34.f, false)
                    : NRUI::PrimaryBtn(TEXT("切替"), [Slot]() {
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
                    }, 34.f, HasCh)],
            FMargin(16.f), Act ? FLinearColor(0.941f, 0.761f, 0.294f, 0.08f) : NRUI::Color::SurfaceCard,
            Act ? NRUI::Color::AccentGold : NRUI::Color::Hairline)];
    }
    Body->AddSlot().AutoHeight()[Row];
}

inline void BuildInventoryTab(TSharedRef<SVerticalBox> Body) {
    const auto& C = NRCompanion::Get();
    const auto& Ec = NREconomy::Get();
    auto Left = SNew(SVerticalBox);
    Left->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)[NRUI::Text(TEXT("INVENTORY  •  所持品 / ホットバー"), 11.f, NRUI::Color::AccentTeal, true)];
    Left->AddSlot().AutoHeight().Padding(0.f, 2.f)[NRUI::Text(FString::Printf(TEXT("共鳴スフィア: %d 個  ([Q] 同意不要捕獲)"), C.Spheres), 13.f, NRUI::Color::TextPrimary)];
    Left->AddSlot().AutoHeight().Padding(0.f, 2.f)[NRUI::Text(FString::Printf(TEXT("手持ち: %s  •  銀行: %s"), *NREconomy::FormatYen(Ec.HandCash), *NREconomy::FormatYen(Ec.BankBalance)), 13.f, NRUI::Color::AccentGold)];
    Left->AddSlot().AutoHeight().Padding(0.f, 2.f, 0.f, 10.f)[NRUI::Text(FString::Printf(TEXT("経営ポイント: %d PT"), Ec.BusinessPoints), 13.f, NRUI::Color::AccentViolet)];
    for (int32 I = 0; I < NRCompanion::kHotbarCount; ++I) {
        const bool Act = (I == C.HotbarIndex);
        Left->AddSlot().AutoHeight().Padding(0.f, 1.5f)
        [SNew(SHorizontalBox)
            + SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 6.f, 0.f)[NRUI::Badge(NRCompanion::kHotbar[I].Tag, Act ? NRUI::Color::AccentGold : NRUI::Color::TextMuted, 9.f)]
            + SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[NRUI::Text(NRCompanion::kHotbar[I].Name, 12.f, Act ? NRUI::Color::AccentGold : NRUI::Color::TextSecondary, Act)]];
    }

    auto Right = SNew(SVerticalBox);
    Right->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)[NRUI::Text(FString::Printf(TEXT("LEVEL %d"), C.PlayerLevel), 22.f, NRUI::Color::AccentGold, true)];
    Right->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 12.f)[NRUI::StatBar(TEXT("XP"), float(C.PlayerXp) / float(FMath::Max(1, C.PlayerLevel * 100)), FString::Printf(TEXT("%d / %d"), C.PlayerXp, C.PlayerLevel * 100), NRUI::Color::AccentTeal)];
    Right->AddSlot().AutoHeight().Padding(0.f, 3.f)[NRUI::Text(TEXT("装備スロット:  頭 / 胴 / シールド / グライダー / アクセ"), 12.f, NRUI::Color::TextSecondary)];
    Right->AddSlot().AutoHeight().Padding(0.f, 8.f)[NRUI::StatBar(TEXT("ATTACK"), 0.55f, FString::Printf(TEXT("%d"), 100 + C.PlayerLevel * 8), NRUI::Color::AccentCoral)];
    Right->AddSlot().AutoHeight().Padding(0.f, 3.f)[NRUI::StatBar(TEXT("DEFENSE"), 0.48f, FString::Printf(TEXT("%d"), 80 + C.PlayerLevel * 6), NRUI::Color::AccentTeal)];
    Right->AddSlot().AutoHeight().Padding(0.f, 3.f, 0.f, 12.f)[NRUI::StatBar(TEXT("WORK SPEED"), FMath::Min(1.f, float(NRCompanion::IndoorWorkMultiplier() * 0.4)), FString::Printf(TEXT("%.2fx"), NRCompanion::IndoorWorkMultiplier()), NRUI::Color::AccentMint)];
    Right->AddSlot().AutoHeight()[NRUI::Text(TEXT("ホイール: 武器/ワイヤー切替  •  [Space空中]: 滑空  •  [F]: 共通操作"), 11.f, NRUI::Color::TextMuted)];

    Body->AddSlot().AutoHeight()
    [SNew(SHorizontalBox)
        + SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 8.f, 0.f)[NRUI::GlassCard(Left, FMargin(16.f))]
        + SHorizontalBox::Slot().FillWidth(1.f)[NRUI::GlassCard(Right, FMargin(16.f), NRUI::Color::SurfacePanel, NRUI::Color::HairlineStrong)]];
}

inline void OpenHub(ANRGameMode* GM, int32 Tab) {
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
        Body->AddSlot().AutoHeight()
        [NRUI::GlassCard(
            SNew(SVerticalBox)
                + SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)[NRUI::Badge(TEXT("NO STORY MOD LOADED"), NRUI::Color::AccentCoral)]
                + SVerticalBox::Slot().AutoHeight()[NRUI::Text(TEXT("MOD未読込時はお供キャラクター・クエスト・専用イベントは存在しません（純オープンワールド）。"), 14.f, NRUI::Color::TextPrimary, true, true)]
                + SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f)[NRUI::Text(TEXT("[F3] ストーリー / MOD管理、またはランチャーの「ストーリーMOD管理」から選択してください。"), 12.f, NRUI::Color::TextMuted, false, true)],
            FMargin(24.f))];
    } else if (S.Tab == 0) BuildBoxAndBaseTab(Body);
    else if (S.Tab == 1) BuildTeamTab(Body);
    else BuildInventoryTab(Body);

    auto Tabs = SNew(SHorizontalBox);
    const TCHAR* Names[] = {TEXT("ボックス・拠点配置"), TEXT("パーティ編成 (4人)"), TEXT("インベントリ・装備・能力")};
    for (int32 I = 0; I < 3; ++I) {
        const bool Act = (S.Tab == I);
        Tabs->AddSlot().FillWidth(1.f).Padding(3.f, 0.f)
        [Act
            ? NRUI::PrimaryBtn(Names[I], [I]() { if (State().GM.IsValid()) OpenHub(State().GM.Get(), I); return FReply::Handled(); }, 34.f)
            : NRUI::SecondaryBtn(Names[I], [I]() { if (State().GM.IsValid()) OpenHub(State().GM.Get(), I); return FReply::Handled(); }, 34.f)];
    }

    S.Widget = NRUI::ModalShell(
        TEXT("COMPANION BOX & PARTY SYSTEM"), TEXT("お供・屋内拠点・編成"), 920.f,
        NRUI::Keycap(TEXT("F1"), NRUI::Color::AccentGold),
        NRUI::GlassCard(Tabs, FMargin(4.f), NRUI::Color::SurfacePanel, NRUI::Color::Hairline, NRUI::Radius::Card),
        Body, []() { Close(); }, NRUI::Color::AccentGold);

    VP->AddViewportWidgetContent(S.Widget.ToSharedRef(), 1215);
    PC->bShowMouseCursor = true;
    FInputModeUIOnly In; In.SetWidgetToFocus(S.Widget);
    PC->SetInputMode(In);
}

} // namespace NRCompanionUI
