    // Use the exact same smoothed reach field for TerrainTiles, NearPhotoMesh,
    // water sheets and concrete embankments. Always sample the immutable raw DEM
    // and never cut off carving halfway through a tile — river extent must never
    // depend on player position, z17 cell boundary, road earthwork, or LOD stride.
    {
        const int32 RiverTX=(CenterX+Section%TileWidth-TileWidth/2+16384)%16384;
        const int32 RiverTY=CenterY+Section/TileWidth-TileWidth/2;
        const FString Path=FPaths::Combine(WorldDirectory,TEXT("water-visual-v1"),FString::Printf(TEXT("14-%d-%d.json"),RiverTX,RiverTY));
        const int64 Bytes=IFileManager::Get().FileSize(*Path);
        FString Doc,Kind;TSharedPtr<FJsonObject> WaterDoc;const TSharedPtr<FJsonObject>* RiverTile=nullptr;
        const TArray<TSharedPtr<FJsonValue>>* Rows=nullptr;double QX=0,QY=0,Schema=0;
        TArray<NRRiver::Section> Rivers;constexpr int32 Buckets=128;
        TArray<int32> ByNorth[Buckets];
        if(Bytes>0&&Bytes<4*1024*1024&&FFileHelper::LoadFileToString(Doc,*Path)&&
           FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Doc),WaterDoc)&&WaterDoc.IsValid()&&
           WaterDoc->TryGetNumberField(TEXT("schema"),Schema)&&Schema==1&&
           WaterDoc->TryGetStringField(TEXT("quality"),Kind)&&Kind==TEXT("polygon-mask-visual-only")&&
           WaterDoc->TryGetObjectField(TEXT("tile"),RiverTile)&&RiverTile&&RiverTile->IsValid()&&
           (*RiverTile)->TryGetNumberField(TEXT("x"),QX)&&QX==RiverTX&&(*RiverTile)->TryGetNumberField(TEXT("y"),QY)&&QY==RiverTY&&
           WaterDoc->TryGetArrayField(TEXT("riverSections"),Rows)&&Rows&&Rows->Num()<=12500){
            for(const auto& Token:*Rows){
                const TArray<TSharedPtr<FJsonValue>>* Values=nullptr;double F[6]={};bool Good=true;
                if(!Token.IsValid()||!Token->TryGetArray(Values)||!Values||Values->Num()!=6)continue;
                for(int32 J=0;J<6;++J)Good&=(*Values)[J].IsValid()&&(*Values)[J]->TryGetNumber(F[J])&&FMath::IsFinite(F[J])&&F[J]>=0&&F[J]<=1;
                NRRiver::Section Reach{F[0],F[1],F[2],F[3],F[4],F[5]};
                if(!Good||!Reach.valid())continue;
                const int32 K=Rivers.Add(Reach);
                for(int32 J=FMath::FloorToInt(Reach.y0*Buckets);J<=FMath::Min(Buckets-1,FMath::FloorToInt(Reach.y1*Buckets));++J)ByNorth[J].Add(K);
            }
        }
        if(!Rivers.IsEmpty()){
            const auto Tile=TileCenter(Section);const double Span=RegionSize*100./TileWidth;
            auto Bucket=[&](double Y){return FMath::Clamp(FMath::FloorToInt(Y*Buckets),0,Buckets-1);};
            auto Wet=[&](double U,double V){
                for(int32 K:ByNorth[Bucket(V)]){const auto& S=Rivers[K];if(V>=S.y0&&V<=S.y1&&U>=S.left(V)&&U<=S.right(V))return true;}
                return false;
            };
            const auto& RawGround=Datum;
            auto EvalRawDEM=[&](double U,double V){
                const double North=Tile.X+(.5-V)*Span,East=Tile.Y+(U-.5)*Span;
                if(GridN<2||RawGround.Num()<GridN*GridN)return GroundHeight(North,East,true);
                const double GX=FMath::Clamp(East/(RegionSize*100.)+.5,0.0,1.0)*(GridN-1);
                const double GY=FMath::Clamp(.5-North/(RegionSize*100.),0.0,1.0)*(GridN-1);
                const int32 X=FMath::Min(int32(GX),GridN-2),Y=FMath::Min(int32(GY),GridN-2);
                const double A=GX-X,B=GY-Y;
                const double H00=RawGround[Y*GridN+X],H10=RawGround[Y*GridN+X+1],H01=RawGround[(Y+1)*GridN+X],H11=RawGround[(Y+1)*GridN+X+1];
                const double H=A+B<=1.?H00+(H10-H00)*A+(H01-H00)*B:H11+(H01-H11)*(1.-A)+(H10-H11)*(1.-B);
                return (H-ReferenceHeight)*100.;
            };
            NRRiver::ReachField Field;
            Field.build(Rivers.GetData(),Rivers.Num(),Span,EvalRawDEM);
            auto RiverZ=[&](const NRTunnel::Vertex& P,double& Delta){
                double Result=P.z;
                for(const int32 K:ByNorth[Bucket(P.v)]){
                    const auto& S=Rivers[K];if(P.v<S.y0||P.v>S.y1)continue;
                    const double L=S.left(P.v),R=S.right(P.v);if(P.u<=L||P.u>=R||R-L<.0000001)continue;
                    const double BF=NRRiver::bankFactor(P.u,P.v,L,R,Span,Wet);
                    Result=FMath::Min(Result,NRRiver::cutWithFactor(P.z,Field.levels[K],Field.widths[K],BF));
                }
                Delta=FMath::Max(Delta,P.z-Result);return FVector(P.x,P.y,Result);
            };
            // Save pre-cut terrain snapshot for dry bridge approaches before mutating any vertex.
            if(bNear)for(const auto& Crossing:RiverRoadSupports){
                if(FVector2D::DistSquared(Crossing.Joint,Tile)>FMath::Square(Span*.73))continue;
                const FVector2D Along=(Crossing.End-Crossing.Joint).GetSafeNormal(),Side(-Along.Y,Along.X);
                bool AcrossRiver=false;
                for(double T0:{0.,.25,.5,.75,1.})for(double S0:{-1.,0.,1.}){
                   const auto Q=FMath::Lerp(Crossing.Joint,Crossing.End,T0)+Side*(S0*Crossing.HalfWidth);
                   AcrossRiver|=Wet((Q.Y-Tile.Y)/Span+.5,.5-(Q.X-Tile.X)/Span);
                }
                if(AcrossRiver)TileBridgeSupports.Add(Crossing);
            }
            const int32 BaseVertices=Data.V.Num();
            if(!TileBridgeSupports.IsEmpty()){
                BaseBridgeTerrain=Data;
            }
            TBitArray<> RiverTris(false,Data.I.Num()/3);int32 Refined=0;double Deepest=0;
            auto Extract=[&](int32 I){return NRTunnel::Vertex{Data.V[I].X,Data.V[I].Y,Data.V[I].Z,Data.UV[I].X,Data.UV[I].Y};};
            auto BucketOf=[&](double Y){return Bucket(Y);};
            for(int32 J=0;J+2<Data.I.Num();J+=3){
                const auto A=Extract(Data.I[J]),B=Extract(Data.I[J+1]),C=Extract(Data.I[J+2]);
                const double U0=FMath::Min3(A.u,B.u,C.u),U1=FMath::Max3(A.u,B.u,C.u),V0=FMath::Min3(A.v,B.v,C.v),V1=FMath::Max3(A.v,B.v,C.v);
                bool Hits=false;
                for(int32 Row=BucketOf(V0);!Hits&&Row<=BucketOf(V1);++Row)for(int32 K:ByNorth[Row]){
                    const auto& S=Rivers[K];if(S.y0<=V1&&S.y1>=V0&&FMath::Min(S.l0,S.l1)<=U1&&FMath::Max(S.r0,S.r1)>=U0){Hits=true;break;}
                }
                if(Hits){RiverTris[J/3]=true;++Refined;}
            }
            // Choose refinement level uniformly for the entire tile. NEVER stop carving partway through Data.I!
            const int32 RiverRefineLevel=Refined<=9500?1:0;
            int32 SharedVerts=0;
            if(RiverRefineLevel==0){
                for(int32 VI=0;VI<BaseVertices;++VI){
                    const NRTunnel::Vertex V{Data.V[VI].X,Data.V[VI].Y,Data.V[VI].Z,Data.UV[VI].X,Data.UV[VI].Y};
                    Data.V[VI]=RiverZ(V,Deepest);
                }
                SharedVerts=BaseVertices;
            }else{
                TArray<int32> IOut;IOut.Reserve(Data.I.Num()+Refined*9);
                TMap<FIntPoint,int32> RiverVertices;
                auto Split=[&](auto&& Self,const NRTunnel::Vertex& A,const NRTunnel::Vertex& B,const NRTunnel::Vertex& C,
                               FLinearColor CA,FLinearColor CB,FLinearColor CC,int32 Level)->void{
                    if(Level>0){
                        const auto AB=A.lerp(B,.5),BC=B.lerp(C,.5),CA_v=C.lerp(A,.5);
                        const FLinearColor CAB=(CA+CB)*.5f,CBC=(CB+CC)*.5f,CCA=(CC+CA)*.5f;
                        Self(Self,A,AB,CA_v,CA,CAB,CCA,Level-1);Self(Self,AB,B,BC,CAB,CB,CBC,Level-1);
                        Self(Self,CA_v,BC,C,CCA,CBC,CC,Level-1);Self(Self,AB,BC,CA_v,CAB,CBC,CCA,Level-1);return;
                    }
                    auto Keyed=[&](const NRTunnel::Vertex& V,FLinearColor Paint){
                        const FIntPoint Key(FMath::RoundToInt(V.u*100000000.),FMath::RoundToInt(V.v*100000000.));
                        if(const int32* K=RiverVertices.Find(Key))return *K;
                        const auto Q=RiverZ(V,Deepest);
                        const int32 Id=Data.V.Num();
                        Data.Vertex(Q,FVector::UpVector,FVector2D(V.u,V.v),Paint,FVector::RightVector);
                        RiverVertices.Add(Key,Id);return Id;
                    };
                    const int32 K0=Keyed(A,CA),K1=Keyed(B,CB),K2=Keyed(C,CC);
                    IOut.Append({K0,K1,K2});
                };
                for(int32 J=0;J+2<Data.I.Num();J+=3){
                    const int32 IA=Data.I[J],IB=Data.I[J+1],IC=Data.I[J+2];
                    if(RiverTris[J/3]){
                        const FLinearColor C0=Data.C[IA],C1=Data.C[IB],C2=Data.C[IC];
                        Split(Split,Extract(IA),Extract(IB),Extract(IC),C0,C1,C2,1);
                    }else{
                        IOut.Append({IA,IB,IC});
                    }
                }
                Data.I=MoveTemp(IOut);
                SharedVerts=RiverVertices.Num();
            }
            if(Deepest>1.){
                Packed.bCarved=true;
                UE_LOG(LogTemp,Display,TEXT("NightRelay mapped river bed | %d/%d | source sections %d | refined triangles %d | maximum estimated cut %.2fm | terrain collision %d | shared vertices %d | detail %d"),RiverTX,RiverTY,Rivers.Num(),Refined,Deepest/100.,bNear,SharedVerts,RiverRefineLevel);
            }else if(!TileBridgeSupports.IsEmpty()){
                BaseBridgeTerrain=FNRMeshData{};TileBridgeSupports.Reset();
            }
        }
    }
