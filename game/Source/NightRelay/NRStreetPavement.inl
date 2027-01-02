// Shared triangle index for paint, grooved rails, stops and contact queries.
// Input is final pavement only. Never index trim, rail heads or deck undersides.
#pragma once
namespace NRStreets {
struct FPavement {
    struct FTriangle { FVector A,B,C; double Det; FIntPoint First; int32 Source=INDEX_NONE; };
    // Only the nearby, transient marking pass needs texture interpolation.
    // Do not retain a pointer to a streamed mesh past its publication.
    struct FPavingCorner {
        FVector2f UV,Verge;
        FColor Road;
    };
    struct FPavingFace {FPavingCorner A,B,C;};
    TArray<FPavingFace> Finishes;
    template<class V> void RememberFinish(const V& A,const V& B,const V& C){
        if(Faces.IsEmpty()||Finishes.Num()>=180000)return;
        auto Corner=[](const V& Vertex)->FPavingCorner{
            return {FVector2f(Vertex.UV0),FVector2f(Vertex.UV1),Vertex.Color};
        };
        Faces.Last().Source=Finishes.Add({Corner(A),Corner(B),Corner(C)});
    }
    static bool Safe(FVector2D P){return FMath::Abs(P.X)<1.e8&&FMath::Abs(P.Y)<1.e8;}
    TArray<FTriangle> Faces;
    TMap<FIntPoint,TArray<int32>> Bins;
    static FIntPoint Key(const FVector2D& P){
        return FIntPoint(FMath::FloorToInt(P.X/800.),FMath::FloorToInt(P.Y/800.));
    }
    static double Cross(FVector2D A,FVector2D B){return A.X*B.Y-A.Y*B.X;}
    void Add(const FVector& A,const FVector& B,const FVector& C,const FVector2D& Center,double Range){
        if(!Safe(FVector2D(A))||!Safe(FVector2D(B))||!Safe(FVector2D(C))||
           A.ContainsNaN()||B.ContainsNaN()||C.ContainsNaN())return;
        FBox2D Box(ForceInit);Box+=FVector2D(A);Box+=FVector2D(B);Box+=FVector2D(C);
        if(Range>0. && !Box.ExpandBy(Range).IsInsideOrOn(Center))return;
        const double K=Cross(FVector2D(B-A),FVector2D(C-A));
        if(FMath::Abs(K)<.02)return;
        const auto L=Key(Box.Min),H=Key(Box.Max);
        // A bad inter-tile edge must not allocate its entire bounding box.
        if(int64(H.X-L.X+1)*(H.Y-L.Y+1)>4096)return;
        const int32 Index=Faces.Add({A,B,C,K,L});
        for(int32 X=L.X;X<=H.X;++X)for(int32 Y=L.Y;Y<=H.Y;++Y)
            Bins.FindOrAdd(FIntPoint(X,Y)).Add(Index);
    }
    // Visit a bounded face once, in the first cell common to both boxes.
    // A crossing often straddles several cells. No full mesh walk or seen set.
    template<class F> void Visit(FVector2D Lo,FVector2D Hi,const F& Fn) const {
        if(!Safe(Lo)||!Safe(Hi))return;
        const auto L=Key(Lo),H=Key(Hi);
        if(int64(H.X-L.X+1)*(H.Y-L.Y+1)>16384)return;
        for(int32 X=L.X;X<=H.X;++X)for(int32 Y=L.Y;Y<=H.Y;++Y){
            const auto* List=Bins.Find(FIntPoint(X,Y));
            if(!List)continue;
            for(const int32 I:*List){
                const auto& T=Faces[I];
                if(X!=FMath::Max(T.First.X,L.X)||Y!=FMath::Max(T.First.Y,L.Y))continue;
                if(FMath::Max3(T.A.X,T.B.X,T.C.X)<=Lo.X||FMath::Min3(T.A.X,T.B.X,T.C.X)>=Hi.X||
                   FMath::Max3(T.A.Y,T.B.Y,T.C.Y)<=Lo.Y||FMath::Min3(T.A.Y,T.B.Y,T.C.Y)>=Hi.Y)continue;
                Fn(T);
            }
        }
    }
    // Highest surface when several coplanar approaches overlap. For a
    // point on the verge return the closest point on the mesh boundary.
    bool Sample(const FVector2D& P,double Margin,double& Height,double& Gap,bool Lowest=false,double Expected=0.,double MaxDz=-1.)const{
        if(!Safe(P)||!(Margin>=0.&&Margin<=32000.))return false;
        const auto L=Key(P-FVector2D(Margin,Margin)),H=Key(P+FVector2D(Margin,Margin));
        Gap=Margin+.001;Height=-1.e12;
        for(int32 X=L.X;X<=H.X;++X)for(int32 Y=L.Y;Y<=H.Y;++Y){
            const auto* List=Bins.Find(FIntPoint(X,Y));if(!List)continue;
            for(const int32 K:*List){
                const auto& R=Faces[K];
                const FVector2D Delta=P-FVector2D(R.A);
                const double S=Cross(Delta,FVector2D(R.C-R.A))/R.Det;
                const double T=Cross(FVector2D(R.B-R.A),Delta)/R.Det;
                if(S>=-1.e-6&&T>=-1.e-6&&S+T<=1.000001){
                    const double Z=R.A.Z+(R.B.Z-R.A.Z)*S+(R.C.Z-R.A.Z)*T;
                    if(MaxDz>=0.){
                        if(FMath::Abs(Expected-Z)>MaxDz)continue;
                        if(Gap>0.||FMath::Abs(Expected-Z)<FMath::Abs(Expected-Height))Height=Z;
                        Gap=0.;continue;
                    }
                    Height=Gap<=0.?(Lowest?FMath::Min(Height,Z):FMath::Max(Height,Z)):Z;Gap=0.;continue;
                }
                if(!Margin||Gap<=0.)continue;
                auto Edge=[&](const FVector& A,const FVector& B){
                    const FVector2D Axis(B-A);
                    const double U=FMath::Clamp(((P-FVector2D(A))|Axis)/FMath::Max(.01,Axis.SizeSquared()),0.,1.);
                    const auto Q=FMath::Lerp(A,B,U);
                    const double D=(FVector2D(Q)-P).SizeSquared();
                    if(MaxDz>=0.&&FMath::Abs(Q.Z-Expected)>MaxDz)return;
                    if(D<Gap*Gap||(MaxDz>=0.&&FMath::IsNearlyEqual(D,Gap*Gap,.0001)&&
                       FMath::Abs(Q.Z-Expected)<FMath::Abs(Height-Expected))){Gap=FMath::Sqrt(D);Height=Q.Z;}
                };
                Edge(R.A,R.B);Edge(R.B,R.C);Edge(R.C,R.A);
            }
        }
        return Gap<=Margin;
    }
    // Select the storey before evaluating the closest verge. Taking the
    // tallest hit first can pull a ground-level curb up to a flyover.
    bool SampleAt(const FVector2D& P,double Expected,double MaxDz,double Margin,double& Z,double& Gap)const{
        return FMath::IsFinite(Expected)&&MaxDz>=0.&&Sample(P,Margin,Z,Gap,false,Expected,MaxDz);
    }
};
} // namespace NRStreets
