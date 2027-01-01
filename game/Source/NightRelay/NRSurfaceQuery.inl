// Index only published geometry. The index borrows the render buffers and
// cannot outlive their components. Both regional water and the short-range
// river overlay use the same query and actor-local coordinates.
namespace NRSurfaceQuery {
inline FIntPoint Bucket(const FVector& P){
    return FIntPoint(FMath::FloorToInt(P.X/3200.),FMath::FloorToInt(P.Y/3200.));
}
}
void ANRGameMode::PublishWater(UProceduralMeshComponent* Component,int32 Slot){
    WaterPatches.RemoveAll([&](const FWaterPatch& A){
        return !A.Component.IsValid()||!IsValid(A.Component->GetOwner())||A.Component.Get()==Component;
    });
    if(!Component)return;
    const auto* Sec=Component->GetProcMeshSection(Slot);if(!Sec)return;
    auto& Patch=WaterPatches.AddDefaulted_GetRef();Patch.Component=Component;Patch.Slot=Slot;
    const auto& Indices=Sec->ProcIndexBuffer;const auto& Vertices=Sec->ProcVertexBuffer;
    for(int K=0;K+2<Indices.Num();K+=3){
        const auto& A=Vertices[Indices[K]].Position;
        const auto& B=Vertices[Indices[K+1]].Position;
        const auto& C=Vertices[Indices[K+2]].Position;
        const auto Lo=NRSurfaceQuery::Bucket(A.ComponentMin(B).ComponentMin(C));
        const auto Hi=NRSurfaceQuery::Bucket(A.ComponentMax(B).ComponentMax(C));
        if(int64(Hi.X-Lo.X+1)*(Hi.Y-Lo.Y+1)>64){Patch.Large.Add(K);continue;}
        for(int X=Lo.X;X<=Hi.X;X++)for(int Y=Lo.Y;Y<=Hi.Y;Y++)
            Patch.Cells.FindOrAdd(FIntPoint(X,Y)).Add(K);
    }
}
bool ANRGameMode::PublishedWaterLevel(const FVector& Point,double& Level,bool RegionalOnly)const{
        bool Found=false;
        for(const auto& Patch:WaterPatches){
            auto* Mesh=Patch.Component.Get();
            if(!Mesh||!IsValid(Mesh->GetOwner())||Mesh->GetOwner()->IsHidden()||!Mesh->IsVisible())continue;
            if(RegionalOnly&&!Mesh->ComponentHasTag(TEXT("NRWaterVisual")))continue;
            const FTransform Xform=Mesh->GetComponentTransform();
            const auto Q=Xform.InverseTransformPosition(Point);
            const auto* List=Patch.Cells.Find(NRSurfaceQuery::Bucket(Q));
            if(!List&&Patch.Large.IsEmpty())continue;
            const auto* Sec=Mesh->GetProcMeshSection(Patch.Slot);if(!Sec||!Sec->bSectionVisible)continue;
            const auto& Indices=Sec->ProcIndexBuffer;const auto& Vertices=Sec->ProcVertexBuffer;
            auto Probe=[&](const TArray<int32>& Group){
                for(int K:Group){
                    if(K<0||K+2>=Indices.Num()||!Vertices.IsValidIndex(Indices[K])||
                       !Vertices.IsValidIndex(Indices[K+1])||!Vertices.IsValidIndex(Indices[K+2]))continue;
                    const auto A=Vertices[Indices[K]].Position;
                    const auto U=Vertices[Indices[K+1]].Position-A,V=Vertices[Indices[K+2]].Position-A;
                    const auto R=Q-A;
                    const double Det=U.X*V.Y-U.Y*V.X;if(FMath::Abs(Det)<.001)continue;
                    const double S=(R.X*V.Y-R.Y*V.X)/Det,T=(U.X*R.Y-U.Y*R.X)/Det;
                    if(S<-.00001||T<-.00001||S+T>1.00001)continue;
                    const double Height=Xform.TransformPosition(A+U*S+V*T).Z;
                    if(!Found||Height>Level)Level=Height;
                    Found=true;
                }
            };
            if(List)Probe(*List);
            Probe(Patch.Large);
        }
        return Found;
}

bool ANRGameMode::SwimSurface(const FVector& P,double& Z,bool& Interior)const{
    Interior=false;
    if(WaterPatches.IsEmpty()||bEarthPreview||!HasTerrain())return false;
    double BoreZ=0.;
    if(BoreFloorNear(P,BoreZ)&&P.Z<GroundHeight(P.X,P.Y))return false;
    if(!PublishedWaterLevel(P,Z))return false;
    Interior=true;
    for(const auto& D:{FVector(135,0,0),FVector(-135,0,0),FVector(0,135,0),FVector(0,-135,0)}){
        double Near=0;
        if(!PublishedWaterLevel(P+D,Near)||FMath::Abs(Near-Z)>47.){Interior=false;break;}
    }
    return true;
}

// Render-derived launches are kept separate from surveyed buoyancy. Many
// DEMs have a flat water surface baked into the terrain, not a lake bed.
bool ANRGameMode::CheckHullWater(FVector Center,double Heading,double& WaterZ,bool Full)const{
    if(bEarthPreview||!HasTerrain())return false;
    const auto Axis=FRotator(0.,Heading,0.).Vector();
    const FVector Cross(-Axis.Y,Axis.X,0);
    double Middle=0.;bool Wide=false;
    if(!SwimSurface(Center,Middle,Wide)||!Wide)return false;
    double Weighted=Middle*3.;int Count=3;
    for(int X=-2;X<=2;X++){
        if(!Full&&(X==-1||X==1))continue;
        for(int Y=-1;Y<=1;Y++){
            if(!Y&&!Full)continue;
            auto Q=Center+Axis*(X*158.)+Cross*(Y*92.);
            double Edge=0.;bool Interior=false;
            if(!SwimSurface(Q,Edge,Interior)||FMath::Abs(Middle-Edge)>32.)return false;
            if(GroundHeight(Q.X,Q.Y,true)>Edge+6.)return false;
            Weighted+=Edge;Count++;
        }
    }
    WaterZ=Weighted/Count;
    return true;
}
bool ANRGameMode::FindInshoreLaunch(const FVector& Near,FVector& Location,FRotator& Rotation,double& WaterZ)const{
    if(IsMapBusy()||bEarthPreview||WaterPatches.IsEmpty())return false;
    auto* PC=GetWorld()->GetFirstPlayerController();
    const double Facing=PC?PC->GetControlRotation().Yaw:0.;
    FCollisionQueryParams Q(SCENE_QUERY_STAT(NRWaterLaunch),true,PC?PC->GetPawn():nullptr);
    for(double Radius:{370.,495.,580.})for(int Pass=0;Pass<20;Pass++){
        const double Heading=Facing+((Pass+1)/2)*18.*(Pass%2?-1.:1.);
        const auto LaunchPoint=Near+FRotator(0,Heading,0).Vector()*Radius;
        for(double Turn:{90.,-90.,0.}){
            const FRotator Dir(0,Heading+Turn,0);
            double Surface=0;
            if(!CheckHullWater(LaunchPoint,Dir.Yaw,Surface,true)||FMath::Abs(Surface-Near.Z)>230.)continue;
            const FVector Float(LaunchPoint.X,LaunchPoint.Y,Surface+70.);
            if(GetWorld()->OverlapBlockingTestByChannel(Float,Dir.Quaternion(),ECC_Pawn,FCollisionShape::MakeBox(FVector(333.,98.,59.)),Q))continue;
            WaterZ=Surface;Location=Float;Rotation=Dir;return true;
        }
    }
    return false;
}
