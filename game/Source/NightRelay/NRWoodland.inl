// Stream tree stands independently from the much smaller blade/clump ring.
// Terrain, planting and clearances consume the current published generation.
auto SectionOf=[&](V P){
    return FMath::FloorToInt((RegionSize*50.-P.X)/Span)*TileWidth+FMath::FloorToInt((P.Y+RegionSize*50.)/Span);
};
auto HabitatAt=[&](V P)->uint8{
    if(FMath::Max(FMath::Abs(P.X),FMath::Abs(P.Y))>=Limit)return NRBiome::Unknown;
    const double East=(P.Y+RegionSize*50.)/Span,South=(RegionSize*50.-P.X)/Span;
    const int X=FMath::FloorToInt(East),Y=FMath::FloorToInt(South);
    const auto* Region=Cache.Regions.Find(Y*TileWidth+X);
    if(!Region||Region->Grid.IsEmpty())return NRBiome::Unknown;
    const int I=FMath::Clamp(int((South-Y)*State::Side),0,State::Side-1)*State::Side+
                FMath::Clamp(int((East-X)*State::Side),0,State::Side-1);
    return Region->Grid[I];
};
auto AreaStamp=[&](FIntPoint Cell,double Size){
    uint32 Rev=HashCombineFast(uint32(PavingGeneration),uint32(RegionEpoch));
    for(int K=0;K<4;K++){
        const int SectionId=SectionOf(V((Cell.X+(K&1))*Size,(Cell.Y+(K>>1))*Size,0.));
        if(auto* Area=Cache.Regions.Find(SectionId))Rev=HashCombineFast(Rev,Area->Done);
    }
    return Rev|1u;
};
auto Plantable=[&](V P,double Margin){
    const FVector2D XY(P);double Walk=0.;
    if(CorridorGraph.Driving.Occupied(XY,P.Z,Margin,300.)||
       CorridorGraph.Driving.InMedian(XY,P.Z,Margin)||
       CorridorGraph.WalkAt(XY,P.Z,Walk,Margin)||CorridorGraph.IsOverWater(XY))return false;
    double Water=0.;bool Wide=false;
    if(SwimSurface(P,Water,Wide)&&Water>P.Z-4.)return false;
    return true;
};
constexpr double WoodCell=4800.;
const FIntPoint ForestCenter(FMath::FloorToInt(Focus.X/WoodCell),FMath::FloorToInt(Focus.Y/WoodCell));
for(auto It=Cache.Stands.CreateIterator();It;++It){
    if(FMath::Abs(It.Key().X-ForestCenter.X)>10||FMath::Abs(It.Key().Y-ForestCenter.Y)>10)It.RemoveCurrent();
}
const double Cutoff=FPlatformTime::Seconds()+.00096;
int32 PlotsBuilt=0;
bool MoreForest=false;
auto GrowStand=[&](FIntPoint Key){
    const V Mid((Key.X+.5)*WoodCell,(Key.Y+.5)*WoodCell,0.);
    if(FMath::Max(FMath::Abs(Mid.X),FMath::Abs(Mid.Y))>Limit+WoodCell*.5||
        V::DistSquared2D(Mid,Focus)>FMath::Square(43500.))return;
    const uint32 Stamp=AreaStamp(Key,WoodCell);
    auto& Patch=Cache.Stands.FindOrAdd(Key);
    if(Patch.Stamp==Stamp)return;
    if(PlotsBuilt>=8||FPlatformTime::Seconds()>Cutoff){MoreForest=true;return;}
    Patch.Bed.Reset();Patch.Stamp=Stamp;PlotsBuilt++;
    const uint32 Origin=HashCombineFast(GetTypeHash(Key),HashCombineFast(uint32(CenterX),uint32(CenterY)));
    FNRPlanting Trees;
    // One jittered sample per 6 m, not one tree per source pixel.
    for(int I=0;I<64;I++){
        const uint32 Seed=HashCombineFast(Origin,uint32(I));
        FRandomStream Stream(int32(Seed+17u));
        V P((Key.X*8+(I&7)+Stream.FRandRange(.13f,.87f))*600.,
            (Key.Y*8+(I>>3)+Stream.FRandRange(.13f,.87f))*600.,0.);
        const uint8 Kind=HabitatAt(P);
        if(Kind!=NRBiome::Wood&&Kind!=NRBiome::Brush)continue;
        if(Kind==NRBiome::Brush&&Seed%6u!=0u)continue;
        P.Z=GroundHeight(P.X,P.Y,true);
        if(!Plantable(P,104.))continue;
        const double DX=GroundHeight(P.X+125.,P.Y,true)-P.Z,DY=GroundHeight(P.X,P.Y+125.,true)-P.Z;
        if(DX*DX+DY*DY>FMath::Square(154.))continue;
        const double Height=(Kind==NRBiome::Wood?1060.:510.)*Stream.FRandRange(.59f,1.47f);
        if(V::DistSquared2D(P,Focus)<FMath::Square(18900.)){
            FHitResult Hit;
            if(GetWorld()->LineTraceSingleByChannel(Hit,P+V(0,0,Height+100.),P-V(0,0,380.),ECC_Visibility,
                FCollisionQueryParams(SCENE_QUERY_STAT(NRCanopy),true,Pawn))){
                if(!Hit.GetComponent()||!Hit.GetComponent()->ComponentHasTag(TEXT("NRDriveTerrain")))continue;
                P.Z=Hit.ImpactPoint.Z;
            }
        }
        P.Z-=FMath::Min(25.,.07*(FMath::Abs(DX)+FMath::Abs(DY)));
        Trees.Tree(P,Height,Height*Stream.FRandRange(.48f,.84f),Seed);
    }
    if(!Trees.Items.IsEmpty()){
        Patch.Bed=MakeShared<FNRPlantLease>();
        Grove.Submit(this,MoveTemp(Trees),Patch.Bed);
    }
};
for(int R=0;R<=10&&!MoreForest;R++){
    for(int X=-R;X<=R&&!MoreForest;X++){
        GrowStand(ForestCenter+FIntPoint(X,-R));if(R>0)GrowStand(ForestCenter+FIntPoint(X,R));
        if(FMath::Abs(X)<R){
            GrowStand(ForestCenter+FIntPoint(R,X));GrowStand(ForestCenter+FIntPoint(-R,X));
        }
    }
}
