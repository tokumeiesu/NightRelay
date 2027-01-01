// Face-local coordinate system. Artwork and text share the same origin.
// All arrows are drawn from directed-map edges, independent of traffic side.
const FLinearColor Enamel(.009f,.045f,.31f),MotorGreen(.009f,.225f,.093f),
    Porcelain(.84f,.868f,.834f),Anodized(.235f,.255f,.27f),Graphite(.034f,.047f,.057f);
auto Letter=[&](FVector At,FVector Normal,FString Value,double W,double Height,FColor Colour=FColor::White){
    if(Value.IsEmpty())return;
    double Units=0.;
    for(TCHAR Ch:Value)Units+=Ch>127?1.42:.85;
    if(Units>W/6.){
        int32 Max=FMath::Max(2,FMath::FloorToInt(Value.Len()*W/(Units*6.)));
        Value=Value.Left(Max-1)+TEXT("…");Units=Max*1.42;
    }
    TextRows.Add({At,Normal,MoveTemp(Value),float(FMath::Min(Height,W/FMath::Max(1.,Units))),Colour});
};
auto BoardFace=[&](FVector Center,FVector Normal,double W,double H,FLinearColor Ink){
    const auto Left=FVector::CrossProduct(Up,Normal);
    Piece(Center-Normal*5.-Up*(H*.5+3.),Normal,Left,9.,W+6.,H+6.,Anodized);
    auto Surf=[&](double Border,double Bias,FLinearColor Paint){
        const auto A=Center+Normal*Bias-Left*(W*.5-Border)-Up*(H*.5-Border);
        const auto U=Left*(W-2.*Border),V=Up*(H-2.*Border);
        NRRoadRuntime::Panel(EnamelFaces,A,A+U,A+U+V,A+V,Paint);
    };
    Surf(0.,0.,Porcelain);Surf(FMath::Min(3.,H*.042),.55,Ink);
};
auto BoardArrow=[&](FVector C,FVector Normal,FVector Axis,double Run,double Thick,FLinearColor Ink){
    const FVector V=FVector::CrossProduct(Normal,Axis),B=C+Axis*(Run-2.7*Thick);
    const auto U=V*(Thick*.5);
    NRRoadRuntime::Panel(EnamelFaces,C-U,B-U,B+U,C+U,Ink);
    const auto Pt=C+Axis*Run;
    NRRoadRuntime::Panel(EnamelFaces,B-V*(Thick*1.64),Pt,B+V*(Thick*1.64),B+V*(Thick*1.64),Ink);
};
auto Pipe=[&](FVector A,FVector B,double Rad,FLinearColor C){
    const auto Axis=(B-A).GetSafeNormal();
    const auto R=FVector::CrossProduct(Axis,FMath::Abs(Axis.Z)>.86?FVector::ForwardVector:Up).GetSafeNormal();
    const auto V=FVector::CrossProduct(Axis,R);
    auto Rim=[&](int I){return (R*FMath::Cos(PI*I*.25)+V*FMath::Sin(PI*I*.25))*Rad;};
    for(int I=0;I<8;++I){
        const auto X=Rim(I),Y=Rim(I+1);
        Quad(A+X,A+Y,B+Y,B+X,C);
    }
};
