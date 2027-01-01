// Included inside NRCorridorBuild. A band is part of the asphalt, not a
// material overlay. Marking changes may split UVs but cannot add a road.
#include "NRApproachPaint.inl"
static void AsphaltBand(FNRMeshData& Surf, NRCorridorGraph::FState& Graph,
                        const FVector& L0,const FVector& R0,const FVector& L1,const FVector& R1,
                        double U0,double U1,int32 Mode,int32 Lanes,bool Edge0,bool Edge1,
                        bool Bridge0,bool Bridge1,bool Fast,int32 DeckLayer=0) {
    const double W0=(R0-L0).Size2D()*.01, W1=(R1-L1).Size2D()*.01;
    if (FMath::Max(W0,W1)<.01) return;
    const FVector Tangent=((L1-L0)+(R1-R0)).GetSafeNormal();
    const FVector Across=(R1+R0-L1-L0).GetSafeNormal();
    const FVector Normal=FVector::CrossProduct(Tangent,Across).GetSafeNormal();
    const int32 Start=Surf.V.Num();
    const float Mark=Mode<0?1.f:float(1+8*Mode+FMath::Clamp(Lanes,0,7))/255.f;
    auto Row=[&](const FVector& L,const FVector& R,double U,double W,bool Edge,bool Deck) {
        const FLinearColor Code(Edge?1.f:0.f,Deck?1.f:0.f,float(FMath::Min(1.,W/32.)),Mark);
        const double Shoulder=ShoulderInset(W,Fast)*.01;
        const FVector2D Margins(8.+(Mode==4?.16:Shoulder),8.+(Mode==5?.16:Shoulder));
        Surf.Vertex(L,Normal,{U,-W*.5},Code,Tangent);
        Surf.Vertex(R,Normal,{U, W*.5},Code,Tangent);
        Surf.Aux.Add(Margins);
        Surf.Aux.Add(Margins);
    };
    Row(L0,R0,U0,W0,Edge0,Bridge0);
    Row(L1,R1,U1,W1,Edge1,Bridge1);
    auto& Installed=DeckLayer?Graph.RaisedPaving.FindOrAdd(DeckLayer):Graph.Paved;
    PlaceFace(Surf,Installed,Start,Start+1,Start+2,Normal,Tangent);
    PlaceFace(Surf,Installed,Start+1,Start+3,Start+2,Normal,Tangent);
}

static void EmitPavement(NRRoadRuntime::FBatch& Batch,NRCorridorGraph::FState& Graph,
                         const FBuiltChain& C,const FSection& A,const FSection& B,
                         FVector L0,FVector R0,FVector L1,FVector R1,bool Clear0,bool Clear1) {
    const double Near=FMath::Min(A.MarkDistance,B.MarkDistance);
    const bool Measured=Near<4100.&&!C.DeckLayer;
    // No interpolation between byte-coded modes. A cut through a triangle
    // must never decode a blend of "unmarked" and "three lanes" as a road.
    const bool Paint=Measured?Near>=65.:Clear0&&Clear1;
    const double Stop=FMath::Clamp(.24*(A.HalfW+B.HalfW)+104.,210.,400.)+178.;
    const bool Solid=Measured&&Near<Stop+(C.bFast?3090.:2300.);
    const auto Limit=[&](double D0,double D1){
        if(D0>=Stop)return 0.;
        if(D1<=D0)return 1.;
        return FMath::Clamp((Stop-D0)/(D1-D0),0.,1.);
    };
    auto Band=[&](FVector P,FVector Q,FVector U,FVector V,int32 Mode,int32 Lanes,bool Edges) {
        const int32 Encoded=Solid?(Mode==0?FMath::Min(2,Lanes):1):Lanes;
        AsphaltBand(Batch.Asphalt,Graph,P,Q,U,V,A.S*.01,B.S*.01,Paint?Mode:-1,Encoded,
            Edges&&Paint,Edges&&Paint,A.bNeedsSubstructure,B.bNeedsSubstructure,C.bFast,C.DeckLayer);
        if(Solid&&Edges&&Mode>=0&&FMath::Max(A.MarkDistance,B.MarkDistance)>Stop)
            SolidDividers(Batch,Graph.Paved,P,Q,U,V,C.bFast,Mode,Lanes,
                Limit(A.MarkDistance,B.MarkDistance),1.-Limit(B.MarkDistance,A.MarkDistance));
    };
    if (!C.Divided()) {
        const int32 Mode=B.bSuppressOuter[0]?4:B.bSuppressOuter[1]?5:C.bOneWay?3:0;
        const double Width=B.HalfW*.02;
        Band(L0,R0,L1,R1,Width>=5.?Mode:-1,NRRoadCorridor::EffectiveLaneCount(Width,B.SegLanes,Mode!=0),Width>=3.5);
        return;
    }
    // Shared boundary coordinates guarantee adjoining left, centre and right
    // bands exactly tile the whole width, even where the median tapers away.
    const auto Edge=[&](const FSection& S,FVector L,FVector R,int32 Side) {
        const double F=S.OuterBandCm[Side]/FMath::Max(1.,2.*S.HalfW);
        return Side?FMath::Lerp(R,L,F):FMath::Lerp(L,R,F);
    };
    const auto A0=Edge(A,L0,R0,0), A1=Edge(A,L0,R0,1);
    const auto B0=Edge(B,L1,R1,0), B1=Edge(B,L1,R1,1);
    const bool Stripe=FMath::Max(A.MedianCm(),B.MedianCm())<85. && !A.bTram && !B.bTram;
    Band(L0,A0,L1,B0,Stripe?2:5,B.OuterLanes[0],true);
    Band(A0,A1,B0,B1,-1,0,false);
    Band(A1,R0,B1,R1,4,B.OuterLanes[1],true);
    if (!Paint || A.bTram || B.bTram || A.MedianCm()<120. || B.MedianCm()<120.) return;
    // Low concrete kerbs sit only inside the reservation. The underlying
    // asphalt owns collision and the median never intrudes on a track.
    const FVector Up=FVector::UpVector;
    const FLinearColor Curb(.36f,.355f,.335f), Fill(.175f,.187f,.154f);
    const FVector Inner0=(A1-A0).GetSafeNormal(), Inner1=(B1-B0).GetSafeNormal();
    const auto P=A0+Inner0*14., Q=A1-Inner0*14., U=B0+Inner1*14., V=B1-Inner1*14.;
    NRRoadRuntime::Panel(Batch.Trim,P+Up*10.,U+Up*10.,V+Up*10.,Q+Up*10.,Fill);
    NRRoadRuntime::Beam(Batch.Trim,P,U,Inner0*7.,13.,Curb);
    NRRoadRuntime::Beam(Batch.Trim,Q,V,Inner0*7.,13.,Curb);
}

// Both distant and late-arriving near-field tram axes use this surface sampler.
// A rail is accepted only if both heads lie on the actual pavement triangles.
static bool EmbeddedTrack(const NRStreets::FPavement& Ground,FNRMeshData& Out,
                          const NRTransportRail::FAxis& Axis,double WireHeight=525.) {
    struct FTrackSlice { FVector P[2],Side; };
    TArray<FTrackSlice,TInlineAllocator<6>> Sections;
    const int32 N=FMath::Clamp(FMath::CeilToInt32(Axis.Length/75.),1,160);
    for (int32 K=0;K<=N;++K) {
        const double T=double(K)/N;
        const auto Centre=FMath::Lerp(Axis.A,Axis.B,T);
        const auto Right=FMath::Lerp(Axis.RightA,Axis.RightB,T);
        FTrackSlice Row;
        Row.Side=FVector(Right,0.);
        for (int32 I=0;I<2;++I) {
            const auto P=Centre+Right*(I?Axis.HalfGauge:-Axis.HalfGauge);
            double Z=0.,Gap=0.;
            if (!Ground.Sample(P,5.,Z,Gap)) return false;
            if (K>0 && FMath::Abs(Z-Sections.Last().P[I].Z)>Axis.Length/N*.18+3.) return false;
            Row.P[I]=FVector(P,Z);
        }
        Sections.Add(Row);
    }
    const FVector Up=FVector::UpVector;
    const FLinearColor Steel(.54f,.57f,.605f), Rebate(.027f,.029f,.031f), Fillet(.165f,.145f,.129f);
    for (int32 K=0;K<N;++K) {
        const auto& A=Sections[K];
        const auto& B=Sections[K+1];
        for (int32 I=0;I<2;++I) {
            const auto Strip=[&](double Inner,double Outer,double Raise,FLinearColor Material) {
                const FVector P=A.P[I]+Up*Raise,Q=B.P[I]+Up*Raise;
                const double L=I?Inner:-Outer,R=I?Outer:-Inner;
                NRRoadRuntime::Panel(Out,P+A.Side*L,Q+B.Side*L,Q+B.Side*R,P+A.Side*R,Material);
            };
            Strip(-8.3,-6.7,.88,Fillet);
            Strip(-6.7,-3.2,.74,Rebate);
            Strip(-3.2,3.2,1.18,Steel);
            Strip(3.2,5.3,.86,Fillet);
        }
    }
    if (Axis.bWire) {
        const auto Height=[&](const FTrackSlice& R){return (R.P[0]+R.P[1])*.5+Up*WireHeight;};
        const auto A=Height(Sections[0]), B=Height(Sections.Last());
        const auto Side=FVector(-Axis.Dir.Y,Axis.Dir.X,0.);
        const FLinearColor Copper(.123f,.116f,.107f);
        NRRoadRuntime::Panel(Out,A-Side,B-Side,B+Side,A+Side,Copper,true);
        NRRoadRuntime::Panel(Out,A-Up,B-Up,B+Up,A+Up,Copper,true);
    }
    return true;
}

template<class FFlush>
static void BakeEmbeddedTracks(const NRTransportRail::FIndex& Rails,NRCorridorGraph::FState& Graph,
                               NRRoadRuntime::FBatch& Batch,FFlush Flush) {
    for (const auto& Track:Rails.Axes) {
        if (Track.bBridge && Graph.RaisedPaving.IsEmpty()&&!Graph.IsOverWater((Track.A+Track.B)*.5,600.)) continue;
        if (Batch.Count()>140000) Flush();
        bool Embedded=false;
        if(Track.bBridge||!Graph.RaisedPaving.IsEmpty()){
            const auto Mid=(Track.A+Track.B)*.5;
            bool OnDeck=Track.bBridge;
            if(!OnDeck)Graph.Driving.Visit(Mid,[&](const NRDriveSpace::FStrip& R){
                OnDeck|=R.Has(NRDriveSpace::Bridge)&&R.Has(NRDriveSpace::Embedded)&&
                    FMath::Abs(R.Dir|Track.Dir)>.88&&R.Inside(Mid,12.);
            });
            if(OnDeck)for(const auto& Layer:Graph.RaisedPaving)
                if(EmbeddedTrack(Layer.Value,Batch.Trim,Track)){Embedded=true;break;}
        }
        if(!Embedded&&Track.bBridge&&!Graph.IsOverWater((Track.A+Track.B)*.5,600.))continue;
        if (!Embedded&&!EmbeddedTrack(Graph.Paved,Batch.Trim,Track)) continue;
        Graph.RegisterRailCover(Track.A,Track.B,60.);
        ++Graph.BakedTramSegs;
    }
}
