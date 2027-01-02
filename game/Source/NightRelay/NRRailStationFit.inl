    // Walk both directions on the solved railway. Never extend a straight
    // station chord across a curve or over the vehicle on the next track.
    bool FitStation(NRTransportRail::FPlatform& H,const NRTransportRail::FPin& Pin)const{
        using namespace NRTransportRail;
        constexpr double Pitch=172.;
        const auto& Net=Graph.Railway;
        const int32 Count=FMath::Max(1,FMath::CeilToInt(H.Half/Pitch));
        const double Shift=TrainClear+H.Width*.5;
        const auto Root=H;
        double Best=-1.;
        for(double Hand:{1.,-1.}){
            FPlatform Candidate=Root;
            Candidate.Side*=Hand;Candidate.Facing*=Hand;
            Candidate.Center=Pin.P+Candidate.Side*Shift+FVector::UpVector*FPlatform::StepHeight;
            using FRow=FPlatform::FRow;
            auto Safe=[&](const FRow& Row){
                // Cover the slab, its fascia and the rear service gallery.
                // Sample tightly enough to include diagonal tracks at joints.
                const int32 AcrossCount=FMath::CeilToInt((H.Width+193.)/86.);
                for(int32 K=0;K<=AcrossCount;++K){
                    const double D=FMath::Lerp(-H.Width*.5+14.,H.Width*.5+207.,double(K)/AcrossCount);
                    if(Net.InTrainWay(Row.Center+Row.Out*D,17.,397.))return false;
                }
                return true;
            };
            const FRow Middle{Candidate.Center,Candidate.Side};
            if(!Safe(Middle))continue;
            TArray<FRow> HalfRows[2];
            for(int32 Branch=0;Branch<2;++Branch){
                const double Sign=Branch?1.:-1.;
                FVector P=Pin.P,Dir=Candidate.Facing;
                for(int32 I=0;I<Count;++I){
                    FPin Next;
                    const auto Want=P+Dir*(Sign*Pitch);
                    const int32 Layer=Net.Spans.IsValidIndex(Pin.Index)?Net.Spans[Pin.Index].Grade:-100;
                    if(!Net.Nearest(FVector2D(Want),104.,Next,FVector2D(Dir),H.Tram?1:0,Pin.Metro?1:0,P.Z,Layer,1,true)||
                       !Next.Tunnel||FMath::Abs(Next.P.Z-P.Z)>14.||((Next.P-P)|Dir)*Sign<105.||
                       (Next.Heading|Dir)<.962||(Candidate.Facing|Next.Heading)<.88)break;
                    const auto Out=FVector::CrossProduct(FVector::UpVector,Next.Heading).GetSafeNormal2D();
                    const FRow Row{Next.P+Out*Shift+FVector::UpVector*FPlatform::StepHeight,Out};
                    const auto& Last=HalfRows[Branch].IsEmpty()?Middle:HalfRows[Branch].Last();
                    const FRow Mid{(Row.Center+Last.Center)*.5,(Row.Out+Last.Out).GetSafeNormal2D()};
                    if(!Safe(Row)||!Safe(Mid)||((Row.Center-Last.Center)|Dir)*Sign<66.)break;
                    const double Span=FVector::Dist2D(Row.Center,Last.Center);
                    if(Span>Pitch*1.54||FMath::Abs(Row.Center.Z-Last.Center.Z)>1.+Span*.038)break;
                    HalfRows[Branch].Add(Row);
                    P=Next.P;Dir=Next.Heading.GetSafeNormal2D();
                }
            }
            int32 A=HalfRows[0].Num(),B=HalfRows[1].Num();
            if(A+B<5)continue;
            if((A+B)%2){if(A>B)--A;else --B;}
            for(int32 K=A-1;K>=0;--K)Candidate.Curve.Add(HalfRows[0][K]);
            Candidate.Curve.Add(Middle);
            for(int32 K=0;K<B;++K)Candidate.Curve.Add(HalfRows[1][K]);
            const double Merit=double(A+B)+(Hand>0.?2.5:0.);
            if(Merit<=Best)continue;
            Candidate.Half=(A+B)*Pitch*.5;
            const auto CenterRow=Candidate.Curve[(A+B)/2];
            Candidate.Center=CenterRow.Center;Candidate.Side=CenterRow.Out;
            Candidate.Facing=FVector::CrossProduct(Candidate.Side,FVector::UpVector).GetSafeNormal2D();
            // Keep Track at the mapped stopping point. A terminus need not
            // be the geometric middle of the usable platform.
            H=MoveTemp(Candidate);Best=Merit;
        }
        return Best>=0.;
    }
    bool PassageClear(FVector A,FVector B,double Half)const{
        const int32 N=FMath::Clamp(FMath::CeilToInt(FVector::Dist2D(A,B)/86.),1,360);
        for(int32 K=0;K<=N;++K)
            if(Graph.Railway.InTrainWay(FMath::Lerp(A,B,double(K)/N),Half+9.,331.))return false;
        return true;
    }
    // The stair and lower gallery are available when the hall is detailed.
    struct FAccessRun {FVector Entry,Foot,Landing,Goal;};
    TMultiMap<int32,FAccessRun> AccessRuns;
