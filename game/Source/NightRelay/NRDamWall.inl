// Shared crest datum for every segment in one mapped dam. Render the body
// separately from the water so water contacts never treat a wall as a lake.
if(S.Phase==6){
    while(S.DamCursor<S.Dams.Num()&&S.DamBody.V.Num()<23800){
        if(FPlatformTime::Seconds()>Limit)return;
        const int32 DamIndex=S.Dams[S.DamCursor];
        if(!RoadFixtureRows.IsValidIndex(DamIndex)){++S.DamCursor;S.DamPiece=0;continue;}
        const auto& DamRow=RoadFixtureRows[DamIndex];
        const bool LowWeir=DamRow.Use==TEXT("weir"),EarthFill=DamRow.Symbol==TEXT("earth");
        if((!LowWeir&&DamRow.Use!=TEXT("dam"))||!DamRow.Shape.IsValidIndex(S.DamPiece+1)){
            ++S.DamCursor;S.DamPiece=0;continue;
        }
        const double CrownHalf=FMath::Clamp(DamRow.MappedHeight*50.,45.,2400.);
        if(!S.DamPiece){
            double High=-1.e15,Low=1.e15,DeckSum=0.;int32 DeckN=0;
            for(const FVector2D& GeoPoint:DamRow.Shape){
                FVector Sample;
                if(!LocalPosition(GeoPoint,Sample))continue;
                const FVector2D CenterPoint(Sample);
                const double Tz=Terrain(CenterPoint);
                if(!FMath::IsFinite(Tz))continue;
                High=FMath::Max(High,Tz);Low=FMath::Min(Low,Tz);
                double SurfaceZ=0.,GapM=0.;
                if(S.Pavement.Sample(CenterPoint,85.,SurfaceZ,GapM)&&FMath::Abs(SurfaceZ-Tz)<1800.){
                    DeckSum+=SurfaceZ;++DeckN;
                }
            }
            if(High<Low){++S.DamCursor;continue;}
            const double Given=(DamRow.HydroLevel-ReferenceHeight)*100.;
            S.DamCrest=Low+FMath::Clamp(High-Low,LowWeir?63.:125.,LowWeir?260.:9000.);
            if(Given>=Low-200.&&Given<=High+FMath::Max(1800.,DamRow.HydroRise*100.))S.DamCrest=Given;
            if(DeckN)S.DamCrest=DeckSum/DeckN-10.;
        }
        const int32 DamEdge=S.DamPiece++;
        FVector DamP,DamQ;
        if(!LocalPosition(DamRow.Shape[DamEdge],DamP)||!LocalPosition(DamRow.Shape[DamEdge+1],DamQ))continue;
        const FVector2D DA(DamP),DB(DamQ);
        const double LenM=(DB-DA).Size();
        if(LenM<4.||LenM>400000.||Distance(S.Origin,DA,DB)>Range+2400.)continue;
        const FVector2D DX=(DB-DA)/LenM,DY(-DX.Y,DX.X);
        auto Joint=[&](int32 At,int32 Adjacent){
            FVector JPrev,JNext;
            if(!DamRow.Shape.IsValidIndex(Adjacent)||!LocalPosition(DamRow.Shape[At],JPrev)||!LocalPosition(DamRow.Shape[Adjacent],JNext))return DY;
            const auto Other=FVector2D(Adjacent>At?JNext-JPrev:JPrev-JNext).GetSafeNormal();
            const auto Bis=(DY+FVector2D(-Other.Y,Other.X)).GetSafeNormal();
            const double Scale=FVector2D::DotProduct(Bis,DY);
            return Scale>.62?Bis/Scale:DY;
        };
        const FVector2D JStart=Joint(DamEdge,DamEdge-1),JEnd=Joint(DamEdge+1,DamEdge+2);
        const int32 Pieces=FMath::Clamp(FMath::CeilToInt(LenM/650.),1,768);
        const double MidT=TAlong(S.Origin,DA,DB),MarginT=(Range+2400.)/LenM;
        const int32 FirstDam=FMath::Clamp(FMath::FloorToInt((MidT-MarginT)*Pieces),0,Pieces);
        const int32 LastDam=FMath::Clamp(FMath::CeilToInt((MidT+MarginT)*Pieces),0,Pieces);
        struct FDamSlice {FVector Top[2],Toe[2];bool Clear[2]{};};
        FDamSlice PrevSlice{};
        for(int32 Part=FirstDam;Part<=LastDam&&S.DamBody.V.Num()<23800;++Part){
            const double Frac=double(Part)/Pieces;
            const auto Midpoint=FMath::Lerp(DA,DB,Frac),AcrossDam=FMath::Lerp(JStart,JEnd,Frac);
            double Crest=S.DamCrest,PavingZ=0.,GapCm=0.;
            if(S.Pavement.Sample(Midpoint,55.,PavingZ,GapCm)&&FMath::Abs(Crest-PavingZ)<1900.)Crest=PavingZ-12.;
            FDamSlice Slice{};
            for(int SideIndex=0;SideIndex<2;++SideIndex){
                const auto Outward=AcrossDam*(SideIndex?1.:-1.);
                const FVector2D Lip=Midpoint+Outward*CrownHalf;
                const bool HasDeck=S.Pavement.Sample(Lip,75.,PavingZ,GapCm)&&FMath::Abs(Crest-PavingZ)<1900.;
                const double LipZ=HasDeck?FMath::Min(Crest,PavingZ-12.):Crest;
                const double Valley=Terrain(Lip+Outward*(LowWeir?255.:1150.));
                const double Rise=FMath::Clamp(DamRow.HydroRise>0.?DamRow.HydroRise*100.:LipZ-Valley,65.,LowWeir?560.:34000.);
                const double Batter=EarthFill?.92:LowWeir?.45:.32;
                FVector2D Toe= Lip+Outward*FMath::Min(Rise*Batter,EarthFill?5600.:2800.);
                if(S.Pavement.Sample(Toe,48.,PavingZ,GapCm)&&PavingZ+155.<LipZ)Toe=Lip+Outward*25.;
                Slice.Top[SideIndex]=FVector(Lip,LipZ);
                Slice.Toe[SideIndex]=FVector(Toe,FMath::Min3(Terrain(Toe)-95.,Valley-70.,LipZ-Rise-35.));
                Slice.Clear[SideIndex]=!HasDeck&&!LowWeir&&Terrain(Lip)<LipZ+10.;
            }
            if(Part>FirstDam){
                Panel(S.DamBody,PrevSlice.Top[0],Slice.Top[0],Slice.Top[1],PrevSlice.Top[1],Granite);
                for(int SideIndex=0;SideIndex<2;++SideIndex){
                    const FVector L=PrevSlice.Top[SideIndex],R=Slice.Top[SideIndex];
                    const FVector BL=PrevSlice.Toe[SideIndex],BR=Slice.Toe[SideIndex];
                    const FLinearColor FaceTint=EarthFill?FLinearColor(.136f,.147f,.084f):((Part&1)?FLinearColor(.263f,.246f,.213f):FLinearColor(.247f,.236f,.207f));
                    Panel(S.DamBody,BL,BR,R,L,FaceTint,SideIndex!=0);
                    const FVector Normal=FVector(DY,0.)*(SideIndex?1.:-1.);
                    if(PrevSlice.Clear[SideIndex]&&Slice.Clear[SideIndex]){
                        Beam(S.DamBody,L-Up*9.,R-Up*9.,Normal*15.,64.,Slab,true);
                        Beam(S.Mesh,L+Up*89.,R+Up*89.,Normal*4.,5.,Alloy);
                        Beam(S.Mesh,L+Up*54.,L+Up*54.+FVector(DX,0.)*7.,Normal*5.,40.,Alloy,true);
                    }
                    if(!EarthFill&&!LowWeir&&(R-BR).Size()>260.){
                        const FVector T=FVector(DX,0.)*8.;
                        Panel(S.Mesh,R-T+Normal*2.,R+T+Normal*2.,BR+T+Normal*2.,BR-T+Normal*2.,Reveal,SideIndex==0);
                    }
                }
                if(DamEdge==0&&Part==1)Panel(S.DamBody,PrevSlice.Toe[0],PrevSlice.Toe[1],PrevSlice.Top[1],PrevSlice.Top[0],Slab,true);
                if(DamEdge+2==DamRow.Shape.Num()&&Part==Pieces)Panel(S.DamBody,Slice.Toe[0],Slice.Toe[1],Slice.Top[1],Slice.Top[0],Slab);
            }
            PrevSlice=Slice;
        }
    }
}
