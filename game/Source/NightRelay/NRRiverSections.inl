// Supplemental to legacy water strips. Uses the exact same smoothed
// NRRiver::ReachField as TerrainTiles and NearPhotoMesh.
// Vertical concrete seawall embankments have been permanently retired.
bool HasRiverSections=false;
const TArray<TSharedPtr<FJsonValue>>* Sections=nullptr;
if(Root->TryGetArrayField(TEXT("riverSections"),Sections)&&Sections&&Sections->Num()>0&&Sections->Num()<=12500){
    FNRMeshData Channels;bool AllValid=true;
    constexpr int32 RiverBins=128;
    TArray<NRRiver::Section> RiverProfiles;
    TArray<int32> RiverIndex[RiverBins];
    auto RiverBin=[&](double V){return FMath::Clamp(FMath::FloorToInt(V*RiverBins),0,RiverBins-1);};
    for(const auto& Token:*Sections){
        const TArray<TSharedPtr<FJsonValue>>* Values=nullptr;double Args[6]={};bool Good=true;
        if(!Token.IsValid()||!Token->TryGetArray(Values)||!Values||Values->Num()!=6){AllValid=false;break;}
        for(int32 Z=0;Z<6;++Z)Good&=(*Values)[Z].IsValid()&&(*Values)[Z]->TryGetNumber(Args[Z])&&FMath::IsFinite(Args[Z])&&Args[Z]>=0&&Args[Z]<=1;
        NRRiver::Section Reach{Args[0],Args[1],Args[2],Args[3],Args[4],Args[5]};
        if(!Good||!Reach.valid()){AllValid=false;break;}
        const int32 K=RiverProfiles.Add(Reach);
        for(int32 J=RiverBin(Reach.y0);J<=RiverBin(Reach.y1);++J)RiverIndex[J].Add(K);
    }
    if(AllValid&&!RiverProfiles.IsEmpty()){
        auto Wet=[&](double U,double V){
            if(U<0.||U>1.||V<0.||V>1.)return false;
            for(int32 K:RiverIndex[RiverBin(V)]){const auto& S=RiverProfiles[K];if(V>=S.y0&&V<=S.y1&&U>=S.left(V)&&U<=S.right(V))return true;}
            return false;
        };
        const auto& RawGround=(CollisionHeights.Num()==Heights.Num())?CollisionHeights:Heights;
        auto EvalRawDEM=[&](double U,double V){
            const double North=Center.X+(.5-V)*Span,East=Center.Y+(U-.5)*Span;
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
        if(RiverBedsApplied.Contains(Section))Field.build(RiverProfiles.GetData(),RiverProfiles.Num(),Span,EvalRawDEM);
        // Smooth water surface elevation at (u,v) using the containing section's reach level.
        auto GetWaterLevel=[&](int32 SecIdx,double U,double V)->double{
            if(!RiverBedsApplied.Contains(Section))return EvalRawDEM(U,V)+3.25;
            return Field.levels[SecIdx];
        };
        for(int32 SecIdx=0;SecIdx<RiverProfiles.Num();++SecIdx){
            const auto& S=RiverProfiles[SecIdx];
            const double Width=FMath::Max(S.r0-S.l0,S.r1-S.l1)*Span;
            const double Length=FMath::Max(S.y1-S.y0,FMath::Max(FMath::Abs(S.l1-S.l0),FMath::Abs(S.r1-S.r0)))*Span;
            const int NX=FMath::Clamp(FMath::CeilToInt(Width/1240.),1,192);
            const int NY=FMath::Clamp(FMath::CeilToInt(Length/980.),1,240);
            if(Channels.V.Num()+(NX+1)*(NY+1)>46200){AllValid=false;break;}
            const double WaterZ=GetWaterLevel(SecIdx,(S.l0+S.r0+S.l1+S.r1)*.25,(S.y0+S.y1)*.5);
            for(int J=0;J<=NY;++J){
                const double BankT=double(J)/NY;
                const double Left=FMath::Lerp(S.l0,S.l1,BankT),Right=FMath::Lerp(S.r0,S.r1,BankT);
                const double WaterV=FMath::Lerp(S.y0,S.y1,BankT);
                const double X=Center.X+(.5-WaterV)*Span;
                for(int I=0;I<=NX;++I){
                    const double WaterU=FMath::Lerp(Left,Right,double(I)/NX);
                    const double Y=Center.Y+(WaterU-.5)*Span;
                    const int32 K=Channels.V.Num();
                    Channels.Vertex(FVector(X,Y,WaterZ),FVector::UpVector,FVector2D(Y*.001,X*.001),
                        FLinearColor(.024f,.091f,.069f,float(FMath::Min(1.,FMath::Min(I,NX-I)*Width/(NX*260.)))),FVector::RightVector);
                    if(I&&J)Channels.I.Append({K-NX-2,K-1,K-NX-1,K-NX-1,K-1,K});
                }
            }
        }
    }
    if(AllValid&&!Channels.I.IsEmpty()){
        Water.Append(MoveTemp(Channels));HasRiverSections=true;
    }
}
