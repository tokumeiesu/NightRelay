// Separate the lip, deep hood and lens; reflect ambient light without
// inventing a live phase or authorising traffic to cross.
auto Lens=[&](FVector Center,FVector Normal,double Radius,FLinearColor Tint,double Brim){
    const auto X=FVector::CrossProduct(Up,Normal);
    const FLinearColor Rubber(.012f,.015f,.018f),Cap(.044f,.049f,.053f);
    Plate(Center,X,16,Radius*2.18,Radius*2.18,0.,Rubber);
    const auto P=Center+Normal*.85;
    auto Rim=[&](int J){
        const double R=UE_DOUBLE_PI*J/8.;
        return X*FMath::Cos(R)+Up*FMath::Sin(R);
    };
    for(int J=0;J<16;++J){
        const auto A=Rim(J),B=Rim(J+1);
        const auto U=P+A*Radius,V=P+B*Radius;
        const auto Peak=P+Normal*1.9;
        const float Light=float(.72+.18*(A.Z+B.Z)*.5);
        NRRoadRuntime::Panel(EnamelFaces,Peak,U,V,V,Tint*Light);
        if(J<8){
            const auto A0=Center+A*(Radius*1.1),A1=Center+B*(Radius*1.1);
            const auto B0=A0+Normal*(Brim*(.36+.64*A.Z));
            const auto B1=A1+Normal*(Brim*(.36+.64*B.Z));
            Quad(A0,A1,B1,B0,Cap);Quad(A0,B0,B1,A1,Rubber);
        }
    }
};
auto ClampRing=[&](FVector Base,double Radius,double H){
    Pipe(Base+Up*H,Base+Up*(H+4.),Radius+1.1,Steel);
};
