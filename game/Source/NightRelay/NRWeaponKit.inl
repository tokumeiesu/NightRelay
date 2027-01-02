// Original equipment, in hand space (+X forward). Build the rigid shapes
// once per selection and animate independent parts without re-skinning steel.
namespace NRWeaponKit {
using namespace NRHardware;
static const C Oxide=Alloy(C(.053f,.070f,.089f)),Cut=Alloy(C(.19f,.228f,.26f)),Pale=Alloy(C(.50f,.54f,.58f)),
 Coal=Matte(C(.014f,.019f,.025f)),Grip=Hide(C(.031f,.034f,.04f)),Copper=Alloy(C(.51f,.246f,.069f)),
 Stripe=Paint(C(.82f,.29f,.047f)),Glow=Lit(C(.065f,.83f,1.f)),Ceramic=Paint(C(.21f,.24f,.235f));
inline double Muzzle(int32 K){
    switch(K){case NRAction::Pistol:return 17.8;case NRAction::Carbine:return 55.7;
    case NRAction::Shotgun:return 68.2;case NRAction::Marksman:return 91.5;
    case NRAction::Saber:return 96.;default:return 66.;}
}
inline void BladeModel(int32 K,FParts& Body,FParts& Part){
    const bool Long=K==NRAction::Saber;
    Body.Tube({-14,0,0},{9,0,0},1.68,Grip,16);
    Body.Tube({-15.2,0,0},{-13,0,0},2.17,Cut,12,1.8);
    for(int J=0;J<9;++J)Body.Torus({-11.+2.1*J,0,0},P::ForwardVector,1.59,.21,Oxide,12,5);
    for(double X:{-12.,7.})Body.Tube({X,0,0},{X+1.,0,0},1.89,Copper);
    if(!Long){
        Body.Tube({7,0,0},{15,0,0},2.3,Oxide,14,1.7);
        Part.Tube({14,0,0},{40.,0,0},1.54,Cut,16,1.28);
        Part.Tube({39,0,0},{64.,0,0},1.29,Oxide,16,1.12);
        Part.Tube({63.5,0,0},{66,0,0},1.45,Grip,14,1.25);
        for(double X:{16.,37.,61.})Part.Torus({X,0,0},P::ForwardVector,1.48,.22,Stripe,14,6);
        return;
    }
    Body.Tube({7.7,0,0},{10.6,0,0},3.24,Oxide,8,2.);
    for(int S:{-1,1}){
        Body.Beam({8.,0.,0.},{11.,0.,S*9.1},2.62,2.1,Cut);
        Body.Beam({10.5,-.2,S*8.8},{14.,-.2,S*10.4},1.29,1.23,Copper);
        Body.Beam({9.,S*2.81,0.},{21.,S*.69,0.},1.,1.,Glow);
    }
    for(int J=0;J<12;J++){
        auto Point=[&](int I,double Y,double Z){
            const double T=double(I)/12.,Scale=(1.-T*.31)*(I==12?.02:1.);
            return P(10.+86.*T,Y*Scale,Z*Scale+4.1*T*T);
        };
        for(double Sign:{-1.,1.}){
            const auto A=Point(J,Sign*.48,0),B=Point(J+1,Sign*.48,0);
            for(double Edge:{-1.,1.}){
                const auto D=Point(J+1,0,Edge*2.38),E=Point(J,0,Edge*2.38);
                if(Sign*Edge<0.)Body.Quad(A,B,D,E,Edge<0?Glow:Pale);
                else Body.Quad(E,D,B,A,Edge<0?Glow:Pale);
            }
            Body.Beam(A,B,.26,.23,Glow);
        }
    }
}
inline void Sight(FParts& Body,bool Zoom){
    const double X=Zoom?-14.:-1.;
    const double Z=Zoom?15.5:14.36;
    for(double At:{X+3.,X+(Zoom?21.:6.)}){
        Body.Cushion({At,0,11.53},{2.,4.3,3.3},.34,Oxide);
        Body.Torus({At,0,Z},P::ForwardVector,Zoom?2.69:2.42,.37,Cut,24,6);
    }
    Body.Tube({X,0,Z},{X+(Zoom?31.:9.),0,Z},2.58,Oxide,24,2.4,false);
    if(Zoom){
        Body.Tube({X-4.,0,Z},{X+4.,0,Z},3.38,Coal,24,2.87,false);
        Body.Tube({X+24.,0,Z},{X+32.,0,Z},2.88,Oxide,24,4.14,false);
        Body.Tube({X+32.,0,Z},{X+41.,0,Z},4.17,Oxide,24,4.17,false);
        Body.Tube({0,0,Z},{0,0,Z+4.5},2.22,Cut,16);
        Body.Tube({0,0,Z},{0,5,Z},2.1,Oxide,16);
        for(int J=0;J<8;J++)Body.Torus({X-3.+J*.64,0,Z},P::ForwardVector,3.3,.22,Grip,20,5);
        Body.Tube({X+40.5,0,Z},{X+40.7,0,Z},3.93,Glaze(C(.072f,.119f,.14f)),24);
    }
    const double End=Zoom?X-3.78:X+.06;
    Body.Tube({End+.16,0,Z},{End,0,Z},Zoom?3.21:2.36,Glaze(C(.036f,.112f,.122f)),24);
    Body.Torus({End,0,Z},P::ForwardVector,Zoom?2.9:2.25,.12,Copper,24,6);
    Body.Tube({End-.1,0,Z},{End-.16,0,Z},.15,Lit(C(1.f,.076f,.041f)),8);
}
inline FVector MagCentre(int32 K){
    return K==NRAction::Pistol?P(-.24,0.,-.84):K==NRAction::Marksman?P(12.7,0.,1.):P(13.45,0.,-4.);
}
inline void Magazine(int32 K,FParts& Clip){
    const bool Zoom=K==NRAction::Marksman;
    if(K==NRAction::Pistol){
        Clip.Cushion({-.7,0.,-6.67},{5.3,3.65,1.24},.26,Oxide);
        Clip.Box({0.,0.,-.54},{3.71,2.64,11.3},Alloy(C(.086f,.099f,.114f)),{-14.,0.,0.});
    }else{
        Clip.Cushion({12.7,0.,Zoom?1.:-1.89},{6.77,4.04,Zoom?8.:14.5},.53,Grip,{8,0,0});
        for(double S:{-1.,1.})for(int I=0;I<3;I++)
            Clip.Box({10.97+I*1.67,S*2.02,Zoom?1.:-2.},{.46,.23,Zoom?6.:12.},Oxide,{8,0,0});
        if(!Zoom)Clip.Cushion({14.86,0.,-10.56},{7.1,4.24,5.79},.42,Oxide,{21,0,0});
    }
}
// Loose magazines reuse the installed magazine mesh, cached in centre space.
inline void LooseMagazine(FParts& Sink,int32 K,FVector Position,FQuat Turn){
    static FParts Cache[NRAction::WeaponCount];
    auto& Mesh=Cache[K];
    if(Mesh.V.IsEmpty())Magazine(K,Mesh);
    const int32 Base=Sink.V.Num();
    const auto Centre=MagCentre(K);
    for(int32 I=0;I<Mesh.V.Num();++I)
        Sink.Vertex(Position+Turn.RotateVector(Mesh.V[I]-Centre),Turn.RotateVector(Mesh.N[I]),
            Turn.RotateVector(Mesh.T[I].TangentX),Mesh.UV[I],Mesh.Tint[I]);
    for(int32 J:Mesh.I)Sink.I.Add(J+Base);
}
inline void Firearm(int32 K,FParts& B,FParts& Slide,FParts& Clip){
    const bool Pistol=K==0,Pump=K==2,Zoom=K==3;
    const double End=Muzzle(K);
    const auto Paintwork=Zoom?Ceramic:Oxide;
    B.Cushion({0.,0.,-.3},{5.1,3.55,12.75},.66,Grip,{-14,0.,0.});
    B.Cushion({4.,0.,3.7},{13.6,3.8,2.2},.42,Oxide);
    B.Beam({1.,0.,.26},{7.7,0.,1.36},.72,.63,Coal);
    B.Beam({7.7,0.,1.36},{8.9,0.,4.51},.75,.88,Coal);
    B.Beam({4.,0.,4.1},{4.46,0.,1.67},.56,.46,Cut);
    for(double S:{-1.,1.}){
        for(int I=0;I<6;I++)B.Beam({-2.24+I*.24,S*1.79,-5.+I*1.4},{.52+I*.24,S*1.79,-5.3+I*1.4},.24,.21,Coal);
        B.Tube({.12,S*1.79,2.3},{.12,S*1.97,2.3},.39,Cut,10);
    }
    B.Tube({2.,0.,7.42},{End,0.,7.42},Pistol?.99:Pump?1.37:1.09,Cut,16,-1.,false);
    B.Tube({End-.05,0,7.42},{End+.01,0,7.42},.86,Matte(C(.003f,.003f,.004f)),16);
    if(Pistol){
        Slide.Cushion({5.68,0,6.96},{22.6,3.6,4.29},.48,Oxide);
        Slide.Cushion({9.,0.,9.09},{11.8,2.92,.22},.07,Cut);
        for(double S:{-1.,1.}){
            for(int I=0;I<7;I++)Slide.Box({-4.1+I*.69,S*1.82,7.23},{.28,.12,2.9},Grip,{-14.,0.,0.});
            Slide.Box({-3.1,S*1.12,9.65},{1.2,.6,1.3},Coal);
            Slide.Box({-3.73,S*1.12,9.96},{.1,.36,.38},Glow);
        }
        Slide.Box({15.,0.,9.62},{1.2,.46,1.11},Coal);
        Slide.Box({14.31,0.,9.86},{.19,.33,.31},Glow);
        Slide.Box({3.,1.84,7.9},{4.2,.2,1.76},Cut);
        Magazine(K,Clip);
        return;
    }
    B.Cushion({5.83,0,6.97},{27.8,5.12,6.73},.84,Paintwork);
    B.Tube({-7.,0,6.9},{-26.,0,6.9},2.09,Oxide,16);
    B.Cushion({-21.,0.,6.46},{15.,5.29,5.49},.96,Grip);
    B.Cushion({-28.4,0.,2.85},{3.4,5.1,14.15},.8,Coal,{-4.,0.,0.});
    B.Beam({-27.,0.,-1.86},{-10.3,0,4.94},3.61,2.8,Paintwork);
    for(int I=0;I<13;I++)B.Box({-6.+I*1.96,0.,10.63},{1.14,3.39,.89},Oxide);
    for(double S:{-1.,1.}){
        for(double X:{-4.,4.,16.})B.Tube({X,S*2.52,6.61},{X,S*2.71,6.61},.47,Cut,10);
        B.Box({8.,S*2.61,7.7},{10.3,.36,2.5},Coal);
    }
    Slide.Box({8.,2.75,7.73},{7.,.38,2.08},Cut);
    Slide.Tube({4.,2.75,7.73},{2.1,6.76,7.83},.48,Cut,10);
    Slide.Cushion({2.,6.54,7.8},{2.21,2.19,2.12},.47,Oxide);
    const double L=Zoom?32.:23.;
    auto& Fore=Pump?Slide:B;
    Fore.Cushion({18.+L*.5,0.,6.58},{L,5.41,5.72},.74,Pump?Hide(C(.17f,.062f,.026f)):Grip);
    for(int I=0;I<(Zoom?15:11);++I){
        Fore.Box({19.24+I*1.97,0.,6.78},{.55,5.72,5.84},Pump?Hide(C(.084f,.023f,.009f)):Oxide);
        if(!Pump)Fore.Box({19.26+I*1.97,0.,10.11},{1.36,3.46,.76},Oxide);
    }
    if(Pump){
        B.Tube({17,0,4.38},{58.,0.,4.38},1.23,Oxide,14);
        B.Box({End-4.,0.,9.05},{1.21,.64,.84},Stripe);
        Clip.Tube({0,0,-.98},{0,0,-7.12},1.02,Paint(C(.53f,.052f,.026f)),12);
        Clip.Tube({0,0,0},{0,0,-1.52},1.1,Copper,12);
    }else{
        Magazine(K,Clip);
        Sight(B,Zoom);
    }
    if(Zoom){
        B.Tube({End-24.,0.,7.42},{End,0.,7.42},2.31,Oxide,20,-1.,false);
        for(int J=0;J<7;J++)B.Torus({End-22.+J*1.41,0,7.42},P::ForwardVector,2.28,.15,Cut,16,5);
    }
    B.Torus({End,0.,7.42},P::ForwardVector,Zoom?1.55:1.17,Zoom?.79:.36,Oxide,18,6);
}
inline void Assemble(int32 K,UProceduralMeshComponent* Root,UProceduralMeshComponent* Slide,UProceduralMeshComponent* Mag){
    if(K<0||K>=NRAction::WeaponCount)return;
    FParts Fixed,Moving,Clip;
    if(NRAction::Blade(K))BladeModel(K,Fixed,Moving);else Firearm(K,Fixed,Moving,Clip);
    auto Install=[](UProceduralMeshComponent* Part,const FParts& Model){
        Part->ClearAllMeshSections();Part->SetRelativeTransform(FTransform::Identity);
        if(!Model.I.IsEmpty())Model.Set(Part);
    };
    Install(Root,Fixed);Install(Slide,Moving);Install(Mag,Clip);
}
}
