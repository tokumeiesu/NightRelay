// Included inside NRRoadRuntime. Keep the bearing, slab and safety rail
// profiles independent of the running surface and its existing collision.
inline void Capital(FNRMeshData& D,const FVector& Top,const FVector& T,const FVector& S,
                    double R,double H,double Half){
    const double Span=FMath::Max(Half,R+7.);
    const double Seat=FMath::Min(14.,H*.18);
    const FLinearColor PaleCast(.345f,.342f,.322f),Joint(.081f,.089f,.094f,.8f);
    // Split the haunch into three slopes so the shaft flows into the cap.
    const double Spread[]={0.,.14,.53,1.,1.},Lift[]={0.,.38,.61,.73,1.};
    for(const int32 K:{-1,1}){
        const FVector Edge=S*double(K);
        for(int32 I=0;I<4;++I){
            const FVector L=Top+Edge*FMath::Lerp(R,Span,Spread[I])-Up*(H-(H-Seat)*Lift[I]);
            const FVector Q=Top+Edge*FMath::Lerp(R,Span,Spread[I+1])-Up*(H-(H-Seat)*Lift[I+1]);
            const auto W=T*(R+6.);
            Panel(D,L-W,L+W,Q+W,Q-W,I==3?Stone:FLinearColor(.21f,.21f,.201f),K>0);
            for(int32 Face:{-1,1}){
                const auto E=W*double(Face);
                const auto A=L-Edge*FMath::Lerp(R,Span,Spread[I]),B=Q-Edge*FMath::Lerp(R,Span,Spread[I+1]);
                Panel(D,A+E,L+E,Q+E,B+E,PaleCast,K!=Face);
            }
        }
        const auto Block=Top+Edge*(Span*.72)-Up*Seat;
        Beam(D,Block-T*.72*R,Block+T*.72*R,S*(R*.54),Seat,Joint,true);
    }
    const FVector O=Top-Up*Seat;
    Panel(D,O-T*(R+6.)-S*Span,O+T*(R+6.)-S*Span,O+T*(R+6.)+S*Span,O-T*(R+6.)+S*Span,Stone);
}

inline void DeckSoffit(FNRMeshData& D,const FSlice& A,const FSlice& B,double Depth,bool Foot,bool Fast){
    const FVector Down=Up*Depth;
    const FLinearColor Render=Foot?FLinearColor(.111f,.183f,.167f,.8f):FLinearColor(.225f,.218f,.198f);
    Panel(D,A.L-Down,B.L-Down,B.R-Down,A.R-Down,Render,true);
    const double W=FMath::Max(50.,FVector::Dist2D(A.L,A.R));
    for(double U:{.16,.84}){
        const double Offset=(Fast?15.:8.)/W;
        const FVector L=A.At(U)-Down-Up*1.,R=B.At(U)-Down-Up*1.;
        Panel(D,L,R,B.At(U+Offset)-Down-Up*1.,A.At(U+Offset)-Down-Up*1.,Dark,true);
        if(!Fast)continue;
        Panel(D,L-Up*4.,R-Up*4.,B.At(U+Offset*.75)-Down-Up*5.,A.At(U+Offset*.75)-Down-Up*5.,Steel,true);
    }
    if(Fast){
        const auto V=Down+Up*.8;
        Panel(D,A.At(.498)-V,B.At(.498)-V,B.At(.502)-V,A.At(.502)-V,Dark,true);
    }
}

// W-profile folded galvanised sheet with continuous metre-based UVs per span.
inline void FlutedRail(FNRMeshData& D,const FVector& P,const FVector& Q,const FVector& Right,int32 Side,double Standoff){
    const FVector N=Right*double(-Side);
    const double FoldDepth[]={0.,5.,5.,1.,5.,5.,0.};
    const double Lift[]={.5,5.,9.,14.,19.,23.,28.};
    const FLinearColor Roll(.46f,.48f,.475f,.8f);
    for(int32 I=0;I<6;++I){
        const auto A=N*(Standoff+FoldDepth[I])+Up*Lift[I];
        const auto B=N*(Standoff+FoldDepth[I+1])+Up*Lift[I+1];
        Panel(D,P+A,Q+A,Q+B,P+B,(I==1||I==4)?Roll:Steel,Side<0);
    }
}

inline void Stud(FNRMeshData& D,const FVector& Origin,const FVector& Axis,const FVector& Lateral,double R){
    // Shared perimeter vertices keep ten-sided delineators lightweight.
    for(int32 Side:{-1,1}){
        const FVector Forward=Axis*double(Side);
        const FVector Center=Origin+Forward*2.;
        const int32 Start=D.V.Num();
        for(int32 J=0;J<10;++J){
            const double Angle=UE_DOUBLE_PI*.2*J;
            const double X=FMath::Cos(Angle),Y=FMath::Sin(Angle);
            D.Vertex(Center+(Lateral*X+Up*Y)*R,Forward,{X*.055,Y*.055},Side>0?Amber:Pale,Lateral);
        }
        for(int32 I=2;I<10;++I){
            if(Side>0)D.I.Append({Start,Start+I,Start+I-1});
            else D.I.Append({Start,Start+I-1,Start+I});
        }
    }
}
