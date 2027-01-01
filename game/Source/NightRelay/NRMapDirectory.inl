namespace NRPlaces {
inline constexpr const TCHAR* StoreFile=TEXT("NightRelay-places-v1.json");
inline FString Plain(FString Text){
    Text.ReplaceInline(TEXT("\r"),TEXT(" "));Text.ReplaceInline(TEXT("\n"),TEXT(" "));
    Text.ReplaceInline(TEXT("\t"),TEXT(" "));Text.TrimStartAndEndInline();
    return Text.Left(80);
}
inline FString Label(const FSpot& P){
    return P.Name.IsEmpty()?FString::Printf(TEXT("%.5f, %.5f"),P.Geo.X,P.Geo.Y):P.Name;
}
inline FString Distance(double M){
    if(!FMath::IsFinite(M)||M<0.)return TEXT("—");
    if(M<999.5)return FString::Printf(TEXT("%.0f m"),M);
    return M<9950.?FString::Printf(TEXT("%.1f km"),M*.001):FString::Printf(TEXT("%.0f km"),M*.001);
}
inline FString ShopType(const FString& Name){
    if(Name==TEXT("mart"))return TEXT("コンビニ");
    if(Name==TEXT("market"))return TEXT("スーパー");
    if(Name==TEXT("food"))return TEXT("飲食店");
    if(Name==TEXT("bakery"))return TEXT("ベーカリー");
    if(Name==TEXT("fast"))return TEXT("ファストフード");
    if(Name==TEXT("home"))return TEXT("ホームセンター");
    if(Name==TEXT("drug")||Name==TEXT("pharmacy"))return TEXT("薬局・ドラッグストア");
    if(Name==TEXT("books"))return TEXT("書店");
    if(Name==TEXT("florist"))return TEXT("花屋");
    if(Name==TEXT("furniture"))return TEXT("家具店");
    return TEXT("店舗");
}
inline bool Valid(FVector2D Geo){
    return NRReality::ValidLocation(Geo.X,Geo.Y)&&FMath::Abs(Geo.X)<=85.;
}
}
void ANRGameMode::NearbyShops(TArray<NRPlaces::FSpot>& Points)const{
    if(!Retail)return;
    for(const auto& Pair:Retail->Shops){
        const auto& Shop=Pair.Value;
        if(Shop.Home||!Shop.Actor.IsValid()||Shop.Actor->IsHidden()||!Shop.Source.IsValid())continue;
        const FVector2D At=GeographicPosition(Shop.Entry);
        if(!NRPlaces::Valid(At))continue;
        Points.Add(NRPlaces::FSpot{At,NRPlaces::Plain(Shop.Design.Name),
            NRPlaces::ShopType(Shop.Design.Type)+TEXT("   ·   入店可"),{},NRPlaces::ESource::Door,0.});
    }
}
void ANRHUD::LoadPlaces(){
    using namespace NRPlaces;
    if(Places.Read)return;
    Places.Read=true;
    if(!IFileManager::Get().FileExists(*NRSession::ProfileFile(StoreFile)))return;
    // Leave unknown or damaged data intact. Session history stays in memory.
    Places.Locked=true;
    const auto Root=NRSession::ReadObject(StoreFile,262144);
    const TArray<TSharedPtr<FJsonValue>>* Rows=nullptr;
    double Version=0.;
    if(!Root||!Root->TryGetNumberField(TEXT("schema"),Version)||Version!=1.||
       !Root->TryGetArrayField(TEXT("pins"),Rows)||!Rows||Rows->Num()>FDirectory::Limit)return;
    TArray<FSpot> Pins;
    for(const auto& V:*Rows){
        const TSharedPtr<FJsonObject>* Obj=nullptr;
        FSpot Pin;
        if(!V||!V->TryGetObject(Obj)||!Obj||!Obj->IsValid()||
           !(*Obj)->TryGetNumberField(TEXT("lat"),Pin.Geo.X)||!(*Obj)->TryGetNumberField(TEXT("lon"),Pin.Geo.Y)||
           !Valid(Pin.Geo)||!(*Obj)->TryGetStringField(TEXT("name"),Pin.Name)||Pin.Name.Len()>80)return;
        Pin.Name=Plain(Pin.Name);
        FString Access;
        if((*Obj)->TryGetStringField(TEXT("driveway"),Access)&&!Access.IsEmpty()&&Access.Len()<=240){
            Pin.Access=MoveTemp(Access);Pin.Source=ESource::Driveway;
        }
        bool Door=false;
        if(Pin.Source==ESource::Local&&(*Obj)->TryGetBoolField(TEXT("shopDoor"),Door)&&Door)Pin.Source=ESource::Door;
        Pin.Detail=Pin.Source==ESource::Door?TEXT("保存した店舗入口"):TEXT("保存した場所");
        Pins.Add(MoveTemp(Pin));
    }
    Places.Saved=MoveTemp(Pins);Places.Locked=false;
}
NRPlaces::FSpot ANRHUD::CurrentSpot()const{
    const FVector2D At(TargetLat,TargetLon);
    if(Places.Owns(At))return Places.Picked;
    const int32 Slot=Places.Stored(At);
    if(Places.Saved.IsValidIndex(Slot))return Places.Saved[Slot];
    NRPlaces::FSpot Spot;
    Spot.Geo=At;
    if(bHasMapTarget)Spot.Name=NRPlaces::Plain(NearestMapLabel(At));
    return Spot;
}
void ANRHUD::StorePlace(){
    using namespace NRPlaces;
    LoadPlaces();
    if(Places.Locked){Places.Tell(TEXT("保存ファイルを読み込めないため、上書きできません"));return;}
    if(!bHasMapTarget||!Valid({TargetLat,TargetLon})){Places.Tell(TEXT("地図上で場所を選んでください"));return;}
    auto Spot=CurrentSpot();
    const int32 Slot=Places.Stored(Spot.Geo);
    if(Slot<0&&Places.Saved.Num()>=FDirectory::Limit){Places.Tell(TEXT("保存上限です。不要な場所を解除してください"));return;}
    auto Pins=Places.Saved;
    if(Slot>=0)Pins.RemoveAt(Slot);
    else {
        Spot.Name=Plain(Spot.Name);
        Pins.Insert(Spot,0);
    }
    TArray<TSharedPtr<FJsonValue>> Rows;
    for(const auto& Pin:Pins){
        auto P=MakeShared<FJsonObject>();P->SetStringField(TEXT("name"),Plain(Pin.Name));
        P->SetNumberField(TEXT("lat"),Pin.Geo.X);P->SetNumberField(TEXT("lon"),Pin.Geo.Y);
        if(Pin.Source==ESource::Driveway&&!Pin.Access.IsEmpty())P->SetStringField(TEXT("driveway"),Pin.Access);
        if(Pin.Source==ESource::Door)P->SetBoolField(TEXT("shopDoor"),true);
        Rows.Add(MakeShared<FJsonValueObject>(P));
    }
    auto Root=MakeShared<FJsonObject>();Root->SetNumberField(TEXT("schema"),1);Root->SetArrayField(TEXT("pins"),Rows);
    if(!NRSession::SaveObject(StoreFile,Root)){Places.Tell(TEXT("保存できませんでした。空き容量をご確認ください"));return;}
    Places.Saved=MoveTemp(Pins);
    if(Places.Open&&Places.Tab==ETab::Saved)PopulatePlaces(true);
    Places.Tell(Slot>=0?TEXT("お気に入りから外しました"):TEXT("お気に入りに保存しました"));
}

void ANRHUD::OpenPlaces(bool Open){
    Places.Open=Open;
    bZoomAnchor=bDragging=bPinch=false;
    if(Open){
        LoadPlaces();
        PopulatePlaces(false);
    }
}
void ANRHUD::PopulatePlaces(bool Reset){
    using namespace NRPlaces;
    // Hold an unchanged snapshot between updates. A new network tile cannot
    // make a key press select a different entry while the user is browsing.
    auto* GM=GetWorld()->GetAuthGameMode<ANRGameMode>();
    const FVector2D ViewCenter(ViewLat,ViewLon);
    int32 VW=1280,VH=720;
    if(auto* PC=GetOwningPlayerController())PC->GetViewportSize(VW,VH);
    const double Radius=NRMapProjection::radius(FMath::Min(double(VW)*.36,double(VH)*.38),Zoom);
    const double HalfX=double(VW)*.5,HalfY=double(VH)*.48;
    const double CX=HalfX,CY=HalfY;
    auto InViewport=[&](const FVector2D& Geo)->bool{
        if(Zoom<2.0)return true;
        const auto V=NRMapProjection::forward(Geo.X,Geo.Y,ViewLat,ViewLon);
        if(V.z<=0.)return false;
        const double SX=CX+Radius*V.x,SY=CY-Radius*V.y;
        return SX>=0.&&SX<=double(VW)&&SY>=0.&&SY<=double(VH);
    };
    auto& Rows=Places.Rows;
    FSpot Prior;
    const bool Keep=!Reset&&Rows.IsValidIndex(Places.Index);
    if(Keep)Prior=Rows[Places.Index];
    Rows.Reset();
    Places.Refresh=FPlatformTime::Seconds()+1.2;
    Places.LastViewLat=ViewLat;Places.LastViewLon=ViewLon;Places.LastViewZoom=Zoom;
    Places.InViewCount=0;Places.bShowingFallback=false;
    TArray<FSpot> AllRows;
    if(Places.Tab==ETab::Saved)Rows=Places.Saved;
    else if(Places.Tab==ETab::Recent)Rows=Places.Recent;
    else if(GM){
        switch(Places.Tab){
        case ETab::Shops:GM->NearbyShops(AllRows);break;
        case ETab::Transit:
            for(const auto& M:GM->Transit().Markers){
                const bool Air=M.Mode==TEXT("airport");
                const bool Rail=M.Mode==TEXT("station")||(M.Mode==TEXT("stop")&&
                    (M.State.Contains(TEXT("rail"))||M.State.Contains(TEXT("train"))||M.State.Contains(TEXT("subway"))));
                const bool Tram=M.State.Contains(TEXT("tram"))||M.Mode==TEXT("tram_stop");
                if(!Air&&!Rail&&M.Mode!=TEXT("stop")&&M.Mode!=TEXT("tram_stop")&&M.Mode!=TEXT("bus_stop"))continue;
                if(!Valid(M.Geo)||M.Name.IsEmpty())continue;
                AllRows.Add(FSpot{M.Geo,Plain(M.Name),Air?TEXT("空港"):Rail?TEXT("鉄道駅"):Tram?TEXT("路面電車"):TEXT("停留所"),{},ESource::Transit,0.});
            }
            break;
        case ETab::Parking:
            for(const auto& V:GM->MappedParkingVisits()){
                if(!V.Path.IsValidIndex(V.StopIndex)||V.Path.Num()<2||!Valid(V.Path[V.StopIndex]))continue;
                AllRows.Add(FSpot{V.Path[V.StopIndex],V.Name.IsEmpty()?FString(TEXT("駐車場")):Plain(V.Name),
                    TEXT("駐車場   ·   進入路あり"),V.Id,ESource::Driveway,0.});
            }
            for(const auto& P:GM->MapPlaceNames()){
                if(!P.bParking||!Valid(P.Geo)||P.Name.IsEmpty())continue;
                AllRows.Add(FSpot{P.Geo,Plain(P.Name),TEXT("駐車場   ·   位置のみ"),{},ESource::ParkingPin,0.});
            }
            break;
        case ETab::Places:
            for(const auto& P:GM->MapPlaceNames()){
                if(P.bParking||!Valid(P.Geo)||P.Name.IsEmpty())continue;
                AllRows.Add(FSpot{P.Geo,Plain(P.Name),P.bVisit?TEXT("公園・観光スポット"):P.bBuilding?TEXT("建物・ランドマーク"):TEXT("地図上の施設"),{},ESource::Place,0.});
            }
            break;
        default:break;
        }
        // Filter strictly to visible map viewport (using ViewLat/ViewLon/Zoom) so users
        // can inspect shops/stations/landmarks at their destination before warping!
        for(auto& P:AllRows){
            P.Metres=Valid(ViewCenter)?NRWorldContext::DistanceMeters(ViewCenter.X,ViewCenter.Y,P.Geo.X,P.Geo.Y):-1.;
            if(InViewport(P.Geo))Rows.Add(P);
        }
        Places.InViewCount=Rows.Num();
        if(Rows.IsEmpty()&&!AllRows.IsEmpty()){
            Places.bShowingFallback=true;
            Rows=MoveTemp(AllRows);
        }
    }
    if(Places.Tab==ETab::Saved||Places.Tab==ETab::Recent){
        for(auto& P:Rows)P.Metres=Valid(ViewCenter)?NRWorldContext::DistanceMeters(ViewCenter.X,ViewCenter.Y,P.Geo.X,P.Geo.Y):-1.;
    }
    if(Places.Tab!=ETab::Saved&&Places.Tab!=ETab::Recent){
        Rows.Sort([](const FSpot& A,const FSpot& B){
            if(A.Metres!=B.Metres)return A.Metres<B.Metres;
            if(A.Name!=B.Name)return A.Name.Compare(B.Name)<0;
            if(A.Geo.X!=B.Geo.X)return A.Geo.X<B.Geo.X;
            return A.Geo.Y<B.Geo.Y;
        });
        TSet<FString> Seen;
        int32 Out=0;
        const int32 MaxKeep=Places.bShowingFallback?30:240;
        for(int32 I=0;I<Rows.Num()&&Out<MaxKeep;++I){
            const auto& P=Rows[I];
            FString Id=FString::Printf(TEXT("%.5f:%.5f:"),P.Geo.X,P.Geo.Y)+P.Name;
            if(Seen.Contains(Id))continue;
            Seen.Add(MoveTemp(Id));
            if(Out!=I)Rows[Out]=MoveTemp(Rows[I]);
            ++Out;
        }
        Rows.SetNum(Out,EAllowShrinking::No);
    }
    Places.Index=0;
    if(Keep){
        const int32 Matched=Rows.IndexOfByPredicate([&](const FSpot& P){return P.At(Prior.Geo)&&P.Name==Prior.Name;});
        if(Matched!=INDEX_NONE)Places.Index=Matched;
    }
}
void ANRHUD::PinPlace(const NRPlaces::FSpot& Place,bool Focus){
    if(!NRPlaces::Valid(Place.Geo))return;
    Places.Picked=Place;Places.HasPicked=true;
    TargetLat=Place.Geo.X;TargetLon=Place.Geo.Y;
    bHasMapTarget=bMapUserPin=bMapRemember=true;
    bZoomAnchor=bDragging=false;
    if(Focus){
        ViewLat=TargetLat;ViewLon=TargetLon;
        Zoom=DesiredZoom=FMath::Max(14.,DesiredZoom);
    }
    OpenPlaces(false);
}
bool ANRHUD::ChoosePlace(int32 Row){
    if(!Places.Rows.IsValidIndex(Row))return false;
    Places.Index=Row;
    PinPlace(Places.Rows[Row],true);
    return true;
}
bool ANRHUD::PlaceKey(FKey Key,bool Repeat){
    using namespace NRPlaces;
    if(!bMapOpen)return false;
    if(Key==EKeys::L||Key==EKeys::Gamepad_FaceButton_Left){if(!Repeat)OpenPlaces(!Places.Open);return true;}
    if(Key==EKeys::B||Key==EKeys::Gamepad_LeftShoulder){if(!Repeat)StorePlace();return true;}
    if(Key==EKeys::Home){if(!Repeat){OpenPlaces(false);CenterOnMapPlayer();}return true;}
    if(Key==EKeys::Z){if(!Repeat)FrameJourney();return true;}
    if(Key==EKeys::Delete){if(!Repeat)EndGuidance();return true;}
    if(!Places.Open){
        if(Key==EKeys::Gamepad_FaceButton_Bottom){if(!Repeat)SetWaypoint();return true;}
        if(Key==EKeys::Gamepad_FaceButton_Top){if(!Repeat)SelectMapCenter();return true;}
        return false;
    }
    if(Key==EKeys::RightMouseButton||Key==EKeys::Gamepad_FaceButton_Right||Key==EKeys::BackSpace||Key==EKeys::Escape){
        if(!Repeat)OpenPlaces(false);return true;
    }
    if(Key==EKeys::Enter||Key==EKeys::SpaceBar||Key==EKeys::Gamepad_FaceButton_Bottom){
        if(!Repeat)ChoosePlace(Places.Index);return true;
    }
    if(Key==EKeys::G||Key==EKeys::Gamepad_RightShoulder){
        if(!Repeat&&ChoosePlace(Places.Index))SetWaypoint();return true;
    }
    if(Key==EKeys::F)return true;
    const bool Left=Key==EKeys::Left||Key==EKeys::Gamepad_DPad_Left;
    const bool Right=Key==EKeys::Right||Key==EKeys::Gamepad_DPad_Right;
    if(Left||Right){
        Places.Tab=ETab((int32(Places.Tab)+int32(ETab::Count)+(Left?-1:1))%int32(ETab::Count));
        PopulatePlaces(true);return true;
    }
    const bool Up=Key==EKeys::Up||Key==EKeys::Gamepad_DPad_Up||Key==EKeys::MouseScrollUp;
    const bool Down=Key==EKeys::Down||Key==EKeys::Gamepad_DPad_Down||Key==EKeys::MouseScrollDown;
    if(Up||Down){Places.Move(Up?-1:1);return true;}
    if(Key==EKeys::PageUp||Key==EKeys::PageDown){
        Places.Move(Key==EKeys::PageUp?-FDirectory::PageSize:FDirectory::PageSize);return true;
    }
    if(Key==EKeys::R){if(!Repeat)PopulatePlaces(false);return true;}
    return false;
}
bool ANRHUD::PlaceClick(double X,double Y){
    using namespace NRPlaces;
    const int32 Hit=FPanel::Hit(X,Y,Places.Open);
    if(Hit==FPanel::Toggle){OpenPlaces(!Places.Open);return true;}
    if(Hit==FPanel::Save){StorePlace();return true;}
    if(Hit>=FPanel::Row){ChoosePlace(Places.PageStart()+Hit-FPanel::Row);return true;}
    if(Hit>=FPanel::Tab){Places.Tab=ETab(Hit-FPanel::Tab);PopulatePlaces(true);return true;}
    if(Hit==FPanel::Reload)PopulatePlaces(false);
    if(Hit==FPanel::Back||Hit==FPanel::Next)Places.Move(Hit==FPanel::Back?-FDirectory::PageSize:FDirectory::PageSize);
    if(Hit>=0)return true;
    for(int32 I=Places.Hits.Num()-1;I>=0;--I){
        if(Places.Hits[I].Contains(X,Y)){
            PinPlace(Places.Hits[I].Point,false);return true;
        }
    }
    if(Places.Open&&Y>=NRMapProjection::MapHeader){OpenPlaces(false);return true;}
    return false;
}

void ANRHUD::DrawSavedPins(float CX,float CY,double R){
    using namespace NRDash;
    const Paint D(*this,Canvas);
    const double Footer=D.h-NRMapProjection::MapFooter;
    TArray<FVector2D,TInlineAllocator<96>> Shown;
    for(const auto& P:Places.Saved){
        const auto V=GlobePoint(P.Geo.X,P.Geo.Y,ViewLat,ViewLon);
        if(V.Z<=0.)continue;
        const float X=(CX+R*V.X)/D.s,Y=(CY-R*V.Y)/D.s;
        if(X<12.||X>D.w-12.||Y<80.||Y>=Footer-4.||(X>D.w-84.&&Y<437.))continue;
        if(NRPlaces::FPanel::Hit(X,Y-10.,Places.Open)>=0)continue;
        if(Shown.ContainsByPredicate([&](const FVector2D& Prev){return FVector2D::DistSquared(Prev,FVector2D(X,Y))<484.;}))continue;
        Shown.Add(FVector2D(X,Y));
        D.disk(X,Y-12,10,Black);
        D.poly({{X-6.,Y-18.},{X+6.,Y-18.},{X+6.,Y-4.},{X,Y-8.},{X-6.,Y-4.}},Gold);
        Places.Touch(X-12.,Y-24.,X+12.,Y+2.,P.Geo,P.Name,NRPlaces::ESource::Local);
    }
}
void ANRHUD::DrawPlaces(){
    using namespace NRDash;
    using namespace NRPlaces;
    const Paint D(*this,Canvas);
    const float X=FPanel::X,Y=FPanel::Y,W=FPanel::Width;
    const double Now=FPlatformTime::Seconds();
    float MouseX=-1.f,MouseY=-1.f;
    if(auto* PC=GetOwningPlayerController())PC->GetMousePosition(MouseX,MouseY);
    const int32 Hover=FPanel::Hit(MouseX/D.s,MouseY/D.s,Places.Open);
    const bool Saved=bHasMapTarget&&Places.Stored({TargetLat,TargetLon})>=0;
    const Tone Body(.016f,.020f,.038f,.94f),Raised(.052f,.064f,.108f,.94f),Accent(.14f,.055f,.11f,.96f);
    D.card(X,Y,166,44,8.f,Places.Open?Aqua:Hover==FPanel::Toggle?Accent:Body,Places.Open?Aqua:BorderBright,true);
    D.card(X+172,Y,W-172,44,8.f,Hover==FPanel::Save?Raised:Body,Saved?Tone(Gold.R,Gold.G,Gold.B,.55f):Border,true);
    D.label(Places.Open?TEXT("L  一覧を閉じる"):TEXT("L  画面内の施設"),X+83,Y+22,15,Places.Open?Black:Aqua,.5f,153,false,true);
    D.label(Saved?TEXT("B  お気に入りを解除"):TEXT("B  お気に入りに保存"),X+280,Y+22,14,
        !bHasMapTarget?Muted:Saved?Gold:White,.5f,198,false,Saved);
    if(Places.Open){
        const bool ViewMoved=Places.Tab!=ETab::Saved&&Places.Tab!=ETab::Recent&&
            (FMath::Abs(ViewLat-Places.LastViewLat)>0.0005||
             FMath::Abs(NRMapProjection::wrap(ViewLon-Places.LastViewLon))>0.0005||
             FMath::Abs(Zoom-Places.LastViewZoom)>0.15);
        if((Places.Rows.IsEmpty()&&Now>Places.Refresh)||(ViewMoved&&Now>Places.Refresh-0.95))PopulatePlaces(false);
        D.card(X,Y+48,W,FPanel::NavY+53-Y-48,10.f,Body,Border,true);
        const TCHAR* Tabs[]={TEXT("お店"),TEXT("交通"),TEXT("駐車場"),TEXT("施設"),TEXT("保存"),TEXT("履歴")};
        for(int32 I=0;I<int32(ETab::Count);++I){
            const float U=X+10.f+I*FPanel::TabW;
            const bool Active=I==int32(Places.Tab);
            if(Active||Hover==FPanel::Tab+I)D.rrect(U,FPanel::TabY,FPanel::TabW-2,FPanel::TabH,5.f,Active?Accent:Raised,4);
            D.label(Tabs[I],U+FPanel::TabW*.5f,FPanel::TabY+17,13,Active?White:Muted,.5f,FPanel::TabW-6,false,Active);
            if(Active)D.hgrad(U+4,FPanel::TabY+FPanel::TabH-2.5f,FPanel::TabW-10,2.5f,Rose,Aqua);
        }
        if(Places.Rows.IsEmpty()){
            const TCHAR* Empty[]={TEXT("付近に入店できるお店はありません"),TEXT("付近の駅・停留所を取得できません"),
                TEXT("付近に記録された駐車場はありません"),TEXT("付近の施設情報がありません"),
                TEXT("お気に入りはまだありません"),TEXT("このプレイ中の目的地はありません")};
            D.label(Places.Tab==ETab::Saved&&Places.Locked?TEXT("保存データを読み込めません"):Empty[int32(Places.Tab)],
                X+W*.5f,312,16,White,.5f,W-36,false,true);
            D.label(Places.Tab==ETab::Saved?TEXT("地図で場所を選び、B で保存します"):Places.Tab==ETab::Recent?
                TEXT("ルートを設定した場所がここに並びます"):TEXT("読み込まれた周辺のデータから表示します"),
                X+W*.5f,346,13,Muted,.5f,W-36,false,false);
        }
        for(int32 I=0;I<FDirectory::PageSize;++I){
            const int32 Index=Places.PageStart()+I;
            if(!Places.Rows.IsValidIndex(Index))break;
            const auto& P=Places.Rows[Index];
            const float V=FPanel::RowY+FPanel::RowH*I;
            const bool Focus=Places.Index==Index;
            if(Focus||Hover==FPanel::Row+I)D.rrect(X+9,V+1,W-18,FPanel::RowH-4,6.f,Focus?Accent:Raised,4);
            if(Focus)D.accentBar(X+10,V+6,FPanel::RowH-14,Rose,Aqua,3.f);
            const bool Kept=Places.Stored(P.Geo)>=0;
            if(Kept)D.disk(X+23,V+16,3.5f,Gold,16);
            D.label(NRPlaces::Label(P),X+(Kept?33:21),V+16,15,White,0.f,W-(Kept?139:126),false,Focus);
            D.label(NRPlaces::Distance(P.Metres),X+W-20,V+16,13,Focus?Aqua:Muted,1.f,79,false,true);
            const auto Desc=Places.Tab==ETab::Saved?TEXT("お気に入り"):Places.Tab==ETab::Recent?TEXT("最近の目的地"):*P.Detail;
            D.label(Desc,X+21,V+36,12,Muted,0.f,W-45,false,false);
            if(!Focus)D.box(X+17,V+FPanel::RowH-2,W-34,.8f,Tone(1.f,1.f,1.f,.08f));
        }
        const float V=FPanel::NavY;
        D.rrect(X+10,V,87,40,6.f,Hover==FPanel::Back?Accent:Raised,5);
        D.rrect(X+W-97,V,87,40,6.f,Hover==FPanel::Next?Accent:Raised,5);
        D.label(TEXT("‹  前へ"),X+53,V+20,13,Places.Pages()>1?Aqua:Muted,.5f,0.f,false,true);
        D.label(TEXT("次へ  ›"),X+W-53,V+20,13,Places.Pages()>1?Aqua:Muted,.5f,0.f,false,true);
        D.label(FString::Printf(TEXT("%d / %d  ·  %s  ·  R 更新"),Places.Index/FDirectory::PageSize+1,Places.Pages(),
            (Places.Tab==ETab::Saved||Places.Tab==ETab::Recent)?TEXT("保存"):Places.bShowingFallback?TEXT("画面中央付近"):TEXT("画面内")),
            X+W*.5f,V+20,12,Hover==FPanel::Reload?Aqua:White,.5f,184,false,true);
    }
    if(Now<Places.MessageUntil){
        D.card(D.w*.5f-213,88,426,38,19.f,Obsidian,Tone(Aqua.R,Aqua.G,Aqua.B,.45f),true);
        D.label(Places.Message,D.w*.5f,107,14,White,.5f,401,false,true);
    }
}


// Compute a wrapped longitude interval around the player. The panel margins
// are in virtual pixels, the orthographic radius is in real canvas pixels.
void ANRHUD::FrameJourney(){
    if(!bMapOpen)return;
    auto* GM=GetWorld()->GetAuthGameMode<ANRGameMode>();
    auto* PC=GetOwningPlayerController();
    FVector2D PlayerGeo,Ahead;bool Facing=false;
    if(!PC||!GM||!GM->TryMapPlayerLocation(GetOwningPawn(),PlayerGeo,Ahead,Facing))return;
    int32 W=0,H=0;PC->GetViewportSize(W,H);if(W<1||H<1)return;
    const NRDash::Layout Ui(W,H);
    OpenPlaces(false);
    double Lo=PlayerGeo.X,Hi=Lo,West=0.,East=0.;
    auto Include=[&](FVector2D P){
        if(!NRPlaces::Valid(P))return;
        const double Delta=NRMapProjection::wrap(P.Y-PlayerGeo.Y);
        West=FMath::Min(West,Delta);East=FMath::Max(East,Delta);
        Lo=FMath::Min(Lo,P.X);Hi=FMath::Max(Hi,P.X);
    };
    if(bHasWaypoint){
        Include(Waypoint);
        if(Arrival.HasStore())Include(Arrival.Door);
        if(MappedParkedVehicle.IsValid())Include(GM->GeographicPosition(MappedParkedVehicle->GetActorLocation()));
        for(const auto& P:RoutePoints)Include(P);
    }else if(bHasMapTarget)Include({TargetLat,TargetLon});
    else {CenterOnMapPlayer();return;}
    ViewLat=(Lo+Hi)*.5;ViewLon=NRMapProjection::wrap(PlayerGeo.Y+(West+East)*.5);
    const double Radius=FMath::Min(W*.36,H*.38);
    const double Horizontal=W*.5-108.*Ui.s;
    const double Vertical=FMath::Min(H*.48-166.*Ui.s,H*.52-(NRMapProjection::MapFooter+34.)*Ui.s);
    double MaxScale=32768.;
    auto Fit=[&](FVector2D P){
        const auto V=NRMapProjection::forward(P.X,P.Y,ViewLat,ViewLon);
        if(V.z<=0.){MaxScale=1.;return;}
        MaxScale=FMath::Min(MaxScale,FMath::Min(Horizontal/(Radius*FMath::Max(.0000001,FMath::Abs(V.x))),
                                                Vertical/(Radius*FMath::Max(.0000001,FMath::Abs(V.y)))));
    };
    Fit(PlayerGeo);
    if(bHasWaypoint){
        Fit(Waypoint);
        if(Arrival.HasStore())Fit(Arrival.Door);
        if(MappedParkedVehicle.IsValid())Fit(GM->GeographicPosition(MappedParkedVehicle->GetActorLocation()));
        for(const auto& P:RoutePoints)Fit(P);
    }else Fit({TargetLat,TargetLon});
    Zoom=DesiredZoom=FMath::Clamp(std::log2(FMath::Max(1.,MaxScale)),0.,15.);
    GlobeRoadNext=AtlasNext=0.;
}
void ANRHUD::EndGuidance(){
    if(!bMapOpen||!bHasWaypoint)return;
    if(Race.running){Places.Tell(TEXT("タイムトライアルを終了してから解除してください"));return;}
    CancelRoute();
    bHasWaypoint=bDetour=bOriginalStore=false;
    WaypointLabel.Reset();OriginalWaypointLabel.Reset();
    OriginalWaypoint=Waypoint=FVector2D::ZeroVector;
    Places.Tell(TEXT("経路案内を終了しました"));
}

