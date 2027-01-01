// Keep the collision capsule upright on shallow DEM tiles. The visible
// pelvis follows the actual waterline independently of the supporting bed.
void ANRCharacter::UpdateWater(float D){
    auto* Move=GetCharacterMovement();
    auto Leave=[&](){
        if(!bSwimming)return;
        bSwimming=false;Wake->ClearAllMeshSections();
        if(Move->MovementMode==MOVE_Flying){
            Move->Velocity.Z=0;Move->SetMovementMode(MOVE_Falling);
        }
        Torch->SetVisibility(Inventory.torch&&!bNPCPreview&&Inventory.health>0);
    };
    SwimWeight=FMath::FInterpTo(SwimWeight,bSwimming?1.f:0.f,D,9.f);
    if(!Move||IsHidden()||bTransitManaged||Inventory.health<=0||(!bNPCPreview&&!IsPlayerControlled())||
        (Move->MovementMode!=MOVE_Walking&&Move->MovementMode!=MOVE_Falling&&Move->MovementMode!=MOVE_NavWalking&&
         !(bSwimming&&Move->MovementMode==MOVE_Flying))){
        if(Move)Leave();return;
    }
    WaterDelay-=D;
    if(!bSwimming&&WaterDelay>0)return;
    WaterDelay=bNPCPreview?.19f:.065f;
    const auto P=GetActorLocation();auto* GM=GetWorld()->GetAuthGameMode<ANRGameMode>();
    double Z=0;bool Wide=false;
    const double Half=GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
    if(!GM||!GM->SwimSurface(P,Z,Wide)||P.Z-Half>Z+(bSwimming?17.:2.)||P.Z<Z-300.){
        Leave();return;
    }
    FHitResult Bed;FCollisionQueryParams Q(SCENE_QUERY_STAT(NRSwimBed),true,this);
    const bool Supported=GetWorld()->LineTraceSingleByChannel(Bed,FVector(P.X,P.Y,FMath::Max(P.Z,Z+14.)),
        FVector(P.X,P.Y,Z-310.),ECC_Pawn,Q);
    const double Depth=Supported?Z-Bed.ImpactPoint.Z:310.;
    const bool Deck=Supported&&Bed.GetComponent()&&Bed.GetComponent()->ComponentHasTag(TEXT("NRRoadDeck"));
    // At a polygon edge walk out onto the bank. A broad water mask can also
    // represent an ocean draped only centimetres above the source DEM.
    if(Deck||Depth<1.||(!Wide&&Depth<(bSwimming?53.:80.))||
        (Depth<40.&&Supported&&Bed.GetComponent()&&!Bed.GetComponent()->ComponentHasTag(TEXT("NRDriveTerrain")))){
        Leave();return;
    }
    if(!bSwimming){
        bSwimming=true;bTrigger=bAiming=false;Loading=0;Raise=0;PoseDelay=0;
        Torch->SetVisibility(false);Move->SetMovementMode(MOVE_Flying);
        Move->Velocity.Z=0;Move->BrakingDecelerationFlying=225.f;
    }
    Move->MaxFlySpeed=bSprinting?273.f:159.f;
    const double Target=FMath::Max(Z+9.,Z-Depth+Half+3.);
    Move->Velocity.Z=FMath::Clamp((Target-P.Z)*7.5,-164.,231.);
    WaterOffset=float(FMath::Clamp(Z-P.Z,-Half-22.,45.));
    const float Speed=float(Move->Velocity.Size2D());
    Stroke=FMath::Fmod(Stroke+D*(2.27f+FMath::Min(3.83f,.015f*Speed)),float(2*PI));
    SwimClock+=D;
    if(SwimClock>=(bNPCPreview?.085f:.04f)){SwimClock=0;WaterTrail(Z,Speed);}
}
void ANRCharacter::WaterTrail(double Z,float Speed){
    TArray<FVector> V,N;TArray<FVector2D> UV;TArray<FProcMeshTangent> T;TArray<FLinearColor> C;TArray<int32> I;
    const FVector Forward=Speed>12?GetVelocity().GetSafeNormal2D():GetActorForwardVector();
    const FVector Side=FVector::CrossProduct(FVector::UpVector,Forward);
    const double Clock=GetWorld()->GetTimeSeconds(),Motion=FMath::Min(1.,Speed/159.);
    const FVector P(GetActorLocation().X,GetActorLocation().Y,Z+1.76);
    for(int Row=0;Row<4;Row++){
        const double Age=FMath::Frac(Clock*.87+Row*.25);
        const double R=26.+Age*112.,Width=(1.-Age)*(2.6+Motion*2.3);
        const FVector Centre=P-Forward*(Age*Motion*153.-18.*Motion);
        for(int A=0;A<=42;A++){
            const double Theta=2.*PI*A/42.,Ripple=.52+.48*FMath::Sin(Theta*7.+Row+Clock*4.);
            const double Sine=FMath::Sin(Theta),Cosine=FMath::Cos(Theta);
            const auto Radial=Forward*(Cosine*(1.-.46*Motion))+Side*Sine;
            const float White=float((1.-Age)*(.22+.65*Ripple));
            for(int K=0;K<2;K++){
                V.Add(Centre+Radial*(R+K*Width*Ripple+Ripple*4.));N.Add(FVector::UpVector);
                UV.Emplace(A*.1,K);T.Emplace(Forward,false);
                C.Emplace(.095f+White*.42f,.198f+White*.49f,.236f+White*.54f);
            }
            const int B=V.Num()-4;
            if(A&&Ripple>.18&&(!Motion||Cosine<1.1-.53*Motion))I.Append({B,B+2,B+1,B+1,B+2,B+3});
        }
    }
    Wake->SetAbsolute(true,true,true);Wake->SetWorldTransform(FTransform::Identity);
    Wake->CreateMeshSection_LinearColor(0,V,I,N,UV,C,T,false,false);
}
