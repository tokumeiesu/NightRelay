// Equipment stays in the live world. One action path serves the wheel,
// physical shortcuts, touch targets and the two inventory trays.
bool ANRHUD::LoadoutKey(FKey Key,bool Repeat){
    if(!bEquipmentOpen)return false;
    if(Key==EKeys::Tab||Key==EKeys::Gamepad_FaceButton_Right||Key==EKeys::RightMouseButton){
        if(!Repeat)ToggleEquipment();return true;
    }
    if(Key==EKeys::M||Key==EKeys::Gamepad_Special_Left){
        if(!Repeat){ToggleEquipment();ToggleMap();}return true;
    }
    if(Key==EKeys::LeftMouseButton){
        if(!Repeat)MapClick();return true;
    }
    if(Key==EKeys::PageUp||Key==EKeys::Gamepad_LeftShoulder||Key==EKeys::PageDown||Key==EKeys::Gamepad_RightShoulder){
        ChooseSector((Key==EKeys::PageUp||Key==EKeys::Gamepad_LeftShoulder)?11:12);return true;
    }
    const bool Back=Key==EKeys::Up||Key==EKeys::Left||Key==EKeys::Gamepad_DPad_Left||
        Key==EKeys::Gamepad_DPad_Up||Key==EKeys::MouseScrollUp;
    const bool Next=Key==EKeys::Down||Key==EKeys::Right||Key==EKeys::Gamepad_DPad_Right||
        Key==EKeys::Gamepad_DPad_Down||Key==EKeys::MouseScrollDown;
    if(Back||Next){
        LoadoutFocus=(LoadoutFocus+11+(Next?1:-1))%11;GearNoticeUntil=0.;
        return true;
    }
    int32 Action=INDEX_NONE;
    if(Key==EKeys::Enter||Key==EKeys::SpaceBar||Key==EKeys::Gamepad_FaceButton_Bottom)Action=LoadoutFocus;
    else if(Key==EKeys::One)Action=5;
    else if(Key==EKeys::Two)Action=1;
    else if(Key==EKeys::Three)Action=8;
    else if(Key==EKeys::Four)Action=9;
    else if(Key==EKeys::Five)Action=10;
    else if(Key==EKeys::C)Action=2;
    else if(Key==EKeys::T)Action=4;
    else if(Key==EKeys::H)Action=3;
    else if(Key==EKeys::Six||Key==EKeys::Gamepad_FaceButton_Top)Action=6;
    else if(Key==EKeys::Seven||Key==EKeys::Gamepad_FaceButton_Left)Action=7;
    else if(Key==EKeys::B)Action=13;
    if(Action<0)return false;
    if(!Repeat)ChooseSector(Action);
    return true;
}
void ANRHUD::ChooseSector(int32 Slot){
    auto* C=Cast<ANRCharacter>(GetOwningPawn());
    if(!C||!bEquipmentOpen||Slot<0)return;
    if(Slot<=10)LoadoutFocus=Slot;
    GearNoticeUntil=0.;
    const auto Note=[&](const TCHAR* Text){
        GearNotice=Text;GearNoticeUntil=FPlatformTime::Seconds()+2.1;
    };
    if(Slot==11||Slot==12){
        auto* WorldMode=GetWorld()->GetAuthGameMode<ANRGameMode>();
        if(!WorldMode)return;
        const int32 Pages=FMath::Max(1,(WorldMode->ReadBag(*C).Goods.Num()+4)/5);
        BagSheet=(BagSheet+Pages+(Slot==11?-1:1))%Pages;
        return;
    }
    if(C->Gear().health<=0.||C->IsTransitManaged()){Note(TEXT("今は使用できません"));return;}
    if(C->InWater()&&(Slot==0||Slot==4||(Slot>=8&&Slot<=10))){Note(TEXT("陸上で装備してください"));return;}
    switch(Slot){
        case 0:if(C->Gear().equipped==2)C->CycleLoadout();else C->Equip(2);break;
        case 1:C->Equip(1);break;
        case 2:C->CycleOutfit();break;
        case 3:{
            const int32 Before=C->Gear().medkits;C->UseMedkit();
            Note(Before!=C->Gear().medkits?TEXT("救急キットで回復しました"):Before?TEXT("体力は満タンです"):TEXT("救急キットがありません"));
            break;
        }
        case 4:C->ReloadGear();Note(C->ReloadTime()>0.?TEXT("装填中"):C->Gear().equipped==2?
            TEXT("装填は不要か、予備弾がありません"):TEXT("武器を装備してください"));break;
        case 5:C->Equip(0);break;
        case 6:case 7:case 13:{
            const int32 Used=C->UseSupply(Slot==6?1:Slot==7?2:0);
            Note(Used==1?TEXT("食事で体力が回復しました"):Used==2?TEXT("飲み物でスタミナが回復しました"):
                Slot==6&&!C->MealCount()?TEXT("食事を持っていません"):Slot==7&&!C->DrinkCount()?TEXT("飲み物を持っていません"):
                TEXT("今は使える補給品がありません"));
            break;
        }
        case 8:case 9:case 10:C->GearWeapon(Slot-8);break;
    }
}

void ANRHUD::DrawLoadout(ANRCharacter* C){
    using namespace NRDash;
    const Paint D(*this,Canvas);
    float MX=0,MY=0;
    auto* PC=GetOwningPlayerController();
    int Hover=INDEX_NONE;
    if(PC&&PC->GetMousePosition(MX,MY)){
        Hover=D.layout.equipmentHit(MX,MY);
        if(!LoadoutPointer.Equals(FVector2D(MX,MY),.5)){
            LoadoutPointer={MX,MY};
            if(Hover>=0&&Hover<=10)LoadoutFocus=Hover;
        }
    }
    const auto& Gear=C->Gear();
    const auto& State=C->CombatState();
    const int32 Equipped=Gear.equipped==2?0:Gear.equipped==1?1:5;
    const int32 Focus=LoadoutFocus<6?LoadoutFocus:LoadoutFocus>7?0:Equipped;
    const float X=D.w*.5f,Y=D.h*.5f;
    const float Gutter=NRDash::Layout::Gutter,Tray=NRDash::Layout::Tray;
    const float Left=X-Gutter-Tray,Right=X+Gutter;
    const Tone SelectedFill(.13f,.055f,.11f,.95f);
    const Tone SectorBase(.018f,.022f,.040f,.93f);
    const Tone RowFill(.042f,.050f,.084f,.90f);
    const Tone Rule(1.f,1.f,1.f,.10f);

    // Subtle GTA 6 sunset-to-obsidian radial scrim
    D.vgrad(0,0,D.w,D.h,Tone(.035f,.014f,.045f,.76f),Tone(.005f,.010f,.022f,.84f));
    D.hgrad(0,0,D.w,D.h,Tone(.10f,.02f,.06f,.16f),Tone(.01f,.05f,.08f,.16f));

    D.label(TEXT("N I G H T    R E L A Y"),X,Y-292,12,Rose,.5f,0.f,false,true);
    D.label(TEXT("装備と持ち物"),X,Y-264,28,White,.5f,0.f,true,true);

    const TCHAR* Names[]={TEXT("ピストル"),TEXT("カービン"),TEXT("ショットガン")};
    const TCHAR* Items[]={Names[C->ActiveGun()],TEXT("ライト"),TEXT("着替え"),TEXT("救急キット"),TEXT("リロード"),TEXT("素手")};
    const TCHAR* Keys[]={TEXT("3/4/5"),TEXT("2"),TEXT("C"),TEXT("H"),TEXT("T"),TEXT("1")};

    // Smooth batched annular wheel (6 wedges -> 1 draw call per layer instead of 192 polys)
    D.disk(X,Y,234,Tone(.0f,.0f,.0f,.38f),64);
    for(int32 I=0;I<6;++I){
        const float Angle=float(PI*I/3.);
        const auto V=[&](double Arc,double Radius){return FVector2D(X+Radius*std::sin(Angle+Arc),Y-Radius*std::cos(Angle+Arc));};
        const bool Marked=I==LoadoutFocus;
        const bool Active=(I==Equipped);
        const float A0=Angle-.505f,A1=Angle+.505f;
        D.arcRing(X,Y,108.f,226.f,A0,A1,Marked?SelectedFill:SectorBase,32);
        if(Active||Marked){
            const Tone Rim=Marked?Aqua:Safe;
            D.arcRing(X,Y,220.f,226.f,A0,A1,Rim,32);
        }else{
            D.arcRing(X,Y,224.5f,226.f,A0,A1,Tone(1.f,1.f,1.f,.12f),24);
        }
        D.arcRing(X,Y,108.f,109.5f,A0,A1,Marked?Tone(Aqua.R,Aqua.G,Aqua.B,.55f):Tone(1.f,1.f,1.f,.12f),24);
        const auto Mid=V(0,166);
        D.icon(I,Mid.X,Mid.Y-18,1.26f,Marked?Aqua:Active?Safe:White);
        D.label(Items[I],Mid.X,Mid.Y+13,15,Marked?White:Active?Safe:White,.5f,106,true,Marked||Active);
        D.keycap(Keys[I],Mid.X,Mid.Y+36,17.f,Marked?Aqua:Active?Safe:Muted,.5f);
    }

    // Center hub glass disk with crisp single-batch ring
    D.disk(X,Y,102,Tone(.008f,.011f,.022f,.97f),48);
    D.ring(X,Y,99.f,Tone(1.f,1.f,1.f,.16f),1.2f,64);
    const bool Quick=LoadoutFocus>=6;
    const int32 Weapon=LoadoutFocus>=8?LoadoutFocus-8:C->ActiveGun();
    const auto& Ammo=LoadoutFocus>=8?C->MagazineAt(Weapon):State;
    const bool Wearing=Quick?(LoadoutFocus>=8&&Weapon==C->ActiveGun()&&Equipped==0):Focus==Equipped;
    D.pill(Wearing?TEXT("装備中"):TEXT("選択中"),X,Y-36,18.f,
           Wearing?Tone(Aqua.R,Aqua.G,Aqua.B,.22f):Tone(Rose.R,Rose.G,Rose.B,.22f),
           Wearing?Aqua:Rose,.5f,10.f,true);
    D.label(!Quick?Items[Focus]:LoadoutFocus==6?TEXT("食事"):LoadoutFocus==7?TEXT("飲み物"):Names[Weapon],
            X,Y-4,22,White,.5f,168,true,true);
    FString Info;
    if(LoadoutFocus==6||LoadoutFocus==7)Info=LoadoutFocus==6?TEXT("体力  +25"):TEXT("スタミナ  +55");
    else switch(Focus){
        case 4:if(Gear.equipped!=2){Info=TEXT("武器が必要です");break;} [[fallthrough]];
        case 0:Info=FString::Printf(TEXT("%d  /  %d"),Ammo.ammo,Ammo.reserve);break;
        case 1:Info=Gear.torch?TEXT("点灯中"):TEXT("消灯中");break;
        case 2:Info=FString::Printf(TEXT("%02d  /  04"),C->Outfit()+1);break;
        case 3:Info=FString::Printf(TEXT("× %d   HP %.0f"),Gear.medkits,Gear.health);break;
        default:Info=TEXT("装備解除");break;
    }
    D.label(Info,X,Y+28,15,Muted,.5f,156,false,false);

    // Side inventory trays
    for(float U:{Left,Right}){
        D.card(U-10,Y-217,Tray+20,444,10.f,Card,Border,true);
        D.box(U,Y-167,Tray,1,Rule);
    }
    D.label(TEXT("武器"),Left+9,Y-191,19,White,0.f,0.f,false,true);
    D.label(TEXT("装填  /  予備"),Left+Tray-10,Y-191,12,Muted,1.f,0.f,false,false);

    auto Button=[&](float U,float Top,float Height,int32 I,const FString& Title,const FString& Action,const FString& Count,bool On){
        const bool Marked=I==LoadoutFocus;
        D.rrect(U,Top,Tray,Height,6.f,Marked?SelectedFill:RowFill,5);
        D.rframe(U,Top,Tray,Height,6.f,Marked?Tone(Rose.R,Rose.G,Rose.B,.65f):On?Tone(Aqua.R,Aqua.G,Aqua.B,.50f):Rule,1.f,5);
        if(Marked||On)D.accentBar(U,Top+6,Height-12,Marked?Rose:Aqua,Marked?Gold:Aqua,3.f);
        D.keycap(Action,U+25,Top+Height*.5f,22.f,Marked?Rose:On?Aqua:White,.5f);
        D.label(Title,U+49,Top+Height*.5f,16,On?Aqua:White,0.f,143,false,Marked||On);
        D.label(Count,U+Tray-14,Top+Height*.5f,14,Marked?White:Muted,1.f,97,false,Marked);
    };
    for(int32 I=0;I<3;++I){
        const auto& R=C->MagazineAt(I);
        Button(Left,Y-145+I*63,58,8+I,Names[I],FString::FromInt(3+I),
            FString::Printf(TEXT("%d  /  %d"),R.ammo,R.reserve),Equipped==0&&C->ActiveGun()==I);
    }
    auto Meter=[&](float V,const TCHAR* Title,double Value,FLinearColor Tint,FLinearColor TintEnd){
        D.label(Title,Left+12,V,14,Muted,0.f,0.f,false,true);
        D.label(FString::Printf(TEXT("%.0f / 100"),Value),Left+Tray-14,V,14,White,1.f,0.f,false,true);
        D.rrect(Left+12,V+16,Tray-26,7,3.5f,Tone(1.f,1.f,1.f,.10f),4);
        const float WFill=(Tray-26)*float(FMath::Clamp(Value*.01,0.,1.));
        if(WFill>2.f)D.hgrad(Left+12,V+16,WFill,7,Tint,TintEnd);
    };
    Meter(Y+83,TEXT("体力"),Gear.health,Gear.health<30.?Danger:Safe,Gear.health<30.?Gold:Aqua);
    Meter(Y+146,TEXT("スタミナ"),C->GetStamina(),Aqua,Lilac);

    FNRShopLedger Bag;
    if(auto* Mode=GetWorld()->GetAuthGameMode<ANRGameMode>())Bag=Mode->ReadBag(*C);
    D.label(TEXT("持ち物"),Right+9,Y-191,19,White,0.f,0.f,false,true);
    D.label(FString::Printf(TEXT("%d CR"),Bag.Credits),Right+Tray-10,Y-191,18,Gold,1.f,0.f,false,true);
    Button(Right,Y-145,52,6,TEXT("食事"),TEXT("6"),FString::Printf(TEXT("%d  /  9"),Bag.Meals),false);
    Button(Right,Y-88,52,7,TEXT("飲み物"),TEXT("7"),FString::Printf(TEXT("%d  /  9"),Bag.Drinks),false);
    D.label(TEXT("購入した品物"),Right+10,Y-5,13,Muted,0.f,0.f,false,true);
    TArray<FString> Sorted;Bag.Goods.GetKeys(Sorted);Sorted.Sort();
    const int32 Pages=FMath::Max(1,(Sorted.Num()+4)/5);
    BagSheet=FMath::Clamp(BagSheet,0,Pages-1);
    for(int32 I=0;I<5&&Sorted.IsValidIndex(BagSheet*5+I);++I){
        const auto& Item=Sorted[BagSheet*5+I];const float V=Y+28+I*31;
        D.box(Right+10,V-16,Tray-20,1,Rule);
        D.label(Item,Right+12,V,15,White,0.f,Tray-93,false,false);
        D.label(FString::Printf(TEXT("× %d"),Bag.Goods.FindRef(Item)),Right+Tray-14,V,14,Aqua,1.f,0.f,false,true);
    }
    if(Sorted.IsEmpty())D.label(TEXT("店で購入した品物がここに並びます"),Right+Tray*.5f,Y+82,13,Muted,.5f,Tray-23,false,false);
    if(Pages>1){
        D.label(TEXT("‹ 前へ"),Right+11,Y+199,14,Hover==11?Aqua:Muted,0.f,0.f,false,Hover==11);
        D.label(FString::Printf(TEXT("%d / %d"),BagSheet+1,Pages),Right+Tray*.5f,Y+199,14,White,.5f,0.f,false,true);
        D.label(TEXT("次へ ›"),Right+Tray-11,Y+199,14,Hover==12?Aqua:Muted,1.f,0.f,false,Hover==12);
    }
    if(GearNoticeUntil>FPlatformTime::Seconds()){
        D.pill(GearNotice,X,Y+256,28.f,Tone(Gold.R,Gold.G,Gold.B,.18f),Gold,.5f,16.f,true);
    }
    D.label(TEXT("方向キー  選択　　  決定 / クリック  装備・使用　　  Tab / 右クリック  閉じる"),X,Y+294,14,Muted,.5f,1120,true,false);
}
