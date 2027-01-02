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
        if(Bytes>0&&Bytes<4*1024*1024){
            // Remember malformed cache revisions as well. Retry on replacement,
            // not once per frame while the source is still being repaired.
            Packed.Water=MakeShared<FWaterBuild>();
            Packed.Water->Stamp=IFileManager::Get().GetTimeStamp(*Path);
        }
        double QX=0,QY=0,Schema=0;
        TArray<NRRiver::Section> Fallback[4],Rivers;constexpr int32 Buckets=128;
        TArray<int32> ByNorth[Buckets];
        if(Bytes>0&&Bytes<4*1024*1024&&FFileHelper::LoadFileToString(Doc,*Path)&&
           FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Doc),WaterDoc)&&WaterDoc.IsValid()&&
           WaterDoc->TryGetNumberField(TEXT("schema"),Schema)&&Schema==1&&
           WaterDoc->TryGetStringField(TEXT("quality"),Kind)&&Kind==TEXT("polygon-mask-visual-only")&&
           WaterDoc->TryGetObjectField(TEXT("tile"),RiverTile)&&RiverTile&&RiverTile->IsValid()&&
           (*RiverTile)->TryGetNumberField(TEXT("x"),QX)&&QX==RiverTX&&(*RiverTile)->TryGetNumberField(TEXT("y"),QY)&&QY==RiverTY&&
           FWaterBuild::Strips(*WaterDoc,Fallback)){
            FNRMeshData Channels;
            const auto Tile=TileCenter(Section);const double Span=RegionSize*100./TileWidth;
            if(FWaterBuild::Profiles(*WaterDoc,TEXT("riverSections"),Rivers)){
            for(int32 K=0;K<Rivers.Num();++K){
                const auto& Reach=Rivers[K];
                for(int32 J=FMath::FloorToInt(Reach.y0*Buckets);J<=FMath::Min(Buckets-1,FMath::FloorToInt(Reach.y1*Buckets));++J)ByNorth[J].Add(K);
            }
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
            #include "NRRiverSections.inl"
            NRContour::FOutline Coast;
            for(const auto& S:Rivers)Coast.Add(S);
            Coast.Seal();
            double Deepest=0.;
            #include "NRRiverRoadCollision.inl"
            auto RiverZ=[&](FVector2D UV,double Base){
                double Bed=Base;
                const double U=UV.X,V=UV.Y;
                for(const int32 K:ByNorth[Bucket(V)]){
                    const auto& S=Rivers[K];if(V<S.y0||V>S.y1)continue;
                    const double L=S.left(V),R=S.right(V);
                    if(U<L-1.e-9||U>R+1.e-9||R-L<1.e-8)continue;
                    const double Width=FMath::Max(1.,(R-L)*Span);
                    const double Fade=FMath::Clamp(Width*.145,47.,215.);
                    const double Behind=Coast.Distance(UV,Fade/Span)*Span;
                    const double Blend=NRRiver::smooth01(Behind/Fade);
                    Bed=FMath::Min(Bed,NRRiver::cutWithFactor(Base,Field.at(U,V),Width,Blend));
                }
                Bed=DryAbutment(UV,Base,Bed);
                Deepest=FMath::Max(Deepest,Base-Bed);return Bed;
            };
            // Clip the shore influence to actual bridge/road connections.
            for(const auto& Crossing:RiverRoadSupports){
                if(FVector2D::DistSquared(Crossing.Joint,Tile)>FMath::Square(Span*.73+2350.))continue;
                const FVector2D Along=(Crossing.End-Crossing.Joint).GetSafeNormal(),Side(-Along.Y,Along.X);
                bool AcrossRiver=false;
                for(double T0:{0.,.25,.5,.75,1.})for(double S0:{-1.,0.,1.}){
                   const auto Q=FMath::Lerp(Crossing.Joint,Crossing.End,T0)+Side*(S0*Crossing.HalfWidth);
                   AcrossRiver|=Wet((Q.Y-Tile.Y)/Span+.5,.5-(Q.X-Tile.X)/Span);
                }
                if(AcrossRiver)TileBridgeSupports.Add(Crossing);
            }
            const int32 BaseVertices=Data.V.Num();
            Coast.Shape(Data,Span,bNear,[&](FVector2D UV){return Wet(UV.X,UV.Y);},RiverZ);
            // A naturally depressed bed may need no cut at all. Its field
            // was still resolved and a second bake would produce the same result.
            Packed.bCarved=true;
            if(Deepest>1.){
                UE_LOG(LogTemp,Verbose,TEXT("NightRelay river contour %d/%d | %d profiles | %d shared detail vertices | bed %.2fm"),
                    RiverTX,RiverTY,Rivers.Num(),Data.V.Num()-BaseVertices,Deepest/100.);
            }
            }
            #include "NRStillWater.inl"
            FNRMeshData::Pack(MoveTemp(Channels),Packed.Water->Surface,false);
            NRSurfaceQuery::Index(&Packed.Water->Surface,Packed.Water->Lookup);
        }
    }
