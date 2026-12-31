// Inside NRVisit::FPlan. Link the station concourse to an actual access
// point on the corridor graph. Keep every coordinate in the same datum.
struct FStationLink {
    FDoor Gate;
    FVector Landing=FVector::ZeroVector;
    FString Name;
    double Clear=0.,Height=0.;
    int32 Story=INDEX_NONE;
};
FStationLink Platform;
TArray<NRTransportRail::FAccess> Mouths;
bool NearCore(const FVector& P,double Size)const{
    return Stair.Has(P,Size)||Lift.Has(P,Size)||Belt.Has(P,Size);
}
void Connect(const FHouse& H,const NRTransportRail::FNetwork& Rail,const TArray<const FHouse*,TInlineAllocator<32>>& Nearby,
             TFunctionRef<bool(const FVector&)> Traffic,TFunctionRef<bool(FVector&)> Supported){
    if(!Station||Z.IsEmpty())return;
    double Best=DBL_MAX;
    auto Try=[&](const FVector& Landing,const FString& Name,const FVector& Facing,bool Metro){
        if((FVector2D(Landing)-H.Center).Size()>H.Radius+2450.||Covers(H,FVector2D(Landing)))return;
        const auto Floor=Nearest(Landing.Z-D.Front.Z);
        const double Base=D.Front.Z+Level(Floor);
        const double Difference=Landing.Z-Base;
        if(FMath::Abs(Difference)>211.||Level(Floor+1)-Level(Floor)<210.)return;
        for(int32 I=0;I<H.Base.Num();++I){
            if(H.Plan.Shared(I))continue;
            const auto Wall=Door(H,I);
            if(Wall.Length<192.||Wall.Eaves-Base<211.)continue;
            const auto Axis=FVector::CrossProduct(FVector::UpVector,Wall.Out);
            const auto U=FMath::Clamp(Wall.Along+((Landing-Wall.Front)|Axis),90.,Wall.Length-90.);
            const double W=FMath::Min(203.,2.*FMath::Min(U,Wall.Length-U)-38.);
            if(W<105.||H.ShopSpaces.ContainsByPredicate([&](const auto& Slot){
                return Slot.Side==I&&Slot.Actor.IsValid()&&Slot.R>U-W*.5-17.&&Slot.L<U+W*.5+17.;
            }))continue;
            if(Floor==0&&I==D.Side&&FMath::Abs(U-D.Along)<.55*(W+Width)+70.)continue;
            auto Port=Door(H,I,U);Port.Front.Z=Base;
            const auto Approach=Landing-Port.Front;
            const double SpanCm=Approach.Size2D();
            if(SpanCm<114.||SpanCm>2020.||FMath::Abs(Difference)>SpanCm*.48||
               (Approach.GetSafeNormal2D()|Port.Out)<.81)continue;
            // Approach from the platform side. Never build an access deck
            // over the running rails, opposing platform, or a live road.
            if((Approach.GetSafeNormal2D()|Facing)>(Metro?.42:.21))continue;
            const bool Same=!StationName.IsEmpty()&&!Name.IsEmpty()&&
                (StationName.Contains(Name)||Name.Contains(StationName));
            const double Score=SpanCm+FMath::Abs(Difference)*1.9+(Same?0.:450.);
            if(Score>=Best)continue;
            const auto Behind=Port.Front-Port.Out*109.;
            if(!Covers(H,FVector2D(Behind))||NearCore(Local(Behind),87.))continue;
            bool Blocked=false;
            for(double J=53.;J+28.<SpanCm;J+=75.){
                const auto P=Port.Front+Approach*(J/SpanCm);
                if(Traffic(P)||Nearby.ContainsByPredicate([&](const FHouse* House){
                    return House!=&H&&Covers(*House,FVector2D(P),75.);
                })){Blocked=true;break;}
                NRTransportRail::FPin Hit;
                if(Rail.Nearest(FVector2D(P),167.,Hit,FVector2D::ZeroVector,-1,-1,P.Z)&&
                    FMath::Abs(Hit.P.Z-P.Z)<346.){Blocked=true;break;}
            }
            if(Blocked)continue;
            Best=Score;Platform.Gate=Port;Platform.Clear=W;Platform.Landing=Landing;
            Platform.Story=Floor;Platform.Name=Name;
            Platform.Height=FMath::Min(244.,FMath::Min(Port.Eaves-Base,Level(Floor+1)-Level(Floor))-13.);
        }
    };
    for(const auto& Pair:Rail.Access){
        const auto& Access=Pair.Value;
        const auto Start=Local(Access.Entrance);
        if(Covers(H,FVector2D(Access.Entrance))&&FMath::Abs(Start.Z)<85.){
            Mouths.Add(Access);
            continue;
        }
        Try(Access.Entrance+Access.Front*128.,Access.Label,Access.Front,true);
    }
    for(const auto& Stop:Rail.Platforms)if(!Stop.Underground&&!Stop.Tram&&
        (FVector2D(Stop.Center)-H.Center).Size()<H.Radius+2450.){
        FVector SurfacePoint=Stop.Center;
        if(Supported(SurfacePoint))Try(SurfacePoint,Stop.Name,Stop.Side,false);
    }
}
void OpenSubway(FProcMeshSection& SurfaceLayer)const{
    for(const auto& Access:Mouths){
        auto P=Local(Access.Entrance);P.Z=0.;
        const auto Into=D.Out.Rotation().UnrotateVector(-Access.Front).GetSafeNormal2D();
        auto Bay=NROpenings::FBay::At(P,Into,248.,24.);
        NROpenings::Carve(SurfaceLayer,FTransform::Identity,Bay,4.,FMath::Min(550.,FVector::Dist2D(Access.Entrance,Access.Foot)),25.);
    }
}
void PlatformWalk(AActor* A)const{
    const auto Space=A->GetActorTransform();
    const FVector Begin(43.,0.,2.6),End=Space.InverseTransformPosition(Platform.Landing)+FVector(0,0,1.);
    const auto Delta=End-Begin;
    const double WidthCm=FMath::Min(167.,Platform.Clear-3.);
    const auto Across=FVector::CrossProduct(FVector::UpVector,Delta.GetSafeNormal2D())*WidthCm*.5;
    const auto FinishColor=Finish::Ceramic(RGB(0x939b9c)),Lip=Finish::Metal(RGB(0x445357));
    const auto Bright=Finish::Metal(RGB(0xd29d3f));
    NRCoach::FBody B;
    const FVector Up(0,0,1.);
    Run(A,Begin,End,WidthCm);
    B.Face(Begin-Across,End-Across,End+Across,Begin+Across,FinishColor);
    B.Face(Begin+Across-Up*11.,End+Across-Up*11.,End-Across-Up*11.,Begin-Across-Up*11.,Lip);
    const auto Stripe=Across*(11./Across.Size());
    B.Face(Begin-Stripe+Up*.7,End-Stripe+Up*.7,End+Stripe+Up*.7,Begin+Stripe+Up*.7,Bright);
    const auto Rot=Delta.Rotation();
    for(double Side:{-1.,1.}){
        const auto P=Begin+Across*Side,Q=End+Across*Side;
        B.Face(P,Q,Q-Up*11.,P-Up*11.,Lip);
        if(Platform.Story==0&&FMath::Abs(Delta.Z)<48.)continue;
        const int32 Count=FMath::Max(1,FMath::CeilToInt(Delta.Size2D()/129.));
        for(int32 J=0;J<=Count;++J){
            const auto Post=FMath::Lerp(P,Q,double(J)/Count);
            Handrail(B,Post,Post+Up*103.,Lip,2.6);
        }
        for(double High:{40.,76.,103.})Handrail(B,P+Up*High,Q+Up*High,Lip,2.4);
        Solid(A,(P+Q)*.5+Up*53.,{Delta.Size()*.5,3.,52.},Rot.Pitch,Rot.Yaw);
    }
    Finish::Publish(B,A);
    Caption(A,{-11.,0.,Platform.Height-22.},TEXT("ホーム  /  PLATFORM"),Platform.Clear-16.,14.,RGB(0xd2f8e7),180.);
}
