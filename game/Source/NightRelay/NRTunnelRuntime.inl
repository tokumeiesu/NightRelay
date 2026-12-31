
void ANRGameMode::LoadVerifiedTunnelMouths(const TSharedPtr<FJsonObject>& Root){
    ClearVerifiedTunnelMouths();
    if(!SurfaceMaterial||TerrainDatum.IsEmpty()||RegionSize<=0.)return;
    const TSharedPtr<FJsonObject>* Audit=nullptr;const TArray<TSharedPtr<FJsonValue>>* Candidates=nullptr;
    if(!Root||!Root->TryGetObjectField(TEXT("tunnelRoadAudit"),Audit)||!Audit||!Audit->IsValid()||
       !(*Audit)->TryGetArrayField(TEXT("preparations"),Candidates)||!Candidates||Candidates->Num()>16)return;
    const double Limit=RegionSize*50.-1600.;
    auto numbers=[](const TSharedPtr<FJsonValue>& V,int32 N,double* Out){
        const TArray<TSharedPtr<FJsonValue>>* A=nullptr;
        if(!V||!V->TryGetArray(A)||!A||A->Num()!=N)return false;
        for(int32 I=0;I<N;++I)if(!(*A)[I]||!(*A)[I]->TryGetNumber(Out[I])||!FMath::IsFinite(Out[I]))return false;
        return true;
    };
    for(const auto& TunnelInput:*Candidates){
        if(VerifiedTunnelCuts.Num()>=4)break;
        const TSharedPtr<FJsonObject>* O=nullptr;bool Prepared=false;FString Datum,Reason;
        const TArray<TSharedPtr<FJsonValue>> *Cuts=nullptr,*Floor=nullptr,*Lining=nullptr;
        if(!TunnelInput||!TunnelInput->TryGetObject(O)||!O||!O->IsValid()||!(*O)->TryGetBoolField(TEXT("prepared"),Prepared)||!Prepared||
          !(*O)->TryGetStringField(TEXT("datum"),Datum)||Datum!=TerrainDatum||!(*O)->TryGetStringField(TEXT("reason"),Reason)||Reason!=TEXT("native-mouth-candidates-unverified-drive")||
          !(*O)->TryGetArrayField(TEXT("cuts"),Cuts)||!Cuts||Cuts->Num()!=2||
          !(*O)->TryGetArrayField(TEXT("floor"),Floor)||!Floor||Floor->Num()<4||Floor->Num()>512||
          !(*O)->TryGetArrayField(TEXT("lining"),Lining)||!Lining||(Lining->Num()!=Floor->Num()*3&&Lining->Num()!=(Floor->Num()-4)*3))continue;
        TArray<NRTunnel::Rect> Rects;bool Valid=true;
        for(const auto& Cut:*Cuts){
            const TSharedPtr<FJsonObject>* R=nullptr;const auto *Origin=Cut&&Cut->TryGetObject(R)&&R&&R->IsValid()?(*R)->Values.Find(TEXT("origin")):nullptr;
            const auto *Direction=Origin?(*R)->Values.Find(TEXT("direction")):nullptr;double P[2],Dir[2],L=0.,W=0.;
            if(!Origin||!numbers(*Origin,2,P)||!Direction||!numbers(*Direction,2,Dir)||!(*R)->TryGetNumberField(TEXT("length"),L)||!(*R)->TryGetNumberField(TEXT("half"),W)){Valid=false;break;}
            NRTunnel::Rect C{-P[1]*100.,P[0]*100.,-Dir[1],Dir[0],L*100.,W*100.};
            if(!C.good()||FMath::Max(FMath::Abs(C.x),FMath::Abs(C.y))>Limit){Valid=false;break;}
            for(const auto& Old:VerifiedTunnelCuts)if(FVector2D::Distance(FVector2D(C.x,C.y),FVector2D(Old.x,Old.y))<C.length+Old.length+300.)Valid=false;
            Rects.Add(C);
        }
        if(!Valid||Rects.Num()!=2)continue;
        FNRMeshData Deck,Shell;TArray<FVector> Samples;
        auto triangles=[&](const TArray<TSharedPtr<FJsonValue>>& Rows,FNRMeshData& Mesh,bool Driving){
           for(const auto& Row:Rows){
               const TArray<TSharedPtr<FJsonValue>>* Vertices=nullptr;
               if(!Row||!Row->TryGetArray(Vertices)||!Vertices||Vertices->Num()!=3)return false;
               FVector P[3];for(int I=0;I<3;++I){double V[3];if(!numbers((*Vertices)[I],3,V)||FMath::Abs(V[2]-ReferenceHeight)>250.)return false;
                   P[I]=FVector(-V[1]*100.,V[0]*100.,(V[2]-ReferenceHeight)*100.);if(FMath::Max(FMath::Abs(P[I].X),FMath::Abs(P[I].Y))>Limit)return false;}
               const FVector N=FVector::CrossProduct(P[2]-P[0],P[1]-P[0]).GetSafeNormal();
               if(N.IsNearlyZero()||(Driving&&N.Z<.96)||FVector::DistSquared(P[0],P[1])>FMath::Square(3000.))return false;
               const int32 First=Mesh.V.Num();
               for(const auto& Point:P)Mesh.Vertex(Point,N,FVector2D(Point.X/185.,Point.Y/185.),Driving?FLinearColor(.15f,.15f,.15f):FLinearColor(.36f,.36f,.35f),(P[1]-P[0]).GetSafeNormal());
               Mesh.I.Append({First,First+1,First+2});if(Driving)Samples.Add((P[0]+P[1]+P[2])/3.);
           }
           return true;
        };
        if(!triangles(*Floor,Deck,true)||!triangles(*Lining,Shell,false))continue;
        auto* M=MakeMesh(GetWorld());if(!M)continue;
        M->bUseComplexAsSimpleCollision=true;M->SetCanEverAffectNavigation(false);
        Deck.Section(M,0,true);Shell.Section(M,1,true);M->SetMaterial(0,SurfaceMaterial);M->SetMaterial(1,SurfaceMaterial);
        FCollisionQueryParams Query(SCENE_QUERY_STAT(NRTunnelFloor),true);
        for(const auto& P:Samples){FHitResult Hit;
            if(!M->LineTraceComponent(Hit,P+FVector(0,0,65.),P-FVector(0,0,65.),Query)||Hit.ImpactNormal.Z<.85||FMath::Abs(Hit.ImpactPoint.Z-P.Z)>8.){Valid=false;break;}
        }
        if(!Valid){M->GetOwner()->Destroy();continue;}
        VerifiedTunnelMeshes.Add(M);VerifiedTunnelCuts.Append(Rects);
        UE_LOG(LogTemp,Display,TEXT("NightRelay tunnel: two portal openings staged; %d road floor collision probes passed; vehicle traverse not yet verified"),Samples.Num());
    }
}
#if !UE_BUILD_SHIPPING
void ANRGameMode::RunTunnelDriveQA(){
    if(VerifiedTunnelCuts.Num()!=2||VerifiedTunnelMeshes.Num()!=1){UE_LOG(LogTemp,Warning,TEXT("NightRelay synthetic tunnel drive: no qualified pair of portals"));return;}
    const auto& A=VerifiedTunnelCuts[0];const auto& B=VerifiedTunnelCuts[1];
    const FVector Axis(A.dx,A.dy,0.);const FVector Start=FVector(A.x,A.y,0.)-Axis*470.;
    const FVector End=FVector(B.x,B.y,0.)+Axis*430.;const double Total=FVector::DotProduct(End-Start,Axis);
    const FVector P(Start.X,Start.Y,GroundHeight(Start.X,Start.Y)+78.);
    FActorSpawnParameters Params;Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto* Car=GetWorld()->SpawnActor<ANRPlayerRoadPawn>(ANRPlayerRoadPawn::StaticClass(),P,Axis.Rotation(),Params);
    if(!Car){UE_LOG(LogTemp,Warning,TEXT("NightRelay synthetic tunnel drive: vehicle spawn failed"));return;}
    Car->SetActorTickEnabled(false);bool Good=true;int32 I=0;double Progress=0.,MidZ=0.;bool Interior=false;
    for(;I<6000&&Progress<Total;++I){if(!Car->StepTunnelDriveQA()){Good=false;break;}
        Progress=FVector::DotProduct(Car->GetActorLocation()-P,Axis);
        if(Progress>Total*.45&&Progress<Total*.55){Interior=true;MidZ=Car->GetActorLocation().Z;}
    }
    Good&=Interior&&Progress>=Total;
    UE_LOG(LogTemp,Display,TEXT("NightRelay synthetic tunnel drive: %s %.2f/%.2f m, %d swept car steps, interior=%d at Z %.2f cm"),Good?TEXT("PASS"):TEXT("BLOCKED"),Progress/100.,Total/100.,I,Interior?1:0,MidZ);
    Car->Destroy();
}
#endif
void ANRGameMode::ClearVerifiedTunnelMouths(){
    VerifiedTunnelCuts.Empty();
    for(auto& P:VerifiedTunnelMeshes)if(auto* M=P.Get())if(auto* A=M->GetOwner())A->Destroy();
    VerifiedTunnelMeshes.Empty();
}



#if !UE_BUILD_SHIPPING
void ANRGameMode::RunRegisteredTunnelQA(const TSharedPtr<FJsonObject>& Root){
    const TSharedPtr<FJsonObject>* E=nullptr;const TArray<TSharedPtr<FJsonValue>>* A=nullptr;
    if(VerifiedTunnelCuts.Num()!=2||!Root->TryGetObjectField(TEXT("registeredTunnelEvidence"),E)||!E||!E->IsValid()||
       !(*E)->TryGetArrayField(TEXT("qaRoute"),A)||!A||A->Num()<5||A->Num()>240){
        UE_LOG(LogTemp,Warning,TEXT("NightRelay registered tunnel drive: NO_QUALIFIED_ROUTE"));return;}
    TArray<FVector> Road;TArray<double> Prefix;
    for(const auto& V:*A){const TArray<TSharedPtr<FJsonValue>>* XY=nullptr;double X=0,Y=0;
        if(!V.IsValid()||!V->TryGetArray(XY)||!XY||XY->Num()!=2||!(*XY)[0]->TryGetNumber(X)||!(*XY)[1]->TryGetNumber(Y)||!FMath::IsFinite(X)||!FMath::IsFinite(Y))return;
        FVector P(-Y*100.,X*100.,0.);
        const double S=Road.IsEmpty()?0.:FVector::Dist2D(Road.Last(),P);
        if(!Road.IsEmpty()&&(S<25.||S>3800.))return;
        Road.Add(P);Prefix.Add(S+(Prefix.IsEmpty()?0.:Prefix.Last()));
    }
    const double Total=Prefix.Last();if(Total<1600.||Total>120000.)return;
    FVector Spawn=Road[0];Spawn.Z=GroundHeight(Spawn.X,Spawn.Y)+78.;
    const FVector Initial=(Road[1]-Road[0]).GetSafeNormal2D();
    FActorSpawnParameters Params;Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto* QA=GetWorld()->SpawnActor<ANRPlayerRoadPawn>(ANRPlayerRoadPawn::StaticClass(),Spawn,Initial.Rotation(),Params);
    if(!QA)return;QA->SetActorTickEnabled(false);
    double Progress=0.,MinCover=0.,MaxCrossTrack=0.;int32 Cursor=0,Steps=0;bool Exit=false;
    for(;Steps<15000;++Steps){
        const FVector Now=QA->GetActorLocation();double Nearest=TNumericLimits<double>::Max(),Along=Progress;int32 At=Cursor;
        for(int32 J=FMath::Max(0,Cursor-2);J<FMath::Min(Cursor+8,Road.Num()-1);++J){
            const FVector Axis=Road[J+1]-Road[J];const double Len=Prefix[J+1]-Prefix[J];
            const double T=FMath::Clamp(FVector::DotProduct(Axis,Now-Road[J])/(Len*Len),0.,1.);
            const double Dist=FVector::DistSquared2D(Now,Road[J]+T*Axis);
            if(Dist<Nearest){Nearest=Dist;At=J;Along=Prefix[J]+T*Len;}
        }
        Cursor=At;Progress=FMath::Max(Progress,Along);MaxCrossTrack=FMath::Max(MaxCrossTrack,FMath::Sqrt(Nearest));
        if(Progress>Total*.35&&Progress<Total*.65)MinCover=FMath::Max(MinCover,GroundHeight(Now.X,Now.Y)-Now.Z);
        if(Progress>=Total-220.&&FVector::Dist2D(Now,Road.Last())<260.){Exit=true;break;}
        const double Look=FMath::Min(Total,Progress+525.);int32 J=At;
        while(J+1<Road.Num()-1&&Prefix[J+1]<Look)++J;
        const FVector Aim=FMath::Lerp(Road[J],Road[J+1],FMath::Clamp((Look-Prefix[J])/(Prefix[J+1]-Prefix[J]),0.,1.));
        const double Steer=FMath::Clamp(FMath::FindDeltaAngleDegrees(QA->GetActorRotation().Yaw,(Aim-Now).Rotation().Yaw)/24.,-1.,1.);
        if(!QA->StepTunnelDriveQA(Steer,.32))break;
    }
    MinCover=FMath::Max(0.,MinCover);
    const bool Pass=Exit&&MinCover>220.&&MaxCrossTrack<245.;
    double Id=0.;(*E)->TryGetNumberField(TEXT("id"),Id);
    UE_LOG(LogTemp,Display,TEXT("NightRelay registered tunnel drive: %s id=%.0f %.2f/%.2f m, %d swept car steps, centre above vehicle %.2f m, cross track max %.2f m"),Pass?TEXT("PASS"):TEXT("BLOCKED"),Id,Progress/100.,Total/100.,Steps,MinCover/100.,MaxCrossTrack/100.);
    QA->Destroy();
    if(FPlatformMisc::GetEnvironmentVariable(TEXT("NR_REAL_TUNNEL_QA_RELOAD"))==TEXT("1")){
        const FVector2D G=GeographicPosition(Road[Road.Num()/2]);
        if(RequestRegion(G.X,G.Y,false))UE_LOG(LogTemp,Display,TEXT("NightRelay tunnel: requested ordinary region reload at same surveyed corridor"));
    }
}
#endif

