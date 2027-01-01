// Opt-in isolated city audit; no effect on road generation, collision, or normal play.
if(FParse::Param(FCommandLine::Get(),TEXT("NRCityPavingCrossfall"))){
    double A0=0.,A1=0.,B0=0.,B1=0.;
    const auto* Args=FCommandLine::Get();
    auto Read=[&](const TCHAR* Key,double& Out){
        return FParse::Value(Args,Key,Out)&&FMath::IsFinite(Out)&&FMath::Abs(Out)<1000000.;
    };
    if(Read(TEXT("NRCitySourceAX="),A0)&&Read(TEXT("NRCitySourceAY="),A1)&&
       Read(TEXT("NRCitySourceBX="),B0)&&Read(TEXT("NRCitySourceBY="),B1)){
        NRRoadRuntime::FSpan Source;int32 Matches=0,AuditSection=INDEX_NONE;
        for(const auto& Entry:ObjectTiles)for(const auto& Item:Entry.Value.Roads){
            NRRoadRuntime::FSpan Row;
            if(Row.Read(Item)&&!Row.Deck&&!Row.Tube&&!Row.NonMotor&&!Row.Foot&&Row.Grade==0&&
               FVector2D::DistSquared(Row.A,{A0,A1})<1.&&FVector2D::DistSquared(Row.B,{B0,B1})<1.){
                Source=Row;AuditSection=Entry.Key;++Matches;
            }
        }
        UE_LOG(LogTemp,Display,TEXT("NightRelay pavement source QA | section %d matches %d endpoints %.2f %.2f %.2f %.2f width %.2f chain %.3f %.3f"),AuditSection,Matches,A0,A1,B0,B1,Source.Width,Source.U0,Source.U1);
        if(Matches==1){
            const FString Key=FString::Printf(TEXT("running-surface grade=%d chain=%.3f..%.3f road-a=(%.2f,%.2f) road-b=(%.2f,%.2f)"),
                Source.Grade,Source.U0,Source.U1,Source.A.X,Source.A.Y,Source.B.X,Source.B.Y);
            const auto Dir=(Source.B-Source.A).GetSafeNormal();
            const FVector2D Side(-Dir.Y,Dir.X);
            for(double T:{.25,.5,.75}){
                int32 I=0,MeshHits=0,WheelHits=0;double Render[3]={},Wheel[3]={},GroundZ[3]={};
                FString Contact[3];
                for(double Offset:{-.43,0.,.43}){
                    const FVector2D SampleXY=FMath::Lerp(Source.A,Source.B,T)+Side*(Offset*Source.Width*100.);
                    GroundZ[I]=GroundHeight(SampleXY.X,SampleXY.Y);
                    double Low=TNumericLimits<double>::Max(),High=-TNumericLimits<double>::Max();
                    for(const auto& Entry:ObjectTiles)for(const auto& Weak:Entry.Value.RoadVisuals)
                        if(auto* Mesh=Weak.Get();Mesh&&Mesh->IsVisible()&&Mesh->ComponentHasTag(TEXT("NRGroundPaving"))&&
                           Mesh->Bounds.GetBox().ExpandBy(1.).IsInsideOrOn(FVector(SampleXY,Mesh->Bounds.Origin.Z))){
                            const auto* Sec=Mesh->GetProcMeshSection(0);
                            if(!Sec||!Mesh->IsMeshSectionVisible(0))continue;
                            const auto& IX=Sec->ProcIndexBuffer;
                            const auto& VT=Sec->ProcVertexBuffer;
                            for(const auto& Tag:Mesh->ComponentTags){
                                const auto S=Tag.ToString(); if(!S.StartsWith(TEXT("NRContact|0|"))||!S.EndsWith(Key))continue;
                                TArray<FString> Parts;S.ParseIntoArray(Parts,TEXT("|"));
                                if(Parts.Num()!=5||Parts[4]!=Key)continue;
                                const int32 First=FCString::Atoi(*Parts[2]),Last=FCString::Atoi(*Parts[3]);
                                if(First<0||Last<=First||Last>IX.Num()/3)continue;
                                for(int32 Tri=First;Tri<Last;++Tri){
                                    const auto IA=IX[3*Tri],IB=IX[3*Tri+1],IC=IX[3*Tri+2];
                                    if(!VT.IsValidIndex(IA)||!VT.IsValidIndex(IB)||!VT.IsValidIndex(IC))continue;
                                    const auto& X=Mesh->GetComponentTransform();
                                    const auto TriA=X.TransformPosition(VT[IA].Position),TriB=X.TransformPosition(VT[IB].Position),TriC=X.TransformPosition(VT[IC].Position);
                                    const FVector2D U(TriB-TriA),V(TriC-TriA),D=SampleXY-FVector2D(TriA);
                                    const double Den=U.X*V.Y-U.Y*V.X;
                                    if(FMath::Abs(Den)<.001)continue;
                                    const double S0=(D.X*V.Y-D.Y*V.X)/Den,S1=(U.X*D.Y-U.Y*D.X)/Den;
                                    if(S0>=-1.e-6&&S1>=-1.e-6&&S0+S1<=1.+1.e-6){
                                        const double Z=TriA.Z+(TriB.Z-TriA.Z)*S0+(TriC.Z-TriA.Z)*S1;
                                        Low=FMath::Min(Low,Z);High=FMath::Max(High,Z);
                                    }
                                }
                            }
                        }
                    if(High>=Low&&High-Low<2.){Render[I]=.5*(Low+High);++MeshHits;}
                    FHitResult H;const double Z=GroundZ[I];
                    if(GetWorld()->LineTraceSingleByChannel(H,FVector(SampleXY,Z+105.),FVector(SampleXY,Z-170.),ECC_Visibility,Trace)&&H.GetComponent()){
                        auto* TriC=H.GetComponent();
                        Contact[I]=TriC->ComponentHasTag(TEXT("NRDriveTerrain"))?TEXT("terrain"):
                            TriC->ComponentHasTag(TEXT("NRRoadDeck"))?TEXT("deck"):TEXT("other");
                        if(Contact[I]==TEXT("terrain")){Wheel[I]=H.ImpactPoint.Z;++WheelHits;}
                    }else Contact[I]=TEXT("none");
                    ++I;
                }
                UE_LOG(LogTemp,Display,TEXT("NightRelay pavement crossfall QA | t %.2f | mesh %d/3 cross %.2f cm | wheel traces %d/3 cross %.2f cm | mesh-to-wheel %.2f %.2f %.2f cm | contacts %s %s %s"),
                    T,MeshHits,MeshHits==3?FMath::Abs(Render[0]-Render[2]):-1.,WheelHits,
                    WheelHits==3?FMath::Abs(Wheel[0]-Wheel[2]):-1.,MeshHits==3&&WheelHits==3?Render[0]-Wheel[0]:-999.,
                    MeshHits==3&&WheelHits==3?Render[1]-Wheel[1]:-999.,MeshHits==3&&WheelHits==3?Render[2]-Wheel[2]:-999.,
                    *Contact[0],*Contact[1],*Contact[2]);
            }
        }
    }
}