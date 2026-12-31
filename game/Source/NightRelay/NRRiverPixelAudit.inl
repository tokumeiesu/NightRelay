    if(FParse::Param(FCommandLine::Get(),TEXT("NRRiverPixelAudit"))){
        int32 ViewW=0,ViewH=0;PC->GetViewportSize(ViewW,ViewH);
        const TArray<FVector2D> Pixels{{.55,.32},{.58,.42},{.64,.52},{.68,.60},{.74,.64},{.79,.69},{.82,.77},{.89,.79},{.61,.58},{.58,.52},{.50,.56},{.52,.69},{.79,.47},{.84,.40},{.91,.44}};
        struct PixelHit { double D=1.e20; FVector At=FVector::ZeroVector; FString Mesh; };
        for(const auto& PU:Pixels){
            FVector Ray0,Dir;if(ViewW<100||ViewH<100||!PC->DeprojectScreenPositionToWorld(PU.X*ViewW,PU.Y*ViewH,Ray0,Dir))continue;
            const FVector Ray1=Ray0+Dir*20000.;
            PixelHit Front,Land,WaterHit;
            for(TObjectIterator<UProceduralMeshComponent> It;It;++It){
                UProceduralMeshComponent* Comp=*It;
                if(!IsValid(Comp)||Comp->GetWorld()!=GetWorld()||!Comp->IsRegistered()||!Comp->IsVisible()||
                    !FMath::LineBoxIntersection(Comp->Bounds.GetBox().ExpandBy(2.),Ray0,Ray1,Ray1-Ray0))continue;
                const bool IsTerrain=Comp->ComponentHasTag(TEXT("NRDriveTerrain")),WaterType=Comp->ComponentHasTag(TEXT("NRWaterVisual"));
                const FString Type=IsTerrain?TEXT("drive-terrain"):WaterType?TEXT("water"):
                  Comp->ComponentHasTag(TEXT("NRRoadDeck"))?TEXT("road-deck"):Comp==NearPhotoMesh.Get()?TEXT("near-photo"):
                    Comp->ComponentHasTag(TEXT("NRStreetRoad"))?TEXT("street"):TEXT("other");
                for(int32 Sec=0;Sec<Comp->GetNumSections();++Sec){
                    auto* MS=Comp->GetProcMeshSection(Sec);if(!MS||!Comp->IsMeshSectionVisible(Sec))continue;
                    const auto& VV=MS->ProcVertexBuffer;const auto& II=MS->ProcIndexBuffer;const auto Transform=Comp->GetComponentTransform();
                    for(int32 J=0;J+2<II.Num();J+=3){
                        if(!VV.IsValidIndex(II[J])||!VV.IsValidIndex(II[J+1])||!VV.IsValidIndex(II[J+2]))continue;
                        FVector Hit,Normal;const auto ProbeA=Transform.TransformPosition(VV[II[J]].Position),ProbeB=Transform.TransformPosition(VV[II[J+1]].Position),C=Transform.TransformPosition(VV[II[J+2]].Position);
                        if(!FMath::SegmentTriangleIntersection(Ray0,Ray1,ProbeA,ProbeB,C,Hit,Normal)&&!FMath::SegmentTriangleIntersection(Ray0,Ray1,C,ProbeB,ProbeA,Hit,Normal))continue;
                        const double D=FVector::DistSquared(Ray0,Hit);
                        auto Record=[&](PixelHit& Target){if(D<Target.D){Target.D=D;Target.At=Hit;Target.Mesh=Type+TEXT("/")+(Comp->GetMaterial(Sec)?Comp->GetMaterial(Sec)->GetName():TEXT("none"));}};
                        Record(Front);if(IsTerrain)Record(Land);if(WaterType)Record(WaterHit);
                    }
                }
            }
            const FVector2D LatLonHit=GeographicPosition(Front.At);
            UE_LOG(LogTemp,Display,TEXT("NightRelay river-pixel | %.2f %.2f | front %s XY %.3f %.3f Z %.2f | latlon %.8f %.8f | terrain %s Z %.2f | water %s Z %.2f"),
              PU.X,PU.Y,*Front.Mesh,Front.At.X,Front.At.Y,Front.At.Z,LatLonHit.X,LatLonHit.Y,*Land.Mesh,Land.At.Z,*WaterHit.Mesh,WaterHit.At.Z);
        }
    }