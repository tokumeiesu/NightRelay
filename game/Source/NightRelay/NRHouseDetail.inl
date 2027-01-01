// Visual surfaces only. Called once when an eligible wall is committed to the
// existing patch batch. No actors, collision meshes or material slots per window.
namespace NRHouseDetail {
inline void Append(FNRMeshData& Mesh,const FVector& A,const FVector& B,
    const FVector& GroundA,const FVector& GroundB,const FVector& Out,
    const TArray<FVector2D>& Profile,FLinearColor Tint,int Floors,int Kind,
    uint32 Seed,int Flags,bool Nearby,int& Budget)
{
    const double Width=FVector::Dist2D(A,B);
    const double Clear=FMath::Min(A.Z-GroundA.Z,B.Z-GroundB.Z);
    if(Kind==NRFrontage::Party||Width<165.||Out.IsNearlyZero()||Clear<205.)return;
    const FColor SRGB=Tint.ToFColorSRGB();
    const NRFrontage::Color Finish{double(SRGB.R),double(SRGB.G),double(SRGB.B)};
    const FVector Up=FVector::UpVector, Along=(B-A)/Width;
    auto Quad=[&](const FVector& P,const FVector& U,const FVector& V,NRFrontage::Color RGB){
        const FVector Normal=FVector::CrossProduct(U,V).GetSafeNormal();
        if(Normal.IsNearlyZero())return;
        const auto C=FLinearColor::FromSRGBColor(FColor(uint8(RGB.r),uint8(RGB.g),uint8(RGB.b)));
        const int32 K=Mesh.V.Num();
        const auto Axis=U.GetSafeNormal();
        for(const FVector& Q:{P,P+U,P+U+V,P+V})Mesh.Vertex(Q,Normal,FVector2D::ZeroVector,C,Axis);
        Mesh.I.Append({K,K+2,K+1,K,K+3,K+2});
    };
    // Rake boards track each actual roof breakpoint, including off-centre
    // ridges. A flat strip across the gable would cut through the attic wall.
    if(Nearby&&Width>=205.&&!(Flags&7)){
        const double Depth=(Flags&16)?24.:9.;
        const auto Trim=NRFrontage::Blend(Finish,{41,48,56},.72);
        for(int32 K=0;K+1<Profile.Num();++K){
            const auto L=Profile[K], R=Profile[K+1];
            const FVector Start=FMath::Lerp(A,B,L.X)+Up*(100.*L.Y);
            const FVector Run=FMath::Lerp(A,B,R.X)+Up*(100.*R.Y)-Start;
            if(Run.SizeSquared()<1.)continue;
            const auto Lip=Start+Out*Depth;
            Quad(Lip-Up*12.,Run,Up*12.,Trim);
            Quad(Lip,Run,-Out*Depth,NRFrontage::Light(Trim,1.27));
            Quad(Start-Up*12.,Run,Out*Depth,NRFrontage::Light(Finish,.47));
        }
    }
    // Rectangle placement follows the actual 3D wall plane. Keep level
    // openings above the higher end of the terrain on sloped streets.
    NRFrontage::Wall Wall{Width,Clear/Floors,Floors,Kind,Seed,Flags,Finish,true};
    NRFrontage::Build(Wall,Nearby,Budget,[&](NRFrontage::Face Face,double X,double Y,double Z,
                                              double W,double H,NRFrontage::Color C){
        const FVector P=A+Along*X+Out*Y+Up*Z;
        switch(Face){
        case NRFrontage::Shelf: Quad(P,Along*W,-Out*H,C);break;
        case NRFrontage::Soffit: Quad(P-Out*H,Along*W,Out*H,C);break;
        case NRFrontage::Left: Quad(P-Out*W,Out*W,Up*H,C);break;
        case NRFrontage::Right: Quad(P,-Out*W,Up*H,C);break;
        default: Quad(P,Along*W,Up*H,C);break;
        }
    });
}
}
