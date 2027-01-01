// Shared startup + in-game dressing room. Slate callbacks hold only weak
// ownership. Rendering runs in an isolated capture while the level is paused.
using FStudioRef=TSharedRef<FMenu>;
using FStudioWeak=TWeakPtr<FMenu>;
using FStudioAction=TFunction<void(const FStudioRef&)>;
using FWidgetRef=TSharedRef<SWidget>;
static const FLinearColor Ice(.88f,.966f,1.f);
static const FLinearColor Quiet(.45f,.65f,.756f);
static const FLinearColor Accent(.114f,.893f,.976f);
static const FLinearColor Ink(.011f,.031f,.057f,.94f);
static const FLinearColor Edge(.084f,.256f,.334f,.7f);
static const FLinearColor Orange(1.f,.594f,.132f);
static const FLinearColor Warning(1.f,.42f,.38f);
static FWidgetRef Words(const FString& T,int32 Size=16,FLinearColor Color=Ice,bool Bold=false){
    return SNew(STextBlock).Text(FText::FromString(T)).ColorAndOpacity(Color)
        .Font(NRSlateHUD::GetFont(Size,Bold)).OverflowPolicy(ETextOverflowPolicy::Ellipsis);
}
static FWidgetRef Rule(const FStudioRef& M,FLinearColor Color=Edge,float Height=1.f){
    return SNew(SBox).HeightOverride(Height)[SNew(SBorder).Padding(0).BorderImage(M->MakeBox(Color))];
}
static FWidgetRef Button(const FStudioRef& M,const FString& Caption,FStudioAction Go,int32 Tone=0,int32 Font=16,float H=44.f){
    const bool Active=Tone==1;
    const auto* Style=M->MakeButtonStyle(Active?FLinearColor(.015f,.32f,.58f,1.f):Tone==3?FLinearColor(.055f,.14f,.19f,.8f):Ink,
        FLinearColor(.03f,.235f,.34f,.96f),FLinearColor(.014f,.15f,.23f,.95f),Active?Accent:Tone==2?Warning:Edge,2.f,Active?1.5f:1.f);
    const FStudioWeak Weak=M;
    return SNew(SBox).HeightOverride(H)[SNew(SButton).ButtonStyle(Style).ContentPadding(FMargin(6,1))
        .HAlign(HAlign_Center).VAlign(VAlign_Center)
        .OnClicked_Lambda([Weak,Go=MoveTemp(Go)]{if(auto A=Weak.Pin())Go(A.ToSharedRef());return FReply::Handled();})
        [Words(Caption,Font,Tone==2?Warning:Tone==3?Accent:Ice,Active)]];
}
static const FSlateBrush* PortraitBrush(const FStudioRef& M,int32 Id){
    auto* Stage=M->Stage.Get();
    if(!Stage||!Stage->Choices())return FCoreStyle::Get().GetBrush("NoBrush");
    Id=FMath::Clamp(Id,0,110);
    auto B=MakeShared<FSlateBrush>();
    B->SetResourceObject(Stage->Choices());B->DrawAs=ESlateBrushDrawType::Image;B->ImageSize=FVector2D(144,180);
    const float X=Id%12*144.f,Y=Id/12*180.f;
    B->SetUVRegion(FBox2f(FVector2f((X+1)/1728.f,(Y+1)/1800.f),FVector2f((X+143)/1728.f,(Y+179)/1800.f)));
    M->Brushes.Add(B);return &B.Get();
}
static void Cancel(const FStudioRef& M){
    if(M->InGame){Remove();return;}
    M->Editing=false;M->Confirm=-1;M->Hint.Empty();M->PreviousPage=-1;
    Render(M);
}
static void Commit(const FStudioRef& M){
    if(M->Loading||!M->Editing||M->Slot<0||M->Slot>3)return;
    const auto N=M->Name.TrimStartAndEnd();
    if(N.IsEmpty()||N.Contains(TEXT("\r"))||N.Contains(TEXT("\t"))||N.Contains(TEXT("\n"))){
        M->Hint=TEXT("名前を入力してください。改行は使用できません。");Render(M);return;
    }
    const auto File=Meta(M->Slot);
    if(M->New&&(NRSession::UsedSlot(M->Slot)||IFileManager::Get().FileExists(*NRSession::ProfileFile(*File)))){
        M->Hint=TEXT("このスロットは使用中です。空きスロットを選んでください。");Render(M);return;
    }
    auto Row=Metadata(M->Slot);if(!Row)Row=MakeShared<FJsonObject>();
    Row->SetStringField(TEXT("name"),N);Row->SetBoolField(TEXT("deleted"),false);
    if(!M->Look.Save(M->Slot)||!NRSession::SaveObject(*File,Row.ToSharedRef())){
        M->New=!NRSession::UsedSlot(M->Slot);
        M->Hint=TEXT("保存に失敗しました。空き容量と書き込み権限をご確認ください。");Render(M);return;
    }
    if(M->InGame&&!M->New){
        if(M->Subject.IsValid())M->Look.Apply(M->Subject.Get());
        Remove();return;
    }
    if(M->InGame){UGameplayStatics::SetGamePaused(M->Game.Get(),false);M->InGame=false;}
    M->Editing=false;M->New=false;Play(M,M->Slot);
}
static void Randomize(const FStudioRef& M){
    const auto Turn=M->Look.Turn;
    M->Look=FNRLook{};M->Look.Turn=Turn;
    M->Look.Face.Model=FMath::RandRange(0,FNRFaceShape::Models-1);
    auto& D=M->Look.Face.Genome;
    for(int32 I=0;I<52;I++)D.X[I]=FMath::FRandRange(-.96f,.96f);
    for(int32 I=102;I<106;I++)D.X[I]=FMath::FRandRange(-12.f,12.f);
    for(int32 I=FNRGenome::Tint;I<FNRGenome::Voice;I++)D.X[I]=FMath::FRandRange(-.33f,.33f);
    D.X[FNRGenome::Voice]=FMath::RandRange(0,5);
    M->Tab=0;M->Hint.Empty();Render(M);
}
class SOrbit final:public SCompoundWidget {
public:
    SLATE_BEGIN_ARGS(SOrbit){} SLATE_ARGUMENT(FStudioWeak,Owner) SLATE_DEFAULT_SLOT(FArguments,Content) SLATE_END_ARGS()
    FStudioWeak Room;
    void Construct(const FArguments& A){Room=A._Owner;ChildSlot[A._Content.Widget];}
    virtual FReply OnMouseButtonDown(const FGeometry&,const FPointerEvent& E)override{
        if(E.GetEffectingButton()==EKeys::LeftMouseButton||E.GetEffectingButton()==EKeys::RightMouseButton)
            return FReply::Handled().CaptureMouse(SharedThis(this));
        return FReply::Unhandled();
    }
    virtual FReply OnMouseButtonUp(const FGeometry&,const FPointerEvent&)override{return FReply::Handled().ReleaseMouseCapture();}
    virtual FReply OnMouseMove(const FGeometry&,const FPointerEvent& E)override{
        if(!HasMouseCapture())return FReply::Unhandled();
        if(auto P=Room.Pin()){
            auto& L=P->Look;const auto Delta=E.GetCursorDelta();
            if(E.IsMouseButtonDown(EKeys::RightMouseButton))
                L.Pan=FMath::Clamp(float(L.Pan+Delta.Y*(L.Focus?.064:.24)/L.Zoom),-140.f,140.f);
            else{
                L.Turn=FMath::RoundToInt(FRotator::NormalizeAxis(float(L.Turn+Delta.X*.67)));
                L.Pitch=FMath::Clamp(float(L.Pitch+Delta.Y*.23),-60.f,60.f);
            }
            P->Refresh();
        }
        return FReply::Handled();
    }
    virtual FReply OnMouseWheel(const FGeometry&,const FPointerEvent& E)override{
        if(auto P=Room.Pin()){
            auto& L=P->Look;L.Zoom=FMath::Clamp(L.Zoom*FMath::Pow(1.14f,E.GetWheelDelta()),.4f,4.1f);P->Refresh();
        }
        return FReply::Handled();
    }
    virtual FReply OnMouseButtonDoubleClick(const FGeometry&,const FPointerEvent&)override{
        if(auto P=Room.Pin()){P->Look.ResetView();P->Refresh();}return FReply::Handled();
    }
};
class SStudioKeys final:public SCompoundWidget {
public:
    SLATE_BEGIN_ARGS(SStudioKeys){} SLATE_ARGUMENT(FStudioWeak,Owner) SLATE_DEFAULT_SLOT(FArguments,Content) SLATE_END_ARGS()
    FStudioWeak Room;
    void Construct(const FArguments& A){Room=A._Owner;ChildSlot[A._Content.Widget];}
    virtual bool SupportsKeyboardFocus()const override{return true;}
    virtual FReply OnKeyDown(const FGeometry&,const FKeyEvent& E)override{
        if(auto M=Room.Pin())if(M->Editing&&!M->Loading&&!E.IsRepeat()){
            if(E.GetKey()==EKeys::Escape)Cancel(M.ToSharedRef());
            else if(E.GetKey()==EKeys::R)Randomize(M.ToSharedRef());
            else if(E.GetKey()==EKeys::Enter)Commit(M.ToSharedRef());
            else if(E.GetKey()==EKeys::T){M->Look.Mode=M->Look.Mode?0:1;Render(M.ToSharedRef());}
            else return FReply::Unhandled();
            return FReply::Handled();
        }
        return FReply::Unhandled();
    }
};
static void OpenEditor(const FStudioRef& M,int32 Slot,bool NewPlayer){
    M->New=NewPlayer;M->Slot=Slot;M->Editing=true;M->Hint.Empty();M->Confirm=-1;
    M->Tab=0;M->Group=0;M->PreviousPage=-1;M->Look=FNRLook{};
    if(!NewPlayer)M->Look.Open(Slot);
    M->Name=NewPlayer?FString():Title(Slot);
    M->Look.ResetView();Render(M);
}
static void SelectTab(const FStudioRef& M,int32 Tab){
    M->Tab=Tab;
    auto& Look=M->Look;
    if(Tab==0||Tab==3||Tab==7)Look.Mode=0;
    else if(Look.Mode==2&&Tab!=2&&Tab!=5)Look.Mode=1;
    Look.Frame(Tab==4?2:Tab==2||Tab==3||Tab==5||Tab==7?1:0);
    Look.Mood=0;M->Group=0;M->Hint.Empty();Render(M);
}
static void Section(const FStudioRef& M,const TSharedRef<SVerticalBox>& Stack,const FString& Label,int32 Start=-1,int32 End=-1){
    auto Top=SNew(SHorizontalBox);
    Top->AddSlot().FillWidth(1.f).VAlign(VAlign_Center)[Words(Label,17,Accent,true)];
    if(Start>=0)Top->AddSlot().AutoWidth()[Button(M,TEXT("初期化"),[Start,End](const FStudioRef& A){
        for(int32 I=Start;I<End;I++){
            if(I>=FNRGenome::Count)A->Look.Face.Value[I-FNRGenome::Count]=0;
            else A->Look.Face.Genome.X[I]=0.f;
        }
        A->Refresh();
    },0,12,26.f)];
    Stack->AddSlot().AutoHeight().Padding(1,17,1,6)[Top];
    Stack->AddSlot().AutoHeight().Padding(0,0,0,6)[Rule(M,Edge)];
}
static void Sliders(const FStudioRef& M,const TSharedRef<SVerticalBox>& Stack,const FString& Caption,int32 First,int32 End){
    Section(M,Stack,Caption,First,End);
    const FStudioWeak Weak=M;
    for(int32 I=First;I<End;I++){
        const bool Legacy=I>=FNRGenome::Count;
        const float Lo=Legacy?-10.f:FNRGenome::Min(I),Hi=Legacy?10.f:FNRGenome::Max(I);
        FString Name=FNRGenome::Label(I);
        if(Legacy){
            FNRLook Copy;Copy.Category=1+(I-FNRGenome::Count)/6;
            Name=Copy.Title((I-FNRGenome::Count)%6+1);
        }
        auto Read=[Weak,I,Legacy]()->float{
            if(auto P=Weak.Pin())return Legacy?float(P->Look.Face.Value[I-FNRGenome::Count]):P->Look.Face.Genome.Get(I);
            return 0.f;
        };
        auto Change=[Weak,Legacy,I](float V){
            if(auto P=Weak.Pin()){
                if(Legacy)P->Look.Face.Value[I-FNRGenome::Count]=FMath::Clamp(FMath::RoundToInt(V),-10,10);
                else P->Look.Face.Genome.Put(I,FMath::RoundToFloat(V*(I>=73&&I<FNRGenome::Tint?10.f:100.f))/(I>=73&&I<FNRGenome::Tint?10.f:100.f));
                P->Refresh();
            }
        };
        Stack->AddSlot().AutoHeight().Padding(0,1)[SNew(SBox).HeightOverride(38)
            [SNew(SBorder).BorderImage(M->MakeBox(FLinearColor(.015f,.051f,.075f,.81f))).Padding(FMargin(9,1))
                .OnMouseDoubleClick_Lambda([Change](const FGeometry&,const FPointerEvent&){Change(0);return FReply::Handled();})
                [SNew(SHorizontalBox)
                    +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(144)[Words(Name,14)]]
                    +SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(0,0,9,0)
                    [SNew(SSlider).MinValue(Lo).MaxValue(Hi).StepSize(Legacy?1.f:.01f)
                        .Value_Lambda(Read).OnValueChanged_Lambda(Change).SliderBarColor(Quiet).SliderHandleColor(Accent)]
                    +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
                    [SNew(SBox).WidthOverride(57)[SNew(STextBlock).Font(NRSlateHUD::GetFont(13,false))
                        .ColorAndOpacity(Ice).Justification(ETextJustify::Right)
                        .Text_Lambda([Read,I,Legacy]{
                            const auto V=Read();
                            if(Legacy)return FText::AsNumber(FMath::RoundToInt(V));
                            if(I>=102&&I<=105)return FText::FromString(FString::Printf(TEXT("%.1f%%"),100.f+V));
                            if(I>=73&&I<FNRGenome::Tint)return FText::FromString(FString::Printf(TEXT("%+.1f°"),V));
                            return FText::FromString(FString::Printf(TEXT("%+.2f"),V));
                        })]]
                    +SHorizontalBox::Slot().AutoWidth().Padding(8,0,0,0).VAlign(VAlign_Center)
                    [SNew(SBox).WidthOverride(28)[Button(M,TEXT("0"),[Change](const FStudioRef&){Change(0);},0,12,25)]]
                ]]];
    }
}
using FChoose=TFunction<void(const FStudioRef&,int32)>;
static FWidgetRef Switches(const FStudioRef& M,const TArray<FString>& Labels,int32 Which,FChoose Pick,int32 Font=14,float Height=36.f){
    auto Row=SNew(SHorizontalBox);
    for(int32 I=0;I<Labels.Num();I++)Row->AddSlot().FillWidth(1.f).Padding(1,1)[
        Button(M,Labels[I],[I,Pick](const FStudioRef& A){Pick(A,I);},I==Which?1:0,Font,Height)];
    return Row;
}
static void Swatches(const FStudioRef& M,const TSharedRef<SVerticalBox>& Stack,int32 Group){
    static const FColor Dyes[][5]={
        {{249,193,155},{241,211,180},{193,124,79},{110,68,50},{242,227,211}},
        {{51,40,36},{142,76,45},{238,191,99},{201,213,225},{145,44,57}},
        {{95,72,50},{54,128,148},{75,127,94},{119,109,134},{46,46,48}},
        {{232,233,234},{68,84,104},{188,60,84},{224,166,122},{73,199,209}}
    };
    static const TCHAR* Labels[]={TEXT("肌"),TEXT("髪"),TEXT("目"),TEXT("服")};
    const int32 Start=FNRGenome::Tint+3*Group;
    auto R=SNew(SHorizontalBox);
    for(int32 I=0;I<(Group==0?4:5);I++){
        const auto Color=FLinearColor::FromSRGBColor(Dyes[Group][I]);
        const int32 Selected=Group==0?M->Look.Skin:Group==1?M->Look.Hair:Group==3?M->Look.Cloth:M->BodyTab;
        const FStudioWeak Weak=M;
        R->AddSlot().FillWidth(1.f).Padding(3,2)[SNew(SBox).HeightOverride(35)[SNew(SButton)
            .ButtonStyle(M->MakeButtonStyle(Color,Color*1.1f,Color,I==Selected?Orange:Edge,1.f,I==Selected?3.f:1.f))
            .OnClicked_Lambda([Weak,Group,I,Start]{
                if(auto A=Weak.Pin()){
                    if(Group==0)A->Look.Skin=I;
                    if(Group==1)A->Look.Hair=I;
                    if(Group==3)A->Look.Cloth=I;
                    if(Group==2){
                        A->BodyTab=I;
                        const FLinearColor C=FLinearColor::FromSRGBColor(Dyes[2][I]);
                        for(int32 K=0;K<3;K++)A->Look.Face.Genome.Put(Start+K,I?FMath::Sqrt(K==0?C.R:K==1?C.G:C.B)*2.f-.96f:0.f);
                    }
                    Render(A.ToSharedRef());
                }
                return FReply::Handled();
            })]];
    }
    Sliders(M,Stack,Labels[Group],Start,Start+3);
    Stack->AddSlot().AutoHeight().Padding(0,4)[R];
}
static FWidgetRef Inspector(const FStudioRef& M){
    const auto& L=M->Look;
    const int32 Tab=M->Tab,Page=Tab*100+M->Group;
    const float Scroll=Page==M->PreviousPage&&M->Scroll?M->Scroll->GetScrollOffset():0.f;
    M->PreviousPage=Page;
    auto Stack=SNew(SVerticalBox);
    auto Options=[&](const TArray<FString>& Choices,int32 Selected,FChoose Callback){
        Stack->AddSlot().AutoHeight().Padding(0,2)[Switches(M,Choices,Selected,MoveTemp(Callback))];
    };
    if(Tab==0){
        Section(M,Stack,FString::Printf(TEXT("プリセット     %03d  /  %d"),L.Face.Model+1,FNRFaceShape::Models));
        auto Grid=SNew(SUniformGridPanel).SlotPadding(FMargin(3.f));
        for(int32 Id=0;Id<FNRFaceShape::Models;Id++){
            const FStudioWeak Weak=M;
            const bool Chosen=L.Face.Model==Id;
            const FLinearColor BG=Chosen?FLinearColor(.034f,.191f,.257f):FLinearColor(.012f,.056f,.084f);
            Grid->AddSlot(Id%3,Id/3)[SNew(SBox).WidthOverride(135).HeightOverride(159)
                [SNew(SButton).ButtonStyle(M->MakeButtonStyle(BG,FLinearColor(.06f,.22f,.28f),Ink,Chosen?Orange:Edge,2,Chosen?2.f:1.f))
                    .ContentPadding(1.f).OnClicked_Lambda([Weak,Id]{
                        if(auto P=Weak.Pin()){P->Look.Face.Model=Id;P->Look.Mode=0;Render(P.ToSharedRef());}
                        return FReply::Handled();
                    })
                    [SNew(SOverlay)
                        +SOverlay::Slot()[SNew(SImage).Image(PortraitBrush(M,Id))]
                        +SOverlay::Slot().VAlign(VAlign_Bottom)
                        [SNew(SBorder).HAlign(HAlign_Center).Padding(3).BorderImage(M->MakeBox(Ink))
                            [Words(FString::Printf(TEXT("TYPE   %03d"),Id+1),13,Chosen?Orange:Ice,true)]]
                    ]]];
        }
        Stack->AddSlot().AutoHeight()[Grid];
    }else if(Tab==1){
        Sliders(M,Stack,TEXT("体格"),102,106);
        Swatches(M,Stack,0);
        Sliders(M,Stack,TEXT("骨の長さと幅     /     61 骨"),8,16);
        Sliders(M,Stack,TEXT("骨格の主成分"),0,8);
        Sliders(M,Stack,TEXT("全身の形状"),16,24);
    }else if(Tab==2){
        Options({TEXT("輪郭"),TEXT("全身モデル"),TEXT("頭部モデル")},M->Group,[](const FStudioRef& A,int32 I){
            A->Group=I;A->Look.Mode=I;A->Look.Frame(1);Render(A);
        });
        if(M->Group==0){
            Sliders(M,Stack,TEXT("輪郭と目鼻"),FNRGenome::Count,FNRGenome::Count+6);
            Sliders(M,Stack,TEXT("口元と細部"),FNRGenome::Count+6,FNRGenome::Count+12);
        }else if(M->Group==1)Sliders(M,Stack,TEXT("GNM Body    /    Head"),24,34);
        else{
            Sliders(M,Stack,TEXT("頭部・皮膚"),42,47);
            Sliders(M,Stack,TEXT("歯"),47,50);
            Sliders(M,Stack,TEXT("眼球"),50,52);
        }
        Swatches(M,Stack,2);
        Sliders(M,Stack,TEXT("視線"),98,102);
    }else if(Tab==3){
        Swatches(M,Stack,1);Swatches(M,Stack,3);
        Section(M,Stack,TEXT("上下の配色"));
        Options({TEXT("01"),TEXT("02"),TEXT("03"),TEXT("04")},L.Outfit,[](const FStudioRef& A,int32 I){A->Look.Outfit=I;A->Look.Frame(0);Render(A);});
        Section(M,Stack,TEXT("ヘアスタイルと衣装"));
        Stack->AddSlot().AutoHeight().Padding(0,4)[Button(M,TEXT("モデル一覧から選ぶ"),[](const FStudioRef& A){SelectTab(A,0);},3)];
    }else if(Tab==4){
        Sliders(M,Stack,TEXT("左右の手の形"),34,42);
        Sliders(M,Stack,TEXT("握り具合"),86,88);
        Options({TEXT("左手"),TEXT("右手")},M->Group,[](const FStudioRef& A,int32 I){
            A->Group=I;A->Look.Frame(I?3:2);A->Look.Turn=I?35:-35;Render(A);
        });
        const int32 B=FNRGenome::Joint+(M->Group?11:35)*3;
        Sliders(M,Stack,TEXT("手首と指の関節"),B,B+63);
    }else if(Tab==5){
        Section(M,Stack,TEXT("表情の確認    /    ゲーム中は自動"));
        for(int32 R=0;R<2;R++){
            TArray<FString> Choices;
            for(int32 I=0;I<4;I++){auto Copy=L;Copy.Mood=R*4+I;Choices.Add(Copy.Label(10));}
            Options(Choices,L.Mood-R*4,[R](const FStudioRef& A,int32 I){
                A->Look.Mood=R*4+I;A->Look.Mode=0;A->Look.Frame(1);Render(A);
            });
        }
        Sliders(M,Stack,TEXT("左目まわり"),52,57);Sliders(M,Stack,TEXT("右目まわり"),57,62);
        Sliders(M,Stack,TEXT("口元とあご"),62,67);Sliders(M,Stack,TEXT("舌"),67,72);Sliders(M,Stack,TEXT("瞳孔"),72,73);
    }else if(Tab==6){
        Section(M,Stack,TEXT("立ち姿    /    待機中に反映"));
        Options({TEXT("A 姿勢"),TEXT("T 姿勢"),TEXT("手を振る"),TEXT("歩幅")},-1,[](const FStudioRef& A,int32 I){
            A->Look.Face.Genome.Stance(I);A->Look.Frame(0);A->Refresh();
        });
        Options({TEXT("全身"),TEXT("首・目"),TEXT("関節ごと")},M->Group,[](const FStudioRef& A,int32 I){
            A->Group=I;A->Look.Frame(I==1?1:0);if(I!=1&&A->Look.Mode==2)A->Look.Mode=1;Render(A);
        });
        if(M->Group==0){
            Sliders(M,Stack,TEXT("体幹・頭部"),73,78);Sliders(M,Stack,TEXT("腕・前腕のひねり"),78,86);
            Sliders(M,Stack,TEXT("手・足"),86,92);
        }else if(M->Group==1){
            Sliders(M,Stack,TEXT("首"),92,95);Sliders(M,Stack,TEXT("頭の回転"),95,98);Sliders(M,Stack,TEXT("左右の目"),98,102);
        }else{
            for(int32 B=0;B<64;B+=8){
                const int32 Start=FNRGenome::Joint+3*B;
                Sliders(M,Stack,FString::Printf(TEXT("関節   %02d – %02d    /    64"),B+1,B+8),Start,Start+24);
            }
        }
    }else{
        Section(M,Stack,TEXT("声の高さと響き"));
        for(int32 I=0;I<6;I++)Stack->AddSlot().AutoHeight().Padding(0,3)
            [Button(M,FString::Printf(TEXT("VOICE   %02d       試聴"),I+1),[I](const FStudioRef& A){
                A->Look.Face.Genome.X[FNRGenome::Voice]=I;A->Look.Mood=7;
                if(auto* Stage=A->Stage.Get())Stage->Speak(I);Render(A);
            },I==FMath::RoundToInt(L.Face.Genome.X[FNRGenome::Voice])?1:0,16,56)];
    }
    M->Scroll=SNew(SScrollBox).ScrollBarThickness(FVector2D(5,5))
        +SScrollBox::Slot().Padding(FMargin(4,0,10,28))[Stack];
    M->Scroll->SetScrollOffset(Scroll);
    return M->Scroll.ToSharedRef();
}
static void Workshop(const FStudioRef& M){
    const FStudioWeak Weak=M;
    auto Left=SNew(SVerticalBox);
    Left->AddSlot().AutoHeight().Padding(0,4,0,7)[Words(TEXT("プレイヤー名"),15,Quiet)];
    M->InputStyle=MakeShared<FEditableTextBoxStyle>(FCoreStyle::Get().GetWidgetStyle<FEditableTextBoxStyle>("NormalEditableTextBox"));
    M->InputStyle->SetFont(NRSlateHUD::GetFont(18,true)).SetForegroundColor(Ice)
        .SetBackgroundImageNormal(*M->MakeBox(Ink,1,Edge,1)).SetBackgroundImageHovered(*M->MakeBox(Ink,1,Accent,1))
        .SetBackgroundImageFocused(*M->MakeBox(Ink,1,Accent,1)).SetPadding(FMargin(12,8));
    Left->AddSlot().AutoHeight().Padding(0,0,0,22)
        [SNew(SEditableTextBox).Style(M->InputStyle.Get()).Text(FText::FromString(M->Name))
            .HintText(FText::FromString(TEXT("名前を入力")))
            .OnTextChanged_Lambda([Weak](const FText& Value){if(auto P=Weak.Pin())P->Name=Value.ToString().Left(32);})];
    static const TCHAR* Names[]={TEXT("プリセット"),TEXT("体・骨格"),TEXT("顔"),TEXT("髪・衣装"),TEXT("手"),TEXT("表情"),TEXT("ポーズ"),TEXT("ボイス")};
    for(int32 I=0;I<8;I++)Left->AddSlot().AutoHeight().Padding(0,3)[
        Button(M,Names[I],[I](const FStudioRef& P){SelectTab(P,I);},M->Tab==I?1:0,18,47)];
    Left->AddSlot().FillHeight(1.f)[SNew(SSpacer)];
    Left->AddSlot().AutoHeight().Padding(0,8)[Words(TEXT("左ドラッグ   回転     右ドラッグ   上下"),13,Quiet)];
    Left->AddSlot().AutoHeight().Padding(0,0,0,12)[Words(TEXT("ホイール   拡大・縮小"),13,Quiet)];
    Left->AddSlot().AutoHeight().Padding(0,3)[Button(M,(M->InGame&&!M->New)?TEXT("外見を保存"):M->New?TEXT("ゲームを始める"):TEXT("保存して続ける"),Commit,1,19,57)];
    auto Mid=SNew(SVerticalBox);
    FWidgetRef Image=Words(TEXT("モデルを準備中"),17,Quiet);
    if(auto* Room=M->Stage.Get()){
        auto Brush=MakeShared<FSlateBrush>();Brush->SetResourceObject(Room->Image());
        Brush->DrawAs=ESlateBrushDrawType::Image;Brush->ImageSize=FVector2D(944,1180);M->Brushes.Add(Brush);
        Image=SNew(SOrbit).Owner(Weak)[SNew(SScaleBox).Stretch(EStretch::ScaleToFit)
            [SNew(SImage).Image(&Brush.Get()).Visibility(EVisibility::HitTestInvisible)]];
    }
    Mid->AddSlot().AutoHeight()[Switches(M,{TEXT("着衣"),TEXT("GNM Body"),TEXT("GNM Head")},M->Look.Mode,
        [](const FStudioRef& A,int32 I){
            A->Look.Mode=I;if(I==2)A->Look.Frame(1);else if(!I&&A->Tab==0)A->Look.Frame(0);
            A->Look.Mood=0;Render(A);
        })];
    Mid->AddSlot().FillHeight(1.f).Padding(0,5)[Image];
    if(M->Look.Mode){
        Mid->AddSlot().AutoHeight()[Switches(M,{TEXT("スムーズ"),TEXT("エッジフロー"),TEXT("ワイヤー")},M->Look.Drawing,
            [](const FStudioRef& A,int32 I){A->Look.Drawing=I;Render(A);},13,31)];
        Mid->AddSlot().AutoHeight()[Switches(M,{TEXT("通常"),TEXT("透過"),TEXT("断面")},M->Look.Shell,
            [](const FStudioRef& A,int32 I){A->Look.Shell=I;Render(A);},13,31)];
    }
    Mid->AddSlot().AutoHeight()[Switches(M,{TEXT("全身"),TEXT("顔"),TEXT("左手"),TEXT("右手"),TEXT("視点リセット")},M->Look.Focus,
        [](const FStudioRef& A,int32 I){
            if(I==4)A->Look.ResetView();
            else{A->Look.Frame(I);if(I!=1&&A->Look.Mode==2)A->Look.Mode=1;}
            Render(A);
        },13,34)];
    auto Right=SNew(SVerticalBox);
    Right->AddSlot().AutoHeight().Padding(3,4,0,9)[Words(Names[M->Tab],23,Ice,true)];
    Right->AddSlot().AutoHeight()[Rule(M,Accent,2)];
    Right->AddSlot().FillHeight(1.f)[Inspector(M)];
    if(M->Tab>0&&M->Tab<7)Right->AddSlot().AutoHeight().Padding(4,6)[Words(TEXT("項目をダブルクリックで初期化"),13,Quiet)];
    M->Body->AddSlot().FillHeight(1.f)[SNew(SHorizontalBox)
        +SHorizontalBox::Slot().FillWidth(27.f).Padding(0,0,34,0)[Left]
        +SHorizontalBox::Slot().FillWidth(54.f).Padding(0,0,34,0)[Mid]
        +SHorizontalBox::Slot().FillWidth(44.f)[Right]];
    M->Body->AddSlot().AutoHeight().Padding(0,16,0,0)[Rule(M)];
    M->Body->AddSlot().AutoHeight().Padding(0,11,0,0)
        [SNew(SHorizontalBox)
            +SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(149)[Button(M,TEXT("Esc   戻る"),Cancel,0,14,37)]]
            +SHorizontalBox::Slot().FillWidth(1.f).Padding(16,0).VAlign(VAlign_Center)[Words(M->Hint.IsEmpty()?TEXT("T   表示切替      /      Enter   確定"):M->Hint,15,M->Hint.IsEmpty()?Quiet:Warning)]
            +SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(173)[Button(M,TEXT("R   ランダム"),Randomize,3,14,37)]]
            +SHorizontalBox::Slot().AutoWidth().Padding(9,0,0,0)[SNew(SBox).WidthOverride(173)[Button(M,TEXT("すべて初期化"),[](const FStudioRef& P){
                P->Look=FNRLook{};P->Tab=0;P->Group=P->BodyTab=0;Render(P);
            },0,14,37)]]];
}
static void Library(const FStudioRef& M){
    auto List=SNew(SVerticalBox);
    int32 Empty=-1;
    List->AddSlot().AutoHeight().Padding(12,0,12,13)[SNew(SHorizontalBox)
        +SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(170)[Words(TEXT("スロット"),16,Quiet)]]
        +SHorizontalBox::Slot().FillWidth(1.f)[Words(TEXT("プレイヤー"),16,Quiet)] 
        +SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(262)[Words(TEXT("最終保存   /   現地時刻"),16,Quiet)]]
        +SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(294)[Words(TEXT("アクション"),16,Quiet)]]];
    List->AddSlot().AutoHeight()[Rule(M,Accent,2)];
    for(int32 I=0;I<4;I++){
        if(!NRSession::UsedSlot(I)){
            if(Empty<0&&!IFileManager::Get().FileExists(*NRSession::ProfileFile(*Meta(I))))Empty=I;
            continue;
        }
        const auto Face=NRSession::ReadFace(NRSession::ReadObject(*NRSession::AppearanceFile(I),32768));
        const auto Location=NRSession::ProfileFile(*NRSession::SlotFile(TEXT("NightRelay-state-v1.json"),I));
        const auto Saved=IFileManager::Get().GetTimeStamp(*Location);
        const auto Date=Saved==FDateTime::MinValue()?FString(TEXT("未保存")):(Saved+(FDateTime::Now()-FDateTime::UtcNow())).ToString(TEXT("%Y / %m / %d    %H:%M"));
        auto Row=SNew(SHorizontalBox);
        Row->AddSlot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(63)[Words(FString::Printf(TEXT("%02d"),I+1),24,Accent)]];
        Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0,0,34,0)[SNew(SBox).WidthOverride(73).HeightOverride(91)[SNew(SImage).Image(PortraitBrush(M,Face.Model))]];
        Row->AddSlot().FillWidth(1.f).VAlign(VAlign_Center)[SNew(SVerticalBox)
            +SVerticalBox::Slot().AutoHeight()[Words(Title(I),22,Ice,true)]
            +SVerticalBox::Slot().AutoHeight().Padding(0,5,0,0)[Words(AppearanceSummary(I),14,Quiet)]];
        if(M->Confirm!=I){
            Row->AddSlot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(262)[Words(Date,16,Ice)]];
            Row->AddSlot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(124)[Button(M,TEXT("続きから"),[I](const FStudioRef& A){Play(A,I);},I==NRSession::ActiveSlot()?1:3,15)]];
            Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(6,0)[SNew(SBox).WidthOverride(90)[Button(M,TEXT("外見"),[I](const FStudioRef& A){OpenEditor(A,I,false);},0,15)]];
            Row->AddSlot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(68)[Button(M,TEXT("削除"),[I](const FStudioRef& A){A->Confirm=I;Render(A);},0,14)]];
        }else{
            Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(12,0)[Words(TEXT("この記録を一覧から外しますか？"),16,Warning)];
            Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(3,0)[SNew(SBox).WidthOverride(114)[Button(M,TEXT("やめる"),Cancel,3)]];
            Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(3,0)[SNew(SBox).WidthOverride(123)[Button(M,TEXT("削除する"),[I](const FStudioRef& A){
                A->Hint=ArchivePlayer(I)?TEXT("一覧から外しました。"):TEXT("処理できませんでした。");A->Confirm=-1;Render(A);
            },2)]];
        }
        List->AddSlot().AutoHeight().Padding(0,3)[SNew(SBorder).Padding(12,4).BorderImage(M->MakeBox(
            I==NRSession::ActiveSlot()?FLinearColor(.017f,.097f,.14f):Ink,1,I==NRSession::ActiveSlot()?Accent:Edge,1.f))[Row]];
    }
    if(!NRSession::UsedSlot(0)&&!NRSession::UsedSlot(1)&&!NRSession::UsedSlot(2)&&!NRSession::UsedSlot(3)){
        List->AddSlot().AutoHeight().Padding(12,18)[Words(TEXT("まだプレイヤーが作成されていません。下のボタンから作成してください。"),17,Quiet)];
    }
    if(Empty>=0)List->AddSlot().AutoHeight().Padding(0,9)[Button(M,TEXT("＋   新しいプレイヤーを作成"),[Empty](const FStudioRef& A){OpenEditor(A,Empty,true);},3,18,60)];
    else List->AddSlot().AutoHeight().Padding(10)[Words(TEXT("空きスロットがありません"),16,Quiet)];
    if(!M->Hint.IsEmpty())List->AddSlot().AutoHeight().Padding(3,12)[Words(M->Hint,16,Orange)];
    M->Body->AddSlot().FillHeight(1.f).Padding(112,12).VAlign(VAlign_Center)[List];
    M->Body->AddSlot().AutoHeight().Padding(112,0,112,18)[Words(TEXT("続きからは前回のセーブ地点で再開します。外見はゲーム中のメニューからも変更できます。"),15,Quiet)];
}
static void Render(const FStudioRef& M){
    M->Body->ClearChildren();
    // Slate can still route the current pointer-up through the previous widget tree.
    M->RetiredBrushes=MoveTemp(M->Brushes);M->RetiredButtons=MoveTemp(M->ButtonStyles);
    M->RetiredInput=MoveTemp(M->InputStyle);
    if(!M->Loading&&!M->Stage.IsValid()&&M->Game.IsValid()){
        M->Stage=M->Game->GetWorld()->SpawnActor<ANRLookStage>();
    }
    if(auto* Stage=M->Stage.Get())Stage->Present(M->Look);
    M->Body->AddSlot().AutoHeight()[SNew(SHorizontalBox)
        +SHorizontalBox::Slot().FillWidth(1.f)[Words(M->Loading?TEXT("NOW LOADING"):M->Editing?TEXT("CHARACTER CREATION"):TEXT("WORLD SELECT"),43)]
        +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Words(TEXT("N I G H T     R E L A Y"),16,Accent,true)]];
    M->Body->AddSlot().AutoHeight().Padding(0,12,0,23)[SNew(SHorizontalBox)
        +SHorizontalBox::Slot().FillWidth(.164f)[Rule(M,Accent,2)]
        +SHorizontalBox::Slot().FillWidth(.836f)[Rule(M,Edge,1)]];
    if(M->Loading){
        M->Body->AddSlot().FillHeight(1.f).HAlign(HAlign_Center).VAlign(VAlign_Center)[SNew(SVerticalBox)
            +SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[SNew(SThrobber)]
            +SVerticalBox::Slot().AutoHeight().Padding(0,18)[Words(TEXT("地形と街並みを準備しています"),21,Ice)]];
    }else if(M->Editing)Workshop(M);
    else Library(M);
}
static void Show(ANRGameMode* Game,int32 Slot,bool InGame,bool NewPlayer){
    auto* PC=Game->GetWorld()->GetFirstPlayerController();
    auto* V=Game->GetWorld()->GetGameViewport();
    if(!PC||!V||Menu)return;
    Menu=MakeShared<FMenu>();Menu->Game=Game;Menu->Viewport=V;Menu->InGame=InGame;
    Menu->Subject=Cast<ANRCharacter>(PC->GetPawn());
    const FStudioWeak Weak=Menu;
    Menu->Overlay=SNew(SStudioKeys).Owner(Weak)[SNew(SBorder)
        .BorderImage(Menu->MakeBackdropBox(FLinearColor(.006f,.024f,.044f))).Padding(0)
        [SNew(SScaleBox).Stretch(EStretch::ScaleToFit)
            [SNew(SBox).WidthOverride(1600.f).HeightOverride(900.f)
                [SNew(SBorder).BorderImage(Menu->MakeBackdropBox(FLinearColor(.008f,.038f,.061f))).Padding(FMargin(61.f,33.f))
                    [SAssignNew(Menu->Body,SVerticalBox)]]]]];
    if(InGame){UGameplayStatics::SetGamePaused(Game,true);OpenEditor(Menu.ToSharedRef(),Slot,NewPlayer);}
    else Render(Menu.ToSharedRef());
    V->AddViewportWidgetContent(Menu->Overlay.ToSharedRef(),1000);
    PC->bShowMouseCursor=true;
    FInputModeUIOnly Input;Input.SetWidgetToFocus(Menu->Overlay);
    Input.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);PC->SetInputMode(Input);
}
void Tick(ANRGameMode* Game){Show(Game,-1,false,false);}
bool EditLook(ANRGameMode* Game,int32 Slot,bool NewPlayer){
    if(!Game||Menu||Slot<0||Slot>=4)return false;
    Show(Game,Slot,true,NewPlayer);return Menu.IsValid();
}
