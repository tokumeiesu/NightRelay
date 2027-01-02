// Coach bodies, seats and running gear are batched per carriage. Only
// the door leaves need independent transforms when the vehicle dwells.
namespace NRCoach {
struct FBody {
    FNRMeshData Body,Glass;
    void Face(FVector A,FVector B,FVector C,FVector D,FLinearColor Colour,bool Glazed=false){
        auto& Out=Glazed?Glass:Body;
        const auto N=FVector::CrossProduct(B-A,D-A).GetSafeNormal(),T=(B-A).GetSafeNormal();
        const int32 K=Out.V.Num();
        Out.Vertex(A,N,{0,0},Colour,T);Out.Vertex(B,N,{1,0},Colour,T);
        Out.Vertex(C,N,{1,1},Colour,T);Out.Vertex(D,N,{0,1},Colour,T);
        Out.I.Append({K,K+2,K+1,K,K+3,K+2});
    }
    void Part(double X,double Y,double Z,double L,double W,double H,FLinearColor Colour,bool Glazed=false){
        const FVector P(X-L*.5,Y-W*.5,Z),A(L,0,0),B(0,W,0),C(0,0,H);
        Face(P,P+B,P+B+A,P+A,Colour,Glazed);Face(P+C,P+A+C,P+A+B+C,P+B+C,Colour,Glazed);
        Face(P,P+A,P+A+C,P+C,Colour,Glazed);Face(P+A,P+A+B,P+A+B+C,P+A+C,Colour,Glazed);
        Face(P+A+B,P+B,P+B+C,P+A+B+C,Colour,Glazed);Face(P+B,P,P+C,P+B+C,Colour,Glazed);
    }
    void Wheel(FVector Center,double Radius,double Width,FLinearColor Paint){
        for(int32 I=0;I<20;++I){
            auto Radial=[&](int32 K){const double A=PI*K*.1;return FVector(FMath::Cos(A)*Radius,0,FMath::Sin(A)*Radius);};
            const auto X=Radial(I),Y=Radial(I+1),D=FVector(0,Width*.5,0);
            Face(Center+X-D,Center+X+D,Center+Y+D,Center+Y-D,Paint);
            Face(Center-D,Center+X-D,Center+Y-D,Center+Y-D,Paint);
            Face(Center+D,Center+Y+D,Center+X+D,Center+X+D,Paint);
        }
    }
    UProceduralMeshComponent* Publish(AActor* Owner){
        auto* Mesh=NewObject<UProceduralMeshComponent>(Owner);
        Owner->AddInstanceComponent(Mesh);Mesh->SetupAttachment(Owner->GetRootComponent());
        Mesh->SetMobility(EComponentMobility::Movable);Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Mesh->SetCanEverAffectNavigation(false);Mesh->RegisterComponent();Body.Section(Mesh,0,false);
        Mesh->SetMaterial(0,Surface());
        if(!Glass.I.IsEmpty()){
            Glass.Section(Mesh,1,false);
            auto* Mat=NamedMaterial(TEXT("M_NRTransitGlass"));Mesh->SetMaterial(1,Mat?Mat:Surface());
        }
        return Mesh;
    }
};
}
// The vestibule is hollow, including on locally imported bodies. No opaque
// interior liner covers the sliding panels or the passenger windows.
void FNRTransitScene::LineBus(AActor* Owner,const FString& Mode){
    const auto Half=NRCoachLayout::Half(Mode);
    const double Length=Half.X*2.,Width=Half.Y*2.,Height=Half.Z*2.;
    if(!Owner||!Surface())return;
    NRCoach::FBody B;const FLinearColor Floor(.09f,.104f,.116f),Edge(.92f,.69f,.107f);
    const double X=DoorX(Mode);
    B.Part(0,0,73.,Length-26.,Width-15.,4.,Floor);
    for(double S:{-1.,1.}){
        B.Part(X,S*(Width*.5-8.),75.,132.,18.,2.6,Edge);
        const auto Bar=NRCoachLayout::Rail(Mode,S,NRCoachLayout::Floor);
        B.Part(Bar.X,Bar.Y,Bar.Z,3.5,3.5,FMath::Max(20.,Height-107.),Edge);
        const double Px=NRCoachLayout::SeatX(Mode);
        B.Part(Px,S*77.,78.,9.,39.,36.,Floor);B.Part(Px,S*77.,113.,46.,41.,10.,FLinearColor(.036f,.15f,.21f));
        B.Part(Px-19.,S*77.,123.,8.,41.,57.,FLinearColor(.036f,.15f,.21f));
    }
    B.Publish(Owner);
}
USceneComponent* FNRTransitScene::DoorPanel(AActor* Owner,double Side,double Leaf,bool Bus){
    NRCoach::FBody B;
    const FLinearColor Inox(.43f,.46f,.46f),Rubber(.013f,.017f,.019f);
    B.Part(0,0,-102.,64.,6.,67.,Inox);B.Part(0,0,76.,64.,6.,26.,Inox);
    for(double X:{-29.,29.})B.Part(X,0,-35.,6.,6.,111.,Inox);
    B.Part(0,0,-35.,52.,3.,111.,FLinearColor(.085f,.15f,.176f),true);
    B.Part(-30.*Leaf,Side*3.,-101.,3.,3.,201.,Rubber);
    B.Part(0,Side*3.,-52.,58.,1.,5.,FLinearColor(.86f,.54f,.045f));
    const FLinearColor Rail=Bus?FLinearColor(.91f,.61f,.03f):Inox;
    B.Part(-21.*Leaf,-Side*8.,-45.,3.,3.,69.,Rail);
    for(double H:{-46.,23.})B.Part(-21.*Leaf,-Side*5.,H,3.,9.,2.,Rail);
    auto* Root=B.Publish(Owner);NRPanel::Block(Root,{0,0,0},{32.,4.,102.},true);
    return Root;
}
bool FNRTransitScene::BuildCoach(AActor* Owner,const FString& Mode){
    if(!Surface())return false;
    NRCoach::FBody B;
    const bool Bus=Mode==TEXT("bus"),Tram=Mode==TEXT("tram");
    const double L=Bus?550.:Tram?665.:900.,W=Bus||Tram?125.:140.,H=Bus?305.:Tram?329.:352.;
    const double Door=DoorX(Mode);
    const FLinearColor Paint=Tram?FLinearColor(.47f,.046f,.028f):Bus?FLinearColor(.017f,.245f,.29f):FLinearColor(.018f,.068f,.29f);
    const FLinearColor Dark(.012f,.018f,.023f),Seal(.028f,.033f,.04f),Inox(.37f,.404f,.44f),Cream(.76f,.74f,.65f),
        Shell=Bus||Tram?Cream:Inox,Glass(.044f,.099f,.132f),Lamp(.95f,.79f,.43f),Seat(.046f,.19f,.211f);
    B.Part(0,0,35,L*2.-40.,W*1.6,35.,Dark);
    B.Part(0,0,65.,L*2.,W*2.,12.,Seal);
    B.Part(0,0,H-16.,2.*L,2.*W,16.,Shell);
    for(int32 I=0;I<4;++I)B.Part(0,0,H+I*4.,L*2.-I*12.-15.,W*2.-I*29.-14.,4.,Inox);
    for(double D:{-1.,1.}){
        B.Part(D*L*.44,0,H+14.,185.,145.,24.,Inox);
        for(int32 I=-5;I<=5;++I)B.Part(D*L*.44+I*13.,0,H+38.,5.,112.,1.7,Seal);
        for(double Edge:{-1.,1.}){
            const double Start=Edge<0.?-L:Door+66.,End=Edge<0.?Door-66.:L;
            const double Span=End-Start,X=(End+Start)*.5;
            B.Part(X,D*(W-4.),52.,Span,8.,85.,Shell);
            B.Part(X,D*W,85.,Span,2.,Tram?48.:22.,Paint);
            B.Part(X,D*W,51.,Span,3.,7.,Dark);
            B.Part(X,D*(W-3.),137.,Span,7.,6.,Seal);
            const int32 Bays=NRCoachLayout::Bays(Span);
            for(int32 I=0;I<Bays;++I){
                const double Pitch=Span/Bays,P=Start+(I+.5)*Pitch;
                B.Part(P,D*(W-4.),143.,Pitch-6.,3.,116.,Glass,true);
                B.Part(P-Pitch*.5+4.,D*(W-3.),141.,8.,8.,121.,Seal);
                B.Part(P,D*(W-1.),234.,Pitch,3.,4.,Dark);
                B.Part(P,D*77.,78.,9.,39.,36.,Seal);B.Part(P,D*77.,113.,46.,41.,10.,Seat);
                B.Part(P-19.,D*77.,123.,8.,41.,57.,Seat);
            }
        }
        B.Part(Door,D*(W-10.),76.,134.,21.,1.6,FLinearColor(.95f,.61f,.033f));
        const auto Bar=NRCoachLayout::Rail(Mode,D,NRCoachLayout::Floor);
        B.Part(Bar.X,Bar.Y,Bar.Z,3.5,3.5,H-93.,FLinearColor(.92f,.65f,.106f));
        B.Part(0,D*(W-4.),280.,L*2.,8.,H-295.,Shell);
        for(double End:{-1.,1.}){
            const double From=End<0.?-L:Door+66.,To=End<0.?Door-66.:L;
            B.Part((From+To)*.5,D*(W-4.),259.,To-From,8.,21.,Shell);
        }
        B.Part(0,D*W,281.,L*2.,2.,10.,Paint);
        B.Part(0,D*(W-15.),H-14.,2.*L-10.,10.,5.,Lamp);
        B.Part(D*(L-5.),0,55.,10.,W*2.,93.,Paint);
        B.Part(D*(L-5.),0,148.,9.,W*2.,117.,Glass,true);
        B.Part(D*(L-5.),0,265.,10.,2.*W,H-276.,Shell);
        B.Part(D*(L+1.),0,267.,2.,137.,26.,Dark);
        B.Part(D*(L+2.),0,276.,2.,85.,6.,Lamp);
        B.Part(D*(L+1.),0,148.,2.,7.,117.,Seal);
        B.Part(D*L,0,52.,18.,2.*W,17.,Seal);
        for(double Side:{-1.,1.}){
            B.Part(D*L,Side*(W-8.),140.,13.,16.,128.,Shell);
            B.Part(D*(L+2.),Side*(W-35.),91.,6.,32.,15.,D>0.?Lamp:FLinearColor(.57f,.018f,.01f));
            for(int32 Axle=0;Axle<(Bus?1:2);++Axle){
                const double X=D*(Bus?264.:L*.68+Axle*127.),Y=Side*(W-19.),R=Bus?45.:36.;
                B.Wheel({X,Y,R},R,32.,Dark);
                B.Wheel({X,Y+Side*17.,R},R*.61,5.,Inox);
                B.Wheel({X,Y+Side*20.,R},R*.28,3.,Seal);
            }
        }
    }
    B.Publish(Owner);return true;
}

USceneComponent* FNRTransitScene::DropStep(AActor* Coach,double Side){
    NRCoach::FBody B;
    B.Part(0,0,-5.,102.,24.,5.,FLinearColor(.145f,.17f,.19f));
    B.Part(0,Side*10.5,-1.1,102.,3.,1.25,FLinearColor(.93f,.57f,.08f));
    for(int32 J=-2;J<=2;J++)B.Part(0,J*3.5,-.3,97.,.84,.51,FLinearColor(.052f,.06f,.067f));
    for(double X:{-46.,46.})B.Part(X,-Side*21.,-8.,3.5,55.,3.,FLinearColor(.21f,.23f,.25f));
    return B.Publish(Coach);
}
