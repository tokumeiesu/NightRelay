// A sash lease is local to the actual wall and storey. Its cut lives in the
// same registry as the door, so the survey mesh, close detail and collision
// cannot disagree after a tile replacement or a change of LOD.
double WindowAfter=0.;
FVector LastWindowEye=FVector(DBL_MAX,0.,0.);
void WindowsNear(ANRCharacter* C,FHouse& H,NROpenings::FRegistry& Registry,UProceduralMeshComponent* Detail,double Now){
    const auto Eye=C->GetActorLocation();
    if(Now<WindowAfter)return;
    WindowAfter=Now+.27;
    if(FVector::DistSquared(LastWindowEye,Eye)<FMath::Square(32.)&&Now<AnimateAt)return;
    LastWindowEye=Eye;AnimateAt=Now+1.8;
    for(int32 J=Entrance.Windows.Num()-1;J>=0;--J){
        auto& Win=Entrance.Windows[J];auto* A=Win.Owner.Get();
        if(!Win.Streamed)continue;
        if(A&&FVector::DistSquared(Eye,A->GetActorLocation())<FMath::Square(1040.))Win.LastNear=Now;
        if(!A||(!Win.Busy&&Now-Win.LastNear>2.2)){
            if(A)A->Destroy();Entrance.Windows.RemoveAtSwap(J,1,EAllowShrinking::No);
        }
    }
    H.ShopSpaces.RemoveAll([](const auto& Slot){return !Slot.Actor.IsValid();});
    struct FChoice {
        int32 Side=0,Bay=0,Floor=0;
        double Axis=0.,Width=0.,Height=0.,Hand=0.,Dist=0.;
        FVector Base=FVector::ZeroVector,Out=FVector::ZeroVector;
    };
    TArray<FChoice,TInlineAllocator<16>> Candidates;
    const auto& Design=H.Plan;
    const int32 JFloor=Plan.Nearest(Eye.Z-Plan.D.Front.Z-C->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
    const double FloorZ=Plan.D.Front.Z+Plan.Level(JFloor);
    if(FMath::Abs(Eye.Z-FloorZ-92.)>121.)return;
    for(int32 I=0;I<H.Base.Num();I++){
        if(Design.Shared(I))continue;
        const auto Edge=Door(H,I);const double Width=Edge.Length;
        if(Width<156.||Width>16500.)continue;
        const auto Step=FVector::CrossProduct(FVector::UpVector,Edge.Out);
        const auto Start=Edge.Front-Step*Edge.Along;
        const double Focus=(Eye-Start)|Step;
        if(Focus< -603.||Focus>Width+603.||FMath::Abs((Eye-Start)|Edge.Out)>603.)continue;
        const double FinishZ=FMath::Min(Plan.D.Front.Z+Plan.Level(JFloor+1),Edge.Eaves-5.);
        const double Height=FinishZ-FloorZ;
        if(Height<186.)continue;
        const int32 Bays=H.BayCount(Width);
        const uint32 Seed=NRCityArchitecture::Mix(Design.Seed+uint32(I)*593u);
        const bool Primary=I==Design.Front,Shop=Design.Kind==3&&Primary&&!JFloor,Office=Design.Kind==4;
        const bool Gallery=Design.Kind==2&&JFloor>0&&Width>420.&&(Primary||I==H.MainEdge)&&Width/Bays>=170.;
        const double Bay=Width/Bays;
        for(int32 K=0;K<Bays;K++){
            const double Axis=Bay*(K+.5);
            if(FMath::Abs(Axis-Focus)>630.||(!JFloor&&K==H.EntranceBay(I,Bays)))continue;
            if(Entrance.Windows.ContainsByPredicate([&](const FCasement& W){return W.Streamed&&W.Side==I&&W.Bay==K&&W.Floor==JFloor;}))continue;
            const uint32 Key=NRCityArchitecture::Mix(Seed+uint32(JFloor*151+K*23));
            if((!Primary&&!Office&&Design.Kind!=5&&!JFloor&&Key%4u==0)||(Design.Kind==5&&!Primary&&K%3==2))continue;
            const bool Service=!Primary&&!Office&&!Gallery&&!Shop&&(Key%7u<2u||Design.Kind==5);
            const double Fraction=Shop?.92:Office?.85:Gallery?.8:Service?.39:Design.Accent%4==1?.72:Design.Accent%4==3?.55:.64;
            const double Span=FMath::Min3(Bay-24.,Bay*Fraction+10.,272.);
            if(Span<57.)continue;
            const double Sill=Shop?22.:Gallery?28.:Service?FMath::Min(113.,Height*.5):Office?Height*.19:FMath::Min(104.,Height*.31);
            const double Top=FMath::Min(Height-18.,Height*(Service?.79:Office?.89:.818));
            if(Top-Sill<52.||H.Reserved(I,Axis-Span*.5,Axis+Span*.5,FloorZ+Sill,FloorZ+Top,true))continue;
            FVector Base=Start+Step*Axis;Base.Z=FloorZ+Sill;
            const double Range=FVector::DistSquared2D(Eye,Base);
            if(Range>FMath::Square(590.))continue;
            Candidates.Add({I,K,JFloor,Axis,Span,Top-Sill,FMath::Clamp(115.-Sill,18.,Top-Sill-14.),Range,Base,Edge.Out});
        }
    }
    if(!Candidates.Num())return;
    Candidates.Sort([](const FChoice& A,const FChoice& B){return A.Dist<B.Dist;});
    TArray<TPair<AActor*,NROpenings::FBay>> Added;TArray<NROpenings::FBay> Cuts;
    for(const auto& Slot:Candidates){
        if(Added.Num()>=3||Entrance.Windows.Num()>=20)break;
        if(H.Reserved(Slot.Side,Slot.Axis-Slot.Width*.5,Slot.Axis+Slot.Width*.5,Slot.Base.Z,Slot.Base.Z+Slot.Height,true))continue;
        auto Cut=NROpenings::FBay::At(Slot.Base,Slot.Out,Slot.Width+4.,Slot.Height);
        Cut.Threshold=0.;Cut.Window=true;
        if(Registry.Reservations.Occupied(Cut)||
            Cuts.ContainsByPredicate([&](const auto& B){return NROpenings::FReservations::Overlap(B,Cut);}))continue;
        auto* A=Root(C->GetWorld(),Slot.Base,Slot.Out.Rotation());if(!A)continue;
        A->Tags.AddUnique(TEXT("NRThrough"));A->Tags.AddUnique(TEXT("NRWindow"));
        NRCoach::FBody Casing;
        auto& W=FitWindow(Entrance,A,Casing,{6.,0.,0.},Slot.Width,Slot.Height,Slot.Hand,Design.Accent%3==2,Slot.Width>=126.);
        W.Streamed=true;W.Side=Slot.Side;W.Bay=Slot.Bay;W.Floor=Slot.Floor;W.LastNear=Now;
        Finish::Publish(Casing,A);
        H.ShopSpaces.Add({A,Slot.Side,Slot.Axis-Slot.Width*.5,Slot.Axis+Slot.Width*.5,Cut});
        Added.Emplace(A,Cut);Cuts.Add(Cut);
    }
    Registry.AddGroup(Plan.D.Source.Get(),Added);
    if(H.ContactShell.IsValid())Registry.AddGroup(H.ContactShell.Get(),Added);
    if(Detail&&!Cuts.IsEmpty())NROpenings::CutDetail(Detail,Cuts);
    if(Added.Num()<Candidates.Num()&&Entrance.Windows.Num()<20)AnimateAt=0.;
}
