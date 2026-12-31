// Clearance is a constraint on a structure, never an instruction to raise
// the soil under it. Build a disposable index in solved lower-to-upper order.
static void ProtectUnderpasses(TArray<FBuiltChain>& Chains){
    int32 Levels=0;
    for(const auto& C:Chains)Levels=FMath::Max(Levels,C.DeckLayer);
    if(Levels<=0)return;
    NRDriveSpace::FNetwork Lower;
    for(int32 Level=0;Level<=Levels;++Level){
        if(Level>0)for(auto& C:Chains){
            if(!C.bPromoted||C.DeckLayer!=Level||C.ActiveStart<0)continue;
            for(int32 I=C.ActiveStart;I<=C.ActiveEnd;++I){
                auto& S=C.Stations[I];
                if(S.bLanding)continue;
                const FVector2D Axis(S.Right.Y,-S.Right.X);
                double Floor=-1.e12;
                for(const double T:{-.93,-.46,0.,.46,.93}){
                    const auto P=S.Pos+S.Right*(S.HalfW*T);
                    Lower.Visit(P,[&](const NRDriveSpace::FStrip& Lane){
                        if(!Lane.Inside(P,76.))return;
                        const double Z=Lane.Z(Lane.T(P));
                        const bool Aligned=FMath::Abs(Lane.Dir|Axis)>.85;
                        if((Aligned&&S.Z<Z+236.)||S.Z<Z-42.)return;
                        if(S.Z<Z+125.&&S.bNode)return;
                        Floor=FMath::Max(Floor,Z+(Lane.Has(NRDriveSpace::Embedded)?697.:568.));
                    });
                }
                if(Floor>S.MinimumZ)S.MinimumZ=Floor;
                S.Z=FMath::Max(S.Z,S.MinimumZ);
            }
        }
        for(const auto& C:Chains){
            if(!C.bPromoted||C.DeckLayer!=Level||C.bFoot||C.bNonMotor||C.ActiveStart<0)continue;
            for(int32 J=C.ActiveStart+1;J<=C.ActiveEnd;++J){
                const auto& A=C.Stations[J-1];const auto& B=C.Stations[J];
                Lower.Add(A.Pos,B.Pos,A.HalfW,B.HalfW,A.Z,B.Z,INDEX_NONE,nullptr,
                    (A.bTram||B.bTram?NRDriveSpace::Embedded:0)|(Level?NRDriveSpace::Bridge:0),B.SegLanes);
            }
        }
    }
}
