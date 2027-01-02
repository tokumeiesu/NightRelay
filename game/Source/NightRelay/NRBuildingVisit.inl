// Entry is bound to a facade, never a persistent pointer into the mutable
// streamed block array. Floors adjacent to the walker remain physically connected.
namespace NRVisit {
using FHouse=NRCityArchitecture::FHouse;
inline bool Covers(const FHouse& H,const FVector2D& P,double Slack=0.){
    if((P-H.Center).SizeSquared()>FMath::Square(H.Radius+Slack))return false;
    bool Inside=false;
    for(int32 I=0,J=H.Base.Num()-1;I<H.Base.Num();J=I++){
        const FVector2D A(H.Base[J]),B(H.Base[I]);
        if((A.Y>P.Y)!=(B.Y>P.Y)&&P.X<(B.X-A.X)*(P.Y-A.Y)/(B.Y-A.Y)+A.X)Inside=!Inside;
        if(Slack>0.){
            const FVector2D D=B-A;
            const auto M=A+D*FMath::Clamp(FVector2D::DotProduct(P-A,D)/FMath::Max(.01,D.SizeSquared()),0.,1.);
            if((P-M).SizeSquared()<Slack*Slack)return true;
        }
    }
    return Inside;
}
struct FDoor {
    TWeakObjectPtr<UProceduralMeshComponent> Source;
    FVector2D Center=FVector2D::ZeroVector;
    FVector Front=FVector::ZeroVector,Out=FVector::ForwardVector;
    int32 Side=INDEX_NONE,Floors=1,Kind=0;
    uint32 Seed=0;
    double Length=0.,Along=0.,Eaves=0.;
    bool Survey=false,Tenant=false;
    bool Same(const FHouse& H)const{return Source==H.Source&&(Center-H.Center).SizeSquared()<1.;}
    double Distance(const FVector& P)const{return FVector::Dist2D(P,Front);}
    bool AtDoor(const FVector& P)const{
        return Source.IsValid()&&Distance(P)<293.&&FMath::Abs(P.Z-Front.Z-89.)<176.&&((P-Front)|Out)>-32.;
    }
};
inline FDoor Door(const FHouse& H,int32 Edge,double Offset=-1.){
    FDoor D;const int32 Next=(Edge+1)%H.Base.Num();
    const auto A=H.Base[H.Reverse?Next:Edge],B=H.Base[H.Reverse?Edge:Next];
    D.Source=H.Source;D.Center=H.Center;D.Side=Edge;D.Length=FVector::Dist2D(A,B);
    D.Kind=H.Plan.Kind;D.Seed=H.Plan.Seed;
    D.Eaves=FMath::Min(H.Cornice[Edge],H.Cornice[Next]);
    const double Step=D.Length/H.BayCount(D.Length);
    D.Along=Offset>=0.?Offset:Edge==H.Plan.Front&&Step>.01?
        FMath::Clamp((FMath::FloorToDouble(D.Length*(H.Reverse?1.-H.Plan.U:H.Plan.U)/Step)+.5)*Step,Step*.5,D.Length-Step*.5):D.Length*.5;
    D.Front=FMath::Lerp(A,B,D.Along/FMath::Max(D.Length,.01));
    D.Out=FVector::CrossProduct((B-A).GetSafeNormal2D(),FVector::UpVector);
    D.Floors=FMath::Clamp(H.Plan.Levels>0?H.Plan.Levels:FMath::RoundToInt((D.Eaves-D.Front.Z)/316.),1,150);
    D.Survey=H.Composite||(H.Protected.IsValidIndex(Edge)&&H.Protected[Edge])||H.Source->ComponentHasTag(TEXT("NROpenShape"));
    D.Tenant=H.ShopSpaces.ContainsByPredicate([](const auto& Space){return Space.Actor.IsValid();});
    return D;
}
// Local X faces outdoors. Measured storeys and every route through the core
// use the same array of finished-floor heights (no detached interior map).
using namespace NRRetail;
struct FVoid {
    double Front=0.,Rear=0.,Y=0.,W=0.;
    bool Exists()const{return W>0.&&Rear>Front;}
    bool Has(FVector P,double Margin=0.)const{
        return Exists()&&-P.X>Front-Margin&&-P.X<Rear+Margin&&FMath::Abs(P.Y-Y)<W*.5+Margin;
    }
    void Cut(FProcMeshSection& Layer)const{
        if(!Exists())return;
        const auto Bay=NROpenings::FBay::At({-(Front+Rear)*.5,Y,0.},FVector::ForwardVector,W+6.,3.);
        NROpenings::Carve(Layer,FTransform::Identity,Bay,(Rear-Front)*.5,(Rear-Front)*.5,22.);
    }
};
inline UBoxComponent* Solid(AActor* A,FVector Center,FVector Extent,double Pitch=0.,double Yaw=0.){
    auto* Box=NewObject<UBoxComponent>(A);A->AddInstanceComponent(Box);
    Box->SetMobility(EComponentMobility::Movable);Box->SetupAttachment(A->GetRootComponent());
    Box->SetRelativeLocationAndRotation(Center,FRotator(Pitch,Yaw,0.));
    Box->SetBoxExtent(Extent);Box->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    Box->SetCollisionResponseToAllChannels(ECR_Ignore);
    for(auto Channel:{ECC_Pawn,ECC_Vehicle,ECC_Camera,ECC_Visibility})Box->SetCollisionResponseToChannel(Channel,ECR_Block);
    Box->SetGenerateOverlapEvents(false);Box->SetCanEverAffectNavigation(false);Box->RegisterComponent();return Box;
}
inline void Run(AActor* A,FVector From,FVector To,double Width,double Thickness=12.){
    const FVector Delta=To-From;const FRotator Ang=Delta.Rotation();
    auto* Ramp=Solid(A,(From+To)*.5-Ang.RotateVector(FVector(0,0,Thickness*.5)),
        {Delta.Size()*.5+1.,Width*.5,Thickness*.5},Ang.Pitch,Ang.Yaw);
    Ramp->SetWalkableSlopeOverride(FWalkableSlopeOverride(WalkableSlope_Increase,53.f));
}
inline void Handrail(NRCoach::FBody& Kit,FVector A,FVector B,FLinearColor Tint,double R=2.8){
    const FVector D=(B-A).GetSafeNormal();
    const FVector U=FVector::CrossProduct(D,FVector::UpVector).GetSafeNormal()*R;
    const FVector V=FVector::CrossProduct(U,D);
    const FVector Corners[]={U+V,U-V,-U-V,V-U};
    for(int I=0;I<4;++I){
        const auto& L=Corners[I];const auto& H=Corners[(I+1)%4];
        Kit.Face(A+L,A+H,B+H,B+L,Tint);
    }
}
struct FDeck{
    int32 Index=0;
    TWeakObjectPtr<AActor> Actor;
    TArray<TWeakObjectPtr<AActor>> Furniture;
    TWeakObjectPtr<UBoxComponent> Gate;
    TWeakObjectPtr<USceneComponent> Shutters[2];
    TWeakObjectPtr<UProceduralMeshComponent> Belt[2];
    FNRMeshData Steps;
    TArray<FVector> Pattern;
    double Slide=0.,NextTread=0.;
    void Release(){
        if(auto* A=Actor.Get())A->Destroy();
        for(auto& F:Furniture)if(auto* A=F.Get())A->Destroy();
        Furniture.Reset();Actor.Reset();
    }
};
struct FPlan{
    FDoor D;
    TArray<FVector2D> Outline;
    TArray<UE::Geometry::FIndex3i> Tris;
    TArray<double> Z;
    FVoid Stair,Lift,Belt;
    double Span=0.,Depth=0.,Width=0.,Area=0.,Head=0.,StepUp=0.,Roof=0.;
    bool Station=false,Shop=false;
    FString StationName;
    double Level(int32 J)const{return Z.IsValidIndex(J)?Z[J]:Roof;}
    int32 Nearest(double Height)const{
        int32 J=0;while(J+1<Z.Num()&&Height>(Z[J]+Z[J+1])*.5)++J;return J;
    }
    FVector Local(const FVector& P)const{return D.Out.Rotation().UnrotateVector(P-D.Front);}
    FVector At(const FVector& P)const{return D.Front+D.Out.Rotation().RotateVector(P);}
    bool Contains(const FVector& P)const{
        if(P.Z<-32.||P.Z>=Roof+8.)return false;
        bool In=false;
        for(int32 I=0,J=Outline.Num()-1;I<Outline.Num();J=I++){
            const auto &A=Outline[J],&B=Outline[I];
            if((A.Y>P.Y)!=(B.Y>P.Y)&&P.X<(B.X-A.X)*(P.Y-A.Y)/(B.Y-A.Y)+A.X)In=!In;
        }
        return In;
    }
    template<class GroundFn,class Exposed>
    bool Make(const FHouse& H,GroundFn&& Terrain,Exposed&& Clear,const TArray<FShop>& Tenants){
        if(!H.Source.IsValid()||H.Base.Num()<3)return false;
        double Best=-DBL_MAX;
        for(int32 I=0;I<H.Base.Num();++I){
            const auto Edge=Door(H,I);if(Edge.Length<114.||H.Plan.Shared(I))continue;
            const double L=Edge.Length;
            for(double Offset:{Edge.Along,L*.5,L*.26,L*.74,FMath::Min(L*.5,101.),L-FMath::Min(L*.5,101.)}){
                auto T=Door(H,I,Offset);double Space=FMath::Min(Offset,L-Offset)*2.-8.;
                for(const auto& Slot:H.ShopSpaces)if(Slot.Side==I&&Slot.Actor.IsValid()&&!Slot.Actor->ActorHasTag(TEXT("NRThrough")))
                    Space=FMath::Min(Space,2.*FMath::Max(Slot.L-Offset,Offset-Slot.R)-14.);
                if(Space<106.)continue;
                const double Sill=Terrain(T.Front);
                if(!FMath::IsFinite(Sill))continue;
                T.Front.Z=Sill;
                double W=FMath::Min(Space-2.,1760.);
                const double Tall=T.Eaves-Sill;
                for(int32 N=0;W>=104.&&N<12;++N,W*=.78){
                    const double V=DepthAt(H,I,T.Front,T.Out,W,2600.)-8.;
                    if(V<108.)continue;
                    FShop Region;Region.Start=T.Front;Region.Out=T.Out;Region.Clear=242.;Region.Width=W;Region.Depth=V;
                    if(Tenants.ContainsByPredicate([&](const FShop& R){return Overlap(R,Region);}))continue;
                    double Weight=FMath::Min(W,790.)*.51+FMath::Min(V,970.)*.35;
                    if(I==H.Plan.Front)Weight+=240.;
                    if(FMath::Abs(Offset-Edge.Along)<.01)Weight+=I==H.Plan.Front?378.:32.;
                    if(T.Floors>1&&W>=207.&&V>480.)Weight+=230.;
                    if(Tall<230.)Weight-=620.;
                    if(Tall<206.)continue;
                    if(Weight<=Best)break;
                    if(!Clear(T.Front+T.Out*85.)||!Clear(T.Front+T.Out*152.))continue;
                    const double Street=Terrain(T.Front+T.Out*123.);
                    if(!FMath::IsFinite(Street)||FMath::Abs(Street-Sill)>87.)continue;
                    Weight-=FMath::Abs(Street-Sill)*3.;
                    if(Weight>Best){Best=Weight;D=T;Span=W;Depth=V;}
                    break;
                }
            }
        }
        if(D.Side==INDEX_NONE)return false;
        Shop=!Tenants.IsEmpty();
        const FVector Right=FVector::CrossProduct(FVector::UpVector,D.Out);
        double High=D.Front.Z;
        for(int K=1;K<=5;++K)for(double S:{-.45,0.,.45}){
            const auto Ground=Terrain(D.Front-D.Out*(FMath::Min(Depth,820.)*.2*K)+Right*(S*Span));
            if(FMath::IsFinite(Ground))High=FMath::Max(High,Ground);
        }
        StepUp=FMath::Clamp(High-D.Front.Z+5.,5.,58.);
        D.Front.Z+=StepUp;
        for(const auto& V:H.Base)Outline.Emplace(Local(V));
        for(int32 I=0;I<Outline.Num();++I)Area+=FVector2D::CrossProduct(Outline[I],Outline[(I+1)%Outline.Num()]);
        Area=FMath::Abs(Area)*.00005;
        PolygonTriangulation::TriangulateSimplePolygon(Outline,Tris,false);
        if(!Tris.Num())return false;
        const double Available=FMath::Max(221.,D.Eaves-D.Front.Z-7.);
        Width=FMath::Clamp(Span-8.,96.,Station?257.:Area>200.?169.:133.);
        const double OutsideZ=Terrain(D.Front+D.Out*129.);
        if(FMath::IsFinite(OutsideZ))StepUp=FMath::Clamp(D.Front.Z-OutsideZ,-48.,115.);
        Head=FMath::Min(Available-8.,Station?268.:224.);
        Roof=Available;
        if(!H.SurveyStoreys.IsEmpty()&&H.SurveyStoreys.Last()+205.<=Available)Z=H.SurveyStoreys;
        else{
            D.Floors=FMath::Clamp(D.Floors,1,FMath::Max(1,FMath::FloorToInt(Available/232.)));
            for(int32 J=0;J<D.Floors;++J)Z.Add(J*(Available/D.Floors));
        }
        D.Floors=Z.Num();
        Head=FMath::Min(Head,Level(1)-14.);
        if(Head<190.)return false;
        if(Z.Num()<2)return true;
        double Peak=0.;for(int32 I=1;I<Z.Num();++I)Peak=FMath::Max(Peak,Z[I]-Z[I-1]);
        // Two opposed flights fit small houses. A second, independent core
        // (and paired moving stairs in busy public buildings) needs circulation
        // space at both ends, not just a large total footprint.
        const double Lobby=FMath::Clamp(Depth*.25,99.,182.);
        const double RunMin=FMath::Max(152.,Peak*.47);
        const double RunSize=FMath::Min(Depth-Lobby-105.,FMath::Max(185.,Peak*.79));
        const bool Walk=Span>=206.&&RunSize>=RunMin;
        const bool HasCar=!Walk||(Span>431.&&(Station||D.Floors>=4||Area>=390.));
        const double Half=Span*.5;
        if(Walk){
            const double SW=FMath::Clamp(Span*.4,202.,278.);
            Stair={Lobby,Lobby+RunSize+101.,-Half+SW*.5+2.,SW};
        }
        if(HasCar&&Depth>183.&&Span>=99.){
            const double W=FMath::Clamp(Span-8.,96.,182.);
            const double Size=FMath::Clamp(Depth-90.,91.,172.);
            Lift={Lobby,Lobby+Size,Half-W*.5-3.,W};
            if(Lift.Rear>Depth-2.){Lift.Rear=Depth-2.;Lift.Front=Lift.Rear-Size;}
        }
        if(Walk&&(Station||((D.Kind==3||D.Kind==4||D.Kind==6)&&Area>=270.))){
            const double LimitL=Stair.Y+Stair.W*.5+80.;
            const double LimitR=Lift.Exists()?Lift.Y-Lift.W*.5-80.:Half-80.;
            const double Len=Peak*1.75;
            if(LimitR-LimitL>=242.&&Depth>=Lobby+Len+155.)
                Belt={Lobby,Lobby+Len,(LimitL+LimitR)*.5,FMath::Min(301.,LimitR-LimitL)};
        }
        return true;
    }
    #include "NRStationWalk.inl"
    void Deck(AActor* A,int32 Index,bool Cap=false)const{
        // Top and soffit share a single collision-bearing top surface. The
        // plan is triangulated before cutting so re-entrant corners stay open.
        const bool Home=D.Kind<3&&!Station;
        FNRMeshData Data;const int32 N=Outline.Num();
        const auto Shade=Home?Finish::Wood(RGB(0xb29271)):Finish::Ceramic(RGB(Station?0x899196:0xa9aeae));
        for(int32 Side=0;Side<2;++Side){
            for(const auto& V:Outline)Data.Vertex(FVector(V,-Side*10.),Side?-FVector::UpVector:FVector::UpVector,
                     V,Side?RGB(0xd6d8d9):Shade,FVector::ForwardVector);
            for(const auto& T:Tris){
                int32 B=T.B,C=T.C;
                if((FVector2D::CrossProduct(Outline[B]-Outline[T.A],Outline[C]-Outline[T.A])>0.)!=bool(Side))Swap(B,C);
                Data.I.Append({T.A+Side*N,B+Side*N,C+Side*N});
            }
        }
        FProcMeshSection S;FNRMeshData::Pack(MoveTemp(Data),S,true);
        if(!Cap&&Index==0&&!Mouths.IsEmpty())OpenSubway(S);
        if(!Cap&&Index>0){Stair.Cut(S);Lift.Cut(S);Belt.Cut(S);}
        if(!Cap&&Index==0)for(auto& Hole:Storefronts){
            // Ground-floor shops own the finish and threshold under their room.
            const auto Center=Local(Hole.Start-Hole.Out*(Hole.Depth*.5));
            NROpenings::Carve(S,FTransform::Identity,NROpenings::FBay::At({Center.X,Center.Y,0.},
                D.Out.Rotation().UnrotateVector(Hole.Out),Hole.Width+5.,3.),Hole.Depth*.5,Hole.Depth*.5,21.);
        }
        if(!S.ProcIndexBuffer.Num())return;
        auto* M=NewObject<UProceduralMeshComponent>(A);
        A->AddInstanceComponent(M);M->SetupAttachment(A->GetRootComponent());
        M->SetRelativeLocation({0.,0.,Cap?Roof-Level(Index):0.});
        M->bUseAsyncCooking=false;M->bUseComplexAsSimpleCollision=true;M->SetGenerateOverlapEvents(false);
        M->SetCollisionEnabled(ECollisionEnabled::QueryOnly);M->SetCollisionResponseToAllChannels(ECR_Block);
        M->SetCanEverAffectNavigation(false);M->RegisterComponent();M->SetProcMeshSection(0,S);
        if(auto* Mat=NamedMaterial(TEXT("M_NRShopSurface")))M->SetMaterial(0,Mat);
    }
    TArray<FShop> Storefronts;
    void Entry(AActor* A,FShop& R)const{
        R.Actor=A;R.Start=D.Front;R.Out=D.Out;R.Source=D.Source;
        R.Hinged=!Station&&Width>=111.&&Width<=138.&&Depth>158.&&FMath::Abs(StepUp)<26.;
        R.Width=Span;R.Depth=Depth;R.Door=Width;R.Top=Head;R.Clear=Level(1);
        R.Entry=D.Front+D.Out*125.;NRCoach::FBody Trim;
        const auto Steel=Finish::Metal(RGB(0xaab9ba)),Dark=Finish::Metal(RGB(0x263342));
        const auto Mark=Finish::Lamp(RGB(Station?0x63d3aa:0xffd795));
        const double Apron=FMath::Max(129.,FMath::Abs(StepUp)*2.4);
        Run(A,{0,0,.6},{Apron,0,2.-StepUp},Width+9.);
        Trim.Face({0,-Width*.5,.6},{Apron,-Width*.5,2.-StepUp},{Apron,Width*.5,2.-StepUp},{0,Width*.5,.6},Steel);
        Trim.Part(5.,0.,Head,27.,Width+19.,8.,Dark);
        Trim.Part(19.,0.,Head+1.,5.,Width+12.,2.,Mark);
        for(int32 I=0;I<2;++I){
            const double S=I?1.:-1.;
            Trim.Part(1.,S*(Width*.5+3.),-9.,21.,7.,Head+10.,Steel);
            Trim.Part(-4.,S*(Width*.5+5.),-9.,22.,4.,Head+12.,Dark);
            NRCoach::FBody Leaf;
            Pane(Leaf,0.,0.,11.,Width*.5-3.,Head-6.);
            for(double Edge:{-1.,1.})Leaf.Part(0.,Edge*(Width*.25-1.5),0.,4.,3.,Head,Dark);
            Leaf.Part(0.,0.,0.,5.,Width*.5,11.,Steel);
            Leaf.Part(0.,0.,Head-6.,5.,Width*.5,6.,Dark);
            Leaf.Part(0.,0.,101.,3.,Width*.5,4.,Mark);
            FitLeaf(R,I,Leaf,Head);
        }
        if(Station){
            Trim.Part(5.,0.,Head+8.,32.,Width+15.,32.,RGB(0x17464d));
            Caption(A,{22.,0.,Head+23.},StationName.IsEmpty()?TEXT("駅  /  STATION"):StationName,Width-12.,19.,RGB(0xecfcf9));
        }else if(D.Floors>1){
            Trim.Part(12.,Width*.5+14.,110.,6.,20.,34.,Dark);
            Caption(A,{16.,Width*.5+14.,126.},TEXT("1F"),15.,10.,RGB(0xffeecc));
        }
        Finish::Publish(Trim,A);
    }
    void Flights(AActor* A,NRCoach::FBody& B,double Height)const{
        const auto& F=Stair;
        const auto Tread=Finish::Wood(RGB(D.Kind<3?0x927056:0x878781)),Rail=Finish::Metal(RGB(0x475058));
        const double Back=F.Rear-100.,Length=Back-F.Front,Lane=F.W*.5;
        B.Part(-Back-50.,F.Y,Height*.5-11.,100.,F.W,11.,Tread);
        Solid(A,{-Back-50.,F.Y,Height*.5-6.},{50.,Lane,6.});
        B.Part(-F.Rear+2.,F.Y,Height*.5,4.,F.W,84.,Rail);
        Solid(A,{-F.Rear+2.,F.Y,Height*.5+42.},{2.,Lane,42.});
        const int32 Count=FMath::Clamp(FMath::CeilToInt(Height/35.),6,28);
        const double Riser=Height/(Count*2.),Pitch=Length/Count;
        for(int32 Flight=0;Flight<2;++Flight){
            const double Y=F.Y+(Flight?.5:-.5)*Lane;
            const double X=Flight?-Back:-F.Front,DX=Flight?Pitch:-Pitch,Start=Flight?Height*.5:0.;
            const FVector Foot(X,Y,Start),Top(X+DX*Count,Y,Start+Height*.5);
            Run(A,Foot,Top,Lane);
            for(int32 I=0;I<Count;++I){
                const double PX=X+DX*(I+.5),Z0=Start+Riser*I;
                B.Part(PX,Y,Z0-8.,Pitch+.3,Lane-1.,Riser+8.,Tread);
                B.Part(PX-DX*.415,Y,Z0+Riser,Pitch*.14,Lane-4.,.6,RGB(0xd3c8ae));
                if((I%3)==0)for(double Sign:{-1.,1.})
                    B.Part(PX,Y+Sign*(Lane*.5-2.),Z0+Riser,3.7,3.7,91.,Rail);
            }
            for(double S:{-1.,1.}){
                const FVector Shift(0.,S*(Lane*.5-2.),93.);
                Handrail(B,Foot+Shift,Top+Shift,Rail);
            }
        }
        // Guard the shaft from the adjacent corridor, leave both landings open.
        for(double S:{-1.,1.}){
            const double Y=F.Y+S*(Lane-1.);
            Solid(A,{-(F.Front+F.Rear)*.5,Y,(Height+78.)*.5},{(F.Rear-F.Front)*.5,2.,(Height+78.)*.5});
            B.Part(-(F.Front+F.Rear)*.5,Y,0.,F.Rear-F.Front,3.,Height+79.,RGB(0x56717a),true);
        }
        Solid(A,{-(F.Front+Back)*.5,F.Y,Height*.5},{Length*.5,2.,Height*.5});
        Solid(A,{-F.Rear,F.Y,Height*.5},{2.,Lane,Height*.5});
    }
    void MovingStairs(AActor* A,NRCoach::FBody& B,double Rise,FDeck& Story)const{
        const FVoid& F=Belt;
        const double Lane=F.W*.5;
        const auto Body=Finish::Metal(RGB(0x606d76));
        for(int32 I=0;I<2;++I){
            const double Y=F.Y+(I?.5:-.5)*Lane;
            Run(A,{-F.Front,Y,0.},{-F.Rear,Y,Rise},Lane);
            B.Part(-F.Front+14.,Y,0.,28.,Lane-9.,1.,Body);
            B.Part(-F.Rear-13.,Y,Rise,26.,Lane-9.,1.,Body);
            B.Part(-F.Front+22.,Y,1.,4.,Lane-9.,.7,RGB(0xffbe33));
            B.Part(-F.Rear-22.,Y,Rise+1.,4.,Lane-9.,.7,RGB(0xffbe33));
            const double Sign=I?-1.:1.;
            for(double S:{-1.,1.}){
                const FVector P(-F.Front+10.,Y+S*(Lane*.5-4.),0.);
                const FVector Q(-F.Rear-10.,P.Y,Rise),Up(0,0,94.);
                B.Face(P,Q,Q+Up,P+Up,RGB(0x6796a5),true);
                Handrail(B,P+Up,Q+Up,RGB(0x19292f),4.);
                Handrail(B,P+Up*.14,Q+Up*.14,Body,8.);
                Solid(A,(P+Q+Up)*.5,{(Q-P).Size()*.5,4.,46.},(Q-P).Rotation().Pitch,180.);
            }
            const auto Signal=Finish::Lamp(RGB(I?0xff7056:0x5fe6a1));
            B.Part(-F.Front+12.,Y-Sign*(Lane*.5-5.),68.,7.,9.,17.,Signal);
            Story.Belt[I]=NewObject<UProceduralMeshComponent>(A);
            auto* M=Story.Belt[I].Get();A->AddInstanceComponent(M);M->SetupAttachment(A->GetRootComponent());
            M->SetMobility(EComponentMobility::Movable);M->SetCastShadow(false);M->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            M->RegisterComponent();M->SetMaterial(0,NamedMaterial(TEXT("M_NRShopSurface")));
        }
    }
    void AnimateBelt(FDeck& Story,ANRCharacter* Walker,double Time,double Dt)const{
        if(!Belt.Exists()||!Story.Belt[0].IsValid()||!Story.Belt[1].IsValid())return;
        const double H=Z[Story.Index+1]-Z[Story.Index],Len=Belt.Rear-Belt.Front;
        const int32 Count=FMath::Max(5,FMath::RoundToInt(Len/31.));
        const double Step=Len/Count,Lane=Belt.W*.5;
        const FVector Feet=Local(Walker->GetActorLocation())-FVector::UpVector*Walker->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
        const double T=(-Feet.X-Belt.Front)/Len;
        const bool Visible=Time>=Story.NextTread;
        if(Visible)Story.NextTread=Time+1./59.94;
        auto& G=Story.Steps;
        if(G.V.IsEmpty()){
            // Both lanes share the same tessellation. Only the step positions
            // change as the end two treads slide under the landing plates.
            NRCoach::FBody Unit;
            Unit.Part(-.5,0.,-H/Count-2.,1.,Lane-11.,H/Count+2.,Finish::Metal(RGB(0x667078)));
            Unit.Part(-.05,0.,0.,.1,Lane-14.,.6,RGB(0xe2b635));
            Story.Pattern=Unit.Body.V;
            G.V.SetNumUninitialized((Count+1)*Story.Pattern.Num());
            for(int32 J=0;J<=Count;++J){
                G.N.Append(Unit.Body.N);G.UV.Append(Unit.Body.UV);G.C.Append(Unit.Body.C);G.T.Append(Unit.Body.T);
                for(int32 Index:Unit.Body.I)G.I.Add(Index+J*Story.Pattern.Num());
            }
        }
        for(int32 I=0;I<2;++I){
            const double Side=I?1.:-1.,Y=Belt.Y+Side*Lane*.5;
            auto* M=Story.Belt[I].Get();
            if(Visible){
                const double Phase=FMath::Frac(Time*52./Step);
                for(int32 J=-1;J<Count;++J){
                    const double A0=FMath::Clamp(J+(I?1.-Phase:Phase),0.,double(Count));
                    const double B0=FMath::Clamp(J+(I?1.-Phase:Phase)+1.,0.,double(Count));
                    const double WidthX=FMath::Max(.01,(B0-A0)*Step);
                    const FVector Base(-Belt.Front-A0*Step,Y,(A0+B0)*.5*H/Count);
                    int32 K=(J+1)*Story.Pattern.Num();
                    for(const auto& Corner:Story.Pattern)G.V[K++]=Base+FVector(Corner.X*WidthX,Corner.Y,Corner.Z);
                }
                if(!M->GetNumSections())G.Section(M,0,false);
                else M->UpdateMeshSection_LinearColor(0,G.V,G.N,G.UV,G.C,G.T,false);
            }
            if(FMath::Abs(Feet.Y-Y)<Lane*.5-4.&&T>=-.017&&T<=1.017&&
               FMath::Abs(Feet.Z-Z[Story.Index]-T*H)<24.&&Walker->GetCharacterMovement()->IsMovingOnGround()){
                FHitResult Contact;
                Walker->GetCharacterMovement()->SafeMoveUpdatedComponent((D.Out-FVector::UpVector*(H/Len))*(Side*52.*Dt),
                    Walker->GetActorQuat(),true,Contact);
            }
        }
    }
    void Landing(AActor* A,NRCoach::FBody& Kit,double H,FDeck& Story)const{
        const double W=Lift.W,Y=Lift.Y,X=-Lift.Front,Length=Lift.Rear-Lift.Front;
        const auto Frame=Finish::Metal(RGB(0x3c474f)),Silver=Finish::Metal(RGB(0x919d9f));
        const double HeadRoom=FMath::Min(206.,H-9.);
        for(int32 I=0;I<2;++I){
            const double S=I?1.:-1.,Edge=Y+S*(W*.5-2.);
            Kit.Part(X-Length*.5,Edge,0.,Length,4.,H,Frame);
            Solid(A,{X-Length*.5,Edge,H*.5},{Length*.5,2.,H*.5});
            Kit.Part(X,Edge,0.,8.,6.,HeadRoom,Silver);
            NRCoach::FBody Plate;
            Plate.Part(0.,0.,0.,4.,W*.5,HeadRoom,Silver);
            Plate.Part(2.5,-S*(W*.25-1.),.5,1.5,2.,HeadRoom-.5,Frame);
            auto* M=Plate.Publish(A);M->SetMaterial(0,NamedMaterial(TEXT("M_NRShopSurface")));
            M->SetRelativeLocation({X+1.,Y+S*W*.25,0.});Story.Shutters[I]=M;
        }
        Kit.Part(-Lift.Rear,Y,0.,4.,W,H,Frame);
        Solid(A,{-Lift.Rear,Y,H*.5},{2.,W*.5,H*.5});
        Story.Gate=Solid(A,{X,Y,HeadRoom*.5},{3.,W*.5,HeadRoom*.5});
        Kit.Part(X,Y,HeadRoom,8.,W,H-HeadRoom,Frame);
        Kit.Part(X+3.,Y,HeadRoom+2.,4.,48.,15.,RGB(0x122226));
        Caption(A,{X+6.,Y,HeadRoom+10.},FString::Printf(TEXT("%d F"),Story.Index+1),39.,10.,RGB(0xb6faec));
        Kit.Part(X+5.,Y-W*.5,86.,4.,12.,36.,Silver);
        for(int32 I=0;I<2;++I)Kit.Part(X+8.,Y-W*.5,95.+I*14.,2.,6.,6.,Finish::Lamp(RGB(0x73dac6)));
    }
    void Decorate(AActor* A,NRCoach::FBody& Kit,FDeck& F,double H)const{
        const bool Home=D.Kind<3&&!Station;
        const auto Glow=Finish::Lamp(RGB(Home?0xffdfab:0xdef5ff));
        const auto Rail=Finish::Metal(RGB(Home?0x685248:0x344253));
        const double Mid=FMath::Min(Depth*.5,91.);
        const auto Label=FString::Printf(TEXT("%02d  /  %02d"),F.Index+1,Z.Num());
        const double E=FMath::Min(200.,H-18.);
        Kit.Part(-Mid,0.,H-13.,28.,FMath::Min(Span*.72,251.),3.,Rail);
        Kit.Part(-Mid,0.,H-15.,21.,FMath::Min(Span*.68,241.),2.,Glow);
        Light(A,{-Mid,0.,H-36.},Home?FLinearColor(1.f,.83f,.66f):FLinearColor(.83f,.94f,1.f),2000.f,675.f);
        if(Z.Num()>1){
            const double Left=-FMath::Min(Span*.5-17.,Width*.5+81.);
            if(F.Index>0||Left<-Width*.5-32.){
                Kit.Part(-7.,Left,E-48.,7.,54.,40.,Rail);
                Caption(A,{-11.,Left,E-28.},Label,48.,11.,RGB(0xfafaf5),180.f);
            }
        }
        if(Stair.Exists()){
            const double X=-Stair.Front,Y=Stair.Y;
            if(F.Index+1<Z.Num())Flights(A,Kit,H);
            else{
                // At the highest floor keep the down flight open, close the
                // unused half, and fit a guard behind the last top landing.
                const double Back=-Stair.Rear,Length=Stair.Rear-Stair.Front;
                for(double S:{-1.,1.}){
                    Kit.Part(X-Length*.5,Y+S*Stair.W*.5,0.,Length,5.,92.,Rail);
                    Solid(A,{X-Length*.5,Y+S*Stair.W*.5,46.},{Length*.5,2.5,46.});
                }
                Kit.Part(Back,Y,0.,5.,Stair.W,92.,Rail);
                Solid(A,{Back,Y,46.},{2.5,Stair.W*.5,46.});
                Kit.Part(X,Y-Stair.W*.25,0.,5.,Stair.W*.5,92.,Rail);
                Solid(A,{X,Y-Stair.W*.25,46.},{2.5,Stair.W*.25,46.});
            }
        }
        if(Belt.Exists()&&F.Index+1<Z.Num())MovingStairs(A,Kit,H,F);
        if(Lift.Exists())Landing(A,Kit,H,F);
        if(Depth>=510.){
            const double End=FMath::Max(FMath::Max(Stair.Rear,Belt.Rear),Lift.Rear);
            const double Gap=Depth-End;
            if(Gap>180.||!Belt.Exists()){
                const double PX=-FMath::Min(Depth-75.,FMath::Max(319.,End+100.));
                if(!Belt.Exists()||-PX>End+35.){
                    Kit.Part(PX,0.,H-14.,119.,21.,4.,Glow);
                    Light(A,{PX,0.,H-44.},Home?FLinearColor(1.f,.8f,.56f):FLinearColor(.85f,.92f,1.f),1700.f,810.f);
                }
            }
        }
        if(Station){
            Kit.Part(-Mid,0.,.1,33.,Span*.81,.45,RGB(0xe2b947));
            if(Span>350.&&H>273.){
                Kit.Part(-Mid,0.,H-54.,8.,208.,33.,RGB(0x15353d));
                Caption(A,{-Mid+5.,0.,H-37.},TEXT("改札口   /   Gates"),184.,17.,RGB(0xf4fff8));
            }
        }
        if(Depth<352.||Span<343.)return;
        // Leave a continuous 1.7 m route along the spine and never obstruct a
        // stair landing, the lift doors or access to the escalator.
        FShop R;R.Actor=A;R.Start=A->GetActorLocation();R.Out=D.Out;R.Width=Span;R.Depth=Depth;R.Clear=H;
        TArray<NRHome::FPiece> Layout;
        auto Piece=[&](int32 Type,double X,double Y,int32 Angle){
            NRHome::FPiece P{Type,Angle,int32((D.Seed+F.Index*3u+Layout.Num())%4u),X,Y};
            if(!NRHome::Fits(R,P,Layout))return;
            const FVector2D Half=P.Size()*.5;
            if(FMath::Abs(Y)-Half.Y<85.||-X-Half.X<85.)return;
            for(const auto& Hole:{Stair,Belt,Lift})if(Hole.Exists()&&
                FMath::Abs(Hole.Y-Y)<Half.Y+Hole.W*.5+51.&&-X+Half.X>Hole.Front-125.&&-X-Half.X<Hole.Rear+121.)return;
            if(auto* Prop=NRHome::Furnish(A->GetWorld(),R,P)){Layout.Add(P);F.Furniture.Add(Prop);}
        };
        for(int S:{-1,1}){
            const double Side=S*(Span*.5-108.);
            Piece(Station?0:Home&&F.Index&&S<0?3:0,-Depth+125.,Side,0);
            Piece(1,-Depth+237.,Side,0);
            if(Depth>720.){
                Piece(Station?0:6,-Depth+396.,Side,0);
                Piece(Home?7:5,-Depth+536.,Side,2);
            }
        }
    }
    void Build(UWorld* W,FDeck& Story,int32 J)const{
        AActor* A=Root(W,At({0,0,Z[J]}),D.Out.Rotation());if(!A)return;
        Story.Index=J;Story.Actor=A;A->Tags.AddUnique(TEXT("NRBuildingFloor"));
        Deck(A,J);if(J+1==Z.Num())Deck(A,J,true);
        NRCoach::FBody Kit;
        Decorate(A,Kit,Story,Level(J+1)-Z[J]);
        if(Kit.Body.I.Num())Finish::Publish(Kit,A);
    }
};
struct FCabin {
    TWeakObjectPtr<AActor> Car;
    TWeakObjectPtr<UBoxComponent> Floor;
    int32 Dock=0,Target=0,Selection=0;
    double Height=0.,Speed=0.,Due=0.,Dwell=0.;
    bool Moving=false,Occupied=false,Arrived=false;
    void Place(UWorld* W,const FPlan& Plan){
        const auto& F=Plan.Lift;if(!F.Exists())return;
        const double X=-(F.Rear+F.Front)*.5,Y=F.Y,Length=F.Rear-F.Front-5.,Width=F.W-8.;
        AActor* A=Root(W,Plan.At({X,Y,1.}),Plan.D.Out.Rotation());if(!A)return;
        Car=A;A->Tags.AddUnique(TEXT("NRLift"));
        NRCoach::FBody B;
        const auto Wall=Finish::Metal(RGB(0x87949b)),Trim=Finish::Metal(RGB(0xdfcaa8));
        B.Part(0.,0.,-11.,Length,Width,11.,Finish::Ceramic(RGB(0x4e5b62)));
        Floor=Solid(A,{0,0,-5.5},{Length*.5,Width*.5,5.5});
        B.Part(-Length*.5+1.,0.,0.,2.,Width,198.,Wall);
        B.Part(-Length*.5+3.,0.,85.,3.,Width,5.,Trim);
        for(double S:{-1.,1.})B.Part(0.,S*(Width*.5-1.),0.,Length,2.,198.,Wall);
        B.Part(0.,0.,198.,Length,Width,4.,Wall);
        B.Part(0.,0.,196.,Length*.67,Width*.61,2.,Finish::Lamp(RGB(0xd9faff)));
        B.Part(-Length*.5+4.,Width*.22,94.,5.,19.,53.,RGB(0x212831));
        for(int32 I=0;I<4;++I)for(int32 J=0;J<2;++J)
            B.Part(-Length*.5+7.,Width*.22+(J?4.:-4.),99.+11.*I,2.,5.,6.,Trim);
        auto* M=B.Publish(A);M->SetMaterial(0,NamedMaterial(TEXT("M_NRShopSurface")));
        Light(A,{0,0,165.},FLinearColor(.9f,.95f,1.f),335.f,187.f);
    }
    void Drive(const FPlan& Plan,TMap<int32,FDeck>& Built,ANRCharacter* Rider,FVector Foot,double Time,double Dt){
        const FVoid& Hole=Plan.Lift;
        if(!Car.IsValid()||!Floor.IsValid())return;
        const int32 J=Plan.Nearest(Foot.Z);
        const bool InRange=FMath::Abs(Foot.Y-Hole.Y)<Hole.W*.5+18.;
        const bool Close=InRange&&FMath::Abs(-Foot.X-Hole.Front)<127.&&FMath::Abs(Foot.Z-Plan.Z[J])<36.;
        const bool Aboard=Hole.Has(Foot)&&-Foot.X>Hole.Front+27.&&FMath::Abs(Foot.Z-Height)<37.;
        if(!Moving){
            if(Target!=Dock&&Occupied&&!Aboard)Target=Dock;
            if(Aboard&&!Occupied){
                Arrived=false;Selection=Dock+1<Plan.Z.Num()?Dock+1:Dock-1;Due=Time+2.5;
            }
            Occupied=Aboard;
            if(!Aboard){Arrived=false;Due=0.;}
            if(!Occupied&&Close&&J!=Dock&&Time>Dwell)Target=J;
            if(Aboard&&!Arrived&&Due>0.&&Time>=Due&&Selection!=Dock&&-Foot.X>Hole.Front+35.)
                Target=Selection;
            if(Target!=Dock&&(!Close||Aboard||J!=Dock)){
                auto* Stop=Built.Find(Dock);
                if(!Stop||Stop->Slide<.025){Moving=true;Speed=0.;}
            }
        }
        for(auto& KV:Built){
            auto& Deck=KV.Value;
            const bool Open=KV.Key==Dock&&Dock==Target&&!Moving;
            const double Slide=FMath::FInterpConstantTo(Deck.Slide,Open?1.:0.,Dt,1.71);
            if(Deck.Slide==Slide)continue;
            Deck.Slide=Slide;double Phase=Slide*Slide*(3.-2.*Slide);
            for(int32 I=0;I<2;++I)if(auto* Leaf=Deck.Shutters[I].Get())
                Leaf->SetRelativeLocation({-Hole.Front+1.,Hole.Y+(I?1.:-1.)*Hole.W*(.25+.53*Phase),0.});
            if(auto* Gate=Deck.Gate.Get())Gate->SetCollisionEnabled(Phase>.79?ECollisionEnabled::NoCollision:ECollisionEnabled::QueryOnly);
        }
        if(!Moving)return;
        const double Delta=Plan.Z[Target]-Height;
        const double Cruise=Plan.Z.Num()>15?475.:192.;
        Speed=FMath::Min(FMath::Min(Cruise,Speed+240.*Dt),FMath::Sqrt(2.*210.*FMath::Abs(Delta)));
        // The character movement component follows its movable floor base in
        // the normal walking tick. Never place the rider at the destination.
        if(Occupied&&Aboard&&Rider->GetCharacterMovement()->IsMovingOnGround()&&Rider->GetMovementBase()!=Floor.Get())
            Rider->SetBase(Floor.Get());
        Height+=FMath::Clamp(Delta,-Speed*Dt,Speed*Dt);
        if(FMath::Abs(Plan.Z[Target]-Height)<.05){
            Height=Plan.Z[Target];Dock=Target;Moving=false;Speed=0.;Dwell=Time+2.2;Arrived=Occupied;Due=0.;
        }
        Car->SetActorLocation(Plan.At({-(Hole.Rear+Hole.Front)*.5,Hole.Y,Height+1.}));
    }
    bool Pick(int32 Shift,int32 Count,double Time){
        if(Moving||!Occupied)return false;
        const int32 Base=Arrived?Dock:Selection;
        Selection=FMath::Clamp(Base+Shift,0,Count-1);Due=Time+1.65;Arrived=false;
        return true;
    }
};
struct FHall{
    FPlan Plan;
    FShop Entrance,TrackDoor;
    FCabin Lift;
    TMap<int32,FDeck> Built;
    TArray<TWeakObjectPtr<AActor>> Spare;
    double LastSeen=0.,AnimateAt=0.;
    bool Inside=false;
    int32 Floor=0;
    void Drop(){
        for(auto& Deck:Built)Deck.Value.Release();
        for(auto& Win:Entrance.Windows)if(Win.Streamed&&Win.Owner.IsValid())Win.Owner->Destroy();
        Entrance.Windows.Reset();
        if(auto* A=Entrance.Actor.Get())A->Destroy();
        if(auto* A=TrackDoor.Actor.Get())A->Destroy();
        if(auto* A=Lift.Car.Get())A->Destroy();
        for(const auto& Prop:Spare)if(Prop.IsValid())Prop->Destroy();
        Built.Reset();Spare.Reset();Inside=false;
    }
    #include "NROperableWindows.inl"
    #include "NRHallExit.inl"
    bool Begin(UWorld* W,FHouse& H,NROpenings::FRegistry& Registry,UProceduralMeshComponent* Detail){
        if(!Plan.D.Source.IsValid()||Plan.Z.IsEmpty())return false;
        AActor* A=Root(W,Plan.D.Front,Plan.D.Out.Rotation());if(!A)return false;
        A->Tags.AddUnique(TEXT("NRThrough"));
        Plan.Entry(A,Entrance);
        const double Wd=Plan.Width+13.;
        const auto& D=Plan.D;auto Bay=NROpenings::FBay::At(D.Front,D.Out,Wd,Plan.Head+4.);
        Bay.Threshold=FMath::Max(48.,Plan.StepUp+9.);
        H.ShopSpaces.RemoveAll([](const auto& Slot){return !Slot.Actor.IsValid();});
        H.ShopSpaces.Add({A,D.Side,D.Along-Wd*.5,D.Along+Wd*.5,Bay});
        Registry.Add(D.Source.Get(),A,Bay);
        if(H.ContactShell.IsValid())Registry.Add(H.ContactShell.Get(),A,Bay);
        if(Detail)NROpenings::CutDetail(Detail,TArray<NROpenings::FBay>{Bay});
        if(Plan.Platform.Story>=0){
            const auto& Link=Plan.Platform;
            auto Extra=Link.Gate;
            if(auto* Exit=Root(W,Extra.Front,Extra.Out.Rotation())){
                Exit->Tags.AddUnique(TEXT("NRThrough"));
                FPlan Portal;Portal.D=Extra;Portal.Depth=184.;Portal.Width=Link.Clear;Portal.Span=Link.Clear+36.;
                Portal.Head=Link.Height;Portal.Roof=Link.Height+39.;Portal.Station=true;Portal.StationName=Link.Name;
                Portal.Entry(Exit,TrackDoor);Plan.PlatformWalk(Exit);
                auto Cut=NROpenings::FBay::At(Extra.Front,Extra.Out,Link.Clear+12.,Link.Height+3.);
                if(Link.Story>0)Cut.Threshold=1.;
                H.ShopSpaces.Add({Exit,Extra.Side,Extra.Along-Link.Clear*.5-6.,Extra.Along+Link.Clear*.5+6.,Cut});
                Registry.Add(Extra.Source.Get(),Exit,Cut);
                if(H.ContactShell.IsValid())Registry.Add(H.ContactShell.Get(),Exit,Cut);
                if(Detail)NROpenings::CutDetail(Detail,TArray<NROpenings::FBay>{Cut});
            }
        }
        Lift.Place(W,Plan);
        Plan.Build(W,Built.FindOrAdd(0),0);
        return true;
    }
    void Update(ANRCharacter* Player,double Time,double Dt){
        const FVector P=Player->GetActorLocation();
        AnimateDoor(Entrance,P,true,Time,Dt);
        const bool NearGate=TrackDoor.Actor.IsValid()&&FVector::DistSquared(P,TrackDoor.Start)<FMath::Square(590.);
        if(TrackDoor.Actor.IsValid())AnimateDoor(TrackDoor,P,true,Time,Dt);
        auto Foot=Plan.Local(P);Foot.Z-=Player->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
        Inside=Plan.Contains(Foot);
        Floor=Plan.Nearest(Foot.Z);
        const int32 Center=Inside||Lift.Occupied?Floor:NearGate?Plan.Platform.Story:0;
        const int32 Span=Inside?1:0;
        int32 First=FMath::Max(0,Center-Span),Last=FMath::Min(Center+1,Plan.Z.Num()-1);
        // Keep the landing on the other side ready before the car stops.
        if(Lift.Moving&&Lift.Occupied&&FMath::Abs(Plan.Z[Lift.Target]-Lift.Height)<650.){
            First=FMath::Min(First,Lift.Target);Last=FMath::Max(Last,Lift.Target);
        }
        for(auto It=Built.CreateIterator();It;++It)if(It.Key()<First-1||It.Key()>Last+1){
            It.Value().Release();It.RemoveCurrent();
        }
        if(Inside||Lift.Occupied||NearGate||Plan.D.Distance(P)<409.){
            // Walking support takes priority. Only one speculative floor is
            // built per frame, with the next landing first when travelling.
            const int32 Ahead=Lift.Moving&&Lift.Target<Center?-1:1;
            for(int32 J:{Center,Center+Ahead,Center-Ahead,Lift.Target}){
                if(J<First||J>Last)continue;
                if(auto* FloorData=Built.Find(J);FloorData&&FloorData->Actor.IsValid())continue;
                Plan.Build(Player->GetWorld(),Built.FindOrAdd(J),J);
                if(J!=Center)break;
            }
        }
        Lift.Drive(Plan,Built,Player,Foot,Time,Dt);
        if(Plan.Belt.Exists())for(auto& Entry:Built)
            if(Inside||Entry.Key==0)Plan.AnimateBelt(Entry.Value,Player,Time,Dt);
    }
};
}

struct ANRGameMode::FBuildingVisit {
    TArray<TSharedPtr<NRVisit::FHall>> Near;
    TWeakPtr<NRVisit::FHall> Current,Prompt;
    TMap<FVector2D,double> Delay;
    double Next=0.;
};
#include "NRPortalSelection.inl"
bool ANRGameMode::InsideBuilding()const{
    return BuildingVisitState&&BuildingVisitState->Current.IsValid()&&!InShop()&&!AtHome();
}
void ANRGameMode::LeaveBuilding(bool){
    if(!BuildingVisitState)return;
    for(auto& H:BuildingVisitState->Near)H->Drop();
    BuildingVisitState.Reset();
    if(CityStudio)CityStudio->Openings.Refresh();
}
FString ANRGameMode::BuildingPrompt()const{
    if(!BuildingVisitState||InShop()||AtHome())return {};
    auto Hall=BuildingVisitState->Current.Pin();if(!Hall)Hall=BuildingVisitState->Prompt.Pin();
    if(!Hall)return {};
    auto& Cabin=Hall->Lift;const auto& P=Hall->Plan;
    if(Hall->ReturnHeld>.08)return FString::Printf(TEXT("玄関前に戻る　%d%%"),FMath::Clamp(FMath::RoundToInt(Hall->ReturnHeld*100./.92),0,100));
    if(Cabin.Occupied){
        if(Cabin.Moving)return FString::Printf(TEXT("エレベーター　%d 階へ移動中"),Cabin.Target+1);
        if(Cabin.Arrived)return FString::Printf(TEXT("%d 階に到着　　降りる  /  ホイールで次の階を選択"),Cabin.Dock+1);
        return FString::Printf(TEXT("行き先　%d 階　　ホイールで選択  /  自動出発"),Cabin.Selection+1);
    }
    FString Name=P.Station?(P.StationName.IsEmpty()?TEXT("駅舎"):P.StationName):FString();
    if(!Hall->Inside)return FString::Printf(TEXT("%s　玄関  /  歩いて入る　　%d 階建て"),*Name,P.Z.Num());
    if(P.Z.Num()<2)return (P.Station?Name:FString(TEXT("1 階")))+TEXT("　　Backspace 長押しで屋外へ");
    FString Access;
    if(P.Stair.Exists())Access+=TEXT("　階段");
    if(P.Belt.Exists())Access+=TEXT("　エスカレーター");
    if(P.Lift.Exists())Access+=TEXT("　エレベーター");
    return FString::Printf(TEXT("%s　%d / %d 階 %s　　Backspace 長押しで屋外へ"),*Name,Hall->Floor+1,P.Z.Num(),*Access);
}
bool ANRGameMode::LiftSelector(FKey Key){
    if(!InsideBuilding())return false;
    int32 Shift=0;
    if(Key==EKeys::MouseScrollUp||Key==EKeys::Gamepad_DPad_Right)Shift=1;
    if(Key==EKeys::MouseScrollDown||Key==EKeys::Gamepad_DPad_Left)Shift=-1;
    auto Cabin=BuildingVisitState->Current.Pin();
    return Shift&&Cabin&&Cabin->Lift.Pick(Shift,Cabin->Plan.Z.Num(),GetWorld()->GetTimeSeconds());
}
void ANRGameMode::TickBuildings(APawn* Pawn){
    auto* C=Cast<ANRCharacter>(Pawn);
    if(!C||!CityStudio||bEarthPreview||bTunnelLocalGeo||TransitScene.IsRiding()||C->IsTransitManaged()||C->InWater()){
        LeaveBuilding(false);return;
    }
    if(bStartupProfileMenu)return;
    const FVector P=C->GetActorLocation();
    const FVector2D XY(P);
    const double T=GetWorld()->GetTimeSeconds(),Dt=GetWorld()->GetDeltaSeconds();
    if(!BuildingVisitState)BuildingVisitState=MakeShared<FBuildingVisit>();
    auto& V=*BuildingVisitState;
    V.Prompt.Reset();V.Current.Reset();
    double Limit=357.;
    for(int32 I=V.Near.Num()-1;I>=0;--I){
        auto Hall=V.Near[I];const auto& Door=Hall->Plan.D;
        auto* M=Door.Source.Get();
        const bool Here=Hall->Plan.Contains(Hall->Plan.Local(P-FVector(0.,0.,82.)));
        const bool Visible=M&&M->IsVisible()&&IsValid(M->GetOwner())&&!M->GetOwner()->IsHidden();
        const double Range=Door.Distance(P);
        if(Range<1660.||Here||Hall->Lift.Occupied||(Hall->TrackDoor.Actor.IsValid()&&FVector::Dist2D(P,Hall->TrackDoor.Start)<2500.)||Hall->Entrance.Windows.ContainsByPredicate([&](const auto& W){
            const auto* Wall=W.Owner.Get();
            return Wall&&(W.Busy||FVector::DistSquared(P,Wall->GetActorLocation())<FMath::Square(1100.));
        }))Hall->LastSeen=T;
        const bool Occupied=Here||Hall->Lift.Occupied;
        bool Retire=!Hall->Entrance.Actor.IsValid()||(!Occupied&&(!Visible||T>Hall->LastSeen+2.));
        if(!Retire&&!Occupied&&V.Next<=T){
            auto* Block=CityStudio->Blocks.Find(FCityStudio::At(Door.Center));
            auto* Row=Block?Block->Rows.FindByPredicate([&](const auto& H){return Door.Same(H);}):nullptr;
            // A newly placed shop or a home takes priority over a speculative lobby.
            if(!Row||(!Here&&Row->ShopSpaces.FilterByPredicate([](const auto& Slot){
                return Slot.Actor.IsValid()&&!Slot.Actor->ActorHasTag(TEXT("NRThrough"));
            }).Num()!=Hall->Plan.Storefronts.Num()))Retire=true;
        }
        if(Retire){Hall->Drop();V.Near.RemoveAtSwap(I,1,EAllowShrinking::No);continue;}
        if(T>=Hall->WindowAfter&&!IsMapBusy()){
            auto* Site=CityStudio->Blocks.Find(FCityStudio::At(Door.Center));
            if(Site)if(auto* Plot=Site->Rows.FindByPredicate([&](const auto& H){return Door.Same(H);}))
                Hall->WindowsNear(C,*Plot,CityStudio->Openings,Site->Detail.Get(),T);
        }
        Hall->Update(C,T,Dt);
        Hall->StepExit(C,T,Dt,!InShop()&&!AtHome()&&!IsMapBusy());
        if(Hall->Inside||Hall->Lift.Occupied)V.Current=Hall;
        else if(Range<Limit&&FMath::Abs(P.Z-Door.Front.Z)<218.){V.Prompt=Hall;Limit=Range;}
    }
    if(T<V.Next||IsMapBusy()||!GroundGameplayReady())return;
    V.Next=T+.095;
    if(V.Current.IsValid()||InShop()||AtHome())return;
    using FHouse=NRVisit::FHouse;
    const FHouse* Selected=nullptr;double Best=DBL_MAX;
    TArray<const FHouse*,TInlineAllocator<32>> Neighbors;
    CityStudio->Around(XY,[&](const FHouse& H){
        if(!H.Composite&&SuppressedRegionalWalls.Contains(H.Source))return;
        if(H.Base.Num()<3||H.Base.Num()!=H.Cornice.Num())return;
        Neighbors.Add(&H);
        if(T<V.Delay.FindRef(H.Center))return;
        if(V.Near.ContainsByPredicate([&](const auto& Existing){return Existing->Plan.D.Same(H);}))return;
        double Dist=DBL_MAX;
        for(int32 I=0;I<H.Base.Num();++I){
            const auto& A=H.Base[I];const auto& B=H.Base[(I+1)%H.Base.Num()];
            const auto Q=FMath::ClosestPointOnSegment(FVector(P.X,P.Y,0.),FVector(A.X,A.Y,0.),FVector(B.X,B.Y,0.));
            Dist=FMath::Min(Dist,FVector::DistSquared2D(P,Q));
        }
        if(NRVisit::Covers(H,XY))Dist=0.;
        if(H.ContactShell.IsValid()&&!SuppressedRegionalWalls.Contains(H.ContactShell))return;
        if(Dist<FMath::Square(745.)&&Dist<Best){Selected=&H;Best=Dist;}
    });
    if(!Selected)return;
    int32 Evict=INDEX_NONE;
    if(V.Near.Num()>=8){
        double Farthest=FMath::Sqrt(Best)+186.;
        for(int32 K=0;K<V.Near.Num();++K){
            const auto& Existing=*V.Near[K];
            if(Existing.Inside||Existing.Lift.Occupied||Existing.Plan.D.AtDoor(P))continue;
            const double Distance=Existing.Plan.D.Distance(P);
            if(Distance>Farthest){Farthest=Distance;Evict=K;}
        }
        if(Evict==INDEX_NONE)return;
    }
    auto* Block=CityStudio->Blocks.Find(FCityStudio::At(Selected->Center));if(!Block)return;
    auto* HallBuilding=Block->Rows.FindByPredicate([&](const auto& H){return &H==Selected;});if(!HallBuilding)return;
    auto Hall=MakeShared<NRVisit::FHall>();
    auto& Plan=Hall->Plan;
    if(V.Delay.Num()>=96)V.Delay.Reset();
    V.Delay.Add(Selected->Center,T+3.);
    if(Retail)for(const auto& Pair:Retail->Shops)if(Pair.Value.Actor.IsValid()&&
        HallBuilding->ShopSpaces.ContainsByPredicate([&](const auto& Bay){return Bay.Actor==Pair.Value.Actor;}))Plan.Storefronts.Add(Pair.Value);
    if(Life&&Life->Room.Actor.IsValid()&&HallBuilding->ShopSpaces.ContainsByPredicate([&](const auto& Bay){return Bay.Actor==Life->Room.Actor;}))
        Plan.Storefronts.Add(Life->Room);
    if(Plan.Storefronts.Num()&&HallBuilding->Plan.Levels==1)return;
    Plan.Station=HallBuilding->Station;Plan.StationName=HallBuilding->StationName;
    if(!Plan.Station&&HallBuilding->Radius>540.)for(const auto& Stop:RoadFixtureRows)if(Stop.bStationGeometry){
        FVector Site;
        if(LocalPosition(Stop.StationGeo,Site)&&NRVisit::Covers(*HallBuilding,FVector2D(Site),76.)){
            Plan.Station=true;Plan.StationName=Stop.Label;break;
        }
    }
    if(!Plan.Make(*HallBuilding,[this](FVector At){return GroundHeight(At.X,At.Y);},[&](FVector Pt){
        for(const FHouse* Next:Neighbors)if(Next!=HallBuilding&&NRVisit::Covers(*Next,FVector2D(Pt),27.))return false;
        return true;
    },Plan.Storefronts))return;
    if(Plan.Station)Plan.Connect(*HallBuilding,CorridorGraph.Railway,Neighbors,[&](const FVector& Probe){
        return CorridorGraph.Driving.Occupied(FVector2D(Probe),Probe.Z,108.,177.);
    },[&](FVector& Probe){
        FHitResult H;FCollisionQueryParams Q(SCENE_QUERY_STAT(NRStationApproach),false,Pawn);
        if(!GetWorld()->LineTraceSingleByChannel(H,Probe+FVector(0,0,72.),Probe-FVector(0,0,128.),ECC_Pawn,Q)||
           H.ImpactNormal.Z<.92||!H.GetComponent()||H.GetComponent()->GetCollisionObjectType()==ECC_Vehicle||Cast<APawn>(H.GetActor()))return false;
        Probe=H.ImpactPoint;return true;
    });
    if(Hall->Begin(GetWorld(),*HallBuilding,CityStudio->Openings,Block->Detail.Get())){
        if(Evict!=INDEX_NONE){
            V.Delay.Add(V.Near[Evict]->Plan.D.Center,T+1.5);
            V.Near[Evict]->Drop();V.Near.RemoveAtSwap(Evict,1,EAllowShrinking::No);
        }
        V.Delay.Remove(Selected->Center);Hall->LastSeen=T;V.Near.Add(Hall);Hall->Update(C,T,Dt);
    }
}
