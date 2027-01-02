// Live portal reservations span all providers and LOD copies. Keep the
// positions immutable when passing reservations to the geometry worker.
struct FReservations {
    using FOwner=TWeakObjectPtr<AActor>;
    TMap<FOwner,FBay> Slots;
    TMap<FIntPoint,TArray<FOwner>> Index;
    double MaxHalf=0.;
    static FIntPoint At(FVector2D P){return {FMath::FloorToInt32(P.X/1800.),FMath::FloorToInt32(P.Y/1800.)};}
    template<class T> void Within(FVector2D P,double R,T&& Visit)const{
        if(Slots.IsEmpty())return;
        const double D=R+MaxHalf+75.;
        const auto L=At(P-FVector2D(D,D)),H=At(P+FVector2D(D,D));
        auto Read=[&](const FOwner& Actor,const FBay& Bay){
            const double MaxDist=R+Bay.Half+75.;
            if(Actor.IsValid()&&(FVector2D(Bay.Center)-P).SizeSquared()<=MaxDist*MaxDist)Visit(Actor,Bay);
        };
        if((H.X-L.X+1)*(H.Y-L.Y+1)>Slots.Num()){
            for(const auto& S:Slots)Read(S.Key,S.Value);
        }else for(int32 X=L.X;X<=H.X;++X)for(int32 Y=L.Y;Y<=H.Y;++Y)
            if(const auto* Cell=Index.Find(FIntPoint(X,Y)))for(const auto& Tenant:*Cell)
                if(const auto* B=Slots.Find(Tenant))Read(Tenant,*B);
    }
    static bool Overlap(const FBay& A,const FBay& B){
        if(A.Center.Z+A.Height+14.<=B.Center.Z-B.Threshold||
           B.Center.Z+B.Height+14.<=A.Center.Z-A.Threshold)return false;
        const auto L=A.Local(B.Center),R=B.Local(A.Center);
        const double Cos=FMath::Abs(A.Out|B.Out),Sin=FMath::Abs(A.Out|B.Across);
        // Separating axes in plan. This also excludes a sash around a
        // corner that would intrude into the returns of an entrance.
        return FMath::Abs(L.X)<28.+Sin*B.Half&&FMath::Abs(R.X)<28.+Sin*A.Half&&
               FMath::Abs(L.Y)<A.Half+Cos*B.Half+16.&&FMath::Abs(R.Y)<B.Half+Cos*A.Half+16.;
    }
    bool Occupied(const FBay& Test)const{
        bool Hit=false;
        Within(FVector2D(Test.Center),Test.Half,[&](const FOwner&,const FBay& B){Hit|=Overlap(Test,B);});
        return Hit;
    }
    void Claim(AActor* Actor,const FBay& Bay){
        if(!IsValid(Actor))return;
        if(!Bay.Window){
            // An entrance may arrive after a streamed sash on the same wall.
            // Never retire assets that were authored as part of the source.
            TArray<FOwner,TInlineAllocator<4>> Retired;
            Within(FVector2D(Bay.Center),Bay.Half,[&](const FOwner& K,const FBay& B){
                if(K!=Actor&&B.Window&&Overlap(Bay,B)&&K->ActorHasTag(TEXT("NRWindow")))Retired.Add(K);
            });
            for(auto& K:Retired)if(auto* Window=K.Get())Window->Destroy();
        }
        if(const auto* Prev=Slots.Find(Actor))
            if(auto* Cell=Index.Find(At(FVector2D(Prev->Center))))Cell->Remove(Actor);
        Slots.Add(Actor,Bay);
        Index.FindOrAdd(At(FVector2D(Bay.Center))).AddUnique(Actor);
        MaxHalf=FMath::Max(MaxHalf,Bay.Half);
    }
    void Refresh(bool All){
        if(All){Slots.Reset();Index.Reset();MaxHalf=0.;return;}
        bool Dirty=false;
        for(auto I=Slots.CreateIterator();I;++I)if(!I.Key().IsValid()){I.RemoveCurrent();Dirty=true;}
        if(!Dirty)return;
        Index.Reset();MaxHalf=0.;
        for(const auto& S:Slots){
            Index.FindOrAdd(At(FVector2D(S.Value.Center))).Add(S.Key);
            MaxHalf=FMath::Max(MaxHalf,S.Value.Half);
        }
    }
    uint32 Stamp(FVector2D Center,double Radius)const{
        uint32 StampValue=0;
        Within(Center,Radius,[&](const FOwner& Key,const FBay& Opening){
            StampValue^=HashCombineFast(GetTypeHash(Key),GetTypeHash(Opening.Center));
        });
        return StampValue;
    }
};
