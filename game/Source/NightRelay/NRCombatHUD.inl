namespace NRCombatDisplay {
using namespace NRDash;
inline Tone Fade(Tone C,double A){C.A*=float(FMath::Clamp(A,0.,1.));return C;}
inline void Incoming(const Paint& D,const ANRCharacter& C){
    const auto& A=C.ActionState();if(A.Warn<=0.)return;
    const float X=D.w*.5f,Y=D.h*.5f;
    const float Angle=float(FMath::DegreesToRadians(FRotator::NormalizeAxis(A.Incoming-C.GetControlRotation().Yaw)));
    const float Energy=float(FMath::Min(1.,A.Warn*2.6));
    const float R=87+float(FMath::Max(A.Warn-1.,0.)*49.);
    for(int I=0;I<4;++I){
        const float Half=.60f-float(I)*.095f;
        D.arcRing(X,Y,R+2.f*I,R+2.f*I+2.5f,Angle-Half,Angle+Half,Fade(Danger,Energy*(.25+.19*I)),18);
    }
    auto Mark=[&](double Bias,float Radius){return FVector2D(X+FMath::Sin(Angle+Bias)*Radius,Y-FMath::Cos(Angle+Bias)*Radius);};
    D.poly({Mark(-.066,R+10),Mark(.066,R+10),Mark(0,R+19)},Fade(Danger,Energy));
}
inline void Award(const Paint& D,const ANRCharacter& C,float X,float Y){
    const auto& A=C.ActionState();if(A.ScoreTime<=0.)return;
    const double T=FMath::Clamp(A.ScoreTime*3.5,0.,1.);
    const float At=Y-10.f*float(1.-T);
    D.hgrad(X-156,At-15,156,30,Fade(Black,0.),Fade(Black,.75*T));
    D.disk(X-108,At-2,7,Fade(Gold,T),18);D.box(X-112,At+1,8,6,Fade(Gold,T));
    for(int I:{-1,1})D.disk(X-108+I*2.6f,At-1,1.6f,Fade(Black,T),10);
    D.label(FString::Printf(TEXT("+%d  XP"),A.Award),X-7,At,18,Fade(Gold,T),1,88,true,true);
}
inline void Optics(const Paint& D,const ANRCharacter& C){
    const auto& A=C.ActionState();
    const float X=D.w*.5f,Y=D.h*.5f;
    const double T=FMath::SmoothStep(.52,1.,A.Optic);
    const float R=float(FMath::Min(X,Y)*(.97+.34*(1.-T)));
    const auto Night=Fade(Tone(.002f,.004f,.005f,1.f),T);
    const auto Green=Fade(Tone(.46f,1.f,.62f,.98f),T),Dim=Fade(Tone(.18f,.87f,.39f,.84f),T);
    const auto Line=Fade(Tone(.012f,.023f,.016f,.96f),T);
    D.arcRing(X,Y,R,FMath::Sqrt(X*X+Y*Y)+18,-PI,PI,Night,64);
    for(int I=1;I<=9;++I)D.arcRing(X,Y,R-I*3,R-(I-1)*3,-PI,PI,Fade(Black,T*.66*(1.-I/10.)),64);
    D.ring(X,Y,R-11,Dim,1,64);
    for(int Side:{-1,1}){
        D.line(X+Side*4,Y,X+Side*(R-8),Y,Line,1.6);
        D.line(X,Y+Side*4,X,Y+Side*(R-8),Line,1.6);
        D.line(X+Side*R*.54f,Y,X+Side*(R-6),Y,Line,5);
        D.line(X,Y+Side*R*.58f,X,Y+Side*(R-8),Line,5);
        for(int I=1;I<13;++I){
            const float Offset=Side*I*R*.042f,Height=I%4==0?11.f:I%2==0?6.f:3.f;
            D.line(X+Offset,Y-Height,X+Offset,Y+Height,Green,1.3f);
            D.line(X-Height,Y+Offset,X+Height,Y+Offset,Green,1.3f);
            if(I%4==0)D.label(FString::FromInt(I),X+Offset,Y+22,10,Green,.5f,0,true,true);
        }
    }
    const bool Tracked=A.Focus.IsValid();
    if(Tracked){
        const float S=float(38.-A.Lock*16.);
        for(int I:{-1,1})for(int J:{-1,1}){
            D.line(X+S*I,Y+S*J,X+(S-9)*I,Y+S*J,Fade(Danger,T),2);
            D.line(X+S*I,Y+S*J,X+S*I,Y+(S-9)*J,Fade(Danger,T),2);
        }
    }
    D.disk(X,Y,2.1f,Tracked?Fade(Danger,T):Green,12);
    const int Magnification=A.Zoom==0?3:A.Zoom==1?6:10;
    const auto Range=A.Range>.01?FString::Printf(TEXT("%.0f m"),A.Range):FString(TEXT("— m"));
    D.label(Range,X+R*.29f,Y+R*.31f,17,Green,.5f,135,true,true);
    D.label(FString::Printf(TEXT("×%d"),Magnification),X-R*.29f,Y+R*.31f,16,Green,.5f,82,true,true);
    for(int I=0;I<10;++I)D.box(X-44+I*9,Y+R*.74f,7,3,I<10*A.Stability?Green:Fade(White,.21*T));
}
inline void Main(const Paint& D,const ANRCharacter& C,float Row){
    const auto& A=C.ActionState();
    const float X=D.w*.5f,Y=D.h*.5f;
    if(A.Follow.Camera()){Award(D,C,D.w-28,52);return;}
    const bool Melee=C.IsMelee(),Lens=A.Optic>.52;
    if(Lens)Optics(D,C);
    Incoming(D,C);
    if(!C.IsArmed())return;
    if(A.Cinematic()){Award(D,C,D.w-28,52);return;}
    const auto& Mag=C.CombatState();
    const int32 K=C.ActiveGun();
    const float Right=D.w-25.f,At=Lens?D.h-55.f:Row+16.f;
    D.hgrad(Right-215,At-25,215,55,Fade(Black,.02),Fade(Black,.77));
    NRWeaponGlyph::Draw(D,K,Right-(Melee?57.f:148.f),At-6,Melee?1.16f:.88f,White);
    if(A.Exchange.Active()){
        const float Alpha=float(A.Exchange.Fraction());
        const auto ChangeTint=A.bPendingPress?Gold:Aqua;
        D.box(Right-190,At+17,181,2.5,Fade(White,.23));
        D.box(Right-190,At+17,181*Alpha,2.5,ChangeTint);
        if(!Melee)D.label(NRCombat::Label(K),Right-4,At-5,15,White,1,100,true,true);
        D.arcRing(X,Y,12,13.5f,-PI*.5,-PI*.5+2.*PI*Alpha,Fade(ChangeTint,.86),32);
        Award(D,C,Right,At+56.f);return;
    }
    if(!Melee){
        const int32 Max=NRAction::Guns[K].capacity;
        const bool Low=Mag.ammo<=FMath::Max(1,Max/5);
        D.label(FString::Printf(TEXT("%02d"),Mag.ammo),Right-58,At-5,29,Low?Gold:White,1,56,true,true);
        D.label(FString::Printf(TEXT("/ %02d"),Mag.reserve),Right-7,At-2,14,Muted,1,50,true,true);
        for(int I=0;I<Max;++I){
            const float Step=178.f/Max;
            D.box(Right-186+I*Step,At+17,Step-1.5f,4,I<Mag.ammo?(Low?Gold:White):Fade(White,.17));
        }
        if(C.ReloadTime()>0.){
            D.arcRing(X,Y,22,25,0,2*PI,Fade(Black,.74),48);
            D.arcRing(X,Y,22,25,0,2*PI*C.LoadProgress(),Aqua,48);
            D.label(TEXT("装填中"),X,Y+43,13,White,.5f,91,true,true);
        }else if(Mag.ammo==0)D.label(Mag.reserve?TEXT("T  再装填"):TEXT("弾切れ"),X,Y+48,14,Gold,.5f,160,true,true);
        if(!Lens){
            const float Spread=C.SpreadPixels();const bool On=A.Focus.IsValid();
            const auto Col=On?Danger:White;
            for(int Side:{-1,1})for(float Width:{3.4f,1.5f}){
                const auto Line=Width>2?Black:Col;
                D.line(X+Spread*Side,Y,X+(Spread+6)*Side,Y,Line,Width);
                D.line(X,Y+Spread*Side,X,Y+(Spread+6)*Side,Line,Width);
            }
            D.disk(X,Y,1.65f,Col,12);
            if(On)D.ring(X,Y,Spread+3,Fade(Danger,.71),1.2f,32);
            if(C.InCover())D.label(A.Cover.Exposed?TEXT("カバー中"):TEXT("左右に移動して射線を確保"),X,Y+82,12,A.Cover.Exposed?Aqua:Gold,.5f,268,true,true);
        }
    }else{
        D.label(NRCombat::Label(K),Right-4,At+19,14,Aqua,1,158,true,true);
        if(A.Chain>0.&&A.HitCount>1)D.label(FString::Printf(TEXT("%d HIT"),A.HitCount),Right,At+53,21,Gold,1,0,true,true);
        const bool Able=C.GetStamina()>=8.f&&!A.Slash.Active();
        if(A.Duel.ETA>=0.&&A.Counter<=0.){
            const float Dir=float(FMath::DegreesToRadians(FRotator::NormalizeAxis(A.Duel.Yaw-C.GetControlRotation().Yaw)));
            const float Extent=.14f+.57f*float(FMath::Clamp(A.Duel.ETA/.45,0.,1.));
            const bool Facing=FMath::Cos(Dir)>.33;
            const bool Timely=Facing&&Able&&A.Duel.ETA>=NRCombat::RaiseGuard&&A.Duel.ETA<=NRCombat::ParryTime;
            const auto Tint=Timely?Aqua:Gold;
            D.arcRing(X,Y,52,60,Dir-Extent,Dir+Extent,Fade(Black,.71),23);
            D.arcRing(X,Y,54,58,Dir-Extent,Dir+Extent,Tint,23);
            auto Point=[&](float Delta,float R){return FVector2D(X+FMath::Sin(Dir+Delta)*R,Y-FMath::Cos(Dir+Delta)*R);};
            D.poly({Point(-.093f,63),Point(.093f,63),Point(0.,72)},Tint);
            if(A.Slash.Guard<=.2&&!A.Slash.Active())
                D.label(!Able?TEXT("スタミナ不足"):!Facing?TEXT("敵の方向を向く"):Timely?TEXT("右クリック  弾く"):TEXT("右長押し  ガード"),
                    X,Y+86,13,Tint,.5f,216,true,true);
        }
        if(A.Counter>0.){
            const float Remaining=float(FMath::Clamp(A.Counter/FMath::Max(A.Duel.Duration,.001),0.,1.));
            D.arcRing(X,Y,46,54,2.44f,3.84f,Fade(Black,.79),22);
            D.arcRing(X,Y,48,52,PI-.7f*Remaining,PI+.7f*Remaining,Able?Gold:Muted,22);
            D.label(Able?TEXT("左クリック  反撃"):TEXT("スタミナ不足"),X,Y+71,14,Able?Gold:Muted,.5f,196,true,true);
        }else if(A.Slash.Guard>.2){
            D.arcRing(X,Y,47,50,PI-.58f*float(A.Slash.Guard),PI+.58f*float(A.Slash.Guard),Able?Aqua:Muted,18);
            D.label(Able?TEXT("ガード"):TEXT("スタミナ不足"),X,Y+86,13,Able?Aqua:Muted,.5f,152,true,true);
        }
    }
    if(A.HitPulse>0.&&!A.HitWorld){
        const float L=7+float(A.HitPulse*22.);
        for(int I:{-1,1})for(int J:{-1,1})
            D.line(X+I*L,Y+J*L,X+I*(L+6),Y+J*(L+6),A.Down?Gold:A.Weak?Danger:White,2.3f);
    }
    Award(D,C,Right,Lens?52.f:At+(Melee?93.f:56.f));
}
}
