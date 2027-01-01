// The façade, threshold, equipment and back room are one actor in the same
// local frame as the opening. X points out to the street, Z is finished floor.
namespace NRRetail {
inline UBoxComponent* Collider(AActor* Owner,FVector Center,FVector Extent){
    auto* C=NewObject<UBoxComponent>(Owner);Owner->AddInstanceComponent(C);
    C->SetupAttachment(Owner->GetRootComponent());C->SetRelativeLocation(Center);C->SetBoxExtent(Extent);
    C->SetCollisionEnabled(ECollisionEnabled::QueryOnly);C->SetCollisionResponseToAllChannels(ECR_Ignore);
    C->SetCollisionResponseToChannel(ECC_Pawn,ECR_Block);C->SetCollisionResponseToChannel(ECC_Camera,ECR_Block);
    C->SetCollisionResponseToChannel(ECC_Visibility,ECR_Block);
    C->SetCanEverAffectNavigation(false);C->SetGenerateOverlapEvents(false);C->RegisterComponent();
    if(Extent.Z>20.&&Extent.X<140.&&Extent.Y<140.&&!Owner->ActorHasTag(TEXT("NRPlacing"))){
        C->SetCollisionResponseToChannel(ECC_Vehicle,ECR_Block);
        NRImpact::Register(C,NRImpact::EPart::Prop);
    }
    return C;
}
inline void Light(AActor* A,FVector At,FLinearColor Tint,float Intensity,float Radius){
    auto* L=NewObject<UPointLightComponent>(A);A->AddInstanceComponent(L);L->SetupAttachment(A->GetRootComponent());
    L->SetMobility(EComponentMobility::Movable);L->SetRelativeLocation(At);
    L->SetLightColor(Tint);L->SetCastShadows(false);L->SetAttenuationRadius(Radius);
    L->SetIntensity(Intensity);L->MaxDrawDistance=6400.f;L->MaxDistanceFadeRange=1800.f;L->RegisterComponent();
}
inline void Pane(NRCoach::FBody& B,double X,double Y,double Bottom,double Width,double Top){
    const double A=Y-Width*.5,C=Y+Width*.5;
    B.Face({X,A,Bottom},{X,C,Bottom},{X,C,Top},{X,A,Top},RGB(0x627f87),true);
}
#include "NRJoinery.inl"
inline void RoomShell(AActor* A,FShop& Shop,NRCoach::FBody& B,double H,bool Warm){
    const double D=Shop.Depth,W=Shop.Width,R=W*.5;
    const auto Plaster=RGB(Warm?0xe7d9c2:0xe0e3df),Floor=Warm?Finish::Wood(RGB(0xb68964)):Finish::Ceramic(RGB(0xb7bab7)),Grout=RGB(Warm?0x6a4f3d:0x737c7b);
    const auto Trim=Warm?Finish::Wood(RGB(0x604530)):Finish::Metal(RGB(0x394550)),Inox=Finish::Metal(RGB(0x9caaa9));
    B.Part(-D*.5,0.,-33.,D,W,33.,Floor);Collider(A,{-D*.5,0.,-16.5},{D*.5,R,16.5});
    const double Pitch=Warm?23.:60.;
    for(double Y=Warm?-R+Pitch:-(FMath::FloorToDouble((R-.01)/Pitch)*Pitch);Y<R;Y+=Pitch)B.Part(-D*.5,Y,0.,D,.43,.14,Grout);
    for(double X=Warm?125.:60.;X<D;X+=Warm?125.:60.)B.Part(-X,0.,0.,.36,W,.12,Grout);
    B.Part(-D+5.,0.,0.,10.,W,H,Plaster);B.Part(-D+11.,0.,0.,3.,W,12.,Trim);
    Collider(A,{-D+5.,0.,H*.5},{5.,R,H*.5});
    B.Part(-D*.5,0.,H,D,W,9.,RGB(0xe2e0d9));Collider(A,{-D*.5,0.,H+5.},{D*.5,R,5.});
    for(double S:{-1.,1.}){
        B.Part(-D*.5,S*(R-4.),0.,D,8.,H,Plaster);
        B.Part(-D*.5,S*(R-9.),0.,D,3.,11.,Trim);
        Collider(A,{-D*.5,S*(R-4.),H*.5},{D*.5,4.,H*.5});
        B.Part(5.,S*(R-4.),-32.,44.,10.,H+36.,Trim);
        B.Part(26.,S*(R-4.),0.,4.,8.,H,Inox);
    }
    const double Door=Shop.Door=FMath::Clamp(W*.38,126.,Shop.Home?140.:190.);
    const double Head=FMath::Min(231.,Shop.Top-4.);
    Shop.Actor=A;Shop.Hinged=Shop.Home||W<519.;
    const double SideSpace=R-Door*.5;
    for(int32 I=0;I<2;++I){
        const double S=I?1.:-1.;
        const double Mid=(R+Door*.5)*.5*S;
        const double Kick=Shop.Home?66.:Warm?42.:13.;
        const int32 Bays=FMath::Clamp(FMath::RoundToInt(SideSpace/146.),1,10);
        const double P=SideSpace/Bays;
        Collider(A,{6.,Mid,Kick*.5},{6.,SideSpace*.5,Kick*.5});
        if(H>Shop.Top+.1)Collider(A,{6.,Mid,(Shop.Top+H)*.5},{6.,SideSpace*.5,(H-Shop.Top)*.5});
        B.Part(5.,Mid,-42.,26.,SideSpace,Kick+42.,Trim);B.Part(6.,Mid,Kick-5.,28.,SideSpace,5.,Inox);
        for(int32 K=0;K<Bays;++K){
            const double Y=S*(Door*.5+(K+.5)*P);
            if(Shop.Design.Warehouse&&K>2){
                Collider(A,{6.,Y,(Kick+Shop.Top)*.5},{6.,P*.5,(Shop.Top-Kick)*.5});
                B.Part(6.,Y,Kick,14.,P-2.,Shop.Top-Kick,Plaster);
                B.Part(14.,Y,Kick+24.,4.,P-2.,18.,Shop.Design.Stripe);
            }else if(P>=59.&&Shop.Top-Kick>=59.){
                FitWindow(Shop,A,B,{6.,Y,Kick},P-3.,Shop.Top-Kick,116.-Kick,Warm,P>128.);
            }else{
                Pane(B,6.,Y,Kick,P-4.,Shop.Top);
                Collider(A,{6.,Y,(Kick+Shop.Top)*.5},{4.,P*.5,(Shop.Top-Kick)*.5});
            }
            B.Part(6.,Y+S*(P*.5-2.),Kick,14.,5.,Shop.Top-Kick,Trim);
        }
        B.Part(6.,S*(Door*.5+2.),0.,16.,7.,Shop.Top,Trim);
        NRCoach::FBody Leaf;
        Pane(Leaf,0.,0.,8.,Door*.5-4.,Head-6.);
        for(double Sign:{-1.,1.})Leaf.Part(0.,Sign*(Door*.25-1.6),0.,5.,3.2,Head,Inox);
        Leaf.Part(0.,0.,0.,6.,Door*.5,10.,Trim);Leaf.Part(0.,0.,Head-6.,6.,Door*.5,6.,Trim);
        Leaf.Part(0.,0.,98.,2.,Door*.5,6.,Shop.Design.Stripe);
        FitLeaf(Shop,I,Leaf,Head);
    }
    B.Part(12.,0.,-29.,48.,Door,30.,Inox);Collider(A,{15.,0.,-14.},{20.,Door*.5,15.});
    B.Part(6.,0.,Head,36.,Door+6.,H-Head+1.,Trim);
    B.Part(21.,0.,Head,26.,Door+16.,11.,Inox);B.Part(35.,0.,Head+2.,4.,21.,8.,RGB(0x151e26));
    B.Part(4.,0.,Shop.Top,26.,W,H-Shop.Top+4.,Trim);
    Collider(A,{4.,0.,(Head+H)*.5},{10.,R,(H-Head)*.5});
    B.Part(-55.,0.,.2,94.,Door+8.,.8,RGB(0x303b3d));
    const auto White=Finish::Lamp(RGB(Warm?0xffddb4:0xf5f8f5));
    const int32 Rows=FMath::Clamp(FMath::RoundToInt(D/370.),1,5);
    const int32 Columns=W>684.?2:1;
    for(int32 J=0;J<Rows;++J)for(int32 K=0;K<Columns;++K){
        const double X=-D*(J+.5)/Rows,Y=Columns==1?0.:(K?W:-W)*.245;
        const double Length=FMath::Min(178.,D/Rows-36.);
        B.Part(X,Y,H-7.,Length,31.,7.,Inox);
        for(double S:{-1.,1.})B.Part(X,Y+S*7.,H-9.,Length-8.,9.,3.,White);
    }
    const int32 Pools=FMath::Min(3,Rows);
    for(int I=0;I<Pools;++I)
        Light(A,{-D*(I+.5)/Pools,0.,H-49.},Warm?FLinearColor(1.f,.76f,.53f):FLinearColor(.94f,.98f,1.f),
            Warm?2190.f:3670.f,float(FMath::Clamp(W*.82,561.,985.)));
}
inline void Fascia(AActor* A,FShop& Shop,NRCoach::FBody& B,double H){
    const auto& Style=Shop.Design;const double W=Shop.Width,Top=Shop.Top,Sign=H-Top;
    const auto Black=RGB(0x252f31),Steel=Finish::Metal(RGB(0xa4aba7)),White=Finish::Panel(RGB(0xf7f5e9));
    B.Part(14.,0.,Top,41.,W,Sign,Finish::Panel(Style.Primary));
    B.Part(16.,0.,H,50.,W+4.,3.,Steel);B.Part(37.,0.,Top,5.,W,4.,Style.Stripe);
    B.Part(37.,0.,H-5.,5.,W,5.,Style.Stripe);
    const FString& Id=Style.Identity;
    const bool Seven=Id==TEXT("セブンイレブン")||Id==TEXT("7eleven");
    const bool Family=Id==TEXT("ファミリーマート")||Id==TEXT("familymart");
    const bool Blue=Id==TEXT("ローソン")||Id==TEXT("lawson");
    const bool Coffee=Id==TEXT("スターバックス")||Id==TEXT("starbucks")||Id==TEXT("ドトール")||
        Id==TEXT("doutorcoffee")||Id==TEXT("コメダ珈琲")||Id==TEXT("タリーズコーヒー");
    const bool Burger=Id==TEXT("マクドナルド")||Id==TEXT("mcdonald");
    if(Seven){
        const FLinearColor Band[]={RGB(0x18764d),RGB(0xd7352e),RGB(0xf48127)};
        for(int32 I=0;I<3;++I)B.Part(38.,0.,Top+Sign*(.06+.306*I),5.,W,Sign*.266,Finish::Panel(Band[I]));
        B.Part(43.,0.,Top-.5,6.,FMath::Min(W*.72,490.),Sign+1.,White);
    }else if(Family||Blue||Style.Striped){
        B.Part(38.,0.,H-Sign*.20,5.,W,Sign*.20,Finish::Panel(Style.Stripe));
        B.Part(38.,0.,Top,5.,W,Sign*.145,Blue?White:Finish::Panel(Style.Text));
        if(Blue)B.Part(38.,0.,H-Sign*.26,5.,W,Sign*.043,RGB(0xcd3640));
    }else if(Coffee||Burger){
        const double Step=W/FMath::Max(1,FMath::RoundToInt(W/14.));
        for(double Y=-W*.5+Step*.5;Y<W*.5;Y+=Step)
            B.Part(35.,Y,Top+4.,7.,Step-1.4,Sign-9.,Finish::Wood(Coffee?RGB(0x493529):RGB(0x382e29)));
        B.Part(42.,0.,Top+4.,5.,W,4.,Style.Stripe);
    }
    const bool Drug=Style.Type==TEXT("drug")&&W>410.;
    const double Center=Drug?-Sign*.37:0.;
    Caption(A,{48.,Center,Top+Sign*(Family||Blue?.464:.5)},Style.Name,Seven?FMath::Min(W*.67,465.):W*(Drug?.76:.89),
        Sign*(Style.Striped?.48:.58),Style.Text);
    if(Drug){
        B.Part(44.,W*.429,H-Sign*.58,7.,Sign*.52,Sign*.16,Style.Text);
        B.Part(44.,W*.429,H-Sign*.76,7.,Sign*.16,Sign*.52,Style.Text);
    }
    if(Style.Diner&&!Coffee&&!Burger){
        const bool FabricBands=Style.Type==TEXT("bakery")||Id==TEXT("kfc")||Id==TEXT("ケンタッキー");
        const int32 Bays=FabricBands?FMath::Clamp(FMath::RoundToInt(W/31.),6,60):1;
        const double Pitch=W/Bays,Low=FMath::Max(211.,Top-13.),High=Top+Sign*.33;
        for(int32 I=0;I<Bays;++I){
            const double L=-W*.5+I*Pitch,U=L+Pitch;
            const auto Cloth=Finish::Cloth(I%2?RGB(0xffefd0):Style.Primary);
            B.Face({39.,L,High},{111.,L,Low+10.},{111.,U,Low+10.},{39.,U,High},Cloth);
            B.Face({39.,U,High-1.},{111.,U,Low+9.},{111.,L,Low+9.},{39.,L,High-1.},Finish::Cloth(RGB(0x886952)));
            B.Part(111.,(L+U)*.5,Low,3.,Pitch,10.,Cloth);
        }
        B.Part(111.,0.,Low,4.,W,2.,Style.Stripe);
        for(double S:{-1.,1.})B.Part(73.,S*(W*.5-4.),Low+5.,78.,3.,3.,Steel);
    }else{
        B.Part(49.,0.,Top-4.,Style.Warehouse?132.:78.,W,6.,Style.Trim);
        B.Part(66.,0.,Top-7.,11.,W*.86,3.,Finish::Lamp(RGB(0xffefda)));
    }
    for(double S:{-1.,1.}){
        if(Style.Diner&&W>500.)for(int J=0;J<5;++J)B.Part(18.,S*(W*.5-9.-J*7.),10.,12.,4.,Top-11.,Style.Trim);
        if(Style.Diner&&W>555.){
            B.Part(40.,S*(W*.5-38.),164.,21.,18.,39.,Finish::Lamp(RGB(0xf2cb85)));
            B.Part(40.,S*(W*.5-38.),203.,24.,24.,6.,Black);
        }
    }
    Light(A,{118.,0.,Top+5.},Style.Diner?FLinearColor(1.f,.74f,.55f):FLinearColor(.82f,.94f,1.f),Style.Warehouse?670.f:315.f,345.f);
}
inline void SalesFloor(AActor* A,FShop& Shop,NRCoach::FBody& B,double H){
    const auto& Style=Shop.Design;const double D=Shop.Depth,W=Shop.Width;
    const auto Steel=Finish::Metal(RGB(0xb7c1be)),Seal=RGB(0x273536),Oak=Finish::Wood(RGB(0x90613d)),White=RGB(0xf6f5e7);
    const double X=Shop.CheckoutX(),Y=Shop.CheckoutY(),Desk=FMath::Min(W*.54,316.);
    B.Part(X,Y,0.,68.,Desk,86.,Style.Trim);B.Part(X,Y,86.,74.,Desk+4.,6.,White);
    B.Part(X+35.,Y,63.,4.,Desk,12.,Style.Stripe);
    B.Part(X,Y,92.,25.,38.,5.,Seal);B.Part(X-6.,Y,97.,5.,8.,19.,Steel);
    B.Part(X-6.,Y,105.,5.,43.,27.,Seal);B.Part(X-3.,Y,108.,1.,38.,21.,Finish::Panel(RGB(0x70bcb2)));
    B.Part(X+12.,Y+Desk*.29,92.,21.,16.,11.,Seal);B.Part(X+12.,Y+Desk*.29,103.,20.,15.,2.,RGB(0x549dd4));
    Collider(A,{X,Y,46.},{37.,Desk*.5,46.});Shop.Counter=Shop.Start+Shop.Out*(X+37.)+FVector::CrossProduct(FVector::UpVector,Shop.Out)*Y;
    const double Header=FMath::Min(W*.64,232.);
    B.Part(X,Y,H-57.,8.,Header,36.,Style.Primary);
    for(double S:{-1.,1.})B.Part(X,Y+S*Header*.36,H-22.,3.,3.,22.,Steel);
    Caption(A,{X+5.,Y,H-39.},Style.Diner?TEXT("ORDER    J"):TEXT("CHECKOUT    J"),Header*.9,18.,Style.Text);
    B.Part(-D+11.,-W*.22,H*.52,3.,W*.36,H*.28,Style.Primary);
    B.Part(-D+13.,-W*.22,H*.52,3.,W*.36,H*.04,Style.Stripe);
    FNRPlanting Flowers;
    Bays(Shop,[&](const FLayoutBay& Bay){
        const double SX=Bay.X,SY=Bay.Y,Width=Bay.Width,Length=Bay.Length+12.;
        if(Style.Diner){
            B.Part(SX,SY,0.,18.,56.,76.,Steel);B.Part(SX,SY,76.,Length*.4,Width,6.,Oak);
            for(double S:{-1.,1.}){
                B.Part(SX+S*Length*.33,SY,0.,Length*.23,Width,41.,Finish::Cloth(Style.Primary));
                B.Part(SX+S*Length*.43,SY,41.,11.,Width,56.,Finish::Cloth(Style.Trim));
                B.Part(SX+S*Length*.11,SY,82.,9.,10.,15.,White);
            }
            Collider(A,{SX,SY,47.},{Length*.46,Width*.5,47.});
        }else{
            Fixture(B,Style,Bay,Flowers,A->GetActorTransform());
            const double RackHeight=Bay.Kind==ERack::Produce?119.:Bay.Kind==ERack::Bottle?203.:190.;
            Collider(A,{SX,SY,RackHeight*.5},{Bay.Length*.5,Width*.5,RackHeight*.5});
        }
    });
    if(!Flowers.Items.IsEmpty())if(auto* City=A->GetWorld()->GetAuthGameMode<ANRGameMode>())City->IndoorPlants(A,MoveTemp(Flowers));
    // Low stock along the glass leaves the view of the counter and circulation open.
    if(!Style.Diner&&W>594.)for(double S:{-1.,1.}){
        const double L=FMath::Min(290.,(W-Shop.Door)*.5-61.),T=S*(W*.5-L*.5-20.);
        for(int Row=0;Row<3;++Row){
            B.Part(-24.,T,15.+Row*31.,41.,L,4.,Steel);
            for(int K=0;K<9;++K)B.Part(-24.,T+L/9.*(K-4),19.+Row*31.,24.,L/10.,12.+4.*(K%4),ItemTone(Style,K+Row*11));
        }
        Collider(A,{-24.,T,48.},{21.,L*.5,48.});
    }
}
inline void Frontage(UWorld* World,FShop& Shop){
    auto* Actor=Root(World,Shop.Start,Shop.Out.Rotation());if(!Actor)return;
    Shop.Actor=Actor;Actor->Tags.AddUnique(TEXT("NRWalkInStore"));
    NRCoach::FBody B;
    const double H=FMath::Clamp(Shop.Clear-12.,234.,Shop.Design.Warehouse?414.:329.);
    Shop.Top=FMath::Max(211.,H-FMath::Min(Shop.Design.Warehouse?110.:72.,H-211.));
    RoomShell(Actor,Shop,B,H,Shop.Design.Diner);
    Fascia(Actor,Shop,B,H);
    SalesFloor(Actor,Shop,B,H);
    Finish::Publish(B,Actor)->SetCullDistance(33000.f);
}
}
