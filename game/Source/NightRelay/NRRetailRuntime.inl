#include "NRRetailDesign.inl"
#include "NRBuildingFit.inl"
#include "NRShopFinish.inl"
#include "NRShopPlan.inl"
#include "NRShopArchitecture.inl"
#include "NRShopDisplays.inl"

struct ANRGameMode::FRetailState{
    TMap<FString,NRRetail::FShop> Shops;
    TWeakObjectPtr<AActor> Room;
    TWeakObjectPtr<ANRCharacter> Shopper;
    NRRetail::FDesign Inside;
    FString Nearest,Notice,Machine;
    TMap<FString,FVector> DrinksAt;
    FVector Counter=FVector::ZeroVector;
    double Next=0.,Until=0.;
    int32 Choice=0;
    double DetailNext=0.;
    void Feedback(FString S){Notice=MoveTemp(S);Until=FPlatformTime::Seconds()+2.2;}
    void Leave(){
        Shopper.Reset();Room.Reset();Nearest.Empty();Notice.Empty();
    }
};
void ANRGameMode::ClearRetail(){
    if(!Retail)return;
    Retail->Leave();
    for(auto& It:Retail->Shops)if(auto* A=It.Value.Actor.Get())A->Destroy();
    Retail.Reset();
}
bool ANRGameMode::InShop()const{return Retail&&Retail->Room.IsValid();}
bool ANRGameMode::RetailDoor(APlayerController* PC){
    if(!Retail||!PC)return false;
    auto* C=Cast<ANRCharacter>(PC->GetPawn());
    if(!C||TransitScene.IsRiding()||IsMapBusy())return false;
    return InShop();
}
void ANRGameMode::RegisterDrinks(const FString& Id,const FVector& At){
    if(!Retail)Retail=MakeShared<FRetailState>();
    Retail->DrinksAt.Add(Id,At);
}
bool ANRGameMode::VendingBuy(APlayerController* PC){
    if(!PC||!Retail||InShop()||TransitScene.IsRiding())return false;
    const FVector* Site=Retail->DrinksAt.Find(Retail->Machine);
    auto* C=Cast<ANRCharacter>(PC->GetPawn());
    if(!Site||!C||FVector::Dist(C->GetActorLocation(),*Site)>213.)return false;
    if(C->BuySupply(ContextWallet,0,3))Retail->Feedback(FString::Printf(TEXT("飲料を購入    /    残高 %d CR    B で使用"),ContextWallet.credits));
    else Retail->Feedback(TEXT("所持金と飲料の空きを確認してください"));
    return true;
}
bool ANRGameMode::RetailBuy(APlayerController* PC){
    if(!InShop()||!PC)return false;
    auto* C=Retail->Shopper.Get();
    if(!C||PC->GetPawn()!=C||!Retail->Inside.Items.IsValidIndex(Retail->Choice))return false;
    if(FVector::Dist2D(C->GetActorLocation(),Retail->Counter)>260.){
        Retail->Feedback(TEXT("レジに近づいてください"));return true;
    }
    const auto& Product=Retail->Inside.Items[Retail->Choice];
    if(ContextWallet.credits<Product.Cost){Retail->Feedback(TEXT("所持金が足りません"));return true;}
    auto Sold=[&]{
        for(const auto& Pair:Retail->Shops)if(Pair.Value.Actor==Retail->Room){
            if(const auto* Clerk=Pair.Value.Clerk.Get())
                if(auto* Employee=Cast<ANRCharacter>(Clerk->GetChildActor()))Employee->AcknowledgeSale();
            break;
        }
    };
    if(Product.Kind==3){
        auto& Quantity=OwnedGoods.FindOrAdd(Product.Label);
        if(Quantity>=9||C->Gear().health<=0.){Retail->Feedback(TEXT("購入できません。所持数をご確認ください"));return true;}
        ContextWallet.credits-=Product.Cost;++Quantity;Sold();
        Retail->Feedback(FString::Printf(TEXT("%s を購入    /    所持数 %d"),*Product.Label,Quantity));return true;
    }
    if(!C->BuySupply(ContextWallet,Product.Kind,Product.Cost)){
        Retail->Feedback(TEXT("購入できません。所持数をご確認ください"));return true;
    }
    Sold();Retail->Feedback(Product.Label+TEXT(" を購入しました"));return true;
}
FNRShopLedger ANRGameMode::ReadBag(const ANRCharacter& Player)const{
    FNRShopLedger Bag;
    Bag.Credits=ContextWallet.credits;Bag.Goods=OwnedGoods;
    Bag.Drinks=Player.DrinkCount();Bag.Meals=Player.MealCount();
    return Bag;
}
void ANRGameMode::ApplyBag(ANRCharacter& Player,const FNRShopLedger& Bag){
    Player.RestoreFood(Bag.Drinks,Bag.Meals);OwnedGoods=Bag.Goods;ContextWallet.credits=Bag.Credits;
}
bool ANRGameMode::ReadCheckout(FNRShopScreen& Out)const{
    if(!InShop()||!Retail->Shopper.IsValid())return false;
    const auto* Customer=Retail->Shopper.Get();
    const auto& Style=Retail->Inside;
    Out.Name=Style.Name;Out.Selection=Retail->Choice;Out.Credits=ContextWallet.credits;
    Out.Distance=FVector::Dist2D(Customer->GetActorLocation(),Retail->Counter)*.01;
    Out.AtCounter=Out.Distance<=2.6;
    if(Retail->Until>FPlatformTime::Seconds())Out.Message=Retail->Notice;
    for(const auto& P:Style.Items){
        const int32 Count=P.Kind==0?Customer->DrinkCount():P.Kind==1?Customer->MealCount():
            P.Kind==2?Customer->Gear().medkits:OwnedGoods.FindRef(P.Label);
        Out.Items.Add(FNRShopScreen::FRow{P.Label,P.Cost,Count,P.Kind==2?5:9});
    }
    return Out.Items.IsValidIndex(Out.Selection);
}
bool ANRGameMode::CheckoutKey(FKey Key,bool Repeat,APlayerController* PC){
    if(!InShop()||!PC||!Retail->Shopper.IsValid()||PC->GetPawn()!=Retail->Shopper.Get())return false;
    const int32 N=Retail->Inside.Items.Num();
    if(!N)return false;
    const bool Previous=Key==EKeys::Left||Key==EKeys::Gamepad_DPad_Left;
    const bool Next=Key==EKeys::Right||Key==EKeys::Gamepad_DPad_Right;
    if(Previous||Next){
        Retail->Choice=(Retail->Choice+N+(Previous?-1:1))%N;
        Retail->Notice.Empty();return true;
    }
    if(Key==EKeys::Gamepad_FaceButton_Right||Key==EKeys::J){
        if(!Repeat)RetailBuy(PC);
        return true;
    }
    return false;
}
FString ANRGameMode::ShopMessage(bool Detail)const{
    if(!Retail||Detail)return {};
    if(Retail->Until>FPlatformTime::Seconds()&&!Retail->Notice.IsEmpty())return Retail->Notice;
    if(!Retail->Machine.IsEmpty())return TEXT("J    飲料を買う    /    3 CR");
    if(const auto* Shop=Retail->Shops.Find(Retail->Nearest))return Shop->Design.Name+TEXT("    /    玄関から入る");
    return {};
}
void ANRGameMode::TickRetail(APawn* Pawn){
    if(!Retail)Retail=MakeShared<FRetailState>();
    auto& State=*Retail;
    auto* C=Cast<ANRCharacter>(Pawn);
    auto* PC=GetWorld()->GetFirstPlayerController();
    if(State.Shopper.IsValid()&&(!InShop()||State.Shopper.Get()!=C))State.Leave();
    if(!PC||!Pawn||bEarthPreview||bTunnelLocalGeo)return;
    const FVector Focus=Pawn->GetActorLocation();
    const double Now=FPlatformTime::Seconds();
    const bool Walking=C&&!C->IsTransitManaged()&&!TransitScene.IsRiding();
    bool InsideRoom=false;
    NRRetail::FShop* DetailTarget=nullptr;
    double DetailDistance=FMath::Square(3650.);
    int32 FineCount=0;
    State.Nearest.Empty();State.Machine.Empty();double Nearest=295.;
    for(auto& Pair:State.Shops){
        auto& Shop=Pair.Value;
        if(!Shop.Actor.IsValid()||!Shop.Source.IsValid())continue;
        NRRetail::AnimateDoor(Shop,Focus,Walking,Now,GetWorld()->DeltaTimeSeconds);
        const double DoorDistance=FVector::DistSquared(Focus,Shop.Entry);
        if(auto* Fine=Shop.CloseDisplay.Get()){
            if(DoorDistance>FMath::Square(5500.)){
                Fine->DestroyComponent();Shop.CloseDisplay.Reset();
                if(auto* Staff=Shop.Clerk.Get())Staff->DestroyComponent();
                Shop.Clerk.Reset();
            }else ++FineCount;
        }else if(DoorDistance<DetailDistance){
            DetailTarget=&Shop;DetailDistance=DoorDistance;
        }
        if(!Walking)continue;
        const auto Local=Shop.Local(Focus);
        if(Shop.Contains(Local)){
            InsideRoom=true;
            if(State.Room!=Shop.Actor){
                State.Room=Shop.Actor;State.Shopper=C;State.Counter=Shop.Counter;
                State.Inside=Shop.Design;State.Choice=0;State.Notice.Empty();
            }
        }
        if(Local.X>=-120.&&FMath::Abs(Local.Y)<Shop.Door*.5+108.){
            const double D=FVector::Dist(Focus,Shop.Entry);
            if(D<Nearest){Nearest=D;State.Nearest=Pair.Key;}
        }
    }
    if(DetailTarget&&Now>State.DetailNext&&(FineCount<9||DetailDistance<FMath::Square(1230.))){
        State.DetailNext=Now+.072;NRRetail::CloseDisplays(*DetailTarget);
    }
    if(!InsideRoom&&InShop())State.Leave();
    const auto* Hud=Cast<ANRHUD>(PC->GetHUD());
    const bool Menu=Hud&&(Hud->IsMapOpen()||Hud->IsEquipmentOpen()||Hud->IsMenuOpen());
    if(C&&!Menu&&!TransitScene.IsRiding()&&PC->WasInputKeyJustPressed(EKeys::B)){
        const auto Used=C->UseSupply();
        State.Feedback(FString::Printf(TEXT("%s   /   飲み物 %d    食事 %d"),
            Used==1?TEXT("食事で体力が回復しました"):Used==2?TEXT("飲み物でスタミナが回復しました"):TEXT("使用できる補給品がないか、回復の必要がありません"),
            C->DrinkCount(),C->MealCount()));
    }
    if(InShop()&&!C){State.Leave();return;}
    if(C&&!TransitScene.IsRiding())for(auto It=State.DrinksAt.CreateIterator();It;++It){
        const double D=FVector::Distance(It.Value(),Focus);
        if(D>48000.){It.RemoveCurrent();continue;}
        if(D<205.)State.Machine=It.Key();
    }

    if(Now<State.Next||!CityStudio||!HasTerrain())return;
    State.Next=Now+.42;
    struct FCandidate{FString Id,Name,Brand,Type;FVector At;double Dist;};
    TArray<FCandidate> Candidates;
    const auto Here=GeographicPosition(Focus);
    auto Add=[&](const FVector2D& Geo,const FString& Id,const FString& Name,const FString& Brand,const FString& Type){
        if(Name.IsEmpty()||NRWorldContext::DistanceMeters(Geo.X,Geo.Y,Here.X,Here.Y)>258.)return;
        FVector Pos;if(!LocalPosition(Geo,Pos))return;
        Candidates.Add({Id,Name,Brand,Type,Pos,FVector::DistSquared2D(Pos,Focus)});
    };
    for(const auto& R:RoadFixtureRows)if(R.Use.StartsWith(TEXT("retail:"))&&!R.Shape.IsEmpty())
        Add(R.Shape[0],R.Id,R.Label,R.Secondary,R.Use.Mid(7));
    for(const auto& Place:Facilities)if(Place.Role==TEXT("retail")||Place.Category==TEXT("pharmacy"))
        Add(Place.Geo,Place.Id,Place.Name,FString(),NRRetail::Genre(Place.Category));
    // A broad place category may omit the retail role entirely. Only
    // recognized chain labels qualify here, never a generic name guess.
    for(const auto& Label:PlaceMapNames){
        if(Label.bVisit||Label.bBuilding||Label.Name.IsEmpty()||
            NRWorldContext::DistanceMeters(Here.X,Here.Y,Label.Geo.X,Label.Geo.Y)>258.||
            Candidates.ContainsByPredicate([&](const auto& E){return E.Id==Label.Id;}))continue;
        const auto Profile=NRRetail::Design(TEXT("store"),Label.Name,FString());
        if(Profile.Chain)Add(Label.Geo,Label.Id,Label.Name,FString(),Profile.Type);
    }
    Candidates.Sort([](const FCandidate& A,const FCandidate& B){return A.Dist==B.Dist?A.Id<B.Id:A.Dist<B.Dist;});
    for(auto It=State.Shops.CreateIterator();It;++It){
        auto& Shop=It.Value();
        if(InShop()&&State.Room==Shop.Actor)continue;
        if(!Shop.Actor.IsValid()||!Shop.Source.IsValid()||!Shop.Source->IsVisible()||
           SuppressedRegionalRoofs.Contains(Shop.Source)||FVector::Dist2D(Focus,Shop.Entry)>29000.){
            if(auto* A=Shop.Actor.Get())A->Destroy();It.RemoveCurrent();
        }
    }
    int32 Created=0;
    const auto Deadline=FPlatformTime::Seconds()+Pacing.Slice(.003,.00048);
    for(const auto& RetailOffer:Candidates){
        if(Created>=3||State.Shops.Num()>=58||FPlatformTime::Seconds()>Deadline)break;
        if(State.Shops.Contains(RetailOffer.Id))continue;
        const FVector2D Point(RetailOffer.At);
        const auto Cell=FCityStudio::At(Point);
        double Best=DBL_MAX;
        NRCityArchitecture::FHouse* Match=nullptr;
        int32 MatchedSide=INDEX_NONE;double CenterAlong=0.;

        const auto Style=NRRetail::Design(RetailOffer.Type,RetailOffer.Name,RetailOffer.Brand);
        const double DesiredWidth=Style.Warehouse?2450.:Style.Diner?1080.:Style.Striped?1480.:960.;
        const double DesiredDepth=Style.Warehouse?1740.:Style.Diner?940.:1140.;
        NRRetail::FShop Shop;Shop.Design=Style;
        for(int DX=-2;DX<=2;++DX)for(int DY=-2;DY<=2;++DY){
            auto* Block=CityStudio->Blocks.Find(Cell+FIntPoint(DX,DY));if(!Block)continue;
            for(auto& H:Block->Rows){
                if(!H.Composite&&SuppressedRegionalRoofs.Contains(H.Source))continue;
                if(!H.Source.IsValid()||!H.Source->IsVisible()||(H.Center-Point).Size()>H.Radius+1060.||HomeReserved(H.Center))continue;
                bool Contains=false;
                double NearestWall=DBL_MAX;
                for(int I=0;I<H.Base.Num();++I){
                    const FVector2D A(H.Base[I]),B(H.Base[(I+1)%H.Base.Num()]);
                    if((A.Y>Point.Y)!=(B.Y>Point.Y)&&Point.X<(B.X-A.X)*(Point.Y-A.Y)/(B.Y-A.Y)+A.X)Contains=!Contains;
                    NearestWall=FMath::Min(NearestWall,(Point-FMath::Lerp(A,B,NRStreets::TAlong(Point,A,B))).Size());
                }
                if(!Contains&&NearestWall>(H.Plan.Kind==3?940.:405.))continue;
                for(int I=0;I<H.Base.Num();++I){
                    if(H.Plan.Shared(I)||(H.Protected.IsValidIndex(I)&&H.Protected[I]))continue;
                    const int J=(I+1)%H.Base.Num();
                    const auto A=H.Base[H.Reverse?J:I],B=H.Base[H.Reverse?I:J];
                    const double W=FVector::Dist2D(A,B);
                    if(W<289.)continue;
                    const auto Tangent=(B-A).GetSafeNormal2D(),Out=FVector::CrossProduct(Tangent,FVector::UpVector);
                    const double Z=FMath::Min(H.Cornice[I],H.Cornice[J]);
                    const double Project=FVector::DotProduct(RetailOffer.At-A,Tangent);
                    const double Offset=W>1280.?FMath::Clamp(Project,370.,W-370.):W*.5;
                    const auto P=A+Tangent*Offset;
                    const double Base=GroundHeight(P.X,P.Y);
                    if(Z-Base<275.)continue;
                    const auto Door=P+Out*150.;
                    double Asphalt=0.,Distance=0.;
                    if(StreetScenery.IsValid()&&StreetScenery->Pavement.Sample(FVector2D(Door),52.,Asphalt,Distance))continue;
                    const double Score=(Contains?0.:20000.)+FVector::Dist2D(P,RetailOffer.At)+
                        (I==H.Plan.Front?-1200.:0.)+(H.Plan.Kind==3?-355.:0.);
                    if(Score>=Best)continue;
                    double Available=FMath::Min(DesiredWidth,2.*FMath::Min(Offset,W-Offset)-18.);
                    for(const auto& Existing:H.ShopSpaces)if(Existing.Actor.IsValid()&&!Existing.Actor->ActorHasTag(TEXT("NRThrough"))&&Existing.Side==I){
                        const double Gap=FMath::Max(Existing.L-Offset,Offset-Existing.R);
                        Available=FMath::Min(Available,Gap*2.-14.);
                    }
                    NRRetail::FShop Trial;
                    if(!NRRetail::Fit(Trial,H,I,P,Out,Available,Z-Base,DesiredDepth,
                        [this](double X,double Y){return GroundHeight(X,Y);}))continue;
                    bool Conflict=false;
                    for(const auto& Pair:State.Shops){
                        const auto& Other=Pair.Value;
                        if((Other.Design.Name==RetailOffer.Name&&FVector::Dist2D(Trial.Start,Other.Start)<1680.)||
                            NRRetail::Overlap(Trial,Other)){Conflict=true;break;}
                    }
                    if(Conflict)continue;
                    Shop=MoveTemp(Trial);Shop.Design=Style;
                    Best=Score;Match=&H;MatchedSide=I;CenterAlong=Offset;
                }
            }
        }
        if(!Match)continue;
        Shop.Id=RetailOffer.Id;Shop.Source=Match->Source;
        NRRetail::Frontage(GetWorld(),Shop);
        if(Shop.Actor.IsValid()){
            if(Style.Striped||Style.Warehouse||Style.Type==TEXT("fast")||Style.Type==TEXT("market")||
               Style.Type==TEXT("mart")||Style.Type==TEXT("home")||Style.Type==TEXT("drug")||Style.Type==TEXT("pharmacy"))
                Shop.Actor->Tags.AddUnique(FName(TEXT("NRRetailForecourt")));
            Match->ShopSpaces.RemoveAll([](const auto& Space){return !Space.Actor.IsValid();});
            const auto Bay=NROpenings::FBay::At(Shop.Start,Shop.Out,Shop.Width,Shop.Top+3.);
            Match->ShopSpaces.Add({Shop.Actor,MatchedSide,CenterAlong-Shop.Width*.5,CenterAlong+Shop.Width*.5,Bay});
            CityStudio->Openings.Add(Shop.Source.Get(),Shop.Actor.Get(),Bay);
    if(Match->ContactShell.IsValid())CityStudio->Openings.Add(Match->ContactShell.Get(),Shop.Actor.Get(),Bay);
            State.Shops.Add(RetailOffer.Id,MoveTemp(Shop));++Created;
        }
    }
}
