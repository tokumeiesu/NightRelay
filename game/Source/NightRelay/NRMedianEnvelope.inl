    // The median of a divided road is reserved even where staggered ends,
    // unequal station spacing or a tram stop interrupt pairing. It is never a
    // travel lane. Keep it out of the vehicle/crosswalk strip index.
    struct FMedianSpan {
        FVector2D A,Dir;
        double Length,Half,Z0,Z1;
    };
    TArray<FMedianSpan> Reserves;
    TMap<FIntPoint,TArray<int32,TInlineAllocator<5>>> ReserveCells;
    bool InMedian(FVector2D P,double Z,double Pad=0.)const{
        const auto* Bin=ReserveCells.Find(Cell(P));if(!Bin)return false;
        for(int32 Id:*Bin){
            const auto& S=Reserves[Id];const auto V=P-S.A;
            const double Along=V|S.Dir;
            if(Along< -Pad-16.||Along>S.Length+16.+Pad||
               FMath::Abs(FVector2D::CrossProduct(V,S.Dir))>S.Half+Pad)continue;
            if(FMath::Abs(Z-FMath::Lerp(S.Z0,S.Z1,FMath::Clamp(Along/S.Length,0.,1.)))<203.)return true;
        }
        return false;
    }
    void PlanMedians(){
        Reserves.Reset();ReserveCells.Reset();
        for(const auto& S:Strips){
            if(S.Has(Minor|Link)||S.Median>0.||!S.Has(Arterial|Paired|Embedded|Bridge|OneWay))continue;
            const FVector2D M=(S.A+S.B)*.5;
            const double Z=S.Z(.5);
            for(const double Hand:{-1.,1.}){
                const auto N=S.Right()*Hand;
                const auto Inner=M+N*S.Half(.5);
                double Gap=1.e9;
                const FStrip* Peer=nullptr;
                for(double Dist:{120.,760.,1520.}){
                    Visit(Inner+N*Dist,[&](const FStrip& R){
                        if(&S==&R||(R.Key&&R.Key==S.Key)||(S.Chain!=INDEX_NONE&&S.Chain==R.Chain)||
                           R.Has(Link|Minor)||!R.Has(Arterial|Paired|Embedded|Bridge|OneWay)||
                           FMath::Abs(S.Dir|R.Dir)<.903)return;
                        const double Along=R.Run(Inner);
                        if(Along< -100.||Along>R.Length+100.)return;
                        const double T=R.T(Inner);
                        const double Width=((R.A+R.Dir*Along-Inner)|N)-R.Half(T);
                        if(Width< -65.||Width>=Gap||FMath::Abs(R.Z(T)-Z)>190.)return;
                        const bool Matches=S.Has(Paired|Embedded)&&R.Has(Paired|Embedded);
                        const bool One=S.Has(OneWay)&&R.Has(OneWay);
                        const bool Wide=S.Has(Arterial)&&R.Has(Arterial);
                        const double MaxGap=Matches?(S.Has(Embedded)||R.Has(Embedded)?2010.:1080.):
                            One&&Wide?870.:One||Wide?445.:185.;
                        if(Width>MaxGap||(!Wide&&!One&&!Matches&&S.Has(Bridge)!=R.Has(Bridge)))return;
                        Gap=Width;Peer=&R;
                    });
                    if(Peer&&Gap<Dist+415.)break;
                }
                if(!Peer)continue;
                const double Span=FMath::Max(0.,Gap);
                const auto A=S.A+N*(S.H0+Span*.5),B=S.B+N*(S.H1+Span*.5);
                const double Length=(B-A).Size();
                if(Length<1.)continue;
                const double Half=Span*.5+29.;
                const int32 Id=Reserves.Add({A,(B-A)/Length,Length,Half,S.Z0,S.Z1});
                const FVector2D Margin(Half+72.,Half+72.);
                const auto L=Cell(FVector2D(FMath::Min(A.X,B.X),FMath::Min(A.Y,B.Y))-Margin);
                const auto H=Cell(FVector2D(FMath::Max(A.X,B.X),FMath::Max(A.Y,B.Y))+Margin);
                for(int32 X=L.X;X<=H.X;++X)for(int32 Y=L.Y;Y<=H.Y;++Y)
                    ReserveCells.FindOrAdd(FIntPoint(X,Y)).Add(Id);
            }
        }
    }
