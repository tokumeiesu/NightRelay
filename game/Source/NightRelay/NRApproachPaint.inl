// Marking coordinates use the same metres-to-verge formula as M_NRAsphalt.
// Solid portions follow the exact tapered band, including a paired road with
// unequal lane counts. Clipping is against the baked road, never the DEM.
static double ShoulderInset(double W,bool Fast){
    return FMath::Clamp(.49+(W-4.6)*.083,.35,Fast?1.45:1.16)*100.;
}
static void PaintStroke(std::vector<NRRoadPaint::Quad>& Marks,FVector2D A,FVector2D B,double Width) {
    if((A-B).SizeSquared()<.1)return;
    const auto D=(B-A).GetSafeNormal();
    const FVector2D N=FVector2D(-D.Y,D.X)*(Width*.5);
    const auto L=A-N,R=A+N,U=B-N,V=B+N;
    Marks.push_back(NRRoadPaint::Quad{{{{L.X,L.Y},0.},{{R.X,R.Y},0.},{{U.X,U.Y},0.},{{V.X,V.Y},0.}}});
}
static void SolidDividers(NRRoadRuntime::FBatch& Batch,const NRStreets::FPavement& Road,
    const FVector& A,const FVector& B,const FVector& C,const FVector& D,
    bool Fast,int32 Mode,int32 Lanes,double Begin,double End){
    if(Mode<0||Lanes<(Mode==0?4:2)||End<=Begin+1.e-4)return;
    const auto Position=[&](FVector P,FVector Q,double Fraction){
        const double Width=(P-Q).Size2D();
        const double Shoulder=ShoulderInset(Width*.01,Fast);
        const double L=Mode==4?16.:Shoulder;
        const double R=Mode==5?16.:Shoulder;
        return FMath::Lerp(FVector2D(P),FVector2D(Q),(L+(Width-L-R)*Fraction)/FMath::Max(1.,Width));
    };
    std::vector<NRRoadPaint::Quad> Marks;
    Marks.reserve(6);
    const int32 Effective=Mode==0?2*(Lanes/2):FMath::Min(7,Lanes);
    for(int32 I=1;I<Effective;++I){
        if(Mode==0&&2*I==Effective)continue;
        const double F=double(I)/Effective;
        const auto P=Position(A,B,F),Q=Position(C,D,F);
        PaintStroke(Marks,FMath::Lerp(P,Q,Begin),FMath::Lerp(P,Q,End),14.);
    }
    if(!Marks.empty())NRPavementPaint::Project(Road,Marks,FLinearColor(.68f,.67f,.606f),false,
        Batch.Paint,.85,(A.Z+C.Z)*.5,115.);
}
