    if(bNear&&!TileBridgeSupports.IsEmpty()&&!BaseBridgeTerrain.I.IsEmpty()){
        TArray<NRTunnel::Rect> RoadPads;
        for(const auto& S:TileBridgeSupports){
            const FVector2D Delta=S.End-S.Joint,Axis=Delta.GetSafeNormal();const double Length=Delta.Size();
            if(Length<120.)continue;
            // All coordinates, widths and topology come from the matched
            // road and bridge endpoint; never shield the open span.
            RoadPads.Add({S.Joint.X,S.Joint.Y,Axis.X,Axis.Y,FMath::Min(1320.,Length),S.HalfWidth});
        }
        int32 Patches=0;bool Budgeted=true;
        auto Emit=[&](const NRTunnel::Poly& Poly){
            if(NRTunnel::area(Poly)<.08)return;
            if(BridgeSupport.V.Num()+int32(Poly.size())>360000){Budgeted=false;return;}
            const int32 At=BridgeSupport.V.Num();
            for(const auto& P:Poly)BridgeSupport.Vertex(FVector(P.x,P.y,P.z),FVector::UpVector,FVector2D(P.u,P.v),FLinearColor::White,FVector::RightVector);
            for(int32 J=1;J+1<int32(Poly.size());++J)BridgeSupport.I.Append({At,At+J,At+J+1});
        };
        auto Merge=[&](const FNRMeshData& Layer,bool KeepUnderRoad){
            const int32 Start=BridgeSupport.V.Num();
            if(!KeepUnderRoad){
                BridgeSupport.V.Append(Layer.V);BridgeSupport.N.Append(Layer.N);BridgeSupport.UV.Append(Layer.UV);
                BridgeSupport.C.Append(Layer.C);BridgeSupport.T.Append(Layer.T);
            }
            for(int32 I=0;I+2<Layer.I.Num()&&Budgeted;I+=3){
                const int32 Index[3]={Layer.I[I],Layer.I[I+1],Layer.I[I+2]};
                const FVector Mid=(Layer.V[Index[0]]+Layer.V[Index[1]]+Layer.V[Index[2]])/3.;
                const double Radius=FMath::Max3(FVector::Dist2D(Mid,Layer.V[Index[0]]),FVector::Dist2D(Mid,Layer.V[Index[1]]),FVector::Dist2D(Mid,Layer.V[Index[2]]));
                NRTunnel::Poly Original;bool HasPad=false;
                for(const auto& Road:RoadPads){
                    const double Bound=Radius+Road.length+Road.half;
                    if(FMath::Abs(Mid.X-Road.x)<=Bound&&FMath::Abs(Mid.Y-Road.y)<=Bound){HasPad=true;break;}
                }
                if(!HasPad){if(!KeepUnderRoad)BridgeSupport.I.Append({Start+Index[0],Start+Index[1],Start+Index[2]});continue;}
                for(const int32 K:Index)Original.push_back({Layer.V[K].X,Layer.V[K].Y,Layer.V[K].Z,Layer.UV[K].X,Layer.UV[K].Y});
                std::vector<NRTunnel::Poly> Left{Original};bool Intersects=false;
                for(const auto& Road:RoadPads){
                    const double Bound=Radius+Road.length+Road.half;
                    if(FMath::Abs(Mid.X-Road.x)>Bound||FMath::Abs(Mid.Y-Road.y)>Bound)continue;
                    std::vector<NRTunnel::Poly> Next;
                    for(const auto& Part:Left){
                        if(!Road.good()||!NRTunnel::overlap(Part,Road)){Next.push_back(Part);continue;}
                        auto Inside=Part;for(int32 E=0;E<4&&Inside.size()>=3;++E)Inside=NRTunnel::polygonHalf(Inside,Road,E,true);
                        if(NRTunnel::area(Inside)<.08){Next.push_back(Part);continue;}
                        Intersects=true;
                        if(KeepUnderRoad){Emit(Inside);++Patches;}
                        for(auto& Rest:NRTunnel::subtract(Part,Road))Next.push_back(std::move(Rest));
                    }
                    Left=std::move(Next);if(Left.empty())break;
                }
                if(!KeepUnderRoad){if(!Intersects)BridgeSupport.I.Append({Start+Index[0],Start+Index[1],Start+Index[2]});else for(const auto& Part:Left)Emit(Part);}
            }
        };
        if(!RoadPads.IsEmpty()){Merge(Data,false);Merge(BaseBridgeTerrain,true);}
        if(!Budgeted||Patches==0)BridgeSupport=FNRMeshData{};
        else UE_LOG(LogTemp,Display,TEXT("NightRelay river dry approach support | section %d | %d exact pre-cut terrain faces | single collision surface"),Section,Patches);
    }