// Painting, scenery occupancy and slow manoeuvring share a published set of
// bays. Treat the stop in the access graph as a search centre, not a stall.
void ANRGameMode::RefreshParkingGuide(APawn* Player,FNRBayGuide& Guide,const FVector2D* Stop)const{
    const auto* Car=Cast<ANRPlayerRoadPawn>(Player);
    if(!Car||!StreetScenery||StreetScenery->DisplayBays.IsEmpty()){Guide.Hide();return;}
    const double Speed=Car->GetVelocity().Size2D();
    if(Speed>(Guide.Shown?490.:380.)){Guide.Hide();return;}
    const double Now=FPlatformTime::Seconds();
    const auto Location=Car->EstimatedContactPoint();
    const FVector2D Drive=FVector2D(Car->GetActorForwardVector()).GetSafeNormal();
    const FVector2D Across(-Drive.Y,Drive.X);
    FVector Anchor;
    const bool StopNear=Stop&&LocalPosition(*Stop,Anchor)&&FVector::DistSquared2D(Anchor,Location)<FMath::Square(2340.);
    const FNRPaintedBay* Selected=nullptr;
    bool PaintNearStop=false,ChosenAtStop=false;
    double Best=DBL_MAX;
    for(const auto& Bay:StreetScenery->DisplayBays){
        const auto Centre=Bay.Centre();
        if(FMath::Abs(Location.Z-Centre.Z)>133.)continue;
        const auto Delta=FVector2D(Centre-Location);
        const bool AtStop=StopNear&&FVector::DistSquared2D(Anchor,Centre)<FMath::Square(1380.);
        PaintNearStop|=AtStop;
        if(Delta.SizeSquared()>FMath::Square(975.))continue;
        if(ParkedFleet&&ParkedFleet->Cars.Contains(Bay.Key))continue;
        const auto Longitudinal=FVector2D(Bay.C+Bay.D-Bay.A-Bay.B).GetSafeNormal();
        const double Alignment=FMath::Abs(Drive|Longitudinal);
        const double Along=Delta|Drive,Lateral=Delta|Across;
        const bool Latched=Guide.Shown&&Bay.Key==Guide.Locked;
        const double Range=Delta.Size();
        if(!Latched&&!Car->BackupLamp()&&!(AtStop&&Range<720.)&&
            (Range>395.||Alignment<.62||FMath::Abs(Lateral)>162.))continue;
        if(!Latched&&Car->BackupLamp()&&Along>225.&&Range>350.)continue;
        const double Score=Range+FMath::Abs(Lateral)*.55+225.*(1.-Alignment)
            -(Latched?121.:0.)-(AtStop?70.:0.);
        if(Score<Best){Selected=&Bay;Best=Score;ChosenAtStop=AtStop;}
    }
    if(!Selected){Guide.Hide();Guide.NearMarkedStop=PaintNearStop;return;}
    auto* Shape=Cast<UBoxComponent>(Car->GetRootComponent());
    const auto Extents=Shape?Shape->GetScaledBoxExtent():FVector(192.,87.,47.);
    const auto Tune=NRRoadCar::Handling(static_cast<NRRoadCar::Trim>(Car->BodyStyle()));
    const double Wheel=Car->SteerFraction()*Tune.steer/(1.+Speed*.00045);
    Guide.Fit(*Selected,Location,Drive,Across,Extents,FMath::Tan(Wheel)/246.,Car->BackupLamp(),Speed,Now);
    Guide.NearMarkedStop=PaintNearStop;
    Guide.AtStop=ChosenAtStop;
    Guide.Estimated=Selected->Inferred;
}

void ANRHUD::DrawBayGuide(){
    using namespace NRDash;
    if(!Canvas||!BayGuide.Shown)return;
    const Paint D(*this,Canvas);
    const auto& B=BayGuide;
    const bool Parked=B.Settled(FPlatformTime::Seconds());
    const Tone Colour=Parked?Safe:B.Within?Gold:White;
    const float W=226.f,H=189.f,X=D.w-W-26.f,Y=D.h-H-111.f;
    D.card(X,Y,W,H,10.f,Obsidian,Parked?Tone(Safe.R,Safe.G,Safe.B,.65f):B.Within?Tone(Gold.R,Gold.G,Gold.B,.55f):BorderBright,true);
    D.accentBar(X+1,Y+9,H-18,Parked?Safe:Gold,Aqua,3.f);
    D.label(Parked?TEXT("駐車完了"):B.Within?TEXT("区画内で停車"):TEXT("駐車ガイド"),X+13,Y+19,16,Colour,0,124,false,true);
    D.pill(B.Estimated?TEXT("推定"):TEXT("地図"),X+W-10,Y+19,18.f,Tone(1.f,1.f,1.f,.08f),Muted,1.f,7.f,true);
    D.box(X+12,Y+35,W-24,1,Border);
    // The inset fits both the entire car and the stripe quadrilateral. The
    // diagram always points nose-up; the manoeuvre direction changes with R.
    const double Aim=B.Backing?-1.:1.;
    double MinX=-B.HalfWidth-30.,MaxX=-MinX,MinY=-B.HalfLength-30.,MaxY=-MinY;
    for(const auto& V:B.Corners){
        MinX=FMath::Min(MinX,V.X);MaxX=FMath::Max(MaxX,V.X);
        MinY=FMath::Min(MinY,V.Y);MaxY=FMath::Max(MaxY,V.Y);
    }
    const double FitScale=FMath::Min(100./(MaxX-MinX),105./(MaxY-MinY));
    const FVector2D Origin(X+64.-(MinX+MaxX)*FitScale*.5,Y+95.+(MinY+MaxY)*FitScale*.5);
    auto ToScreen=[&](FVector2D P){return Origin+FVector2D(P.X,-P.Y)*FitScale;};
    auto Stroke=[&](FVector2D A,FVector2D Z,Tone Tint,float Width){
        const auto U=ToScreen(A),V=ToScreen(Z);
        D.line(U.X,U.Y,V.X,V.Y,Tint,Width);
    };
    D.rrect(X+10,Y+40,111,113,6.f,Black,10);
    D.rframe(X+10,Y+40,111,113,6.f,Border,1.f,10);
    for(int32 I=0;I<4;++I){
        const auto P=B.Corners[I],Q=B.Corners[(I+1)%4];
        if(!I){
            Stroke(P,FMath::Lerp(P,Q,.21),Colour,1.7f);
            Stroke(FMath::Lerp(P,Q,.79),Q,Colour,1.7f);
        }else Stroke(P,Q,Colour,1.7f);
    }
    auto Trace=[&](double Along,double Hand){
        const double A=B.Bend*Along;
        const double L=FMath::Abs(B.Bend)<1.e-7?0.:(1.-FMath::Cos(A))/B.Bend;
        const double F=FMath::Abs(B.Bend)<1.e-7?Along:FMath::Sin(A)/B.Bend;
        return FVector2D(L+Hand*B.HalfWidth*FMath::Cos(A),F+Aim*B.HalfLength-Hand*B.HalfWidth*FMath::Sin(A));
    };
    auto In=[&](FVector2D V){return V.X>=X+11&&V.X<=X+118&&V.Y>=Y+41&&V.Y<=Y+150;};
    if(!Parked)for(double Hand:{-1.,1.}){
        for(int32 I=0;I<16;++I){
            const auto A=Trace(Aim*I*32.,Hand),Z=Trace(Aim*(I*32.+22.),Hand);
            if(In(ToScreen(A))&&In(ToScreen(Z)))Stroke(A,Z,Gold,1.15f);
        }
    }
    const float CX=Origin.X,CY=Origin.Y,Side=B.HalfWidth*FitScale,End=B.HalfLength*FitScale;
    D.tag(CX-Side,CY-End,2*Side,2*End,Parked?Aqua:Lilac);
    D.poly({{CX-Side*.78,CY-End*.51},{CX+Side*.78,CY-End*.51},
            {CX+Side*.63,CY-End*.18},{CX-Side*.63,CY-End*.18}},Black);
    D.box(CX-Side*.7,CY+End*.4,Side*1.4f,End*.17f,Black);
    for(float Hand:{-1.f,1.f})D.box(CX+Hand*Side*.6f-1.5f,CY+End-2.5f,3.f,2.f,Rose);
    auto Space=[&](const TCHAR* Label,double Value,float Y0){
        D.label(Label,X+129,Y0,13,Muted);
        const auto Display=FMath::Abs(Value)>999.?FString(TEXT("—")):FString::Printf(TEXT("%.0f cm"),Value);
        D.label(Display,X+W-10,Y0,13,Value<0.?Danger:Value<8.?Gold:White,1,61,false,true);
    };
    if(FMath::Abs(B.Degrees)<30.&&B.CentreGap<298.){
        Space(TEXT("前"),B.Front,Y+53);Space(TEXT("左"),B.Left,Y+79);
        Space(TEXT("右"),B.Right,Y+105);Space(TEXT("後"),B.Rear,Y+131);
    }else{
        D.label(TEXT("区画の中心"),X+W-10,Y+55,13,Muted,1,78);
        D.label(FString::Printf(TEXT("%.1f m"),B.CentreGap*.01),X+W-10,Y+79,19,White,1,79);
        D.label(TEXT("向きの差"),X+W-10,Y+108,13,Muted,1,78);
        D.label(FString::Printf(TEXT("%.0f°"),FMath::Abs(B.Degrees)),X+W-10,Y+130,17,Gold,1,78);
    }
    D.label(Parked?TEXT("E   降車"):B.Within?TEXT("ブレーキで停止"):B.Backing?
        TEXT("後退    黄色の破線は予測位置"):TEXT("前進    R で進行方向を変更"),X+11,Y+168,13,Parked?Aqua:Muted,0,W-22);
}
