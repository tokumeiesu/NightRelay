// Non-musical contact, movement, and mechanism cues. Cache immutable PCM,
// create a separate voice so overlapping gestures never steal the same queue.
void ANRCharacter::ActionAudio(int32 EventType){
    static TArray<int16> Samples[10];
    const int32 K=FMath::Clamp(EventType,0,9);
    constexpr int32 Rate=22050;
    auto* PC=GetWorld()->GetFirstPlayerController();
    const double Dist=PC&&PC->GetPawn()?FVector::Dist(PC->GetPawn()->GetActorLocation(),GetActorLocation()):0.;
    if(Dist>3650.||(bNPCPreview&&K==8))return;
    const double Life=K==9?1.28:K==6?.64:(K==1||K==5||K==0)?.31:.16;
    auto& Data=Samples[K];
    if(Data.IsEmpty()){
        Data.SetNumUninitialized(int32(Life*Rate));
        FRandomStream R(1903+157*K);
        double Low=0.,Band=0.;
        for(int32 I=0;I<Data.Num();++I){
            const double T=double(I)/Rate,U=T/Life,N=R.FRand()*2.-1.;
            Low+=.063*(N-Low);Band+=.36*(N-Band);
            const double Wet=FMath::Sin(PI*U);
            const double Tick=N*FMath::Exp(-T*81.)+(T>.05?Band*.87*FMath::Exp(-94.*(T-.05)):0.);
            double Y=0.;
            switch(K){
            case 0:Y=Tick*.35+(Band-Low)*Wet*.65;break;
            case 1:Y=(Low*2.+Band*.34)*FMath::Pow(Wet,3.)+N*.15*Wet;break;
            case 2:case 3:case 4:Y=Tick*.65+FMath::Sin((K==4?5700.:3800.)*T)*.22*FMath::Exp(-35.*T)+Band*Wet*.33;break;
            case 5:Y=Tick*.61+(.27*FMath::Sin(17365.*T)+.14*FMath::Sin(21463.*T))*FMath::Exp(-11.*T);break;
            case 6:Y=Low*2.*FMath::Exp(-4.*T)+.65*FMath::Sin(330.*T-131.*T*T)*FMath::Exp(-7.2*T)+.54*Tick;break;
            case 7:Y=(.35*Band+2.*Low+.26*FMath::Sin(940.*T))*FMath::Exp(-20.*T);break;
            case 8:Y=.36*Tick+.15*FMath::Sin(6630.*T)*FMath::Exp(-27.*T);break;
            default:Y=(2.8*Low+.32*Band)*FMath::Pow(Wet,1.6)*U;break;
            }
            Data[I]=int16(FMath::Clamp(Y,-1.,1.)*25000.*FMath::Min(1.,(Life-T)*85.));
        }
    }
    auto* Sound=NewObject<USoundWaveProcedural>();Sound->NumChannels=1;Sound->SetSampleRate(Rate);Sound->Duration=float(Life);
    Sound->QueueAudio(reinterpret_cast<const uint8*>(Data.GetData()),Data.Num()*sizeof(int16));
    if(auto* Voice=UGameplayStatics::SpawnSoundAtLocation(this,Sound,GetActorLocation(),FRotator::ZeroRotator,
       float((K==6?.92:.54)/(1.+Dist*.0014)),FMath::FRandRange(.93f,1.07f)))Voice->StopDelayed(float(Life+.07));
}
void ANRCharacter::HitFeedback(const FHitResult& Hit,FVector Dir,int32 Kind){
    if(Kind==0&&Hit.GetComponent()&&!IsMelee()){
        const auto Xf=Hit.GetComponent()->GetComponentTransform();
        if(Action.Marks.Num()>=13)Action.Marks.RemoveAt(0);
        Action.Marks.Add(NRCombat::FState::FMark{Hit.GetComponent(),Xf.InverseTransformPosition(Hit.ImpactPoint),
            Xf.InverseTransformVectorNoScale(Hit.ImpactNormal),Action.Seconds});
    }
    const int32 Total=Kind==4?43:Kind==2?14:IsMelee()?13:Gun==NRAction::Shotgun?3:8;
    const FVector Axis=Hit.ImpactNormal.IsNearlyZero()?-Dir:FVector(Hit.ImpactNormal);
    for(int32 I=0;I<Total&&Action.Sparks.Num()<(bNPCPreview?24:80);++I){
        auto Vector=FMath::VRandCone(Axis,Kind==4?1.42f:1.24f);
        const double Speed=FMath::FRandRange(98.f,Kind==4?614.f:381.f);
        const double Life=FMath::FRandRange(.12f,Kind==4?.68f:.36f);
        const auto Ink=(Kind==4&&I%3)?FLinearColor(.04f,.77f,1.f):I%3?
            FLinearColor(1.f,.35f,.04f):FLinearColor(1.f,.8f,.43f);
        Action.Sparks.Add(NRCombat::FSpark{Hit.ImpactPoint+Axis*1.1,Vector*Speed,Ink,Life,Life,Kind});
    }
}

void ANRCharacter::DrawActionFX(float D){
    auto& A=Action;
    if(A.Cases.IsEmpty()&&A.Loose.IsEmpty()&&A.Marks.IsEmpty()&&A.Sparks.IsEmpty()&&A.Trail.IsEmpty()&&
        !A.Follow.Camera()&&A.Heavy<=0.&&!A.Slash.Active()&&FlashTime<=0.){
        if(ActionFX->IsVisible())ActionFX->SetVisibility(false);
        if(HotFX->IsVisible())HotFX->SetVisibility(false);
        return;
    }
    using V=FVector;using Ink=FLinearColor;
    NRHardware::FParts Solid,Light;
    const V Origin=GetActorLocation();
    const Ink Brass=NRHardware::Alloy(Ink(.78f,.42f,.095f)),Shade=NRHardware::Matte(Ink(.022f,.017f,.016f));
    const Ink Ice(.025f,.77f,1.f),Gold(.99f,.38f,.06f),White(.68f,.89f,1.f);
    FCollisionQueryParams Q(SCENE_QUERY_STAT(NRSpentRound),false,this);
    auto Colour=[](Ink C,double Energy){C.A=float(FMath::Clamp(Energy,0.,1.));return C;};
    auto Trace=[&](V From,V To,double Width,Ink C){
        if((To-From).SizeSquared()>.0001)Light.Beam(From,To,Width,Width,C);
    };
    for(int32 I=A.Loose.Num()-1;I>=0;--I){
        auto& Clip=A.Loose[I];Clip.Life-=D;
        if(Clip.Life<=0.||V::DistSquared(Clip.P,Origin)>FMath::Square(4500.)){A.Loose.RemoveAtSwap(I);continue;}
        const double Radius=Clip.Type==NRAction::Pistol?1.64:2.18;
        if(Clip.Bounces<3){
            const auto Prev=Clip.P;
            Clip.V.Z-=980.*D;Clip.P+=Clip.V*D;
            Clip.Q=(FRotator(236.*D,122.*D,-414.*D).Quaternion()*Clip.Q).GetNormalized();
            FHitResult Floor;
            if(GetWorld()->SweepSingleByChannel(Floor,Prev,Clip.P,FQuat::Identity,ECC_Visibility,
                FCollisionShape::MakeSphere(float(Radius)),Q)){
                const auto N=Floor.ImpactNormal.GetSafeNormal();
                Clip.P=Floor.ImpactPoint+N*(Radius+.07);
                if(!Clip.Bounces&&!bNPCPreview)ActionAudio(4);
                Clip.V=Clip.V.MirrorByVector(N)*.33;++Clip.Bounces;
                if(Clip.V.SizeSquared()<FMath::Square(58.)&&N.Z>.48)Clip.Bounces=3;
                if(Clip.Bounces>=3&&N.Z<.42)Clip.Bounces=2;
                if(Clip.Bounces>=3){
                    const V Axis=V::VectorPlaneProject(Clip.Q.GetAxisZ(),N).GetSafeNormal();
                    Clip.Q=FRotationMatrix::MakeFromYZ(N,Axis.IsNearlyZero()?V::ForwardVector:Axis).ToQuat();
                }
            }
        }
        NRWeaponKit::LooseMagazine(Solid,Clip.Type,Clip.P-Origin,Clip.Q);
    }
    for(int32 I=A.Cases.Num()-1;I>=0;--I){
        auto& Shell=A.Cases[I];Shell.Life-=D;
        if(Shell.Life<=0.){A.Cases.RemoveAtSwap(I);continue;}
        if(!Shell.V.IsNearlyZero()){
            const auto Prev=Shell.P;
            Shell.V.Z-=D*957.;Shell.P+=Shell.V*D;
            Shell.R+=FRotator(730.*D,180.*D,-351.*D);
            FHitResult Stop;
            if(GetWorld()->LineTraceSingleByChannel(Stop,Prev,Shell.P,ECC_Visibility,Q)){
                Shell.P=Stop.ImpactPoint+Stop.ImpactNormal*.86;
                Shell.V=Shell.bBounce?V::ZeroVector:Shell.V.MirrorByVector(Stop.ImpactNormal)*.38;
                Shell.bBounce=true;Shell.R.Pitch=0.;
            }
        }
        const auto Pos=Shell.P-Origin,Dir=Shell.R.Vector();
        const bool Plastic=Shell.Weapon==NRAction::Shotgun;
        const double H=Plastic?3.27:Shell.Weapon==NRAction::Marksman?2.54:Shell.Weapon==NRAction::Pistol?.98:1.94;
        const double W=Plastic?.99:Shell.Weapon==NRAction::Marksman?.6:.49;
        const Ink ShellPaint=Plastic?NRHardware::Paint(Ink(.52f,.042f,.016f)):Brass;
        Solid.Tube(Pos-Dir*H,Pos+Dir*H,W,ShellPaint,9);
        Solid.Tube(Pos+Dir*H,Pos+Dir*(H+.045),W*.83,Shade,9);
        Solid.Tube(Pos-Dir*(H+.09),Pos-Dir*H*(Plastic?.69:.87),W+.06,Brass,9);
    }
    for(int32 I=A.Marks.Num()-1;I>=0;--I){
        const auto& M=A.Marks[I];auto* OwnerPart=M.Parent.Get();
        if(!OwnerPart||!OwnerPart->IsVisible()||A.Seconds-M.Born>6.){
            A.Marks.RemoveAtSwap(I);continue;
        }
        const auto X=OwnerPart->GetComponentTransform();
        const auto Axis=X.TransformVectorNoScale(M.Normal);
        const auto Pos=X.TransformPosition(M.Point)-Origin;
        const double R=FMath::Min(1.,6.-(A.Seconds-M.Born));
        if(R>.02){
            Solid.Tube(Pos+Axis*.09,Pos+Axis*.16,1.6*R,NRHardware::Matte(Ink(.18f,.145f,.11f)),8);
            Solid.Tube(Pos+Axis*.16,Pos+Axis*.21,1.01*R,Shade,7);
        }
    }
    for(int32 I=A.Sparks.Num()-1;I>=0;--I){
        auto& S=A.Sparks[I];S.Life-=D;
        if(S.Life<=0){A.Sparks.RemoveAtSwap(I);continue;}
        S.V.Z-=D*(S.Style==4?881.:606.);
        S.P+=S.V*D;const V P=S.P-Origin;
        const double Life=S.Life/S.Time;
        Trace(P,P-S.V*(.038*Life),.16+Life*(S.Style==4?1.21:.56),Colour(S.Ink,Life));
    }
    const double Span=Gun==NRAction::Baton?.077:.18;
    while(!A.Trail.IsEmpty()&&A.Seconds-A.Trail[0].Born>=Span)A.Trail.RemoveAt(0);
    for(int32 I=1;I<A.Trail.Num();++I){
        const auto& L=A.Trail[I-1];const auto& R=A.Trail[I];
        if(V::DistSquared(L.B,R.B)>FMath::Square(67.))continue;
        const double Strength=FMath::Square(1.-(A.Seconds-L.Born)/Span);
        const auto P=L.B-Origin,T=R.B-Origin;
        const bool Blade=Gun==NRAction::Saber;
        const double Alpha=Strength*(Blade?.44:.072);
        Light.Quad(FMath::Lerp(L.A,L.B,.29)-Origin,P,T,FMath::Lerp(R.A,R.B,.29)-Origin,
                   Colour(Blade?Ice:Gold,Alpha*.53));
        Light.Quad(FMath::Lerp(L.A,L.B,.79)-Origin,P,T,FMath::Lerp(R.A,R.B,.79)-Origin,
                   Colour(Blade?Ice:Gold,Alpha));
        Trace(P,T,Blade?1.24:.44,Colour(White,Strength*(Blade?1.:.26)));
        if(Blade)Trace(FMath::Lerp(L.A,L.B,.65)-Origin,FMath::Lerp(R.A,R.B,.65)-Origin,.9,Colour(Ice,Strength*.66));
    }
    const double F=A.Slash.Frame;
    if(Gun==NRAction::Saber&&F>58.&&F<107.){
        const double Grow=NRTrack::Window(F,58.,74.,96.,107.);
        const auto X=GetActorQuat();
        for(int32 Band=0;Band<3;++Band){
            auto Point=[&](double U){
                const double An=F*.198+Band*(PI*2./3.)-U*4.5;
                const double Radius=(41.+U*49.)*Grow;
                return X.RotateVector({Radius*FMath::Cos(An),Radius*FMath::Sin(An),42.-U*83.+27.*FMath::Sin(An+F*.084)});
            };
            for(int32 I=0;I<29;++I){
                const double U=double(I)/29.;
                Trace(Point(U),Point(U+1./29.),.24+Grow*(1.-U)*1.5,Colour(Band?Ice:Gold,Grow*(1.-U)*.78));
            }
        }
    }
    if(A.Heavy>0.&&!A.Wave.Front.IsEmpty()){
        const auto Center=A.Slam-Origin+A.Up*2.5;
        using Pulse=NRCombat::FGroundWave;
        for(int32 Band=0;Band<2;++Band){
            const double T=FMath::Clamp((.87-A.Heavy-Band*.112)/.72,0.,1.);
            if(T<=0.||T>=1.)continue;
            const double Radius=Pulse::Radius(.87-A.Heavy,Band);
            for(int32 J=0;J<Pulse::Sectors;++J){
                const double Until=FMath::Max(A.Wave.Front[J].End,A.Wave.Front[(J+1)%Pulse::Sectors].End);
                if(Until<Radius-4.)continue;
                const V L=Center+A.Wave.Rim(J,Radius),R=Center+A.Wave.Rim(J+1,Radius);
                const double W=4.+9.*(1.-T);
                Light.Quad(L,R,Center+A.Wave.Rim(J+1,Radius+W),Center+A.Wave.Rim(J,Radius+W),
                    Colour(Ice,.54*FMath::Square(1.-T)));
                Trace(L,R,1.46,Colour(Band?Gold:White,.89*(1.-T)));
            }
        }
    }
    const auto& Fly=A.Follow;
    if(Fly.Camera()&&!Fly.Fired){
        const V P=NRActionCamera::Projectile(Fly)-Origin,Axis=(Fly.B-Fly.A).GetSafeNormal();
        V X,Y;Axis.FindBestAxisVectors(X,Y);
        Solid.Tube(P-Axis*4.7,P-Axis*2.1,.83,Brass,16,.82);
        Solid.Tube(P-Axis*2.1,P,.82,NRHardware::Alloy(Ink(.72f,.24f,.082f)),16,.054);
        Solid.Tube(P-Axis*4.8,P-Axis*4.5,.84,NRHardware::Alloy(Ink(.21f,.12f,.06f)),12);
        for(int32 I=0;I<2;++I){
            auto Helix=[&](double U){
                const double Phase=I*PI+U*PI*3.-Fly.Clock*16.;
                return P-Axis*(4.8+U*84.)+(X*FMath::Cos(Phase)+Y*FMath::Sin(Phase))*(1.4+U*4.2);
            };
            for(int32 K=0;K<36;++K){
                const double U=double(K)/36.;
                Trace(Helix(U),Helix(U+1./36.),.072+.11*U,Colour(White,.34*(1.-U)));
            }
        }
    }
    if(FlashTime>0&&Armed()&&!IsMelee()&&!Fly.Camera()){
        const V Tip=Flash->GetComponentLocation()-Origin,Along=HeldObject->GetForwardVector();
        const double Alpha=FlashTime/.062;
        Light.Tube(Tip,Tip+Along*(6.+14.*Alpha),3.3,Colour(Gold,Alpha),9,.16);
        Light.Tube(Tip,Tip+Along*(4.+9.*Alpha),1.73,Colour(Ink(1.,.86,.5),Alpha),7,.4);
    }
    auto Submit=[&](UProceduralMeshComponent* Target,const NRHardware::FParts& Part){
        const bool Visible=!Part.I.IsEmpty();
        if(Target->IsVisible()!=Visible)Target->SetVisibility(Visible);
        if(Visible){Target->SetWorldLocation(Origin);Part.Set(Target);}
    };
    Submit(ActionFX,Solid);Submit(HotFX,Light);
}
