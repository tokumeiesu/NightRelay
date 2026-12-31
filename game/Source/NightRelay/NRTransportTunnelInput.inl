// Decode only explicit, usable motor-road tunnels. A negative layer by
// itself may describe an open cutting. Registered profiles own their data.
namespace NRTransportTunnel {
static bool CanFormBore(const NRBore::Path& Path);
// Old automatic profiles borrowed up to 50 m from each ordinary approach
// and fixed the floor six metres below each DEM sample. Restore the source
// distinction in memory only. Do not reinterpret an authored tunnel group.
static void RestoreAutomaticGroups(const TArray<TSharedPtr<FJsonValue>>& Rows){
    struct FGroup {
        TArray<FJsonObject*> Rows;
        int32 Portals=0,Mouths=0,Explicit=0;
        bool Eligible=true;
    };
    TMap<FString,FGroup> Groups;
    for(const auto& Row:Rows){
        const TSharedPtr<FJsonObject>* Ptr=nullptr;
        if(!Row.IsValid()||!Row->TryGetObject(Ptr)||!Ptr||!Ptr->IsValid())continue;
        auto& O=**Ptr;
        FString Name,Type,Proof,Source;
        if(!O.TryGetStringField(TEXT("tunnelGroup"),Name)||!Name.StartsWith(TEXT("14/"))||Name.Len()>180)continue;
        auto& G=Groups.FindOrAdd(Name);
        G.Rows.Add(&O);
        bool PA=false,PB=false,MA=false,MB=false,Tube=false,Closed=false;
        O.TryGetBoolField(TEXT("portalA"),PA);O.TryGetBoolField(TEXT("portalB"),PB);
        O.TryGetBoolField(TEXT("mouthA"),MA);O.TryGetBoolField(TEXT("mouthB"),MB);
        G.Portals+=int32(PA)+int32(PB);
        G.Mouths+=int32(MA)+int32(MB);
        G.Explicit+=int32(O.TryGetStringField(TEXT("tunnelEvidence"),Proof)&&Proof==TEXT("mapped-tunnel-flag"));
        G.Eligible&=O.TryGetStringField(TEXT("structure"),Type)&&Type==TEXT("tunnel")&&
            O.TryGetBoolField(TEXT("tunnel"),Tube)&&Tube&&O.HasField(TEXT("covered"))&&
            !(O.TryGetStringField(TEXT("riseEvidence"),Source)&&!Source.IsEmpty())&&
            !(O.TryGetBoolField(TEXT("underConstruction"),Closed)&&Closed);
    }
    for(auto& It:Groups){
        auto& G=It.Value;
        if(!G.Eligible||G.Explicit<1||G.Portals!=2||G.Mouths!=2||G.Rows.Num()<3)continue;
        TArray<FString> Parts;
        if(It.Key.ParseIntoArray(Parts,TEXT("/"),false)!=5||!Parts[1].IsNumeric()||!Parts[2].IsNumeric()||
           !Parts[3].Contains(TEXT(","))||!Parts[4].Contains(TEXT(",")))continue;
        for(auto* O:G.Rows){
            FString Proof;
            const bool Tube=O->TryGetStringField(TEXT("tunnelEvidence"),Proof)&&Proof==TEXT("mapped-tunnel-flag");
            for(const TCHAR* Field:{TEXT("structure"),TEXT("tunnelGroup"),TEXT("covered"),
                TEXT("mouthA"),TEXT("mouthB"),TEXT("portalA"),TEXT("portalB")})O->RemoveField(Field);
            O->SetBoolField(TEXT("tunnel"),Tube);
            O->SetNumberField(TEXT("riseA"),0.);
            O->SetNumberField(TEXT("riseB"),0.);
            if(!Tube)O->SetNumberField(TEXT("level"),0.);
        }
    }
}

static bool Collect(const TSharedPtr<FJsonValue>& V,NRBore::Routes& Routes){
    using namespace NRRoadRuntime;
    const TSharedPtr<FJsonObject>* Row=nullptr;
    if(!V.IsValid()||!V->TryGetObject(Row)||!Row||!Row->IsValid())return false;
    const auto& O=**Row;
    FString Proof,Kind,Group,Structure;
    bool Tunnel=false,Bridge=false,Closed=false;
    double Width=0.,Layer=0.;
    O.TryGetStringField(TEXT("structure"),Structure);
    O.TryGetStringField(TEXT("tunnelEvidence"),Proof);
    O.TryGetBoolField(TEXT("tunnel"),Tunnel);
    if((!Tunnel&&Structure!=TEXT("tunnel")&&Proof!=TEXT("mapped-tunnel-flag"))||
       (O.TryGetStringField(TEXT("tunnelGroup"),Group)&&!Group.IsEmpty())||
       (O.TryGetBoolField(TEXT("bridge"),Bridge)&&Bridge)||
       (O.TryGetBoolField(TEXT("underConstruction"),Closed)&&Closed)||
       !O.TryGetNumberField(TEXT("width"),Width)||!O.TryGetStringField(TEXT("class"),Kind))return false;
    if(Kind!=TEXT("motorway")&&Kind!=TEXT("trunk")&&Kind!=TEXT("primary")&&
       Kind!=TEXT("secondary")&&Kind!=TEXT("tertiary")&&Kind!=TEXT("residential")&&
       Kind!=TEXT("unclassified")&&Kind!=TEXT("living_street")&&Kind!=TEXT("service")&&
       Kind!=TEXT("minor")&&Kind!=TEXT("road")&&!Kind.EndsWith(TEXT("_link")))return false;
    O.TryGetNumberField(TEXT("level"),Layer);
    if(!FMath::IsFinite(Layer)||Layer< -6.||Layer>0.||FMath::FloorToDouble(Layer)!=Layer)return false;
    const auto* A=O.Values.Find(TEXT("a"));const auto* B=O.Values.Find(TEXT("b"));
    FVector2D From,To;
    if(!A||!B||!Point(*A,From)||!Point(*B,To))return false;
    if(!FMath::IsFinite(Width)||Width<2.45||Width>30.||(To-From).Size()>500000.)return false;
    bool OneWay=false;double Lanes=0.;
    O.TryGetBoolField(TEXT("oneway"),OneWay);
    if(!O.TryGetNumberField(TEXT("mappedLanes"),Lanes))O.TryGetNumberField(TEXT("lanes"),Lanes);
    Routes.add({From.X,From.Y},{To.X,To.Y},Width*100.,int32(Layer),OneWay,
               Lanes>=1.&&Lanes<=9.?int32(Lanes):0);
    return true;
}

} // namespace NRTransportTunnel

// Soft portal elevations are part of the street network. The underground
// link constrains rise but never creates a surface strip on the mountain.
namespace NRTransportTunnel {
struct FPortalLimits {
    struct FEnd {
        FVector2D P,In;
        int32 Id=INDEX_NONE;
        double Z=0.,Cost=1.e30;
    };
    struct FCrossing {int32 A,B;double Along,Upper;};
    struct FRoute {
        FEnd Mouth[2];
        double Length;
        TArray<FCrossing> Crossings;
    };
    struct FPiece {int32 Route;FVector2D A,B;double Along;};
    TArray<FRoute> Routes;
    TMap<FIntPoint,TArray<int32>> Ends;
    TMap<FIntPoint,TArray<FPiece>> Below;
    static FIntPoint Bin(FVector2D P){
        return FIntPoint(FMath::FloorToInt(P.X/1600.),FMath::FloorToInt(P.Y/1600.));
    }
    explicit FPortalLimits(const std::vector<NRBore::Path>& Paths){
        for(const auto& Way:Paths){
            const auto& Points=Way.points;
            const int32 Id=Routes.AddDefaulted();
            auto& Route=Routes[Id];
            Route.Length=Way.length;
            auto At=[&](size_t I){return FVector2D(Points[I].x,Points[I].y);};
            for(int32 I=0;I<2;++I){
                auto& E=Route.Mouth[I];
                E.P=At(I?Points.size()-1:0);
                E.In=(At(I?Points.size()-2:1)-E.P).GetSafeNormal();
                if((I?Way.hubB:Way.hubA)>=0)continue;
                const auto K=Bin(E.P);
                for(int32 X=-1;X<=1;++X)for(int32 Y=-1;Y<=1;++Y)
                    Ends.FindOrAdd(K+FIntPoint(X,Y)).Add(2*Id+I);
            }
            // A short underpass may have a flat DEM on its entire length.
            // Index its centreline against the actual overlying street.
            if(Way.length>32000.)continue;
            double Along=0.;
            for(size_t I=1;I<Points.size();++I){
                const auto A=At(I-1),B=At(I);
                const double Len=(B-A).Size();
                const int32 Count=FMath::Max(1,FMath::CeilToInt(Len/1150.));
                for(int32 J=0;J<Count;++J){
                    const auto P=FMath::Lerp(A,B,double(J)/Count),Q=FMath::Lerp(A,B,double(J+1)/Count);
                    const auto Key=Bin((P+Q)*.5);
                    for(int32 X=-1;X<=1;++X)for(int32 Y=-1;Y<=1;++Y)
                        Below.FindOrAdd(Key+FIntPoint(X,Y)).Add(FPiece{Id,P,Q,Along+Len*J/Count});
                }
                Along+=Len;
            }
        }
    }
    void Match(FVector2D P,FVector2D Away,double Z,int32 Id){
        const auto* Local=Ends.Find(Bin(P));
        if(!Local)return;
        for(int32 K:*Local){
            auto& E=Routes[K/2].Mouth[K%2];
            const double D=(E.P-P).SizeSquared();
            const double Alignment=-(E.In|Away);
            if(D>115.*115.||Alignment<.53)continue;
            const double Cost=D+(1.-Alignment)*25000.;
            if(Cost<E.Cost){E.Id=Id;E.Z=Z;E.Cost=Cost;}
        }
    }
    void Cross(FVector2D P,FVector2D Q,double Z0,double Z1,int32 A,int32 B){
        const auto* Local=Below.Find(Bin((P+Q)*.5));
        if(!Local)return;
        const auto D=Q-P;
        for(const auto& Piece:*Local){
            const auto E=Piece.B-Piece.A;
            const double Den=FVector2D::CrossProduct(D,E);
            if(FMath::Abs(Den)<FMath::Max(1.,.26*D.Size()*E.Size()))continue;
            const double T=FVector2D::CrossProduct(Piece.A-P,E)/Den;
            const double U=FVector2D::CrossProduct(Piece.A-P,D)/Den;
            if(T<0.||T>1.||U<0.||U>1.)continue;
            auto& Route=Routes[Piece.Route];
            const double S=Piece.Along+U*E.Size();
            if(FMath::Min(S,Route.Length-S)<325.)continue;
            Route.Crossings.Add({A,B,S,FMath::Min(Z0,Z1)});
        }
    }
    void Apply(NRTransportProfile::Network& Network)const{
        for(const auto& Way:Routes){
            const auto& A=Way.Mouth[0];const auto& B=Way.Mouth[1];
            if(A.Id<0||B.Id<0||A.Id==B.Id||!FMath::IsFinite(A.Z)||!FMath::IsFinite(B.Z))continue;
            // A corrupt height sample must not pull the neighbourhood down.
            if(FMath::Abs(A.Z-B.Z)>Way.Length*.22+1800.)continue;
            Network.LinkPair(A.Id,B.Id,Way.Length*.095);
            for(const auto& X:Way.Crossings){
                if(X.A==A.Id||X.B==A.Id||X.A==B.Id||X.B==B.Id)continue;
                const double T=X.Along/Way.Length;
                const double Rise=FMath::Clamp(B.Z-A.Z,-Way.Length*.095,Way.Length*.095);
                const double At=(A.Z+B.Z)*.5+(T-.5)*Rise;
                const double Cut=At+670.-X.Upper;
                if(Cut<=0.||Cut>1250.)continue;
                Network.Cap(A.Id,At-Cut-T*Rise);
                Network.Cap(B.Id,At-Cut+(1.-T)*Rise);
                Network.Add(0.,0.,X.Upper,X.A);
                Network.Add(0.,0.,X.Upper,X.B);
            }
        }
    }
};
} // namespace NRTransportTunnel
