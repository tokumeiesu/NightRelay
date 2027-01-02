// Landing at source frame 123 starts a surface-bound front. Integrate the
// distance crossed since the previous tick, even on a long render frame.
void ANRCharacter::StepGroundWave(double Age){
    using Pulse=NRCombat::FGroundWave;
    auto& W=Action.Wave;
    if(W.Front.Num()!=Pulse::Sectors||W.Advanced>=Pulse::Outer||Age<=0.)return;
    const auto Center=Action.Slam;
    const double Reach=Pulse::Radius(Age);
    if(Reach<=W.Advanced||(Reach<W.Advanced+10.&&Reach<Pulse::Outer))return;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(NRShockPath),true,this);
    FCollisionObjectQueryParams Scenery;
    Scenery.AddObjectTypesToQuery(ECC_WorldStatic);Scenery.AddObjectTypesToQuery(ECC_WorldDynamic);
    const FVector Up(0.,0.,1.);
    // Probe one radial strip at a time. An upper walkway, a drop or
    // a wall ends a sector instead of projecting the effect through it.
    while(W.Built<Pulse::Steps&&W.Built*Pulse::Step<Reach){
        const int32 K=++W.Built;
        for(int32 I=0;I<Pulse::Sectors;++I){
            auto& Row=W.Front[I];Row.Z[K]=Row.Z[K-1];
            if(Row.End<=(K-1)*Pulse::Step)continue;
            const auto Dir=Pulse::Ray(I);
            const auto From=Center+Dir*((K-1)*Pulse::Step)+Up*Row.Z[K-1];
            const auto To=From+Dir*Pulse::Step;
            FHitResult Ground;
            if(!GetWorld()->LineTraceSingleByObjectType(Ground,To+Up*32.,To-Up*41.,Scenery,Query)||
               Ground.bStartPenetrating||Ground.ImpactNormal.Z<.62||
               FMath::Abs(Ground.ImpactPoint.Z-From.Z)>30.){
                Row.End=(K-1)*Pulse::Step;continue;
            }
            Row.Z[K]=Ground.ImpactPoint.Z-Center.Z;
            FHitResult Obstacle;
            if(GetWorld()->LineTraceSingleByObjectType(Obstacle,From+Up*32.,Ground.ImpactPoint+Up*32.,Scenery,Query))
                Row.End=(K-1+FMath::Clamp(double(Obstacle.Time),0.,1.))*Pulse::Step;
        }
    }
    // Break only the local component reached by a live sector. Keep the
    // spatial key independent of batching (a street can be one component).
    if(!bNPCPreview)for(int32 I=0;I<Pulse::Sectors;++I){
        const auto& Row=W.Front[I];
        if(W.Advanced>Row.End)continue;
        const FVector A=Center+W.Rim(I,W.Advanced)+Up*32.;
        const FVector B=Center+W.Rim(I,Reach)+Up*32.+Pulse::Ray(I)*2.;
        FHitResult Part;
        if(!NRImpact::Trace(GetWorld(),A,B,Part)||!Part.GetComponent())continue;
        if(Action.Slash.HitParts.Contains(Part.GetComponent()))continue;
        const auto Local=Part.ImpactPoint-Center;
        const FIntVector Key(FMath::RoundToInt(Local.X/58.),FMath::RoundToInt(Local.Y/58.),FMath::RoundToInt(Local.Z/58.));
        if(W.Broken.Contains(Key))continue;
        W.Broken.Add(Key);
        const float Power=float(76.-40.*Reach/Pulse::Outer);
        if(NRImpact::Apply(GetWorld(),Part,Pulse::Ray(I),Power))HitFeedback(Part,Pulse::Ray(I),2);
    }
    TArray<FOverlapResult> Nearby;
    FCollisionObjectQueryParams Bodies;Bodies.AddObjectTypesToQuery(ECC_Pawn);
    GetWorld()->OverlapMultiByObjectType(Nearby,Center+Up*55.,FQuat::Identity,Bodies,
        FCollisionShape::MakeSphere(float(Reach+28.)),Query);
    for(const auto& Found:Nearby){
        auto* Person=Cast<ANRCharacter>(Found.GetActor());
        if(!Person||Person==this||Person->IsHidden()||Person->Inventory.health<=0.||Person->IsTransitManaged()||
           W.Struck.Contains(Person)||Action.Slash.Hit.Contains(Person)||(bNPCPreview&&Opponent.Get()!=Person))continue;
        const FVector Off=Person->GetActorLocation()-Center;
        const double D=FMath::Max(0.,Off.Size2D()-Person->GetSimpleCollisionRadius()*.65);
        if(D>Reach||D+14.<W.Advanced)continue;
        const int32 Index=(FMath::RoundToInt(FMath::Atan2(Off.Y,Off.X)*Pulse::Sectors/(2.*PI))+Pulse::Sectors)%Pulse::Sectors;
        const auto& Ray=W.Front[Index];
        if(D>Ray.End||FMath::Abs(Off.Z-Person->GetSimpleCollisionHalfHeight()-Ray.Level(D))>54.)continue;
        const FVector AimAt=Person->GetActorLocation()-Up*28.;
        FHitResult Edge;
        const auto A=Center+Up*36.;
        if(!GetWorld()->LineTraceSingleByChannel(Edge,A,AimAt,ECC_Visibility,Query)||Edge.GetActor()!=Person)continue;
        if(NRImpact::Trace(GetWorld(),A,AimAt,Edge)&&Edge.GetActor()!=Person)continue;
        W.Struck.Add(Person);
        const double Gain=1.-FMath::Clamp(D/Pulse::Outer,0.,1.);
        const auto Push=(Off.GetSafeNormal2D()+Up*.21).GetSafeNormal();
        ResolveContact(Person,Edge,Push,float((bNPCPreview?10.:21.)*(1.+Gain)),1.);
    }
    W.Advanced=Reach;
}
