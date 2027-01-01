    const int32 Step=TileGrid-1,TX=Section%TileWidth,TY=Section/TileWidth,Stride=bNear||Graded||Step%4!=0?1:4;
    FNRMeshData Data;
    FNRMeshData BridgeSupport,BaseBridgeTerrain;TArray<FRiverRoadSupport> TileBridgeSupports;
    // Same geographic field for every tile and LOD. These vertex pigments
    // are the fallback A input; source photography remains the B input.
    const double TintSpan=RegionSize*100./TileWidth;
    const double TintProbe=FMath::Clamp(RegionSize*100./(GridN-1)*2.,190.,3800.);
    auto TerrainTint=[&](const FVector& Position,const FVector& Face){
        const double H0=GroundHeight(Position.X,Position.Y,true);
        const double Relief=FMath::Abs(4.*H0-GroundHeight(Position.X-TintProbe,Position.Y,true)-
            GroundHeight(Position.X+TintProbe,Position.Y,true)-GroundHeight(Position.X,Position.Y-TintProbe,true)-
            GroundHeight(Position.X,Position.Y+TintProbe,true));
        const auto C=NRTerrainAppearance::tint(CenterX+.5+Position.Y/TintSpan,CenterY+.5-Position.X/TintSpan,
            Face.Z,FMath::Clamp(Relief/(TintProbe*.40),0.,1.));
        return FLinearColor(float(C.r),float(C.g),float(C.b),.5f);
    };
    auto Vertex=[&](int32 X,int32 Y){
        const int32 GX=TX*Step+X,GY=TY*Step+Y;
        const FVector E=TerrainVertex(FMath::Min(GX+1,GridN-1),GY)-TerrainVertex(FMath::Max(GX-1,0),GY);
        const FVector D=TerrainVertex(GX,FMath::Min(GY+1,GridN-1))-TerrainVertex(GX,FMath::Max(GY-1,0));
        const FVector VertexPos=TerrainVertex(GX,GY),Face=FVector::CrossProduct(E,D).GetSafeNormal();
        Data.Vertex(VertexPos,Face,FVector2D(double(X)/Step,double(Y)/Step),TerrainTint(VertexPos,Face),E.GetSafeNormal());
    };
    // Shared corrected terrain vertices drive rendering and near collision.
    // Far interiors stay coarse and keep the same corrected boundary samples.
    TArray<int32> FarIndex;
    if(Stride==1){for(int32 Y=0;Y<=Step;++Y)for(int32 X=0;X<=Step;++X)Vertex(X,Y);}
    else FarIndex.Init(INDEX_NONE,TileGrid*TileGrid);
    auto Index=[&](NRTerrainGrid::Point P){
        const int32 I=P.y*TileGrid+P.x;
        if(Stride==1)return I;
        int32& Slot=FarIndex[I];if(Slot==INDEX_NONE){Slot=Data.V.Num();Vertex(P.x,P.y);}return Slot;
    };
    NRTerrainGrid::Triangles(Step,Stride,[&](NRTerrainGrid::Point A,NRTerrainGrid::Point B,NRTerrainGrid::Point C){
        const int32 CellX=FMath::Min3(A.x,B.x,C.x),CellY=FMath::Min3(A.y,B.y,C.y);
        const FIntPoint Origin(TX*Step,TY*Step),Key=Origin+FIntPoint(CellX,CellY);
        if(Stride==1)if(const auto* Patch=GroundCell(Key)){
            if(A.x==CellX&&A.y==CellY){
                const int32 I=CellY*TileGrid+CellX;
                const auto NW=Data.C[I],NE=Data.C[I+1],SW=Data.C[I+TileGrid],SE=Data.C[I+TileGrid+1];
                NRFormation::MeshCell(Data,*Patch,Key,Origin,RegionSize*100./(GridN-1),GridN,Step,0.,Survey.Get(),
                    [&](double N,double E){return GroundHeight(N,E);},
                    [&](const FVector& P,const FVector& Normal,double U,double V){
                        if(Normal.Z<.83)return TerrainTint(P,Normal);
                        return FMath::Lerp(FMath::Lerp(NW,NE,float(U)),FMath::Lerp(SW,SE,float(U)),float(V));
                    },!bNear);
            }
            return;
        }
        // Coarse LOD fans retain the complete refined edge of an adjacent
        // near tile. The apex remains the original coarse interior vertex.
        if(Stride>1&&((B.x==C.x&&(B.x==0||B.x==Step))||(B.y==C.y&&(B.y==0||B.y==Step)))){
            const FIntPoint Edge=Origin+FIntPoint(FMath::Min(Step-1,FMath::Min(B.x,C.x)),FMath::Min(Step-1,FMath::Min(B.y,C.y)));
            if(const auto* Patch=GroundCell(Edge)){
                const int32 Hub=Index(A);int32 Last=Index(B);
                for(int32 I=1;I<=Patch->N;++I){
                    int32 Next;
                    if(I==Patch->N)Next=Index(C);
                    else{
                        const double U=double(I)/Patch->N,X=B.x+(C.x-B.x)*U,Y=B.y+(C.y-B.y)*U;
                        const double North=(.5-(Origin.Y+Y)/(GridN-1))*RegionSize*100.;
                        const double East=((Origin.X+X)/(GridN-1)-.5)*RegionSize*100.;
                        const FVector P(North,East,GroundHeight(North,East));
                        Next=Data.V.Num();
                        auto Pigment=TerrainTint(P,FVector::UpVector);
                        if(Survey)Pigment.A=float(.5+.5*FMath::Clamp((P.Z-Survey->Height(FVector2D(P)))/260.,-1.,1.));
                        Data.Vertex(P,FVector::UpVector,{X/Step,Y/Step},Pigment,FVector::RightVector);
                    }
                    Data.I.Append({Hub,Last,Next});Last=Next;
                }
                return;
            }
        }
        const int32 IA=Index(A),IB=Index(B),IC=Index(C);const FVector Mid=(Data.V[IA]+Data.V[IB]+Data.V[IC])/3.;
        TArray<NRTunnel::Rect,TInlineAllocator<4>> Near;
        for(const auto& R:VerifiedTunnelCuts){const double Radius=RegionSize*100./(GridN-1)*Stride*1.5+R.length+R.half;
            if(FMath::Abs(Mid.X-R.x)<=Radius&&FMath::Abs(Mid.Y-R.y)<=Radius)Near.Add(R);}
        if(Near.IsEmpty()){Data.I.Append({IA,IB,IC});return;}
        NRTunnel::Poly Polygon;for(int32 I:{IA,IB,IC})Polygon.push_back({Data.V[I].X,Data.V[I].Y,Data.V[I].Z,Data.UV[I].X,Data.UV[I].Y});
        std::vector<NRTunnel::Poly> Parts{Polygon};bool Overlap=false;
        for(const auto& R:Near){std::vector<NRTunnel::Poly> Next;for(auto& P:Parts){Overlap|=NRTunnel::overlap(P,R);for(auto& Keep:NRTunnel::subtract(P,R))Next.push_back(std::move(Keep));}Parts=std::move(Next);}
        if(!Overlap){Data.I.Append({IA,IB,IC});return;}
        const auto N=(Data.N[IA]+Data.N[IB]+Data.N[IC]).GetSafeNormal();
        for(const auto& P:Parts){if(NRTunnel::area(P)<.03)continue;const int32 First=Data.V.Num();
            for(const auto& V:P){const FVector Q(V.x,V.y,V.z);Data.Vertex(Q,N,FVector2D(V.u,V.v),TerrainTint(Q,N),FVector::RightVector);}
            for(int32 I=1;I+1<int32(P.size());++I)Data.I.Append({First,First+I,First+I+1});
        }
    });
    #include "NRRiverTerrainRuntime.inl"
    // Both contact and imagery already used GroundCell at the same resolution.
    NRRoadRuntime::CutRamps(Data,RampCuts);

    if(!BaseBridgeTerrain.I.IsEmpty())NRRoadRuntime::CutRamps(BaseBridgeTerrain,RampCuts);
    if(!Bores.IsEmpty()){
        NRRoadRuntime::CutRamps(Data,Bores);
        if(!BaseBridgeTerrain.I.IsEmpty())NRRoadRuntime::CutRamps(BaseBridgeTerrain,Bores);
    }
    #include "NRRiverRoadCollision.inl"
