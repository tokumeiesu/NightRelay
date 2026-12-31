// The distant load-bearing bed and steel heads have already been published
// with the corridor. Only local, non-colliding hardware is streamed here.
if(const auto* Alignment=CorridorGraph.TrackPlans.Find(Row.Id)){
    const auto& Stations=Alignment->Stations;
    const FLinearColor Sleeper(.186f,.137f,.095f),Clip(.16f,.148f,.128f);
    for(int32 K=1;K<Stations.Num();++K){
        const auto& A=Stations[K-1];const auto& B=Stations[K];
        if(A.Embedded)continue;
        const auto F=(B.Head-A.Head).GetSafeNormal2D();
        const auto S=FVector::CrossProduct(Up,F);
        const double Run=FVector::Dist2D(A.Head,B.Head);
        if(Run<3.)continue;
        if(!A.Flush&&!B.Flush){
            const int32 N=FMath::Clamp(FMath::RoundToInt(Run/63.),1,12);
            for(int32 M=0;M<N;++M){
                const auto At=FMath::Lerp(A.Head,B.Head,(M+.5)/N);
                Piece(At-Up*17.1,F,S,21.,2.*Alignment->HalfGauge+60.,5.35,Sleeper);
                if(Run>100.)for(double Hand:{-1.,1.})
                    Piece(At+S*(Hand*Alignment->HalfGauge)-Up*12.,F,S,14.,19.,2.2,Clip);
            }
        }
        if(Alignment->Wire){
            const auto H=Up*Alignment->WireHeight;
            Prism(A.Head+H,B.Head+H,S*1.12,1.36,Housing);
            Prism(A.Head+H+Up*43.,B.Head+H+Up*43.,S*.78,1.,Steel);
            if(!A.Tunnel&&!B.Tunnel&&!A.Covered&&!B.Covered&&!Row.bCrossing&&K==Stations.Num()/2&&(GetTypeHash(Row.Id)%3u)==0u){
                const auto Mid=(A.Head+B.Head)*.5;
                for(double Side:{1.,-1.}){
                    const auto Foot=Mid+S*(Side*(A.Bridge?Alignment->HalfGauge+44.:196.));
                    if(CorridorGraph.Driving.Occupied(FVector2D(Foot),Foot.Z,25.,166.))continue;
                    const auto Base=Foot-Up*(A.Bridge?17.:39.);
                    Piece(Base,F,S,12.,12.,Alignment->WireHeight+126.,Steel);
                    Piece((Foot+Mid)*.5+H+Up*48.,F,S,9.,FVector::Dist2D(Foot,Mid)+20.,7.,Steel);
                    Piece(Mid+H,F,S,4.,4.,53.,Housing);
                    break;
                }
            }
        }
    }
    bRoadFixtureRowDrawn|=Data.I.Num()>Old;
    FinishRow();Worked=true;continue;
}
