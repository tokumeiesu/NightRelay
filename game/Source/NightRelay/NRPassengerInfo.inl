struct FJourney {
    FString Vehicle,Station,After,Info;
    double Progress=-1.;
    bool Waiting=false,Leaving=false,Reserved=false;
};
bool Journey(FJourney& Info)const{
    const auto* V=Visuals.Find(Riding);
    if(!V||!IsRiding()||Operating())return false;
    Info.Waiting=V->Stopped;
    Info.Reserved=RequestStop;
    Info.Leaving=Crossing.Active&&Crossing.Leaving;
    const bool Bus=V->Mode==TEXT("bus");
    const bool Tram=V->Mode==TEXT("tram");
    bool Metro=false;
    const auto* Link=LocalLinks.Find(Riding);
    const auto* Trip=Runs.Find(Riding);
    if(V->Local&&Link&&Trip){
        Metro=Link->Profile&&Link->Profile->Metro;
        const auto& Curve=Link->Profile?Link->Profile->Length:Link->Distance;
        if(Curve.IsEmpty())return false;
        const double Total=Curve.Last();
        const auto* CurveRoute=Link->Profile.Get();
        const int32 StopIndex=CurveRoute?CurveRoute->StationAt(Trip->Position):INDEX_NONE;
        const int32 NextIndex=CurveRoute?CurveRoute->NextStop(Trip->Position,Trip->Reverse):INDEX_NONE;
        const double Left=NextIndex>=0?FMath::Abs(Trip->Position-CurveRoute->Stops[NextIndex].At):
            Trip->Reverse?Trip->Position:Total-Trip->Position;
        Info.Progress=FMath::Clamp((Trip->Reverse?Total-Trip->Position:Trip->Position)/FMath::Max(Total,.1),0.,1.);
        Info.Station=Trip->Reverse?Link->Origin:Link->Destination;
        if(Info.Waiting){
            Info.Station=Trip->Position>Total*.5?Link->Destination:Link->Origin;
            if(!Trip->Terminal||Link->ReturnTrip)Info.After=Trip->Position>Total*.5?Link->Origin:Link->Destination;
            if(!Trip->Terminal)Info.Info=FString::Printf(TEXT("発車まで %d 秒"),FMath::Max(0,FMath::CeilToInt(V->Wait)));
            else Info.Info=TEXT("終点");
        }else Info.Info=Left>=1000.?FString::Printf(TEXT("残り %.1f km"),Left*.001):FString::Printf(TEXT("残り %.0f m"),Left);
        if(CurveRoute){
            const auto& Stops=CurveRoute->Stops;
            if(Info.Waiting&&StopIndex>=0){
                Info.Station=Stops[StopIndex].Name;
                if(NextIndex>=0)Info.After=Stops[NextIndex].Name;
                else if(Stops.Num()>=2)Info.After=Stops[Trip->Reverse?1:Stops.Num()-2].Name;
            }else if(NextIndex>=0){
                Info.Station=Stops[NextIndex].Name;
                const auto Following=NextIndex+(Trip->Reverse?-1:1);
                if(Stops.IsValidIndex(Following))Info.After=Stops[Following].Name;
            }
        }
    }else if(const auto* Service=Services.FindByPredicate([&](const auto& S){return S.Id==Riding;})){
        Metro=Service->Metro;
        const FCall *Curr=nullptr,*Next=nullptr,*After=nullptr;
        for(const auto& Stop:Service->Calls){
            if(V->Stopped&&Stop.Id==V->Stop&&Stop.Departure>=V->AtSample-1.&&Stop.Arrival<=V->AtSample+2.){Curr=&Stop;continue;}
            if(Stop.Arrival<=V->AtSample||!Stop.Alight)continue;
            if(!Next)Next=&Stop;
            else {After=&Stop;break;}
        }
        if(Curr){
            Info.Station=Curr->Name;
            if(Next)Info.After=Next->Name;
            Info.Info=V->Closing?TEXT("ドアが閉まります"):!V->Dropoff?TEXT("乗車のみ"):TEXT("降車できます");
        }else if(Next){
            Info.Station=Next->Name;if(After)Info.After=After->Name;
            const auto Diff=FMath::Clamp(Next->Arrival-V->AtSample,0.,86400.);
            Info.Info=Diff>60.?FString::Printf(TEXT("約 %d 分"),FMath::CeilToInt(Diff/60.)):TEXT("まもなく到着");
        }
    }
    Info.Vehicle=Bus?TEXT("バス"):Tram?TEXT("路面電車"):Metro?TEXT("地下鉄"):TEXT("電車");
    Info.Vehicle+=V->Local?TEXT("  /  区間便"):TEXT("  /  時刻表");
    if(Info.Station.IsEmpty())Info.Station=V->Name;
    if(!V->Local&&!V->Name.IsEmpty()&&Info.Station!=V->Name)Info.Vehicle+=TEXT("  ")+V->Name;
    if(V->Interrupted){Info.Info=TEXT("運行一時停止");Info.Progress=-1.;}
    else if(Crossing.Active)Info.Info=Crossing.Leaving?TEXT("降車中"):TEXT("乗車中");
    else if(V->Closing)Info.Info=TEXT("ドアが閉まります");
    return true;
}
