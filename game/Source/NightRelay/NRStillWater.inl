// A single plane grid per water class ensures adjacent trapezoids agree
// on every shared edge. Fallback footprints use the same surface evaluator.
{
    const TSharedPtr<FJsonObject>* AreaDoc=nullptr;
    const bool HasAreas=WaterDoc->TryGetObjectField(TEXT("areaSections"),AreaDoc)&&AreaDoc&&AreaDoc->IsValid();
    const bool SeaDatum=WaterDatum==TEXT("EGM2008")||WaterDatum==TEXT("mean-sea-level")||
        WaterDatum==TEXT("JGD-orthometric")||WaterDatum==TEXT("regional-orthometric-transition");
    for(int32 KindIndex=0;KindIndex<4;++KindIndex){
        if(KindIndex==3&&Packed.bCarved)continue;
        TArray<NRRiver::Section> Exact;
        if(HasAreas&&KindIndex<3)FWaterBuild::Profiles(**AreaDoc,FString::FromInt(KindIndex),Exact);
        const auto& Areas=Exact.IsEmpty()?Fallback[KindIndex]:Exact;
        if(Areas.IsEmpty())continue;
        const bool Sea=KindIndex==1&&SeaDatum;
        const double FloodZ=12.-ReferenceHeight*100.;
        const FLinearColor Shade=Sea?FLinearColor(.009f,.052f,.146f,1.f):
            KindIndex==3?FLinearColor(.026f,.105f,.073f,1.f):FLinearColor(.012f,.088f,.114f,1.f);

        // Only compute knots touched by clipped fragments. Resolve reference
        // cells in small independent caches so a tile seam cannot thrash I/O.
        constexpr int32 D=NRRiver::ReachField::cells;
        constexpr int32 Pitch=D+1;
        TMap<FIntPoint,FHydroCache> References;
        TArray<double> Levels;Levels.Init(-1.e20,Pitch*Pitch);
        auto Sample=[&](int32 U,int32 V){
            double& Z=Levels[V*Pitch+U];
            if(Z> -1.e19)return Z;
            const double A=double(U)/D,B=double(V)/D;
            const double X=Tile.X+(.5-B)*Span,Y=Tile.Y+(A-.5)*Span;
            Z=GroundHeight(X,Y,true)+(KindIndex==3?3.2:12.);
            if(KindIndex==2){
                const auto LL=LatLon(RiverTX+FMath::Clamp(A,1.e-7,1.-1.e-7),RiverTY+FMath::Clamp(B,1.e-7,1.-1.e-7));
                const FIntPoint Cell(FMath::FloorToInt(LL.X*8.),FMath::FloorToInt(LL.Y*8.));
                auto* Cache=References.Find(Cell);
                if(!Cache)Cache=&References.Add(Cell,FHydroCache(WorldDirectory));
                double Lake=0.,Depth=0.;
                if(Cache->LakeReference(LL,Lake,Depth)){
                    const double Surface=(Lake-ReferenceHeight)*100.+12.;
                    if(FMath::Abs(Z-Surface)<=300.)Z=FMath::Max(Z,Surface);
                }
            }
            return Z;
        };
        FWaterBuild::Sheet(Channels,Areas,Tile,Span,Sea?16:D,[&](FVector2D UV,double X,double Y){
            FVector Normal=FVector::UpVector,Along=FVector::RightVector;
            double Z=FloodZ;
            if(!Sea){
                const double A=FMath::Clamp(UV.X,0.,1.)*D,B=FMath::Clamp(UV.Y,0.,1.)*D;
                const int32 I=FMath::Min(D-1,int32(A)),J=FMath::Min(D-1,int32(B));
                const double U=A-I,V=B-J;
                const double L=Sample(I,J),R=Sample(I+1,J),S=Sample(I,J+1),T=Sample(I+1,J+1);
                Z=U+V<=1.?L+(R-L)*U+(S-L)*V:T+(S-T)*(1.-U)+(R-T)*(1.-V);
                const double GX=FMath::Lerp(L-S,R-T,U)*D/Span,GY=FMath::Lerp(R-L,T-S,V)*D/Span;
                Normal=FVector(-GX,-GY,1.).GetSafeNormal();
                Along=FVector(0.,1.,GY).GetSafeNormal();
            }
            Channels.Vertex(FVector(X,Y,Z),Normal,FVector2D(Y*.001,X*.001),Shade,Along);
        });
    }
    #include "NRWaterBed.inl"
}
