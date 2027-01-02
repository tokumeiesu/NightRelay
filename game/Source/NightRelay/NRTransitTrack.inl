// The active graph lives in GameMode for the duration of a tick. A local
// service keeps only its polyline across a corridor swap, never a raw span.
const NRTransportRail::FNetwork* TrackMap=nullptr;
uint64 TrackSerial=MAX_uint64;
TArray<FString> LinkPriority;
double RankAfter=-1.;
void AdoptTracks(const NRTransportRail::FNetwork& Map,uint64 Serial){
    TrackMap=&Map;
    if(Serial==TrackSerial)return;
    TrackSerial=Serial;RankAfter=-1.;
    TSet<FString> Active;
    for(const auto& R:Map.Services){
        if(!R||R->Points.Num()<2||R->Length.Num()!=R->Points.Num())continue;
        Active.Add(R->Id);
        auto& Link=LocalLinks.FindOrAdd(R->Id);
        const bool Keep=Link.Profile&&Link.End==R->End;
        if(Riding==R->Id&&Link.Profile){
            if(!Keep)continue;
            if(const auto* Trip=Runs.Find(R->Id)){
                const auto Delta=R->At(Trip->Position)-Link.Profile->At(Trip->Position);
                if(Delta.Size2D()>18.||FMath::Abs(Delta.Z)>14.)continue;
            }
        }
        if(auto* Run=Runs.Find(R->Id)){
            if(!Keep)Runs.Remove(R->Id);
            else Run->Position=FMath::Clamp(Run->Position,0.,R->Length.Last());
        }
        Link.Profile=R;Link.Id=R->Id;Link.End=R->End;Link.Origin=R->Origin;Link.Destination=R->Destination;
        Link.Mode=R->Tram?TEXT("tram"):TEXT("rail");Link.ReturnTrip=Link.Linked=true;
        Landings.Add(Link.Id,R->BeginDoor);Landings.Add(Link.End,R->EndDoor);
    }
    for(auto It=LocalLinks.CreateIterator();It;++It)if(It.Value().Profile&&!Active.Contains(It.Key())&&It.Key()!=Riding){
        Runs.Remove(It.Key());Landings.Remove(It.Key());Landings.Remove(It.Value().End);It.RemoveCurrent();
    }
}
// A rigid coach bears on two bogies. Preserve the centre of the door at
// stops, use the actual rail samples for pitch and avoid snapping to a
// crossing line when the timetable sample is several metres off its track.
static FVector DirectionOn(const NRTransportRail::FRoute& Route,double At){
    const double Axle=Route.Tram?348.:614.;
    return (Route.At(At+Axle)-Route.At(At-Axle)).GetSafeNormal();
}
static void LocalCoachPose(const NRTransportRail::FRoute& R,double At,FVector& Pos,FVector& Dir){
    Pos=R.At(At);Dir=DirectionOn(R,At);
    const double Axle=R.Tram?348.:614.;
    if(At>Axle&&At+Axle<R.Length.Last()){
        const auto Mid=(R.At(At+Axle)+R.At(At-Axle))*.5;
        double Blend=1.;
        for(const auto& Stop:R.Stops)if(FMath::Abs(At-Stop.At)<1400.)
            Blend=FMath::Min(Blend,FMath::SmoothStep(320.,1400.,FMath::Abs(At-Stop.At)));
        const auto Correction=(Mid-Pos).GetClampedToMaxSize(28.);
        Pos+=FVector(Correction.X,Correction.Y,FMath::Clamp(Correction.Z,-12.,12.))*Blend;
    }
    Pos.Z+=1.2;
}
bool RailPosition(const FVector& Pos,const FVector& Tangent,double Z,bool IsTram,int32 IsMetro,FVector& Point,FVector* Direction=nullptr)const{
    if(!TrackMap)return false;
    NRTransportRail::FPin Hit;
    const double Radius=IsTram?595.:960.;
    if(!TrackMap->Nearest(FVector2D(Pos),Radius,Hit,FVector2D(Tangent),IsTram?1:0,IsMetro,Z,-100,-1,false,260.))return false;
    Point=Hit.P+FVector(0,0,1.2);
    if(!Direction)return true;
    *Direction=Hit.Heading;
    const int32 Layer=TrackMap->Spans[Hit.Index].Grade;
    const double Axle=IsTram?348.:614.;
    FVector P[2];
    for(int32 K=0;K<2;++K){
        const double Sign=K?1.:-1.;
        const auto Want=Hit.P+Hit.Heading*Sign*Axle;
        NRTransportRail::FPin End;
        if(!TrackMap->Nearest(FVector2D(Want),156.,End,FVector2D(Hit.Heading),IsTram?1:0,IsMetro,
                             Want.Z,Layer,Hit.Tunnel?1:0,true,49.)||
            (End.Heading|Hit.Heading)<.87||((End.P-Hit.P)|Hit.Heading)*Sign<Axle*.83)return true;
        P[K]=End.P;
    }
    const auto Axis=(P[1]-P[0]).GetSafeNormal();
    if((Axis|Hit.Heading)>.92&&FMath::Abs(Axis.Z)<.14)*Direction=Axis;
    return true;
}
// A turnback changes the cab in use. The body and the passenger remain in
// the same orientation at the terminal, including when a controller takes over.
void PlatformSide(FVisual& V,const FVector& P,const AActor* Car){
    if(!TrackMap||!Car||V.Mode==TEXT("bus")||V.Hand!=0.)return;
    double Best=DBL_MAX;
    for(const auto& H:TrackMap->Platforms){
        if(H.Tram!=(V.Mode==TEXT("tram")))continue;
        const auto Row=H.Section(H.Along(P));
        const auto Track=H.Underground?H.RailAt(H.Along(P)):H.Track;
        const auto Delta=P-Track;
        if(FMath::Abs(Delta.Z)>154.||FMath::Abs(Delta|H.Facing)>(H.Underground?185.:H.Half)||FMath::Abs(Delta|Row.Out)>171.)continue;
        const double Score=FMath::Abs(Delta|Row.Out)+.012*FMath::Abs(Delta|H.Facing);
        if(Score>=Best)continue;
        Best=Score;V.Hand=(Row.Out|Car->GetActorRightVector())>0.?1.:-1.;
    }
}
