// Compartments share one dimensional layout between the street model and
// the close display mesh, including mirrored shops on the other side of a road.
namespace NRRetail {
enum class ERack:uint8 { Grocery, Flower, Bottle, Produce, Book, Coat, Screen, Crate, Cabinet, Chemist };
struct FLayoutBay{
    int32 Section;
    double Side,X,Y,Length,Width,Z;
    ERack Kind;
    bool Island=false;
    int32 Rows()const{
        switch(Kind){
            case ERack::Coat:case ERack::Cabinet:return 1;
            case ERack::Produce:case ERack::Screen:return 3;
            case ERack::Crate:return 4;
            default:return 5;
        }
    }
    double Rise()const{
        if(Kind==ERack::Produce)return 32.;
        if(Kind==ERack::Screen)return 54.;
        return 180./Rows();
    }
    int32 Slots()const{
        double Pitch=19.;
        switch(Kind){
            case ERack::Screen:Pitch=57.;break;
            case ERack::Crate:Pitch=48.;break;
            case ERack::Cabinet:Pitch=91.;break;
            case ERack::Book:Pitch=9.;break;
            case ERack::Coat:Pitch=28.;break;
            case ERack::Produce:Pitch=44.;break;
            case ERack::Flower:Pitch=31.;break;
            default:break;
        }
        return FMath::Clamp(int32(Length/Pitch),2,Island?6:Kind==ERack::Book?26:15);
    }
    double FaceY()const{return Y-Side*Width*.5;}
    double Level(int32 Row)const{return Z+Rise()*Row;}
    double At(int32 Slot)const{return X+Length*((Slot+.5)/Slots()-.5);}
    int32 Code(int32 Row,int32 Slot)const{return Section*9+Row*13+Slot/(Kind==ERack::Book?1:2)+(Side<0.?3:0);}
};
inline ERack Department(const FDesign& Style,int32 J,double Side){
    const auto& Type=Style.Type;
    if(Type==TEXT("florist"))return ERack::Flower;
    if(Type==TEXT("books"))return ERack::Book;
    if(Type==TEXT("drug"))return ERack::Chemist;
    if(Type==TEXT("clothes")||Type==TEXT("sports"))return ERack::Coat;
    if(Type==TEXT("electronics")||Type==TEXT("mobile_phone"))return ERack::Screen;
    if(Type==TEXT("home")||Type==TEXT("shoes"))return ERack::Crate;
    if(Type==TEXT("furniture"))return ERack::Cabinet;
    if(Type==TEXT("market")&&J==0&&Side<0.)return ERack::Produce;
    if((Style.Striped||Type==TEXT("market"))&&Side>0.&&J%2==0)return ERack::Bottle;
    return ERack::Grocery;
}
template<typename T>
inline void Bays(const FShop& S,T&& Visit){
    const double Width=S.Design.Diner?111.:71.;
    const double Street=S.Design.Diner?86.:77.;
    const double Back=-S.CheckoutX()-(S.HasClerkSpace()?185.:130.);
    const double Run=Back-Street;
    if(S.Width<2.*Width+162.||Run<135.)return;
    const int32 Sections=FMath::Clamp(FMath::RoundToInt(Run/224.),1,6);
    const double Pitch=Run/Sections;
    const double Edge=S.Width*.5-Width*.5-16.;
    for(double Side:{-1.,1.})for(int32 J=0;J<Sections;++J)
        Visit(FLayoutBay{J,Side,-Street-(J+.5)*Pitch,Edge*Side,Pitch-12.,Width,9.,Department(S.Design,J,Side)});
    // Keep a direct 2.1 m entrance aisle, a full cross-aisle at both ends
    // and at least 1.37 m between island backs and the wall displays.
    const double Outer=Edge-Width*.5;
    const double Half=S.Design.Diner?Width*.5:69.;
    const int32 Sets=FMath::Clamp(int32((Outer-105.)/(2.*Half+137.)),0,2);
    if(Sets==0||Run<346.)return;
    const double Free=Run-131.;
    const int32 Segments=FMath::Clamp(FMath::RoundToInt(Free/(S.Design.Diner?224.:350.)),1,4);
    const double Stride=Free/Segments;
    for(int32 Row=0;Row<Sets;++Row){
        const double Axis=105.+Half+(Outer-105.)*Row/Sets;
        for(double Side:{-1.,1.})for(int32 J=0;J<Segments;++J){
            const double X=-Street-121.-(J+.5)*Stride;
            const int32 Section=J+Sections+Row*Segments;
            if(S.Design.Diner){
                Visit(FLayoutBay{Section,Side,X,Axis*Side,Stride-17.,Width,9.,ERack::Grocery,true});
                continue;
            }
            for(double Face:{-1.,1.}){
                auto Kind=Department(S.Design,Section,Face*Side);
                if(Kind==ERack::Bottle)Kind=ERack::Grocery;
                if(S.Design.Type==TEXT("market")&&Row==0&&J==0)Kind=ERack::Produce;
                Visit(FLayoutBay{Section,Face,X,Axis*Side-Face*Half*.5,Stride-15.,Half,9.,Kind,true});
            }
        }
    }
}
inline FLinearColor ItemTone(const FDesign& Style,int32 I){
    static constexpr uint32 Hues[]={0xb94837,0xffd875,0x456647,0xe4e2da,0x9cbfbc,0x455570,0xfcf9e9,0x9f632b};
    return I%7==0?Style.Stripe:RGB(Hues[I&7]);
}
inline void Fixture(NRCoach::FBody& B,const FDesign& Style,const FLayoutBay& Bay,FNRPlanting& Flowers,const FTransform& Pose){
    const auto Metal=Finish::Metal(RGB(0xbac4c5)),White=RGB(0xf6f5e9),Oak=Finish::Wood(RGB(0x916342));
    const auto Black=RGB(0x212729),TypeColor=Style.Type==TEXT("home")?Style.Stripe:Style.Primary;
    const double X=Bay.X,Y=Bay.Y,L=Bay.Length,W=Bay.Width,Side=Bay.Side;
    const int32 Rows=Bay.Rows(),Slots=Bay.Slots();
    const bool Fresh=Bay.Kind==ERack::Produce,Books=Bay.Kind==ERack::Book,Cold=Bay.Kind==ERack::Bottle;
    const double H=Fresh?119.:Cold?203.:190.;
    B.Part(X,Y+Side*30.,0.,L,6.,H,Books||Fresh?Oak:Style.Trim);
    B.Part(X,Y,0.,L,W-2.,9.,Black);
    for(double S:{-1.,1.})B.Part(X+L*.5*S,Y,6.,3.,W,H-6.,Books?Oak:Metal);
    if(Bay.Kind==ERack::Coat){
        B.Part(X,Y,156.,L,3.,3.,Metal);B.Part(X,Y,180.,L,W,4.,Metal);
    }
    if(Cold){
        B.Part(X,Y,181.,L,W,23.,Metal);
        B.Part(X,Bay.FaceY(),184.,L,2.,15.,Finish::Panel(Style.Stripe));
        B.Part(X,Bay.FaceY()-Side*1.3,185.,L*.85,1.,2.,Finish::Lamp(White));
    }
    for(int32 Row=0;Row<Rows;++Row){
        const double Z=Bay.Level(Row),Pitch=L/Slots;
        B.Part(X,Y,Z,L,W,4.,Books||Fresh?Oak:Metal);
        B.Part(X,Bay.FaceY(),Z,L,3.,5.,Books?Oak:Style.Stripe);
        for(int K=0;K<Slots;++K){
            const double U=Bay.At(K);
            const int32 Choice=Bay.Code(Row,K);
            const auto Tone=ItemTone(Style,Choice);
            const double Aisle=Y-Side*11.;
            const double Pack=16.+(Choice%4)*4.;
            switch(Bay.Kind){
            case ERack::Flower:
                B.Part(U,Aisle,Z+4.,Pitch*.68,18.,10.,Oak);
                Flowers.Add(Choice%3?ENRPlant::Allium:ENRPlant::Ophiopogon,Pose.TransformPosition(FVector(U,Aisle,Z+13.)),
                    Pitch*.70,19.,20.+(Choice%4),Choice%360,Choice);break;
            case ERack::Coat:{
                const double Drop=68.+4.*(Choice%6);
                B.Part(U,Y,147.-Drop,Pitch*.67,32.,Drop,Finish::Cloth(Tone));
                B.Part(U,Y,146.,Pitch*.79,42.,7.,Finish::Cloth(Tone));break;
            }
            case ERack::Cabinet:
                B.Part(U,Y,Z+5.,Pitch*.94,50.,92.,Oak);
                B.Part(U,Y,Z+97.,Pitch*.96,55.,4.,White);
                B.Part(U,Y,Z+101.,Pitch*.57,32.,23.,Finish::Cloth(Tone));break;
            case ERack::Screen:
                B.Part(U,Aisle,Z+5.,Pitch*.53,18.,4.,Black);
                B.Part(U,Aisle,Z+9.,5.,4.,9.,Metal);
                B.Part(U,Aisle,Z+16.,Pitch*.88,4.,27.,Black);
                B.Part(U,Aisle-2.45*Side,Z+18.,Pitch*.81,1.,23.,Finish::Panel(Tone));break;
            case ERack::Produce:{
                const uint32 Fruits[]={0x9e3324,0xc38f26,0x789534,0x56733a,0xbc572b};
                B.Part(U,Y,Z+5.,Pitch*.94,52.,9.,Oak);
                B.Part(U,Y,Z+14.,Pitch*.84,44.,7.,RGB(Fruits[Choice%5]));break;
            }
            case ERack::Crate:
                B.Part(U,Y,Z+5.,Pitch*.90,50.,26.+Choice%12,Choice%3?RGB(0xa78862):TypeColor);
                B.Part(U,Y-Side*25.3,Z+14.,Pitch*.58,1.,10.,White);break;
            case ERack::Book:
                B.Part(U,Aisle,Z+4.,Pitch*.93,36.,Pack+1.,Tone);break;
            case ERack::Chemist:
            case ERack::Bottle:
            case ERack::Grocery:
                B.Part(U,Aisle,Z+4.,Pitch*.85,31.,Pack,Choice%3&&Bay.Kind==ERack::Chemist?White:Tone);
                B.Part(U,Aisle-Side*16.,Z+10.,Pitch*.70,1.4,Pack*.31,Bay.Kind==ERack::Chemist?Style.Stripe:White);break;
            }
        }
    }
}
}
