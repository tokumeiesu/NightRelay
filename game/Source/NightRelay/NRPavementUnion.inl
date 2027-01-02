// Included in NRCorridorBuild. Process priority pavement first. An approach
// yields exactly the area already built, never the radius of a guessed hub.
static void PlaceFace(FNRMeshData& Mesh, NRStreets::FPavement& Installed,
                      int32 A,int32 B,int32 C,const FVector& Normal,const FVector& Tangent) {
    using namespace NRPavementCut;
    const FVector P=Mesh.V[A],Q=Mesh.V[B],R=Mesh.V[C];
    const Triangle Src{{{P.X,P.Y},{Q.X,Q.Y},{R.X,R.Y}}};
    const double Det=twiceArea(Src);
    if (FMath::Abs(Det)<.5) return;
    const FVector2D Low(FMath::Min3(P.X,Q.X,R.X),FMath::Min3(P.Y,Q.Y,R.Y));
    const FVector2D High(FMath::Max3(P.X,Q.X,R.X),FMath::Max3(P.Y,Q.Y,R.Y));
    Pieces Free;
    bool Cut=false;
    Installed.Visit(Low,High,[&](const NRStreets::FPavement::FTriangle& Old) {
        if (Cut && Free.empty()) return;
        const Triangle Clip{{{Old.A.X,Old.A.Y},{Old.B.X,Old.B.Y},{Old.C.X,Old.C.Y}}};
        Polygon Band;
        if(!NRSheet::SameLayer(P,Q,R,Det,Old,Src,Clip,46.,&Band))return;
        if (!Cut) { Free.emplace_back(Src.begin(),Src.end());Cut=true; }
        if(Band.empty())subtract(Free,Clip);else subtractShape(Free,Band);
    });
    auto Submit=[&](int32 I,int32 J,int32 K) {
        const FVector& U=Mesh.V[I];const FVector& V=Mesh.V[J];const FVector& W=Mesh.V[K];
        const double Area=FVector::CrossProduct(V-U,W-U).Z;
        if (FMath::Abs(Area)<.5) return;
        Mesh.I.Append({I,Area<0.?J:K,Area<0.?K:J});
        Installed.Add(U,V,W,FVector2D::ZeroVector,0.);
    };
    if (!Cut) { Submit(A,B,C);return; }
    for (const auto& Loop:Free) {
        const int32 Start=Mesh.V.Num();
        for (const auto X:Loop) {
            const double T=side(Src[0],X,Src[2])/Det, U=side(Src[0],Src[1],X)/Det;
            auto Blend=[&](const auto& Field) {
                return Field[A]+(Field[B]-Field[A])*T+(Field[C]-Field[A])*U;
            };
            const auto UV=Blend(Mesh.UV);
            const auto Margins=Blend(Mesh.Aux);
            const auto Code=FMath::Lerp(FMath::Lerp(Mesh.C[A],Mesh.C[B],float(T/FMath::Max(1.-U,1.e-8))),Mesh.C[C],float(U));
            const FVector2D XY(X.x,X.y);
            double Z=0.,Gap=0.;
            const double LocalZ=P.Z+(Q.Z-P.Z)*T+(R.Z-P.Z)*U;
            if(!Installed.Sample(XY,.04,Z,Gap)||FMath::Abs(LocalZ-Z)>46.)Z=LocalZ;
            Mesh.Vertex(FVector(XY,Z),Normal,UV,Code,Tangent);
            Mesh.Aux.Add(Margins);
        }
        for (int32 I=Start+2;I<Mesh.V.Num();++I) Submit(Start,I-1,I);
    }
}
