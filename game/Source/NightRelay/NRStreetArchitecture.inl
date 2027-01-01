// Inside FParts::Side. Structural bays are shared with the actual windows.
// Keep public street space clear below the canopy and leave retail bays alone.
if(!MappedSign&&Office&&Clear>=535.&&W>380.){
    const auto Mullion=Blend(Trim,Color(0x94a6af),.38f);
    const auto Shadow=Blend(Slate,H.Slates,.36f)*.62f;
    const bool Tall=Levels>=6;
    const bool Blades=(Plan.Accent%3)!=0&&Bays>=3;
    const double Below=FMath::Min(Storey-9.,318.);
    const double End=FMath::Min(Clear-10.,Cover+Storey*(Tall?5.:1.));
    const int32 Stride=Bays>12?3:(Plan.Seed&4u)?2:1;
    if(Blades&&End>Below+120.){
        const double Depth=Close&&Front?33.:21.;
        for(int32 K=Stride;K<Bays;K+=Stride){
            const double U=Bay*K;
            Box(U-4.,U+4.,Below,End,2.2,Depth,Mullion);
            Plate(U-4.,U-1.,Below,End,Depth+.36,Shadow);
        }
    }
    if(Front&&Storey>=274.&&Door>=0&&Bay>133.){
        const double C=(Door+.5)*Bay,Half=FMath::Min(235.,Bay*(Tall?1.13:.80));
        const double L=FMath::Max(9.,C-Half),R=FMath::Min(W-9.,C+Half);
        const double V=FMath::Min(Storey-23.,Tall?285.:259.);
        const double Depth=Tall?112.:84.;
        Box(L,R,V-15.,V,1.,Depth,Shadow);
        Box(L-2.,R+2.,V,V+6.,1.,Depth+3.,Mullion);
        Face(Metal,P(L+7.,V-15.5,8.),P(R-7.,V-15.5,8.),P(R-7.,V-15.5,Depth-6.),P(L+7.,V-15.5,Depth-6.),Warm*.64f,Id);
        for(int32 S:{-1,1}){
            const double U=C+S*FMath::Min(37.,(R-L)*.18);
            if(Close){
                Box(U-1.75,U+1.75,73.,149.,6.,16.,Mullion);
                Box(U-3.,U+3.,73.,77.,14.,17.,Warm);
                Box(U-3.,U+3.,145.,149.,14.,17.,Warm);
                const double At=C+S*FMath::Min(C-L,R-C)*.63;
                Face(Signs,P(At-9.,V-16.,Depth*.48),P(At+9.,V-16.,Depth*.48),P(At+9.,V-16.,Depth*.61),
                    P(At-9.,V-16.,Depth*.61),Warm,{513.,2.},true);
            }
        }
        if(Close)Light(C,V-24.,Depth*.65,Color(0xffe8c3),471.f);
    }
}
if(!MappedSign&&!Office&&Close&&!Front&&W>354.&&Storey>230.&&Bays>1){
    // Stacked service risers and a meter box occupy the outer reveal.
    // They never straddle a window or a mapped entrance.
    const double Space=FMath::Min(61.,Bay*(Style==1?.14:Style==3?.225:.18)-9.);
    if(Space>=26.){
        const double U=(Seed&1u)?W-Space*.56:Space*.56;
        Box(U-10.,U+10.,65.,109.,3.,17.,Blend(Frame,Color(0xa7aca9),.65f));
        Plate(U-7.,U+7.,92.,103.,17.6,Slate);
        Plate(U-6.,U+6.,96.,101.,18.,Color(0x889892));
        for(int S:{-1,1})Box(U+S*5.-1.5,U+S*5.+1.5,10.,65.,4.,10.,Frame);
        Box(U-2.,U+2.,109.,FMath::Min(Top-18.,Storey*2.1),4.,10.,Frame);
    }
}
if(!MappedSign&&Door>=0&&Pitched&&Close&&Front&&Plan.Kind==1&&Bays>=2&&Storey>242.){
    const double C=Bay*(Door+.5);
    const double Side=Door==0?1.:-1.;
    const double At=C+Side*(FMath::Min(112.,Bay-28.)*.5+14.);
    if(At>13.&&At<W-13.&&Bay>179.){
        Box(At-8.,At+8.,112.,145.,2.,10.,Trim);
        Plate(At-6.,At+6.,127.,141.,10.3,Slate);
        Plate(At-3.,At+3.,117.,122.,10.5,Warm);
        for(int32 K=0;K<4;++K)Plate(At-4.,At+4.,129.+K*2.,130.+K*2.,10.8,Frame);
    }
}

