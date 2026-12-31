// A short run uses one compact section with continuous normals. Its silhouette
// and the tips along the crown vary in local coordinates, never with the camera.
inline void ClippedHedge(FNRMeshData& D,FVector A,FVector B,double Half,double H,uint32 Seed,bool Near){
    const auto F=(B-A).GetSafeNormal2D(),R=FVector::CrossProduct(Up,F);
    const int32 Start=D.V.Num();
    constexpr int32 Columns=8;
    const double U=FVector::Dist2D(A,B);
    const double Y[Columns]={-.70,-.96,-1.,-.72,.64,.98,.94,.70};
    const double Z[Columns]={.045,.22,.70,.952,.974,.75,.23,.045};
    const double Tone[Columns]={.41,.67,.92,1.15,1.22,.98,.68,.45};
    const double Light=.89+double(Seed%239u)*.00084;
    const auto Dye=[&](double V){return FLinearColor(.061f*V,.134f*V,.031f*V,.4f);};
    const int32 Count=Near?3:1;
    for(int32 Pass=0;Pass<=Count;++Pass){
        const double Alpha=double(Pass)/Count;
        const auto Mid=FMath::Lerp(A,B,Alpha);
        const uint32 Hash=HashCombineFast(Seed,uint32(Pass));
        const double Rise=Pass==0||Pass==Count?1.:.96+double(Hash%89)*.001;
        const double Grow=Pass==0||Pass==Count?1.:.925+double((Hash/113u)%151)*.001;
        for(int32 I=0;I<Columns;++I){
            const int32 L=FMath::Max(0,I-1),J=FMath::Min(I+1,Columns-1);
            const auto N=(Up*((Y[J]-Y[L])*Half)-R*((Z[J]-Z[L])*H)).GetSafeNormal();
            const auto Point=Mid+R*(Y[I]*Half*Grow)+Up*(Z[I]*H*Rise);
            D.Vertex(Point,N,{Alpha*U*.01,I*.009*(Half+.42*H)},Dye(Tone[I]*Light),F);
            if(Pass&&I){
                const int32 K=Start+(Pass-1)*Columns+I-1;
                D.I.Append({K,K+1+Columns,K+Columns,K,K+1,K+1+Columns});
            }
        }
    }
    const int32 End=Start+Count*Columns;
    for(int32 I=1;I+1<Columns;++I){
        D.I.Append({Start,Start+I+1,Start+I,End,End+I,End+I+1});
    }
    if(!Near||H<29.)return;
    // Small sprays catch grazing light without a translucent foliage pass.
    for(int32 I=0;I<9;++I){
        const uint32 Hash=HashCombineFast(Seed^0xa6df0123u,uint32(I));
        const double X=(I+.15+double(Hash%68)*.01)/9.;
        const double Side=(Hash&256u)?1.:-1.;
        const double Ext=.16+double((Hash>>12)%55)*.01;
        const auto Tip=FMath::Lerp(A,B,X)+R*(Side*Half*Ext)+Up*(H*.979);
        const auto W=F*(2.9+double(Hash%4));
        const auto Tilt=R*(Side*4.2)+Up*(3.6+double((Hash/31u)%63)*.074);
        Panel(D,Tip-W-Up*3.,Tip+W-Up*3.,Tip+W*.16+Tilt,Tip-W*.42+Tilt,Dye(1.27*Light),Side<0.);
    }
}

// Horizontal courses use the same UV datum for every adjoining section.
// A trace interrupted by a real entrance still keeps its brick bond.
inline void CoursedWall(FNRMeshData& D,FVector A,FVector B,FVector W,double H,double U0,FLinearColor C){
    const FVector T=(B-A).GetSafeNormal();
    const double U1=U0+FVector::Dist2D(A,B)*.01;
    const auto Lift=Up*H;
    for(double Side:{-1.,1.}){
        const FVector N=W.GetSafeNormal()*Side;
        const FVector P=A+W*Side,Q=B+W*Side;
        const int32 K=D.V.Num();
        D.Vertex(P,N,{U0,0.},C,T);D.Vertex(Q,N,{U1,0.},C,T);
        D.Vertex(Q+Lift,N,{U1,H*.01},C,T);D.Vertex(P+Lift,N,{U0,H*.01},C,T);
        if(Side>0.)D.I.Append({K,K+1,K+2,K,K+2,K+3});
        else D.I.Append({K,K+2,K+1,K,K+3,K+2});
    }
    Panel(D,A-W+Lift,B-W+Lift,B+W+Lift,A+W+Lift,C);
    Panel(D,A-W,A+W,A+W+Lift,A-W+Lift,C,true);
    Panel(D,B-W,B+W,B+W+Lift,B-W+Lift,C);
}

inline void BoundaryRail(FNRMeshData& D,FNRMeshData& Wire,FVector A,FVector B,double H,
                         bool Timber,bool Mesh,bool Near,bool CloseEnd){
    const auto F=(B-A).GetSafeNormal2D(),R=FVector::CrossProduct(Up,F);
    const double Length=FVector::Dist2D(A,B);
    const double Base=FMath::Min(.2*H,Timber?11.:Mesh?7.:19.);
    const FLinearColor Wood(.197f,.114f,.057f,.2f);
    const FLinearColor Coat=Timber?Wood:Mesh?FLinearColor(.095f,.145f,.13f,.8f):Powder;
    if(!Mesh)Beam(D,A,B,R*7.,Base,Granite,true);
    const auto Upright=[&](FVector P){
        if(Timber)Beam(D,P-F*4.4,P+F*4.4,R*4.4,H+3.,Wood,true);
        else{
            Post(D,P,Mesh?2.6:3.2,H+3.,.97,Coat,6);
            if(Near)Post(D,P+Up*(H+3.),3.42,1.8,.82,Alloy,6);
        }
    };
    Upright(A);if(CloseEnd)Upright(B);
    const double Bottom=Base+3.,Top=H-3.;
    for(double Z:{Bottom,Top}){
        const auto Offset=Up*Z+(Timber?R*2.5:FVector::ZeroVector);
        Beam(D,A+Offset,B+Offset,R*(Timber?2.:1.55),Timber?4.:2.9,Coat);
    }
    if(Mesh){
        if(Wire.V.Num()<31000)Panel(Wire,A+Up*Bottom,B+Up*Bottom,B+Up*Top,A+Up*Top,Coat);
        return;
    }
    if(Timber){
        if(!Near){CoursedWall(D,A+Up*Bottom,B+Up*Bottom,R*1.62,H-Bottom,0.,Wood);return;}
        const int32 Count=FMath::Clamp(FMath::RoundToInt(Length/14.),1,26);
        const double W=Length/(2.*Count)-.62;
        for(int32 I=0;I<Count;++I){
            const auto P=FMath::Lerp(A,B,(I+.5)/Count)+Up*Bottom;
            const double V=.86+.049*((I*31+9)%6);
            const FLinearColor Shade(Wood.R*V,Wood.G*V,Wood.B*V,.2f);
            Beam(D,P-F*W,P+F*W,R*1.57,H-Bottom+.4,Shade,true);
        }
    }else{
        const int32 Count=FMath::Clamp(FMath::CeilToInt(Length/(Near?13.7:31.)),2,19);
        for(int32 I=1;I<Count;++I){
            const auto P=FMath::Lerp(A,B,double(I)/Count)+Up*Bottom;
            const auto W=F*(Near?.74:1.35);
            Panel(D,P-W,P+W,P+W+Up*(Top-Bottom),P-W+Up*(Top-Bottom),Coat);
            Panel(D,P-W,P+W,P+W+Up*(Top-Bottom),P-W+Up*(Top-Bottom),Coat,true);
        }
    }
}
