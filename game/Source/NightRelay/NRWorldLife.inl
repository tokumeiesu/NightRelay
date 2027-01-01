#include "NRHomeInterior.inl"

namespace NRWorldSave {
constexpr auto File=TEXT("NightRelay-life-v1.json");
inline void Put(FJsonObject& Row,const TCHAR* Key,FVector2D Geo){
    const auto P=MakeShared<FJsonObject>();P->SetNumberField(TEXT("lat"),Geo.X);P->SetNumberField(TEXT("lon"),Geo.Y);
    Row.SetObjectField(Key,P);
}
inline bool Get(const FJsonObject& Row,const TCHAR* Key,FVector2D& Result){
    const TSharedPtr<FJsonObject>* P=nullptr;
    double A=0.,B=0.;
    if(!Row.TryGetObjectField(Key,P)||!P||!*P||!(*P)->TryGetNumberField(TEXT("lat"),A)||
       !(*P)->TryGetNumberField(TEXT("lon"),B)||!FMath::IsFinite(A)||!FMath::IsFinite(B)||
       FMath::Abs(A)>90.||FMath::Abs(B)>180.)return false;
    Result={A,B};return true;
}
inline int32 Integer(const FJsonObject& Row,const TCHAR* Key,int32 Default,int32 Lo,int32 Hi){
    double V=0.;return Row.TryGetNumberField(Key,V)&&FMath::IsFinite(V)&&V>=Lo&&V<=Hi?int32(V):Default;
}
}
struct ANRGameMode::FWorldLife{
    FVector2D HomeGeo=FVector2D::ZeroVector,CenterGeo=FVector2D::ZeroVector;
    double Bearing=0.,NextTry=0.,ToastUntil=0.,NextSave=0.;
    int32 ProfileSlot=0;
    bool Assigned=false,Inside=false,Placing=false,Valid=false,Dirty=false;
    FString Toast;
    NRRetail::FShop Room;
    TArray<NRHome::FPiece> Furniture;
    TArray<TWeakObjectPtr<AActor>> Pieces;
    TWeakObjectPtr<AActor> Preview;
    NRHome::FPiece Proposed;
    double Reach=146.;
    int32 Chapter=-1,Decisions=0;
    bool Marked=false,Present=false;
    FVector2D Target=FVector2D::ZeroVector;
    FString Site;
    double SearchAt=0.,SearchBegan=0.;
    TWeakObjectPtr<AActor> Signal;
    FVector MarkerPosition=FVector::ZeroVector;
    void Say(FString What){Toast=MoveTemp(What);ToastUntil=FPlatformTime::Seconds()+3.4;}
};
void ANRGameMode::LoadWorldLife(){
    if(Life)return;
    Life=MakeShared<FWorldLife>();
    Life->ProfileSlot=NRSession::ActiveSlot();
    const auto File=NRSession::SlotFile(NRWorldSave::File,Life->ProfileSlot);
    auto Root=NRSession::ReadObject(*File);if(!Root)return;
    auto& S=*Life;
    if(NRWorldSave::Integer(*Root,TEXT("format"),0,0,100)!=1)return;
    S.Assigned=NRWorldSave::Get(*Root,TEXT("door"),S.HomeGeo)&&NRWorldSave::Get(*Root,TEXT("house"),S.CenterGeo);
    if(S.Assigned){
        if(!Root->TryGetNumberField(TEXT("yaw"),S.Bearing)||!FMath::IsFinite(S.Bearing))S.Bearing=0.;
        const TArray<TSharedPtr<FJsonValue>>* Rows=nullptr;
        if(Root->TryGetArrayField(TEXT("pieces"),Rows)&&Rows)for(const auto& Value:*Rows){
            if(S.Furniture.Num()>=NRHome::Capacity)break;
            const TSharedPtr<FJsonObject>* Item=nullptr;
            if(!Value||!Value->TryGetObject(Item)||!Item||!*Item)continue;
            NRHome::FPiece P;
            P.Type=NRWorldSave::Integer(**Item,TEXT("type"),-1,0,NRHome::Count-1);
            P.Turn=NRWorldSave::Integer(**Item,TEXT("turn"),0,0,3);
            P.Fabric=NRWorldSave::Integer(**Item,TEXT("fabric"),0,0,3);
            if(P.Type<0||!(*Item)->TryGetNumberField(TEXT("x"),P.X)||!(*Item)->TryGetNumberField(TEXT("y"),P.Y)||
                !FMath::IsFinite(P.X)||!FMath::IsFinite(P.Y)||FMath::Abs(P.X)>1800.||FMath::Abs(P.Y)>1500.)continue;
            S.Furniture.Add(P);
        }
    }
    S.Chapter=NRWorldSave::Integer(*Root,TEXT("chapter"),-1,-1,8);
    S.Decisions=NRWorldSave::Integer(*Root,TEXT("choices"),0,0,255);
    S.Marked=S.Chapter>=0&&S.Chapter<8&&NRWorldSave::Get(*Root,TEXT("signal"),S.Target);
    if(S.Marked){Root->TryGetStringField(TEXT("site"),S.Site);S.Site=S.Site.Left(52);}
}
void ANRGameMode::SaveWorldLife(){
    if(!Life)return;
    auto& S=*Life;const auto Root=MakeShared<FJsonObject>();
    Root->SetNumberField(TEXT("format"),1);
    if(S.Assigned){
        NRWorldSave::Put(*Root,TEXT("door"),S.HomeGeo);NRWorldSave::Put(*Root,TEXT("house"),S.CenterGeo);
        Root->SetNumberField(TEXT("yaw"),S.Bearing);
        TArray<TSharedPtr<FJsonValue>> Rows;
        for(const auto& P:S.Furniture){
            const auto Item=MakeShared<FJsonObject>();
            Item->SetNumberField(TEXT("type"),P.Type);Item->SetNumberField(TEXT("turn"),P.Turn);
            Item->SetNumberField(TEXT("fabric"),P.Fabric);Item->SetNumberField(TEXT("x"),P.X);Item->SetNumberField(TEXT("y"),P.Y);
            Rows.Add(MakeShared<FJsonValueObject>(Item));
        }
        Root->SetArrayField(TEXT("pieces"),Rows);
    }
    Root->SetNumberField(TEXT("chapter"),S.Chapter);Root->SetNumberField(TEXT("choices"),S.Decisions);
    if(S.Marked){NRWorldSave::Put(*Root,TEXT("signal"),S.Target);Root->SetStringField(TEXT("site"),S.Site);}
    const auto File=NRSession::SlotFile(NRWorldSave::File,S.ProfileSlot);
    S.Dirty=!NRSession::SaveObject(*File,Root);
    if(S.Dirty){S.NextSave=FPlatformTime::Seconds()+12.;S.Say(TEXT("記録の保存を再試行します。保存先の空き容量をご確認ください"));}
}
bool ANRGameMode::AtHome()const{return Life&&Life->Inside&&Life->Room.Actor.IsValid();}
bool ANRGameMode::HomeLocation(FVector2D& Result)const{
    if(!Life||!Life->Assigned)return false;
    Result=Life->HomeGeo;return true;
}
bool ANRGameMode::HomeReserved(const FVector2D& Center)const{
    FVector Point;
    return Life&&Life->Assigned&&LocalPosition(Life->CenterGeo,Point)&&(Center-FVector2D(Point)).SizeSquared()<FMath::Square(360.);
}
void ANRGameMode::CancelFurnishing(){
    if(!Life)return;
    if(auto* A=Life->Preview.Get())A->Destroy();
    Life->Preview.Reset();Life->Placing=Life->Valid=false;
}
void ANRGameMode::ReleaseHome(){
    if(!Life)return;
    CancelFurnishing();
    if(auto* A=Life->Room.Actor.Get())A->Destroy();
    for(auto& Piece:Life->Pieces)if(auto* A=Piece.Get())A->Destroy();
    Life->Room={};Life->Pieces.Reset();Life->Inside=false;Life->NextTry=0.;
}
bool ANRGameMode::DesignateHome(const FVector2D* Pin,FString& Message){
    LoadWorldLife();
    if(AtHome()||InShop()||InsideBuilding()){Message=TEXT("屋外で建物を選んでください");return false;}
    return BindHome(Pin,false,Message);
}
bool ANRGameMode::BindHome(const FVector2D* Pin,bool Restore,FString& Message){
    auto* PC=GetWorld()->GetFirstPlayerController();
    APawn* Pawn=PC?static_cast<APawn*>(PC->GetPawn()):nullptr;
    if(!Life||!Pawn||!CityStudio||!GroundGameplayReady()||TransitScene.IsRiding()||(!Restore&&!Cast<ANRCharacter>(Pawn))){
        Message=TEXT("地上を歩ける状態で、建物の前に立ってください");return false;
    }
    auto& S=*Life;
    const auto Focus=Pawn->GetActorLocation();
    FVector Target=Focus,Centre=Focus;
    if((Pin&&!LocalPosition(*Pin,Target))||(Restore&&!LocalPosition(S.CenterGeo,Centre))||FVector::Dist2D(Focus,Target)>16000.){
        Message=TEXT("ピンの建物を読み込める場所まで近づいてください（160 m以内）");return false;
    }
    const FVector2D Point(Target);const auto Cell=FCityStudio::At(Point);
    const auto Gaze=PC->GetControlRotation().Vector().GetSafeNormal2D();
    double Best=DBL_MAX,Along=0.;int32 Side=INDEX_NONE;
    NRCityArchitecture::FHouse* Match=nullptr;
    NRRetail::FShop Room;
    for(int32 DX=-2;DX<=2;++DX)for(int32 DY=-2;DY<=2;++DY){
        auto* Block=CityStudio->Blocks.Find(Cell+FIntPoint(DX,DY));if(!Block)continue;
        for(auto& H:Block->Rows){
            if(H.Base.Num()<3||!H.Source.IsValid()||!H.Source->IsVisible()||(!H.Composite&&SuppressedRegionalRoofs.Contains(H.Source))||
               (H.Center-Point).Size()>H.Radius+2600.||(Restore&&(H.Center-FVector2D(Centre)).Size()>360.))continue;
            if(H.ShopSpaces.ContainsByPredicate([&](const auto& Space){return Space.Actor.IsValid()&&!Space.Actor->ActorHasTag(TEXT("NRThrough"))&&Space.Actor!=S.Room.Actor;}))continue;
            bool Enclosed=false;
            for(int32 I=0;I<H.Base.Num();++I){
                const FVector2D A(H.Base[I]),B(H.Base[(I+1)%H.Base.Num()]);
                if((A.Y>Point.Y)!=(B.Y>Point.Y)&&Point.X<(B.X-A.X)*(Point.Y-A.Y)/(B.Y-A.Y)+A.X)Enclosed=!Enclosed;
            }
            for(int32 I=0;I<H.Base.Num();++I){
                if(H.Plan.Shared(I)||(H.Protected.IsValidIndex(I)&&H.Protected[I]))continue;
                const int J=(I+1)%H.Base.Num();
                const auto A=H.Base[H.Reverse?J:I],B=H.Base[H.Reverse?I:J];
                const double W=FVector::Dist2D(A,B);if(W<360.)continue;
                const auto Tangent=(B-A).GetSafeNormal2D(),Out=FVector::CrossProduct(Tangent,FVector::UpVector);
                const double Proj=FVector::DotProduct(Target-A,Tangent);
                const double Distance=FVector::Dist2D(Target,A+Tangent*FMath::Clamp(Proj,0.,W));
                if(!Enclosed&&Distance>(Restore?230.:Pin?630.:2280.))continue;
                const double Offset=W>1350.?FMath::Clamp(Proj,505.,W-505.):W*.5;
                const auto P=A+Tangent*Offset;
                const double BearingError=FMath::Abs(FMath::FindDeltaAngleDegrees(S.Bearing,Out.Rotation().Yaw));
                if(Restore&&(BearingError>42.||FVector::Dist2D(P,Target)>415.))continue;
                if(!Pin&&FVector::DotProduct(Target-P,Out)<-20.)continue;
                const double Score=(Enclosed?0.:5000.)+Distance+FVector::Dist2D(P,Target)*.32+
                    (Restore?BearingError*18.:I==H.Plan.Front?-156.:0.)+
                    (Pin?0.:(1.-FVector::DotProduct(Gaze,(P-Focus).GetSafeNormal2D()))*820.);
                if(Score>=Best)continue;
                const double Floor=GroundHeight(P.X,P.Y),Z=FMath::Min(H.Cornice[I],H.Cornice[J]);
                const auto Door=P+Out*144.;
                if(Z-Floor<270.||FMath::Abs(GroundHeight(Door.X,Door.Y)-Floor)>37.)continue;
                double Asphalt=0.,DistanceToEdge=0.;
                if(StreetScenery&&StreetScenery->Pavement.Sample(FVector2D(Door),57.,Asphalt,DistanceToEdge))continue;
                NRRetail::FShop Trial;Trial.Home=true;
                const double Width=FMath::Min(1260.,2.*FMath::Min(Offset,W-Offset)-22.);
                if(!NRRetail::Fit(Trial,H,I,P,Out,Width,Z-Floor,975.,[this](double X,double Y){return GroundHeight(X,Y);}))continue;
                bool Conflict=false;
                if(Retail)for(const auto& Pair:Retail->Shops)if(NRRetail::Overlap(Trial,Pair.Value)){Conflict=true;break;}
                if(Conflict)continue;
                Match=&H;Side=I;Along=Offset;Room=MoveTemp(Trial);Best=Score;
            }
        }
    }
    if(!Match){Message=TEXT("玄関と部屋を確保できません。別の外壁か建物を選んでください");return false;}
    Room.Source=Match->Source;Room.Id=TEXT("nightrelay-home");
    NRHome::Residence(GetWorld(),Room);
    if(!Room.Actor.IsValid()){Message=TEXT("室内を準備できませんでした。現在の家はそのままです");return false;}
    ReleaseHome();
    Match->ShopSpaces.RemoveAll([](const auto& Space){return !Space.Actor.IsValid();});
    const auto Bay=NROpenings::FBay::At(Room.Start,Room.Out,Room.Width,Room.Top+3.);
    Match->ShopSpaces.Add({Room.Actor,Side,Along-Room.Width*.5,Along+Room.Width*.5,Bay});
    CityStudio->Openings.Add(Room.Source.Get(),Room.Actor.Get(),Bay);
    if(Match->ContactShell.IsValid())CityStudio->Openings.Add(Match->ContactShell.Get(),Room.Actor.Get(),Bay);
    S.Room=MoveTemp(Room);S.Assigned=true;
    if(!Restore){
        S.CenterGeo=GeographicPosition(FVector(Match->Center,S.Room.Start.Z));
        S.HomeGeo=GeographicPosition(S.Room.Start);S.Bearing=S.Room.Out.Rotation().Yaw;
    }
    TArray<NRHome::FPiece> Occupied;
    for(const auto& Item:S.Furniture){
        AActor* A=nullptr;
        if(NRHome::Fits(S.Room,Item,Occupied))A=NRHome::Furnish(GetWorld(),S.Room,Item);
        S.Pieces.Add(A);if(A)Occupied.Add(Item);
    }
    Message=FString::Printf(TEXT("マイホームを指定しました　%.1f ㎡　保管中 %d 点"),S.Room.Width*S.Room.Depth/10000.,S.Furniture.Num()-Occupied.Num());
    if(!Restore)SaveWorldLife();
    return true;
}
FString ANRGameMode::HomeSummary()const{
    if(!Life||!Life->Assigned)return TEXT("マイホーム未指定");
    const auto& S=*Life;
    if(!S.Room.Actor.IsValid())return FString::Printf(TEXT("登録済み　家具 %d 点　現地で室内を読み込みます"),S.Furniture.Num());
    int32 Placed=0;for(const auto& Piece:S.Pieces)if(Piece.IsValid())++Placed;
    return FString::Printf(TEXT("%.1f ㎡　設置 %d 点　保管 %d 点　上限 %d 点"),S.Room.Width*S.Room.Depth/10000.,Placed,S.Furniture.Num()-Placed,NRHome::Capacity);
}
bool ANRGameMode::UseHome(APlayerController* PC){
    if(!AtHome()||!PC)return false;
    auto* Visitor=Cast<ANRCharacter>(PC->GetPawn());if(!Visitor||Visitor->IsTransitManaged())return false;
    if(Life->Placing)return true;
    Visitor->RestAtHome();Life->Say(TEXT("自宅でひと息ついた　体力とスタミナが回復しました"));
    return true;
}
bool ANRGameMode::BeginDecorating(int32 Kind,FString& Message){
    if(!AtHome()){Message=TEXT("自宅の中で家具を選べます");return false;}
    auto& S=*Life;
    CancelFurnishing();
    S.Proposed={};S.Proposed.Type=FMath::Clamp(Kind,0,NRHome::Count-1);
    int32 Stored=INDEX_NONE;
    for(int32 I=0;I<S.Furniture.Num();++I)if(!S.Pieces.IsValidIndex(I)||!S.Pieces[I].IsValid()){
        if(Stored==INDEX_NONE||S.Furniture[I].Type==S.Proposed.Type)Stored=I;
        if(S.Furniture[I].Type==S.Proposed.Type)break;
    }
    if(Stored!=INDEX_NONE)S.Proposed=S.Furniture[Stored];
    else if(S.Furniture.Num()>=NRHome::Capacity){Message=TEXT("家具の上限です。近くの家具を片付けてください");return false;}
    S.Reach=146.;S.Placing=true;S.ToastUntil=0.;return true;
}
bool ANRGameMode::TakeFurniture(FString& Message){
    if(!AtHome()){Message=TEXT("自宅の中で片付けてください");return false;}
    auto* PC=GetWorld()->GetFirstPlayerController();if(!PC||!PC->GetPawn())return false;
    auto& S=*Life;
    const FVector Focus=PC->GetPawn()->GetActorLocation(),Aim=PC->GetControlRotation().Vector().GetSafeNormal2D();
    double Best=DBL_MAX;int32 Index=INDEX_NONE;
    for(int32 I=0;I<S.Pieces.Num();++I)if(auto* A=S.Pieces[I].Get()){
        const auto Delta=A->GetActorLocation()-Focus;const double Range=Delta.Size2D();
        if(Range>285.)continue;
        const double Cost=Range+155.*(1.-FVector::DotProduct(Delta.GetSafeNormal2D(),Aim));
        if(Cost<Best){Best=Cost;Index=I;}
    }
    if(Index==INDEX_NONE){Message=TEXT("片付けたい家具に近づき、正面を向いてください");return false;}
    Message=FString::Printf(TEXT("%sを片付けました"),NRHome::Label(S.Furniture[Index].Type));
    if(auto* A=S.Pieces[Index].Get())A->Destroy();
    S.Pieces.RemoveAt(Index);S.Furniture.RemoveAt(Index);SaveWorldLife();return true;
}
void ANRGameMode::TickFurnishing(ANRCharacter* Player){
    auto& S=*Life;
    if(!S.Placing)return;
    if(!AtHome()||!Player||Player->IsTransitManaged()){CancelFurnishing();return;}
    const auto Foot=S.Room.Local(Player->GetActorLocation());
    const auto Aim=FRotator(0.,Player->GetControlRotation().Yaw,0.).Vector();
    const auto Local=S.Room.Local(Player->GetActorLocation()+Aim*S.Reach);
    auto& P=S.Proposed;
    const auto R=P.Size()*.5;
    const double Half=FMath::Max(0.,S.Room.Width*.5-R.Y-19.);
    P.X=FMath::Clamp(FMath::GridSnap(Local.X,10.),-S.Room.Depth+R.X+24.,-R.X-28.);
    P.Y=FMath::Clamp(FMath::GridSnap(Local.Y,10.),-Half,Half);
    TArray<NRHome::FPiece> Occupied;Occupied.Reserve(S.Pieces.Num());
    for(int32 I=0;I<S.Pieces.Num();++I)if(S.Pieces[I].IsValid())Occupied.Add(S.Furniture[I]);
    S.Valid=NRHome::Fits(S.Room,P,Occupied,&Foot);
    if(!S.Preview.IsValid())S.Preview=NRHome::Furnish(GetWorld(),S.Room,P,true);
    if(auto* A=S.Preview.Get()){
        auto T=P.Where(S.Room);T.AddToTranslation(FVector(0.,0.,S.Valid?1.2:17.));
        A->SetActorTransform(T);
    }
}
bool ANRGameMode::FurnishingKey(FKey Key,bool Repeated){
    if(!Life||!Life->Placing)return false;
    auto& S=*Life;
    const bool Wheel=Key==EKeys::MouseScrollUp||Key==EKeys::MouseScrollDown||Key==EKeys::Gamepad_LeftShoulder||Key==EKeys::Gamepad_RightShoulder;
    const bool Rotate=Key==EKeys::R||Key==EKeys::Gamepad_FaceButton_Left;
    const bool Tint=Key==EKeys::C||Key==EKeys::Gamepad_FaceButton_Top;
    const bool Shift=Key==EKeys::Up||Key==EKeys::Down||Key==EKeys::Gamepad_DPad_Down||Key==EKeys::Gamepad_DPad_Up;
    const bool Stop=Key==EKeys::RightMouseButton||Key==EKeys::BackSpace||Key==EKeys::Gamepad_FaceButton_Right;
    const bool Commit=Key==EKeys::LeftMouseButton||Key==EKeys::Enter||Key==EKeys::Gamepad_FaceButton_Bottom;
    if(!(Wheel||Rotate||Tint||Shift||Stop||Commit))return false;
    if(Repeated&&!Shift)return true;
    if(Stop){CancelFurnishing();return true;}
    if(!AtHome()){CancelFurnishing();return true;}
    auto& P=S.Proposed;
    if(Wheel||Tint){
        if(Wheel)P.Type=(P.Type+NRHome::Count+((Key==EKeys::MouseScrollUp||Key==EKeys::Gamepad_RightShoulder)?1:-1))%NRHome::Count;
        if(Tint)P.Fabric=(P.Fabric+1)%4;
        if(auto* A=S.Preview.Get())A->Destroy();
        S.Preview.Reset();
    }
    if(Rotate)P.Turn=(P.Turn+1)%4;
    if(Shift)S.Reach=FMath::Clamp(S.Reach+((Key==EKeys::Up||Key==EKeys::Gamepad_DPad_Up)?15.:-15.),64.,326.);
    auto* PC=GetWorld()->GetFirstPlayerController();
    TickFurnishing(PC?Cast<ANRCharacter>(PC->GetPawn()):nullptr);
    if(!Commit||!S.Placing||!S.Valid)return true;
    int32 Slot=INDEX_NONE;
    for(int32 I=0;I<S.Pieces.Num();++I)if(!S.Pieces[I].IsValid()&&S.Furniture[I].Type==P.Type){Slot=I;break;}
    if(Slot==INDEX_NONE&&S.Furniture.Num()>=NRHome::Capacity){S.Say(TEXT("家具が上限に達しています。保管中の品を選んでください"));return true;}
    if(auto* A=NRHome::Furnish(GetWorld(),S.Room,P)){
        if(Slot!=INDEX_NONE){S.Furniture[Slot]=P;S.Pieces[Slot]=A;}
        else{S.Furniture.Add(P);S.Pieces.Add(A);}
        S.Say(FString::Printf(TEXT("%sを設置しました"),NRHome::Label(P.Type)));CancelFurnishing();SaveWorldLife();
    }
    return true;
}
FString ANRGameMode::FurnishingPrompt()const{
    if(!Life)return {};
    const auto& S=*Life;
    if(S.ToastUntil>FPlatformTime::Seconds())return S.Toast;
    if(S.Placing)return FString::Printf(TEXT("%s　%d/4　%s　｜　ホイール 選択　↑↓ 距離　R 回転　C 色　右クリック 取消"),
        NRHome::Label(S.Proposed.Type),S.Proposed.Fabric+1,S.Valid?TEXT("クリックで設置"):TEXT("通路・家具との間隔を確保"));
    if(AtHome())return TEXT("マイホーム　　J 休む　　 Esc › マイホーム › 家具を置く");
    if(S.Room.Actor.IsValid()){
        const auto* PC=GetWorld()->GetFirstPlayerController();
        if(PC&&PC->GetPawn()&&FVector::Dist(PC->GetPawn()->GetActorLocation(),S.Room.Entry)<345.)return TEXT("マイホーム　　そのままお入りください");
    }
    return {};
}
#include "NRLastService.inl"
void ANRGameMode::TickWorldLife(APawn* Pawn){
    LoadWorldLife();
    const double Now=FPlatformTime::Seconds();auto& S=*Life;
    if(S.Dirty&&Now>=S.NextSave)SaveWorldLife();
    if(!Pawn){S.Inside=false;CancelFurnishing();return;}
    TickSignals(Pawn);
    if(!S.Assigned)return;
    const auto Focus=Pawn->GetActorLocation();
    auto* Player=Cast<ANRCharacter>(Pawn);
    const bool Walking=Player&&!Player->IsTransitManaged()&&!Player->InWater();
    if(S.Room.Actor.IsValid()){
        S.Inside=Walking&&S.Room.Contains(S.Room.Local(Focus));
        if(!S.Inside&&(!S.Room.Source.IsValid()||!S.Room.Source->IsVisible()||
           SuppressedRegionalRoofs.Contains(S.Room.Source)||FVector::DistSquared2D(Focus,S.Room.Start)>FMath::Square(20900.))){
            ReleaseHome();S.NextTry=Now+.62;return;
        }
        NRRetail::AnimateDoor(S.Room,Focus,Walking,Now,GetWorld()->GetDeltaSeconds());
        TickFurnishing(Player);
    }else if(Now>=S.NextTry){
        if(!S.Pieces.IsEmpty()||S.Inside)ReleaseHome();
        S.NextTry=Now+.93;FVector Door;
        if(LocalPosition(S.HomeGeo,Door)&&FVector::DistSquared2D(Focus,Door)<FMath::Square(15800.)){
            FString Note;BindHome(&S.HomeGeo,true,Note);
        }
    }
}
