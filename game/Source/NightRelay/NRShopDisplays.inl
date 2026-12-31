// Close-range details are assembled as one removable section per shop. Nothing
// here is the floor, a door, or a collision primitive required to walk inside.
namespace NRRetail {
inline void CloseRack(NRCoach::FBody& B,const FShop& S,const FLayoutBay& Bay,double H){
    using namespace Finish;
    const double L=Bay.Length,W=Bay.Width,X=Bay.X,Y=Bay.Y,Side=Bay.Side;
    const double F=Bay.FaceY(),Pitch=L/Bay.Slots();
    const auto Steel=Metal(RGB(0x899697)),Pale=RGB(0xebebe0),Dark=RGB(0x2d3132);
    if(S.Design.Diner){
        const bool Cakes=S.Design.Type==TEXT("bakery");
        const auto Cup=Cakes?RGB(0xd49b54):RGB(0xf4f0e0);
        B.Part(X,Y,H-63.,1.7,1.7,63.,Dark);
        const double Base=FMath::Max(H-81.,157.);
        Turn(B,{X,Y,Base},20.,9.,17.,Metal(RGB(0x453c37)),12);
        Turn(B,{X,Y,Base-2.5},15.,15.,2.5,Lamp(RGB(0xffd996)),12);
        for(double T:{-1.,1.}){
            B.Part(X,Y+T*26.,82.,L*.29,36.,.5,Cloth(T<0.?RGB(0x96674a):RGB(0x977f5e)));
            Turn(B,{X,Y+T*25.,82.5},9.,12.,1.5,Ceramic(Pale),10);
            Turn(B,{X,Y+T*25.,84.},4.8,6.,9.,Ceramic(Cup),9);
            Turn(B,{X,Y+T*25.,92.9},5.45,5.45,.35,RGB(0x573320),9);
            B.Part(X+14.,Y+T*32.,82.6,2.3,19.,.62,Steel);
            B.Part(X+19.,Y+T*32.,82.6,1.7,19.,.65,Steel);
        }
        B.Part(X,Y+Side*42.,82.,19.,9.,19.,Dark);
        B.Part(X,Y+Side*37.,84.,16.,1.,14.,S.Design.Stripe);
        B.Part(X,Y+Side*36.,86.,13.,1.,2.,Pale);
        for(double T:{-1.,1.})for(int32 I=0;I<5;++I)
            B.Part(X+T*(L+12.)*.414,Y-39.+I*19.5,53.,4.,1.3,40.,S.Design.Stripe);
        return;
    }
    if(Bay.Kind==ERack::Bottle){
        const int32 N=FMath::Max(2,FMath::RoundToInt(L/68.));
        for(int32 I=0;I<N;++I){
            const double U=X-L*.5+L*(I+.5)/N,P=L/N;
            B.Face({U-P*.5,F,8.},{U+P*.5,F,8.},{U+P*.5,F,181.},{U-P*.5,F,181.},RGB(0x76a9ae),true);
            B.Part(U-P*.5,F-Side*1.8,4.,3.,4.,177.,Dark);
            B.Part(U+P*.5-6.,F-Side*3.6,78.,2.8,3.,41.,Steel);
            B.Part(U-P*.5+1.,F+Side*3.,10.,1.7,2.,166.,Lamp(Pale));
        }
    }
    for(int32 R=0;R<Bay.Rows();++R){
        const double Z=Bay.Level(R);
        for(int32 K=0;K<Bay.Slots();++K){
            const double U=Bay.At(K);
            const int32 Code=Bay.Code(R,K);
            const auto Tint=ItemTone(S.Design,Code);
            if(K%2==0&&Bay.Kind!=ERack::Coat){
                B.Part(U,F-Side*1.9,Z+.3,FMath::Min(Pitch*.78,14.),.68,4.,Pale);
                B.Part(U,F-Side*2.3,Z+1.,FMath::Min(Pitch*.44,7.),.23,.92,Dark);
            }
            if(Bay.Kind==ERack::Produce){
                static const uint32 Fruit[]={0xde3926,0xf9b53c,0x91b145,0x4c8139,0xe16937};
                for(int32 I=-1;I<=1;++I){
                    const double T=U+I*Pitch*.27;
                    const double V=Y-16.*Side+(I==0?7.:0.);
                    Turn(B,{T,V,Z+19.},5.4,3.9,5.1,RGB(Fruit[Code%5]),6);
                    B.Part(T,V,Z+24.,1.1,.91,2.,RGB(0x5c6633));
                }
            }else if(Bay.Kind==ERack::Bottle&&R<4&&K%2==0){
                const double V=Y-Side*30.;
                const double Size=Code%2?15.:19.;
                Turn(B,{U,V,Z+5.},4.3,4.3,Size,Tint,7);
                Turn(B,{U,V,Z+Size+5.},4.3,1.9,4.,Tint,7);
                Turn(B,{U,V,Z+Size+9.},1.93,1.93,3.,Pale,6);
            }else if(Bay.Kind==ERack::Coat){
                B.Part(U,Y,150.,1.4,1.4,11.,Steel);
                B.Part(U,Y-Side*17.,129.,Pitch*.56,3.,14.,Cloth(Tint));
                B.Part(U,Y-Side*18.,137.,1.4,2.,8.,Pale);
            }else if(Bay.Kind==ERack::Cabinet){
                for(int32 J=0;J<3;++J){
                    B.Part(U,Y-Side*25.,Z+7.+J*30.,Pitch*.89,3.,28.,Wood(RGB(0xa87a4b)));
                    B.Part(U,Y-Side*27.,Z+27.+J*30.,21.,3.,2.,Steel);
                }
            }else if(Bay.Kind==ERack::Book){
                B.Part(U,Y-Side*29.3,Z+7.,Pitch*.79,1.,2.,Pale);
                B.Part(U,Y-Side*29.3,Z+15.,Pitch*.35,1.,4.+Code%4,Pale);
            }else if(Bay.Kind==ERack::Screen){
                for(int32 J=0;J<3;++J)B.Part(U-9.+9.*J,Y-Side*14.6,Z+21.,6.,1.,4.,Panel(J==0?Pale:ItemTone(S.Design,Code+J)));
            }else if(Bay.Kind==ERack::Flower){
                B.Part(U,Y-Side*21.,Z+7.,11.,.9,3.,Pale);
            }else if(K%2==1){
                B.Part(U,Y-27.93*Side,Z+12.,Pitch*.52,.52,1.5,Dark);
            }
        }
    }
}
inline void CloseDisplays(FShop& S){
    auto* A=S.Actor.Get();if(!A||S.CloseDisplay.IsValid())return;
    using namespace Finish;
    const double H=FMath::Clamp(S.Clear-12.,234.,S.Design.Warehouse?414.:329.);
    const double D=S.Depth,W=S.Width;
    const auto Steel=Metal(RGB(0x9eacab)),White=RGB(0xf6f4eb),Dark=RGB(0x202c31);
    NRCoach::FBody B;
    // Ceiling diffusers and recessed air returns are aligned with the floor.
    if(D>500.){
        const double AY=W>665.?0.:W*.225;
        B.Part(-D*.58,AY,H-2.6,62.,59.,3.,RGB(0xb7bebc));
        B.Part(-D*.58,AY,H-3.,55.,48.,1.,Dark);
        for(int32 K=-6;K<=6;++K)B.Part(-D*.58+4.*K,AY,H-4.1,2.6,48.,1.1,Steel);
    }
    // Four ribbed channels, floor track, anti-slip mat and interior door sensing.
    for(double Sign:{-1.,1.}){
        B.Part(17.+Sign*3.,0.,1.,1.8,S.Door+10.,.65,Dark);
        B.Part(9.,Sign*S.Door*.49,18.,4.,3.,2.3,Panel(RGB(0x84beb4)));
        B.Part(-6.,Sign*(S.Door*.5+3.),116.,3.,3.,9.,Dark);
    }
    for(int32 K=0;K<18;++K)B.Part(-96.+K*5.,0.,1.02,1.,S.Door, .26,RGB(0x455253));
    const double X=S.CheckoutX(),Y=S.CheckoutY(),Desk=FMath::Min(W*.54,316.);
    B.Part(X+18.,Y-14.,92.,24.,15.,14.,Dark);
    B.Part(X+18.,Y-14.,106.,19.,12.,1.,Steel);
    B.Part(X+19.,Y-14.,107.,14.,6.,2.,White);
    for(int32 I=0;I<4;++I)B.Part(X-2.,Y-7.,111.+I*4.,.8,18.+I%2*8.,1.45,Panel(White));
    if(Desk>163.){
        const double Side=Y-Desk*.33;
        if(S.Design.Diner||S.Design.Striped){
            B.Part(X,Side,92.,43.,48.,52.,Steel);B.Part(X+22.,Side,103.,3.,40.,31.,Dark);
            B.Part(X+22.,Side,133.,6.,44.,8.,S.Design.Primary);
            for(double T:{-1.,1.}){
                B.Part(X+23.,Side+T*10.,126.,6.,4.,8.,Steel);
                Turn(B,{X+27.,Side+T*10.,94.},4.,5.4,10.,White,8);
            }
            B.Part(X+25.,Side,92.,14.,46.,2.,Dark);
        }else{
            B.Part(X+3.,Side,92.,48.,37.,4.,Steel);
            for(double T:{-1.,1.})B.Part(X+3.,Side+T*16.,96.,46.,2.,24.,Dark);
            for(int32 I=0;I<4;++I)B.Part(X-14.+11.*I,Side,96.,9.,29.,12.+I,ItemTone(S.Design,I));
        }
    }
    Bays(S,[&](const auto& Bay){CloseRack(B,S,Bay,H);});
    auto* Mesh=Publish(B,A);
    Mesh->SetCastShadow(false);Mesh->SetCullDistance(5800.f);S.CloseDisplay=Mesh;
    if(S.HasClerkSpace()&&!S.Clerk.IsValid()){
        // The child shares the shop's lifetime, even on a region change.
        auto* Station=NewObject<UChildActorComponent>(A);
        A->AddInstanceComponent(Station);
        Station->SetupAttachment(A->GetRootComponent());
        Station->SetRelativeLocation({S.CheckoutX()-79.,S.CheckoutY()+27.,89.});
        Station->SetChildActorClass(ANRCharacter::StaticClass());
        Station->RegisterComponent();S.Clerk=Station;
        if(auto* Staff=Cast<ANRCharacter>(Station->GetChildActor()))
            Staff->WorkCounter(S.Design.Primary,GetTypeHash(S.Id));
    }
}
}
