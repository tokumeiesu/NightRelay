// Deck-local markings use the same cross sections as tire contact,
// including the shortened edge at the inside of a curved ramp.
inline void InterchangeFinish(FNRMeshData& D,const FSpan& R,const FSlice& A,const FSlice& B,
                             double T0,double T1){
    const double Width=R.Width*100.;
    const FLinearColor White(.69f,.692f,.628f,.81f),Inset(.102f,.115f,.114f,.79f);
    const double U0=FMath::Lerp(R.U0,R.U1,T0),U1=FMath::Lerp(R.U0,R.U1,T1);
    auto Paint=[&](double X0,double X1,double Left,double Right,double EndLeft,double EndRight,
                   FLinearColor Colour,double Z){
        if(X1-X0<.0001)return;
        const auto At=[&](double X,double T){
            return FMath::Lerp(A.At(FMath::Clamp(T,0.,1.)),B.At(FMath::Clamp(T,0.,1.)),X)+Up*Z;
        };
        Panel(D,At(X0,Left),At(X1,EndLeft),At(X1,EndRight),At(X0,Right),Colour);
    };
    // A lane count is carried only by a matching mapped carriageway.
    if(R.DeckLanes>=2&&Width/R.DeckLanes>=250.&&FMath::Abs(U1-U0)>.01){
        const double Lo=FMath::Min(U0,U1),Hi=FMath::Max(U0,U1);
        const double Period=R.Fast?12.:9.,Dash=Period*.43;
        for(double S=FMath::FloorToDouble(Lo/Period)*Period;S<Hi;S+=Period){
            const double X0=FMath::Clamp((S-U0)/(U1-U0),0.,1.),X1=FMath::Clamp((S+Dash-U0)/(U1-U0),0.,1.);
            for(int I=1;I<R.DeckLanes;++I){
                const double V=double(I)/R.DeckLanes,W=7.2/Width;
                Paint(FMath::Min(X0,X1),FMath::Max(X0,X1),V-W,V+W,V-W,V+W,White,1.05);
            }
        }
    }
    if(!R.GoreSide||R.GoreLength<1.)return;
    const double Start=FMath::Lerp(R.GoreStart,R.GoreEnd,T0),End=FMath::Lerp(R.GoreStart,R.GoreEnd,T1);
    const double Lo=FMath::Max(0.,FMath::Min(Start,End)),Hi=FMath::Min(R.GoreLength,FMath::Max(Start,End));
    if(Hi-Lo<.01)return;
    const double W=FMath::Min(.31,FMath::Max(.08,1.-(FMath::Max(1,int(R.DeckLanes))*287.+60.)/Width));
    const double Border=29./Width;
    auto Band=[&](double At){return Border+W*FMath::Clamp(1.-At/R.GoreLength,0.,1.);};
    auto Span=[&](double U,double V,double X0,double X1,double Y0,double Y1,FLinearColor Colour,double Z){
        double Begin=(U-Start)/(End-Start),Finish=(V-Start)/(End-Start);
        if(Begin>Finish){Swap(Begin,Finish);Swap(X0,Y0);Swap(X1,Y1);}
        if(R.GoreSide>0)Paint(Begin,Finish,1.-X1,1.-X0,1.-Y1,1.-Y0,Colour,Z);
        else Paint(Begin,Finish,X0,X1,Y0,Y1,Colour,Z);
    };
    Span(Lo,Hi,Border,Band(Lo),Border,Band(Hi),Inset,1.24);
    Span(Lo,Hi,Band(Lo),Band(Lo)+14./Width,Band(Hi),Band(Hi)+14./Width,White,1.77);
    Span(Lo,Hi,Border-11./Width,Border,Border-11./Width,Border,White,1.72);
    // Diagonals are clipped at every streamed cross section. A stripe
    // spanning two map ways has the same phase on either side of the seam.
    for(double X=FMath::FloorToDouble(Lo/2.25)*2.25;X<Hi;X+=2.25){
        const double Head=FMath::Max(Lo,X),Tail=FMath::Min(Hi,X+1.55);
        if(Tail<=Head)continue;
        auto Offset=[&](double S,double Delta){return Border+(Band(S)-Border)*FMath::Clamp((S-X+Delta)/1.55,0.,1.);};
        Span(Head,Tail,Offset(Head,-.25),Offset(Head,.25),Offset(Tail,-.25),Offset(Tail,.25),White,1.64);
    }
}

inline void BoxGirders(FNRMeshData& D,const FSlice& A,const FSlice& B,double Depth){
    const FLinearColor Cast(.243f,.258f,.25f),Web(.124f,.198f,.174f,.8f),
        Flange(.216f,.297f,.251f,.8f),Shade(.068f,.082f,.088f);
    Panel(D,A.L-Up*21.,B.L-Up*21.,B.R-Up*21.,A.R-Up*21.,Cast,true);
    const double Width=FVector::Dist2D(A.L,A.R);
    const int Count=Width>830.?2:1;
    for(int I=0;I<Count;++I){
        const double Mid=(I+.5)/Count,Top=.356/Count,Base=.296/Count;
        const double X[]={Mid-Top,Mid-Base,Mid+Base,Mid+Top};
        const double Z[]={20.,Depth-5.,Depth-5.,20.};
        for(int J=0;J<3;++J)
            Panel(D,A.At(X[J])-Up*Z[J],B.At(X[J])-Up*Z[J],B.At(X[J+1])-Up*Z[J+1],
                    A.At(X[J+1])-Up*Z[J+1],J==1?Shade:Web,true);
        for(double K:{-1.,1.}){
            const double F=Mid+Base*K;
            Panel(D,A.At(F-.018)-Up*Depth,B.At(F-.018)-Up*Depth,B.At(F+.018)-Up*Depth,
                    A.At(F+.018)-Up*Depth,Flange,true);
            Panel(D,A.At(F)-Up*Depth,B.At(F)-Up*Depth,B.At(F)-Up*(Depth-5.),A.At(F)-Up*(Depth-5.),Web,K>0.);
        }
    }
}
