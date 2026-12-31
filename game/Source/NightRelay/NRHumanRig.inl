// Shared pose solver for all Rocketbox figures. Equipment remains a separate
// section so changing a weapon does not reallocate or re-decode a face.
struct FNRHumanRig {
    enum Joint { Hips, Spine, Skull, LThigh, LShin, LShoe, LBicep, LSleeve, LPalm,
                 RThigh, RShin, RShoe, RBicep, RSleeve, RPalm, Receiver, Count };
    using V=FVector;
    using C=FLinearColor;
    struct Ring {double Z,X,Y,A=0,B=0,Shade=1.;};
    struct Bind {V P,N,T;int32 Bone;};
    TArray<Bind> Rest;
    TArray<V> Positions,Normals;
    TArray<FProcMeshTangent> Tangents;
    TArray<FVector2D> UV;
    TArray<C> Colours;
    TArray<int32> Faces;
    FTransform Pose[Count];
    int32 Held=-1;
    double Width=1,Height=1;
    bool Created=false,SkinPass=false,Detailed=false;
    void Vert(int32 J,V P,V N,V T,C Tint,double U,double W){
        Rest.Add({P,N,T,J});UV.Emplace(U,W);Tint.A=J==Receiver?.94f:SkinPass?.50f:.04f;Colours.Add(Tint);
    }
    void Block(int32 J,V P,V Size,C Tint,FRotator Angle=FRotator::ZeroRotator){
        const V A=Angle.RotateVector({Size.X*.5,0,0}),B=Angle.RotateVector({0,Size.Y*.5,0}),D=Angle.RotateVector({0,0,Size.Z*.5});
        auto Side=[&](V Z,V X,V Y){
            const V N=Z.GetSafeNormal(),T=X.GetSafeNormal();const int K=Rest.Num();
            Vert(J,P+Z-X-Y,N,T,Tint,0,0);Vert(J,P+Z+X-Y,N,T,Tint,1,0);
            Vert(J,P+Z+X+Y,N,T,Tint,1,1);Vert(J,P+Z-X+Y,N,T,Tint,0,1);
            Faces.Append({K,K+2,K+1,K,K+3,K+2});
        };
        Side(A,B,D);Side(-A,-B,D);Side(B,D,A);Side(-B,-D,A);Side(D,A,B);Side(-D,-A,B);
    }
    static double Barrel(int Type){return NRWeaponKit::Muzzle(Type);}
    void Put(int J,V P,FQuat Q=FQuat::Identity){Pose[J]=FTransform(Q,P);}
    void Bone(int J,V A,V B,V Forward,double Length){
        Pose[J]=FTransform(FRotationMatrix::MakeFromZX(B-A,Forward).ToQuat(),A,V(1,1,(B-A).Size()/Length));
    }
    void Upload(UProceduralMeshComponent* Mesh){
        for(int I=0;I<Rest.Num();I++){
            const auto& R=Rest[I];const auto& M=Pose[R.Bone];
            Positions[I]=M.TransformPosition(R.P);
            Normals[I]=M.TransformVectorNoScale(R.N);
            Tangents[I]=FProcMeshTangent(M.TransformVectorNoScale(R.T),false);
        }
        if(!Created){
            Mesh->CreateMeshSection_LinearColor(0,Positions,Faces,Normals,UV,Colours,Tangents,false,false);Created=true;
        }else Mesh->UpdateMeshSection_LinearColor(0,Positions,Normals,UV,Colours,Tangents,false);
    }
};

void ANRCharacter::UpdateHuman(float D){
    PoseClock+=D;PoseDelay-=D;
    const int32 Weapon=Armed()?Gun:-1;
    const bool Blade=Weapon>=0&&NRAction::Blade(Gun);
    const bool Eyes=(InFirstPerson()&&!(Blade&&Action.Flow>.42)&&!Action.Follow.Camera())||HasCabinArms();
    const bool Visible=!IsHidden()&&(!Eyes||Weapon>=0||HandlingDoor()||HasCabinArms());
    const bool BodyShown=Visible&&Action.Optic<.66;
    if(Figure->IsVisible()!=BodyShown)Figure->SetVisibility(BodyShown);
    const bool Show=Visible&&Weapon>=0&&Action.Optic<.78&&!Action.Follow.Camera();
    if(HeldObject->IsVisible()!=Show)HeldObject->SetVisibility(Show,true);
    if(!Visible){if(IsHidden()&&Body.Bound&&PoseClock>3.f){Body=FNRBodyInstance{};Figure->ClearAllMeshSections();Figure->SetMaterial(0,nullptr);}return;}
    using R=FNRHumanRig;
    using V=FVector;
    if(Rig&&Rig->Held==Weapon&&PoseDelay>0)return;
    const auto* FocusPC=GetWorld()->GetFirstPlayerController();
    const APawn* Viewer=FocusPC?static_cast<APawn*>(FocusPC->GetPawn()):nullptr;
    const bool Detail=!bNPCPreview||!Viewer||V::DistSquared(GetActorLocation(),Viewer->GetActorLocation())<
        FMath::Square(Rig&&Rig->Detailed?1670.:1340.);
    if(!Rig||Rig->Held!=Weapon){
        Rig=MakeShared<R>();Rig->Held=Weapon;
        if(Weapon>=0){
            NRWeaponKit::Assemble(Weapon,HeldObject,SlidePart,MagazinePart);
            SlidePart->SetVisibility(Show);MagazinePart->SetVisibility(Show);
        }
    }
    Rig->Detailed=Detail;
    if(bNPCPreview){
        auto* PC=GetWorld()->GetFirstPlayerController();
        APawn* Focus=PC?static_cast<APawn*>(PC->GetPawn()):nullptr;
        const double Range=Focus?V::DistSquared(GetActorLocation(),Focus->GetActorLocation()):0;
        PoseDelay=Range>3500.*3500.?.14f:Range>1200.*1200.?.0625f:.033f;
        if(Range>FMath::Square(1900.)&&Body.Bound&&!Figure->WasRecentlyRendered(.65f))PoseDelay=.33f;
    }
    auto& B=*Rig;
    const double Elapsed=FMath::Min(.2,double(PoseClock));PoseClock=0;
    const double Half=GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
    const V Local=GetActorQuat().UnrotateVector(bTransitManaged?StepVelocity:GetVelocity());
    const double Speed=Local.Size2D(),Run=FMath::Clamp((Speed-260.)/300.,0.,1.);
    const double Gait=Action.Slash.Active()?0.:FMath::Clamp(Speed/136.,0.,1.)*(1.-Fall)*(1.-SeatBlend);
    HumanPhase=FMath::Fmod(HumanPhase+float(Elapsed*FMath::Clamp(Speed*.043,0.,16.)),float(2*PI));
    const double T=HumanPhase,S=FMath::Sin(T),C=FMath::Cos(T);
    const double Breath=FMath::Sin(GetWorld()->GetTimeSeconds()*2.61+PersonSeed*.38);
    const double Wet=bTransitManaged?0.:SwimWeight,Fast=FMath::Clamp(Speed/152.,0.,1.)*Wet;
    const double Reach=Weapon>=0?Raise:0;
    const auto& Sw=Action.Slash;
    const auto Swing=Blade?NRCombatMotion::Strike(Sw.Frame,Sw.Recover,Sw.Guard,Gun):NRCombatMotion::FPose{};
    const double Stance=Blade?0.:Reach*(1.-Wet);
    const auto& Wall=Action.Cover;
    const double Dip=Wall.Stance*(Wall.Low?48.:15.)*(1.-Wall.Lean*(Wall.Low?1.:.45));
    const double Peek=Wall.Lean*Wall.Sign*(Wall.Low?8.:29.);
    const double Kneel=NRTrack::Window(DownTime,0.,.18,.32,.65);
    const double Flinch=Action.Flinch;
    const double Bob=(1.25+Run)*Gait*(1.-FMath::Cos(2*T))*.5;
    const double H=(1.+.05*(CharHeightPreset-2))*(1.+.01*FaceShape.Genome.X[102]),W=1.+.05*(CharBuildPreset-2);
    // Invert the final height/width pass before solving the world-space hand contact.
    V Handle=GetActorTransform().InverseTransformPosition(ContactPoint);
    Handle.Z=(Handle.Z+Half)/H-Half;Handle.Y/=W;
    const V Normal=GetActorQuat().UnrotateVector(ContactNormal);
    const double LookAt=FMath::Clamp(Handle.Rotation().Yaw,-67.,67.)*ContactWeight;
    // Allow the shoulder girdle to follow a pulling hand without stretching
    // the forearm. A lower latch also bends the knees and tilts the chest.
    const double Extend=FMath::SmoothStep(43.,79.,Handle.Size2D())*ContactWeight;
    const double Lower=FMath::SmoothStep(33.,70.,-Half+139.-Handle.Z)*ContactWeight*(1.-SeatBlend);
    const V Follow=Handle.GetSafeNormal2D()*(Extend*8.);
    const double DryZ=-Half-Dip-Swing.Low-43.*Kneel+(89.-Bob-4.*Stance-4.1*Run)*B.Height-41.*SeatBlend-26.*EntryDuck-3.*ContactWeight-6.*Lower;
    const V Root(EntryDuck*9.+Follow.X-.55*Flinch,Follow.Y+Peek*.47+1.69*S*Gait*(1-Wet)+4.*ContactWeight*(ContactSide?1.:-1.),FMath::Lerp(DryZ,double(WaterOffset)-54.+Fast*38.+2.36*FMath::Cos(2*Stroke),Wet)-Fall*(Half-15.+DryZ));
    const FQuat Tilt=FRotator(-10.*Wet-65.*Fast+Fall*85.,0,3.8*Wet*FMath::Cos(Stroke)+Fall*13.).Quaternion();
    const FQuat Chest=Tilt*FRotator(-2.-Run*9.-Stance*7.+Stagger*13.+Swing.Pitch-14.*Kneel-8.*Wall.Stance+.65*Breath+6.*SeatBlend-26.*EntryDuck-9.*ContactWeight-10.*Extend-7.*Lower,
        -7.*S*Gait*(1.-Stance)-10.*Stance+LookAt*.41+Swing.Twist+Flinch*FMath::Sin(Action.YawDamage)*16.,Peek*.37+1.7*S*Gait+Fast*19.*FMath::Sin(Stroke)).Quaternion();
    B.Put(R::Hips,Root,Tilt*FRotator(0,6.*S*Gait+Swing.Twist*.42,0).Quaternion());B.Put(R::Spine,Root,Chest);
    B.Pose[R::Spine].SetScale3D({1,B.Width,1});
    const auto Spine=[&](V P){P.Y*=B.Width;return Root+Chest.RotateVector(P);};
    const double Aim=FMath::Clamp(double(FRotator::NormalizeAxis(bNPCPreview?(TargetPoint-GetActorLocation()).Rotation().Pitch:GetControlRotation().Pitch)),-62.,62.);
    const double Sale=bCounterStaff?FMath::Sin(PI*double(ReceiptTime)/1.65):0.;
    B.Put(R::Skull,Spine({1.16,0,64.1})+Tilt.RotateVector({1.5-5.*Fast,0,7.89}),
        Tilt*FRotator(2.+Fast*52.+Aim*Stance*.72-Sale*14.-19.*ContactWeight-12.*EntryDuck+Swing.Pitch*.42-21.*Kneel,GuestYaw+Swing.Twist*.23+LookAt*.92+Fast*42.*FMath::Sin(Stroke)+Stance*5.+(1.-Stance)*Breath*3.1,Fast*18.*FMath::Cos(Stroke)).Quaternion());
    auto Solve=[&](V A,V End,V Bend,double L){
        const auto Axis=(End-A).GetSafeNormal();const auto Dir=(Bend-Axis*V::DotProduct(Axis,Bend)).GetSafeNormal();
        return (A+End)*.5+Dir*FMath::Sqrt(FMath::Max(0.,L*L-.25*V::DistSquared(A,End)));
    };
    const V Along=Speed>1.?V(Local.X,Local.Y,0)/Speed:V::ForwardVector;
    const double Drawing=FMath::Clamp(SwapDelay/.22,0.,1.);
    const V Stock=Spine({2.,14.,45.4})-Root;
    const auto Hold=Weapon>=0&&!Blade?NRCombatMotion::Firearm(Gun,Aim,Stance,Recoil,Drawing,Loading,
        Eyes,HeadViewOffset()-Root,Stock,Wall.Stance*(1.-Wall.Lean),Wall.Sign,Gait*(1.-Stance),Action.Bolt,Action.SinceShot):NRCombatMotion::FHold{};
    const V SwingOrigin=Sw.Active()?NRCombatMotion::StrikeOrigin(Swing,Half):Root;
    const V Grip=Blade?SwingOrigin+Swing.Grip:Root+Hold.Grip;
    const FQuat Q=Blade?Swing.Q:Hold.Q;
    B.Put(R::Receiver,Grip,Q);
    for(int Side=0;Side<2;Side++){
        const int J=R::LThigh+Side*6;const double Sign=Side?1.:-1.,Step=Sign*S,Advance=Sign*C;
        const V Hip=Root+Tilt.RotateVector({0,8.83*Sign,0});
        V Foot=V(1.+Stance*Sign*-10.,Sign*(9.42+Stance*4.9),-Half+8.9)
            +Along*(Step*Gait*(21.+10.*Run))+V(0,0,FMath::Max(0.,Advance)*Gait*(12.+20.*Run));
        if(GetCharacterMovement()->IsFalling())Foot+=V(15.*Sign,0,Sign>0?16.:29.);
        if(Blade)Foot+=V(-Swing.Stride*Sign*.76,Sign*FMath::Min(13.,Swing.Stride*.42),Swing.Lift*(Side?.39:1.));
        Foot+=V(Sign*5.*Wall.Stance,Sign*(5.*Wall.Stance+Kneel*4.),0.)+V(-29.*Kneel,0.,0.);
        Foot+=V(Sign>0?41.:-28.,Sign*9.,Sign>0?42.:16.)*GripPose;
        const double Kick=FMath::Sin(Stroke*2.+PI*Side);
        V Paddle=Hip+Tilt.RotateVector({(5.+Kick*10.)*Fast+Wet*Sign*6.,Sign*(4.+4.*Kick),-68.-Fast*7.});
        Foot=FMath::Lerp(Foot,Paddle,Wet);
        Foot=FMath::Lerp(Foot,Hip+Tilt.RotateVector({4.,Sign*11.,-72.}),double(Fall));
        Foot=FMath::Lerp(Foot,V(DrivingSeat?57.:39.,Sign*(DrivingSeat?15.:12.),-Half+(DrivingSeat?14.:9.)),double(SeatBlend));
        if(bTransitManaged&&FootBlend[Side]>.001){
            V Target=GetActorTransform().InverseTransformPosition(Feet[Side]);
            Target.Z=(Target.Z+Half)/H-Half;Target.Y/=W;
            Target=Hip+(Target-Hip).GetClampedToMaxSize(81.*B.Height);
            Foot=FMath::Lerp(Foot,Target,FootBlend[Side]);
        }
        const V Knee=Solve(Hip,Foot,Tilt.RotateVector({1.,Sign*.12,0}),40.5*B.Height);
        B.Bone(J,Hip,Knee,Tilt.GetForwardVector(),41);B.Bone(J+1,Knee,Foot,Tilt.GetForwardVector(),40);
        B.Put(J+2,Foot,Tilt*FRotator(-25.*Gait*(1.-FootBlend[Side])*FMath::Max(0.,Advance)-51.*Wet,Sign*7.,0).Quaternion());
        V ShoulderJoint=Spine({-.63,20.45*Sign,46.7});
        if(ContactWeight>.001f&&Side==ContactSide){
            const auto ToGrip=Handle-ShoulderJoint;
            ShoulderJoint+=ToGrip.GetSafeNormal()*(FMath::Clamp(ToGrip.Size()-62.,0.,4.5)*ContactWeight);
        }
        V Wrist=ShoulderJoint+V(7.-Step*Gait*(21.+8.*Run)+Run*18.,Sign*4.42,-53.+Gait*8.+Run*20.-Advance*Run*9.);
        V Bend(-.7,Sign*.5,-1.);
        if(bCounterStaff){
            // Pass the purchase across the register, then return both hands
            // to a comfortable height above the worktop.
            Wrist=V(29.+(Side?14.:6.)*Sale+Breath,Sign*(13.+4.*Sale),-Half+103.+Sale*11.);
            Bend=V(-.45,Sign*.78,-1.);
        }
        V PalmDir=V::ForwardVector;
        double WeaponWeight=0.;
        if(Weapon>=0){
            PalmDir=Blade?(Side?Q.RotateVector({.52,-.53,.67}):FMath::Lerp(V(.83,.47,.28),Q.RotateVector({.52,.53,.67}),Swing.Join).GetSafeNormal()):
                Side?Q.RotateVector({.63,-Sign*.22,.75}):Hold.LeftDir;
            const V Target=Blade?(Side?Grip:SwingOrigin+Swing.Free)-PalmDir*7.1:
                Side?Grip+Q.RotateVector(V(-4.18,1.63,-4.95)):Root+Hold.Left;
            WeaponWeight=(Blade||Side?1.:Hold.Arm)*(1.-Wet);
            const auto Rel=Target-ShoulderJoint;
            ShoulderJoint+=Rel.GetSafeNormal()*FMath::Clamp(Rel.Size()-57.,0.,8.)*WeaponWeight;
            Wrist=FMath::Lerp(Wrist,Target,WeaponWeight);
            Bend=Blade?V(-.44,.91*Sign,-.48):V(-.21,.62*Sign,-1.);
        }
        if(GripPose>.01f){
            V Lift=GetActorTransform().InverseTransformPosition(Anchor)-ShoulderJoint;
            Lift=Lift.GetSafeNormal()*54.;
            Wrist=FMath::Lerp(Wrist,ShoulderJoint+(Side?V(-21.,36.,-21.):Lift),double(GripPose));
        }
        const double A=Stroke+Side*PI;
        const V Crawl=ShoulderJoint+V(51.*FMath::Cos(A),Sign*(11.+14.*FMath::Square(FMath::Sin(A))),-41.*FMath::Sin(A)-4.);
        const V Tread=ShoulderJoint+V(22.+14.*FMath::Cos(A),Sign*(29.+10.*FMath::Cos(A)),8.*FMath::Sin(A)-18.);
        Wrist=FMath::Lerp(Wrist,FMath::Lerp(Tread,Crawl,Fast),Wet);
        Wrist=FMath::Lerp(Wrist,ShoulderJoint+Tilt.RotateVector({4.,Sign*23.,-45.}),double(Fall));
        Bend=FMath::Lerp(Bend,V(-.52,Sign*.93,-FMath::Sin(A)),Wet);
        if(SeatBlend>.001f){
            const V Wheel=V(39.,0.,-Half+91.)+FQuat(V::ForwardVector,SteeringTurn*1.47).RotateVector(V(0.,Sign*17.,5.));
            Wrist=FMath::Lerp(Wrist,DrivingSeat?Wheel:V(30.,Sign*11.,-Half+58.),double(SeatBlend));
            Bend=V(-.65,.57*Sign,-1.);
        }
        V PalmAim=V::ForwardVector;
        const bool Holding=ContactWeight>.001f&&Side==ContactSide;
        if(Holding){
            // Let the elbow lead the pull and rotate the wrist around the grip.
            PalmAim=((Handle-ShoulderJoint).GetSafeNormal()-Normal*.35+V(0.,0.,.12)).GetSafeNormal();
            const V Target=Handle-PalmAim*9.2+Normal*1.1;
            Wrist=FMath::Lerp(Wrist,ShoulderJoint+(Target-ShoulderJoint).GetClampedToMaxSize(61.),double(ContactWeight));
            Bend=FMath::Lerp(Bend,V(-.62,Sign*.87,-.91),double(ContactWeight));
        }
        const auto& Track=CabinHand[Side];
        const double ReachCab=DrivingSeat?Track.Weight:0.;
        if(ReachCab>.001){
            V Point=GetActorTransform().InverseTransformPosition(Track.Point);
            Point.Z=(Point.Z+Half)/H-Half;Point.Y/=W;
            PalmAim=GetActorQuat().UnrotateVector(Track.Dir).GetSafeNormal();
            const V AimWrist=Point-PalmAim*(Track.Curl<.3?15.2:8.2);
            const V Delta=AimWrist-ShoulderJoint;
            ShoulderJoint+=Delta.GetSafeNormal()*FMath::Clamp(Delta.Size()-56.,0.,8.)*ReachCab;
            Wrist=FMath::Lerp(Wrist,ShoulderJoint+(AimWrist-ShoulderJoint).GetClampedToMaxSize(59.),ReachCab);
            Bend=FMath::Lerp(Bend,V(-.46,Sign*.75,-1.),ReachCab);
        }
        const V Elbow=Solve(ShoulderJoint,Wrist,Bend,29.04);
        B.Bone(J+3,ShoulderJoint,Elbow,Chest.GetForwardVector(),30);B.Bone(J+4,Elbow,Wrist,Chest.GetForwardVector(),27);
        PalmDir=FMath::Lerp((Wrist-Elbow).GetSafeNormal(),PalmDir,WeaponWeight).GetSafeNormal();
        if(Holding)PalmDir=FMath::Lerp(PalmDir,PalmAim,double(ContactWeight)).GetSafeNormal();
        if(ReachCab>.001)PalmDir=FMath::Lerp(PalmDir,PalmAim,ReachCab).GetSafeNormal();
        const V Facing=ReachCab>.001?FMath::Lerp(Chest.GetForwardVector(),V(.4,-Sign*.35,-1.),ReachCab):Holding?FMath::Lerp(Chest.GetForwardVector(),V(0,0,-1),double(ContactWeight)):Chest.GetForwardVector();
        B.Put(J+5,Wrist,FRotationMatrix::MakeFromZX(PalmDir,Facing).ToQuat());
    }
    // Size changes keep the soles planted and scale both rendered and hit poses.
    
    for(int32 J=0;J<R::Count;J++){
        auto& Frame=B.Pose[J];auto P=Frame.GetLocation();
        if(Eyes&&!Blade&&J==R::Receiver)continue;
        P.Z=(P.Z+Half)*H-Half;P.Y*=W;Frame.SetLocation(P);
        if(J!=R::Receiver){
            FVector Scale=Frame.GetScale3D();
            if(J==R::Hips||J==R::Spine)Scale*=FVector(W,W,H);
            else if(J!=R::Skull)Scale*=FVector(1.,1.,H);
            Frame.SetScale3D(Scale);
        }
    }
    if(Weapon>=0){
        HeldObject->SetRelativeTransform(B.Pose[R::Receiver]);
        const double Retract=Gun==NRAction::Baton?FMath::SmoothStep(0.,1.,Drawing):0.;
        SlidePart->SetRelativeTransform(Retract>0.?FTransform(FQuat::Identity,V(11.*Retract,0.,0.),V(1.-.96*Retract,1.,1.)):Hold.Slide);
        MagazinePart->SetRelativeTransform(Hold.Feed);
        const double Phase=LoadProgress()*60.;
        const bool FeedVisible=Show&&(Gun!=NRAction::Shotgun?(Phase<22.||Phase>27.):(Phase>6.&&Phase<48.));
        if(FeedVisible!=MagazinePart->IsVisible())MagazinePart->SetVisibility(FeedVisible);
    }
    FNRBodySettings Style;Style.Face=FaceShape;Style.Player=!bNPCPreview;Style.Near=Detail;
    Style.First=Eyes;Style.Skin=CharSkinPreset;Style.Hair=CharHairPreset;Style.Fabric=CharClothPreset;
    Style.Outfit=OutfitIndex;Style.Uniform=bCounterStaff;Style.Apron=Apron;Style.Wet=WetCloth;
    const double Clock=GetWorld()->GetTimeSeconds();
    const double Lid=FMath::Fmod(Clock+.153*PersonSeed,3.18+.13*(PersonSeed%9));
    float* E=Style.Emotion;
    const bool Distressed=Fear>0.f||Hurt>0.f||Inventory.health<32.;
    const bool Speaking=Conversation>0.f||ReceiptTime>.45f;
    E[0]=Distressed||Stance>.15?0.f:Delighted>0.f?.86f:bCounterStaff?.32f:Speaking?.19f:.038f;
    E[1]=Inventory.health<=0.?.7f:Distressed?.78f:0.f;
    E[2]=Fear>0.f?.79f:GripPose>.5f?.38f:0.f;
    E[3]=float(FMath::Clamp(Stance*.85+Stagger*.65+Run*.18,0.,1.));
    E[4]=Hurt>0.f?.74f:AlertTime>0.f?.52f:0.f;
    E[5]=FMath::Clamp(float(Run*.42+Fast*.4+(100.f-Stamina)*.0045+FMath::Max(0.,Breath)*.13),0.f,1.f);
    if(Speaking){
        const double Phase=Clock*17.+PersonSeed;
        E[6]=float(.73*FMath::Max(0.,FMath::Sin(Phase)));
        E[7]=float(.58*FMath::Max(0.,FMath::Sin(Phase*1.57+.6)));
        E[8]=float(.6*FMath::Max(0.,-FMath::Sin(Phase)));
    }
    E[9]=Inventory.health<=0.?1.f:float(1.-FMath::SmoothStep(.016,.11,FMath::Abs(Lid-.115)));
    Style.Height=H;Style.Width=W;Style.FloorOffset=Half;
    if(Weapon>=0){Style.Curl[1]=Blade?.96f:.83f;Style.Curl[0]=float(Blade?.22+.7*Swing.Join:Hold.Curl*Hold.Arm);}
    if(HandlingDoor())Style.Curl[ContactSide]=FingerGrip;
    if(DrivingSeat)for(int32 Side=0;Side<2;++Side)if(!HandlingDoor()||ContactSide!=Side)Style.Curl[Side]=SeatBlend*.72f;
    if(DrivingSeat)for(int32 Side=0;Side<2;++Side){
        const auto& Hand=CabinHand[Side];
        if(Hand.Weight>0.)Style.Curl[Side]=float(FMath::Lerp(double(Style.Curl[Side]),Hand.Curl,Hand.Weight));
    }
    Style.StandingPose=!HandlingDoor()&&!bTransitManaged&&Style.Player&&!Eyes&&Weapon<0&&Stance<.05&&Wet<.02&&Fall<.05&&GetVelocity().Size()<7.;
    Body.Update(Figure,B.Pose,Style,float(Elapsed));
}
