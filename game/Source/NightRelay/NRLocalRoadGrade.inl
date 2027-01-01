    auto Visit=[&](FVector2D P,FVector2D Q,double Margin,auto Fn){
        const int32 X0=FMath::Clamp(FMath::FloorToInt((FMath::Min(P.Y,Q.Y)-Margin+Half)/Step),0,GridN-2),
                    X1=FMath::Clamp(FMath::FloorToInt((FMath::Max(P.Y,Q.Y)+Margin+Half)/Step),0,GridN-2),
                    Y0=FMath::Clamp(FMath::FloorToInt((Half-FMath::Max(P.X,Q.X)-Margin)/Step),0,GridN-2),
                    Y1=FMath::Clamp(FMath::FloorToInt((Half-FMath::Min(P.X,Q.X)+Margin)/Step),0,GridN-2);
        for(int32 Y=Y0;Y<=Y1;++Y)for(int32 X=X0;X<=X1;++X)Fn(FIntPoint(X,Y));
    };
    for(const auto& Cut:VerifiedTunnelCuts){
        const FVector2D C(Cut.x,Cut.y);
        Visit(C,C,Cut.length+Cut.half+900.,[&](FIntPoint K){Protected.Add(K);});
    }
    // Protect only the physical river and the narrow bank blend. A DEM cell
    // can hold the waterway, a raised lane and a strip of hillside together.

    const double TileSpan=RegionSize*100./TileWidth;
    for(int32 Section=0;Section<TileWidth*TileWidth;++Section){
        const int32 SX=(CenterX+Section%TileWidth-TileWidth/2+16384)%16384,SY=CenterY+Section/TileWidth-TileWidth/2;
        const FString Path=FPaths::Combine(WorldDir(),TEXT("water-visual-v1"),FString::Printf(TEXT("14-%d-%d.json"),SX,SY));
        const int64 Bytes=IFileManager::Get().FileSize(*Path);
        if(Bytes<=0||Bytes>=4*1024*1024)continue;
        FString Doc;TSharedPtr<FJsonObject> Water;const TArray<TSharedPtr<FJsonValue>>* Reaches=nullptr;
        double X0=0.,Y0=0.;const TSharedPtr<FJsonObject>* Tile=nullptr;
        if(!FFileHelper::LoadFileToString(Doc,*Path)||!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Doc),Water)||!Water.IsValid()||
           !Water->TryGetObjectField(TEXT("tile"),Tile)||!Tile||!Tile->IsValid()||!(*Tile)->TryGetNumberField(TEXT("x"),X0)||
           !(*Tile)->TryGetNumberField(TEXT("y"),Y0)||X0!=SX||Y0!=SY||!Water->TryGetArrayField(TEXT("riverSections"),Reaches)||!Reaches||Reaches->Num()>12500)continue;
        const FVector2D Mid=TileCenter(Section);
        TArray<NRRiver::Section> TileSections;
        for(const auto& Reach:*Reaches){
            const TArray<TSharedPtr<FJsonValue>>* V=nullptr;double F[6]={};bool OK=true;
            if(!Reach.IsValid()||!Reach->TryGetArray(V)||!V||V->Num()!=6)continue;
            for(int32 I=0;I<6;++I)OK&=(*V)[I].IsValid()&&(*V)[I]->TryGetNumber(F[I])&&FMath::IsFinite(F[I])&&F[I]>=0.&&F[I]<=1.;
            const NRRiver::Section R{F[0],F[1],F[2],F[3],F[4],F[5]};
            if(!OK||!R.valid())continue;
            TileSections.Add(R);
        }
        NRRiver::ReachField Field;
        if(!TileSections.IsEmpty()){
            Field.build(TileSections.GetData(),TileSections.Num(),TileSpan,[&](double U,double V){
                return Survey->Height(FVector2D(Mid.X+(.5-V)*TileSpan,Mid.Y+(U-.5)*TileSpan));
            });
        }
        for(int32 SI=0;SI<TileSections.Num();++SI){
            const auto& R=TileSections[SI];
            auto East=[&](double U){return Mid.Y+(U-.5)*TileSpan;};
            const double WZ=SI<int32(Field.levels.size())?Field.levels[SI]:0.;
            Survey->Channels.Add({Mid.X+(.5-R.y0)*TileSpan,Mid.X+(.5-R.y1)*TileSpan,
                East(R.left(R.y0)),East(R.right(R.y0)),East(R.left(R.y1)),East(R.right(R.y1)),WZ,true});
        }
    }
