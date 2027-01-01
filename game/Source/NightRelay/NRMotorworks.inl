// All five original body styles fit the same swept unibody and wheelbase.
// The locally supplied sport model remains selectable as the first entry.
namespace NRCoachwork {
using namespace NRHardware;
struct Shell {C Colour;double Roof,Back,Front,GlassHeight,Deck,Belt;int Spokes;};
inline Shell Spec(int K){
    switch(K){
        case 1:return {Paint(C(.074f,.282f,.294f)),79.,-135.,45.,29.,-166.,13.,6};
        case 2:return {Paint(C(.061f,.104f,.201f)),73.,-95.,43.,31.,-155.,16.,10};
        case 3:return {Paint(C(.176f,.224f,.131f)),94.,-149.,59.,35.,-172.,20.,5};
        case 4:return {Paint(C(.575f,.594f,.568f)),65.,-74.,24.,27.,-161.,14.,8};
        case 5:return {Paint(C(.445f,.456f,.471f)),116.,-165.,99.,54.,-180.,23.,6};
        default:return {Paint(C(.389f,.039f,.026f)),61.,-81.,24.,27.,-131.,12.,9};
    }
}
const C Tire=Matte(C(.014f,.016f,.018f)),Trim=Paint(C(.013f,.017f,.022f)),Bright=Alloy(C(.42f,.45f,.46f)),
        Glass=Glaze(C(.064f,.089f,.104f)),Lip=Hide(C(.03f,.034f,.036f));
void Panel(FParts& Kit,P A,P B,P D,P E,C Finish,double Sign){
    if(Sign>0)Kit.Quad(A,B,D,E,Finish);else Kit.Quad(E,D,B,A,Finish);
}
void Assemble(FParts& B,int Variant,int32 PaintIndex=-1,bool DriverCabin=false){
    auto S=Spec(Variant);
    if(PaintIndex>=0){
        // Stable per-vehicle paint keeps two models of the same class distinct.
        static const C Fleet[]={C(.57f,.57f,.535f),C(.051f,.06f,.072f),C(.24f,.256f,.26f),C(.565f,.593f,.637f),
            C(.185f,.027f,.018f),C(.024f,.053f,.119f),C(.034f,.115f,.121f),C(.079f,.074f,.077f),
            C(.379f,.325f,.241f),C(.547f,.563f,.562f),C(.115f,.162f,.127f),C(.283f,.327f,.416f)};
        S.Colour=Paint(Fleet[PaintIndex%UE_ARRAY_COUNT(Fleet)]);
    }
    const C Coat=S.Colour;
    const bool High=Variant==3||Variant==5;
    // Curved bonnet, shoulder, sill and swept openings for the four tyres.
    for(double Side:{1.,-1.}){
        P Prev[7]={};
        for(int I=0;I<=86;I++){
            const double X=-189.+378.*I/86.;
            const double Nose=FMath::Clamp((X-99.)/90.,0.,1.);
            const double Tail=FMath::Clamp((-X-132.)/57.,0.,1.);
            const double R=FMath::Abs(FMath::Abs(X)-123.);
            const double Arch=R<34.7?-48.+FMath::Sqrt(FMath::Max(0.,34.7*34.7-R*R)):-58.;
            const double Width=85.-Nose*Nose*10.-Tail*Tail*5.21+1.8*FMath::Max(0.,1.-R/40.);
            const double ShoulderZ=S.Belt-13.*Nose*Nose-4.*Tail*Tail;
            const double Foot=FMath::Max(Arch,High?-51.:-60.);
            P V[7]={{X,0,ShoulderZ+3.52},{X,Side*Width*.76,ShoulderZ+2.5},
                {X,Side*Width*.96,ShoulderZ-1.5},{X,Side*Width,ShoulderZ-8.5},
                {X,Side*(Width-.54),Foot*.66+(ShoulderZ-8.5)*.34},
                {X,Side*(Width-2.4),Foot+3.6},{X,Side*(Width-4.71),Foot}};
            if(I)for(int J=0;J<6;++J)if(!DriverCabin||J>0||X<-70.||X>69.)
                Panel(B,Prev[J],V[J],V[J+1],Prev[J+1],J==5?Lip:Coat,Side);
            if(I&&R<=36.5)B.Beam(Prev[6],V[6],3.21,3.21,High?Tire:Coat);
            for(int J=0;J<7;++J)Prev[J]=V[J];
        }
        const double Bottom=S.Belt+1.45;
        P FrontGlass(Variant==5?149.:104.,Side*76.,Bottom);
        const P A(S.Front,Side*61.,S.Roof-4.5),Bck(S.Back,Side*62.,S.Roof-4.1);
        const P Tail(S.Deck,Side*75.,Bottom);
        const P Mid1=FMath::Lerp(A,Bck,.46),Mid2=FMath::Lerp(FrontGlass,Tail,.46);
        Panel(B,Tail,Bck,A,FrontGlass,Glass,Side);
        B.Beam(Tail,Bck,8.1,8.32,Coat);B.Beam(FrontGlass,A,4.3,4.8,Coat);
        B.Beam(A,Bck,4.8,4.81,Coat);B.Beam(Tail,FrontGlass,2.11,1.56,Bright);
        B.Beam(Mid1,Mid2,5.27,5.3,Trim);
        if(High||Variant==1)B.Beam(FMath::Lerp(A,Bck,.81),FMath::Lerp(FrontGlass,Tail,.81),3.7,4.,Trim);
        P AF(S.Front,0,S.Roof+.42),AR(S.Back,0,S.Roof+.42);
        Panel(B,AR,AF,A,Bck,Coat,Side);
        Panel(B,AF,P(FrontGlass.X,0,Bottom+2.),FrontGlass,A,Glass,Side);
        Panel(B,P(Tail.X,0,Bottom+2.),AR,Bck,Tail,Glass,Side);
        for(int J=0;J<2;J++){
            if(DriverCabin&&Side<0.&&!J)continue;
            const double X=J?Mid2.X-46.:Mid2.X+17.;
            B.Cushion({X,Side*84.3,Bottom-10.6},{14.5,2.51,3.4},1.18,Variant==4?Trim:Bright);
        }
        for(double X:{74.,Mid2.X,-83.}){
            B.Beam({X,Side*85.21,Bottom-6.1},{X-3.,Side*84.29,-49.},.68,.68,Trim);
        }
        B.Beam({-85.,Side*84.31,-53.},{85.,Side*84.31,-53.},4.3,5.12,High?Tire:Coat);
        B.Beam({75.,Side*73.,Bottom+2.},{68.,Side*89.,Bottom+7.},3.2,3.3,Trim);
        B.Cushion({66.4,Side*93.,Bottom+8.8},{11.53,17.71,7.97},3.34,Coat);
        B.Cushion({60.65,Side*93.,Bottom+8.8},{1.12,14.38,6.06},.51,Glass);
        if(High){
            B.Beam({S.Back+14.,Side*48.,S.Roof+4.},{S.Front-12.,Side*48.,S.Roof+4.},3.3,3.8,Trim);
            for(double X:{S.Back+17.,S.Front-15.})B.Box({X,Side*48.,S.Roof+1.},{9.,4.2,7.},Lip);
        }
        if(Variant==5)B.Box({0,Side*85.57,-7.},{174.,1.54,9.4},Paint(C(.036f,.159f,.276f)));
        B.Beam({107.,Side*8.,Bottom+2.1},{113.,Side*51.,Bottom+.6},1.44,1.56,Tire);
        B.Beam({-189.,Side*42.,-46.},{-192.,Side*58.,-46.},4.,4.,Tire);
        if(Variant!=4)B.Tube({-175.,Side*51.,-51.},{-193.,Side*51.,-51.},4.86,Bright,20);
        B.Tube({-193.,Side*51.,-51.},{-193.34,Side*51.,-51.},3.77,Tire,20);
    }
    B.Cushion({0,0,DriverCabin?-59.:-48.},{361.,134.,DriverCabin?6.:18.},DriverCabin?2.:6.,Lip);
    if(DriverCabin){
        B.Cushion({60.,0.,3.},{18.,141.,15.},3.,Trim);
        B.Cushion({-9.,0.,-37.},{131.,16.,22.},5.,Lip);
        for(double Side:{-1.,1.}){
            B.Cushion({-12.,Side*38.,-22.},{49.,47.,11.},4.,Lip);
            B.Cushion({-35.,Side*38.,3.},{10.,49.,58.},4.,Trim);
            B.Cushion({-37.,Side*38.,37.},{10.,27.,16.},3.,Lip);
        }
        B.Torus({29.,-38.,23.},P(.92,0,.38).GetSafeNormal(),17.2,1.72,Lip,28,6);
        B.Beam({29.,-38.,23.},{54.,-38.,8.},5.,5.,Trim);
    }
    for(double Sg:{-1.,1.}){
        const double L=Sg>0?146.:156.;
        B.Cushion({Sg*182.,0,-24.},{20.,L,49.},7.31,Coat);
        B.Cushion({Sg*182.,0,-51.},{20.,L-2.,12.},4.31,Lip);
        B.Cushion({Sg*188.,0,-10.},{9.,L,12.31},3.21,Trim);
        B.Cushion({Sg*192.2,0,-29.},{2.4,35.,14.},1.,Matte(C(.58f,.62f,.57f)));
        for(int K=0;K<4;++K)B.Box({Sg*193.51,(K-1.5)*5.27,-29.},{.4,3.16,6.2},Lip);
    }
    B.Cushion({190.,0,-39.},{5.,74.,11.24},1.7,Tire);
    for(int J=0;J<3;J++)B.Box({193.,0,-36.21-J*2.79},{1.,72.,.76},Alloy(C(.12f,.134f,.14f)));
    B.Cushion({-181.,0,S.Belt-3.5},{17.,152.,17.},6.4,Coat);
    if(Variant==0){
        for(double Side:{1.,-1.})B.Box({-161.,Side*49.,24.},{9.51,3.,19.},Trim);
        B.Cushion({-161.,0,34.},{21.,164.,3.89},1.4,Trim);
    }
}
void Rim(FParts& B,int Variant,double Sign){
    const int Count=Spec(Variant).Spokes;
    B.Tube({0,-10.5,0},{0,10.5,0},29.7,Tire,32);
    for(double Y:{-8.,8.})B.Torus({0,Y,0},P::RightVector,27.,3.,Tire,32,7);
    B.Tube({0,10.45*Sign,0},{0,10.95*Sign,0},21.3,Lip,32);
    B.Torus({0,11.31*Sign,0},P::RightVector,20.61,1.18,Bright,32,6);
    B.Tube({0,11.*Sign,0},{0,12.43*Sign,0},5.27,Bright,18);
    for(int I=0;I<Count;I++){
        const double A=2.*UE_DOUBLE_PI*I/Count;
        B.Beam({3.8*FMath::Cos(A),11.73*Sign,3.8*FMath::Sin(A)},
            {19.86*FMath::Cos(A+.19),11.73*Sign,19.86*FMath::Sin(A+.19)},2.13,Variant==4?6.3:3.1,Bright);
    }
}
}
const TCHAR* ANRPlayerRoadPawn::TrimName(int32 Index){
    static const TCHAR* Names[]={TEXT("Aster GT"),TEXT("Mica City"),TEXT("Tern Touring"),
        TEXT("Cairn AWD"),TEXT("Aerial EV"),TEXT("Link Shuttle")};
    return Names[FMath::Clamp(Index,0,5)];
}
void ANRPlayerRoadPawn::SetTrim(int32 Index){
    if(!CanExit()||bAccessManaged)return;
    if(TouringBody&&bAlternateBody&&BodyStyle()==Index)return;
    Trim=NRRoadCar::Trim(FMath::Clamp(Index,0,5));bAlternateBody=Index!=0||(!bOriginalSportVisual&&!bUserCarVisual);
    SetDoorOpen(false,false);DoorAngle=0.f;
    if(UserCarRoot)UserCarRoot->SetVisibility(bUserCarVisual&&!bAlternateBody,true);
    if(SportsRoot)SportsRoot->SetVisibility(bOriginalSportVisual&&!bAlternateBody,true);
    for(const auto& Entry:AccentMesh)if(Entry)Entry->SetVisibility(false,true);
    for(const auto& Entry:DarkMesh)if(Entry)Entry->SetVisibility(false,true);
    if(!bAlternateBody){
        if(TouringBody)TouringBody->SetVisibility(false,true);
        SetAccessPose(0.f,0.f,false);return;
    }
    NRHardware::FParts Shell;NRCoachwork::Assemble(Shell,Index,-1,true);
    if(!TouringBody)TouringBody=Shell.Attach(this,BodyRig);
    else Shell.Set(TouringBody);
    if(!TouringBody)return;
    TouringBody->SetVisibility(true,true);
    const auto Spec=NRCoachwork::Spec(Index);
    PrepareTouringPort(Spec.Roof,Spec.Belt);
    for(int K=0;K<4;++K){
        NRHardware::FParts Rim;
        NRCoachwork::Rim(Rim,Index,K%2?1.:-1.);
        if(!TouringWheels.IsValidIndex(K))TouringWheels.Add(Rim.Attach(this,TouringBody));
        else Rim.Set(TouringWheels[K]);
        if(TouringWheels[K])TouringWheels[K]->SetRelativeLocation(FVector(K<2?123.:-123.,K%2?77.:-77.,-48.));
    }
    UpdateRunningLights(false,false);
}
void ANRPlayerRoadPawn::UpdateRunningLights(bool Brake,bool Reverse){
    if(!bAlternateBody||!TouringBody)return;
    using namespace NRHardware;
    FParts Lamps;
    const C Stop=Lit(Brake?C(1,.052f,.023f):C(.22f,.008f,.006f));
    for(double Sign:{1.,-1.}){
        Lamps.Cushion({192.77,Sign*53.,-9.21},{1.94,34.1,4.61},.93,Lit(C(.73f,.83f,.97f)));
        Lamps.Box({193.1,Sign*68.,-15.},{.91,3.5,10.},Lit(C(.63f,.73f,.81f)));
        Lamps.Cushion({-192.83,Sign*49.,-9.74},{1.54,44.,4.31},.62,Stop);
        Lamps.Box({-193.,Sign*68.,-14.9},{.91,4.5,10.63},Stop);
        Lamps.Box({-193.,Sign*32.,-14.43},{1.1,14.31,2.11},Reverse?Lit(C(.72f,.75f,.68f)):Glaze(C(.11f,.115f,.115f)));
    }
    if(Brake)Lamps.Box({-193.17,0,-9.63},{.81,35.,1.68},Stop);
    if(!RunningLights)RunningLights=Lamps.Attach(this,TouringBody,nullptr,false);else Lamps.Set(RunningLights);
    bLitBrake=Brake;bLitReverse=Reverse;
}
