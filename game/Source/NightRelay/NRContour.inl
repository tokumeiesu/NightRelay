// Contour operations work in the source UV plane. Shared with the terrain,
// the imagery pass, polygon water, and georeferenced surface overlays.
namespace NRContour {
using FLoop=TArray<FVector2D,TInlineAllocator<12>>;
inline double Cross(const FVector2D& A,const FVector2D& B,const FVector2D& P){
    return (B.X-A.X)*(P.Y-A.Y)-(B.Y-A.Y)*(P.X-A.X);
}
inline void Clip(FLoop& Loop,double A,double B,double C){
    if(Loop.IsEmpty())return;
    FLoop Out;
    auto Prev=Loop.Last();
    double Before=Prev.X*A+Prev.Y*B+C;
    for(const auto& Now:Loop){
        const double After=Now.X*A+Now.Y*B+C;
        if((Before<0.)!=(After<0.)){
            const FVector2D Hit=FMath::Lerp(Prev,Now,Before/(Before-After));
            if(Out.IsEmpty()||!Out.Last().Equals(Hit,1.e-11))Out.Add(Hit);
        }
        if(After>=0.&&(Out.IsEmpty()||!Out.Last().Equals(Now,1.e-11)))Out.Add(Now);
        Prev=Now;Before=After;
    }
    if(Out.Num()>1&&Out[0].Equals(Out.Last(),1.e-11))Out.Pop();
    Loop=MoveTemp(Out);
}
inline bool Intersects(const FLoop& Loop,double L,double T,double R,double B){
    double X=2.,Y=2.,U=-1.,V=-1.;
    for(const auto P:Loop){
        X=FMath::Min(X,P.X);U=FMath::Max(U,P.X);
        Y=FMath::Min(Y,P.Y);V=FMath::Max(V,P.Y);
    }
    return U>L&&V>T&&X<R&&Y<B;
}
inline void Crop(FLoop& Poly,double L,double T,double R,double B){
    Clip(Poly,1.,0.,-L);Clip(Poly,-1.,0.,R);
    Clip(Poly,0.,1.,-T);Clip(Poly,0.,-1.,B);
}
// Split a polygon along the exact diagonals used by the piecewise linear
// height field. A clipped trapezoid and its neighbours then agree at any
// point on their common border, even across island splits and confluences.
template<typename Visitor>
void Tessellate(const NRRiver::Section& S,int32 Divisions,Visitor&& Emit){
    const double H=1./Divisions;
    const auto Index=[&](double T){return FMath::Clamp(FMath::FloorToInt(T*Divisions),0,Divisions-1);};
    for(int32 Y=Index(S.y0);Y<=Index(S.y1);++Y){
        const double V0=FMath::Max(S.y0,Y*H),V1=FMath::Min(S.y1,(Y+1)*H);
        if(V1-V0<1.e-10)continue;
        const double L0=S.left(V0),L1=S.left(V1),R0=S.right(V0),R1=S.right(V1);
        for(int32 X=Index(FMath::Min(L0,L1));X<=Index(FMath::Max(R0,R1));++X){
            FLoop Portion{{L0,V0},{L1,V1},{R1,V1},{R0,V0}};
            Clip(Portion,1.,0.,-X*H);Clip(Portion,-1.,0.,(X+1)*H);
            if(Portion.Num()<3)continue;
            FLoop South=Portion;
            Clip(Portion,-1.,-1.,(X+Y+1)*H);Clip(South,1.,1.,-(X+Y+1)*H);
            for(const auto* Poly:{&Portion,&South})if(Poly->Num()>=3)Emit(*Poly);
        }
    }
}
// A near image is always a subset of the installed surface. Reconstructing
// the old DEM would undo earlier road, bank, ramp and tunnel cuts.
inline bool Photo(FNRMeshData& Out,const FProcMeshSection* Surface,double Left,double Top,double Size){
    if(!Surface||Size<=0.)return false;
    const auto& V=Surface->ProcVertexBuffer;const auto& I=Surface->ProcIndexBuffer;
    const double Right=Left+Size,Bottom=Top+Size;
    TMap<int32,int32> Reuse;
    auto UV=[&](FVector2D P){return (P-FVector2D(Left,Top))/Size;};
    auto Copy=[&](int32 K){
        if(const int32* Found=Reuse.Find(K))return *Found;
        const int32 Id=Out.V.Num();const auto& W=V[K];
        FLinearColor C=FLinearColor::White;C.A=float(W.Color.A)/255.f;
        Out.Vertex(W.Position+FVector(0,0,1.),W.Normal,UV(W.UV0),C,W.Tangent.TangentX);
        Reuse.Add(K,Id);return Id;
    };
    for(int32 K=0;K+2<I.Num();K+=3){
        const int32 A=I[K],B=I[K+1],C=I[K+2];
        if(!V.IsValidIndex(A)||!V.IsValidIndex(B)||!V.IsValidIndex(C))continue;
        const FVector2D P=V[A].UV0,Q=V[B].UV0,R=V[C].UV0;
        if(FMath::Max3(P.X,Q.X,R.X)<=Left||FMath::Max3(P.Y,Q.Y,R.Y)<=Top||
           FMath::Min3(P.X,Q.X,R.X)>=Right||FMath::Min3(P.Y,Q.Y,R.Y)>=Bottom)continue;
        const double Area=Cross(P,Q,R);
        if(FMath::Abs(Area)<1.e-16)continue;
        FLoop Poly{P,Q,R};
        auto Inside=[&](FVector2D D){return D.X>=Left&&D.X<=Right&&D.Y>=Top&&D.Y<=Bottom;};
        if(Inside(P)&&Inside(Q)&&Inside(R)){
            Out.I.Append({Copy(A),Copy(B),Copy(C)});continue;
        }
        Crop(Poly,Left,Top,Right,Bottom);
        if(Poly.Num()<3)continue;
        const int32 First=Out.V.Num();
        for(const auto D:Poly){
            const double a=Cross(Q,R,D)/Area,b=Cross(R,P,D)/Area,c=1.-a-b;
            const auto Pos=V[A].Position*a+V[B].Position*b+V[C].Position*c;
            const auto N=(V[A].Normal*a+V[B].Normal*b+V[C].Normal*c).GetSafeNormal();
            FLinearColor Color=FLinearColor::White;
            Color.A=float((V[A].Color.A*a+V[B].Color.A*b+V[C].Color.A*c)/255.);
            Out.Vertex(Pos+FVector(0,0,1.),N,UV(D),Color,V[A].Tangent.TangentX);
        }
        for(int32 J=2;J<Poly.Num();++J)Out.I.Append({First,First+J-1,First+J});
    }
    return !Out.I.IsEmpty();
}
}
namespace NRContour {
// Split decisions depend only on the shared edge, never on traversal order.
// A neighbour inherits the same sequence of knots even across mesh sections.
template<class EdgeRule,class InteriorRule,class Displace>
void Refine(FNRMeshData& Mesh,EdgeRule&& Edge,InteriorRule&& Interior,Displace&& Height){
    const int32 Original=Mesh.V.Num();
    TMap<FIntPoint,int32> Half;
    TArray<int32> Tris;Tris.Reserve(Mesh.I.Num());
    const bool bAux=Original>0&&Mesh.Aux.Num()==Original;
    auto Middle=[&](int32 A,int32 B)->int32{
        const FIntPoint Key(FMath::Min(A,B),FMath::Max(A,B));
        if(const auto* Known=Half.Find(Key))return *Known;
        const int32 Id=Mesh.V.Num();
        const FVector P=(Mesh.V[A]+Mesh.V[B])*.5;
        const FVector N=(Mesh.N[A]+Mesh.N[B]).GetSafeNormal();
        const FVector2D UV=(Mesh.UV[A]+Mesh.UV[B])*.5;
        const auto C=(Mesh.C[A]+Mesh.C[B])*.5f;
        const FVector T=(Mesh.T[A].TangentX+Mesh.T[B].TangentX).GetSafeNormal();
        Mesh.Vertex(P,N,UV,C,T);
        if(bAux)Mesh.Aux.Add((Mesh.Aux[A]+Mesh.Aux[B])*.5);
        Half.Add(Key,Id);return Id;
    };
    auto Split=[&](auto&& Self,int32 A,int32 B,int32 C,int32 Depth)->void{
        if(Depth>=15){Tris.Append({A,B,C});return;}
        const auto P=Mesh.UV[A],Q=Mesh.UV[B],R=Mesh.UV[C];
        int32 Mask=(Edge(P,Q)?1:0)|(Edge(Q,R)?2:0)|(Edge(R,P)?4:0);
        if(!Mask){
            if(Depth<9&&Interior(P,Q,R)){
                const int32 M=Mesh.V.Num();
                const FVector Pos=(Mesh.V[A]+Mesh.V[B]+Mesh.V[C])/3.;
                const FVector Norm=(Mesh.N[A]+Mesh.N[B]+Mesh.N[C]).GetSafeNormal();
                const auto Color=(Mesh.C[A]+Mesh.C[B]+Mesh.C[C])*(1.f/3.f);
                const FVector T=Mesh.T[A].TangentX;
                Mesh.Vertex(Pos,Norm,(P+Q+R)/3.,Color,T);
                if(bAux)Mesh.Aux.Add((Mesh.Aux[A]+Mesh.Aux[B]+Mesh.Aux[C])/3.);
                Self(Self,A,B,M,Depth+1);Self(Self,B,C,M,Depth+1);Self(Self,C,A,M,Depth+1);
            }else Tris.Append({A,B,C});
            return;
        }
        auto Next=[&](int32 U,int32 V,int32 W){Self(Self,U,V,W,Depth+1);};
        if(Mask==7){
            const int32 X=Middle(A,B),Y=Middle(B,C),Z=Middle(C,A);
            Next(A,X,Z);Next(X,B,Y);Next(Z,Y,C);Next(X,Y,Z);return;
        }
        while(Mask!=1&&Mask!=3){
            const int32 Saved=A;A=B;B=C;C=Saved;
            Mask=(Mask>>1)|((Mask&1)<<2);
        }
        const int32 X=Middle(A,B);
        if(Mask==1){Next(A,X,C);Next(X,B,C);return;}
        const int32 Y=Middle(B,C);Next(X,B,Y);
        if(FVector2D::DistSquared(Mesh.UV[A],Mesh.UV[Y])<FVector2D::DistSquared(Mesh.UV[X],Mesh.UV[C])){
            Next(A,X,Y);Next(A,Y,C);
        }else{Next(A,X,C);Next(X,Y,C);}
    };
    for(int32 I=0;I+2<Mesh.I.Num();I+=3)Split(Split,Mesh.I[I],Mesh.I[I+1],Mesh.I[I+2],0);
    Mesh.I=MoveTemp(Tris);
    TBitArray<> Changed(false,Mesh.V.Num());
    for(int32 I=0;I<Mesh.V.Num();++I){
        const double Z=Height(Mesh.UV[I],Mesh.V[I].Z);
        if(FMath::IsFinite(Z)&&FMath::Abs(Mesh.V[I].Z-Z)>.005){
            Mesh.V[I].Z=Z;Changed[I]=true;
        }
    }
    TMap<int32,FVector> Sum;
    for(int32 K=0;K+2<Mesh.I.Num();K+=3){
        const int32 A=Mesh.I[K],B=Mesh.I[K+1],C=Mesh.I[K+2];
        if(!Changed[A]&&!Changed[B]&&!Changed[C])continue;
        const auto N=FVector::CrossProduct(Mesh.V[C]-Mesh.V[A],Mesh.V[B]-Mesh.V[A]);
        if(N.Z<=1.e-7)continue;
        for(const int32 J:{A,B,C})Sum.FindOrAdd(J,FVector::ZeroVector)+=N;
    }
    for(const auto& Pair:Sum){
        const int32 K=Pair.Key;
        const auto N=Pair.Value.GetSafeNormal();Mesh.N[K]=N;
        Mesh.T[K]=FProcMeshTangent(FVector(0.,N.Z,-N.Y).GetSafeNormal(),false);
    }
}
}
