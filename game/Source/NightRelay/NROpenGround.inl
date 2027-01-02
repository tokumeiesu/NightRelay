// Registered DEMs live outside the save and game package. These descriptors
// contain only a tile address and immutable digest, never an arbitrary path.
void ANRGameMode::ReceiveOpenGrid(const FJsonObject& Row,int32 Section,int32 TileX,int32 TileY){
    const TSharedPtr<FJsonObject>* O=nullptr;double Side=0.;
    if(Section<0||Section>=TileWidth*TileWidth||TileGrid<2||
       !Row.TryGetObjectField(TEXT("openGround"),O)||!O||!O->IsValid())return;
    FOpenGrid Grid;Grid.TileX=TileX;Grid.TileY=TileY;
    if(!(*O)->TryGetStringField(TEXT("token"),Grid.Token)||!NROpenVolume::IsKey(Grid.Token)||
       !(*O)->TryGetNumberField(TEXT("side"),Side)||!FMath::IsFinite(Side)||Side<65||Side>4097||Side!=int32(Side)||
       !(*O)->TryGetNumberField(TEXT("pitch"),Grid.Pitch)||!FMath::IsFinite(Grid.Pitch)||Grid.Pitch<.02||Grid.Pitch>150)return;
    double Existing=TerrainSource.Contains(TEXT("DEM5A"))?5.:TerrainSource.Contains(TEXT("DEM10B"))?10.:
        TerrainSource.Contains(TEXT("FABDEM"))?30.:0.;
    double BasePitch=0.;
    if((*O)->TryGetNumberField(TEXT("basePitch"),BasePitch)&&FMath::IsFinite(BasePitch)&&BasePitch>=0.&&BasePitch<=150.)Existing=BasePitch;
    if(Existing>0.&&Grid.Pitch>Existing+.01)return;
    const TArray<TSharedPtr<FJsonValue>>* Resolution=nullptr;
    if(Existing>0.&&(*O)->TryGetArrayField(TEXT("surveyPitch"),Resolution)&&Resolution&&Resolution->Num()<=64){
        Grid.RejectLayer.Add(1);
        bool Reject=false;
        for(const auto& V:*Resolution){
            double M=0.;
            const bool Worse=!V.IsValid()||!V->TryGetNumber(M)||!FMath::IsFinite(M)||M<=0.||M>Existing+.01;
            Grid.RejectLayer.Add(Worse?1:0);Reject|=Worse;
        }
        if(!Reject)Grid.RejectLayer.Reset();
    }
    Grid.Side=int32(Side);
    Grid.Anchored=(*O)->TryGetNumberField(TEXT("offset"),Grid.Offset)&&FMath::IsFinite(Grid.Offset)&&FMath::Abs(Grid.Offset)<180.;
    const auto* Prior=OpenSurveys.Find(Section);
    if(Prior&&(Prior->Token==Grid.Token||Prior->Pitch<Grid.Pitch))return;
    OpenSurveys.Add(Section,MoveTemp(Grid));ReliefFocus.Remove(Section);
}
void ANRGameMode::CommitOpenHeights(int32 Section,UProceduralMeshComponent* Mesh){
    CommitWater(Section,Mesh);
    if(auto* Next=NewOpenHeights.Find(Mesh))OpenHeights.Add(Section,MoveTemp(*Next));
    else OpenHeights.Remove(Section);
    NewOpenHeights.Remove(Mesh);
    for(auto It=NewOpenHeights.CreateIterator();It;++It)if(!It.Key().IsValid())It.RemoveCurrent();
}
void ANRGameMode::FocusOpenGround(const FVector& Eye){
    if(OpenSurveys.IsEmpty()||bTunnelLocalGeo||!HasTerrain()||TileWidth<1||TileGrid<2)return;
    const double Now=FPlatformTime::Seconds();if(Now<NextReliefAt)return;NextReliefAt=Now+1.5;
    const FVector2D Here(Eye);const double Radius=RegionSize*50./TileWidth;
    for(const auto& Row:OpenSurveys){
        const int32 Section=Row.Key;
        if(!TerrainTiles.Contains(Section)||FarTerrain.Contains(Section)||TerrainBakePending(Section,true))continue;
        const auto Delta=Here-TileCenter(Section);
        if(FMath::Max(FMath::Abs(Delta.X),FMath::Abs(Delta.Y))>Radius+24500.)continue;
        if(auto* Old=ReliefFocus.Find(Section)){
            if(Row.Value.Pitch>=12.||FVector2D::DistSquared(*Old,Here)<FMath::Square(13600.))continue;
        }
        ReliefFocus.Add(Section,Here);RequestTerrainBake(Section,true,true);
        NextReliefAt=Now+2.5;break;
    }
}
