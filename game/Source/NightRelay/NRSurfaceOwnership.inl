// One depth owner per physical sheet. All dimensions are local cm. The
// intersection, not the two source bounding boxes, determines relative grade.
#include "NRPavementCut.h"
namespace NRSheet {
using namespace NRPavementCut;
using FIndex=NRStreets::FPavement;
using FFace=FIndex::FTriangle;
inline double Level(const FVector& A,const FVector& B,const FVector& C,double Det,NRPavementCut::Point Q){
    return A.Z+((Q.x-A.X)*(C.Y-A.Y)-(Q.y-A.Y)*(C.X-A.X))*(B.Z-A.Z)/Det+
          ((B.X-A.X)*(Q.y-A.Y)-(B.Y-A.Y)*(Q.x-A.X))*(C.Z-A.Z)/Det;
}
inline bool SameLayer(const FVector& A,const FVector& B,const FVector& C,double Det,const FFace& Old,
                      const Triangle& Src,const Triangle& Mask,double Limit,Polygon* Band=nullptr){
    if(FMath::Min3(A.Z,B.Z,C.Z)>FMath::Max3(Old.A.Z,Old.B.Z,Old.C.Z)+Limit||
       FMath::Max3(A.Z,B.Z,C.Z)<FMath::Min3(Old.A.Z,Old.B.Z,Old.C.Z)-Limit||
       FMath::Abs(Det)<.02||FMath::Abs(Old.Det)<.02||!overlaps(Src,Mask))return false;
    TArray<NRPavementCut::Point,TInlineAllocator<9>> Current,Next;
    for(NRPavementCut::Point V:Src)Current.Add(V);
    const double Sign=Old.Det>0.?1.:-1.;
    for(int32 I=0;I<3&&Current.Num()>=3;I++){
        const auto P=Mask[I],Q=Mask[(I+1)%3];
        auto S=Current.Last();double DS=Sign*side(P,Q,S);
        Next.Reset();
        for(const auto X:Current){
            const double DX=Sign*side(P,Q,X);
            if((DX<0.)!=(DS<0.)){
                const double T=DS/(DS-DX);
                Next.Add(NRPavementCut::Point{S.x+(X.x-S.x)*T,S.y+(X.y-S.y)*T});
            }
            if(DX>=0.)Next.Add(X);
            S=X;DS=DX;
        }
        Swap(Current,Next);
    }
    if(Current.Num()<3)return false;
    auto Delta=[&](NRPavementCut::Point P){
        return Level(A,B,C,Det,P)-Level(Old.A,Old.B,Old.C,Old.Det,P);
    };
    double MinDz=Delta(Current[0]),MaxDz=MinDz;
    for(const auto P:Current){
        const double Dz=Delta(P);MinDz=FMath::Min(MinDz,Dz);MaxDz=FMath::Max(MaxDz,Dz);
    }
    if(MinDz>=-Limit&&MaxDz<=Limit)return true;
    if(!Band)return false;
    // Height difference between two grade planes is affine. Keep only the
    // near-coplanar band, so a change of camber can never erase an overpass.
    const double Near=FMath::Min(Limit,2.4);
    if(MinDz>=Near||MaxDz<=-Near)return false;
    for(const double Dir:{-1.,1.}){
        auto P=Current.Last();double D=Near-Dir*Delta(P);Next.Reset();
        for(const auto Q:Current){
            const double E=Near-Dir*Delta(Q);
            if((D<0.)!=(E<0.)){
                const double T=D/(D-E);
                Next.Add(NRPavementCut::Point{P.x+(Q.x-P.x)*T,P.y+(Q.y-P.y)*T});
            }
            if(E>=0.)Next.Add(Q);
            P=Q;D=E;
        }
        Swap(Current,Next);
        if(Current.Num()<3)return false;
    }
    for(const auto P:Current)append(*Band,P);
    finish(*Band);
    return Band->size()>=3&&FMath::Abs(twiceArea(*Band))>.04;
}
// Preserve complete texture/colour channels and winding on split faces.
// Vertical kerbs, separate storeys, guard rails and the underface are not
// flattened into the running surface. Earlier geometry has stable priority.
inline void Resolve(FNRMeshData& M,FIndex& Index,double Tolerance,bool Record=true){
    if(M.I.IsEmpty()||M.V.Num()!=M.N.Num()||M.V.Num()!=M.UV.Num()||
       M.V.Num()!=M.C.Num()||M.V.Num()!=M.T.Num())return;
    const bool Aux=M.Aux.Num()==M.V.Num();
    TArray<int32> Result;Result.Reserve(M.I.Num());
    for(int32 K=0;K+2<M.I.Num();K+=3){
        const int32 A=M.I[K],B=M.I[K+1],C=M.I[K+2];
        if(!M.V.IsValidIndex(A)||!M.V.IsValidIndex(B)||!M.V.IsValidIndex(C))continue;
        const FVector P=M.V[A],Q=M.V[B],R=M.V[C];
        const FVector Axis=FVector::CrossProduct(Q-P,R-P);
        const double Det=Axis.Z;
        if(FMath::Abs(Det)<.08||Det*Det<Axis.SizeSquared()*.53||M.N[A].Z+M.N[B].Z+M.N[C].Z<1.4){
            Result.Append({A,B,C});continue;
        }
        const Triangle Src{{{P.X,P.Y},{Q.X,Q.Y},{R.X,R.Y}}};
        const FVector2D Lo(P.ComponentMin(Q).ComponentMin(R)),Hi(P.ComponentMax(Q).ComponentMax(R));
        Pieces Remaining;
        bool Cut=false;
        Index.Visit(Lo,Hi,[&](const FFace& Old){
            if(Cut&&Remaining.empty())return;
            const Triangle Clip{{{Old.A.X,Old.A.Y},{Old.B.X,Old.B.Y},{Old.C.X,Old.C.Y}}};
            Polygon Band;
            if(!SameLayer(P,Q,R,Det,Old,Src,Clip,Tolerance,&Band))return;
            if(!Cut){Remaining.emplace_back(Src.begin(),Src.end());Cut=true;}
            if(Band.empty())subtract(Remaining,Clip);else subtractShape(Remaining,Band);
        });
        if(Record&&!Cut)Index.Add(P,Q,R,FVector2D::ZeroVector,0.);
        if(!Cut){Result.Append({A,B,C});continue;}
        for(const auto& Loop:Remaining){
            if(Loop.size()<3)continue;
            const int32 Start=M.V.Num();
            for(const auto X:Loop){
                const double U=side(Src[0],X,Src[2])/Det,V=side(Src[0],Src[1],X)/Det;
                const auto Interpolate=[&](const auto& Field){return Field[A]+(Field[B]-Field[A])*U+(Field[C]-Field[A])*V;};
                const FVector Position=Interpolate(M.V),Normal=Interpolate(M.N).GetSafeNormal();
                const FVector2D UV=Interpolate(M.UV);
                const FLinearColor Dye=M.C[A]+(M.C[B]-M.C[A])*float(U)+(M.C[C]-M.C[A])*float(V);
                const auto Tangent=M.T[A];
                if(Aux){const FVector2D Extra=Interpolate(M.Aux);M.Aux.Add(Extra);}
                M.Vertex(Position,Normal,UV,Dye,Tangent.TangentX);
                M.T.Last().bFlipTangentY=Tangent.bFlipTangentY;
            }
            for(int32 I=Start+2;I<M.V.Num();++I){
                const double Area=FVector::CrossProduct(M.V[I-1]-M.V[Start],M.V[I]-M.V[Start]).Z;
                if(FMath::Abs(Area)>.04){
                    Result.Append({Start,I-1,I});
                    if(Record)Index.Add(M.V[Start],M.V[I-1],M.V[I],FVector2D::ZeroVector,0.);
                }
            }
        }
    }
    M.I=MoveTemp(Result);
}
inline void Resolve(FNRMeshData& M,double Tolerance){
    FIndex Plane;Resolve(M,Plane,Tolerance);
}
}
