#include "NRGameMode.h"
#include "NRGameModeInternal.h"
#include "NRSessionStore.h"
#include "NRCharacter.h"
#include "HAL/FileManager.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/Guid.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "GameFramework/PlayerController.h"
#include "Engine/World.h"
#include "Engine/GameViewportClient.h"
#include "Kismet/GameplayStatics.h"
#include "Framework/Application/SlateApplication.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Styling/CoreStyle.h"
#include "Styling/SlateTypes.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Images/SThrobber.h"
#include "Widgets/Images/SImage.h"
#include "Engine/TextureRenderTarget2D.h"
#include "NRLookStage.h"
#include "TimerManager.h"
#include "NRSlateHUD.h"
#include "Engine/Texture2D.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Layout/SUniformGridPanel.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/SLeafWidget.h"
#include "Rendering/DrawElements.h"

namespace NRStartup {
struct FMenu {
    TWeakObjectPtr<ANRGameMode> Game;
    TWeakObjectPtr<UGameViewportClient> Viewport;
    TSharedPtr<SWidget> Overlay;
    TSharedPtr<SVerticalBox> Body;
    TArray<TSharedPtr<FSlateBrush>> BackdropBrushes;
    TArray<TSharedPtr<FSlateBrush>> Brushes;
    TArray<TSharedPtr<FButtonStyle>> ButtonStyles;
    TSharedPtr<FEditableTextBoxStyle> InputStyle,RetiredInput;
    TArray<TSharedPtr<FSlateBrush>> RetiredBrushes;
    TArray<TSharedPtr<FButtonStyle>> RetiredButtons;
    FString Name, Hint;
    bool bHintError=false;
    int32 Confirm=-1;
    FNRLook Look;
    TWeakObjectPtr<ANRLookStage> Stage;
    void ReleaseStudio(){if(Stage.IsValid())Stage->Destroy();Stage.Reset();}
    bool Loading=false,Editing=false,InGame=false,New=false;
    int32 Slot=-1,Tab=0,Group=0,BodyTab=0;
    int32 PreviousPage=-1;
    TSharedPtr<SScrollBox> Scroll;
    TWeakObjectPtr<ANRCharacter> Subject;
    void Refresh(){if(Stage.IsValid())Stage->Present(Look);}

    const FSlateBrush* MakeBackdropBox(const FLinearColor& Fill, float Radius=0.f){
        auto Brush=MakeShared<FSlateRoundedBoxBrush>(Fill,Radius);
        BackdropBrushes.Add(Brush);
        return &Brush.Get();
    }

    const FSlateBrush* MakeBox(const FLinearColor& Fill, float Radius=0.f,
                               const FLinearColor& Outline=FLinearColor::Transparent, float Thickness=0.f){
        auto Brush=MakeShared<FSlateRoundedBoxBrush>(Fill,Radius);
        if(Thickness>0.f&&Outline.A>0.001f){
            Brush->OutlineSettings=FSlateBrushOutlineSettings(Radius,FSlateColor(Outline),Thickness);
            Brush->OutlineSettings.bUseBrushTransparency=false;
        }
        Brushes.Add(Brush);
        return &Brush.Get();
    }

    const FButtonStyle* MakeButtonStyle(const FLinearColor& Normal, const FLinearColor& Hovered,
                                        const FLinearColor& Pressed, const FLinearColor& Outline,
                                        float Radius=8.f, float OutlineW=1.f){
        auto Style=MakeShared<FButtonStyle>(FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("Button"));
        Style->SetNormal(*MakeBox(Normal,Radius,Outline,OutlineW));
        Style->SetHovered(*MakeBox(Hovered,Radius,FLinearColor(Outline.R,Outline.G,Outline.B,FMath::Min(1.f,Outline.A+0.35f)),OutlineW+0.5f));
        Style->SetPressed(*MakeBox(Pressed,Radius,Outline,OutlineW));
        Style->SetNormalPadding(FMargin(0));
        Style->SetPressedPadding(FMargin(0,1,0,-1));
        ButtonStyles.Add(Style);
        return &Style.Get();
    }
};
static TSharedPtr<FMenu> Menu;

void RestoreGameInput(APlayerController* PC){
    if(!PC)return;
    PC->ResetIgnoreMoveInput();
    PC->ResetIgnoreLookInput();
    PC->SetIgnoreMoveInput(false);
    PC->SetIgnoreLookInput(false);
    PC->bShowMouseCursor=false;
    FInputModeGameOnly GameModeInput;
    PC->SetInputMode(GameModeInput);
    if(FSlateApplication::IsInitialized()){
        FSlateApplication::Get().ClearKeyboardFocus(EFocusCause::Cleared);
        FSlateApplication::Get().SetAllUserFocusToGameViewport();
    }
}

static FString Meta(int32 Slot){return NRSession::SlotFile(TEXT("startup-profile-v1.json"),Slot);}
static TSharedPtr<FJsonObject> Metadata(int32 Slot){const auto N=Meta(Slot);return NRSession::ReadObject(*N,2048);}
static FString Title(int32 Slot){
    FString N;const auto Data=Metadata(Slot);
    if(Data&&Data->TryGetStringField(TEXT("name"),N)&&!N.IsEmpty())return N;
    return Slot==0?TEXT("既存プレイヤー"):FString::Printf(TEXT("プレイヤー %d"),Slot+1);
}
static FString AppearanceSummary(int32 Slot){
    const auto File=NRSession::AppearanceFile(Slot);
    const auto Profile=NRSession::ReadObject(*File,32768);
    if(!Profile)return TEXT("デフォルト外見");
    const int32 Face=NRSession::ReadChoice(Profile,TEXT("face"),FNRFaceShape::Models-1)+1;
    const int32 Outfit=NRSession::ReadChoice(Profile,TEXT("outfit"),3)+1;
    const int32 H=Profile->HasField(TEXT("height"))?90+NRSession::ReadChoice(Profile,TEXT("height"),4)*5:100;
    return FString::Printf(TEXT("顔 %d  •  衣装 %d  •  身長 %d%%"),Face,Outfit,H);
}
static bool ArchivePlayer(int32 Slot){
    if(Slot<0||Slot>3)return false;
    const auto MetaName=Meta(Slot);
    auto Tombstone=MakeShared<FJsonObject>();
    Tombstone->SetStringField(TEXT("name"),Title(Slot));
    Tombstone->SetBoolField(TEXT("deleted"),true);
    if(!NRSession::SaveObject(*MetaName,Tombstone))return false;
    // Slot zero predates named profiles and may use implicit legacy data.
    if(Slot==0)return true;
    const auto Base=FPaths::GetPath(NRSession::ProfileFile(*MetaName));
    const auto Backup=FPaths::Combine(Base,TEXT("profile-archive"),FGuid::NewGuid().ToString(EGuidFormats::Digits));
    auto& Files=IFileManager::Get();
    if(!Files.MakeDirectory(*Backup,true))return false;
    const TArray<FString> Names={
        NRSession::AppearanceFile(Slot),
        NRSession::AutoSaveFile(Slot),
        NRSession::SlotFile(TEXT("NightRelay-state-v1.json"),Slot),
        NRSession::SlotFile(TEXT("NightRelay-life-v1.json"),Slot),
    };
    TArray<FString> Moved;
    auto Rollback=[&]{
        for(int32 I=Moved.Num()-1;I>=0;--I){
            const auto Source=NRSession::ProfileFile(*Moved[I]),Saved=FPaths::Combine(Backup,Moved[I]);
            Files.Move(*Source,*Saved,false,false);
        }
    };
    for(const auto& Name:Names){
        const auto Source=NRSession::ProfileFile(*Name),Saved=FPaths::Combine(Backup,Name);
        if(!Files.FileExists(*Source))continue;
        if(!Files.Move(*Saved,*Source,false,false)){Rollback();return false;}
        Moved.Add(Name);
    }
    // The live tombstone moves LAST. A partial failure never frees a slot.
    const auto MetaPath=NRSession::ProfileFile(*MetaName),ArchiveMeta=FPaths::Combine(Backup,MetaName);
    if(!Files.Move(*ArchiveMeta,*MetaPath,false,false)){Rollback();return false;}
    return true;
}
bool HasActiveMenu(){return Menu&&!Menu->Loading;}
bool IsLoading(){return Menu&&Menu->Loading;}
void Remove(){
    if(!Menu)return;
    UWorld* W=Menu->Game.IsValid()?Menu->Game->GetWorld():nullptr;
    if(Menu->Viewport.IsValid()&&Menu->Overlay)Menu->Viewport->RemoveViewportWidgetContent(Menu->Overlay.ToSharedRef());
    const bool InGame=Menu->InGame;
    Menu->ReleaseStudio();Menu.Reset();
    if(InGame&&W)UGameplayStatics::SetGamePaused(W,false);
    if(W)RestoreGameInput(W->GetFirstPlayerController());
}
static void Render(const TSharedRef<FMenu>& F);
static void Play(const TSharedRef<FMenu>& F,int32 Slot){
    if(F->Loading||!F->Game.IsValid()||!NRSession::SelectSlot(Slot)){
        F->Hint=TEXT("このセーブデータを読み込めませんでした。別のスロットを選択してください。");
        F->bHintError=true;Render(F);return;
    }
    F->ReleaseStudio();F->Loading=true;F->Hint.Empty();F->bHintError=false;Render(F);
    if(FSlateApplication::IsInitialized()){
        FSlateApplication::Get().ClearKeyboardFocus(EFocusCause::Cleared);
    }
    UE_LOG(LogTemp,Display,TEXT("NightRelay startup profile selected; travelling"));
    auto* Game=F->Game.Get();
    FTimerHandle Retry;
    Game->GetWorld()->GetTimerManager().SetTimer(Retry,FTimerDelegate::CreateWeakLambda(Game,[Game]{
        if(Menu&&Menu->Game.Get()==Game&&Menu->Loading){
            Menu->Loading=false;
            Menu->Hint=TEXT("ワールドを開けませんでした。セーブデータを選んで再試行してください。");
            Menu->bHintError=true;
            Render(Menu.ToSharedRef());
            UE_LOG(LogTemp,Warning,TEXT("NightRelay startup travel did not leave the menu"));
        }
    }),15.f,false);
    // Two normal ticks allow Slate to present the loading screen before LoadMap.
    Game->GetWorld()->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(Game,[Game]{
        Game->GetWorld()->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(Game,[Game]{
            UGameplayStatics::OpenLevel(Game,FName(TEXT("/Engine/Maps/Entry")),true,TEXT("NRPlay=1"));
        }));
    }));
}
#include "NRStudioUI.inl"
}
