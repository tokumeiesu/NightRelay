#pragma once
#include "CoreMinimal.h"
#include "NRMapRoadIndex.h"
#include "NRLookStage.h"

// Keyboard, pad and pointer all select the same rows. Use virtual HUD units
// so hit testing is identical at 16:9, ultrawide and on smaller screens.
namespace NRSession {
enum class Page:uint8 { Root,Archive,Character,ConfirmNew,ConfirmSave,ConfirmLoad,Settings,Controls,Data,Online,Story,Home,Relocate,Retune,SignIn,Quit };
struct FMenu {
    Page Screen=Page::Root;
    bool Open=false,OwnPause=false,Cursor=false,Loaded=false,Invert=false,ShowRadar=true,ShowHeading=true,TimeFrozen=false;
    int32 Row=0,RootRow=0,Speed=10,Detail=1,DataPage=0,Volume=8,Quality=1,Weather=0;
    float DisplayHour=14.f;
    int32 AutoSaveChoice=3;
    int32 Furnishing=0,Archive=-1,MoveRow=0,StoryIndex=-1;
    FNRLook Look;
    TWeakObjectPtr<ANRLookStage> Studio;
    void ReleaseStudio(){if(Studio.IsValid())Studio->Destroy();Studio.Reset();}
    bool CanReply=false;
    FString ReplyA,ReplyB;
    FVector2D Pointer=FVector2D(-200.,-200.);
    double Since=0.,HintTime=0.;
    FString Hint;
    TArray<FString> Credits;
    TArray<FNRMapStroke> Lines;
    FVector2D Location=FVector2D::ZeroVector;
    FString District;
    int32 Count()const{
        switch(Screen){
            case Page::Root:return 10;
            case Page::Archive:return 6;
            case Page::Character:return 13;
            case Page::Settings:return 13;
            case Page::Controls:return 7;
            case Page::Story:return 6;
            case Page::Home:return 6;
            case Page::Data:return 3;
            case Page::Online:return 3;
            default:return 2;
        }
    }
    void Choose(Page Which,int32 Active=0){
        if(Screen==Page::Character&&Which!=Page::Character)ReleaseStudio();
        if(Screen==Page::Root)RootRow=Row;
        Screen=Which;Row=Which==Page::Root?RootRow:Active;
        Row=FMath::Clamp(Row,0,Count()-1);Hint.Reset();Since=FPlatformTime::Seconds();
    }
    void Step(int32 Direction){Row=(Row+Direction+Count())%Count();Hint.Reset();}
    void Note(FString Text){Hint=MoveTemp(Text);HintTime=FPlatformTime::Seconds()+3.5;}
    void Read();
    void Write();
    void Apply()const;
};
struct FLayout {
    double X,Y,Left,Right,Width,Height,Top,Pitch,RowH;
    FLayout(double W,double H,int32 Count){
        Width=FMath::Min(W-130.,1260.);Height=FMath::Min(H-98.,755.);
        X=(W-Width)*.5;Y=(H-Height)*.5;
        Left=Width*.353;Right=Width-Left-58.;
        Top=Y+96.;Pitch=FMath::Min(58.,(Height-155.)/FMath::Max(1,Count));RowH=Pitch-5.;
    }
    int32 Hit(FVector2D P,int32 Count)const{
        if(P.X<X||P.X>X+Left||P.Y<Top)return -1;
        const int32 K=FMath::FloorToInt((P.Y-Top)/Pitch);
        return K<Count&&P.Y-Top-K*Pitch<=RowH?K:-1;
    }
};
}

