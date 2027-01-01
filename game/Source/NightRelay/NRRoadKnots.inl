// Reconcile T junctions at provider and page boundaries. A through way
// need not have been split by the provider at a mapped branch. Never
// introduce a crossing from the mere intersection of two through spans.
struct FBranchIndex {
    struct FTip {FVector2D P,Dir;double Radius,Half;};
    struct FCut {double S;FVector2D P;double Hub;};
    TMap<FIntPoint,TArray<FTip,TInlineAllocator<4>>> Buckets;
    static FIntPoint At(FVector2D P){
        return FIntPoint(FMath::FloorToInt(P.X/3200.),FMath::FloorToInt(P.Y/3200.));
    }
    void Remember(const FAxis& Road){
        const auto Dir=(Road.B-Road.A).GetSafeNormal();
        Buckets.FindOrAdd(At(Road.A)).Add({Road.A, Dir,Road.HubA,Road.Half});
        Buckets.FindOrAdd(At(Road.B)).Add({Road.B,-Dir,Road.HubB,Road.Half});
    }
    template<class Emit>void Split(const FAxis& Road,Emit Add)const{
        const double L=(Road.B-Road.A).Size();
        if(L<175.){Add(Road);return;}
        const auto D=(Road.B-Road.A)/L;
        TArray<FCut,TInlineAllocator<3>> Cuts;
        // March along long diagonals without visiting their entire bounding box.
        const int32 Runs=FMath::Max(1,FMath::CeilToInt(L/2800.));
        for(int32 J=0;J<Runs;++J){
            const double Lo=L*J/Runs,Hi=L*(J+1)/Runs;
            const auto A=Road.A+D*Lo,B=Road.A+D*Hi;
            const auto First=At(FVector2D(FMath::Min(A.X,B.X)-110.,FMath::Min(A.Y,B.Y)-110.));
            const auto Last=At(FVector2D(FMath::Max(A.X,B.X)+110.,FMath::Max(A.Y,B.Y)+110.));
            for(int32 Y=First.Y;Y<=Last.Y;++Y)for(int32 X=First.X;X<=Last.X;++X){
                const auto* Bin=Buckets.Find(FIntPoint(X,Y));if(!Bin)continue;
                for(const auto& Tip:*Bin){
                    const auto V=Tip.P-Road.A;
                    const double S=FVector2D::DotProduct(V,D);
                    if(S<Lo||S>=Hi||S<70.||L-S<70.)continue;
                    const bool Mapped=Tip.Radius>0.;
                    const double Lateral=FMath::Abs(V.X*D.Y-V.Y*D.X);
                    if(Lateral>(Mapped?105.:32.)||
                       FMath::Abs(FVector2D::DotProduct(D,Tip.Dir))>(Mapped?.984:.90))continue;
                    // The alignment follows the mapped endpoint. Actual
                    // horizontal paving and routing remain source geometry.
                    Cuts.Add({S,Tip.P,FMath::Max3(Tip.Radius,Tip.Half+55.,Road.Half+55.)});
                }
            }
        }
        if(Cuts.IsEmpty()){Add(Road);return;}
        Cuts.Sort([](const FCut& A,const FCut& B){
            if(A.S!=B.S)return A.S<B.S;
            if(A.Hub!=B.Hub)return A.Hub>B.Hub;
            if(A.P.X!=B.P.X)return A.P.X<B.P.X;
            return A.P.Y<B.P.Y;
        });
        FAxis Piece=Road;double Last=0.;
        for(const auto& C:Cuts){
            if(C.S-Last<70.)continue;
            Piece.B=C.P;Piece.HubB=C.Hub;Add(Piece);
            Piece.A=C.P;Piece.HubA=C.Hub;Last=C.S;
        }
        Piece.B=Road.B;Piece.HubB=Road.HubB;Add(Piece);
    }
};
struct FJunction {
    FVector2D P,Gradient;
    double Z,Radius;
    double At(FVector2D V)const{return Z+FVector2D::DotProduct(Gradient,V-P);}
};
