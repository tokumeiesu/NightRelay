// All shop coordinates are local centimetres. +X faces the street.
// The recorded name is kept for the fascia, never replaced by a guessed brand.
namespace NRRetail {
inline FLinearColor RGB(uint32 Hex){return NRCityArchitecture::Color(Hex);}
struct FProduct {
    FString Label;int32 Cost=0,Kind=0;
};
struct FDesign{
    FString Type,Name,Identity;
    FLinearColor Primary,Stripe,Text,Trim;
    bool Diner=false,Warehouse=false,Striped=false,Chain=false;
    TArray<FProduct> Items;
};
struct FCasement {
    TWeakObjectPtr<AActor> Owner;
    TWeakObjectPtr<USceneComponent> Sash,Lever;
    TWeakObjectPtr<UBoxComponent> Blocker;
    FVector Bottom=FVector::ZeroVector;
    double Width=0.,Height=0.,HandZ=0.,Fraction=0.,Direction=1.,Latch=0.;
    int32 Side=0,Bay=0,Floor=0;
    bool Swing=false,Target=false,Busy=false,Exterior=false,Latched=true,Streamed=false;
    double LastNear=0.;
    FVector Pivot()const{return Bottom+FVector(0.,-Width*.5,0.);}
    FQuat Turn(double Alpha)const{
        return FQuat(FVector::UpVector,Swing?Direction*FMath::DegreesToRadians(73.)*Alpha:0.);
    }
    FVector At(double Alpha)const{
        return Swing?Pivot()+Turn(Alpha).RotateVector(Bottom-Pivot()):Bottom-FVector(0.,Width*Alpha,0.);
    }
    FVector Grip(bool Outside)const{
        const auto Q=Turn(Fraction);
        return At(Fraction)+Q.RotateVector({Outside?8.:-8.,Width*.5-10.,HandZ});
    }
};
struct FShop {
    FString Id;
    FDesign Design;
    FVector Start=FVector::ZeroVector,Out=FVector::ForwardVector,Entry=FVector::ZeroVector;
    double Width=0.,Clear=0.,Depth=0.,Door=0.,Top=0.,Slide=0.,HoldUntil=0.;
    FVector Counter=FVector::ZeroVector;
    TWeakObjectPtr<USceneComponent> Leaves[2];
    TWeakObjectPtr<UBoxComponent> LeafBlock[2];
    TWeakObjectPtr<USceneComponent> Handles[2];
    TArray<FCasement> Windows;
    double Latch=0.,SwingSense=1.,ReleaseAt=0.;
    int32 HandleSide=1;
    bool Hinged=false,PullShut=false,Opening=false,FromStreet=true,ManualClose=false;
    bool Latched=true;
    TWeakObjectPtr<UProceduralMeshComponent> CloseDisplay;
    bool Home=false;
    bool HasClerkSpace()const{return !Home&&Depth>=508.&&Width>=398.;}
    double CheckoutX()const{return -Depth+(HasClerkSpace()?143.:84.);}
    double CheckoutY()const{return Width>490.?FMath::Min(Width*.18,302.):0.;}
    TWeakObjectPtr<UChildActorComponent> Clerk;
    FVector Local(const FVector& P)const{
        const auto V=P-Start;
        return {FVector::DotProduct(V,Out),FVector::DotProduct(V,FVector::CrossProduct(FVector::UpVector,Out)),V.Z};
    }
    bool Contains(const FVector& LocalPosition)const{
        return LocalPosition.X<12.&&LocalPosition.X>-Depth&&FMath::Abs(LocalPosition.Y)<Width*.5
            &&LocalPosition.Z>-10.&&LocalPosition.Z<Top+46.;
    }
    TWeakObjectPtr<AActor> Actor;
    TWeakObjectPtr<UProceduralMeshComponent> Source;
};
inline FString Genre(FString Category){
    Category=Category.ToLower();
    if(Category.Contains(TEXT("pharmacy"))||Category.Contains(TEXT("drug")))return TEXT("drug");
    if(Category.Contains(TEXT("fast_food"))||Category.Contains(TEXT("burger")))return TEXT("fast");
    if(Category.Contains(TEXT("restaurant"))||Category.Contains(TEXT("coffee"))||Category.Contains(TEXT("cafe")))return TEXT("food");
    if(Category.Contains(TEXT("supermarket"))||Category.Contains(TEXT("grocery"))||Category.Contains(TEXT("department_store")))return TEXT("market");
    if(Category.Contains(TEXT("home_improvement"))||Category.Contains(TEXT("hardware")))return TEXT("home");
    if(Category.Contains(TEXT("convenience")))return TEXT("mart");
    if(Category.Contains(TEXT("bakery")))return TEXT("bakery");
    if(Category.Contains(TEXT("book")))return TEXT("books");
    if(Category.Contains(TEXT("clothing")))return TEXT("clothes");
    if(Category.Contains(TEXT("florist")))return TEXT("florist");
    if(Category.Contains(TEXT("electronic")))return TEXT("electronics");
    if(Category.Contains(TEXT("sporting"))||Category.Contains(TEXT("sport_shop")))return TEXT("sports");
    if(Category.Contains(TEXT("shoe")))return TEXT("shoes");
    if(Category.Contains(TEXT("furniture")))return TEXT("furniture");
    if(Category.Contains(TEXT("mobile_phone")))return TEXT("mobile_phone");
    if(Category.Contains(TEXT("apparel"))||Category.Contains(TEXT("fashion")))return TEXT("clothes");
    if(Category.Contains(TEXT("deli"))||Category.Contains(TEXT("butcher"))||Category.Contains(TEXT("greengrocer")))return TEXT("market");
    return TEXT("store");
}
inline FDesign Design(FString GenreName,const FString& Name,const FString& Brand){
    FDesign R;R.Name=Name;
    FString Search=(Brand+TEXT(" ")+Name).ToLower();
    for(const TCHAR* Mark:{TEXT(" "),TEXT("　"),TEXT("-"),TEXT("’"),TEXT("'"),TEXT("・")})Search.ReplaceInline(Mark,TEXT(""));
    struct FChain{const TCHAR* Token;const TCHAR* Group;uint32 Color,Stripe,Ink;};
    static constexpr FChain Chains[]={
        {TEXT("セブンイレブン"),TEXT("mart"),0xf3f2e8,0xf48324,0x137049},
        {TEXT("7eleven"),TEXT("mart"),0xf3f2e8,0xf48324,0x137049},
        {TEXT("ファミリーマート"),TEXT("mart"),0xf6f8f5,0x23a354,0x0579bb},
        {TEXT("familymart"),TEXT("mart"),0xf6f8f5,0x23a354,0x0579bb},
        {TEXT("ローソン"),TEXT("mart"),0x086eae,0xe7f1f5,0xffffff},
        {TEXT("lawson"),TEXT("mart"),0x086eae,0xe7f1f5,0xffffff},
        {TEXT("ミニストップ"),TEXT("mart"),0x1264a2,0xffc941,0xffffff},
        {TEXT("デイリーヤマザキ"),TEXT("mart"),0xf2c827,0xda2521,0xa61612},
        {TEXT("セイコーマート"),TEXT("mart"),0xec7128,0xffcc4b,0xffffff},
        {TEXT("circlek"),TEXT("mart"),0xb62328,0xe78227,0xffffff},
        {TEXT("イオン"),TEXT("market"),0x93205f,0xe375ad,0xffffff},
        {TEXT("aeon"),TEXT("market"),0x93205f,0xe375ad,0xffffff},
        {TEXT("マックスバリュ"),TEXT("market"),0xac125f,0xda76a5,0xffffff},
        {TEXT("西友"),TEXT("market"),0xc72030,0xf4f2e9,0xffffff},
        {TEXT("イトーヨーカドー"),TEXT("market"),0xf4f3ea,0xd3483c,0x185590},
        {TEXT("業務スーパー"),TEXT("market"),0x008956,0xf1d02c,0xffffff},
        {TEXT("walmart"),TEXT("market"),0x045994,0xf0b429,0xffffff},
        {TEXT("tesco"),TEXT("market"),0xf4f4ed,0x164e93,0xd11f2f},
        {TEXT("carrefour"),TEXT("market"),0x164581,0xcb2735,0xffffff},
        {TEXT("costco"),TEXT("market"),0xf5f5ec,0x1c5591,0xc52136},
        {TEXT("マクドナルド"),TEXT("fast"),0x383232,0xb92520,0xffc52a},
        {TEXT("mcdonald"),TEXT("fast"),0x383232,0xb92520,0xffc52a},
        {TEXT("モスバーガー"),TEXT("fast"),0x146746,0xd3c497,0xffffff},
        {TEXT("ケンタッキー"),TEXT("fast"),0xba2031,0xffffff,0xffffff},
        {TEXT("kfc"),TEXT("fast"),0xba2031,0xffffff,0xffffff},
        {TEXT("すき家"),TEXT("fast"),0xc6272e,0xf5d147,0xffffff},
        {TEXT("松屋"),TEXT("fast"),0xf7bf25,0x15629c,0x183e5b},
        {TEXT("吉野家"),TEXT("fast"),0xe87c1b,0x252628,0x171619},
        {TEXT("サイゼリヤ"),TEXT("food"),0xa22622,0x387744,0xfff5d8},
        {TEXT("ガスト"),TEXT("food"),0x9f2221,0xf4d495,0xffffff},
        {TEXT("スターバックス"),TEXT("food"),0x134b3c,0x927452,0xffffff},
        {TEXT("starbucks"),TEXT("food"),0x134b3c,0x927452,0xffffff},
        {TEXT("burgerking"),TEXT("fast"),0x9d3422,0xe68924,0xffe7b4},
        {TEXT("カインズ"),TEXT("home"),0x134f54,0x83bc53,0xffffff},
        {TEXT("コーナン"),TEXT("home"),0x0f4f95,0xed9735,0xffffff},
        {TEXT("コメリ"),TEXT("home"),0xc0232e,0xf9efcd,0xffffff},
        {TEXT("homedepot"),TEXT("home"),0xe86621,0xee9e51,0xffffff},
        {TEXT("lowes"),TEXT("home"),0x143b74,0xc5d3e1,0xffffff},
        {TEXT("マツモトキヨシ"),TEXT("drug"),0xf6d32d,0x244990,0x153372},
        {TEXT("ウエルシア"),TEXT("drug"),0x194298,0x5d9fd5,0xffffff},
        {TEXT("スギ薬局"),TEXT("drug"),0x067644,0xec3228,0xffffff},
        {TEXT("ツルハドラッグ"),TEXT("drug"),0xfdfdf8,0x1a426e,0xd52e35},
        {TEXT("ツルハ"),TEXT("drug"),0xece9e0,0x173f80,0xc7212f},
        {TEXT("cvspharmacy"),TEXT("drug"),0xa9222b,0xf8ecea,0xffffff},
        {TEXT("walgreens"),TEXT("drug"),0xbf2d32,0xf3e3bf,0xffffff},
        {TEXT("ドンキホーテ"),TEXT("market"),0x202234,0xf6dc35,0xfff451},
        {TEXT("まいばすけっと"),TEXT("market"),0x82215b,0x70af5c,0xffffff},
        {TEXT("オーケー"),TEXT("market"),0xaf242b,0xf0ebe3,0xffffff},
        {TEXT("ヤオコー"),TEXT("market"),0x2f7956,0xd2b665,0xffffff},
        {TEXT("サミットストア"),TEXT("market"),0x256c55,0x97c87f,0xfafaf2},
        {TEXT("東急ストア"),TEXT("market"),0x205442,0xf1ad32,0xf9f5f0},
        {TEXT("ニトリ"),TEXT("furniture"),0x007e83,0x9dc443,0xffffff},
        {TEXT("ikea"),TEXT("furniture"),0x175481,0xf7cc37,0xffdf44},
        {TEXT("ココカラファイン"),TEXT("drug"),0xeef0f1,0xd62930,0x1a5890},
        {TEXT("サンドラッグ"),TEXT("drug"),0xeaeaea,0xd2302d,0x134795},
        {TEXT("ministop"),TEXT("mart"),0x13669a,0xfdc832,0xffffff},
        {TEXT("seicomart"),TEXT("mart"),0xef7118,0xf8d047,0xffffff},
        {TEXT("dailymart"),TEXT("mart"),0x203b6e,0xc73837,0xffffff},
        {TEXT("carlsjr"),TEXT("fast"),0x242325,0xc53228,0xf8d175},
        {TEXT("subwaysandwich"),TEXT("fast"),0x167847,0xd8bb48,0xffffff},
        {TEXT("ドトール"),TEXT("food"),0x312923,0xe3b143,0xf8f1da},
        {TEXT("doutorcoffee"),TEXT("food"),0x302823,0xe6b648,0xf7edda},
        {TEXT("コメダ珈琲"),TEXT("food"),0x763724,0xdb7e2e,0xffefcc},
        {TEXT("タリーズコーヒー"),TEXT("food"),0x50382e,0xb69d66,0xfcf4ea},
        {TEXT("ミスタードーナツ"),TEXT("bakery"),0x85261e,0xe79135,0xffeccc},
        {TEXT("ユニクロ"),TEXT("clothes"),0xe8e5df,0xb82026,0x262626},
        {TEXT("uniqlo"),TEXT("clothes"),0xf6f5f3,0xca2029,0x272527},
        {TEXT("無印良品"),TEXT("furniture"),0x721e2b,0xb89974,0xfffaf0},
        {TEXT("ヨドバシカメラ"),TEXT("electronics"),0x272425,0xc73825,0xfcfcf9},
        {TEXT("ビックカメラ"),TEXT("electronics"),0xe23432,0xffef63,0xfafafa},
        {TEXT("ヤマダ電機"),TEXT("electronics"),0x1c467a,0xd83828,0xfffdfe},
        {TEXT("紀伊國屋書店"),TEXT("books"),0x24436a,0xb6985c,0xfefcf1},
        {TEXT("ブックオフ"),TEXT("books"),0x164474,0xf2a21e,0xf0f2ea},
        {TEXT("bookoff"),TEXT("books"),0x164474,0xf2a21e,0xf0f2ea},
        {TEXT("sainsbury"),TEXT("market"),0xde7131,0x8d2936,0xf8f4ee},
        {TEXT("waitrose"),TEXT("market"),0x3a5145,0xa8b561,0xf6f6ea},
        {TEXT("aldi"),TEXT("market"),0x1c4774,0xf69a21,0xf6f5ef},
        {TEXT("lidl"),TEXT("market"),0x174678,0xf7d84d,0xffffff},
        {TEXT("bunnings"),TEXT("home"),0x154d4b,0xd84438,0xf8fbf3}
    };
    uint32 Base=0x2a4350,Accent=0xc69a6a,Ink=0xfff8e6;
    auto Matches=[&](const TCHAR* Token){
        if(!Search.Contains(Token))return false;
        // Short Latin fragments (ALDI inside KALDI, for instance) are not
        // sufficient evidence for re-branding a shop of another name.
        if(Token[0]>127||FCString::Strlen(Token)>6)return true;
        auto Word=[&](const FString& Source){
            const FString Value=Source.ToLower();
            const int32 N=FCString::Strlen(Token);
            const auto Latin=[](TCHAR C){return C>=TCHAR('a')&&C<=TCHAR('z');};
            for(int32 Start=0;Start<Value.Len();){
                int32 At=Value.Find(Token,ESearchCase::CaseSensitive,ESearchDir::FromStart,Start);
                if(At==INDEX_NONE)break;
                if((At==0||!Latin(Value[At-1]))&&(At+N>=Value.Len()||!Latin(Value[At+N])))return true;
                Start=At+1;
            }
            return false;
        };
        return Word(Brand)||Word(Name);
    };
    for(const auto& C:Chains)if(Matches(C.Token)){
        R.Identity=C.Token;GenreName=C.Group;Base=C.Color;Accent=C.Stripe;Ink=C.Ink;R.Chain=true;break;
    }
    R.Type=GenreName;
    R.Diner=GenreName==TEXT("food")||GenreName==TEXT("bakery")||GenreName==TEXT("fast");
    R.Warehouse=GenreName==TEXT("market")||GenreName==TEXT("home")||GenreName==TEXT("furniture");
    R.Striped=GenreName==TEXT("mart");
    if(!R.Chain){
        if(R.Diner){Base=GenreName==TEXT("fast")?0xab3123:0x553524;Accent=0xe5ba78;}
        if(R.Striped){Base=0x096c83;Accent=0x91c052;}
        if(GenreName==TEXT("drug")){Base=0x146b62;Accent=0xc5ead8;}
        if(GenreName==TEXT("market")||GenreName==TEXT("florist")){Base=0x354f33;Accent=0xcfbd76;}
        if(GenreName==TEXT("home")){Base=0x283e55;Accent=0xee8f3b;}
        if(GenreName==TEXT("bakery")){Base=0x80462e;Accent=0xe8c094;}
    }
    if(!R.Chain){
        if(GenreName==TEXT("books")){Base=0x29394f;Accent=0xcf9f52;}
        if(GenreName==TEXT("clothes")||GenreName==TEXT("shoes")){Base=0x202225;Accent=0xc0afa7;}
        if(GenreName==TEXT("electronics")||GenreName==TEXT("mobile_phone")){Base=0x274b9d;Accent=0xfbcb3d;}
    }
    R.Primary=RGB(Base);R.Stripe=RGB(Accent);R.Text=RGB(Ink);
    R.Trim=RGB(R.Diner?0x755039:R.Warehouse?0x7a8282:0x37434a);
    auto Item=[&](const TCHAR* Label,int Cost,int Kind){R.Items.Add(FProduct{Label,Cost,Kind});};
    if(GenreName==TEXT("florist")){
        Item(TEXT("季節の花束"),12,3);Item(TEXT("ハーブの鉢植え"),9,3);Item(TEXT("花の種"),4,3);
    }else if(GenreName==TEXT("books")){
        Item(TEXT("旅行ガイド"),11,3);Item(TEXT("ノート"),5,3);Item(TEXT("市街地図"),15,3);
    }else if(GenreName==TEXT("clothes")||GenreName==TEXT("shoes")){
        Item(TEXT("帆布バッグ"),12,3);Item(TEXT("キャップ"),9,3);Item(TEXT("靴下"),5,3);
    }else if(GenreName==TEXT("sports")){
        Item(TEXT("スポーツドリンク"),5,0);Item(TEXT("行動食"),7,1);Item(TEXT("スポーツタオル"),11,3);
    }else if(GenreName==TEXT("electronics")||GenreName==TEXT("mobile_phone")){
        Item(TEXT("イヤホン"),18,3);Item(TEXT("USB ケーブル"),8,3);Item(TEXT("モバイルバッテリー"),23,3);
    }else if(GenreName==TEXT("furniture")){
        Item(TEXT("デスクライト"),21,3);Item(TEXT("クッション"),13,3);Item(TEXT("食器セット"),9,3);
    }else if(GenreName==TEXT("drug")){
        Item(TEXT("救急キット"),15,2);Item(TEXT("経口補水飲料"),6,0);Item(TEXT("栄養バー"),7,1);
    }else if(GenreName==TEXT("home")){
        Item(TEXT("携帯救急セット"),16,2);Item(TEXT("天然水"),3,0);Item(TEXT("園芸用手袋"),10,3);Item(TEXT("工具箱"),25,3);
    }else if(R.Diner){
        Item(GenreName==TEXT("fast")?TEXT("バーガーセット"):GenreName==TEXT("bakery")?TEXT("焼きたてパン"):TEXT("本日のおすすめ"),10,1);
        Item(TEXT("アイスドリンク"),4,0);Item(TEXT("テイクアウト弁当"),9,1);
    }else{
        Item(TEXT("ミネラルウォーター"),3,0);Item(R.Warehouse?TEXT("季節の果物"):TEXT("お弁当"),7,1);
        Item(TEXT("救急キット"),18,2);
    }
    return R;
}
inline AActor* Root(UWorld* W,FVector Point,FRotator Angle){
    auto* A=W->SpawnActor<AActor>();if(!A)return nullptr;
    auto* Base=NewObject<USceneComponent>(A);A->AddInstanceComponent(Base);A->SetRootComponent(Base);
    Base->SetMobility(EComponentMobility::Movable);Base->RegisterComponent();A->SetActorLocationAndRotation(Point,Angle);return A;
}
inline void Caption(AActor* Owner,FVector Local,const FString& Value,double Width,double Height,FLinearColor Tint,float Yaw=0.f){
    if(Value.IsEmpty())return;
    const int32 Pixels=FMath::Clamp(Value.Len()*53+42,220,3500);
    const double Scale=FMath::Min(Height/52.,Width/Pixels);
    auto* Face=NewObject<UWidgetComponent>(Owner);Owner->AddInstanceComponent(Face);
    Face->SetupAttachment(Owner->GetRootComponent());Face->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Face->SetDrawSize(FVector2D(Pixels,84));Face->SetRelativeTransform(FTransform(FRotator(0,Yaw,0),Local,FVector(Scale)));
    Face->SetBlendMode(EWidgetBlendMode::Transparent);Face->SetManuallyRedraw(true);
    Face->SetSlateWidget(SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Center)
        [SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle(TEXT("Bold"),46)).Text(FText::FromString(Value))
         .ColorAndOpacity(FSlateColor(Tint))]);
    Face->SetCullDistance(16700.f);Face->SetCastShadow(false);Face->RegisterComponent();Face->RequestRedraw();
}
}
