// A home has a geographic doorway and local furniture coordinates. No hidden
// room, sublevel transfer or saved world-space actor reference is involved.
namespace NRHome {
using namespace NRRetail;
constexpr int32 Count=9,Capacity=36;
struct FPiece{
    int32 Type=0,Turn=0,Fabric=0;
    double X=0.,Y=0.;
    FVector2D Size()const{
        constexpr double Extents[][2]={{88,174},{62,102},{38,107},{190,108},{54,55},{75,72},{62,134},{46,87},{47,47}};
        const int32 N=FMath::Clamp(Type,0,Count-1);
        return (Turn%2)?FVector2D(Extents[N][1],Extents[N][0]):FVector2D(Extents[N][0],Extents[N][1]);
    }
    FTransform Where(const FShop& Room)const{
        return FTransform(FRotator(0.,Room.Out.Rotation().Yaw+Turn*90.,0.),
            Room.Start+Room.Out*X+FVector::CrossProduct(FVector::UpVector,Room.Out)*Y+FVector::UpVector*.5);
    }
};
inline const TCHAR* Label(int32 Kind){
    static const TCHAR* Names[]={TEXT("二人掛けソファ"),TEXT("ローテーブル"),TEXT("本棚"),TEXT("ベッド"),TEXT("フロアライト"),
        TEXT("ラウンジチェア"),TEXT("作業机"),TEXT("レコード棚"),TEXT("観葉植物")};
    return Names[FMath::Clamp(Kind,0,Count-1)];
}
inline bool Fits(const FShop& Room,const FPiece& P,const TArray<FPiece>& Others,const FVector* Player=nullptr){
    const auto R=P.Size()*.5;
    if(P.X+R.X>-26.||P.X-R.X<-Room.Depth+21.||FMath::Abs(P.Y)+R.Y>Room.Width*.5-17.)return false;
    // Keep the door sweep and a central path into the room unobstructed.
    if(P.X+R.X>-FMath::Min(Room.Depth*.52,256.)&&FMath::Abs(P.Y)-R.Y<83.)return false;
    if(Player&&FMath::Abs(P.X-Player->X)<R.X+44.&&FMath::Abs(P.Y-Player->Y)<R.Y+44.)return false;
    for(const auto& Q:Others){
        const auto A=Q.Size()*.5;
        if(FMath::Abs(Q.X-P.X)<R.X+A.X+3.&&FMath::Abs(Q.Y-P.Y)<R.Y+A.Y+3.)return false;
    }
    return true;
}
inline AActor* Furnish(UWorld* W,const FShop& Room,const FPiece& P,bool Ghost=false){
    const auto T=P.Where(Room);
    auto* A=Root(W,T.GetLocation(),T.Rotator());
    if(!A)return nullptr;
    A->Tags.AddUnique(Ghost?FName(TEXT("NRPlacing")):FName(TEXT("NRFurniture")));
    const auto Mahogany=RGB(0x714b35),Oak=RGB(0xaf805b),Ink=RGB(0x26323a),Stone=RGB(0xc5ba9e);
    const auto Gold=RGB(0xbb9850),Linen=RGB(0xe9e2ce);
    const auto Fabric=P.Fabric==1?RGB(0xa14f38):P.Fabric==2?RGB(0xc7ae8f):P.Fabric==3?RGB(0x4b586c):RGB(0x356462);
    NRCoach::FBody B;
    auto Part=[&](double X,double Y,double Z,double U,double V,double H,FLinearColor Colour){B.Part(X,Y,Z,U,V,H,Colour);};
    auto Legs=[&](double X,double Y,double H,double R,FLinearColor Tone){
        for(double I:{-1.,1.})for(double J:{-1.,1.}){
            Part(X*I,Y*J,0.,R,R,H,Tone);Part(X*I,Y*J,.2,R+.2,R+.2,2.7,Gold);
        }
    };
    auto Records=[&](double X,double Y,double Z,int N){
        double Cursor=Y;
        for(int32 I=0;I<N;++I){
            const double Thick=2.2+(I*13%7)*.37;
            const auto Tint=RGB(I%4==0?0xdfd5b8:I%5==2?0x944e39:I%3==1?0x3a5866:0x474239);
            Part(X,Cursor,Z,19.-(I%4),Thick,19.+(I*17)%9,Tint);
            Part(X+9.7-(I%4)*.5,Cursor,Z+5.,.3,Thick-.4,1.5,Stone);
            Cursor+=Thick+.4;
        }
    };
    auto Planter=[&](double X,double Y,double Z,double K){
        Part(X,Y,Z,23*K,23*K,21*K,Stone);Part(X,Y,Z+19*K,25*K,25*K,4*K,Linen);
        Part(X,Y,Z+23*K,22*K,22*K,.8*K,Mahogany);
        if(!Ghost)if(auto* City=W->GetAuthGameMode<ANRGameMode>()){
            FNRPlanting Seed;
            Seed.Add(P.Fabric&1?ENRPlant::Agave:ENRPlant::Cyperus,T.TransformPosition(FVector(X,Y,Z+22.*K)),
                38.*K,38.*K,58.*K,T.Rotator().Yaw,GetTypeHash(T.GetLocation()));
            City->IndoorPlants(A,MoveTemp(Seed));
        }
    };
    double Height=0.;
    switch(P.Type){
        case 0:case 5:{
            const bool Pair=P.Type==0;
            const double U=Pair?86.:71.,V=Pair?172.:71.;
            Legs(U*.4,V*.44,14.,4.,Mahogany);Part(0,0,13.,U,V,17.,Fabric*.69f);
            Part(-U*.5+10.,0.,27.,20.,V,54.,Fabric);
            for(double S:{-1.,1.}){
                Part(3.,S*(V*.5-6),28.,U-7.,12.,31.,Fabric);
                Part(2.,S*(V*.5-6),58.7,U-9.,11.,1.5,Fabric*1.14f);
            }
            const double Width=(V-26.)/(Pair?2:1);
            for(int I=0;I<(Pair?2:1);++I){
                const double Y=(Pair?(I-.5):0.)*Width;
                Part(9.,Y,29.,U-23.,Width-1.,14.,Fabric*1.14f);
                Part(-U*.5+21,Y,43.,12.,Width-1.,31.,Fabric*.96f);
                Part(U*.5-2.,Y,39.,.8,Width-1.,1.1,Fabric*.77f);
            }
            if(Pair)Part(-5.,-53.,43.,18.,33.,31.,Linen);
            Height=68.;break;
        }
        case 1:case 6:{
            const bool Desk=P.Type==6;const double H=Desk?73.:39.,V=Desk?133.:101.;
            Legs(24.,V*.5-8.,H,4.,Ink);
            Part(0.,0.,H-3.,61.,V,4.,Oak);
            for(int I=-2;I<=2;++I)Part(I*11.,0.,H+1.,.18,V,.14,Mahogany);
            if(Desk){
                Part(-19.,-4.,H+1.,17.,25.,2.,Ink);Part(-19.,-4.,H+2.,3.,5.,25.,Ink);
                Part(-17.,-4.,H+14.,4.,57.,34.,Ink);Part(-14.,-4.,H+16.,1.,54.,30.,RGB(0x448687));
                Part(8.,-4.,H+1.,14.,41.,1.7,Ink);Planter(-10.,46.,H+1.,.55);
            }else{
                Part(1.,-22.,H+1.,26.,19.,2.3,Fabric);Part(4.,-22.,H+3.3,20.,17.,2.,Linen);
                Part(0.,25.,H+1.,8.,8.,11.,Stone);
            }
            Height=H;break;
        }
        case 2:case 7:{
            const bool Tall=P.Type==2;const double V=Tall?106.:86.,H=Tall?183.:74.;
            for(double S:{-1.,1.})Part(0.,S*(V*.5-1.7),0.,36.,3.4,H,Oak);
            Part(-16.,0.,0.,2.,V,H,Mahogany);
            const int N=Tall?5:2;
            for(int J=0;J<=N;++J){
                const double Level=4.+(H-7.)*J/N;
                Part(0.,0.,Level,36.,V,3.,Oak);
                if(J<N)Records(5.,-V*.5+8.,Level+3.,Tall?18+(J*7)%9:16);
            }
            if(!Tall){
                Part(0.,-12.,H,33.,40.,5.,Ink);Part(0.,-12.,H+5.,24.,24.,1.7,RGB(0x151719));
                Part(0.,-12.,H+6.7,7.,7.,.4,Fabric);Part(0.,20.,H,26.,15.,23.,Mahogany);
                Part(13.,20.,H+2.,.6,13.,19.,Ink);
            }
            Height=H;break;
        }
        case 3:{
            Legs(77.,46.,18.,6.,Oak);Part(0,0,14.,188.,106.,14.,Mahogany);
            Part(-89.,0.,18.,10.,106.,63.,Oak);Part(5.,0.,28.,176.,102.,17.,Linen);
            Part(26.,0.,44.,135.,104.,9.,Fabric);Part(-38.,0.,52.,15.,104.,3.,Linen);
            Part(-63.,0.,45.,33.,68.,12.,Stone);Height=48.;break;
        }
        case 4:
            Part(0.,0.,0.,36.,36.,4.,Ink);Part(0.,0.,4.,2.8,2.8,141.,Gold);
            Part(0.,0.,122.,48.,48.,34.,Linen);Part(0.,0.,122.,48.4,48.4,1.4,Gold);
            if(!Ghost)Light(A,{0.,0.,120.},FLinearColor(1.f,.61f,.32f),625.f,305.f);
            Height=120.;break;
        case 8:Planter(0.,0.,0.,1.17);Height=51.;break;
    }
    Finish::Publish(B,A)->SetCullDistance(14000.f);
    if(!Ghost){
        const auto Base=FPiece{P.Type}.Size();
        auto* C=Collider(A,{0.,0.,Height*.5},{Base.X*.5,Base.Y*.5,Height*.5});
        C->SetCollisionResponseToChannel(ECC_Camera,ECR_Ignore);
    }
    return A;
}
inline void Residence(UWorld* W,FShop& R){
    auto* A=Root(W,R.Start,R.Out.Rotation());if(!A)return;
    R.Actor=A;A->Tags.AddUnique(TEXT("NRResidence"));
    NRCoach::FBody B;
    const double H=FMath::Clamp(R.Clear-12.,231.,299.);
    R.Top=FMath::Clamp(H-21.,211.,251.);R.Design.Stripe=RGB(0x648c87);
    RoomShell(A,R,B,H,true);
    // Timber surround, letter slot, welcome light and a shallow rain hood.
    for(double S:{-1.,1.})for(int I=0;I<3;++I)B.Part(17.,S*(R.Width*.5-12.-7.*I),0.,13.,4.,H,RGB(0x79543a));
    B.Part(43.,0.,R.Top+2.,86.,R.Door+82.,6.,RGB(0x283239));
    B.Part(43.,0.,R.Top+1.,73.,R.Door+68.,1.4,RGB(0x9f7457));
    B.Part(45.,0.,R.Top-2.,15.,46.,3.,RGB(0xffedc8));
    B.Part(25.,R.Door*.5+30.,84.,19.,43.,29.,RGB(0x455b5d));
    B.Part(36.,R.Door*.5+30.,105.,2.,30.,4.,RGB(0x1a2127));
    B.Part(-R.Depth+12.,0.,113.,3.,124.,77.,RGB(0x634836));
    B.Part(-R.Depth+14.,0.,118.,1.,115.,67.,RGB(0xb3c9ba));
    for(int32 J=0;J<12;++J)B.Part(-R.Depth+15.,-50.+J*9.,123.,.8,9.,12.+(J*31)%37,RGB(0x375564));
    Light(A,{58.,0.,R.Top-13.},FLinearColor(1.f,.78f,.47f),425.f,318.f);
    Finish::Publish(B,A)->SetCullDistance(26500.f);
}
}
