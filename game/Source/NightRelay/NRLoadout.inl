// Two independent panels share the same cursor lock and input gate.
// Tab's sectors always index NRAction::Guns. Equipment and inventory
// keyboard shortcuts cannot be mistaken for a weapon selection.
void ANRHUD::ToggleInventory(){
    if(bMapOpen||!Cast<ANRCharacter>(GetOwningPawn()))return;
    if(bEquipmentOpen&&bInventoryPanel){ToggleEquipment();return;}
    if(!bEquipmentOpen)ToggleEquipment();
    if(!bEquipmentOpen)return;
    bInventoryPanel=true;LoadoutFocus=0;GearNoticeUntil=0.;
}
bool ANRHUD::LoadoutKey(FKey Key,bool Repeat){
    if(!bEquipmentOpen)return false;
    if(Key==EKeys::RightMouseButton||Key==EKeys::Escape||Key==EKeys::Gamepad_FaceButton_Right){
        if(!Repeat)ToggleEquipment();return true;
    }
    if(Key==EKeys::I||Key==EKeys::Gamepad_FaceButton_Top){
        if(!Repeat)ToggleInventory();return true;
    }
    if(Key==EKeys::Tab||Key==EKeys::Gamepad_FaceButton_Left){
        if(!Repeat){
            if(!bInventoryPanel)ToggleEquipment();
            else if(auto* C=Cast<ANRCharacter>(GetOwningPawn())){bInventoryPanel=false;LoadoutFocus=C->ActiveGun();GearNoticeUntil=0.;}
        }
        return true;
    }
    if(Key==EKeys::M||Key==EKeys::Gamepad_Special_Left){
        if(!Repeat){ToggleEquipment();ToggleMap();}return true;
    }
    if(Key==EKeys::LeftMouseButton){if(!Repeat)MapClick();return true;}
    if(bInventoryPanel&&(Key==EKeys::PageUp||Key==EKeys::Gamepad_LeftShoulder||Key==EKeys::PageDown||Key==EKeys::Gamepad_RightShoulder)){
        ChooseSector((Key==EKeys::PageUp||Key==EKeys::Gamepad_LeftShoulder)?6:7);return true;
    }
    const bool Back=Key==EKeys::Up||Key==EKeys::Left||Key==EKeys::Gamepad_DPad_Left||Key==EKeys::Gamepad_DPad_Up||
        Key==EKeys::MouseScrollUp||Key==EKeys::Gamepad_LeftShoulder;
    const bool Next=Key==EKeys::Down||Key==EKeys::Right||Key==EKeys::Gamepad_DPad_Right||Key==EKeys::Gamepad_DPad_Down||
        Key==EKeys::MouseScrollDown||Key==EKeys::Gamepad_RightShoulder;
    if(Back||Next){LoadoutFocus=(LoadoutFocus+(Next?1:5))%6;GearNoticeUntil=0.;return true;}
    if(Repeat)return true;
    if(Key==EKeys::Enter||Key==EKeys::SpaceBar||Key==EKeys::Gamepad_FaceButton_Bottom){ChooseSector(LoadoutFocus);return true;}
    const FKey Weapons[]={EKeys::Three,EKeys::Four,EKeys::Five,EKeys::Six,EKeys::Seven,EKeys::Eight};
    for(int I=0;I<6;++I)if(Weapons[I]==Key){bInventoryPanel=false;ChooseSector(I);return true;}
    if(bInventoryPanel){
        const FKey Items[]={EKeys::One,EKeys::Two,EKeys::C,EKeys::H,EKeys::J,EKeys::K,EKeys::B};
        for(int I=0;I<7;++I)if(Items[I]==Key){ChooseSector(I==6?8:I);return true;}
    }
    return true;
}
void ANRHUD::ChooseSector(int32 Slot){
    auto* C=Cast<ANRCharacter>(GetOwningPawn());
    if(!C||!bEquipmentOpen||Slot<0)return;
    const auto Note=[&](const TCHAR* Text){GearNotice=Text;GearNoticeUntil=FPlatformTime::Seconds()+1.8;};
    if(C->Gear().health<=0||C->IsTransitManaged()){Note(TEXT("今は使用できません"));return;}
    if(!bInventoryPanel){
        if(Slot>=int32(NRAction::WeaponCount))return;
        if(C->InWater()){Note(TEXT("陸上で装備してください"));return;}
        C->GearWeapon(Slot);ToggleEquipment();return;
    }
    if(Slot<6)LoadoutFocus=Slot;
    switch(Slot){
    case 0:case 1:
        if(C->InWater()&&Slot==1){Note(TEXT("陸上で使用してください"));return;}
        C->Equip(Slot);ToggleEquipment();break;
    case 2:C->CycleOutfit();Note(TEXT("着替えました"));break;
    case 3:{
        const auto Old=C->Gear().medkits;C->UseMedkit();
        Note(Old!=C->Gear().medkits?TEXT("救急キットで回復しました"):Old?TEXT("体力は満タンです"):TEXT("救急キットがありません"));break;
    }
    case 4:case 5:case 8:{
        const auto Used=C->UseSupply(Slot==4?1:Slot==5?2:0);
        Note(Used==1?TEXT("食事で体力が回復しました"):Used==2?TEXT("飲み物でスタミナが回復しました"):
             Slot==4&&!C->MealCount()?TEXT("食事を持っていません"):Slot==5&&!C->DrinkCount()?TEXT("飲み物を持っていません"):
             TEXT("今は使える補給品がありません"));break;
    }
    case 6:case 7:
        if(auto* GM=GetWorld()->GetAuthGameMode<ANRGameMode>()){
            const int32 Pages=FMath::Max(1,(GM->ReadBag(*C).Goods.Num()+4)/5);
            BagSheet=(BagSheet+Pages+(Slot==6?-1:1))%Pages;
        }
        break;
    default:break;
    }
}

void ANRHUD::DrawLoadout(ANRCharacter* C){
    using namespace NRDash;
    const Paint D(*this,Canvas);
    const float X=D.w*.5f,Y=D.h*.5f;
    auto* PC=GetOwningPlayerController();float MX=0,MY=0;
    int32 Hover=INDEX_NONE;
    if(PC&&PC->GetMousePosition(MX,MY)){
        Hover=D.layout.equipmentHit(MX,MY,bInventoryPanel);
        if(!LoadoutPointer.Equals(FVector2D(MX,MY),.5)){
            LoadoutPointer={MX,MY};if(Hover>=0&&Hover<6)LoadoutFocus=Hover;
        }
    }
    const auto& Gear=C->Gear();
    const int32 Focus=FMath::Clamp(LoadoutFocus,0,5);
    const Tone Fog(.01f,.017f,.026f,.89f),Rule(.75f,.89f,.94f,.22f),Deep(.017f,.031f,.049f,.93f);
    D.vgrad(0,0,D.w,D.h,Tone(.004f,.011f,.024f,.49f),Tone(.002f,.009f,.015f,.67f));
    if(!bInventoryPanel){
        const bool Blade=NRAction::Blade(Focus);
        D.label(TEXT("W E A P O N S"),X,Y-297,12,Aqua,.5f,0,false,true);
        D.label(TEXT("武器を選択"),X,Y-267,24,White,.5f,0,false,true);
        D.disk(X,Y,232,Tone(.006f,.014f,.022f,.39f),64);
        D.ring(X,Y,233,Rule,1,64);
        for(int32 I=0;I<6;++I){
            const auto& Mag=C->MagazineAt(I);
            const bool Marked=I==Focus,Active=Gear.equipped==2&&I==C->ActiveGun();
            const float Angle=float(PI*I/3.),L=Angle-.507f,R=Angle+.507f;
            auto At=[&](float Radius){return FVector2D(X+FMath::Sin(Angle)*Radius,Y-FMath::Cos(Angle)*Radius);};
            D.arcRing(X,Y,108,226,L,R,Marked?Tone(.042f,.28f,.31f,.94f):Fog,24);
            D.arcRing(X,Y,Marked?221.f:224.f,226,L,R,Marked?Aqua:Active?Gold:Rule,24);
            if(Marked)D.arcRing(X,Y,108,110,L,R,Aqua,24);
            const auto Mid=At(164.f),Number=At(207.f);
            NRWeaponGlyph::Draw(D,I,Mid.X,Mid.Y-8,I==0?.98f:I==3?.92f:.77f,Marked?White:Active?Gold:Tone(.68f,.78f,.82f));
            if(NRAction::Blade(I))D.label(NRCombat::Label(I),Mid.X,Mid.Y+17,12,Marked?White:Muted,.5f,92,false,true);
            else D.label(FString::Printf(TEXT("%02d  /  %02d"),Mag.ammo,Mag.reserve),Mid.X,Mid.Y+17,13,
                Mag.ammo?Marked?White:Muted:Danger,.5f,91,false,true);
            D.disk(Number.X,Number.Y,10,Marked?Aqua:Active?Gold:CardRaised,16);
            D.label(FString::FromInt(I+3),Number.X,Number.Y,11,Active||Marked?Black:White,.5f,0,false,true);
        }
        D.disk(X,Y,102,Deep,64);D.ring(X,Y,99,Rule,1,64);
        D.label(NRCombat::Name(Focus),X,Y-60,11,Aqua,.5f,141,false,true);
        NRWeaponGlyph::Draw(D,Focus,X,Y-25,1.24f,White);
        D.label(NRCombat::Label(Focus),X,Y+14,22,White,.5f,156,true,true);
        const TCHAR* Mode[]={TEXT("セミオート"),TEXT("フルオート"),TEXT("ポンプアクション"),TEXT("ボルトアクション"),TEXT("連撃・跳躍斬り"),TEXT("連撃・ガード")};
        D.label(Mode[Focus],X,Y+42,12,Muted,.5f,163,false,false);
        D.label(Gear.equipped==2&&Focus==C->ActiveGun()?TEXT("装備中"):Blade?TEXT("近接"):TEXT("射撃"),X,Y+66,12,Gold,.5f,113,false,true);
        D.label(Blade?TEXT("左ボタン  攻撃・長押しで連撃　　 右ボタン  ガード"):
            Focus==3?TEXT("右ボタン長押し  スコープ　　 ホイール  倍率　　 左ボタン  射撃"):
            TEXT("右ボタン  狙う　　 左ボタン  射撃　　 Ctrl  遮蔽物に隠れる　　 T  装填"),
            X,Y+263,14,White,.5f,900,true,false);
        D.label(TEXT("ホイール・方向キー  選択　　 クリック・Enter  装備　　 Tab  閉じる"),X,Y+302,13,Muted,.5f,910,true,false);
    }else{
        const float Gap=Layout::Gutter,Width=Layout::Tray,Left=X-Gap-Width,Right=X+Gap;
        FNRShopLedger Bag;if(auto* GM=GetWorld()->GetAuthGameMode<ANRGameMode>())Bag=GM->ReadBag(*C);
        D.label(TEXT("I N V E N T O R Y"),Left,Y-275,12,Aqua,0,0,false,true);
        D.label(TEXT("持ち物"),Left,Y-238,31,White,0,0,true,true);
        D.label(FString::Printf(TEXT("%d  CR"),Bag.Credits),Right+Width,Y-238,23,Gold,1,0,false,true);
        D.box(Left,Y-210,Width*2+Gap*2,1,Rule);
        D.label(TEXT("身の回り"),Left,Y-181,16,Aqua,0,0,false,true);
        D.label(TEXT("購入品"),Right,Y-181,16,Aqua,0,0,false,true);
        const TCHAR* Label[]={TEXT("武器をしまう"),TEXT("ライト"),TEXT("着替え"),TEXT("救急キット"),TEXT("食事"),TEXT("飲み物")};
        const TCHAR* Key[]={TEXT("1"),TEXT("2"),TEXT("C"),TEXT("H"),TEXT("J"),TEXT("K")};
        const FString Count[]={Gear.equipped==0?TEXT("素手"):TEXT(""),Gear.torch?TEXT("点灯中"):TEXT(""),
            FString::Printf(TEXT("%02d / 04"),C->Outfit()+1),FString::Printf(TEXT("× %d"),Gear.medkits),
            FString::Printf(TEXT("× %d"),Bag.Meals),FString::Printf(TEXT("× %d"),Bag.Drinks)};
        for(int32 I=0;I<6;++I){
            const float Top=Y-152.f+57.f*I;const bool On=I==Focus;
            D.box(Left,Top,Width,49,On?Tone(.033f,.23f,.255f,.94f):Deep);
            if(On)D.box(Left,Top,3,49,Aqua);
            D.keycap(Key[I],Left+30,Top+24,21.f,On?Aqua:Muted,.5f);
            D.label(Label[I],Left+61,Top+24,16,White,0,157,false,On);
            D.label(Count[I],Left+Width-15,Top+24,14,On?White:Muted,1,89,false,true);
        }
        D.box(Right,Y-152,Width,334,Deep);
        TArray<FString> Items;Bag.Goods.GetKeys(Items);Items.Sort();
        const int32 Pages=FMath::Max(1,(Items.Num()+4)/5);
        BagSheet=FMath::Clamp(BagSheet,0,Pages-1);
        for(int32 I=0;I<5&&Items.IsValidIndex(BagSheet*5+I);++I){
            const auto& KeyName=Items[BagSheet*5+I];const float Top=Y-124.f+54.f*I;
            D.label(KeyName,Right+17,Top,15,White,0,Width-96,false,false);
            D.label(FString::Printf(TEXT("× %d"),Bag.Goods.FindRef(KeyName)),Right+Width-17,Top,15,Aqua,1,65,false,true);
            D.box(Right+17,Top+26,Width-34,1,Rule);
        }
        if(Items.IsEmpty())D.label(TEXT("購入した品物がここに並びます"),Right+Width*.5f,Y-12,14,Muted,.5f,Width-32,false,false);
        if(Pages>1){
            D.label(TEXT("前へ"),Right+17,Y+162,14,Hover==6?Aqua:Muted,0,0,false,true);
            D.label(FString::Printf(TEXT("%d  /  %d"),BagSheet+1,Pages),Right+Width*.5f,Y+162,14,White,.5f,0,false,true);
            D.label(TEXT("次へ"),Right+Width-17,Y+162,14,Hover==7?Aqua:Muted,1,0,false,true);
        }
        auto Meter=[&](float U,const TCHAR* Title,double Value,Tone Tint){
            D.label(Title,U,Y+209,13,Muted,0,0,false,true);
            D.label(FString::Printf(TEXT("%.0f / 100"),Value),U+Width,Y+209,14,White,1,0,false,true);
            D.box(U,Y+224,Width,5,Rule);D.box(U,Y+224,float(Width*FMath::Clamp(Value*.01,0.,1.)),5,Tint);
        };
        Meter(Left,TEXT("体力"),Gear.health,Gear.health<30?Danger:Safe);Meter(Right,TEXT("スタミナ"),C->GetStamina(),Aqua);
        D.label(TEXT("クリック・Enter  使用　　 B  自動補給　　 PgUp・PgDn  ページ　　 I  閉じる"),X,Y+302,13,Muted,.5f,960,true,false);
    }
    if(GearNoticeUntil>FPlatformTime::Seconds())
        D.pill(GearNotice,X,Y+(bInventoryPanel?260.f:237.f),24.f,Black,Gold,.5f,14.f,true);
}
