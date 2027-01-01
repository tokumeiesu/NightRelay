// All ground-level paint uses the same installed asphalt triangles as rails.
// Work on a complete symbol before publishing it. A frame deadline can stop
// between crossings, never after half of a zebra has reached the mesh.
namespace NRPavementPaint {
static bool Project(const NRStreets::FPavement& Road,const std::vector<NRRoadPaint::Quad>& Marks,
                    const FLinearColor& Colour,bool Crossing,FNRMeshData& Output,double MinimumCoverage=0.,double Level=1.e12,double Tolerance=160.,
                    bool CleanRoad=false) {
    FNRMeshData Symbol;
    double Required=0.,Covered=0.;
    int32 VisibleBars=0;
    bool Overflow=false;
    for (const auto& Q:Marks) {
        FBox2D Box(ForceInit);
        for (const auto& V:Q){
            if(!NRRoadPaint::Valid(V.xy))return false;
            Box+=FVector2D(V.xy.x,V.xy.y);
        }
        const auto Cross=[](NRRoadPaint::XY A,NRRoadPaint::XY B){return A.x*B.y-A.y*B.x;};
        const double Area=.5*FMath::Abs(Cross(Q[3].xy-Q[0].xy,Q[2].xy-Q[1].xy));
        if(!FMath::IsFinite(Area)||Area<.01)continue;
        Required+=Area;
        const double Before=Covered;
        Road.Visit(Box.Min,Box.Max,[&](const NRStreets::FPavement::FTriangle& Face) {
            if(Overflow)return;
            if(Symbol.V.Num()>18700){Overflow=true;return;}
            if(CleanRoad&&!Road.Finishes.IsValidIndex(Face.Source))return;
            const auto& A=Face.A;const auto& B=Face.B;const auto& C=Face.C;
            if(Level<1.e11&&(FMath::Min3(A.Z,B.Z,C.Z)>Level+Tolerance||FMath::Max3(A.Z,B.Z,C.Z)<Level-Tolerance))return;
            const NRRoadPaint::Triangle Triangle{{{{A.X,A.Y},A.Z},{{B.X,B.Y},B.Z},{{C.X,C.Y},C.Z}}};
            const auto Poly=NRRoadPaint::OnPavement(Q,Triangle);
            if (Poly.size()<3) return;
            if(Level<1.e11)for(const auto& Vertex:Poly)if(FMath::Abs(Vertex.z-Level)>Tolerance)return;
            auto Normal=FVector::CrossProduct(B-A,C-A).GetSafeNormal();
            if (Normal.Z<0.) Normal=-Normal;
            if (Normal.Z<.90) return;
            const int32 First=Symbol.V.Num();
            for (const auto& V:Poly) {
                if(CleanRoad){
                    const auto& Skin=Road.Finishes[Face.Source];
                    const FVector2D Delta(V.xy.x-A.X,V.xy.y-A.Y);
                    const float J=float(FVector2D::CrossProduct(Delta,FVector2D(C-A))/Face.Det);
                    const float K=float(FVector2D::CrossProduct(FVector2D(B-A),Delta)/Face.Det);
                    const float I=1.f-J-K;
                    const auto UV=Skin.A.UV*I+Skin.B.UV*J+Skin.C.UV*K;
                    const auto Verge=Skin.A.Verge*I+Skin.B.Verge*J+Skin.C.Verge*K;
                    FLinearColor PaintData=Skin.A.Road.ReinterpretAsLinear()*I+
                        Skin.B.Road.ReinterpretAsLinear()*J+Skin.C.Road.ReinterpretAsLinear()*K;
                    if(PaintData.B<.014f){Overflow=true;return;}
                    PaintData.A=221.f/255.f;
                    const auto UVb=Skin.B.UV-Skin.A.UV,UVc=Skin.C.UV-Skin.A.UV;
                    const double Hand=UVb.X*UVc.Y-UVb.Y*UVc.X<0.f?-1.:1.;
                    FVector Axis=((B-A)*double(UVc.Y)-(C-A)*double(UVb.Y)).GetSafeNormal()*Hand;
                    if(Axis.IsNearlyZero())Axis=(B-A).GetSafeNormal();
                    Symbol.Vertex(FVector(V.xy.x,V.xy.y,V.z-1.33),Normal,FVector2D(UV),PaintData,Axis);
                    Symbol.Aux.Add(FVector2D(Verge));
                    continue;
                }
                // OnPavement includes a 15 mm decal offset. Keep only 4 mm on
                // our exact render surface, without adding a collision layer.
                Symbol.Vertex(FVector(V.xy.x,V.xy.y,V.z-1.1),Normal,FVector2D(V.xy.x,V.xy.y)*.01,
                              Colour,FVector::ForwardVector);
            }
            for (int32 K=First+2;K<Symbol.V.Num();++K) {
                const double Signed=FVector::CrossProduct(Symbol.V[K-1]-Symbol.V[First],Symbol.V[K]-Symbol.V[First]).Z;
                if (FMath::Abs(Signed)<.05) continue;
                Covered+=FMath::Abs(Signed)*.5;
                Symbol.I.Append({First,Signed<0.?K-1:K,Signed<0.?K:K-1});
            }
        });
        if (Overflow||(MinimumCoverage>0.&&Covered-Before<Area*MinimumCoverage))return false;
        if (Covered-Before>=Area*.4) ++VisibleBars;
    }
    if (Symbol.I.IsEmpty() || (MinimumCoverage>0.&&Covered<Required*.90) || (Crossing && (Covered<Required*.58 || VisibleBars<2))) return false;
    Output.Append(MoveTemp(Symbol));
    return true;
}
} // namespace NRPavementPaint
