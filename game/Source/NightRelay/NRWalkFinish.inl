// Shared by direct decks, fused corridors, and imported pedestrian ribbons.
// Measure both ends in world units. Adjacent spans reuse their common edge
// exactly, including the kerb seam and the tactile course on tapered walks.
inline double BedWidth(double W){
    const double Blend=FMath::Clamp((W-186.)/36.,0.,1.);
    return FMath::Clamp(W*.285,62.,94.)*Blend;
}
inline void WalkFinish(FNRMeshData& D,FVector A,FVector B,FVector C,FVector E,
                       int32 Side,double U0,double U1,double W,bool Guided,bool HasVerge=true){
    const FVector T=(B-A).GetSafeNormal();
    const FVector N=FVector::CrossProduct(T,E-A).GetSafeNormal()*double(Side);
    const double WA=FVector::Dist2D(A,E),WB=FVector::Dist2D(B,C);
    if(N.Z<.60||W<25.||((C-E)|T)<.1||WA<.01||WB<.01)return;
    const double CenterA=(WA+(HasVerge?BedWidth(WA):0.))*.5;
    const double CenterB=(WB+(HasVerge?BedWidth(WB):0.))*.5;
    const auto Emit=[&](double A0,double A1,double B0,double B1,float Kind,FLinearColor Color){
        const int32 K=D.V.Num();
        Color.A=Kind;
        const FVector P=FMath::Lerp(A,E,A0/WA),Q=FMath::Lerp(B,C,B0/WB);
        const FVector R=FMath::Lerp(B,C,B1/WB),S=FMath::Lerp(A,E,A1/WA);
        D.Vertex(P,N,{U0,(A0-CenterA)*.01},Color,T);
        D.Vertex(Q,N,{U1,(B0-CenterB)*.01},Color,T);
        D.Vertex(R,N,{U1,(B1-CenterB)*.01},Color,T);
        D.Vertex(S,N,{U0,(A1-CenterA)*.01},Color,T);
        if(Side>0)D.I.Append({K,K+2,K+1,K,K+3,K+2});
        else D.I.Append({K,K+1,K+2,K,K+2,K+3});
    };
    const double KA=HasVerge?FMath::Min(15.,WA*.12):0.;
    const double KB=HasVerge?FMath::Min(15.,WB*.12):0.;
    if(HasVerge)Emit(0.,KA,0.,KB,.516f,FLinearColor(.29f,.285f,.27f));
    Emit(KA,WA,KB,WB,Guided&&W>=90.?.65f:.612f,FLinearColor(.27f,.273f,.274f));
}
