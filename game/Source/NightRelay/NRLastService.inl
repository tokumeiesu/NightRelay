// Fictional voices are kept separate from map labels. Real stops can host a
// reception point, but neither a business nor a transit operator is a character.
namespace NRLastService {
constexpr int32 Total=8;
struct FReel {
    const TCHAR* Title;
    const TCHAR* Time;
    const TCHAR* Task;
    const TCHAR* Voice;
    const TCHAR* Line;
    const TCHAR* Clue;
    const TCHAR* A;
    const TCHAR* B;
    const TCHAR* AfterA;
    const TCHAR* AfterB;
};
inline const FReel& Reel(int32 Index){
    static const FReel Reels[]={
        {TEXT("空席ひとつ"),TEXT("23:46"),TEXT("二度鳴る呼び出し音を拾う"),
         TEXT("配車係・ミナ「こちら夜間中継。最終便、応答を」"),
         TEXT("壊れた無線機が、八年前に死んだ姉の声で喋った。"),
         TEXT("録音の奥に、子供の咳と自分の名前が入っている。"),
         TEXT("本名で応答する"),TEXT("姉の符号で応答する"),
         TEXT("「本当に来たんだね」男の声は震えていた。"),TEXT("「九号か。あの夜の続きをやろう」")},
        {TEXT("回送の乗客"),TEXT("23:53"),TEXT("消えた停留所の送信を探す"),
         TEXT("元運転手・久瀬「空車のはずだよ。帳簿ではな」"),
         TEXT("洪水の夜、一台のバスが回送表示で堤防を渡った。"),
         TEXT("乗客は七人。名前の欄だけ、黒いインクで消してある。"),
         TEXT("運転日報の写しを預かる"),TEXT("乗客の伝言を預かる"),
         TEXT("筆圧の跡を拾う。最後の欄には姉の社員番号。"),TEXT("「住所を言わなくていいって、あの人が言った」")},
        {TEXT("八人目"),TEXT("00:04"),TEXT("古い受信箱の記録を開く"),
         TEXT("整備士・凪「タイヤの沈み方でね、人数が分かった」"),
         TEXT("車載カメラに映らない席が一つ。小さな靴の痕。"),
         TEXT("運賃箱の奥に、赤い糸を結んだ合鍵が残っていた。"),
         TEXT("合鍵を久瀬に見せる"),TEXT("凪と保管庫を開ける"),
         TEXT("久瀬は鍵を返した。「あの子だけは捜すな」"),TEXT("戸棚に毛布と、録音途中のカセットがあった。")},
        {TEXT("十七分の空白"),TEXT("00:17"),TEXT("二本のテープの時刻を合わせる"),
         TEXT("ミナ「橋はもう無理。古い坂へ回って。責任は私が」"),
         TEXT("避難指示より十七分早い。記録では、姉の独断だ。"),
         TEXT("けれど時報の裏に、指令室の責任者の声が重なる。"),
         TEXT("配車の命令を分離する"),TEXT("車内の会話を残す"),
         TEXT("「空車で戻れ。あそこは担当区外だ」"),TEXT("「名前を書けば見つかる。お願い、降ろして」")},
        {TEXT("窓の灯り"),TEXT("00:28"),TEXT("赤い糸を知る人の返事を待つ"),
         TEXT("匿名の声「私、八人目。あなたの姉に救われた」"),
         TEXT("あの夜、親から逃げた子がいた。今は別の名で暮らす。"),
         TEXT("事故調書を覆すには、子供が乗っていた証拠が要る。"),
         TEXT("本人に録音を託す"),TEXT("証言の匿名化を提案する"),
         TEXT("「私が話すまで待って」。受信音が一度だけ鳴った。"),TEXT("「私の言葉が、また誰かの所有物になるの？」")},
        {TEXT("橋を戻る人"),TEXT("00:39"),TEXT("最後の降車連絡を復元する"),
         TEXT("久瀬「全員降りた。そこで俺は、彼女に嘘をついた」"),
         TEXT("逃げ遅れた家族がいると聞き、姉は一人で橋へ戻った。"),
         TEXT("家族はすでに避難済み。連絡を握り潰したのは誰か。"),
         TEXT("久瀬を問い詰める"),TEXT("久瀬の話を最後まで聞く"),
         TEXT("彼は指令票を渡す。「判を押したのは俺だ」"),TEXT("「家族ってのは俺の家族だ。怖くて確認できなかった」")},
        {TEXT("送信待ち"),TEXT("00:51"),TEXT("中継器の電源を戻す"),
         TEXT("凪「これを流せば、ミナの無断運行という話は消える」"),
         TEXT("テープには子供の旧姓がある。音を消すだけでは足りない。"),
         TEXT("姉の肉声か、指令室の記録か。一つしか送れない。"),
         TEXT("指令記録を編集し送る"),TEXT("姉の私信だけを残す"),
         TEXT("時刻と命令だけを残した。人の名は一つもない。"),TEXT("「弟へ。運転、うまくなった？　今度乗せてね」")},
        {TEXT("始発まで"),TEXT("01:03"),TEXT("新しい声で最終便に応える"),
         TEXT("匿名の声「今日が記念日になるかどうかは、私が決める」"),
         TEXT("彼女は、運転士の試験に合格したばかりだと笑った。"),
         TEXT("始発の無線が開く。録音ランプが赤くなる。"),
         TEXT("記録を公の審査に託す"),TEXT("八人目に送信権を渡す"),
         TEXT("机に置いた受信機から、誰かが息を吸う音がした。"),TEXT("差し出した無線機を、彼女は両手で受け取った。")}
    };
    return Reels[FMath::Clamp(Index,0,Total-1)];
}
inline bool Chose(int32 Mask,int32 Chapter){return (Mask&(1<<Chapter))!=0;}
inline void Ending(int32 Mask,TArray<FString>& Lines){
    const bool Consent=!Chose(Mask,4);
    const bool Heard=Chose(Mask,5),Private=Chose(Mask,6);
    const bool Public=!Chose(Mask,7);
    Lines.Add(TEXT("05:12  /  END"));
    if(Public&&!Private&&(!Chose(Mask,1)||!Chose(Mask,3))){
        Lines.Add(TEXT("訂正欄"));
        Lines.Add(TEXT("時刻と指令が一致した。調書の「無断」に二本線が引かれる。"));
        Lines.Add(TEXT("八年かかった訂正は、新聞の片隅に三行だけ載った。"));
    }else if(!Public&&Consent&&Heard){
        Lines.Add(TEXT("始発の声"));
        Lines.Add(TEXT("一か月後、運転席から聞き慣れた声が降ってきた。"));
        Lines.Add(TEXT("「あの日と同じ坂を通ります。今日は、私の名前で」"));
    }else if(!Public){
        Lines.Add(TEXT("白い切符"));
        Lines.Add(TEXT("送信機は戻らなかった。春になり、消印のない封筒が届く。"));
        Lines.Add(TEXT("宛名のない切符が二枚。乗車地には、あの夜の時刻。"));
    }else{
        Lines.Add(TEXT("保留灯"));
        Lines.Add(TEXT("審査の答えは証拠不十分。姉の記録はまだ書き換わらない。"));
        Lines.Add(TEXT("それでも新しい規則ができた。避難に乗客の名簿はいらない。"));
    }
    Lines.Add(Heard?TEXT("久瀬は始発を待っていた。二人でいちばん後ろの席に座る。"):TEXT("久瀬の席は空いている。窓に映る自分が少し姉に似ていた。"));
    Lines.Add(Chose(Mask,2)?TEXT("カセットの余白に、今朝のエンジン音を録った。"):TEXT("赤い糸の合鍵を、運賃箱の横にそっと置いた。"));
    Lines.Add(Chose(Mask,0)?TEXT("「九号、交代します」"):TEXT("今度は、ちゃんと自分の名を名乗れた。"));
}
inline AActor* Receiver(UWorld* W,FVector Place,FRotator Yaw,int32 Stage){
    using namespace NRRetail;
    auto* Box=Root(W,Place,Yaw);if(!Box)return nullptr;
    Box->Tags.AddUnique(TEXT("NRSignalReceiver"));
    NRCoach::FBody B;
    const auto Metal=RGB(0x465357),Ivory=RGB(0xe5dfc5),Dark=RGB(0x162024),Red=RGB(0xb24430);
    B.Part(0.,0.,0.,36.,48.,6.,Metal);B.Part(0.,0.,6.,19.,25.,64.,Dark);
    B.Part(0.,0.,62.,33.,48.,55.,Ivory);B.Part(0.,0.,116.,37.,53.,4.,Metal);
    B.Part(17.,0.,67.,3.,41.,46.,Metal);
    B.Part(19.,0.,95.,2.,36.,13.,Dark);
    for(int32 J=-6;J<=6;++J)B.Part(20.3,J*2.45,98.,.45,.53,J%3==0?7.:3.,RGB(0x88c7b8));
    B.Part(20.8,Stage*3.7-13.,95.,.7,.85,12.,Red);
    for(int32 J=0;J<6;++J)B.Part(19.,-7.,72.+J*3.,2.,18.,1.5,Dark);
    B.Part(20.,11.,76.,4.,9.,9.,Dark);B.Part(22.,11.,78.,2.,6.,6.,Ivory);
    B.Part(-5.,-16.,120.,1.7,1.7,44.,Metal);B.Part(-5.,-16.,161.,2.5,2.5,6.,Red);
    B.Part(0.,0.,119.,14.,14.,5.,RGB(0xffbd65));
    B.Publish(Box)->SetCullDistance(11800.f);
    Light(Box,{12.,0.,130.},FLinearColor(1.f,.46f,.13f),136.f,88.f);
    return Box;
}
}
bool ANRGameMode::AtReceiver()const{return Life&&Life->Present&&Life->Chapter>=0&&Life->Chapter<NRLastService::Total;}
int32 ANRGameMode::CampaignStage()const{return Life?Life->Chapter:-1;}
bool ANRGameMode::MissionTarget(FVector2D& Geo,FString& Hint)const{
    if(!Life||!Life->Marked||Life->Chapter<0||Life->Chapter>=NRLastService::Total)return false;
    Geo=Life->Target;Hint=Life->Site.IsEmpty()?NRLastService::Reel(Life->Chapter).Task:Life->Site;
    return true;
}
FString ANRGameMode::MissionPrompt()const{
    if(!Life||Life->Chapter<0||Life->Chapter>=NRLastService::Total)return {};
    if(!Life->Marked)return TEXT("近くの受信地点を探しています");
    return Life->Present?TEXT("K　受信して返事を選ぶ"):NRLastService::Reel(Life->Chapter).Task;
}
void ANRGameMode::CampaignLog(TArray<FString>& Lines,int32 Stage)const{
    using namespace NRLastService;
    Lines.Reset();const int32 Current=CampaignStage();
    if(Current<0){
        Lines.Add(TEXT("NIGHT RELAY   /   全 8 章"));Lines.Add(TEXT("最終便の周波数"));
        Lines.Add(TEXT("遺品の無線機から、死んだ姉がこちらを呼んでいる。"));
        Lines.Add(TEXT("応答できるのは、かつての中継器が残る場所だけだ。"));
        Lines.Add(TEXT("街を走り、記録をつないで、八年前の最終便を追う。"));
        Lines.Add(TEXT(""));Lines.Add(TEXT("受信地点で降り、徒歩で近づいて K を押してください。"));
        Lines.Add(TEXT("選択肢を決めるたびに通信記録が保存されます。"));return;
    }
    const auto& S=*Life;
    const int32 I=Stage<0?Current:FMath::Min(Stage,Current);
    if(I>=Total){Ending(S.Decisions,Lines);return;}
    const auto& R=Reel(I);
    const bool Available=I<Current||S.Present;
    Lines.Add(FString::Printf(TEXT("REEL   %02d / 08     %s"),I+1,R.Time));Lines.Add(R.Title);
    if(I>0)Lines.Add(Chose(S.Decisions,I-1)?Reel(I-1).AfterB:Reel(I-1).AfterA);
    else Lines.Add(TEXT("周波数を合わせる。雨が屋根を叩く音。"));
    Lines.Add(R.Voice);
    if(Available){
        Lines.Add(R.Line);Lines.Add(R.Clue);
        if(I<Current){
            const bool B=Chose(S.Decisions,I);
            Lines.Add(FString(TEXT("送信済み　"))+(B?R.B:R.A));Lines.Add(B?R.AfterB:R.AfterA);
        }else{
            Lines.Add(FString(TEXT("A　"))+R.A);Lines.Add(FString(TEXT("B　"))+R.B);
        }
    }else{
        Lines.Add(TEXT(""));Lines.Add(R.Task);
        Lines.Add(S.Marked?S.Site:TEXT("現在地周辺を探索しています"));
        Lines.Add(TEXT("徒歩で送信機に近づくと、録音の続きが開きます。"));
    }
}
bool ANRGameMode::LocateChapter(APawn* Pawn,int32 Stage){
    if(!Pawn||!Life||!GroundGameplayReady()||Stage<0||Stage>=NRLastService::Total)return false;
    auto& S=*Life;
    const FVector Origin=Pawn->GetActorLocation();
    const double Now=FPlatformTime::Seconds();
    if(S.SearchBegan<=0.)S.SearchBegan=Now;
    const double Goal[]={12400.,27800.,20400.,35900.,18900.,31800.,23600.,13700.};
    const double Distance=Goal[Stage];const auto Desired=FRotator(0.,Stage*137.+29.,0.).Vector();
    FVector Best=Origin;FString Label;double Score=DBL_MAX;
    int32 Budget=56;
    auto TryPoint=[&](FVector Spot,const FString& Text,double Bonus){
        const auto Delta=Spot-Origin;const double Len=Delta.Size2D();
        if(Len<4900.||Len>51100.||Budget<=0)return;
        const double Cost=FMath::Abs(Len-Distance)+4600.*(1.-(Delta.GetSafeNormal2D()|Desired))-Bonus;
        if(Cost>=Score)return;
        --Budget;
        Spot.Z=GroundHeight(Spot.X,Spot.Y);
        double RoadZ=0.,Dist=0.;
        if(StreetScenery&&StreetScenery->Pavement.Sample(FVector2D(Spot),43.,RoadZ,Dist))return;
        bool Interior=false;double WaterZ=0.;
        if(SwimSurface(Spot,WaterZ,Interior)&&WaterZ>Spot.Z+5.)return;
        if(FMath::Abs(GroundHeight(Spot.X+120.,Spot.Y)-Spot.Z)>50.||FMath::Abs(GroundHeight(Spot.X,Spot.Y+120.)-Spot.Z)>50.)return;
        FCollisionQueryParams Q(SCENE_QUERY_STAT(NRRelayReceiver),true,Pawn);
        const auto Up=FVector::UpVector;
        FHitResult FloorHit;
        if(GetWorld()->LineTraceSingleByChannel(FloorHit,Spot+Up*216.,Spot-Up*128.,ECC_Visibility,Q)){
            if(FloorHit.ImpactNormal.Z<.78||FMath::Abs(FloorHit.ImpactPoint.Z-Spot.Z)>55.)return;
            Spot.Z=FloorHit.ImpactPoint.Z;
        }
        if(GetWorld()->OverlapBlockingTestByChannel(Spot+Up*115.,FQuat::Identity,ECC_Pawn,FCollisionShape::MakeCapsule(58.,84.),Q))return;
        if(CityStudio){
            const auto K=FCityStudio::At(FVector2D(Spot));
            for(int DX=-1;DX<=1;++DX)for(int DY=-1;DY<=1;++DY){
                const auto* B=CityStudio->Blocks.Find(K+FIntPoint(DX,DY));if(!B)continue;
                for(const auto& H:B->Rows){
                    if((FVector2D(Spot)-H.Center).Size()>H.Radius+95.)continue;
                    bool In=false;
                    for(int32 I=0;I<H.Base.Num();++I){
                        const auto A=H.Base[I],C=H.Base[(I+1)%H.Base.Num()];
                        if((A.Y>Spot.Y)!=(C.Y>Spot.Y)&&Spot.X<(C.X-A.X)*(Spot.Y-A.Y)/(C.Y-A.Y)+A.X)In=!In;
                        if(FVector::Dist2D(Spot,FMath::Lerp(A,C,NRStreets::TAlong(FVector2D(Spot),FVector2D(A),FVector2D(C))))<84.)return;
                    }
                    if(In)return;
                }
            }
        }
        Score=Cost;Best=Spot;Label=Text;
    };
    // Actual mapped transit stops get preference. A marker identifies the
    // neighbourhood and does not impersonate any real carrier.
    for(const auto& Mark:TransitRuntime.Markers){
        if(Mark.Mode!=TEXT("stop")&&Mark.Mode!=TEXT("bus")&&Mark.Mode!=TEXT("rail"))continue;
        FVector Point;if(!LocalPosition(Mark.Geo,Point))continue;
        const auto Dir=(Point-Origin).GetSafeNormal2D();
        const auto Side=FVector::CrossProduct(FVector::UpVector,Dir);
        const FString Title=Mark.Name.IsEmpty()?TEXT("停留所の近く"):Mark.Name.Left(29)+TEXT(" 付近");
        for(double Sign:{-1.,1.})TryPoint(Point+Side*255.*Sign,Title,Stage==1||Stage==7?19600.:6900.);
        if(Budget<=35)break;
    }
    TArray<FNRMapStroke> Roads;MiniRoads(Origin,45800.,Roads);
    for(const auto& Stroke:Roads){
        const FVector4& Edge=Stroke.Line;
        if(Budget<8)break;
        const auto A=Origin+FVector(-Edge.Y,Edge.X,0.),B=Origin+FVector(-Edge.W,Edge.Z,0.);
        if(FVector::Dist2D(A,B)<450.)continue;
        const auto Dir=(B-A).GetSafeNormal2D(),Side=FVector::CrossProduct(FVector::UpVector,Dir);
        for(double Sign:{-1.,1.}){
            double Width=460.;
            const FVector Mid=FMath::Lerp(A,B,.5);
            if(StreetScenery)for(;Width<1510.;Width+=150.){
                double Z=0.,D=0.;
                if(!StreetScenery->Pavement.Sample(FVector2D(Mid+Side*Width*Sign),88.,Z,D))break;
            }
            if(Width<1510.)TryPoint(Mid+Side*Width*Sign,TEXT("道路沿いの受信箱"),0.);
        }
    }
    if(Score==DBL_MAX&&Now-S.SearchBegan>=2.0){
        Budget=20;
        for(int32 I=0;I<20;++I){
            const auto Offset=FRotator(0.,I*137.5+Stage*31.,0.).Vector()*(7200.+580.*(I%6));
            TryPoint(Origin+Offset,TEXT("野外中継点"),0.);
        }
    }
    if(Score==DBL_MAX)return false;
    S.Target=GeographicPosition(Best);S.Site=Label;S.Marked=true;S.Present=false;
    S.SearchBegan=0.;SaveWorldLife();return true;
}
bool ANRGameMode::CampaignAction(APlayerController* PC,int32 Choice){
    LoadWorldLife();
    if(!PC||!PC->GetPawn()||!GroundGameplayReady())return false;
    auto& S=*Life;
    if(S.Chapter<0){
        if(Choice!=-1)return false;
        S.Chapter=0;S.Decisions=0;
    }else if(S.Chapter>=NRLastService::Total)return false;
    else if(Choice==-2){
        // Tuning a different receiver keeps every previous decision.
        if(S.Present)return false;
    }else{
        if((Choice!=0&&Choice!=1)||!S.Marked||!S.Present||!Cast<ANRCharacter>(PC->GetPawn())||
            FVector::Dist(PC->GetPawn()->GetActorLocation(),S.MarkerPosition)>660.)return false;
        if(Choice==1)S.Decisions|=(1<<S.Chapter);
        S.Say(Choice?NRLastService::Reel(S.Chapter).AfterB:NRLastService::Reel(S.Chapter).AfterA);
        ++S.Chapter;
    }
    if(auto* A=S.Signal.Get())A->Destroy();
    S.Signal.Reset();S.Present=S.Marked=false;S.Site.Reset();S.SearchAt=S.SearchBegan=0.;
    if(!LocateChapter(PC->GetPawn(),S.Chapter))SaveWorldLife();
    return true;
}
void ANRGameMode::TickSignals(APawn* Pawn){
    auto& S=*Life;
    if(S.Chapter<0||S.Chapter>=NRLastService::Total)return;
    const double Now=FPlatformTime::Seconds();
    if(!S.Marked){
        if(Now>=S.SearchAt){S.SearchAt=Now+1.2;LocateChapter(Pawn,S.Chapter);}
        return;
    }
    FVector Site;const auto Here=Pawn->GetActorLocation();
    S.Present=false;
    if(!GroundGameplayReady()||!LocalPosition(S.Target,Site)||FVector::DistSquared2D(Here,Site)>FMath::Square(10300.)){
        if(auto* A=S.Signal.Get())A->Destroy();S.Signal.Reset();return;
    }
    if(auto* A=S.Signal.Get())if(FVector::Dist2D(A->GetActorLocation(),Site)>75.){A->Destroy();S.Signal.Reset();}
    if(!S.Signal.IsValid()){
        Site.Z=GroundHeight(Site.X,Site.Y);
        FHitResult Hit;
        FCollisionQueryParams Q(SCENE_QUERY_STAT(NRRelayGround),true,Pawn);
        if(GetWorld()->LineTraceSingleByChannel(Hit,Site+FVector(0.,0.,130.),Site-FVector(0.,0.,100.),ECC_Visibility,Q)&&
            Hit.ImpactNormal.Z>.73&&FMath::Abs(Hit.ImpactPoint.Z-Site.Z)<60.)Site.Z=Hit.ImpactPoint.Z;
        S.MarkerPosition=Site;
        S.Signal=NRLastService::Receiver(GetWorld(),Site,(Here-Site).GetSafeNormal2D().Rotation(),S.Chapter);
    }
    S.Present=Cast<ANRCharacter>(Pawn)&&!TransitScene.IsRiding()&&FVector::Dist(Here,S.MarkerPosition)<657.&&
        FMath::Abs(Here.Z-S.MarkerPosition.Z)<305.;
}
