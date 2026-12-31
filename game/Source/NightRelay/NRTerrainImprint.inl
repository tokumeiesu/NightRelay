// Piecewise planar drape in the DEM's local grid. A road triangle can
// have three good corner heights and still be pierced along a terrain edge.
// Split only where the piecewise height would depart from the pavement.
namespace NRImprint {
using FPoly=TArray<FVector2D,TInlineAllocator<10>>;
inline double Axis(const FVector2D& V,int32 D){return D==0?V.X:D==1?V.Y:V.X+V.Y;}
inline void Clip(FPoly& P,int32 D,double Plane,double Sign){
    if(P.Num()<3){P.Reset();return;}
    FPoly Result;
    auto A=P.Last();double X=Sign*(Axis(A,D)-Plane);
    for(const auto& B:P){
        const double Y=Sign*(Axis(B,D)-Plane);
        if((X<0.&&Y>0.)||(X>0.&&Y<0.))Result.Add(FMath::Lerp(A,B,X/(X-Y)));
        if(Y>=0.)Result.Add(B);
        A=B;X=Y;
    }
    P=MoveTemp(Result);
}
inline void Box(FPoly& P,double L,double T,double Scale){
    Clip(P,0,L,1.);Clip(P,0,L+Scale,-1.);
    Clip(P,1,T,1.);Clip(P,1,T+Scale,-1.);
}
inline double Cross(FVector2D A,FVector2D B){return A.X*B.Y-A.Y*B.X;}
struct FProjected {FVector2D Grid;double Lift;int32 Vertex;};
template<class HeightFn>
void Drape(FNRMeshData& Data,int32 Start,int32 GridN,double Span,
           const NRFormation::FCells& Grades,const HeightFn& Height,const NRFormation::FCells* Transport=nullptr){
    const auto Cell=[&](FIntPoint Key) {
        if (Transport) if (const auto* Finished=Transport->Find(Key)) return Finished;
        return Grades.Find(Key);
    };
    if(GridN<2||Span<=0.||Start<0||Start+2>=Data.I.Num())return;
    const double Step=Span/(GridN-1),Half=Span*.5;
    const int32 End=Data.I.Num();
    const bool Aux=Data.Aux.Num()==Data.V.Num();
    TArray<int32> Indices;Indices.Reserve(End-Start);
    auto ToGrid=[&](const FVector& P){return FVector2D((P.Y+Half)/Step,(Half-P.X)/Step);};
    for(int32 I=Start;I+2<End;I+=3){
        const int32 IA=Data.I[I],IB=Data.I[I+1],IC=Data.I[I+2];
        const auto A=Data.V[IA],B=Data.V[IB],C=Data.V[IC];
        const auto U=ToGrid(A),V=ToGrid(B),W=ToGrid(C);
        const double Det=Cross(V-U,W-U);
        const double L=FMath::Min3(U.X,V.X,W.X),R=FMath::Max3(U.X,V.X,W.X);
        const double T=FMath::Min3(U.Y,V.Y,W.Y),D=FMath::Max3(U.Y,V.Y,W.Y);
        auto Keep=[&](){Indices.Append({IA,IB,IC});};
        // Do not crop a footprint at the outside boundary of a region.
        if(FMath::Abs(Det)*Step*Step<.02||L<0.||T<0.||R>GridN-1||D>GridN-1||
           (R-L+1.)*(D-T+1.)>1024.){Keep();continue;}
        // A triangle wholly inside a single terrain face already has the
        // correct plane. Avoid clipping and extra height samples in this case.
        const int32 BX=FMath::FloorToInt(L),BY=FMath::FloorToInt(T);
        if(R<=BX+1.&&D<=BY+1.){
            const auto* Patch=Cell(FIntPoint(BX,BY));
            const int32 N=Patch?Patch->N:1;
            const double X0=BX+double(FMath::FloorToInt((L-BX)*N))/N;
            const double Y0=BY+double(FMath::FloorToInt((T-BY)*N))/N;
            if(R<=X0+1./N&&D<=Y0+1./N){
                const double Diagonal=X0+Y0+1./N;
                if(FMath::Max3(U.X+U.Y,V.X+V.Y,W.X+W.Y)<=Diagonal||
                   FMath::Min3(U.X+U.Y,V.X+V.Y,W.X+W.Y)>=Diagonal){Keep();continue;}
            }
        }
        const double LiftA=A.Z-Height(FVector2D(A)),LiftB=B.Z-Height(FVector2D(B)),LiftC=C.Z-Height(FVector2D(C));
        TArray<FProjected,TInlineAllocator<24>> Points;
        TArray<int32,TInlineAllocator<60>> Faces;
        Points.Add({U,0.,IA});Points.Add({V,0.,IB});Points.Add({W,0.,IC});
        double Error=0.;
        auto Project=[&](FVector2D XY){
            for(int32 J=0;J<Points.Num();++J)if((Points[J].Grid-XY).SizeSquared()<1.e-17)return J;
            const double FB=Cross(XY-U,W-U)/Det,FC=Cross(V-U,XY-U)/Det,FA=1.-FB-FC;
            const double Z=Height(FVector2D(Half-XY.Y*Step,XY.X*Step-Half))+FA*LiftA+FB*LiftB+FC*LiftC;
            Error=FMath::Max(Error,FMath::Abs(Z-(FA*A.Z+FB*B.Z+FC*C.Z)));
            return Points.Add({XY,Z,INDEX_NONE});
        };
        auto Record=[&](const FPoly& Piece){
            if(Piece.Num()<3)return;
            const int32 Root=Project(Piece[0]);int32 Prior=Project(Piece[1]);
            for(int32 J=2;J<Piece.Num();++J){
                const int32 Next=Project(Piece[J]);
                if(FMath::Abs(Cross(Piece[J-1]-Piece[0],Piece[J]-Piece[0]))*Step*Step>.001)
                    Faces.Append({Root,Prior,Next});
                Prior=Next;
            }
        };
        for(int32 Y=FMath::FloorToInt(T);Y<FMath::CeilToInt(D);++Y)
        for(int32 X=FMath::FloorToInt(L);X<FMath::CeilToInt(R);++X){
            const auto* Patch=Cell(FIntPoint(X,Y));
            const int32 N=Patch?Patch->N:1;
            const double H=1./N;
            const int32 X0=FMath::Max(0,FMath::FloorToInt((L-X)*N)),X1=FMath::Min(N,FMath::CeilToInt((R-X)*N));
            const int32 Y0=FMath::Max(0,FMath::FloorToInt((T-Y)*N)),Y1=FMath::Min(N,FMath::CeilToInt((D-Y)*N));
            for(int32 J=Y0;J<Y1;++J)for(int32 K=X0;K<X1;++K){
                const double Left=X+K*H,Top=Y+J*H;
                FPoly Low;Low.Append({U,V,W});
                Box(Low,Left,Top,H);if(Low.Num()<3)continue;
                FPoly High=Low;
                Clip(Low,2,Left+Top+H,-1.);Clip(High,2,Left+Top+H,1.);
                Record(Low);Record(High);
            }
        }
        // Keep a sub-millimetre tolerance at a shared edge. Neighbour
        // triangles can make different planar simplification decisions.
        if(Error<.045||Faces.IsEmpty()){Keep();continue;}
        for(auto& P:Points)if(P.Vertex==INDEX_NONE){
            const double FB=Cross(P.Grid-U,W-U)/Det,FC=Cross(V-U,P.Grid-U)/Det,FA=1.-FB-FC;
            const auto UV=Data.UV[IA]*FA+Data.UV[IB]*FB+Data.UV[IC]*FC;
            const auto Color=Data.C[IA]*float(FA)+Data.C[IB]*float(FB)+Data.C[IC]*float(FC);
            const FVector Position(Half-P.Grid.Y*Step,P.Grid.X*Step-Half,P.Lift);
            const double X=Position.X,Y=Position.Y;
            const double GX=Height({X+47.,Y})-Height({X-47.,Y}),GY=Height({X,Y+47.})-Height({X,Y-47.});
            const FVector Face=FVector(-GX,-GY,94.).GetSafeNormal();
            const FVector Forward=FVector(Data.T[IA].TangentX);
            const auto Tangent=(Forward-Face*FVector::DotProduct(Forward,Face)).GetSafeNormal();
            if(Aux)Data.Aux.Add(Data.Aux[IA]*FA+Data.Aux[IB]*FB+Data.Aux[IC]*FC);
            P.Vertex=Data.V.Num();
            Data.Vertex(Position,Face,UV,Color,Tangent);
        }
        for(int32 Id:Faces)Indices.Add(Points[Id].Vertex);
    }
    Data.I.SetNum(Start,EAllowShrinking::No);Data.I.Append(MoveTemp(Indices));
}
} // namespace NRImprint
