// The tunnel property can describe a bridge underpass, a cutting, a roofed
// gallery or a full rock bore. Decide what can actually be built at each
// station. Never turn the whole tagged polyline into a freestanding arch.
struct FExposureSample {
    double Center=0.,Flank=0.,High=0.,Street=1.e12;
    bool Cross=false,SameGrade=false,Bridge=false;
};
template<class FHeight>
static FExposureSample Exposure(const FSection& R,const NRDriveSpace::FNetwork& Roads,FHeight Height){
    FExposureSample V;
    V.Center=Height(R.P)-R.Z;
    const FVector2D Edge=R.Right*(R.Half+70.);
    const double L=Height(R.P-Edge)-R.Z,H=Height(R.P+Edge)-R.Z;
    V.Flank=FMath::Min(L,H);V.High=FMath::Max(V.Center,FMath::Max(L,H));
    for(double K:{-1.,-.5,0.,.5,1.}){
        const auto P=R.P+Edge*K;
        Roads.Visit(P,[&](const NRDriveSpace::FStrip& S){
            if(!S.Inside(P,62.))return;
            const double Floor=S.Z(S.T(P)),Rise=Floor-R.Z;
            if(Rise< -198.||Rise>1190.)return;
            // Ignore a neighbouring carriageway that merely touches the
            // outside of the shoulder. Only a lane inside the lining matters.
            V.SameGrade|=Rise<633.&&S.Inside(P,8.);
            if(FMath::Abs(S.Dir|R.Right)<.49)return;
            V.Cross=true;
            if(Floor<V.Street){
                V.Street=Floor;V.Bridge=S.Has(NRDriveSpace::Bridge);
            }
        });
    }
    return V;
}
struct FEnclosure {
    // Index i is the interval ending at ring i. Index 0 has no geometry.
    TArray<uint8> Closed,Obstructed,Excavate;
    bool Any=false;
};
template<class FHeight>
static FEnclosure ResolveRoof(const NRBore::Path& Way,TArray<FSection>& Rings,
                              const NRDriveSpace::FNetwork& Roads,FHeight Height){
    FEnclosure Result;
    const int32 N=Rings.Num();
    Result.Closed.Init(0,N);Result.Obstructed.Init(0,N);Result.Excavate.Init(0,N);
    if(N<2)return Result;
    const double Length=Rings.Last().Along;
    TArray<FExposureSample> Survey;Survey.Reserve(N);
    for(const auto& R:Rings)Survey.Add(Exposure(R,Roads,Height));
    // A genuine grade separation needs run-in AND run-out. Constrain the
    // floor from both portals, and leave short, level fragments at grade.
    // Crossings are constraints, never an anchor for a tube at street level.
    if(!Way.inferred&&Length>1200.){
        constexpr double MaxGrade=.116;
        TArray<double> Lowered;Lowered.Reserve(N);
        for(const auto& R:Rings)Lowered.Add(R.Z);
        for(int32 I=1;I<N-1;++I){
            if(!Survey[I].Cross)continue;
            int32 J=I;
            while(J<N-2&&Survey[J+1].Cross)++J;
            const double Target=[&](){
                double Z=Survey[I].Street;
                for(int32 K=I+1;K<=J;++K)Z=FMath::Min(Z,Survey[K].Street);
                return Z-712.;
            }();
            const double Reach=FMath::Max(Rings[0].Z-MaxGrade*FMath::Max(0.,Rings[I].Along-400.),
                Rings.Last().Z-MaxGrade*FMath::Max(0.,Length-Rings[J].Along-400.));
            if(Target>=Reach&&Rings[I].Z>Target&&Target>Rings[I].Z-1100.)
                for(int32 K=I;K<=J;++K)Lowered[K]=FMath::Min(Lowered[K],Target);
            I=J;
        }
        for(int32 I=1;I<N;++I)
            Lowered[I]=FMath::Min(Lowered[I],Lowered[I-1]+(Rings[I].Along-Rings[I-1].Along)*MaxGrade);
        for(int32 I=N-2;I>=0;--I)
            Lowered[I]=FMath::Min(Lowered[I],Lowered[I+1]+(Rings[I+1].Along-Rings[I].Along)*MaxGrade);
        if(FMath::Abs(Lowered[0]-Rings[0].Z)<.1&&FMath::Abs(Lowered.Last()-Rings.Last().Z)<.1){
            for(int32 Pass=0;Pass<3;++Pass){
                const auto Prev=Lowered;
                for(int32 I=1;I<N-1;++I){
                    const double T=(Rings[I].Along-Rings[I-1].Along)/FMath::Max(1.,Rings[I+1].Along-Rings[I-1].Along);
                    const double Smooth=FMath::Lerp(Prev[I],FMath::Lerp(Prev[I-1],Prev[I+1],T),.54);
                    Lowered[I]=Survey[I].Cross?FMath::Min(Smooth,Prev[I]+8.):Smooth;
                }
            }
            for(int32 I=1;I<N-1;++I){
                Rings[I].Z=Lowered[I];
                Survey[I]=Exposure(Rings[I],Roads,Height);
            }
        }
    }
    TArray<uint8> Core;Core.Init(0,N);
    for(int32 I=1;I<N;++I){
        const auto& A=Rings[I-1];const auto& B=Rings[I];
        const FSection Mid{(A.P+B.P)*.5,(A.Right+B.Right).GetSafeNormal(),(A.Z+B.Z)*.5,(A.Half+B.Half)*.5,(A.Along+B.Along)*.5};
        const auto V=Exposure(Mid,Roads,Height);
        const auto& L=Survey[I-1];const auto& R=Survey[I];
        const bool Conflict=V.SameGrade||L.SameGrade||R.SameGrade;
        Result.Obstructed[I]=Conflict;
        Result.Excavate[I]=FMath::Max3(L.High,R.High,V.High)>1.;
        if(Conflict)continue;
        const bool RoofedStreet=V.Cross&&!V.Bridge&&V.Street-Mid.Z>=650.;
        const bool Buried=V.Center>586.&&V.Flank>296.;
        const bool InSlope=V.Center>214.&&V.Flank>56.&&V.High>353.;
        Core[I]=Buried||RoofedStreet;
        Result.Closed[I]=Core[I]||InSlope;
    }
    // A single DEM spike / layer boundary may resemble a roof. It needs a
    // continuous covered run, or a confirmed underground connection.
    for(int32 I=1;I<N;++I){
        if(!Result.Closed[I])continue;
        int32 J=I;double Protected=0.;bool Crossing=false;
        while(J<N&&Result.Closed[J]){
            if(Core[J])Protected+=Rings[J].Along-Rings[J-1].Along;
            Crossing|=Survey[J].Cross&&!Survey[J].Bridge;
            ++J;
        }
        const bool Hub=(Way.hubA>=0&&I==1)||(Way.hubB>=0&&J==N);
        if(Protected<(Hub?1.:Crossing?315.:Way.inferred?480.:630.)){
            for(int32 K=I;K<J;++K)Result.Closed[K]=0;
        }else Result.Any=true;
        I=J-1;
    }
    // Continue the lining across DEM notches, a missing strip of
    // overburden next to a parallel bore and cut-and-cover junctions.
    // Never span a driveable opening on the same level.
    for(int32 I=1;I<N;++I){
        if(Result.Closed[I]||Result.Obstructed[I])continue;
        int32 J=I;
        double Deep=0.,High=0.;
        while(J<N&&!Result.Closed[J]&&!Result.Obstructed[J]){
            Deep=FMath::Max(Deep,FMath::Max(Survey[J-1].Center,Survey[J].Center));
            High=FMath::Max(High,FMath::Max(Survey[J-1].High,Survey[J].High));
            ++J;
        }
        const bool Left=I>1?Result.Closed[I-1]!=0:Way.hubA>=0;
        const bool Right=J<N?Result.Closed[J]!=0:Way.hubB>=0;
        const double Run=Rings[J-1].Along-Rings[I-1].Along;
        if((Left&&Right&&Run<(Way.inferred?980.:3800.))||
           (!Way.inferred&&Way.layer<0&&(Deep>=465.||High>=620.))){
            for(int32 K=I;K<J;++K){
                const auto& A=Survey[K-1];const auto& B=Survey[K];
                if(!(Left&&Right&&Run<(Way.inferred?980.:3800.))&&
                   FMath::Max(A.Center,B.Center)<342.&&FMath::Min(A.High,B.High)<558.)continue;
                Result.Closed[K]=1;Result.Any=true;
            }
        }
        I=J-1;
    }
    // A level crossing is not a portal. Make the exposed surface match the
    // driving datum instead of drawing a second floor floating above it.
    for(int32 I=1;I<N-1;++I){
        const auto& V=Survey[I];
        if(Result.Closed[I]||Result.Closed[I+1]||!V.SameGrade||!V.Cross)continue;
        if(FMath::Abs(V.Street-Rings[I].Z)>155.)continue;
        const double Reach=FMath::Min(Rings[I].Along-Rings[I-1].Along,Rings[I+1].Along-Rings[I].Along)*.10;
        Rings[I].Z+=FMath::Clamp(V.Street-Rings[I].Z-.8,-Reach,Reach);
    }
    return Result;
}

// The edge of the DEM cut must meet a solid cross section even when
// one side of a split highway is open. Never suppress the opposite wall
// because of a junction or a branch on this side of the carriageway.
template<class FHeight>
static void RetainEdge(FBatch& M,const FVector& P,const FVector& Q,
                       const FVector& Out,FHeight Height,const NRDriveSpace::FNetwork& Roads,
                       bool Flip){
    const auto R=(P+Q)*.5;
    auto Grade=[&](FVector X){return Height(FVector2D(X))-X.Z;};
    double H0=Grade(P),H1=Grade(Q);
    const double Crown=FMath::Max(0.,Grade(R)-(H0+H1)*.5);
    bool Drive=false;
    for(const FVector& V:{P,R,Q}){
        Roads.Visit(FVector2D(V),[&](const NRDriveSpace::FStrip& Strip){
            const FVector2D XY(V);
            if(!Strip.Inside(XY,14.))return;
            const double Dz=Strip.Z(Strip.T(XY))-V.Z;
            if(Dz> -202.&&Dz<480.)Drive=true;
        });
    }
    const double Base0=FMath::Max(-2200.,FMath::Min(-36.,H0-38.));
    const double Base1=FMath::Max(-2200.,FMath::Min(-36.,H1-38.));
    const double Cap0=Drive?-2.:FMath::Clamp(H0+Crown+24.,0.,2750.);
    const double Cap1=Drive?-2.:FMath::Clamp(H1+Crown+24.,0.,2750.);
    const FVector A=P+Up*Cap0,B=Q+Up*Cap1;
    Panel(M.Barrier,P+Up*Base0,Q+Up*Base1,B,A,Stone,Flip);
    if(Drive||FMath::Max(Cap0,Cap1)<17.)return;
    Panel(M.Trim,A,B,B+Out,A+Out,Pale,Flip);
    Panel(M.Trim,A+Out,B+Out,Q+Out+Up*Base1,P+Out+Up*Base0,Stone,Flip);
    if(FMath::Min(Cap0,Cap1)>130.){
        const auto In=Out.GetSafeNormal()*1.6;
        Panel(M.Trim,P-In+Up*84.,Q-In+Up*84.,Q-In+Up*94.,P-In+Up*94.,Pale,Flip);
    }
}
template<class FHeight>
static bool OpenAir(FBatch& M,const FSection& A,const FSection& B,FHeight Height,
                    TArray<NRRoadTrench::Cut>& Cuts,bool Excavate,const NRDriveSpace::FNetwork& Roads){
    if(Excavate){
        NRRoadTrench::Cut Cut;
        if(!Prism(A,B,55.,55.,Cut,false))return false;
        Cut.daylight=true;
        Cuts.Add(MoveTemp(Cut));
    }
    for(double Side:{-1.,1.}){
        const FVector P=A.At(Side*(A.Half+48.)),Q=B.At(Side*(B.Half+48.));
        const FVector Out=FVector((A.Right+B.Right).GetSafeNormal(),0.)*(Side*25.);
        RetainEdge(M,P,Q,Out,Height,Roads,Side<0.);
        Panel(M.Concrete,A.At(Side*A.Half),B.At(Side*B.Half),Q,P,Stone,Side<0.);
    }
    return true;
}
