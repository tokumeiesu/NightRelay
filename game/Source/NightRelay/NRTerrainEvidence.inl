// Construct a separate road-design observation. Never replace the source
// grid used for provenance, protected channels, surveyed portals or general
// terrain. The design fit is only visible within a ground-road footprint.
inline void FSurvey::BuildGuide(){
    Guide.Reset();
    if(Grid<5||Raw.Num()!=Grid*Grid||Step<25.)return;
    Guide=Raw;
    const FIntPoint Axes[]={{1,0},{0,1},{1,1},{1,-1}};
    // For an isolated spike or hole both ends of several independent chords
    // lie on the same side of the centre sample. A uniform hillside or a
    // single abrupt retaining face does not meet that condition.
    auto At=[&](int32 X,int32 Y){return Raw[Y*Grid+X];};
    bool Modified=false;
    const int32 Largest=FMath::Clamp(FMath::FloorToInt(11000./Step),2,5);
    for(int32 Y=1;Y+1<Grid;++Y)for(int32 X=1;X+1<Grid;++X){
        const double C=At(X,Y);
        double Best=0.;
        for(int32 R=1;R<=Largest;++R){
            if(X<R||Y<R||X+R>=Grid||Y+R>=Grid)break;
            const double Radius=R*Step;
            double Above[4]={},Below[4]={};
            int32 Hills=0,Holes=0;
            for(const auto& A:Axes){
                const double V=At(X+A.X*R,Y+A.Y*R),W=At(X-A.X*R,Y-A.Y*R);
                const double Gap=Radius*(A.X&&A.Y?1.414213562:1.);
                const double Band=FMath::Max(45.,.052*Gap+18.);
                // Catch 1m-3.5m DEM sinkholes/bumps under roads while keeping real hills intact.
                const double E=C-(V+W)*.5;
                if(C-FMath::Max(V,W)>Band&&E>Band*1.15)
                    Above[Hills++]=E-.42*Band;
                if(FMath::Min(V,W)-C>Band&&-E>Band*1.15)
                    Below[Holes++]=-E-.42*Band;
            }
            if(Hills<3&&Holes<3)continue;
            // Second smallest indicator, with no dependency on grid direction.
            const int32 Count=FMath::Max(Hills,Holes);
            const double* Values=Hills>=3?Above:Below;
            double Low=1.e15,Next=1.e15;
            for(int32 I=0;I<Count;++I){
                if(Values[I]<Low){Next=Low;Low=Values[I];}
                else Next=FMath::Min(Next,Values[I]);
            }
            const double Abs=FMath::Min(Next,Low*1.45);
            const double Weight=(Count==4?.95:.82)*Ease((Abs-28.)/140.);
            const double Relief=(Hills>=3?1.:-1.)*Abs*Weight;
            if(FMath::Abs(Relief)>FMath::Abs(Best))Best=Relief;
        }
        if(FMath::Abs(Best)>.25){Guide[Y*Grid+X]=C-Best;Modified=true;}
    }
    if(!Modified)Guide.Reset();
}
