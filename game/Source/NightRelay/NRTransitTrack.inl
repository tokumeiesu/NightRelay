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
static FVector DirectionOn(const NRTransportRail::FRoute& Route,double At){
    return (Route.At(At+5.8)-Route.At(At-5.8)).GetSafeNormal();
}
bool RailPosition(const FVector& Pos,const FVector& Tangent,double Z,bool IsTram,int32 IsMetro,FVector& Point,FVector* Direction=nullptr)const{
    if(!TrackMap)return false;
    NRTransportRail::FPin Hit;
    if(!TrackMap->Nearest(FVector2D(Pos),IsTram?595.:960.,Hit,FVector2D(Tangent),IsTram?1:0,IsMetro,Z))return false;
    if((IsMetro==1&&!Hit.Metro&&!Hit.Tunnel)||(Z!=DBL_MAX&&FMath::Abs(Hit.P.Z-Z)>260.))return false;
    Point=Hit.P+FVector(0,0,1.2);
    if(Direction)*Direction=Hit.Heading;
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
        const auto Track=H.Underground?Row.Center-Row.Out*(H.Width*.5+178.)-FVector::UpVector*H.StepHeight:H.Track;
        const auto Delta=P-Track;
        if(FMath::Abs(Delta.Z)>154.||FMath::Abs(Delta|H.Facing)>(H.Underground?185.:H.Half)||FMath::Abs(Delta|Row.Out)>171.)continue;
        const double Score=FMath::Abs(Delta|Row.Out)+.012*FMath::Abs(Delta|H.Facing);
        if(Score>=Best)continue;
        Best=Score;V.Hand=(Row.Out|Car->GetActorRightVector())>0.?1.:-1.;
    }
}
