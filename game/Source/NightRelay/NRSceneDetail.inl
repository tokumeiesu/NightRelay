// Private visual-only detail. Input dimensions are centimetres; no physics or map mutation.
namespace NRSceneDetail
{
    inline bool FinishUV(double Slot, double U, double V, FVector2D& Out)
    {
        if (!std::isfinite(Slot) || Slot<0 || Slot>=2048 || Slot!=std::floor(Slot) ||
            !std::isfinite(U) || !std::isfinite(V) || U<0 || U>1 || V<0 || V>1) return false;
        const int32 I=int32(Slot);
        Out=FVector2D(((I%32)*32+2.5+U*27)/1024., ((I/32)*16+2.5+(1-V)*11)/1024.);
        return true;
    }

    inline bool RPCUV(double Slot,double U,double V,FVector2D& Out)
    {
        if(!std::isfinite(Slot)||Slot<0||Slot>=128||Slot!=std::floor(Slot)||
           !std::isfinite(U)||!std::isfinite(V)||U<0||U>1||V<0||V>1)return false;
        const int32 I=int32(Slot);
        Out=FVector2D(((I%16)*64+2.+60.*U)/1024.,((I/16)*64+2.+60.*(1.-V))/1024.);
        return true;
    }

    constexpr float RPCRoughness[]={.73f,.79f,.85f,.92f};
    inline int32 RPCBand(double Roughness)
    {
        if(!std::isfinite(Roughness)||Roughness<.70||Roughness>.94)return -1;
        return Roughness<.76?0:Roughness<.82?1:Roughness<.885?2:3;
    }

    inline double RPCPanelOffset(double Metres,double U,double V)
    {
        if(!std::isfinite(Metres)||std::abs(Metres)>.8||!(U>0&&U<1&&V>0&&V<1))return 0.;
        return 1600.*Metres*U*(1.-U)*V*(1.-V);
    }

    constexpr int32 RPCDepthCols=8;
    constexpr int32 RPCDepthRows=6;
    constexpr int32 RPCDepthCount=(RPCDepthCols+1)*(RPCDepthRows+1);
    inline bool RPCDepthValid(const double (&Grid)[RPCDepthCount])
    {
        bool HasDetail=false;
        for(int32 Y=0;Y<=RPCDepthRows;++Y)for(int32 X=0;X<=RPCDepthCols;++X){
            const double D=Grid[Y*(RPCDepthCols+1)+X];
            if(!std::isfinite(D)||std::abs(D)>1.2)return false;
            if((!X||!Y||X==RPCDepthCols||Y==RPCDepthRows)&&D!=0.)return false;
            HasDetail|=std::abs(D)>=.23;
        }
        return HasDetail;
    }

    inline double RPCGridOffset(const double (&Grid)[RPCDepthCount],double U,double V)
    {
        if(!(U>0.&&U<1.&&V>0.&&V<1.))return 0.;
        const double S=U*RPCDepthCols,T=V*RPCDepthRows;
        const int32 Col=S<RPCDepthCols?int32(S):RPCDepthCols-1,Row=T<RPCDepthRows?int32(T):RPCDepthRows-1;
        const int32 I=Row*(RPCDepthCols+1)+Col;
        const double F=S-Col,G=T-Row;
        const double A=Grid[I],B=Grid[I+1],C=Grid[I+RPCDepthCols+2],E=Grid[I+RPCDepthCols+1];
        return 100.*(F>=G?(1.-F)*A+(F-G)*B+G*C:(1.-G)*A+(G-F)*E+F*C);
    }

    inline bool RpcSilhouettePoint(double U,double V,double H,double R,double G,double B)
    {
        return U>0.&&U<1.&&V>0.&&V<1.&&H>=0.&&H<=10.&&
            R>=0.&&R<=255.&&G>=0.&&G<=255.&&B>=0.&&B<=255.;
    }

    inline bool RpcSilhouetteTriangle(FNRMeshData& D,const FVector& A,const FVector& B,const FVector& C,
                                      const FLinearColor& X,const FLinearColor& Y,const FLinearColor& Z)
    {
        const FVector N=FVector::CrossProduct(C-A,B-A).GetSafeNormal(),T=(B-A).GetSafeNormal();
        if(N.IsNearlyZero()||T.IsNearlyZero())return false;
        const int32 K=D.V.Num();
        D.Vertex(A,N,FVector2D::ZeroVector,X,T);
        D.Vertex(B,N,FVector2D::ZeroVector,Y,T);
        D.Vertex(C,N,FVector2D::ZeroVector,Z,T);
        D.I.Append({K,K+1,K+2});
        return true;
    }

    inline FLinearColor Shade(FLinearColor C, float Scale)
    {
        C*=Scale; C.A=1.f; return C;
    }
    inline void Quad(FNRMeshData& D, const FVector& A, const FVector& B, const FVector& C,
                     const FVector& E, const FLinearColor& Tint)
    {
        const FVector Edge=(B-A).GetSafeNormal(),N=FVector::CrossProduct(B-A,E-A).GetSafeNormal();
        if(N.IsNearlyZero()||Edge.IsNearlyZero())return;
        const int32 K=D.V.Num();
        for (const FVector& P:{A,B,C,E}) D.Vertex(P,N,FVector2D::ZeroVector,Tint,Edge);
        D.I.Append({K,K+2,K+1,K,K+3,K+2});
    }
    inline void Box(FNRMeshData& D,const FVector& Base,double Width,double Depth,double H,
                    const FLinearColor& Tint)
    {
        const FVector X(Width*.5,0,0),Y(0,Depth*.5,0),Z(0,0,H);
        const FVector Corners[]={Base-X-Y,Base+X-Y,Base+X+Y,Base-X+Y};
        for(int32 I=0;I<4;++I){
            const auto& A=Corners[I];const auto& B=Corners[(I+1)%4];
            Quad(D,A,B,B+Z,A+Z,Shade(Tint,I%2?.71f:.82f));
        }
        Quad(D,Corners[0]+Z,Corners[1]+Z,Corners[2]+Z,Corners[3]+Z,Tint);
    }
    inline void RoofObject(FNRMeshData& D,FVector Base,double Width,double Depth,
                           double H,FLinearColor Tint,bool Close)
    {
        // A measured protrusion is not a labelled HVAC unit. Use a simple stepped cap.
        if(Width<59 || Depth<59 || Width>1201 || Depth>1201 || H<60 || H>450)return;
        if(!Close){Box(D,Base,Width,Depth,H,Tint);return;}
        Box(D,Base,Width*.93,Depth*.93,H-7,Shade(Tint,.91f));
        Box(D,Base+FVector(0,0,H-7),Width,Depth,7,Tint);
    }
    inline void Crown(FNRMeshData& D,FVector Base,double Height,double Radius,
                      FLinearColor Tint,double Phase,bool Close,FNRMeshData* Trunk=nullptr)
    {
        if(Height<200.||Height>4000.||Radius<50.||Radius>550.)return;
        auto& Bark=Trunk?*Trunk:D;
        const FVector Up=FVector::UpVector;
        const double W=FMath::Clamp(Radius*.065,4.,19.);
        const FLinearColor Wood(.079f,.052f,.032f,1.f);
        const double StemHeight=FMath::Clamp(Height*.43,100.,Height*.63);
        const auto Fork=Base+Up*StemHeight;
        auto Branch=[&](FVector Start,FVector End,double R,double T,int32 Count){
            const FVector Axis=(End-Start).GetSafeNormal();
            const FVector U=FVector::CrossProduct(Axis,FVector::RightVector).GetSafeNormal();
            const FVector V=FVector::CrossProduct(Axis,U);
            const int32 K=Bark.V.Num();
            for(int32 J=0;J<=Count;++J){
                const double Angle=double(J)/Count*6.28318530718+Phase;
                const FVector N=U*std::cos(Angle)+V*std::sin(Angle);
                Bark.Vertex(Start+N*R,N,{double(J)/Count,0.},Shade(Wood,.78f),Axis);
                Bark.Vertex(End+N*T,N,{double(J)/Count,1.},Wood,Axis);
                if(J){const int32 S=K+J*2;Bark.I.Append({S-2,S-1,S,S,S-1,S+1});}
            }
        };
        Branch(Base-Up*6.,Fork,W*1.27,W*.72,Close?7:4);
        // Nested masses make a translucent-looking outline without alpha
        // sorting. A continuous sky-facing normal prevents faceted highlights.
        auto Spray=[&](FVector Root,double R,double H,double Rotation,int32 Sides,int32 Rings,float Light){
            const int32 K=D.V.Num();
            for(int32 Y=0;Y<=Rings;++Y){
                const double V=double(Y)/Rings,Theta=(V-.5)*3.141592654;
                for(int32 X=0;X<=Sides;++X){
                    const double U=double(X)/Sides,A=6.28318530718*U+Rotation+.29*Y;
                    const double Noise=std::sin(A*3.+Phase+Y*.74)+.62*std::cos(A*5.-Phase);
                    const double Width=std::cos(Theta)*(1.+.117*Noise);
                    const FVector Radial(std::cos(A),std::sin(A),0.);
                    const FVector Normal=(Radial*Width+Up*(std::sin(Theta)+.21)).GetSafeNormal();
                    const FVector P=Root+Radial*(Width*R)+Up*(H*(std::sin(Theta)+Width*.08*Noise));
                    const float ShadeValue=Light*float(.55+.57*V+.09*Noise);
                    D.Vertex(P,Normal,{U,V},Shade(Tint,ShadeValue),FVector(-Radial.Y,Radial.X,0.));
                    if(X&&Y){const int32 I=K+Y*(Sides+1)+X;D.I.Append({I-Sides-2,I-1,I-Sides-1,I-Sides-1,I-1,I});}
                }
            }
        };
        Spray(Base+Up*(Height*.69),Radius*(Close?.77:1.),Height*.31,Phase,Close?9:6,Close?5:3,.93f);
        if(!Close)return;
        for(int32 I=0;I<8;++I){
            const double Angle=Phase+2.39996323*I;
            const double Level=.48+.045*I;
            const FVector Ray(std::cos(Angle),std::sin(Angle),0.);
            const FVector Bough=Base+Up*(Height*Level)+Ray*(Radius*(I<5?.59:.46));
            if(I<4)Branch(Fork-Up*(W*I),Bough,W*.44,W*.12,4);
            Spray(Bough,Radius*(.37+.075*std::sin(Phase+I)),Height*(.138+.035*std::cos(Angle)),Angle,6,3,.94f+float(I)*.031f);
        }
    }
}
