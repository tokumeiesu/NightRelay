// Inside FDeck. Clip the actual edge against connected walkable mouths.
// Sections on the opposite side of a stair landing stay completely guarded.
void GuardWalk(const FVector& P,const FVector& Q,const FVector& Out,bool Cap=false,bool First=false){
    const auto Delta=Q-P;
    const double Length=Delta.Size2D();
    if(Length<1.)return;
    const auto Forward=Delta.GetSafeNormal2D();
    const auto Across=FVector(-Forward.Y,Forward.X,0.);
    const auto* Walk=Levels?Levels->Find(Road.SourceKey):nullptr;
    TArray<FVector2D,TInlineAllocator<8>> Open;
    if(Walk)for(const auto& Join:Walk->WalkJoins){
        if(Cap&&First!=Join.AtStart)continue;
        // A peer must continue outward through THIS edge, not just touch the
        // deck underneath it. The node already belongs to the same elevation.
        if((Join.Out|FVector2D(Out))<.075)continue;
        const auto Origin=Join.AtStart?Road.A:Road.B;
        if((Join.Anchor-Origin).SizeSquared()>FMath::Square(26.))continue;
        const double Z=Walk->At(Join.AtStart?0.:1.)+5.+Road.Width*.16;
        if(FMath::Abs(Join.Elevation-Z)>26.)continue;
        const auto A=FVector2D(P)-Join.Anchor,B=FVector2D(Q)-Join.Anchor;
        const auto Side=FVector2D(-Join.Out.Y,Join.Out.X);
        double Low=0.,High=1.;
        auto Trim=[&](double X,double Y){
            if(X<0.&&Y<0.){High=-1.;return;}
            if(X<0.)Low=FMath::Max(Low,X/(X-Y));
            else if(Y<0.)High=FMath::Min(High,X/(X-Y));
        };
        const double Half=FMath::Max(25.,Join.Half-6.);
        const double Depth=FMath::Min(Join.Length+9.,(Road.Width*50.+Join.Half)*2.7);
        Trim((Join.Out|A)+16.,(Join.Out|B)+16.);
        Trim(Depth-(Join.Out|A),Depth-(Join.Out|B));
        Trim(Half-(Side|A),Half-(Side|B));
        Trim(Half+(Side|A),Half+(Side|B));
        if(High>Low)Open.Add({Low,High});
    }
    Open.Sort([](const FVector2D& A,const FVector2D& B){return A.X<B.X;});
    auto Exposed=[&](double Begin,double End){
        if((End-Begin)*Length<1.)return;
        const auto L=FMath::Lerp(P,Q,Begin),R=FMath::Lerp(P,Q,End);
        const auto G=L-Out*6.,H=R-Out*6.;
        Panel(M.Trim,L-Up*27.,R-Up*27.,R,L,Steel,(Across|Out)>0.);
        Beam(M.Barrier,G,H,Across*7.,14.,Stone,true);
        for(double Height:{43.,76.,112.}){
            const double Size=Height>100.?3.8:2.7;
            Beam(M.Barrier,G+Up*Height,H+Up*Height,Across*Size,Size*1.45,Steel,true);
        }
        const int32 N=FMath::Clamp(FMath::CeilToInt(FVector::Dist2D(G,H)/148.),1,128);
        for(int32 I=0;I<=N;++I){
            const auto Foot=FMath::Lerp(G,H,double(I)/N);
            Beam(M.Barrier,Foot-Forward*3.6,Foot+Forward*3.6,Across*3.6,113.,Steel,true);
            Beam(M.Trim,Foot-Forward*6.5+Up*13.,Foot+Forward*6.5+Up*13.,Across*6.,4.,Dark,true);
        }
    };
    double Cursor=0.;
    for(const auto& Gap:Open){Exposed(Cursor,Gap.X);Cursor=FMath::Max(Cursor,Gap.Y);}
    Exposed(Cursor,1.);
}
