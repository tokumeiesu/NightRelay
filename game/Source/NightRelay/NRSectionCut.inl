// Include in a local namespace. Positions and surviving UV sets stay in mesh space.
struct FBay{
    FVector Center=FVector::ZeroVector,Out=FVector::ForwardVector,Across=FVector::RightVector;
    double Half=0.,Height=0.,Threshold=47.;
    bool Window=false;
    FVector Local(const FVector& P)const{
        const auto V=P-Center;
        return {FVector::DotProduct(V,Out),FVector::DotProduct(V,Across),V.Z};
    }
    FBox Bounds(double Behind=39.,double Ahead=145.,double Below=-1.)const{
        const double Base=Below<0.?Threshold:Below;
        const FVector Mid=Center+Out*((Ahead-Behind)*.5)+FVector(0,0,(Height-Base)*.5);
        const FVector E=Out.GetAbs()*((Ahead+Behind)*.5)+Across.GetAbs()*Half+FVector(0,0,(Height+Base)*.5);
        return FBox(Mid-E,Mid+E).ExpandBy(.02);
    }
    static FBay At(FVector P,FVector N,double W,double H){
        return {P,N,FVector::CrossProduct(FVector::UpVector,N),W*.5-3.,H};
    }
};
struct FPoint{
    FProcMeshVertex V;
    FVector P;
    static FPoint Between(const FPoint& A,const FPoint& B,double T){
        FPoint R;
        R.P=FMath::Lerp(A.P,B.P,T);
        R.V.Position=FMath::Lerp(A.V.Position,B.V.Position,T);
        R.V.Normal=FMath::Lerp(A.V.Normal,B.V.Normal,T).GetSafeNormal();
        R.V.Tangent=FProcMeshTangent(FMath::Lerp(A.V.Tangent.TangentX,B.V.Tangent.TangentX,T).GetSafeNormal(),A.V.Tangent.bFlipTangentY);
        R.V.UV0=FMath::Lerp(A.V.UV0,B.V.UV0,T);R.V.UV1=FMath::Lerp(A.V.UV1,B.V.UV1,T);
        R.V.UV2=FMath::Lerp(A.V.UV2,B.V.UV2,T);R.V.UV3=FMath::Lerp(A.V.UV3,B.V.UV3,T);
        auto Channel=[&](uint8 X,uint8 Y){return uint8(FMath::RoundToInt(double(X)+(double(Y)-X)*T));};
        const FColor& X=A.V.Color;const FColor& Y=B.V.Color;
        R.V.Color=FColor(Channel(X.R,Y.R),Channel(X.G,Y.G),Channel(X.B,Y.B),Channel(X.A,Y.A));
        return R;
    }
};
inline bool Carve(FProcMeshSection& Section,const FTransform& ToWorld,const FBay& Bay,
        double Behind=39.,double Ahead=145.,double Below=-1.,FProcMeshSection* Removed=nullptr){
    auto& Vertices=Section.ProcVertexBuffer;auto& Indices=Section.ProcIndexBuffer;
    const int32 Size=Indices.Num();
    if(Size<3||Bay.Half<=0.)return false;
    if(Section.SectionLocalBox.IsValid&&!Section.SectionLocalBox.TransformBy(ToWorld).Intersect(Bay.Bounds(Behind,Ahead,Below)))return false;
    const FVector Low(-Behind,-Bay.Half,-(Below<0.?Bay.Threshold:Below)),High(Ahead,Bay.Half,Bay.Height);
    using FPoly=TArray<FPoint,TInlineAllocator<12>>;
    FPoly Live,Outside,Keep;
    TArray<uint32> Output;
    int32 NextRun=0;
    bool Changed=false;
    auto Emit=[&](const FPoly& P){
        if(P.Num()<3)return;
        const uint32 First=Vertices.Num();
        for(const auto& Q:P)Vertices.Add(Q.V);
        for(int32 J=1;J+1<P.Num();++J){
            if(FVector::CrossProduct(P[J].P-P[0].P,P[J+1].P-P[0].P).SizeSquared()<.000001)continue;
            Output.Add(First);Output.Add(First+J);Output.Add(First+J+1);
        }
    };
    for(int32 I=0;I+2<Size;I+=3){
        FVector Local[3];
        for(int32 J=0;J<3;++J)Local[J]=Bay.Local(ToWorld.TransformPosition(Vertices[Indices[I+J]].Position));
        const auto Min=Local[0].ComponentMin(Local[1]).ComponentMin(Local[2]);
        const auto Max=Local[0].ComponentMax(Local[1]).ComponentMax(Local[2]);
        if(Max.X<Low.X||Max.Y<Low.Y||Max.Z<Low.Z||Min.X>High.X||Min.Y>High.Y||Min.Z>High.Z){
            continue;
        }
        if(!Changed){Output.Reserve(Size+96);Changed=true;}
        if(I>NextRun)Output.Append(Indices.GetData()+NextRun,I-NextRun);
        NextRun=I+3;
        Live.Reset();for(int32 J=0;J<3;++J)Live.Add(FPoint{Vertices[Indices[I+J]],Local[J]});
        // After each plane, emit only the outside slice and pass the remaining
        // convex polygon onward. The final residue is the actual opening.
        for(int32 Plane=0;Plane<6&&Live.Num()>=3;++Plane){
            const int32 Axis=Plane/2;const bool Upper=(Plane&1)!=0;
            auto Distance=[&](const FVector& P){return Upper?High[Axis]-P[Axis]:P[Axis]-Low[Axis];};
            Keep.Reset();Outside.Reset();
            for(int32 J=0;J<Live.Num();++J){
                const auto& A=Live[J];const auto& B=Live[(J+1)%Live.Num()];
                const double DA=Distance(A.P),DB=Distance(B.P);
                if(DA>=0.)Keep.Add(A);else Outside.Add(A);
                if((DA<0.)!=(DB<0.)){
                    const auto Cross=FPoint::Between(A,B,DA/(DA-DB));
                    Outside.Add(Cross);Keep.Add(Cross);
                }
            }
            Emit(Outside);Swap(Keep,Live);
        }
        if(Removed&&Live.Num()>=3){
            const uint32 First=Removed->ProcVertexBuffer.Num();
            for(const auto& Q:Live){Removed->ProcVertexBuffer.Add(Q.V);Removed->SectionLocalBox+=Q.V.Position;}
            for(int32 J=1;J+1<Live.Num();++J){
                if(FVector::CrossProduct(Live[J].P-Live[0].P,Live[J+1].P-Live[0].P).SizeSquared()<.000001)continue;
                Removed->ProcIndexBuffer.Append({First,First+uint32(J),First+uint32(J+1)});
            }
        }
    }
    if(Changed){
        if(NextRun<Size)Output.Append(Indices.GetData()+NextRun,Size-NextRun);
        Indices=MoveTemp(Output);
    }
    return Changed;
}

// Each source section contains many unrelated buildings. Coherent index
// runs give a cheap second level of culling without any per-triangle map.
// Process only affected runs, keeping the original vertex indices, material
// and face order of every other span.
struct FSectionRuns {
    static constexpr int32 Chunk=96*3;
    TArray<FBox> Boxes;
    void Build(const FProcMeshSection& S){
        Boxes.Reset();Boxes.Reserve(FMath::DivideAndRoundUp(S.ProcIndexBuffer.Num(),Chunk));
        for(int32 I=0;I<S.ProcIndexBuffer.Num();I+=Chunk){
            FBox B(ForceInit);
            const int32 End=FMath::Min(I+Chunk,S.ProcIndexBuffer.Num());
            for(int32 J=I;J<End;++J)B+=S.ProcVertexBuffer[S.ProcIndexBuffer[J]].Position;
            Boxes.Add(B);
        }
    }
    bool Cut(FProcMeshSection& S,const FTransform& World,const TArray<FBay>& Bays)const{
        if(Bays.IsEmpty())return false;
        if(Boxes.Num()<2){
            bool Dirty=false;
            for(const auto& B:Bays)Dirty|=Carve(S,World,B);
            return Dirty;
        }
        TArray<FBox,TInlineAllocator<16>> Volumes;
        for(const auto& B:Bays)Volumes.Add(B.Bounds());
        TArray<uint32> Source=MoveTemp(S.ProcIndexBuffer),Combined;
        Combined.Reserve(Source.Num()+Bays.Num()*54);
        bool Any=false;
        int32 First=0;
        for(int32 I=0;I<Boxes.Num();++I){
            const auto Box=Boxes[I].TransformBy(World);
            const int32 Start=Chunk*I,End=FMath::Min(Start+Chunk,Source.Num());
            bool Active=false;
            for(int32 J=0;J<Bays.Num();++J){
                if(!Box.Intersect(Volumes[J]))continue;
                if(!Active){
                    if(Start>First)Combined.Append(Source.GetData()+First,Start-First);
                    S.ProcIndexBuffer.Reset(End-Start+48);
                    S.ProcIndexBuffer.Append(Source.GetData()+Start,End-Start);
                    Active=true;
                }
                Any|=Carve(S,World,Bays[J]);
                if(S.ProcIndexBuffer.IsEmpty())break;
            }
            if(Active){Combined.Append(S.ProcIndexBuffer);First=End;}
        }
        if(First<Source.Num())Combined.Append(Source.GetData()+First,Source.Num()-First);
        S.ProcIndexBuffer=MoveTemp(Combined);
        return Any;
    }
};
