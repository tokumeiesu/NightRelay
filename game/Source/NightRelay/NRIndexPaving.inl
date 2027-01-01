// Build on the same cadence as the street obstacles. Publish both views
// together so supports never see half a junction on a streaming update.
if(S.Phase==8){
    while(S.Cursor<S.Sources.Num()){
        auto* Source=S.Sources[S.Cursor].Get();
        // Bridge approaches may hide their collision floor and display a
        // slightly lifted skin in the final asphalt section. Index only that
        // visible surface, never both heights or the concrete sidewalk.
        const int32 Visible=Source&&Source->ComponentHasTag(TEXT("NRPavingFinish"))?Source->GetNumSections()-1:0;
        const auto* Section=Source&&Visible>=0&&Source->IsMeshSectionVisible(Visible)?
            Source->GetProcMeshSection(Visible):nullptr;
        if(Section){
            const auto& V=Section->ProcVertexBuffer;
            const auto& Indices=Section->ProcIndexBuffer;
            const auto& Transform=Source->GetComponentTransform();
            while(S.Piece+2<Indices.Num()){
                const auto A=Indices[S.Piece],B=Indices[S.Piece+1],C=Indices[S.Piece+2];
                S.Piece+=3;
                if(V.IsValidIndex(A)&&V.IsValidIndex(B)&&V.IsValidIndex(C)){
                    auto& Surface=S.PendingPavement;
                    const int32 Start=Surface.Faces.Num();
                    Surface.Add(Transform.TransformPosition(V[A].Position),Transform.TransformPosition(V[B].Position),
                                Transform.TransformPosition(V[C].Position),S.Origin,NRStreets::Scope+600.);
                    if(Surface.Faces.Num()>Start&&CityAsphaltMaterial)
                        Surface.RememberFinish(V[A],V[B],V[C]);
                }
                if((S.Piece%144)==0&&FPlatformTime::Seconds()>Limit)return;
            }
        }
        ++S.Cursor;S.Piece=0;
        if(FPlatformTime::Seconds()>Limit)return;
    }
    S.Sources.Reset();
    S.WalkJobs.Reset();
    const auto OriginCell=NRDriveSpace::FNetwork::Cell(S.Origin);
    TSet<int32> Seen;
    for(int32 X=-11;X<=11;++X)for(int32 Y=-11;Y<=11;++Y)
        if(const auto* Bucket=CorridorGraph.SidewalkBins.Find(OriginCell+FIntPoint(X,Y)))for(int32 Id:*Bucket){
            if(Seen.Contains(Id)||!CorridorGraph.Sidewalks.IsValidIndex(Id))continue;
            Seen.Add(Id);
            const auto& W=CorridorGraph.Sidewalks[Id];
            if(!W.Plant||W.Bridge||(FVector2D(W.InA)-S.Origin).SizeSquared()>FMath::Square(18400.))continue;
            S.WalkJobs.Add(Id);
        }
    S.WalkJobs.Sort([&](int32 A,int32 B){
        return (FVector2D(CorridorGraph.Sidewalks[A].InA)-S.Origin).SizeSquared()<
               (FVector2D(CorridorGraph.Sidewalks[B].InA)-S.Origin).SizeSquared();
    });
    S.Phase=35;S.Cursor=0;
}
