#include "Kismet/GameplayStatics.h"
namespace NRSession {
void FMenu::Apply()const{
    NRWeather::SetMode(Weather);
    if(auto* CVar=IConsoleManager::Get().FindConsoleVariable(TEXT("r.SSR.Quality")))CVar->Set(Quality==0?1:Quality==1?3:4,ECVF_SetByCode);
    NRAudio::SetMasterVolume(FMath::Clamp(Volume*0.1f,0.f,1.f));
    if(auto* CVar=IConsoleManager::Get().FindConsoleVariable(TEXT("r.Shadow.Virtual.SMRT.RayCountLocal")))
        CVar->Set(Quality==0?1:(Quality==1?4:8),ECVF_SetByCode);
    if(auto* CVar=IConsoleManager::Get().FindConsoleVariable(TEXT("r.Shadow.Virtual.SMRT.RayCountDirectional")))
        CVar->Set(Quality==0?1:(Quality==1?4:8),ECVF_SetByCode);
    if(auto* CVar=IConsoleManager::Get().FindConsoleVariable(TEXT("r.Lumen.DiffuseIndirect.Allow")))
        CVar->Set(Quality==0?0:1,ECVF_SetByCode);
    if(auto* CVar=IConsoleManager::Get().FindConsoleVariable(TEXT("r.Lumen.Reflections.Allow")))
        CVar->Set(Quality==2?1:0,ECVF_SetByCode);
}
void FMenu::Read(){
    Loaded=true;
    AutoSaveChoice=ReadAutoSaveChoice(ActiveSlot());
    const auto Root=ReadObject(TEXT("display-v1.json"),1024);
    if(!Root.IsValid()){Apply();return;}
    double N=0.;
    if(Root->TryGetNumberField(TEXT("sensitivity"),N)&&N>=2.&&N<=25.)Speed=FMath::RoundToInt(N);
    if(Root->TryGetNumberField(TEXT("hud"),N)&&N>=0.&&N<=2.)Detail=FMath::RoundToInt(N);
    if(Root->TryGetNumberField(TEXT("volume"),N)&&N>=0.&&N<=10.)Volume=FMath::RoundToInt(N);
    if(Root->TryGetNumberField(TEXT("quality"),N)&&N>=0.&&N<=2.)Quality=FMath::RoundToInt(N);
    if(Root->TryGetNumberField(TEXT("weather"),N)&&N>=0.&&N<=5.)Weather=FMath::RoundToInt(N);
    Root->TryGetBoolField(TEXT("radar"),ShowRadar);
    Root->TryGetBoolField(TEXT("heading"),ShowHeading);
    Root->TryGetBoolField(TEXT("invert"),Invert);
    Apply();
}
void FMenu::Write(){
    Apply();
    const auto Root=MakeShared<FJsonObject>();
    Root->SetNumberField(TEXT("sensitivity"),Speed);
    Root->SetNumberField(TEXT("hud"),Detail);
    Root->SetNumberField(TEXT("volume"),Volume);
    Root->SetNumberField(TEXT("quality"),Quality);
    Root->SetNumberField(TEXT("weather"),Weather);
    Root->SetBoolField(TEXT("radar"),ShowRadar);
    Root->SetBoolField(TEXT("heading"),ShowHeading);
    Root->SetBoolField(TEXT("invert"),Invert);
    if(!SaveObject(TEXT("display-v1.json"),Root))Note(TEXT("設定はこのセッションでのみ有効です"));
}
}
void ANRHUD::RefreshSessionLocation(ANRGameMode* GM,APawn* Pawn){
    Menu.District.Reset();Menu.Lines.Reset();
    if(!GM||!Pawn)return;
    Menu.DisplayHour=GM->GetHour();Menu.TimeFrozen=GM->IsTimeFrozen();
    Menu.Location=GM->GeographicPosition(Pawn->GetActorLocation());
    GM->MiniRoads(Pawn->GetActorLocation(),55000.,Menu.Lines);
    if(!GM->IsEarthPreview())Menu.District=NearestMapLabel(Menu.Location);
    SessionSources(GM,Pawn);
}
void ANRHUD::GameMenu(){
    using NRSession::Page;
    auto* PC=GetOwningPlayerController();if(!PC)return;
    if(Menu.Open){
        if(Menu.Screen==Page::Root){CloseSession();return;}
        if(Menu.Screen==Page::ConfirmLoad||Menu.Screen==Page::ConfirmSave)Menu.Choose(Page::Archive,Menu.Screen==Page::ConfirmLoad?1:0);
        else if(Menu.Screen==Page::Character||Menu.Screen==Page::ConfirmNew)Menu.Choose(Page::Archive);
        else if(Menu.Screen==Page::Relocate)Menu.Choose(Page::Home,Menu.MoveRow);
        else if(Menu.Screen==Page::Online)Menu.Choose(Page::Data,1);
        else if(Menu.Screen==Page::SignIn)Menu.Choose(Page::Online,1);
        else if(Menu.Screen==Page::Retune)Menu.Choose(Page::Story,4);
        else Menu.Choose(Page::Root);
        return;
    }
    if(!Menu.Loaded)Menu.Read();
    if(auto* Input=Cast<ANRVehicleController>(PC))Input->PrepareForPanel();
    if(auto* Mode=GetWorld()->GetAuthGameMode<ANRGameMode>())Mode->CancelFurnishing();
    if(bMapOpen)ToggleMap();
    if(bEquipmentOpen)ToggleEquipment();
    bScenicView=false;Menu.Open=true;Menu.RootRow=Menu.Row=0;Menu.Choose(Page::Root);
    Menu.Cursor=PC->bShowMouseCursor;Menu.DataPage=0;
    Menu.OwnPause=GetWorld()->GetNetMode()==NM_Standalone&&!GetWorld()->IsPaused()&&PC->SetPause(true);
    PC->SetIgnoreMoveInput(true);PC->SetIgnoreLookInput(true);PC->bShowMouseCursor=true;
    FInputModeGameAndUI UI;UI.SetHideCursorDuringCapture(false);
    UI.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);PC->SetInputMode(UI);
    float MX=0,MY=0;PC->GetMousePosition(MX,MY);Menu.Pointer=FVector2D(MX,MY);
    RefreshSessionLocation(GetWorld()->GetAuthGameMode<ANRGameMode>(),GetOwningPawn());
}
void ANRHUD::CloseSession(){
    Menu.ReleaseStudio();
    if(!Menu.Open)return;
    Menu.Open=false;
    if(auto* PC=GetOwningPlayerController()){
        PC->SetIgnoreMoveInput(false);PC->SetIgnoreLookInput(false);PC->bShowMouseCursor=Menu.Cursor;
        if(!Menu.Cursor)PC->SetInputMode(FInputModeGameOnly());
        if(Menu.OwnPause)PC->SetPause(false);
    }
    Menu.OwnPause=false;Menu.Credits.Reset();Menu.Lines.Reset();
}
void ANRHUD::SessionKey(FKey Key,bool Repeated){
    if(!Menu.Open)return;
    if(Key==EKeys::Escape||Key==EKeys::BackSpace||Key==EKeys::Gamepad_FaceButton_Right||
       Key==EKeys::Gamepad_Special_Right||Key==EKeys::RightMouseButton){
        if(!Repeated)GameMenu();
        return;
    }
    if(Key==EKeys::Up||Key==EKeys::W||Key==EKeys::Gamepad_DPad_Up||Key==EKeys::MouseScrollUp){Menu.Step(-1);NRAudio::PlayUI(this,GetWorld(),0);return;}
    if(Key==EKeys::Down||Key==EKeys::S||Key==EKeys::Gamepad_DPad_Down||Key==EKeys::MouseScrollDown){Menu.Step(1);NRAudio::PlayUI(this,GetWorld(),0);return;}
    if(Key==EKeys::Right||Key==EKeys::D||Key==EKeys::Gamepad_DPad_Right){SessionSelect(1);return;}
    if(Key==EKeys::Left||Key==EKeys::A||Key==EKeys::Gamepad_DPad_Left){SessionSelect(-1);return;}
    if(Repeated)return;
    if(Key==EKeys::Enter||Key==EKeys::Gamepad_FaceButton_Bottom||Key==EKeys::SpaceBar){SessionSelect();return;}
    if(Key==EKeys::LeftMouseButton){
        auto* PC=GetOwningPlayerController();int32 W,H;float MX=0.,MY=0.;
        if(!PC||!PC->GetMousePosition(MX,MY))return;
        PC->GetViewportSize(W,H);if(W<1||H<1)return;
        const NRDash::Layout Frame(W,H);
        const NRSession::FLayout L(Frame.w,Frame.h,Menu.Count());
        const FVector2D P=FVector2D(MX,MY)/Frame.s;
        const int32 Hit=L.Hit(P,Menu.Count());
        if(Hit>=0){
            Menu.Row=Hit;
            if(Menu.Screen==NRSession::Page::Character&&Hit<=10){
                const bool Backwards=P.X<L.X+L.Left-58.;
                SessionSelect(Backwards?-1:1);
            }else SessionSelect(Menu.Screen==NRSession::Page::Settings&&Menu.Row==0&&P.X<L.X+L.Left-110.?-1:0);
        }else if(P.X>=L.X&&P.X<=L.X+176.&&P.Y>L.Y+L.Height-56.&&P.Y<L.Y+L.Height+4.)GameMenu();
        return;
    }
    if(Menu.Screen==NRSession::Page::Root&&(Key==EKeys::M||Key==EKeys::Tab||Key==EKeys::I)){
        if(Key==EKeys::Tab&&Cast<ANRCharacter>(GetOwningPawn())){CloseSession();ToggleEquipment();return;}
        Menu.Row=Key==EKeys::M?1:3;SessionSelect();
    }
}
void ANRHUD::SessionSelect(int32 Direction){
    using NRSession::Page;
    auto* PC=Cast<ANRVehicleController>(GetOwningPlayerController());
    if(!PC)return;
    const int32 K=Menu.Row;
    if(Menu.Screen==Page::Story&&Direction&&K==3){
        if(auto* Mode=GetWorld()->GetAuthGameMode<ANRGameMode>()){
            const int32 Current=Mode->CampaignStage();
            if(Current>=0)Menu.Archive=((Menu.Archive<0?Current:Menu.Archive)+Direction+Current+1)%(Current+1);
        }
        return;
    }
    if(Direction&&Menu.Screen!=Page::Character&&Menu.Screen!=Page::Settings&&Menu.Screen!=Page::Data&&Menu.Screen!=Page::Home){
        if(Direction<0&&Menu.Screen!=Page::Root)GameMenu();
        return;
    }
    const bool Walking=Cast<ANRCharacter>(GetOwningPawn())!=nullptr;
    switch(Menu.Screen){
    case Page::Root:
        switch(K){
            case 0:CloseSession();return;
            case 1:CloseSession();ToggleMap();return;
            case 2:OpenRecord();return;
            case 3:if(Walking){CloseSession();ToggleInventory();}else Menu.Note(TEXT("降車してから装備を変更できます"));return;
            case 4:Menu.Choose(Page::Home);return;
            case 5:Menu.Choose(Page::Archive);return;
            case 6:Menu.Choose(Page::Settings);return;
            case 7:Menu.Choose(Page::Controls);return;
            case 8:Menu.Choose(Page::Data);return;
            case 9:Menu.Choose(Page::Quit);return;
        }
        return;
    case Page::Home:case Page::Relocate:SessionHome(Direction);return;
    case Page::Story:case Page::Retune:SessionRecord();return;
    case Page::Quit:
        if(K==0)GameMenu();
        else {PC->SaveProfileOnExit();CloseSession();UKismetSystemLibrary::QuitGame(this,PC,EQuitPreference::Quit,false);}
        return;
    case Page::Archive:
        if(K==5){GameMenu();return;}
        if(K==2){Menu.Choose(Page::ConfirmNew);return;}
        if(K==3){
            if(!Walking){Menu.Note(TEXT("徒歩の状態で操作してください"));return;}
            CloseSession();
            NRStartup::EditLook(GetWorld()->GetAuthGameMode<ANRGameMode>(),NRSession::ActiveSlot(),false);return;
        }
        if(K==4){
            if(GetWorld()->GetNetMode()!=NM_Standalone)return;
            const int32 Current=NRSession::ActiveSlot();
            for(int32 Step=1;Step<=3;++Step){
                const int32 Slot=(Current+Step)%4;
                if(!NRSession::UsedSlot(Slot))continue;
                PC->SaveProfileOnExit();
                if(!NRSession::SelectSlot(Slot)){Menu.Note(TEXT("スロットを保存できません"));return;}
                CloseSession();UGameplayStatics::OpenLevel(this,FName(*GetWorld()->GetOutermost()->GetName()),true,TEXT("NRPlay=1"));return;
            }
            Menu.Note(TEXT("他の記録はありません"));return;
        }
        if(!Walking){Menu.Note(TEXT("徒歩の状態で操作してください"));return;}
        if(K==1&&!PC->SaveExists()){Menu.Note(TEXT("ロードできる記録がありません"));return;}
        if(K==0&&!PC->SaveExists()){CloseSession();PC->MenuSave();return;}
        Menu.Choose(K?Page::ConfirmLoad:Page::ConfirmSave);return;
    case Page::ConfirmNew:{
        if(K==0){GameMenu();return;}
        if(GetWorld()->GetNetMode()!=NM_Standalone)return;
        for(int32 Slot=1;Slot<=3;++Slot){
            if(NRSession::UsedSlot(Slot))continue;
            const auto Meta=NRSession::SlotFile(TEXT("startup-profile-v1.json"),Slot);
            if(IFileManager::Get().FileExists(*NRSession::ProfileFile(*Meta)))continue;
            PC->SaveProfileOnExit();
            CloseSession();NRStartup::EditLook(GetWorld()->GetAuthGameMode<ANRGameMode>(),Slot,true);return;
        }
        Menu.Note(TEXT("新規スロットに空きがありません"));return;
    }
    case Page::Character:{
        if(K==12){if(!Direction)GameMenu();return;}
        if(K<11){
            Menu.Look.Change(K,Direction);
            if(Menu.Studio.IsValid())Menu.Studio->Present(Menu.Look);
            Menu.Hint.Reset();return;
        }
        if(Direction)return;
        auto* C=Cast<ANRCharacter>(GetOwningPawn());
        if(!C){Menu.Note(TEXT("徒歩の状態で適用してください"));return;}
        if(!Menu.Look.Save(NRSession::ActiveSlot())){Menu.Note(TEXT("外見を保存できません"));return;}
        Menu.Look.Apply(C);
        GameMenu();Menu.Note(TEXT("外見を保存しました"));return;
    }
    case Page::ConfirmLoad:case Page::ConfirmSave:{
        const bool Load=Menu.Screen==Page::ConfirmLoad;
        if(K==0){GameMenu();return;}
        CloseSession();if(Load)PC->MenuLoad();else PC->MenuSave();
        return;
    }
    case Page::Controls:if(K==6)GameMenu();else Menu.Step(1);return;
    case Page::Settings:
        if(Direction&&K>=11)return;
        switch(K){
            case 0:Menu.Speed=FMath::Clamp(Menu.Speed+(Direction<0?-1:1),2,25);break;
            case 1:Menu.Invert=!Menu.Invert;break;
            case 2:Menu.ShowRadar=!Menu.ShowRadar;break;
            case 3:Menu.ShowHeading=!Menu.ShowHeading;break;
            case 4:Menu.Detail=(Menu.Detail+(Direction<0?2:1))%3;break;
            case 5:Menu.Volume=FMath::Clamp(Menu.Volume+(Direction<0?-1:1),0,10);break;
            case 6:Menu.Quality=(Menu.Quality+(Direction<0?2:1))%3;break;
            case 7:{
                const int32 Pick=(Menu.AutoSaveChoice+(Direction<0?NRSession::AutoSaveCount-1:1))%NRSession::AutoSaveCount;
                if(NRSession::SetAutoSaveChoice(NRSession::ActiveSlot(),Pick))Menu.AutoSaveChoice=Pick;
                else Menu.Note(TEXT("Autosave setting could not be saved."));
                NRAudio::PlayUI(this,GetWorld(),1);return;
            }
            case 8:{
                if(auto* GM=GetWorld()->GetAuthGameMode<ANRGameMode>()){
                    if(Direction){
                        GM->SetHour(GM->GetHour()+float(Direction)*0.5f);
                    }else{
                        static const float Presets[]={6.5f,12.0f,17.5f,21.5f,1.0f};
                        const float Cur=GM->GetHour();
                        float Next=Presets[0];
                        for(float P:Presets){if(P>Cur+0.15f){Next=P;break;}}
                        GM->SetHour(Next);
                    }
                    Menu.DisplayHour=GM->GetHour();
                }
                NRAudio::PlayUI(this,GetWorld(),1);return;
            }
            case 9:{
                if(auto* GM=GetWorld()->GetAuthGameMode<ANRGameMode>()){
                    GM->ToggleTimeFrozen();
                    Menu.TimeFrozen=GM->IsTimeFrozen();
                }
                NRAudio::PlayUI(this,GetWorld(),1);return;
            }
            case 10:Menu.Weather=(Menu.Weather+(Direction<0?5:1))%6;break;
            case 11:Menu.Weather=0;Menu.Speed=10;Menu.Invert=false;Menu.ShowRadar=Menu.ShowHeading=true;Menu.Detail=1;Menu.Volume=8;Menu.Quality=1;break;
            default:NRAudio::PlayUI(this,GetWorld(),2);GameMenu();return;
        }
        Menu.Write();NRAudio::PlayUI(this,GetWorld(),1);return;
    case Page::Data:
        if(!K||Direction){
            const int32 Pages=FMath::Max(1,(Menu.Credits.Num()+10)/11);
            Menu.DataPage=(Menu.DataPage+Pages+(Direction<0?-1:1))%Pages;
        }else if(K==1)Menu.Choose(Page::Online);else GameMenu();
        return;
    case Page::Online:{
        if(K==2){GameMenu();return;}
        const auto Service=NRNetwork::State();
        if(!Service.Built||Service.Busy){Menu.Note(Service.Status);return;}
        if(K==0){
            if(Service.SignedIn)Menu.Note(TEXT("設定を変えるにはサインアウトしてゲームを再起動してください"));
            else NRNetwork::ReadProfile();
            return;
        }
        if(!Service.Ready){Menu.Note(TEXT("まず外部設定を読み込んでください"));return;}
        Menu.Choose(Page::SignIn);return;
    }
    case Page::SignIn:
        if(K!=0)NRNetwork::Account();
        Menu.Choose(Page::Online,1);return;
    default:GameMenu();return;
    }
}
void ANRHUD::PinWorldPlace(FVector2D Geo,const FString& Label,bool ShowMap){
    if(!NRReality::ValidLocation(Geo.X,Geo.Y))return;
    CloseSession();if(!bMapOpen)ToggleMap();
    PinPlace(NRPlaces::FSpot{Geo,Label,{}, {},NRPlaces::ESource::Local,0.},true);
    TargetLat=ViewLat=Geo.X;TargetLon=ViewLon=Geo.Y;
    Zoom=DesiredZoom=14.;bHasMapTarget=true;bZoomAnchor=false;bMapUserPin=bMapRemember=true;
    if(!ShowMap){
        if(SetExploreWaypoint(false))WaypointLabel=Label;
        ToggleMap();
    }
}
void ANRHUD::SessionHome(int32 Direction){
    using NRSession::Page;
    auto* GM=GetWorld()->GetAuthGameMode<ANRGameMode>();if(!GM)return;
    if(Menu.Screen==Page::Home&&Direction){
        if(Menu.Row==3)Menu.Furnishing=(Menu.Furnishing+NRHome::Count+Direction)%NRHome::Count;
        else if(Direction<0)GameMenu();
        return;
    }
    const bool Confirm=Menu.Screen==Page::Relocate;
    if(Confirm&&Menu.Row==0){GameMenu();return;}
    const int32 Pick=Confirm?Menu.MoveRow:Menu.Row;
    FString Result;FVector2D Door;
    if(Pick<=1){
        if(Pick==1&&!bHasMapTarget){Menu.Note(TEXT("M で地図を開き、建物を選んで H を押してください"));return;}
        if(!Confirm&&GM->HomeLocation(Door)){
            Menu.MoveRow=Pick;Menu.Choose(Page::Relocate);return;
        }
        const FVector2D Target(TargetLat,TargetLon);
        const bool Done=GM->DesignateHome(Pick==1?&Target:nullptr,Result);
        if(Confirm)Menu.Choose(Page::Home,Done?2:Pick);
        if(Done)Menu.Row=2;
        Menu.Note(Result);return;
    }
    if(Pick==2){
        if(GM->HomeLocation(Door))PinWorldPlace(Door,TEXT("マイホーム"),true);
        else Menu.Note(TEXT("先にマイホームを指定してください"));
        return;
    }
    if(Pick==3){
        if(GM->BeginDecorating(Menu.Furnishing,Result))CloseSession();else Menu.Note(Result);
        return;
    }
    if(Pick==4){GM->TakeFurniture(Result);Menu.Note(Result);return;}
    GameMenu();
}
void ANRHUD::OpenRecord(bool HomePin){
    using NRSession::Page;
    if(!Menu.Open)GameMenu();if(!Menu.Open)return;
    Menu.RootRow=HomePin?4:2;Menu.Archive=-1;
    if(Menu.Screen==Page::Root)Menu.Row=Menu.RootRow;
    auto* GM=GetWorld()->GetAuthGameMode<ANRGameMode>();
    Menu.Choose(HomePin?Page::Home:Page::Story,HomePin|| (GM&&GM->AtReceiver())?1:0);
}
void ANRHUD::SessionRecord(){
    using NRSession::Page;
    auto* GM=GetWorld()->GetAuthGameMode<ANRGameMode>();
    auto* PC=GetOwningPlayerController();if(!GM||!PC)return;
    const int32 Current=GM->CampaignStage(),K=Menu.Row;
    const bool Finish=Current>=NRLastService::Total;
    if(Menu.Screen==Page::Retune){
        if(K==0){GameMenu();return;}
        const bool Done=GM->CampaignAction(PC,-2);
        Menu.Choose(Page::Story);
        Menu.Note(Done?TEXT("現在地から受信地点を探します"):TEXT("屋外の地面が読み込まれてから操作できます"));return;
    }
    if(K==5){GameMenu();return;}
    if(K==3){
        if(Current<1){Menu.Note(TEXT("通信に答えると記録が残ります"));return;}
        Menu.Archive=(Menu.Archive<0?Current-1:(Menu.Archive+Current)%(Current+1));
        return;
    }
    Menu.Archive=-1;
    if(Current<0){
        if(K!=0){Menu.Note(TEXT("最初の通信を受信してください"));return;}
        if(GM->CampaignAction(PC,-1))CloseSession();else Menu.Note(TEXT("地上の読み込みが完了してから始められます"));
        return;
    }
    if(Finish){if(!K)CloseSession();else Menu.Note(TEXT("過去の記録は「記録を読む」から読み返せます"));return;}
    if(K==4){
        if(GM->AtReceiver())Menu.Note(TEXT("受信中です。ここで返事を選べます"));
        else Menu.Choose(Page::Retune);
        return;
    }
    if(K==0){
        FVector2D Geo;FString Label;
        if(GM->MissionTarget(Geo,Label))PinWorldPlace(Geo,Label,true);
        else Menu.Note(TEXT("ゲームを再開し、受信地点が決まるまで少しお待ちください"));
        return;
    }
    if(!GM->CampaignAction(PC,K-1)){Menu.Note(TEXT("受信地点まで徒歩で近づいてください"));NRAudio::PlayUI(this,GetWorld(),4);return;}
    NRAudio::PlayRadioCue(this,GetWorld(),PC->GetPawn()?PC->GetPawn()->GetActorLocation():FVector::ZeroVector,1);
    if(GM->CampaignStage()>=NRLastService::Total){Menu.Row=0;return;}
    CloseSession();
}
