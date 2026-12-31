// Only the occupied consist crosses a streaming boundary. Carriage-space
// poses and doors stay attached. GTFS samples are already geographic.
private:
FVector2D Travel=FVector2D::ZeroVector;
void SampleTravel(const FVector& From,double Dt){
    const auto* A=RideActor();
    FVector2D Speed=FVector2D::ZeroVector;
    if(A&&!Crossing.Active&&Dt>.0001){
        Speed=FVector2D(A->GetActorLocation()-From)/Dt;
        if(Speed.SizeSquared()>18000.*18000.)Speed=FVector2D::ZeroVector;
    }
    Travel=FMath::Lerp(Travel,Speed,FMath::Min(1.,Dt*5.5));
    if(!A||Travel.SizeSquared()<1.)Travel=FVector2D::ZeroVector;
}
public:
bool InDoorway()const{return Crossing.Active&&IsRiding();}
FVector2D Motion()const{return IsRiding()?Travel:FVector2D::ZeroVector;}
void HoldForRebase(){
    ReleasePassenger();Plan=FTransfer();
    for(auto It=Visuals.CreateIterator();It;++It)if(It.Key()!=Riding){
        if(auto* A=It.Value().Actor.Get())A->Destroy();
        if(auto* B=It.Value().TailActor.Get())B->Destroy();
        It.RemoveCurrent();
    }
    for(auto It=Runs.CreateIterator();It;++It)if(It.Key()!=Riding)It.RemoveCurrent();
    for(auto It=LocalLinks.CreateIterator();It;++It)if(It.Key()!=Riding)It.RemoveCurrent();
    const auto* Active=LocalLinks.Find(Riding);
    for(auto It=Landings.CreateIterator();It;++It)if(It.Key()!=Riding&&(!Active||It.Key()!=Active->End))It.RemoveCurrent();
    TrackMap=nullptr;TrackSerial=MAX_uint64;LinkPriority.Reset();RankAfter=-1.;
}
void Rebase(FVector Before,FVector After,double Ratio){
    auto* V=Visuals.Find(Riding);const auto* Body=Crossing.Coach.Get();
    if(!V||!Body||!V->Actor.IsValid()){Detach(true);return;}
    auto Map=[&](FVector P){
        const auto D=P-Before;
        return After+FVector(D.X*Ratio,D.Y*Ratio,D.Z);
    };
    LastBoard=Map(LastBoard);
    // Shift actor roots by the same amount. Scaling a vehicle, or reassigning
    // the attached character's absolute transform, would change its seat.
    for(auto* Car:{V->Actor.Get(),V->TailActor.Get()})if(Car)
        Car->AddActorWorldOffset(After-Before,false,nullptr,ETeleportType::TeleportPhysics);
    for(auto& Pair:Landings)Pair.Value=Map(Pair.Value);
    if(auto* Link=LocalLinks.Find(Riding);Link&&Link->Profile){
        auto Copy=MakeShared<NRTransportRail::FRoute>(*Link->Profile);
        Copy->BeginDoor=Map(Copy->BeginDoor);Copy->EndDoor=Map(Copy->EndDoor);
        for(auto& Point:Copy->Points)Point=Map(Point);
        for(auto& Stop:Copy->Stops)Stop.Platform=Map(Stop.Platform);
        Link->Profile=MoveTemp(Copy);
    }
    V->Sustained=0.;
}
