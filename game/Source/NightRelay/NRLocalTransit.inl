// One bounded run per directed stop link. Advance a distance along the
// polyline, never a chord between stations. A stalled ground lookup pauses
// the run rather than moving an attached rider through unloaded terrain.
bool Manual=false,Emergency=false,NeedNeutral=false;
float Throttle=0;
double CabLimit=0,CabRemaining=0;
struct FRun {
    double Position=0.,Speed=0.,Wait=11.,Cooldown=0.;
    bool Reverse=false,Terminal=false;
};
TMap<FString,FNRStopLink> LocalLinks;
TMap<FString,FRun> Runs;
TMap<FString,FVector> Landings;
#include "NRTransitTrack.inl"
static void LineBus(AActor* Owner,double Length,double Width,double Height);
static USceneComponent* DoorPanel(AActor* Owner,double Side,double Leaf,bool Bus);
static bool BuildCoach(AActor* Owner,const FString& Mode);
void TickLinks(UWorld* W,APawn* Player,double Span,int32 X,int32 Y,double RegionHalf,TSet<FString>& Keep,TFunctionRef<bool(const FVector&,const FVector&,int32,FVector&)> BusLane){
    const double Dt=FMath::Clamp(double(W->GetDeltaSeconds()),0.,.20);
    const auto Here=Player->GetActorLocation();
    auto& Ids=LinkPriority;
    if(W->GetTimeSeconds()>=RankAfter||(!Riding.IsEmpty()&&LocalLinks.Contains(Riding)&&(!Ids.Num()||Ids[0]!=Riding))){
    RankAfter=W->GetTimeSeconds()+.41;Ids.Reset();
    for(const auto& Pair:LocalLinks){
        if(!Pair.Value.Profile&&Pair.Value.Path.Num()<2)continue;
        const auto* Other=LocalLinks.Find(Pair.Value.End);
        if(Other&&Pair.Value.ReturnTrip&&Other->ReturnTrip&&Other->End==Pair.Key&&Pair.Key!=Riding){
            if(Other->Id==Riding||Visuals.Contains(Other->Id)||
               (!Visuals.Contains(Pair.Key)&&Other->Id<Pair.Key))continue;
        }
        Ids.Add(Pair.Key);
    }
    Ids.Sort([&](const FString& A,const FString& B){
        auto Score=[&](const FString& K){
            if(K==Riding)return -2.;
            if(Visuals.Contains(K))return -1.;
            const auto& R=LocalLinks.FindChecked(K);
            if(R.Profile){
                double Best=DBL_MAX;
                for(const auto& Station:R.Profile->Stops)Best=FMath::Min(Best,FVector::DistSquared2D(Here,Station.Platform));
                return Best;
            }
            return FVector::DistSquared2D(Here,Local(R.Center,Span,X,Y));
        };
        const double L=Score(A),R=Score(B);return L==R?A<B:L<R;
    });
    }
    int32 Count=0;
    for(const FString& Id:Ids){
        if(Count>=9&&Id!=Riding)break;
        const auto& Link=LocalLinks.FindChecked(Id);
        const auto& Path=Link.Path;const auto& Curve=Link.Profile?Link.Profile->Length:Link.Distance;
        const bool Bus=Link.Mode==TEXT("bus"),Tram=Link.Mode==TEXT("tram");
        const double Total=Curve.Last();
        auto At=[&](double D){
            if(Link.Profile)return Link.Profile->At(D);
            D=FMath::Clamp(D,0.,Total);
            int32 L=0,H=Path.Num()-1;
            while(H-L>1){const int32 J=(L+H)/2;if(Curve[J]<D)L=J;else H=J;}
            const double T=FMath::Clamp((D-Curve[L])/FMath::Max(.001,Curve[H]-Curve[L]),0.,1.);
            return Local(FMath::Lerp(Path[L],Path[H],T),Span,X,Y);
        };
        if(!Runs.Contains(Id)){
            const double A=FVector::Dist2D(At(0.),Here),B=FVector::Dist2D(At(Total),Here);
            double Best=Link.ReturnTrip?FMath::Min(A,B):A;
            double Where=Link.ReturnTrip&&B<A?Total:0.;
            if(Link.Profile)for(const auto& Station:Link.Profile->Stops){
                const auto Dist=FVector::Dist2D(Station.Platform,Here);
                if(Dist<Best){Best=Dist;Where=Station.At;}
            }
            if(Best>39000.)continue;
            auto& New=Runs.Add(Id);New.Reverse=Link.ReturnTrip&&Where>Total*.5;New.Position=Where;
        }
        auto& Run=Runs.FindChecked(Id);
        if(Run.Cooldown>0.){Run.Cooldown-=Dt;continue;}
        const bool Aboard=Id==Riding;
        if(!Aboard&&FVector::Dist2D(At(Run.Position),Here)>64000.){
            Runs.Remove(Id);continue;
        }
        auto* Old=Visuals.Find(Id);auto* Actor=Old?Old->Actor.Get():nullptr;
        if(Actor&&(IsHeld(*Old)||Old->Extension>.01||HoldForExit(*Old,Dt))){Run.Speed=0.;Run.Wait=FMath::Max(1.55,Run.Wait);Keep.Add(Id);continue;}
        if(Actor&&Run.Wait<=0.&&(Old->Aperture[0]>.01||Old->Aperture[1]>.01)){Old->Closing=true;Keep.Add(Id);continue;}
        // Published nearby trips take precedence over a new simulation.
        if(!Aboard&&!Actor){
            bool Occupied=false;
            const auto Start=At(Run.Position);
            for(const auto& Existing:Keep)if(const auto* Entry=Visuals.Find(Existing)){
                if(const auto* Other=Entry->Actor.Get())if((Entry->Mode==TEXT("bus"))==Bus&&
                    FVector::Dist2D(Start,Other->GetActorLocation())<(Entry->Local?1700.:24000.)){Occupied=true;break;}
            }
            if(Occupied)continue;
        }
        FRun Next=Run;
        const bool InCab=Manual&&Aboard;
        const int32 NextIndex=Link.Profile?Link.Profile->NextStop(Run.Position,Run.Reverse):INDEX_NONE;
        const double Goal=NextIndex>=0?Link.Profile->Stops[NextIndex].At:(Run.Reverse?0.:Total);
        const double ToStop=FMath::Abs(Goal-Run.Position);
        if(InCab&&Next.Wait>0.){
            CabRemaining=Next.Terminal?0.:ToStop;
            CabLimit=0.;
            // Doors must close before traction. The return path is enabled
            // only for explicitly reversible track links.
            const bool Power=Throttle>.12f&&!NeedNeutral&&!Emergency;
            if(!Power)Next.Wait=FMath::Max(1.1,Next.Wait-Dt);
            else if(Next.Terminal&&Link.ReturnTrip){
                Next.Reverse=!Next.Reverse;Next.Terminal=false;Next.Wait=1.12;
            }else if(!Next.Terminal)Next.Wait=FMath::Max(0.,FMath::Min(1.1,Next.Wait)-Dt);
        }else if(Next.Wait>0.){
            Next.Wait=FMath::Max(0.,Next.Wait-Dt);
            if(Next.Wait==0.&&Next.Terminal){
                if(Link.ReturnTrip){Next.Reverse=!Next.Reverse;Next.Terminal=false;Next.Wait=8.;}
                else if(Aboard){Next.Wait=1.;}
                else {Run=FRun();Run.Cooldown=24.;continue;}
            }
        }else{
            const double Remaining=ToStop;
            const double Accel=Bus?1.65:Tram?1.25:1.05;
            const double Direction=Next.Reverse?-1.:1.;
            const FVector Mid=At(Next.Position),Ahead=At(Next.Position+Direction*10.),Far=At(Next.Position+Direction*20.);
            const double Bend=FVector::DotProduct((Ahead-Mid).GetSafeNormal2D(),(Far-Ahead).GetSafeNormal2D());
            const double Limit=Bend<.79?4.2:Bend<.94?7.:Bus?11.5:Tram?12.:19.;
            const double Target=FMath::Min(Limit,FMath::Sqrt(2.*Accel*FMath::Max(0.,Remaining)));
            if(InCab){
                CabRemaining=Remaining;CabLimit=Limit;
                const auto Force=Emergency?-4.35:Throttle<-.06f?Throttle*2.45:
                    Throttle>.06f?Throttle*Accel:-(.045+.00093*Next.Speed*Next.Speed);
                const double Desired=FMath::Clamp(Next.Speed+Force*Dt,0.,Target);
                Next.Speed=FMath::Max(0.,FMath::Max(Next.Speed-(Emergency?4.35:2.8)*Dt,Desired));
                if(Remaining<.85&&Next.Speed<.45)Next.Speed=.44;
            }else Next.Speed=FMath::Clamp(Target,Next.Speed-Accel*Dt*1.35,Next.Speed+Accel*Dt);
            const double Step=FMath::Min(Remaining,Next.Speed*Dt);
            const FVector ProbeAt=At(Next.Position);
            const FVector ProbeDir=(At(Next.Position+Direction*3.)-ProbeAt).GetSafeNormal2D();
            if(Actor&&!ProbeDir.IsNearlyZero()&&BlockedAhead(W,Actor,Actor->GetActorLocation(),ProbeDir,Link.Mode,FMath::Clamp(260.+Next.Speed*120.,260.,700.),Rider.Get(),Passenger.Get())){
                // Smoothly brake/yield behind vehicles, pedestrians, or other transit actors.
                Next=Run;
                Next.Speed=FMath::Max(0.,Run.Speed-4.5*Dt);
            }else{
                Next.Position+=Direction*Step;
                if(Remaining-Step<.035){
                    Next.Terminal=Next.Reverse?Goal<=.01:Goal>=Total-.01;Next.Position=Goal;
                    Next.Speed=0.;Next.Wait=Next.Terminal?(Bus?12.:16.):(Tram?8.:11.);if(InCab)NeedNeutral=true;
                }
            }
        }
        FVector Center=At(Next.Position);
        FVector Tangent=(At(Next.Position+3.)-At(Next.Position-3.)).GetSafeNormal2D();
        if(Tangent.IsNearlyZero())continue;
        if(Next.Reverse)Tangent=-Tangent;
        const FVector Right=FVector::CrossProduct(FVector::UpVector,Tangent);
        if(Bus){
            FVector Lane;
            if(!BusLane(Center,Tangent,Link.Left?-1:1,Lane)){if(Actor&&!Aboard)Keep.Add(Id);continue;}
            Center=Lane;
        }
        if(FMath::Max(FMath::Abs(Center.X),FMath::Abs(Center.Y))>RegionHalf)continue;
        FVector Hit;
        const double Ref=Actor?Actor->GetActorLocation().Z:Here.Z;
        if(Bus){FVector LeftEdge,RightEdge;
            if(!Ground(W,Center-Right*123.,Ref,Actor,LeftEdge,true)||!Ground(W,Center+Right*123.,Ref,Actor,RightEdge,true)||FMath::Abs(LeftEdge.Z-RightEdge.Z)>32.){if(Actor&&!Aboard)Keep.Add(Id);continue;}
        }
        FVector TrackDir;
        bool Bound=false;
        if(Link.Profile){
            Hit=Center+FVector(0,0,1.2);TrackDir=DirectionOn(*Link.Profile,Next.Position);
            Bound=true;
        }else if(!Bus)Bound=RailPosition(Center,Tangent,Actor?Ref:DBL_MAX,Tram,-1,Hit,&TrackDir);
        if(!Bound){
            if(!Bus&&TrackMap&&!TrackMap->Spans.IsEmpty()){if(Actor&&!Aboard)Keep.Add(Id);continue;}
            if(!Ground(W,Center,Ref,Actor,Hit,Bus)){if(Actor&&!Aboard)Keep.Add(Id);continue;}
            Hit.Z+=Bus?6.:Tram?10.:20.;
        }
        if(Actor&&FMath::Abs(Hit.Z-Ref)>45.)continue;
        // Keep the car facing the same way when reversing. Nearest spans may be
        // digitised backwards or switch direction at the next OSM way.
        if(Bound&&!Link.Profile&&(TrackDir|(Next.Reverse?-Tangent:Tangent))<0.)TrackDir=-TrackDir;
        FRotator Rot=(Bound?TrackDir:(Next.Reverse?-Tangent:Tangent)).Rotation();
        FVector Front,Rear;
        if(!Bound&&Ground(W,Hit+Tangent*327.,Hit.Z,Actor,Front)&&Ground(W,Hit-Tangent*327.,Hit.Z,Actor,Rear))
            Rot.Pitch=FMath::Clamp((Front-Rear).Rotation().Pitch,-8.,8.);
        if(!Actor){Actor=Spawn(W,Link.Mode,Hit,Rot);if(!Actor)continue;}
        else Actor->SetActorLocationAndRotation(Hit,Rot,false,nullptr,ETeleportType::None);
        Run=Next;++Count;
        auto& V=Visuals.FindOrAdd(Id);V.Actor=Actor;V.Mode=Link.Mode;V.Local=true;
        V.Sustained=0.;V.Closing=Run.Wait>0.&&Run.Wait<.81&&(!Run.Terminal||!Aboard||Link.ReturnTrip);
        V.Stopped=Run.Wait>(InCab?1.:0.);V.Pickup=V.Stopped&&!Run.Terminal;V.Dropoff=V.Stopped;V.Interrupted=false;
        const bool AtLast=Run.Position>Total*.5;
        V.Stop=V.Stopped?(AtLast?Link.End:Link.Id):FString();
        V.Name=Run.Reverse?Link.Origin:Link.Destination;
        V.Wait=Run.Wait;
        V.Hand=Bus?(Link.Left?-1.:1.):0.;
        if(Link.Profile&&V.Stopped){
            const int32 Index=Link.Profile->StationAt(Run.Position);
            if(Index>=0){
                const auto& Stop=Link.Profile->Stops[Index];
                V.Stop=Stop.Key;
                const auto Gap=Stop.Platform-Hit;
                if(Gap.Size2D()<1350.)V.Hand=(Gap|Actor->GetActorRightVector())>=0.?1.:-1.;
            }
        }
        if(const auto* Landing=Landings.Find(V.Stop)){
            const FVector Gap=*Landing-Hit;
            if(Gap.Size2D()<1300.)V.Hand=FVector::DotProduct(Gap,Actor->GetActorRightVector())>0.?1.:-1.;
        }
        PlatformSide(V,Hit,Actor);
        Keep.Add(Id);
    }
}
public:
void RefreshLinks(TMap<FString,FNRStopLink>&& New){
    RankAfter=-1.;
    if(!Riding.IsEmpty())if(const auto* Live=LocalLinks.Find(Riding))New.Add(Riding,*Live);
    TSet<FString> Endpoints;
    for(const auto& Pair:LocalLinks)if(Pair.Value.Profile){
        New.Add(Pair.Key,Pair.Value);Endpoints.Add(Pair.Value.End);
    }
    // The opposite end of a long line may page out while the train
    // is still approaching the player. Retain that specific active link.
    for(const auto& Pair:LocalLinks)if(!New.Contains(Pair.Key)&&New.Contains(Pair.Value.End)&&Visuals.Contains(Pair.Key))
        New.Add(Pair.Key,Pair.Value);
    for(auto It=Runs.CreateIterator();It;++It)if(!New.Contains(It.Key()))It.RemoveCurrent();
    for(auto It=Landings.CreateIterator();It;++It)if(!New.Contains(It.Key())&&It.Key()!=Riding&&!Endpoints.Contains(It.Key()))It.RemoveCurrent();
    LocalLinks=MoveTemp(New);
}
void SetLanding(const FString& Id,const FVector& At){Landings.Add(Id,At);}
FString Prompt(const FVector& At)const{
    if(IsRiding()){
        const auto* V=Visuals.Find(Riding);if(!V)return FString();
        if(Crossing.Active)return Crossing.Leaving?TEXT("降車中　足元にご注意ください"):TEXT("乗車中　ドアを開けています");
        if(Operating()){
            const auto* Run=Runs.Find(Riding);
            const auto* Link=LocalLinks.Find(Riding);
            if(Run&&Link&&Run->Terminal&&V->Stopped)
                return Link->ReturnTrip?TEXT("TERMINAL    W  RETURN    E  EXIT    Y  PASSENGER"):TEXT("TERMINAL    E  EXIT");
            if(V->Interrupted)return TEXT("SERVICE PAUSED   E  EXIT");
            if(V->Stopped)return TEXT("DOORS OPEN    W  DEPART    E  EXIT    Y  PASSENGER");
            return FString::Printf(TEXT("%s   %.0f / %.0f km/h   %.0f m    W / S   Y  AUTO"),
                *V->Name,CurrentSpeed()*3.6,CabLimit*3.6,CabRemaining);
        }
        if(WaitAtDoor>0.&&RequestStop)return TEXT("降車口が空くまでお待ちください　[E] 予約を取り消す");
        if(V->Interrupted)return TEXT("運行一時停止　[E] 足場を確認して降りる");
        FString Action=V->Dropoff&&!V->Closing?TEXT("[E] 降りる"):
            RequestStop?TEXT("次で降車　[E] 予約を取り消す"):TEXT("[E] 次で降りる");
        Action+=TEXT("　　 [X] 視点切替");
        if(V->Local)Action+=TEXT("　　 [Y] 運転席");
        return Action;
    }
    double Best=485.;const FVisual* Pick=nullptr;
    for(const auto& Pair:Visuals)if(!IsHeld(Pair.Value))for(auto* A:{Pair.Value.Actor.Get(),Pair.Value.TailActor.Get()}){
        double S=0.,D=0.;if(IsAtSide(Pair.Value,A,At,S,D)&&D<Best){Pick=&Pair.Value;Best=D;}
    }
    if(!Pick){
        double Nearest=1920.;const FVisual* Near=nullptr;
        for(const auto& Pair:Visuals){
            const auto& V=Pair.Value;
            if(V.Interrupted||V.Closing||!V.Pickup||!V.Stopped)continue;
            for(auto* Actor:{V.Actor.Get(),V.TailActor.Get()})if(Actor){
                const auto LocalP=Actor->GetActorTransform().InverseTransformPosition(At);
                const auto S=V.Hand==0.?(LocalP.Y<0.?-1.:1.):V.Hand;
                if(LocalP.Y*S<DoorY(V.Mode)-25.||LocalP.Z<4.||LocalP.Z>269.)continue;
                const auto Dist=FVector::Dist2D(At,DoorAt(V,Actor,S,51.));
                if(Dist<Nearest){Nearest=Dist;Near=&V;}
            }
        }
        if(!Near)return {};
        if(IsHeld(*Near))return TEXT("乗降中です。ドアの前でお待ちください");
        return FString::Printf(TEXT("乗車口まで %.1f m　 %s"),Nearest*.01,*Near->Name);
    }
    const FString Vehicle=Pick->Mode==TEXT("bus")?TEXT("バス"):Pick->Mode==TEXT("tram")?TEXT("路面電車"):TEXT("電車");
    return FString(TEXT("[E] 乗る　"))+Vehicle+TEXT("　")+Pick->Name+
        (Pick->Local?FString::Printf(TEXT("　発車まで %d 秒"),FMath::CeilToInt(Pick->Wait)):TEXT(""));
}
private:
