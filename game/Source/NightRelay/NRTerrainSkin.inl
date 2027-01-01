// One tessellator for physics, regional imagery and the high-resolution
// photographic overlay. All use the same local coordinates and diagonal.
namespace NRFormation {
template<class FHeight,class FColour>
void MeshCell(FNRMeshData& Out,const FCell& Cell,FIntPoint Key,FIntPoint Origin,
              double Step,int32 Grid,int32 Cells,double Lift,const FSurvey* Survey,const FHeight& Height,const FColour& Colour,bool bFar=false){
    const int32 First=Out.V.Num(),N=Cell.N,Pitch=N+1;
    const double Half=(Grid-1)*Step*.5,D=Step/N,Probe=FMath::Min(82.,D*.46);
    auto Emit=[&](int32 I,int32 J){
        const double X=Key.X+double(I)/N,Y=Key.Y+double(J)/N;
        const int32 K=J*Pitch+I;
        const FVector P(Half-Y*Step,X*Step-Half,double(Cell.Z[K])+Lift);
        double East,South;
        if(I&&J&&I<N&&J<N){
            East=(Cell.Z[K+1]-Cell.Z[K-1])/(2.*D);
            South=(Cell.Z[K+Pitch]-Cell.Z[K-Pitch])/(2.*D);
        }else{
            East=(Height(P.X,P.Y+Probe)-Height(P.X,P.Y-Probe))/(2.*Probe);
            South=(Height(P.X-Probe,P.Y)-Height(P.X+Probe,P.Y))/(2.*Probe);
        }
        const FVector Tangent=FVector(0.,1.,East).GetSafeNormal();
        const FVector Normal=FVector(South,-East,1.).GetSafeNormal();
        auto Tint=Colour(P,Normal,double(I)/N,double(J)/N);
        const double Change=Survey?P.Z-Lift-Survey->Height(FVector2D(P)):0.;
        // Half alpha is unchanged earth. The signed normalised differential
        // survives both the imagery underlay and the near aerial patch.
        Tint.A=float(.5+.5*FMath::Clamp(Change/260.,-1.,1.));
        Out.Vertex(P,Normal,{(X-Origin.X)/Cells,(Y-Origin.Y)/Cells},Tint,Tangent);
    };
    if(bFar&&Cell.FarN<N){
        // Keep all original edge vertices. A tile can promote to close LOD
        // without a skirt, a height jump or refreshing its neighbours.
        const int32 Gap=N/Cell.FarN;
        TArray<int32,TInlineAllocator<289>> Ids;
        Ids.Init(INDEX_NONE,Pitch*Pitch);
        auto Id=[&](int32 I,int32 J)->int32{
            int32& K=Ids[J*Pitch+I];
            if(K==INDEX_NONE){K=Out.V.Num();Emit(I,J);}
            return K;
        };
        for(int32 J=0;J<N;J+=Gap)for(int32 I=0;I<N;I+=Gap){
            const int32 R=I+Gap,B=J+Gap;
            if(I>0&&J>0&&R<N&&B<N){
                const int32 NW=Id(I,J),NE=Id(R,J),SW=Id(I,B),SE=Id(R,B);
                Out.I.Append({NW,SW,NE,NE,SW,SE});continue;
            }
            const int32 Centre=Id(I+Gap/2,J+Gap/2);
            auto Edge=[&](int32 A,int32 V,int32 DX,int32 DY,bool Fine){
                const int32 Hop=Fine?1:Gap;
                int32 Prev=Id(A,V);
                for(int32 L=Hop;L<=Gap;L+=Hop){
                    const int32 Next=Id(A+L*DX,V+L*DY);
                    Out.I.Append({Centre,Prev,Next});Prev=Next;
                }
            };
            Edge(I,J,0,1,I==0);Edge(I,B,1,0,B==N);
            Edge(R,B,0,-1,R==N);Edge(R,J,-1,0,J==0);
        }
        return;
    }
    for(int32 J=0;J<=N;++J)for(int32 I=0;I<=N;++I)Emit(I,J);
    for(int32 J=0;J<N;++J)for(int32 I=0;I<N;++I){
        const int32 K=First+J*Pitch+I;
        Out.I.Append({K,K+Pitch,K+1,K+1,K+Pitch,K+Pitch+1});
    }
}
} // namespace NRFormation
