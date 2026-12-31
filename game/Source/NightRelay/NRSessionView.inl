namespace NRSession {
using namespace NRDash;
inline FString Title(Page Current){
    switch(Current){
    case Page::Relocate:return TEXT("引っ越し");
    case Page::Retune:return TEXT("受信地点の変更");
    case Page::Archive:return TEXT("セーブとロード");
    case Page::Character:return TEXT("キャラクター作成");
    case Page::ConfirmNew:return TEXT("ニューゲームの確認");
    case Page::ConfirmSave:return TEXT("セーブの確認");
    case Page::ConfirmLoad:return TEXT("ロードの確認");
    case Page::Quit:return TEXT("ゲームを終了");
    case Page::Controls:return TEXT("操作ガイド");
    case Page::Settings:return TEXT("カメラと表示");
    case Page::Story:return TEXT("通信記録");
    case Page::Home:return TEXT("マイホーム");
    case Page::SignIn:return TEXT("アカウント");
    case Page::Online:return TEXT("接続情報");
    case Page::Data:return TEXT("マップのデータ");
    default:return TEXT("ゲームメニュー");
    }
}
inline FString Name(const FMenu& M,int32 Slot){
    const TCHAR* Main[]={TEXT("ゲームに戻る"),TEXT("ワールドマップ"),TEXT("通信記録"),TEXT("持ち物・着替え"),TEXT("マイホーム"),
                        TEXT("セーブとロード"),TEXT("カメラと表示"),TEXT("操作ガイド"),TEXT("データと接続"),TEXT("ゲームを終了")};
    const TCHAR* Settings[]={TEXT("視点の感度"),TEXT("上下反転"),TEXT("ミニマップ"),TEXT("方位計"),TEXT("表示情報"),TEXT("音量"),TEXT("描画品質"),TEXT("\u81ea\u52d5\u30bb\u30fc\u30d6\u9593\u9694"),TEXT("時刻"),TEXT("時刻の進行"),TEXT("天候"),TEXT("設定を初期値に戻す"),TEXT("戻る")};
    const TCHAR* Controls[]={TEXT("移動とアクション"),TEXT("車と公共交通"),TEXT("航空機と船"),TEXT("地図と暮らし"),TEXT("装備と買い物"),TEXT("場所と経路"),TEXT("戻る")};
    const TCHAR* House[]={TEXT("正面の建物を選ぶ"),TEXT("地図のピンから選ぶ"),TEXT("自宅を地図で見る"),TEXT("家具を置く"),TEXT("近くの家具を片付ける"),TEXT("戻る")};
    switch(M.Screen){
    case Page::Root:return Main[Slot];
    case Page::Settings:return Settings[Slot];
    case Page::Controls:return Controls[Slot];
    case Page::Story:
        if(Slot==0)return M.StoryIndex<0?TEXT("最初の通信を聞く"):M.StoryIndex>=NRLastService::Total?TEXT("街に戻る"):TEXT("受信地点を地図で見る");
        if(Slot==1)return M.CanReply?M.ReplyA:TEXT("応答 A");
        if(Slot==2)return M.CanReply?M.ReplyB:TEXT("応答 B");
        return Slot==3?TEXT("記録を読む"):Slot==4?TEXT("近くで受信し直す"):TEXT("戻る");
    case Page::Relocate:return Slot?TEXT("引っ越す"):TEXT("現在の家を残す");
    case Page::Retune:return Slot?TEXT("現在地の近くで探す"):TEXT("受信地点を変えない");
    case Page::Home:return House[Slot];
    case Page::Archive:{
        const TCHAR* Items[]={TEXT("現在地をセーブ"),TEXT("記録をロード"),TEXT("ニューゲーム"),TEXT("キャラクター作成"),TEXT("別の記録に切り替え"),TEXT("戻る")};
        return Items[Slot];
    }
    case Page::Character:return M.Look.Title(Slot);
    case Page::ConfirmNew:return Slot?TEXT("空きスロットで開始"):TEXT("キャンセル");
    case Page::Data:return Slot==0?TEXT("出典と地形情報"):Slot==1?TEXT("接続情報"):TEXT("戻る");
    case Page::Online:
        return Slot==0?TEXT("外部設定を読み込む"):Slot==1?(NRNetwork::State().SignedIn?TEXT("サインアウト"):TEXT("サインイン")):TEXT("戻る");
    case Page::SignIn:return Slot?TEXT("続ける"):TEXT("キャンセル");
    default:return Slot==0?TEXT("キャンセル"):M.Screen==Page::Quit?TEXT("終了する"):M.Screen==Page::ConfirmSave?TEXT("上書きする"):TEXT("ロードする");
    }
}
inline FString Value(const FMenu& M,int32 Slot){
    if(M.Screen==Page::Root){
        const TCHAR* Keys[]={TEXT("ESC"),TEXT("M"),TEXT(""),TEXT("TAB"),TEXT(""),TEXT("F5"),TEXT(""),TEXT(""),TEXT(""),TEXT("")};
        return Keys[Slot];
    }
    if(M.Screen==Page::Home&&Slot==3)return FString::Printf(TEXT("‹  %02d  ›"),M.Furnishing+1);
    if(M.Screen==Page::Story){
        if(Slot==3&&M.StoryIndex>0)return TEXT("‹   ›");
        if(Slot==1||Slot==2)return M.CanReply?(Slot==1?TEXT("A"):TEXT("B")):TEXT("—");
    }
    if(M.Screen==Page::Character){
        if(Slot>10)return {};
        return TEXT("‹  ")+M.Look.Label(Slot)+TEXT("  ›");
    }
    if(M.Screen==Page::Archive&&Slot==4){const int32 Active=NRSession::ActiveSlot();return Active?FString::Printf(TEXT("記録 %d"),Active):FString(TEXT("既存の記録"));}
    if(M.Screen!=Page::Settings)return {};
    switch(Slot){
        case 0:return FString::Printf(TEXT("‹  %d%%  ›"),M.Speed*10);
        case 1:return M.Invert?TEXT("ON"):TEXT("OFF");
        case 2:return M.ShowRadar?TEXT("ON"):TEXT("OFF");
        case 3:return M.ShowHeading?TEXT("ON"):TEXT("OFF");
        case 4:return M.Detail==0?TEXT("最小"):M.Detail==1?TEXT("標準"):TEXT("計測");
        case 5:return FString::Printf(TEXT("‹  %d%%  ›"),M.Volume*10);
        case 6:return M.Quality==0?TEXT("軽量"):M.Quality==1?TEXT("標準"):TEXT("高");
        case 7:{
            const int32 Seconds=AutoSaveIntervals[FMath::Clamp(M.AutoSaveChoice,0,AutoSaveCount-1)];
            if(Seconds==0)return TEXT("OFF");
            return Seconds<60?FString::Printf(TEXT("%d \u79d2"),Seconds):FString::Printf(TEXT("%d \u5206"),Seconds/60);
        }
        case 8:{
            const int32 TotalMin=FMath::FloorToInt(FMath::Fmod(M.DisplayHour+24.f,24.f)*60.f+0.001f)%1440;
            return FString::Printf(TEXT("‹  %02d:%02d  ›"),TotalMin/60,TotalMin%60);
        }
        case 9:return M.TimeFrozen?TEXT("固定"):TEXT("進行中");
        case 10:{const TCHAR* V[]={TEXT("自動"),TEXT("晴れ"),TEXT("小雨"),TEXT("雨"),TEXT("大雨"),TEXT("雨上がり")};return V[FMath::Clamp(M.Weather,0,5)];}
        default:return {};
    }
}
inline void Emblem(const Paint& D,double X,double Y,double Size){
    const auto P=[&](double I,double J){return FVector2D(X+I*Size,Y+J*Size);};
    D.poly({P(0,.9),P(.33,.12),P(.55,.12),P(.22,.9)},Rose);
    D.poly({P(.28,.9),P(.62,.12),P(.82,.12),P(.48,.9)},White);
    D.poly({P(.56,.9),P(.84,.26),P(1.,.41),P(.78,.9)},Aqua);
}
inline void MapView(const Paint& D,const FMenu& M,float X,float Y,float Width,float Height,double Yaw){
    const float CX=X+Width*.52f,CY=Y+Height*.5f;
    D.rrect(X,Y,Width,Height,8.f,Tone(.012f,.022f,.038f,.98f),6);
    const Tone Grid(.16f,.22f,.30f,.18f),Road(.28f,.44f,.54f,.68f);
    for(float U=X+24;U<X+Width;U+=44)D.box(U,Y+2,.8f,Height-4,Grid);
    for(float V=Y+24;V<Y+Height;V+=44)D.box(X+2,V,Width-4,.8f,Grid);
    const double Scale=Width/89000.;
    for(const auto& Stroke:M.Lines){
        const FVector4& R=Stroke.Line;
        NRHUDMath::P A={(R.X*Scale+Width*.02)/(Width*.5),R.Y*Scale/(Height*.5)};
        NRHUDMath::P B={(R.Z*Scale+Width*.02)/(Width*.5),R.W*Scale/(Height*.5)};
        if(!NRHUDMath::Clip(A,B,1.))continue;
        D.line(X+Width*(.5+.5*A.x),CY+Height*.5*A.y,X+Width*(.5+.5*B.x),CY+Height*.5*B.y,Road,1.7f);
    }
    D.ring(CX,CY,Height*.38f,Tone(Aqua.R,Aqua.G,Aqua.B,.28f),1.1f,64);
    D.ring(CX,CY,Height*.19f,Tone(Aqua.R,Aqua.G,Aqua.B,.45f),1.1f,48);
    D.disk(CX,CY,20,Tone(0,0,0,.62f),32);
    D.disk(CX,CY,15,Tone(.03f,.10f,.14f,1.f),28);
    const double Ang=FMath::DegreesToRadians(Yaw);
    const auto Mark=[&](double R,double U){return FVector2D(CX+R*FMath::Sin(Ang)+U*FMath::Cos(Ang),CY-R*FMath::Cos(Ang)+U*FMath::Sin(Ang));};
    D.poly({Mark(11.,0.),Mark(-7.,-7.),Mark(-4.,0.)},White);
    D.poly({Mark(11.,0.),Mark(-4.,0.),Mark(-7.,7.)},Aqua);
    D.rframe(X,Y,Width,Height,8.f,BorderBright,1.f,6);
    D.card(X+12,Y+12,92,26,13.f,Obsidian,Border,false);
    D.disk(X+25,Y+25,3.5f,Rose,16);
    D.label(TEXT("現在地"),X+36,Y+25,13,White,0.f,0.f,false,true);
    D.card(X+Width-40,Y+12,28,26,13.f,Obsidian,Border,false);
    D.label(TEXT("N"),X+Width-26,Y+25,14,Aqua,.5f,0.f,false,true);
    D.card(X+Width-116,Y+Height-31,104,20,10.f,Obsidian,Border,false);
    D.line(X+Width-104,Y+Height-21,X+Width-104+Width*(50.f/890.f),Y+Height-21,White,2.f);
    D.label(TEXT("50 m"),X+Width-22,Y+Height-21,11,White,1.f,0.f,false,true);
}
inline void Guide(const Paint& D,int32 Topic,float X,float Y,float Width){
    static const TCHAR* Help[][2]={
        {TEXT("W A S D  /  Shift"),TEXT("移動  /  ダッシュ")},{TEXT("Space  /  X"),TEXT("ジャンプ  /  一人称と三人称を切り替え")},
        {TEXT("Q  /  左 Ctrl"),TEXT("ラインを掛ける  /  巻き上げ・銃でカバー")},{TEXT("1・2  /  3 ～ 6"),TEXT("素手・ライト  /  拳銃・カービン・散弾銃・狙撃銃")},
        {TEXT("右ボタン  /  左ボタン"),TEXT("狙う・ガード  /  撃つ・長押しで連撃")},{TEXT("ホイール  /  T"),TEXT("狙撃の倍率  /  リロード")},
        {TEXT("H  /  C"),TEXT("救急キットを使う  /  着替える")},{TEXT("水辺  /  Shift"),TEXT("深い場所へ進むと泳ぐ  /  速く泳ぐ")},
        {TEXT("N  /  V"),TEXT("車種を選ぶ  /  車を呼ぶ")},{TEXT("E  /  F9"),TEXT("乗車と降車  /  バスを呼ぶ")},
        {TEXT("W  /  S"),TEXT("アクセル  /  ブレーキ")},{TEXT("A  /  D"),TEXT("ハンドル操作")},
        {TEXT("R  /  Space"),TEXT("停車して前進・後退切替  /  ハンドブレーキ")},{TEXT("X  /  L"),TEXT("運転視点  /  オート・前照灯・ハイビーム")},
        {TEXT("E  /  Y"),TEXT("停留所で乗り降り  /  運転に切り替え")},{TEXT("F10"),TEXT("経路を使ってタイムトライアル")},
        {TEXT("F6  /  F7  /  F8"),TEXT("ヘリコプター  /  飛行機  /  船を呼ぶ")},{TEXT("E"),TEXT("近くの機体・船に乗り降りする")},
        {TEXT("W  /  S"),TEXT("推力を調節")},{TEXT("A  /  D"),TEXT("旋回・横移動")},
        {TEXT("マウス  /  右スティック"),TEXT("機首の向きを調節")},{TEXT("X"),TEXT("コックピットと追従カメラを切り替え")},
        {TEXT("船を呼ぶ"),TEXT("水深が確保できる水辺に近づく")},{TEXT("降りる"),TEXT("安全な速度と高度に戻してから降りる")},
        {TEXT("M  /  Home"),TEXT("地図を開閉  /  現在地に戻す")},{TEXT("ドラッグ  /  ホイール"),TEXT("地図を移動  /  カーソル位置を拡大縮小")},
        {TEXT("クリック  /  G"),TEXT("目的地を選ぶ  /  経路を設定")},{TEXT("Tab  /  P"),TEXT("武器ホイール  /  景色を眺める")},
        {TEXT("店の入口"),TEXT("自動ドアに近づき、そのまま歩いて入る")},{TEXT("J  /  H"),TEXT("レジで購入・自宅で休む  /  回復")},
        {TEXT("F5  /  F11"),TEXT("セーブ  /  ロード")},{TEXT("Esc  /  Start"),TEXT("ゲームメニューを開く")},
        {TEXT("Tab  /  I"),TEXT("武器ホイール  /  持ち物")},{TEXT("方向キー  /  ホイール"),TEXT("武器や道具を選択")},
        {TEXT("Enter  /  クリック"),TEXT("選択した装備や持ち物を使う")},{TEXT("PgUp  /  PgDn"),TEXT("持ち物の前のページ  /  次のページ")},
        {TEXT("7  /  8"),TEXT("光刃剣  /  警棒")},{TEXT("B"),TEXT("自動補給  /  持ち物の J・K で飲食")},
        {TEXT("←  /  →"),TEXT("店内のレジで商品を選ぶ")},{TEXT("J"),TEXT("商品を購入する  /  自販機で飲料を買う")},
        {TEXT("M  →  L"),TEXT("地図から周辺の店、交通、駐車場を探す")},{TEXT("←  /  →"),TEXT("周辺の一覧で分類を切り替える")},
        {TEXT("↑ ↓  /  Enter"),TEXT("一覧から場所を選ぶ  /  ピンを置く")},{TEXT("PgUp  /  PgDn"),TEXT("前のページ  /  次のページ")},
        {TEXT("B"),TEXT("地図のピンをお気に入りに保存・解除")},{TEXT("G  /  Z"),TEXT("店まで車・徒歩で案内  /  経路全体を表示")},
        {TEXT("Delete  /  Esc"),TEXT("経路案内を終了  /  周辺の一覧を閉じる")},{TEXT("車に戻る  /  店に戻る"),TEXT("降車後に地図で目的地を切り替える")}
    };
    for(int32 I=0;I<8;++I){
        const auto& Line=Help[8*FMath::Clamp(Topic,0,5)+I];
        const float CY=Y+I*43.f;
        D.keycap(Line[0],X,CY,26.f,Aqua,0.f);
        D.label(Line[1],X+Width*.37f,CY,16,White,0.f,Width*.63f,false,false);
        D.box(X,CY+21.f,Width,.8f,Tone(1.f,1.f,1.f,.08f));
    }
}
}

void ANRHUD::DrawSession(){
    using namespace NRDash;
    using NRSession::Page;
    const Paint D(*this,Canvas);
    const auto Now=FPlatformTime::Seconds();
    const auto Panel=Menu.Screen;
    const int32 Count=Menu.Count();
    auto* PC=Cast<ANRVehicleController>(GetOwningPlayerController());
    auto* GM=GetWorld()->GetAuthGameMode<ANRGameMode>();
    if(GM&&Panel==Page::Story){
        Menu.StoryIndex=GM->CampaignStage();Menu.CanReply=GM->AtReceiver();
        if(Menu.CanReply){
            const auto& R=NRLastService::Reel(Menu.StoryIndex);Menu.ReplyA=R.A;Menu.ReplyB=R.B;
        }
    }
    const NRSession::FLayout L(D.w,D.h,Count);
    const float X=L.X,Y=L.Y,Width=L.Width,Bottom=L.Y+L.Height,Top=L.Top,Right=X+L.Left+44.f,Span=L.Right+14.f;
    float MouseX=0.,MouseY=0.;
    if(PC&&PC->GetMousePosition(MouseX,MouseY)){
        const FVector2D Raw(MouseX,MouseY);
        if(FVector2D::DistSquared(Menu.Pointer,Raw)>2.){
            Menu.Pointer=Raw;
            const int32 Hit=L.Hit(Raw/D.s,Count);
            if(Hit>=0)Menu.Row=Hit;
        }
    }
    const int32 K=Menu.Row;
    const bool Caution=Panel==Page::Relocate||Panel==Page::Retune||Panel==Page::Quit||Panel==Page::ConfirmSave||Panel==Page::ConfirmLoad;
    const Tone Signal=(Panel==Page::Quit||Panel==Page::ConfirmLoad)?Danger:Caution?Gold:Aqua;
    const Tone SignalEnd=Caution?Rose:Lilac;
    const Tone Quiet(.52f,.59f,.70f,1.f);
    const Tone Rule(1.f,1.f,1.f,.11f);
    const float AnimT=FMath::Clamp(float((Now-Menu.Since)/0.16),0.f,1.f);
    const float Ease=1.f-FMath::Pow(1.f-AnimT,3.f);
    const float SlideY=(1.f-Ease)*10.f;

    // Full-screen GTA 6 sunset-noir backdrop gradient
    D.vgrad(0,0,D.w,D.h,Tone(.032f,.014f,.048f,.84f),Tone(.005f,.010f,.022f,.92f));
    D.hgrad(0,0,D.w*.65f,D.h,Tone(.09f,.020f,.055f,.24f),Tone(0,0,0,0));
    D.hgrad(D.w*.45f,0,D.w*.55f,D.h,Tone(0,0,0,0),Tone(.01f,.055f,.075f,.20f));

    // Header
    NRSession::Emblem(D,X,Y+3,42);
    D.label(TEXT("NIGHT RELAY"),X+56,Y+24,30,White,0.f,248,true,true);
    D.pill(NRSession::Title(Panel),X+L.Left,Y+24,24.f,Tone(1.f,1.f,1.f,.08f),Muted,1.f,12.f,true);

    const int32 Minutes=GM?FMath::FloorToInt(GM->GetHour()*60)%1440:0;
    D.disk(Right+6,Y+24,4.f,Signal,16);
    D.label(Menu.OwnPause?TEXT("PAUSED"):TEXT("MENU"),Right+19,Y+24,14,Signal,0.f,120,false,true);
    D.label(Menu.District,X+Width-116,Y+24,17,White,1.f,Span-270,false,true);
    D.label(FString::Printf(TEXT("%02d:%02d"),Minutes/60,Minutes%60),X+Width,Y+24,27,White,1.f,100,true,true);

    // Signature Vice gradient header rule
    D.box(X,Y+64,Width,1.f,Rule);
    D.hgrad(X,Y+63,160.f,2.5f,Signal,SignalEnd);

    // Left Navigation Column
    for(int32 I=0;I<Count;++I){
        const float R=Top+I*L.Pitch,H=L.RowH,CY=R+H*.5f;
        const bool Focused=K==I;
        const bool IsQuit=(Panel==Page::Root&&I==9);
        const Tone RowFill=Focused?Tone(.065f,.115f,.155f,.94f):Tone(.020f,.025f,.044f,.76f);
        const Tone RowBorder=Focused?Tone(Signal.R,Signal.G,Signal.B,.76f):Tone(1.f,1.f,1.f,.08f);
        const Tone Primary=Focused?White:IsQuit?Danger:White;
        D.rrect(X,R,L.Left,H,7.f,RowFill,5);
        D.rframe(X,R,L.Left,H,7.f,RowBorder,1.f,5);
        if(Focused)D.accentBar(X+1,R+7,H-14,Signal,SignalEnd,3.5f);
        D.label(FString::Printf(TEXT("%02d"),I+1),X+18,CY,12,Focused?Signal:Quiet,0.f,30,false,true);
        const FString Val=NRSession::Value(Menu,I);
        const float NameWidth=Val.IsEmpty()?L.Left-72.f:Panel==Page::Story?L.Left-112.f:L.Left-168.f;
        D.label(NRSession::Name(Menu,I),X+50,CY,19,Primary,0.f,NameWidth,false,Focused);
        if(!Val.IsEmpty()){
            if(Panel==Page::Root)D.keycap(Val,X+L.Left-14,CY,19.f,Focused?Signal:Muted,1.f);
            else D.label(Val,X+L.Left-16,CY,14,Focused?Aqua:Muted,1.f,110,false,true);
        }
    }

    // Right Content Glass Card (subtle ease-out slide on page transition)
    const float ContentX=Right+28,ContentW=Span-56;
    const float Floor=Bottom-56,ContentY=Top+32+SlideY;
    D.card(Right,Top,Span,Floor-Top,10.f,Card,Border,true);

    auto Heading=[&](const FString& Index,const FString& HeadingText){
        D.label(Index,ContentX,ContentY,12,Signal,0.f,ContentW,false,true);
        D.label(HeadingText,ContentX,ContentY+40,30,White,0.f,ContentW,true,true);
    };
    auto Line=[&](int32 I,const FString& V,Tone Colour=Muted){
        D.label(V,ContentX,Top+124+I*37,17,Colour,0.f,ContentW,false,false);
    };

    if(Panel==Page::Character){
        const float H=FMath::Min(Floor-Top-96.f,ContentW*1.2f),W=H/1.2f;
        const float A=ContentX+(ContentW-W)*.5f,B=Top+42.f;
        D.label(Menu.Look.Portrait?TEXT("顔のプレビュー"):TEXT("全身のプレビュー"),ContentX,Top+22,15,White,0.f,ContentW,false,true);
        D.label(FString::Printf(TEXT("%03d    /    %s"),Menu.Look.Face.Model+1,*Menu.Look.Label(10)),ContentX+ContentW,Top+22,14,Aqua,1.f,ContentW*.55f,false,true);
        if(auto* Stage=Menu.Studio.Get();Stage&&Stage->Ready()&&Stage->Image()){
            if(D.bSlate)NRSlateHUD::AddPreview(Stage->Image(),A*D.s,B*D.s,W*D.s,H*D.s);
            else DrawTexture(Stage->Image(),A*D.s,B*D.s,W*D.s,H*D.s,0,0,1,1,FLinearColor::White,BLEND_Opaque);
        }else D.label(TEXT("モデルを読み込み中…"),A+W*.5f,B+H*.5f,17,Muted,.5f,W,false,false);
        if(Menu.Look.Category&&K>0&&K<7){
            const int Value=Menu.Look.Face.Value[(Menu.Look.Category-1)*6+K-1];
            const float CX=ContentX+ContentW*.5f,U=ContentW*.28f;
            D.line(CX-U,Floor-27,CX+U,Floor-27,BorderBright,3.f);
            D.line(CX,Floor-27,CX+U*Value*.1f,Floor-27,Aqua,3.f);
            D.line(CX,Floor-33,CX,Floor-21,White,1.4f);D.disk(CX+U*Value*.1f,Floor-27,6,Aqua,20);
            D.label(Menu.Look.Title(K),ContentX,Floor-27,15,White,0.f,ContentW*.2f,false,true);
            D.label(Menu.Look.Label(K),ContentX+ContentW,Floor-27,16,Aqua,1.f,ContentW*.2f,false,true);
        }else D.label(TEXT("←  →  で変更　　「編集項目」で顔の各部を調整"),ContentX+ContentW*.5f,Floor-25,15,Muted,.5f,ContentW,false,false);
    }else if(Panel==Page::Root){
        const TCHAR* Titles[]={TEXT("現在地"),TEXT("目的地を選ぶ"),TEXT("最終便の周波数"),TEXT("持ち物・着替え"),TEXT("街の中で暮らす"),
            TEXT("旅の記録"),TEXT("プレイ環境"),TEXT("操作を確認"),TEXT("ワールドの情報"),TEXT("プレイを終了")};
        const TCHAR* Tips[]={TEXT("この地点からプレイを再開します。"),TEXT("写真を拡大して、行き先を選択できます。"),TEXT("受信した声と、次の目的地を確認します。"),
            TEXT("ライト、服、救急キット、飲食物と購入品を管理します。"),TEXT("建物を選び、自宅に家具を配置します。"),TEXT("立っている場所と装備を保存、または復元します。"),
            TEXT("視点移動の感度や画面上の情報量を調整します。"),TEXT("徒歩、運転、地図、暮らしの操作を確認します。"),
            TEXT("地図と地形の出典、データの状況、接続情報を表示します。"),TEXT("次の画面で終了するかどうかを確認します。")};
        Heading(TEXT("LOCAL  /  ")+FString::Printf(TEXT("%.5f   %.5f"),Menu.Location.X,Menu.Location.Y),Titles[K]);
        const float MapY=Top+106;
        NRSession::MapView(D,Menu,ContentX,MapY,ContentW,Floor-MapY-72,PC?PC->GetControlRotation().Yaw:0.);
        D.label(Tips[K],ContentX,Floor-35,16,Muted,0.f,ContentW,false,false);
    }else if(Panel==Page::Home){
        Heading(TEXT("RESIDENCE"),GM?GM->HomeSummary():FString());
        FVector2D Door;
        if(GM&&GM->HomeLocation(Door)){
            Line(0,FString::Printf(TEXT("玄関   %.6f   %.6f"),Door.X,Door.Y),White);
        }else Line(0,TEXT("まず建物の入口にしたい壁の前に立ちます。"),White);
        if(K==3||K==4){
            Line(2,FString::Printf(TEXT("‹   %s   ›"),NRHome::Label(Menu.Furnishing)),Aqua);
            const auto Size=NRHome::FPiece{Menu.Furnishing}.Size();
            Line(3,FString::Printf(TEXT("幅 %.0f cm   奥行 %.0f cm   4 色"),Size.Y,Size.X));
            Line(4,TEXT("← → で選び、決定すると室内で位置を調整できます。"));
            Line(5,TEXT("歩いて視点を動かし、↑ ↓ で距離を調整。R で回転、C で色替え。"));
            Line(6,TEXT("左クリックで置く　　右クリックでやめる"),White);
            Line(7,TEXT("片付けるときは、近くで家具の方を向いてください。"));
        }else{
            Line(2,TEXT("正面の建物、または地図のピンから選べます。"));
            Line(3,TEXT("M で地図を開き、建物をクリックして H を押します。"));
            Line(4,TEXT("実際の外壁に扉を設けるため、現地での指定が必要です。"));
            Line(5,TEXT("営業中の店や、室内の広さが足りない場所は選べません。"));
            Line(7,TEXT("玄関は自動で開きます。室内で J を押すと休めます。"),Aqua);
        }
    }else if(Panel==Page::Story&&GM){
        TArray<FString> Content;GM->CampaignLog(Content,K==3?Menu.Archive:-1);
        if(Content.Num()>=2)Heading(Content[0],Content[1]);
        for(int32 J=2;J<Content.Num();++J)Line(J-2,Content[J],J==3?White:J>5?Aqua:Muted);
        if(K==3)D.label(TEXT("←  →     通信をさかのぼる"),ContentX,Floor-30,14,Aqua,0.f,ContentW,false,true);
        else if(Menu.CanReply)D.label(TEXT("選んだ応答は次の章と結末に反映されます"),ContentX,Floor-30,14,Gold,0.f,ContentW,false,true);
    }else if(Panel==Page::Relocate||Panel==Page::Retune){
        const bool Home=Panel==Page::Relocate;
        Heading(TEXT("CONFIRM"),Home?TEXT("マイホームを移しますか？"):TEXT("別の受信地点を探しますか？"));
        Line(0,Home?TEXT("以前の建物から玄関と室内を撤去します。"):TEXT("現在の受信地点を外して、周辺の中継器に合わせます。"),White);
        Line(1,Home?TEXT("置ける家具は同じ配置を保ち、残りは保管します。"):TEXT("これまでの記録と選んだ応答は残ります。"));
        if(Home)Line(3,TEXT("新居が確保できない場合、現在の家はそのままです。"));
    }else if(Panel==Page::Controls){
        Heading(TEXT("INPUT GUIDE"),NRSession::Name(Menu,K==6?0:K));
        NRSession::Guide(D,K==6?0:K,ContentX,Top+122,ContentW);
    }else if(Panel==Page::Settings){
        Heading(TEXT("PREFERENCES"),NRSession::Name(Menu,K));
        Line(0,TEXT("左右キーまたは決定で変更できます。設定は自動で保存されます。"));
        auto DrawSlider=[&](float Value01,const FString& LabelText,Tone A,Tone B){
            const float T=FMath::Clamp(Value01,0.f,1.f);
            D.rrect(ContentX,Top+186+SlideY,ContentW,8.f,4.f,Tone(1.f,1.f,1.f,.14f),8);
            if(T>0.01f)D.rrect(ContentX,Top+186+SlideY,ContentW*T,8.f,4.f,A,8);
            D.disk(ContentX+ContentW*T,Top+190+SlideY,9.f,White,24);
            D.disk(ContentX+ContentW*T,Top+190+SlideY,4.5f,B,16);
            Line(3,LabelText,White);
        };
        if(K==0){
            DrawSlider((Menu.Speed-2.f)/23.f,FString::Printf(TEXT("視点の感度   %d%%"),Menu.Speed*10),Aqua,Aqua);
            Line(5,TEXT("マウス・右スティックで視点を動かす速さを調整します。"));
        }else if(K==1){
            Line(2,Menu.Invert?TEXT("現在: ON（上下を反転）"):TEXT("現在: OFF（標準）"),Menu.Invert?Aqua:White);
            Line(4,TEXT("縦方向のカメラ操作の向きを切り替えます。"));
        }else if(K==2){
            Line(2,Menu.ShowRadar?TEXT("現在: ON（左下に表示）"):TEXT("現在: OFF（非表示）"),Menu.ShowRadar?Safe:Muted);
            Line(4,TEXT("周辺の道路・目的地・追跡車を示すミニマップを切り替えます。"));
        }else if(K==3){
            Line(2,Menu.ShowHeading?TEXT("現在: ON（上部に表示）"):TEXT("現在: OFF（非表示）"),Menu.ShowHeading?Safe:Muted);
            Line(4,TEXT("カメラが向いている方角のバーを表示します。"));
        }else if(K==4){
            Line(2,FString::Printf(TEXT("現在: %s"),*NRSession::Value(Menu,4)),Aqua);
            Line(4,TEXT("最小    操作に必要な表示と出典を残します。"));
            Line(5,TEXT("標準    現在地や行動に合わせて案内します。"));
            Line(6,TEXT("計測    地形や実測データの読み込み情報も表示します。"));
        }else if(K==5){
            DrawSlider(Menu.Volume*0.1f,FString::Printf(TEXT("マスター音量   %d%%"),Menu.Volume*10),Safe,Aqua);
            Line(5,TEXT("UI操作音・銃声・無線キュー・効果音の音量を調整します。"));
        }else if(K==6){
            DrawSlider(Menu.Quality*0.5f,FString::Printf(TEXT("描画品質   %s"),*NRSession::Value(Menu,6)),Gold,Aqua);
            Line(5,TEXT("軽量    Lumen GI を抑え、フレームレートを優先します。"));
            Line(6,TEXT("標準    画質と速度のバランスを取った推奨設定です。"));
            Line(7,TEXT("高      Lumen 反射・高品質シャドウを有効にします。"));
        }else if(K==7){
            Line(2,NRSession::Value(Menu,7),Aqua);
            Line(4,TEXT("\u73fe\u5728\u306e\u30d7\u30ec\u30a4\u30e4\u30fc\u306b\u6700\u65b0\u306e\u8a18\u9332\u30921\u4ef6\u4fdd\u5b58\u3057\u307e\u3059\u3002"));
        }else if(K==8){
            const int32 TotalMin=FMath::FloorToInt(FMath::Fmod(Menu.DisplayHour+24.f,24.f)*60.f+0.001f)%1440;
            DrawSlider(TotalMin/1440.f,FString::Printf(TEXT("ゲーム内時刻   %02d:%02d"),TotalMin/60,TotalMin%60),Gold,Aqua);
            Line(5,TEXT("左右キーで 30 分ずつ変更、決定で 朝 / 昼 / 夕 / 夜 / 深夜 を切替えます。"));
        }else if(K==9){
            Line(2,Menu.TimeFrozen?TEXT("時刻を現在の値で固定中"):TEXT("時刻は通常どおり進行中"),Aqua);
            Line(4,TEXT("太陽の位置や夜景をそのまま保ちたいときに固定できます。"));
        }else if(K==10){
            Line(2,TEXT("カメラ・HUD・音量・描画品質を標準値に戻します。"),Gold);
        }else{
            Line(2,TEXT("ゲームメニューに戻ります。"),Muted);
        }
    }else if(Panel==Page::Data){
        const int32 Pages=FMath::Max(1,(Menu.Credits.Num()+10)/11);
        Heading(FString::Printf(TEXT("DATA  /  %02d  —  %02d"),Menu.DataPage+1,Pages),TEXT("地図・地形・交通の出典"));
        for(int32 J=0;J<11;++J){
            const int32 Index=Menu.DataPage*11+J;
            if(Menu.Credits.IsValidIndex(Index))D.label(Menu.Credits[Index],ContentX,Top+114+J*27,14,Muted,0.f,ContentW,false,false);
        }
        D.label(TEXT("左右キーでページ移動"),ContentX,Floor-28,13,Aqua,0.f,0.f,false,true);
    }else if(Panel==Page::Online){
        const auto Service=NRNetwork::State();
        Heading(TEXT("EPIC ONLINE SERVICES"),Service.SignedIn?TEXT("サインイン中"):TEXT("ローカルプレイ"));
        Line(0,Service.Status,Service.Busy?Gold:White);
        Line(2,TEXT("アカウント連携のみの開発用機能です。"));
        Line(3,TEXT("ワールドの公開や他のプレイヤーへの接続は行いません。"));
        Line(4,TEXT("現在地、マイホーム、通信記録は端末に残ります。"));
        if(Service.Built){
            Line(6,Service.SessionInterface?TEXT("セッション機能を取得済み　参加中のルームなし"):TEXT("アカウント認証には Epic の画面を使います。"),Aqua);
        }else Line(6,TEXT("EOS を有効にした開発用ビルドで利用できます。"));
    }else if(Panel==Page::SignIn){
        const bool Signed=NRNetwork::State().SignedIn;
        Heading(TEXT("EPIC ACCOUNT"),Signed?TEXT("サインアウトしますか？"):TEXT("Epic にサインインしますか？"));
        Line(0,Signed?TEXT("オフラインで引き続き遊べます。"):TEXT("Epic のアカウント認証画面を開きます。"),White);
        Line(2,TEXT("この操作でゲームの世界や位置情報は共有されません。"));
    }else if(Panel==Page::Archive){
        Heading(TEXT("LOCAL SAVE"),TEXT("旅の記録"));
        Line(0,PC?PC->SaveStamp():FString(),White);
        Line(2,TEXT("地面に立っているときに、現在地と装備を保存できます。"));
        Line(3,TEXT("乗り物に乗っている場合は、降りてから操作してください。"));
        Line(4,TEXT("自宅と通信記録は別に自動保存され、ロードしても残ります。"));
        Line(5,TEXT("F5    セーブ         F11    ロード"),Aqua);
    }else if(Caution){
        Heading(TEXT("CONFIRM"),Panel==Page::Quit?TEXT("ゲームを終了しますか？"):Panel==Page::ConfirmLoad?TEXT("記録をロードしますか？"):TEXT("現在の記録を上書きしますか？"));
        Line(0,Panel==Page::ConfirmSave?TEXT("以前の記録は置き換えられます。"):Panel==Page::Quit?TEXT("\u6700\u5f8c\u306e\u5b89\u5168\u306a\u5730\u70b9\u3068\u6240\u6301\u54c1\u3092\u4fdd\u5b58\u3057\u3066\u7d42\u4e86\u3057\u307e\u3059\u3002"):TEXT("\u4fdd\u5b58\u6e08\u307f\u306e\u8a18\u9332\u3092\u8aad\u307f\u8fbc\u307f\u307e\u3059\u3002"),White);
        if(PC)Line(2,PC->SaveStamp());
        D.box(ContentX,Top+238,ContentW,1,Rule);
        Line(5,TEXT("Esc で前の画面に戻れます。"));
    }

    if(Now<Menu.HintTime&&!Menu.Hint.IsEmpty()){
        D.card(Right+14,Floor-54,Span-28,42,8.f,Obsidian,Tone(Gold.R,Gold.G,Gold.B,.55f),false);
        D.label(Menu.Hint,ContentX,Floor-33,16,Gold,0.f,ContentW,false,true);
    }

    // Footer bar with crisp keycap hints
    D.box(X,Bottom-38,Width,1,Rule);
    D.keycap(TEXT("ESC"),X,Bottom-12,20.f,White,0.f);
    D.label(Panel==Page::Root?TEXT("再開"):TEXT("戻る"),X+48,Bottom-12,14,White,0.f,0.f,false,true);
    D.label(TEXT("W / S  選択     ENTER  決定     右クリック  戻る"),X+Width,Bottom-12,13,Muted,1.f,Width-195,false,false);
}

void ANRHUD::DrawWorldLife(ANRGameMode* GM,APawn* Pawn){
    if(!GM||!Pawn||!Canvas)return;
    using namespace NRDash;
    const Paint D(*this,Canvas);
    FString Decor=GM->FurnishingPrompt();
    if(Decor.IsEmpty()||GM->InsideBuilding())Decor=GM->BuildingPrompt();
    const FString Handle=GM->OpeningAction(Cast<ANRCharacter>(Pawn),false);
    if(!Handle.IsEmpty())Decor=Handle;
    if(!Decor.IsEmpty()){
        const float Width=FMath::Min(802.f,float(D.w)*.72f),X=(D.w-Width)*.5f;
        D.card(X,D.h*.66f,Width,38.f,8.f,Obsidian,Tone(Lilac.R,Lilac.G,Lilac.B,.50f),true);
        D.accentBar(X+1,D.h*.66f+6,26.f,Lilac,Aqua,3.f);
        D.label(Decor,D.w*.5f,D.h*.66f+19,15,White,.5f,Width-30,false,true);
    }
    if(Race.running||GM->RoadActions().HasPolice()||GM->CampaignStage()<0||GM->CampaignStage()>=NRLastService::Total)return;
    const auto Prompt=GM->MissionPrompt();if(Prompt.IsEmpty())return;
    FVector2D Geo;FString Name;FVector Point;
    const bool Located=GM->MissionTarget(Geo,Name)&&GM->LocalPosition(Geo,Point);
    const auto V=Located?Point-Pawn->GetActorLocation():FVector::ZeroVector;
    const double Range=V.Size2D()*.01;
    const bool Near=GM->AtReceiver();
    if(!Near&&Menu.Detail==0)return;
    const float W=FMath::Min(394.f,float(D.w)*.40f),TX=(D.w-W)*.5f,TY=Menu.ShowHeading?58.f:20.f;
    const auto Accent=Near?Aqua:Gold;
    D.card(TX,TY,W,34.f,17.f,Obsidian,Tone(Accent.R,Accent.G,Accent.B,.45f),true);
    if(Located){
        const auto* PC=GetOwningPlayerController();
        const double Yaw=PC?PC->GetControlRotation().Yaw:Pawn->GetActorRotation().Yaw;
        const double Angle=FMath::DegreesToRadians(FMath::FindDeltaAngleDegrees(Yaw,V.Rotation().Yaw));
        const FVector2D A(FMath::Sin(Angle),-FMath::Cos(Angle)),B(-A.Y,A.X),Origin(TX+19.,TY+17.);
        D.poly({Origin+A*8.5,Origin-A*5.5+B*4.8,Origin-A*5.5-B*4.8},Accent);
        const auto Distance=Range>=1000.?FString::Printf(TEXT("%.1f km"),Range*.001):FString::Printf(TEXT("%.0f m"),Range);
        D.label(Distance,TX+W-14.f,TY+17.f,13,White,1.f,76,false,true);
    }
    D.label(Prompt,TX+36.f,TY+17.f,14,Accent,0.f,W-118,false,true);
}
