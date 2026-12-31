    RiverRoadSupports.Reset();
    // Join exact mapped road endpoints. A bridge must ramp down to the
    // ground and share the same node with a genuine at-grade road.
    const TArray<TSharedPtr<FJsonValue>>* RoadItems=nullptr;
    if(Root->TryGetArrayField(TEXT("roads"),RoadItems)&&RoadItems&&RoadItems->Num()<=100000){
        struct RoadLeg {FVector2D End;double HalfWidth=0.;};
        TMultiMap<FIntPoint,RoadLeg> AtGrade;
        struct Candidate {FVector2D Joint;RoadLeg SpanEnd;};
        TArray<Candidate> BridgeJoints;
        auto Key=[](FVector2D P){return FIntPoint(FMath::RoundToInt(P.X*10.),FMath::RoundToInt(P.Y*10.));};
        for(const auto& Item:*RoadItems){
            const TSharedPtr<FJsonObject>* Data=nullptr;if(!Item.IsValid()||!Item->TryGetObject(Data)||!Data||!Data->IsValid())continue;
            FString Type;double Level=0,Width=0;bool Bridge=false,Buried=false;
            (*Data)->TryGetStringField(TEXT("class"),Type);
            (*Data)->TryGetNumberField(TEXT("level"),Level);
            (*Data)->TryGetBoolField(TEXT("bridge"),Bridge);(*Data)->TryGetBoolField(TEXT("tunnel"),Buried);
            if(Buried||!(*Data)->TryGetNumberField(TEXT("width"),Width)||!FMath::IsFinite(Width)||Width<3.3||Width>30.||
               (Type!=TEXT("primary")&&Type!=TEXT("secondary")&&Type!=TEXT("tertiary")&&Type!=TEXT("unclassified")&&Type!=TEXT("residential")&&Type!=TEXT("trunk")&&Type!=TEXT("service")&&Type!=TEXT("motorway")))continue;
            const auto* Start=(*Data)->Values.Find(TEXT("a"));const auto* End=(*Data)->Values.Find(TEXT("b"));FVector2D A0,A1;
            if(!Start||!End||!Point(*Start,A0)||!Point(*End,A1)||FVector2D::Distance(A0,A1)<35.)continue;
            const double Half=FMath::Clamp(Width*45.,140.,950.);
            if(!Bridge&&Level==0){AtGrade.Add(Key(A0),RoadLeg{A1,Half});AtGrade.Add(Key(A1),RoadLeg{A0,Half});}
            if(Bridge&&Level>=0){
                double H0=10.,H1=10.;FString Evidence;(*Data)->TryGetStringField(TEXT("bridgeEvidence"),Evidence);
                if(Evidence.IsEmpty()){
                    FString Approach;(*Data)->TryGetStringField(TEXT("approachEvidence"),Approach);
                    if(Approach!=TEXT("continuous-approach-to-mapped-crossing")&&Approach!=TEXT("mapped-ramp-to-verified-bridge"))continue;
                }
                (*Data)->TryGetNumberField(TEXT("riseA"),H0);(*Data)->TryGetNumberField(TEXT("riseB"),H1);
                if(FMath::IsFinite(H0)&&H0>=0.&&H0<=.35)BridgeJoints.Add({A0,{A1,Half}});
                if(FMath::IsFinite(H1)&&H1>=0.&&H1<=.35)BridgeJoints.Add({A1,{A0,Half}});
            }
        }
        for(const auto& J:BridgeJoints){
            TArray<RoadLeg> Legs;AtGrade.MultiFind(Key(J.Joint),Legs);
            const FVector2D IntoBridge=(J.SpanEnd.End-J.Joint).GetSafeNormal();
            RoadLeg Best;double Facing=.50;
            for(const auto& Leg:Legs){const double Score=FVector2D::DotProduct(-IntoBridge,(Leg.End-J.Joint).GetSafeNormal());if(Score>Facing){Best=Leg;Facing=Score;}}
            if(Facing<=.50||RiverRoadSupports.Num()>1020)continue;
            const double HalfWidth=FMath::Min(J.SpanEnd.HalfWidth,Best.HalfWidth);
            const auto Add=[&](const FVector2D& End,double Cap){RiverRoadSupports.Add({J.Joint,J.Joint+(End-J.Joint).GetSafeNormal()*FMath::Min(Cap,FVector2D::Distance(J.Joint,End)),HalfWidth});};
            Add(J.SpanEnd.End,1400.);Add(Best.End,1250.);
        }
    }