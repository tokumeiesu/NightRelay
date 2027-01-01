// A move and uniform contraction preserve the ring's winding, facade
// numbering, source triangulation and the alignment of all collision faces.
// Test finite road segments, including their ends and the middle of long walls.
uint32 ANRGameMode::PlacementStamp(const TArray<FVector2D>& Ring){
    uint32 Stamp=uint32(Ring.Num());
    for(const auto& P:Ring)Stamp=HashCombineFast(Stamp,GetTypeHash(
        FIntPoint(FMath::RoundToInt(P.X*.25),FMath::RoundToInt(P.Y*.25))));
    return Stamp;
}
bool ANRGameMode::ResolveBuildingGroundRoads(TArray<FVector2D>& Ring,const FVector2D& Mid,double HeightCm)const{
    if(Ring.Num()<3||Ring.Num()>256||Mid.ContainsNaN())return false;
    if(GroundRoadCells.IsEmpty()&&ClearanceDeckCells.IsEmpty())return true;
    double Radius=0.;
    for(const auto& P:Ring){
        if(P.ContainsNaN())return false;
        Radius=FMath::Max(Radius,(P-Mid).Size());
    }
    if(Radius<20.)return false;
    if(Radius>48000.)return true;
    const double Limit=FMath::Clamp(Radius*.81,360.,1020.);
    const double Search=Radius+Limit+6900.;
    const FIntPoint First(FMath::FloorToInt((Mid.X-Search)/5000.),FMath::FloorToInt((Mid.Y-Search)/5000.));
    const FIntPoint Last(FMath::FloorToInt((Mid.X+Search)/5000.),FMath::FloorToInt((Mid.Y+Search)/5000.));
    struct FObstacle{FVector2D A,B,D;double Len,R,Distance;};
    TArray<FObstacle,TInlineAllocator<24>> Obstacles;
    TSet<int32,DefaultKeyFuncs<int32>,TInlineSetAllocator<64>> Seen;
    auto Add=[&](FVector2D A,FVector2D B,double R){
        const double Len=(B-A).Size();
        if(Len<4.)return;
        const auto D=(B-A)/Len;
        const auto P=A+D*FMath::Clamp((Mid-A)|D,0.,Len);
        const double Range=(P-Mid).Size()-R;
        if(Range<=Radius+Limit)Obstacles.Add({A,B,D,Len,R,Range});
    };
    double Base=0.;bool HasBase=false;
    for(int32 X=First.X;X<=Last.X;++X)for(int32 Y=First.Y;Y<=Last.Y;++Y){
        const FIntPoint Key(X,Y);
        if(const auto* Cell=GroundRoadCells.Find(Key))for(int32 Id:*Cell){
            if(Seen.Contains(Id))continue;
            Seen.Add(Id);const auto& Span=GroundRoads[Id];
            Add(Span.A,Span.B,Span.HalfWidth+Span.Sidewalk+38.);
        }
        if(HeightCm>0.)if(const auto* Cell=ClearanceDeckCells.Find(Key))for(int32 Id:*Cell){
            if(Seen.Contains(-1-Id))continue;
            Seen.Add(-1-Id);const auto& Span=ClearanceDecks[Id];
            const FVector2D Axis=Span.B-Span.A;
            const double T=FMath::Clamp(((Mid-Span.A)|Axis)/FMath::Max(1.,Axis.SizeSquared()),0.,1.);
            const auto P=Span.A+Axis*T;
            if((P-Mid).Size()>Radius+Limit+Span.Width+80.)continue;
            if(!HasBase){Base=GroundHeight(Mid.X,Mid.Y,true);HasBase=true;}
            const auto KeyRow=Span.Source.Pin();
            const double Datum=FMath::Lerp(Span.RiseA,Span.RiseB,T);
            const double Z=Span.WorldZ?Datum:Viaducts.Level(KeyRow.Get(),T,GroundHeight(P.X,P.Y)+Datum);
            if(Z>Base-80.&&Z<Base+HeightCm+110.)Add(Span.A,Span.B,Span.Width+66.);
        }
    }
    if(Obstacles.IsEmpty())return true;
    Obstacles.Sort([](const FObstacle& A,const FObstacle& B){
        if(A.Distance!=B.Distance)return A.Distance<B.Distance;
        if(A.A.X!=B.A.X)return A.A.X<B.A.X;
        if(A.A.Y!=B.A.Y)return A.A.Y<B.A.Y;
        if(A.B.X!=B.B.X)return A.B.X<B.B.X;
        return A.B.Y<B.B.Y;
    });
    if(Obstacles[0].Distance>Radius)return true;
    auto Separation=[&](const FObstacle& O,FVector2D Shift,double Scale){
        const auto Center=Mid+Shift;
        const auto Nearest=O.A+O.D*FMath::Clamp((Center-O.A)|O.D,0.,O.Len);
        if((Center-Nearest).SizeSquared()>FMath::Square(Radius*Scale+O.R))return FVector2D::ZeroVector;
        double Depth=1.e30;
        FVector2D Move=FVector2D::ZeroVector;
        auto Axis=[&](FVector2D N){
            if(N.IsNearlyZero())return;
            // Retain the side of the street on which the address originated.
            double Low=1.e30,High=-1.e30;
            for(const auto& P:Ring){
                const double D=((P-Mid)|N)*Scale;
                Low=FMath::Min(Low,D);High=FMath::Max(High,D);
            }
            const double U=(O.A-Center)|N,V=(O.B-Center)|N;
            const double A=FMath::Max(U,V)+O.R-Low,B=High-FMath::Min(U,V)+O.R;
            const double Push=FMath::Min(A,B);
            if(Push<Depth){Depth=Push;Move=N*(A<B?1.:-1.);}
        };
        Axis(FVector2D(-O.D.Y,O.D.X));
        if(Depth<=.2)return FVector2D::ZeroVector;
        Axis(O.D);
        if(Depth<=.2)return FVector2D::ZeroVector;
        // SAT on the footprint edges plus the endpoint-to-nearest-corner
        // directions closes the rounded shoulder of a dead end.
        double MinA=1.e30,MinB=1.e30;
        FVector2D ADir=FVector2D::ZeroVector,BDir=FVector2D::ZeroVector;
        for(int32 I=0;I<Ring.Num();++I){
            const auto P=Center+(Ring[I]-Mid)*Scale;
            const auto E=Ring[(I+1)%Ring.Num()]-Ring[I];
            if(E.SizeSquared()>1.){
                Axis(FVector2D(-E.Y,E.X).GetSafeNormal());
                if(Depth<=.2)return FVector2D::ZeroVector;
            }
            const auto U=P-O.A,V=P-O.B;
            if(U.SizeSquared()<MinA){MinA=U.SizeSquared();ADir=U;}
            if(V.SizeSquared()<MinB){MinB=V.SizeSquared();BDir=V;}
        }
        Axis(ADir.GetSafeNormal());Axis(BDir.GetSafeNormal());
        if(Depth<=.2)return FVector2D::ZeroVector;
        return Move*(Depth+1.);
    };
    FVector2D BestMove=FVector2D::ZeroVector;
    double BestScale=1.,Best=1.e30;
    for(double Scale:{1.,.94,.875,.80,.72,.64}){
        const double Loss=Radius*(1.-Scale)*1.52;
        if(Loss>=Best)break;
        FVector2D Move=FVector2D::ZeroVector;
        for(int32 Iter=0;Iter<10;++Iter){
            bool Free=true;
            for(const auto& O:Obstacles){
                if(O.Distance>Radius*Scale+Move.Size()&&Free)break;
                const auto Push=Separation(O,Move,Scale);
                if(Push.IsNearlyZero())continue;
                Free=false;Move+=Push;
                if(Move.SizeSquared()>Limit*Limit)break;
            }
            if(Move.SizeSquared()>Limit*Limit)break;
            if(!Free)continue;
            const double Cost=Move.Size()+Loss;
            if(Cost<Best){Best=Cost;BestScale=Scale;BestMove=Move;}
            break;
        }
        if(Best<.5)return true;
    }
    if(Best>1.e20)return false;
    for(auto& P:Ring)P=Mid+BestMove+(P-Mid)*BestScale;
    return true;
}

// A late neighbouring section may move just one corner of an already
// occupied block. Compare the placement that was actually sent to the
// renderer. Rebuild a block only if an occupied outline would change.
void ANRGameMode::RefreshCityPlacements(){
    const double Stop=FPlatformTime::Seconds()+.0009;
    for(auto& Entry:ObjectTiles){
        auto& Tile=Entry.Value;
        if(!Tile.bReflowCity||Tile.TrafficPending()||WaitingForFormation(Entry.Key))continue;
        if(Tile.PlacedFootprints.IsEmpty()){
            Tile.bReflowCity=false;Tile.ReflowCursor=0;
            continue;
        }
        while(Tile.ReflowCursor<Tile.Buildings.Num()){
            const int32 I=Tile.ReflowCursor++;
            const uint32* Old=Tile.PlacedFootprints.Find(I);
            if(!Old)continue;
            const auto& Row=Tile.Buildings[I];
            if(!Row.IsValid()||Row->Type!=EJson::Object||!Row->AsObject().IsValid())continue;
            const auto& O=*Row->AsObject();const TArray<TSharedPtr<FJsonValue>>* Points=nullptr;
            if(!O.TryGetArrayField(TEXT("ring"),Points)||!Points||Points->Num()<3||Points->Num()>256)continue;
            FVector2D Sum=FVector2D::ZeroVector;TArray<FVector2D> Ring;Ring.Reserve(Points->Num());
            for(const auto& V:*Points){FVector2D P;if(!Point(V,P))break;Ring.Add(P);Sum+=P;}
            if(Ring.Num()!=Points->Num())continue;
            double Height=0.;
            if(!O.TryGetNumberField(TEXT("observedHeight"),Height)&&!O.TryGetNumberField(TEXT("mappedHeight"),Height)){
                double Floors=1.;O.TryGetNumberField(TEXT("floors"),Floors);Height=Floors*3.;
            }
            const bool Fits=ResolveBuildingGroundRoads(Ring,Sum/Ring.Num(),Height*100.);
            const uint32 Current=Fits?PlacementStamp(Ring):0;
            if(Current!=*Old){
                Tile.bReflowCity=false;
                ReleaseObjects(Entry.Key,true);
                InvalidateCompositeSection(Entry.Key,true);
                return;
            }
            if(FPlatformTime::Seconds()>=Stop)return;
        }
        Tile.bReflowCity=false;Tile.ReflowCursor=0;
    }
}
