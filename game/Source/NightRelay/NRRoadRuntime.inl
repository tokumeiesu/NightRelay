// Centre lines and structure flags come from the regional vector layer.
// Elevations are offsets above the corrected DEM. Art detail is an estimate.
#include "NRSurfaceOwnership.inl"
#include "NRRoadClearSpace.inl"
namespace NRRoadRuntime {
struct FSpan {
    FVector2D A{},B{},LeftJoint{},RightJoint{};
    double Width=0.,Length=0.,Rise0=0.,Rise1=0.,U0=0.,U1=0.,Pier=-1.,ApronA=0.,ApronB=0.;
    int32 Grade=0,DeckLanes=0,GoreSide=0;
    double GoreStart=0.,GoreEnd=0.,GoreLength=0.;
    bool Steps=false,Deck=false,Foot=false,Tube=false,Covered=false,MouthA=false,MouthB=false;
    bool Branch0=false,Branch1=false,Urban=false,Fast=false,Motorway=false,Trunk=false,InferredDeckHeight=false,GroundPortal=false,HasChain=false;
    FString Category;
    double Slope0=0.,Slope1=0.;
    FVector2D Margins=FVector2D::ZeroVector;bool ObservedEdge=false;
    bool Smooth0=false,Smooth1=false;
    bool Avenue=false,Sidewalk=false,NonMotor=false,PortalA=false,PortalB=false,BlendA=false,BlendB=false,MappedCorridor=false,OneWay=false;
    const FJsonValue* SourceKey=nullptr;
    // In source order. 0 unknown, -1 excluded, -2 explicitly present, >0 cm.
    double WalkHint[2]={0.,0.};
    uint16 TrafficFlags()const{
        return (Deck?NRDriveSpace::Bridge:0)|(OneWay?NRDriveSpace::OneWay:0)|
          (Motorway?NRDriveSpace::Motorway:0)|(Trunk||Avenue?NRDriveSpace::Arterial:0)|
          (Urban?NRDriveSpace::BuiltUp:0)|(Fast?NRDriveSpace::Express:0)|
          (Category.EndsWith(TEXT("_link"))?NRDriveSpace::Link:0)|
          (Category==TEXT("service")||Category==TEXT("living_street")?NRDriveSpace::Minor:0);
    }
    template<class TSupports>void BindLandings(const TSupports& Supports){
        if(!Deck||Foot||!InferredDeckHeight||(!PortalA&&!PortalB))return;
        const FVector2D Axis=(B-A).GetSafeNormal();
        for(const auto& Support:Supports){
            const FVector2D Arm=(Support.End-Support.Joint).GetSafeNormal();
            if(PortalA&&Rise0<=35.&&FVector2D::DistSquared(A,Support.Joint)<9.&&FVector2D::DotProduct(Axis,Arm)<-.50)BlendA=true;
            if(PortalB&&Rise1<=35.&&FVector2D::DistSquared(B,Support.Joint)<9.&&FVector2D::DotProduct(Axis,Arm)>.50)BlendB=true;
        }
    }
    void BindProfile(const NRViaduct::FTable& Table){
        if(Deck&&(PortalA||PortalB))if(const auto* Curve=Table.Find(SourceKey)){
            BlendA=Curve->GroundA;BlendB=Curve->GroundB;
        }
    }
    double OffsetAt(double T)const{
        double RiseT=T;
        const double Run=FMath::Min(820.,Length*.47);
        auto GradeEase=[](double U){const double U2=U*U;return U2*U2*(4.-3.*U);};
        if(Run>10.&&BlendA&&T*Length<Run)
            RiseT=GradeEase(T*Length/Run)*Run/Length;
        else if(Run>10.&&BlendB&&(1.-T)*Length<Run)
            RiseT=1.-GradeEase((1.-T)*Length/Run)*Run/Length;
        double Rise=FMath::Lerp(Rise0,Rise1,RiseT);
        // Replace only the tangent at the shared end. This Hermite correction
        // has zero value and derivative at the far end of the transition.
        if(Smooth0||Smooth1){
            const double Secant=(Rise1-Rise0)/Length;
            auto Bias=[&](double D,double Slope){
                if(D>=Run||Run<1.)return 0.;
                return D*(Slope-Secant)*FMath::Square(1.-D/Run);
            };
            if(Smooth0&&!BlendA)Rise+=Bias(T*Length,Slope0);
            if(Smooth1&&!BlendB)Rise-=Bias((1.-T)*Length,Slope1);
            Rise=FMath::Clamp(Rise,FMath::Min(Rise0,Rise1),FMath::Max(Rise0,Rise1));
        }
        return Rise;
    }
    bool Read(const TSharedPtr<FJsonValue>& Value){
        SourceKey=Value.Get();
        const TSharedPtr<FJsonObject>* Row=nullptr;
        if(!Value.IsValid()||!Value->TryGetObject(Row)||!Row||!Row->IsValid())return false;
        auto& O=**Row;
        auto XY=[&](const TCHAR* Name,FVector2D& P){const auto* V=O.Values.Find(Name);return V&&Point(*V,P);};
        if(!XY(TEXT("a"),A)||!XY(TEXT("b"),B)||!O.TryGetNumberField(TEXT("width"),Width)||
           !FMath::IsFinite(Width)||Width<1.||Width>30.)return false;
        Length=(B-A).Size();if(Length<5.||Length>500000.)return false;
        bool Bridge=false,Tunnel=false;double Level=0.;FString Type;
        O.TryGetBoolField(TEXT("bridge"),Bridge);O.TryGetBoolField(TEXT("tunnel"),Tunnel);
        O.TryGetNumberField(TEXT("level"),Level);O.TryGetStringField(TEXT("structure"),Type);
        if(FMath::IsFinite(Level)&&Level>=-5.&&Level<=5.&&Level==FMath::FloorToDouble(Level))Grade=int32(Level);
        O.TryGetStringField(TEXT("class"),Category);
        Sidewalk=Category==TEXT("footway")||Category==TEXT("pedestrian");
        NonMotor=Sidewalk||Category==TEXT("path")||Category==TEXT("cycleway")||Category==TEXT("steps")||Category==TEXT("bridleway");
        if(O.HasField(TEXT("gore"))){
            const TArray<TSharedPtr<FJsonValue>>* G=nullptr;double V[4]={};
            if(O.TryGetArrayField(TEXT("gore"),G)&&G&&G->Num()==4){
                bool Valid=true;
                for(int I=0;I<4;++I)Valid&=(*G)[I].IsValid()&&(*G)[I]->TryGetNumber(V[I])&&FMath::IsFinite(V[I]);
                if(Valid&&FMath::Abs(V[0])==1.&&FMath::Min(V[1],V[2])>=0.&&V[3]>=1.&&V[3]<=55.&&
                   FMath::Abs(FMath::Abs(V[2]-V[1])-Length*.01)<.08){
                    GoreSide=int32(V[0]);GoreStart=V[1];GoreEnd=V[2];GoreLength=V[3];
                }
            }
        }
        double Lanes=0.;
        if((O.TryGetNumberField(TEXT("deckLanes"),Lanes)||O.TryGetNumberField(TEXT("mappedLanes"),Lanes)||O.TryGetNumberField(TEXT("lanes"),Lanes))&&Lanes>=1.&&Lanes<=9.&&Lanes==FMath::FloorToDouble(Lanes))
            DeckLanes=int32(Lanes);
        Steps=Category==TEXT("steps");Foot=Type==TEXT("footbridge")||(Type==TEXT("bridge")&&NonMotor);Tube=Type==TEXT("tunnel");Deck=Type==TEXT("bridge")||Foot;
        if(Deck||Tube){
            if(!O.TryGetNumberField(TEXT("riseA"),Rise0)||!O.TryGetNumberField(TEXT("riseB"),Rise1)||
               !FMath::IsFinite(Rise0)||!FMath::IsFinite(Rise1)||FMath::Abs(Rise0-Rise1)*100.>Length*.60+1.)return false;
            if(Tube){
                if(!Tunnel||Bridge||FMath::Max(Rise0,Rise1)>0||FMath::Min(Rise0,Rise1)<-20.)return false;
                O.TryGetBoolField(TEXT("covered"),Covered);O.TryGetBoolField(TEXT("mouthA"),MouthA);O.TryGetBoolField(TEXT("mouthB"),MouthB);
            }else{
                if(!Bridge||Tunnel||FMath::Min(Rise0,Rise1)<0||FMath::Max(Rise0,Rise1)>80.)return false;
                FString Evidence;bool AtA=false,AtB=false;
                O.TryGetStringField(TEXT("riseEvidence"),Evidence);InferredDeckHeight=Evidence==TEXT("inferred-layer-clearance");
                O.TryGetBoolField(TEXT("portalA"),AtA);O.TryGetBoolField(TEXT("portalB"),AtB);PortalA=AtA;PortalB=AtB;GroundPortal=AtA||AtB;
                O.TryGetNumberField(TEXT("pier"),Pier);
                if(InferredDeckHeight&&!Foot&&Length>70.){
                    const double GradeAlong=(Rise1-Rise0)*100./Length;
                    auto TangentAt=[&](const TCHAR* Field,double& Out){
                        return O.TryGetNumberField(Field,Out)&&FMath::IsFinite(Out)&&FMath::Abs(Out)<=.20&&
                            Out*GradeAlong>=0.&&FMath::Abs(Out)<=2.*FMath::Abs(GradeAlong)+1.e-5;
                    };
                    Smooth0=TangentAt(TEXT("gradeA"),Slope0);
                    Smooth1=TangentAt(TEXT("gradeB"),Slope1);
                }
            }
            FString DeckWay; O.TryGetStringField(TEXT("deckWay"),DeckWay); MappedCorridor=Deck&&!Foot&&(!DeckWay.IsEmpty()||GoreSide!=0); if(MappedCorridor&&Grade==0)Grade=1;
            Rise0*=100.;Rise1*=100.;
        }else if(Bridge||Tunnel||Level!=0.||!Type.IsEmpty()||Category==TEXT("track"))return false;
        O.TryGetBoolField(TEXT("junctionA"),Branch0);O.TryGetBoolField(TEXT("junctionB"),Branch1);
        if(Branch0)O.TryGetNumberField(TEXT("apronA"),ApronA);
        if(Branch1)O.TryGetNumberField(TEXT("apronB"),ApronB);
        bool Ramp=false;O.TryGetBoolField(TEXT("ramp"),Ramp);
        O.TryGetBoolField(TEXT("oneway"),OneWay);
        Motorway=Category==TEXT("motorway")||(Ramp&&MappedCorridor);
        Trunk=Category==TEXT("trunk");
        Fast=Motorway||Trunk;
        Avenue=Category==TEXT("primary")||Category==TEXT("secondary")||Category==TEXT("tertiary");
        Urban=Category==TEXT("residential")||Category==TEXT("living_street")||Avenue;
        // Margins are left/right relative to the geometry's A->B direction.
        // The shader's longitudinal UV may run the opposite way on a chain.
        const TArray<TSharedPtr<FJsonValue>>* Profile=nullptr;
        if(O.TryGetArrayField(TEXT("walks"),Profile)&&Profile&&Profile->Num()==2){
            for(int32 I=0;I<2;++I){
                double HintVal=0.;
                if((*Profile)[I].IsValid()&&(*Profile)[I]->TryGetNumber(HintVal)&&FMath::IsFinite(HintVal))
                    WalkHint[I]=HintVal==-1.||HintVal==-2.?HintVal:HintVal>=.8&&HintVal<=8.?HintVal*100.:0.;
            }
        }
        double Edge[2]={};
        if(O.TryGetArrayField(TEXT("shoulders"),Profile)&&Profile&&Profile->Num()==2){
            for(int32 I=0;I<2;++I){
                double V=0.;
                if((*Profile)[I].IsValid()&&(*Profile)[I]->TryGetNumber(V)&&FMath::IsFinite(V)&&
                   (V==-1.||V==-2.||(V>=.1&&V<=5.))){Edge[I]=V;ObservedEdge=true;}
            }
        }
        const double Typical=FMath::Clamp(.49+(Width-4.6)*.083,Urban?.31:.39,Fast?1.45:1.16);
        const auto Margin=[&](double V){
            if(V==-1.)return 0.;
            if(V==-2.)return Fast?FMath::Max(Typical,1.25):FMath::Max(Typical,.66);
            return V>0.?V:Typical;
        };
        Margins={Margin(Edge[0]),Margin(Edge[1])};
        const double Reserve=FMath::Min(Width,FMath::Max(2.56,(Fast?2.76:2.44)*DeckLanes));
        const double Sum=Margins.X+Margins.Y;
        if(Sum>Width-Reserve&&Sum>.001){
            const double Fixed=(Edge[0]>0.?Margins.X:0.)+(Edge[1]>0.?Margins.Y:0.);
            if(Fixed>0.&&Fixed<Width-Reserve&&Fixed<Sum){
                const double Share=(Width-Reserve-Fixed)/(Sum-Fixed);
                if(Edge[0]<=0.)Margins.X*=Share;
                if(Edge[1]<=0.)Margins.Y*=Share;
            }else Margins*=(Width-Reserve)/Sum;
        }
        const FVector2D T=(B-A)/Length,S(-T.Y,T.X);
        auto Miter=[&](const TCHAR* Key){
            FVector2D V;
            if(XY(Key,V)&&FVector2D::DotProduct(V,S)>Width*18.&&V.Size()<Width*115.){
                if(!NonMotor&&!Foot&&!Steps)V+=S*FMath::Max(0.,Width*43.-FVector2D::DotProduct(V,S));
                // Clamp sharp zig-zag stair/footbridge miters so landings never twist or invert.
                if((Foot||Steps)&&V.Size()>Width*65.)V=V.GetSafeNormal()*(Width*65.);
                return V;
            }
            return S*(Width*50.);
        };
        LeftJoint=Miter(TEXT("joinA"));RightJoint=Miter(TEXT("joinB"));
        U1=Length*.01;
        double UA=0,UB=0;
        if(O.TryGetNumberField(TEXT("chainA"),UA)&&O.TryGetNumberField(TEXT("chainB"),UB)&&
           FMath::Abs(UA)<1.e6&&FMath::Abs(UB)<1.e6&&FMath::Abs(FMath::Abs(UB-UA)-U1)<.2){U0=UA;U1=UB;HasChain=true;}
        return true;
    }
};
struct FBatch {
    FNRMeshData Asphalt,Concrete,Trim,Barrier,Paint;
    // No hidden collision skin. Each visible running face owns its contact.
    NRSheet::FIndex* WalkOwners=nullptr;
    TArray<FNRLaneSupport::FStrip> DriveStrips;
    TArray<FNRLaneSupport::FParapet> Parapets;
    void RememberParapet(FVector A,FVector B,FVector Out){
        if(Parapets.Num()<20000&&FVector::DistSquared2D(A,B)>=37.*37.)
            Parapets.Add({A+FVector(0.,0.,65.),B+FVector(0.,0.,65.),FVector2D(Out).GetSafeNormal()});
    }
#if !UE_BUILD_SHIPPING
    struct FContactRun{FString Role;int32 Begin=0,End=0;};
    TArray<FContactRun> ContactRuns;
    bool bContactAudit=false;
    void NoteContact(const FSpan& Road,const TCHAR* Kind,int32 From,int32 To,TArray<FContactRun>& Runs){
        if(!bContactAudit||From>=To)return;
        Runs.Add({FString::Printf(TEXT("%s grade=%d chain=%.3f..%.3f road-a=(%.2f,%.2f) road-b=(%.2f,%.2f)"),Kind,Road.Grade,Road.U0,Road.U1,Road.A.X,Road.A.Y,Road.B.X,Road.B.Y),From/3,To/3});
    }
    TArray<FContactRun> AsphaltRuns,ConcreteRuns;
#endif
    // Initial page and re-grading replay use one publication path.
    void ConformGround(NRCorridorGraph::FState& Network){
        if(Network.bBuilt&&!Asphalt.I.IsEmpty())NRSheet::Resolve(Asphalt,Network.Paved,3.,false);
        NRPassage::Trim(Barrier,Network.Driving);
        NRPassage::Trim(Trim,Network.Driving);
    }
    bool HasFaces()const{return !Asphalt.I.IsEmpty()||!Concrete.I.IsEmpty()||!Barrier.I.IsEmpty()||!Trim.I.IsEmpty()||!Paint.I.IsEmpty();}
    int32 Count()const{return Asphalt.V.Num()+Concrete.V.Num()+Trim.V.Num()+Barrier.V.Num()+Paint.V.Num();}
    UProceduralMeshComponent* Publish(UWorld* World,UMaterialInterface* SurfaceMat,bool Physics,UMaterialInterface* AsphaltMaterial=nullptr){
        if(!Count())return nullptr;
        if(!Concrete.I.IsEmpty()){
            if(WalkOwners)NRSheet::Resolve(Concrete,*WalkOwners,1.9);
            else NRSheet::Resolve(Concrete,1.9);
        }
        if(!Asphalt.I.IsEmpty())NRSheet::Resolve(Asphalt,1.3);
        if(!Paint.I.IsEmpty())NRSheet::Resolve(Paint,.14);
        if(Asphalt.I.IsEmpty()&&Concrete.I.IsEmpty()&&Barrier.I.IsEmpty()&&Trim.I.IsEmpty()&&Paint.I.IsEmpty())return nullptr;
        auto* Mesh=MakeMesh(World);if(!Mesh)return nullptr;
        Mesh->SetCanEverAffectNavigation(false);Mesh->SetCastShadow(Physics);
        if(!Physics)Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        else Mesh->bUseComplexAsSimpleCollision=true;
        int32 Index=0;
        auto Install=[&](FNRMeshData& Data,UMaterialInterface* Mat,bool Blocks){
            if(Data.I.IsEmpty())return;
            Data.Section(Mesh,Index,Physics&&Blocks);Mesh->SetMaterial(Index++,Mat?Mat:SurfaceMat);
        };
        if(!Asphalt.I.IsEmpty()){
            auto* Mat=AsphaltMaterial?AsphaltMaterial:NamedMaterial(TEXT("M_NRAsphalt"));
            Install(Asphalt,Mat?Mat:NamedMaterial(TEXT("M_Road")),true);
        }
#if !UE_BUILD_SHIPPING
        auto Tag=[&](int32 Sec,const TArray<FContactRun>& Runs){
            if(!bContactAudit)return;
            for(const auto& Run:Runs)Mesh->ComponentTags.Add(FName(*FString::Printf(TEXT("NRContact|%d|%d|%d|%s"),Sec,Run.Begin,Run.End,*Run.Role)));
        };
        if(!Asphalt.I.IsEmpty())Tag(Index-1,AsphaltRuns);
        if(!Concrete.I.IsEmpty())Tag(Index,ConcreteRuns);
#endif
        auto* Kit=NamedMaterial(TEXT("M_NRStreetKit"));
        if(!Kit)Kit=SurfaceMat;
        Install(Concrete,Kit,true);
#if !UE_BUILD_SHIPPING
        if(!Barrier.I.IsEmpty())Tag(Index,ContactRuns);
#endif
        Install(Barrier,Kit,true);Install(Trim,Kit,false);
        if(!Paint.I.IsEmpty()){
            auto* PaintMat=NamedMaterial(TEXT("M_NRPortrait"));
            Install(Paint,PaintMat?PaintMat:SurfaceMat,false);
        }
        return Mesh;
    }
};
const FVector Up(0.,0.,1.);
const FLinearColor Stone(.285f,.278f,.261f),Steel(.34f,.38f,.40f,.8f),Dark(.055f,.066f,.078f),Pale(.51f,.52f,.50f),Amber(.93f,.32f,.024f,.8f);
// A-B is the longitudinal tangent. Counterclockwise in the surface frame.
void Panel(FNRMeshData& D,const FVector& A,const FVector& B,const FVector& C,const FVector& E,FLinearColor Color,bool Flip=false){
    FVector N=FVector::CrossProduct(B-A,E-A).GetSafeNormal();
    if(N.IsNearlyZero())return;
    if(Flip)N=-N;
    const FVector T=(B-A).GetSafeNormal();
    const int32 K=D.V.Num();
    const double U=(B-A).Size()*.01,V=(E-A).Size()*.01;
    D.Vertex(A,N,{0,0},Color,T);D.Vertex(B,N,{U,0},Color,T);
    D.Vertex(C,N,{U,V},Color,T);D.Vertex(E,N,{0,V},Color,T);
    if(Flip)D.I.Append({K,K+1,K+2,K,K+2,K+3});else D.I.Append({K,K+2,K+1,K,K+3,K+2});
}
void Beam(FNRMeshData& D,FVector A,FVector B,FVector W,double H,FLinearColor C,bool Caps=false){
    const FVector Z=Up*H;
    Panel(D,A-W+Z,B-W+Z,B+W+Z,A+W+Z,C);
    Panel(D,A-W,B-W,B-W+Z,A-W+Z,C);
    Panel(D,A+W,B+W,B+W+Z,A+W+Z,C,true);
    Panel(D,A-W,B-W,B+W,A+W,C,true);
    if(Caps){Panel(D,A-W,A+W,A+W+Z,A-W+Z,C,true);Panel(D,B-W,B+W,B+W+Z,B-W+Z,C);}
}
struct FSlice {
    FVector L,R;
    FVector At(double T) const{return FMath::Lerp(L,R,T);}
};
#include "NRWalkFinish.inl"
#include "NRRoadHardware.inl"
#include "NRInterchange.inl"
struct FDeck {
    const FSpan& Road;
    FBatch& M;
    TFunctionRef<double(FVector2D)> Ground;
    const NRViaduct::FTable* Levels=nullptr;
    TFunction<bool(const FVector&,const FVector&)> CoveredEdge;
    TFunction<bool(const FVector2D&,const FVector2D&,double,double&)> ConnectedApronFloor;
    bool bLocalGroundDetail=false;
    const NRCorridorGraph::FState* Corridors=nullptr;
    int8 MedianSide=0; // -1: central reservation on left of A->B, +1: right, 0: undivided
    bool bNoMedianOrange=false; // True on non-canonical side of narrow seam (<320cm) so only ONE orange line renders
    int8 PairedBridgeSide=0; // -1/+1 when paired twin bridge shares a unified foundation slab
    double SidewalkW[2]={0.,0.}; // Integrated colliding outer bridge sidewalk width (cm) for left(0)/right(1)
    const TArray<double>* UnifiedZ=nullptr; // Optional unified road-over-water / bridge-pin surface profile (cm)
    const TArray<bool>* WetSpan=nullptr; // Optional per-sample over-water flag for soffit/guardrail generation
    double EvalUnifiedZ(double T)const{
        if(!UnifiedZ||UnifiedZ->IsEmpty())return 0.;
        if(UnifiedZ->Num()==1)return (*UnifiedZ)[0];
        const double Pos=FMath::Clamp(T,0.,1.)*double(UnifiedZ->Num()-1);
        const int32 I0=FMath::Min(int32(Pos),UnifiedZ->Num()-2);
        return FMath::Lerp((*UnifiedZ)[I0],(*UnifiedZ)[I0+1],Pos-I0);
    }
    bool IsWetAt(double T0,double T1)const{
        if(!WetSpan||WetSpan->IsEmpty())return false;
        const int32 N=WetSpan->Num()-1;
        const int32 I0=FMath::Clamp(FMath::FloorToInt(T0*N),0,N);
        const int32 I1=FMath::Clamp(FMath::CeilToInt(T1*N),0,N);
        for(int32 I=I0;I<=I1;++I)if((*WetSpan)[I])return true;
        return false;
    }
    FSlice Slice(double T)const{
        const FVector2D P=FMath::Lerp(Road.A,Road.B,T),J=FMath::Lerp(Road.LeftJoint,Road.RightJoint,T);
        if(UnifiedZ&&!UnifiedZ->IsEmpty()){
            const double ZSurf=EvalUnifiedZ(T);
            return {FVector(P-J,ZSurf),FVector(P+J,ZSurf)};
        }
        const double Rise=Road.OffsetAt(T);
        const bool bLowDeck=Road.Deck&&!Road.Foot&&!Road.Steps&&Road.Grade<=1&&FMath::Max(Road.Rise0,Road.Rise1)>20.&&FMath::Max(Road.Rise0,Road.Rise1)<=650.;
        // Keep footbridges, stairs and flat river/road bridges strictly horizontal across their width so hillside DSM never twists them.
        const double Flat=(Road.Foot||Road.Steps||bLowDeck||(Road.Deck&&Levels&&Levels->Find(Road.SourceKey)))?1.:FMath::Clamp(FMath::Abs(Rise)/125.,0.,1.),Z=Ground(P);
        const double FromLanding=FMath::Min(Road.BlendA?T*Road.Length:1.e8,Road.BlendB?(1.-T)*Road.Length:1.e8);
        const double Landing=bLowDeck?1.:FMath::Clamp(FromLanding/400.,0.,1.);
        const double Surf=Road.Deck&&!Road.Foot&&!Road.Sidewalk&&!Road.Steps?
            5.+Road.Width*.16:(5.+Road.Width*.16)*Landing*Landing*(3.-2.*Landing);
        const double Centre=Levels?Levels->Level(Road.SourceKey,T,Z+Rise):Z+Rise;
        auto Side=[&](FVector2D Q){return FVector(Q,Centre+(1.-Flat)*(Ground(Q)-Z)+Surf);};
        return {Side(P-J),Side(P+J)};
    }
    FVector ContactAt(const FSlice& S,double T,double Y)const{
        FVector P=S.At(Y);
        if(Y>0.&&Y<1.&&Road.Deck&&!Road.Foot&&!Road.Sidewalk&&!Road.Steps&&(Road.BlendA||Road.BlendB)){
            const double Flat=FMath::Clamp(FMath::Abs(Road.OffsetAt(T))/125.,0.,1.);
            if(Flat<1.){
                const double Chord=FMath::Lerp(Ground(FVector2D(S.L)),Ground(FVector2D(S.R)),Y);
                P.Z+=(Ground(FVector2D(P))-Chord)*(1.-Flat);
            }
        }
        return P;
    }
    // Shared pavement only on the selected arm of a same-level branch.
    void Apron(const FSlice& S,double Radius,double Rise,double Chain,bool AtEnd){
        if(!(Radius>.65&&Radius<=Road.Width*.5+.01)||Road.Tube)return;
        const auto Center=S.At(.5);
        const FVector Forward=FVector((Road.B-Road.A)/Road.Length,0.);
        const FVector Right(-Forward.Y,Forward.X,0.);
        auto& Data=Road.Foot?M.Concrete:M.Asphalt;
        const int32 Hub=Data.V.Num();
#if !UE_BUILD_SHIPPING
        const int32 StartFace=Data.I.Num();
#endif
        const bool Taper=Road.Deck&&!Road.Foot&&Road.InferredDeckHeight&&bool(ConnectedApronFloor);
        const double Run=FMath::Min(Road.Length,650.);
        const FSlice Into=Slice(AtEnd?1.-Run/Road.Length:Run/Road.Length);
        const double Grade=FMath::Clamp((Into.At(.5).Z-Center.Z)/(AtEnd?-Run:Run),-.20,.20);
        const FVector Normal=(Up-Forward*Grade).GetSafeNormal();
        auto Emit=[&](double U,double V){
            FVector P=Center+(Forward*U+Right*V)*100.;
            const double K=FMath::Clamp(FMath::Abs(Rise)/125.,0.,1.);
            if(Taper){
                // A horizontal disk placed at a graded node creates an artificial
                // lip as far from the node as the radius. Interpolate instead to
                // the actual paved arms. Bias 1 cm down at shared boundaries so
                // the junction fan never becomes a second proud collision skin.
                double Floor=0.;
                if(ConnectedApronFloor(FVector2D(Center),FVector2D(P),Rise,Floor))P.Z=Floor-1.;
                else P.Z=Center.Z+U*100.*Grade-1.;
            }else if(Levels&&Levels->Find(Road.SourceKey)){
                const double Z=Ground(FVector2D(Center));
                P.Z=Levels->Level(Road.SourceKey,AtEnd?1.:0.,Z+Rise)+(1.-K)*(Ground(FVector2D(P))-Z)+4.;
            }else P.Z=FMath::Lerp(Ground(FVector2D(P)),Ground(FVector2D(Center)),K)+Rise+4.;
            Data.Vertex(P,Taper?Normal:Up,{Chain+U,V},Road.Foot?Stone:FLinearColor(0.f,0.f,float(Road.Width/32.),1.f),Forward);
            if(!Road.Foot)Data.Aux.Add(FVector2D::ZeroVector);
        };
        Emit(0.,0.);
        if(bLocalGroundDetail){
            constexpr int32 Segments=24;
            const int32 Rings=FMath::Clamp(FMath::CeilToInt(Radius/.95),1,10);
            for(int32 R=1;R<=Rings;++R)for(int32 I=0;I<Segments;++I){
                const double Angle=2.*UE_DOUBLE_PI*double(I)/Segments,D=Radius*double(R)/Rings;
                Emit(D*FMath::Cos(Angle),D*FMath::Sin(Angle));
            }
            for(int32 I=0;I<Segments;++I)Data.I.Append({Hub,Hub+1+(I+1)%Segments,Hub+1+I});
            for(int32 R=1;R<Rings;++R)for(int32 I=0;I<Segments;++I){
                const int32 A=Hub+1+(R-1)*Segments+I,B=Hub+1+(R-1)*Segments+(I+1)%Segments;
                Data.I.Append({A,B+Segments,A+Segments,A,B,B+Segments});
            }
        }else{
            for(int32 I=0;I<12;++I){
                const double Angle=UE_DOUBLE_PI*double(I)/6.;
                Emit(Radius*FMath::Cos(Angle),Radius*FMath::Sin(Angle));
                Data.I.Append({Hub,Hub+1+(I+1)%12,Hub+1+I});
            }
        }
#if !UE_BUILD_SHIPPING
        M.NoteContact(Road,TEXT("junction-apron"),StartFace,Data.I.Num(),Road.Foot?M.ConcreteRuns:M.AsphaltRuns);
#endif
        if(Road.Deck&&Rise>0.){
            for(int32 I=0;I<12;++I){
                const FVector P=Data.V[Hub+1+I],Q=Data.V[Hub+1+(I+1)%12],Down=Up*(Road.Foot?27.:72.);
                Panel(M.Trim,P-Down,Q-Down,Q,P,Stone);
            }
        }
    }
    // A sidewalk mapped as a separate footbridge sometimes follows the same
    // deck down its centre. Remove the redundant intervals, including soffit,
    // piers, railings and collision. A real crossing several metres above or
    // below traffic is a distinct surface, as are stairs and their landings.
    bool SharedDeckWalk(const FSlice& Start,const FSlice& End)const{
        if(!Corridors)return false;
        const FVector2D Axis=(Road.B-Road.A)/Road.Length;
        for(double T:{.08,.5,.92}){
            const FVector L=FMath::Lerp(Start.L,End.L,T),R=FMath::Lerp(Start.R,End.R,T);
            for(double F:{.08,.5,.92}){
                const FVector At=FMath::Lerp(L,R,F);
                const FVector2D XY(At);
                double FloorZ=0.;
                if(Corridors->Driving.InMedian(XY,At.Z,3.)||(F==.5&&Corridors->WalkAt(XY,At.Z,FloorZ,2.)))return true;
                bool Overlap=false;
                Corridors->Driving.Visit(XY,[&](const NRDriveSpace::FStrip& D){
                    if(Overlap||!D.Inside(XY,2.)||FMath::Abs(D.Z(D.T(XY))-At.Z)>180.)return;
                    // At a stair mouth sharing just one corner with a street,
                    // preserve the landing. Never erect a rail down a lane.
                    if(FMath::Abs(Axis|D.Dir)>.68||F==.5)Overlap=true;
                });
                if(Overlap)return true;
            }
        }
        return false;
    }
    void Surface(int32 Steps,int32 Columns){
        if(Road.Foot&&Corridors&&!Road.Steps&&
           !NRRoadCorridor::NeedsAutoStairs(Road.Length,Slice(1.).At(.5).Z-Slice(0.).At(.5).Z)){
            const int32 Parts=FMath::Clamp(FMath::Max(Steps,FMath::CeilToInt(Road.Length/182.)),1,1600);
            FSlice Start=Slice(0.);
            for(int32 I=0;I<Parts;++I){
                const double T0=double(I)/Parts,T1=double(I+1)/Parts;
                const FSlice End=Slice(T1);
                if(!SharedDeckWalk(Start,End)){
                    const double U0=FMath::Lerp(Road.U0,Road.U1,T0),U1=FMath::Lerp(Road.U0,Road.U1,T1);
                    WalkFinish(M.Concrete,Start.L,End.L,End.R,Start.R,1,U0,U1,Road.Width*100.,true,false);
                    Section(Start,End,T0,T1);
                    if(I==0&&Road.ApronA>0.)Apron(Start,Road.ApronA,Road.Rise0,Road.U0,false);
                    if(I==Parts-1&&Road.ApronB>0.)Apron(End,Road.ApronB,Road.Rise1,Road.U1,true);
                }
                Start=End;
            }
            return;
        }
        // Independently mapped footways can be in the middle of the final
        // carriageway after a road pair is fused. Clip locally, including the
        // two edges, and keep a genuine bridge/underpass at its own elevation.
        if(Road.Sidewalk&&!Road.Foot&&!Road.Steps&&!Road.Deck&&!Road.Tube){
            const int32 Parts=FMath::Clamp(FMath::Max(Steps,FMath::CeilToInt(Road.Length/152.)),1,1800);
            for(int32 I=0;I<Parts;++I){
                const double T0=double(I)/Parts,T1=double(I+1)/Parts;
                const FSlice Start=Slice(T0),End=Slice(T1);
                if(Corridors&&Corridors->MappedWalkBlocked(Start.L,End.L,End.R,Start.R))continue;
                const double U0=FMath::Lerp(Road.U0,Road.U1,T0),U1=FMath::Lerp(Road.U0,Road.U1,T1);
                WalkFinish(M.Concrete,Start.L,End.L,End.R,Start.R,1,U0,U1,Road.Width*100.,true,false);
                Panel(M.Trim,Start.L-Up*17.,End.L-Up*17.,End.L,Start.L,Stone);
                Panel(M.Trim,Start.R-Up*17.,End.R-Up*17.,End.R,Start.R,Stone,true);
            }
            return;
        }
        auto& D=(Road.Foot||Road.Sidewalk)?M.Concrete:M.Asphalt;
        int32 Base=D.V.Num();
        FSlice A=Slice(0.);
        for(int32 I=0;I<=Steps;++I){
            const double T=double(I)/Steps;
            const FSlice B=Slice(double(FMath::Min(I+1,Steps))/Steps);
            const auto Prev=I==Steps?Slice(double(I-1)/Steps):A;
            FVector Tangent=(B.At(.5)-Prev.At(.5)).GetSafeNormal();
            const auto N=FVector::CrossProduct(Tangent,A.R-A.L).GetSafeNormal();
            const double Sign=Road.U1<Road.U0?-1.:1.;
            const double ToFork=FMath::Min(Road.Branch0?T*Road.Length:1.e6,Road.Branch1?(1.-T)*Road.Length:1.e6);
            const bool PaintEdges=!Road.NonMotor&&!Road.Foot&&!Road.Steps&&
                Road.Width>=(Road.ObservedEdge?3.05:Road.Fast?3.5:Road.Avenue?4.0:Road.Urban?3.85:4.65);
            const FVector2D Margins=Sign<0.?FVector2D(Road.Margins.Y,Road.Margins.X):Road.Margins;
            const double StopDistance=Road.Fast?350.:Road.Avenue?195.:110.;
            float Shoulder=PaintEdges?float(FMath::Clamp((ToFork-StopDistance)/(Road.Fast?290.:92.),0.,1.)):0.f;
            const float Expansion=Road.Deck&&!Road.Foot&&!Road.Steps&&ToFork>420.?1.f:0.f;
            float MarkAlpha=1.f;
            if(!Road.Tube&&!Road.NonMotor&&!Road.Foot&&!Road.Sidewalk&&!Road.Steps&&Road.Width>=5.0){
                int32 LaneMode=0,LaneCount=1;
                if(MedianSide!=0){
                    const int32 EffSide=Sign<0.?-MedianSide:MedianSide;
                    // Mode 4/5 hides the inner white edge line WITHOUT drawing a duplicate orange line.
                    LaneMode=bNoMedianOrange?(EffSide<0?4:5):(EffSide<0?1:2);
                    LaneCount=NRRoadCorridor::EffectiveLaneCount(Road.Width,Road.DeckLanes,true);
                }else if(Road.OneWay){
                    LaneMode=3;
                    LaneCount=NRRoadCorridor::EffectiveLaneCount(Road.Width,Road.DeckLanes,true);
                }else{
                    LaneMode=0;
                    LaneCount=NRRoadCorridor::EffectiveLaneCount(Road.Width,Road.DeckLanes,false);
                }
                MarkAlpha=float(1+LaneMode*8+FMath::Clamp(LaneCount,0,7))/255.f;
            }
            const FVector2D MidPt2D(A.At(.5));
            const FVector2D Dir2D((Road.B-Road.A)/FMath::Max(1.,Road.Length));
            NRCorridorGraph::FJunctionHub Hub{};
            bool bInHub=false;
            bool bMinorArm=false;
            double HubDist=1.e18;
            if(Corridors&&!Road.Tube&&!Road.NonMotor&&!Road.Foot&&!Road.Sidewalk&&!Road.Steps&&
               Corridors->SampleJunctionHub(MidPt2D,Hub,450.)){
                bInHub=true;
                HubDist=FVector2D::Distance(MidPt2D,Hub.Center);
                const int32 MyRank=NRRoadCorridor::PriorityRank(Road.Category);
                bMinorArm=(MyRank<Hub.PrimaryRank)||(FMath::Abs(FVector2D::DotProduct(Dir2D,Hub.PrimaryDir))<0.65);
                if(HubDist<=Hub.Radius+(bMinorArm?180.:0.)){
                    Shoulder=0.f;
                    // Keep the lane code constant. Shoulder=0 masks all stripes.
                }
            }
            const FVector2D HubRight(-Hub.PrimaryDir.Y,Hub.PrimaryDir.X);
            for(int32 J=0;J<Columns;++J){
                const double Y=double(J)/(Columns-1);
                FVector P=ContactAt(A,T,Y);
                if(!Road.Deck&&!Road.Tube&&!UnifiedZ&&J&&J<Columns-1)P.Z=Ground(FVector2D(P))+5.+Road.Width*.16;
                if(bInHub&&!Road.Deck&&!Road.Tube&&!UnifiedZ&&FMath::Abs(Hub.Z-P.Z)<=160.){
                    const double HW=FMath::Clamp((Hub.Radius+450.-HubDist)/450.,0.,1.);
                    const double Smooth=HW*HW*(3.-2.*HW);
                    P.Z=FMath::Lerp(P.Z,Hub.Z,Smooth);
                }
                D.Vertex(P,N,{FMath::Lerp(Road.U0,Road.U1,T),Sign*(Y-.5)*Road.Width},
                    Road.Sidewalk||Road.Foot?FLinearColor(.27f,.273f,.274f,Road.Steps?.612f:.65f):FLinearColor(Shoulder,Expansion,float(Road.Width/32.),MarkAlpha),Tangent*Sign);
                if(!Road.Foot&&!Road.Sidewalk)D.Aux.Add(Margins+FVector2D(8.,8.));
                if(I&&J){const int32 K=Base+I*Columns+J;D.I.Append({K-Columns-1,K-Columns,K-1,K-Columns,K,K-1});}
            }
            if(I<Steps&&Road.Deck&&!Road.Foot&&!Road.NonMotor&&!Road.Sidewalk&&!Road.Steps&&Road.Width>=2.5)
                M.DriveStrips.Add({ContactAt(A,T,.5),ContactAt(B,double(I+1)/Steps,.5),Road.Width*50.,Road.Grade});
            if(I<Steps)Section(A,B,T,double(I+1)/Steps);
            A=B;
        }
        if(Road.ApronA>0.)Apron(Slice(0.),Road.ApronA,Road.Rise0,Road.U0,false);
        if(Road.ApronB>0.)Apron(Slice(1.),Road.ApronB,Road.Rise1,Road.U1,true);
    }
    // Lane marks are material attributes of the running surface.
#include "NRFootbridgeGuard.inl"
    void Section(const FSlice& A,const FSlice& B,double T0,double T1){
        const FVector Along=FVector((Road.B-Road.A)/Road.Length,0.);
        const FVector Right(-Along.Y,Along.X,0.);

        const bool Fork=(Road.Branch0&&T0*Road.Length<400.)||(Road.Branch1&&(1.-T1)*Road.Length<400.);
        const double Depth=Road.Foot?27.:72.;
        if(Road.Deck){
            if(Road.Fast&&Road.MappedCorridor)BoxGirders(M.Trim,A,B,Depth);
            else DeckSoffit(M.Trim,A,B,Depth,Road.Foot,Road.Fast);
            if(!Road.Foot&&(Road.GoreSide||Road.DeckLanes>1))InterchangeFinish(M.Trim,Road,A,B,T0,T1);
            const auto* Walk=Road.Foot&&Levels?Levels->Find(Road.SourceKey):nullptr;
            const double Support=Walk?Walk->Support:Road.Pier;
            if(Walk){
                auto Joined=[&](bool Start){
                    return Walk->WalkJoins.ContainsByPredicate([&](const auto& J){return J.AtStart==Start;});
                };
                if(T0==0.&&(Walk->EndCapA||Joined(true)))GuardWalk(A.L,A.R,-Along,true,true);
                if(T1==1.&&(Walk->EndCapB||Joined(false)))GuardWalk(B.L,B.R,Along,true,false);
            }
            if(Support>=T0&&(Support<T1||(Support==1.&&T1==1.))){
                const auto S=Slice(Support);
                const auto Top=S.At(.5)-Up*Depth;
                const double Base=Ground(FVector2D(Top))-12.,Height=Top.Z-Base;
                const double R=Road.Foot?28.:61.;
                if(Height>100.&&(!Corridors||
                   (!Corridors->Driving.BlocksColumn(FVector2D(Top),Base,Top.Z,R*1.5,Road.SourceKey)&&
                    !Corridors->RailNear(FVector2D(Top),R+165.)))){
                    const FVector C(Top.X,Top.Y,Base);
#if !UE_BUILD_SHIPPING
                    const int32 BeforePier=M.Barrier.I.Num();
#endif
                    Beam(M.Barrier,C-Along*R,C+Along*R,Right*R,Height,Stone,true);
#if !UE_BUILD_SHIPPING
                    M.NoteContact(Road,TEXT("pier"),BeforePier,M.Barrier.I.Num(),M.ContactRuns);
#endif
                    Capital(M.Trim,Top,Along,Right,R,FMath::Min(Height*.55,R*2.15),Road.Width*38.);
                }
            }
        }
        if(Road.Tube&&Road.Covered){
            // 5 m clear vault. Lower haunch at each shoulder, with a lintel at the two actual mouths.
            Panel(M.Barrier,A.L+Up*500.,B.L+Up*500.,B.R+Up*500.,A.R+Up*500.,Dark,true);
            if((T0==0.&&Road.MouthA)||(T1==1.&&Road.MouthB)){
                const auto& Mouth=(T0==0.&&Road.MouthA)?A:B;
                Beam(M.Barrier,Mouth.L+Up*482.,Mouth.R+Up*482.,-Along*23.,163.,Stone,true);
                Beam(M.Trim,Mouth.L+Up*485.,Mouth.R+Up*485.,-Along*25.,11.,Amber,true);
            }
        }
        for(int32 Side:{-1,1}){
            const auto Out=Right*double(Side);
            const FVector P=Side<0?A.L:A.R,Q=Side<0?B.L:B.R;
            if(Road.Tube){
                const double H0=Road.Covered?500.:FMath::Max(36.,Ground(FVector2D(P))-P.Z+37.);
                const double H1=Road.Covered?500.:FMath::Max(36.,Ground(FVector2D(Q))-Q.Z+37.);
                const auto Rim=P+Up*H0,End=Q+Up*H1;
                Panel(M.Barrier,P,Q,End,Rim,Stone,Side<0);
                Panel(M.Trim,Rim,End,End+Out*19.,Rim+Out*19.,Pale,Side<0);
                Panel(M.Trim,Rim+Out*19.,End+Out*19.,End+Out*19.-Up*65.,Rim+Out*19.-Up*65.,Stone,Side<0);
                Beam(M.Trim,P-Out*10.,Q-Out*10.,Right*11.,19.,Dark);
                if(Road.Covered){
                    Panel(M.Trim,Rim-Up*77.,End-Up*77.,End-Out*53.,Rim-Out*53.,Steel,Side<0);
                    Panel(M.Trim,P-Out*1.+Up*79.,Q-Out*1.+Up*79.,Q-Out*1.+Up*96.,P-Out*1.+Up*96.,Amber,Side<0);
                    Beam(M.Trim,Rim-Up*52.-Out*56.,End-Up*52.-Out*56.,Right*7.,5.,Pale);
                }
                continue;
            }
            if(Road.Deck||IsWetAt(T0,T1)){
                if(Road.Foot){
                    GuardWalk(P,Q,Out);
                    continue;
                }
                // Suppress inner parapet/rail where twin parallel bridge decks fuse onto
                // one shared concrete foundation + median/tram slab.
                if(PairedBridgeSide!=0&&Side==PairedBridgeSide)continue;
                if(!Road.Deck&&Side==0)continue;
                const int32 Idx=Side<0?0:1;
                if(MedianSide==Side)continue;
                const double Hint=Road.WalkHint[Idx];
                const double Desired=Road.NonMotor||Road.Steps||Road.Motorway||Hint==-1.?0.:
                    Hint!=0.?NRRoadCorridor::FootwayWidth(Road.Width,false,Road.Trunk,Road.Avenue,Road.Urban,Hint):
                    FMath::Max(SidewalkW[Idx],NRRoadCorridor::FootwayWidth(Road.Width,false,Road.Trunk,Road.Avenue,Road.Urban,0.));
                auto EdgeNormal=[&](double T){
                    const auto Join=FMath::Lerp(Road.LeftJoint,Road.RightJoint,T).GetSafeNormal();
                    const FVector Radial=FVector(Join,0.)*(Side<0?-1.:1.);
                    return (Radial|Out)>.6?Radial:Out;
                };
                const auto OutP=EdgeNormal(T0),OutQ=EdgeNormal(T1);
                const double SW=Corridors?Corridors->Driving.WalkRun(P,Q,OutP,OutQ,Desired,INDEX_NONE,Road.SourceKey,Road.OneWay):Desired;
                if(SW<0.)continue;
                const double CurbH=SW>0.?12.:0.;
                const FVector DeckEdgeP=P+OutP*SW,DeckEdgeQ=Q+OutQ*SW;
                const FVector TopEdgeP=DeckEdgeP+Up*CurbH,TopEdgeQ=DeckEdgeQ+Up*CurbH;
                if(SW>0.){
                    // Solid colliding bridge sidewalk slab + vertical curb riser + extended soffit underside.
                    // The finished pavers are the colliding slab, with no overlay or planting.
                    const FVector PTop=P+Up*CurbH,QTop=Q+Up*CurbH;
                    WalkFinish(M.Concrete,PTop,QTop,TopEdgeQ,TopEdgeP,Side<0?-1:1,
                        FMath::Lerp(Road.U0,Road.U1,T0),FMath::Lerp(Road.U0,Road.U1,T1),SW,true);
                    Panel(M.Concrete,P,Q,QTop,PTop,Stone,Side<0);
                    Panel(M.Trim,P-Up*Depth,Q-Up*Depth,DeckEdgeQ-Up*Depth,DeckEdgeP-Up*Depth,Stone,Side>0);
                }
                if(!Road.Deck){
                    // Auto-promoted river crossing soffit + outer parapet/rail keeps un-tagged roads unbroken over water.
                    if(Side<0)Panel(M.Trim,A.L-Up*Depth,B.L-Up*Depth,B.R-Up*Depth,A.R-Up*Depth,Stone,true);
                    Panel(M.Trim,DeckEdgeP-Up*Depth,DeckEdgeQ-Up*Depth,TopEdgeQ,TopEdgeP,Stone,Side>0);
                    Beam(M.Barrier,TopEdgeP-Out*8.,TopEdgeQ-Out*8.,Right*10.,Road.Foot?15.:65.,Stone);
                    if(!Road.Foot&&SW<=0.)M.RememberParapet(TopEdgeP-Out*8.,TopEdgeQ-Out*8.,Out);
                    Beam(M.Barrier,TopEdgeP-Out*8.+Up*(Road.Foot?112.:94.),TopEdgeQ-Out*8.+Up*(Road.Foot?112.:94.),Right*5.,6.,Steel);
                    continue;
                }
                const double Wall=Road.Foot?15.:65.;
                const double Rail=Road.Foot?112.:94.;
                const FVector Start=TopEdgeP-Out*8.,End=TopEdgeQ-Out*8.;
                const int32 Sub=CoveredEdge?FMath::Clamp(FMath::CeilToInt(FVector::Dist2D(Start,End)/95.),1,8):1;
                uint32 Hidden=0;
                for(int32 I=0;CoveredEdge&&I<Sub;++I){
                    const FVector G0=FMath::Lerp(Start,End,double(I)/Sub),G1=FMath::Lerp(Start,End,double(I+1)/Sub);
                    if(CoveredEdge(G0,G1))Hidden|=uint32(1)<<I;
                }
                // Coalesce consecutive exposed spans into a single draw/collision
                // strip: coverage samples do not expand ordinary external decks.
                for(int32 I=0;I<Sub;){
                    if(Hidden&(uint32(1)<<I)){++I;continue;}
                    const int32 First=I++;
                    while(I<Sub&&!(Hidden&(uint32(1)<<I)))++I;
                    const double F0=double(First)/Sub,F1=double(I)/Sub;
                    const FVector G0=FMath::Lerp(Start,End,F0),G1=FMath::Lerp(Start,End,F1);
                    const FVector E0=FMath::Lerp(DeckEdgeP,DeckEdgeQ,F0),E1=FMath::Lerp(DeckEdgeP,DeckEdgeQ,F1);
                    Panel(M.Trim,E0-Up*Depth,E1-Up*Depth,E1+Up*CurbH,E0+Up*CurbH,Road.Foot?Steel:Stone,Side>0);
                    Panel(M.Trim,E0-Up*Depth+Out,E1-Up*Depth+Out,E1-Up*(Depth-9.)+Out,E0-Up*(Depth-9.)+Out,Steel,Side>0);
                    if(!Road.Foot&&FMath::Min(E0.Z-Ground(FVector2D(E0)),E1.Z-Ground(FVector2D(E1)))>145.){
                        const FVector Lip=Out*3.6,Upper=Up*18.,Lower=Up*29.;
                        Panel(M.Trim,E0-Upper+Lip,E1-Upper+Lip,E1-Up*6.+Lip,E0-Up*6.+Lip,Pale,Side>0);
                        Panel(M.Trim,E0-Lower+Lip,E1-Lower+Lip,E1-Upper+Lip,E0-Upper+Lip,Dark,Side>0);
                    }
                    if(Road.Fast&&Road.MappedCorridor){
                        const FLinearColor Web(.163f,.238f,.201f,.8f),Lip(.29f,.33f,.33f,.8f);
                        const auto L=E0+Out*2.,R=E1+Out*2.;
                        Panel(M.Trim,L-Up*67.,R-Up*67.,R-Up*29.,L-Up*29.,Web,Side>0);
                        Panel(M.Trim,L-Up*70.,R-Up*70.,R-Up*65.,L-Up*65.,Lip,Side>0);
                        if(FVector::Dist2D(E0,E1)>90.){
                            const auto Seat=(L+R)*.5;
                            Beam(M.Trim,Seat-Along*3.,Seat+Along*3.,Right*5.,.8,Lip);
                            Panel(M.Trim,Seat-Along*3.-Up*67.+Out*4.,Seat+Along*3.-Up*67.+Out*4.,
                                Seat+Along*3.-Up*28.+Out*4.,Seat-Along*3.-Up*28.+Out*4.,Lip,Side>0);
                        }
                    }
                    if(!Fork){
#if !UE_BUILD_SHIPPING
                        const int32 BeforeParapet=M.Barrier.I.Num();
#endif
                        Beam(M.Barrier,G0,G1,Right*10.,Wall,Stone);
                        if(!Road.Foot&&SW<=0.)M.RememberParapet(G0,G1,Out);
#if !UE_BUILD_SHIPPING
                        M.NoteContact(Road,TEXT("parapet"),BeforeParapet,M.Barrier.I.Num(),M.ContactRuns);
                        const int32 BeforeRail=M.Barrier.I.Num();
#endif
                        Beam(M.Barrier,G0+Up*Rail,G1+Up*Rail,Right*5.,6.,Steel);
#if !UE_BUILD_SHIPPING
                        M.NoteContact(Road,TEXT("rail"),BeforeRail,M.Barrier.I.Num(),M.ContactRuns);
#endif
                        if(Road.Fast&&!Road.Foot&&FVector::DistSquared2D(G0,G1)>1900.){
                            FlutedRail(M.Trim,G0+Up*(Wall-1.),G1+Up*(Wall-1.),Right,Side,12.);
                        }
                    }
                }
                if(Fork)continue;
                const int32 N=FMath::Max(1,FMath::CeilToInt((T1-T0)*Road.Length/(Road.Foot?190.:350.)));
                for(int32 I=0;I<N;++I){
                    const auto Post=FMath::Lerp(Start,End,(I+.5)/N)+Up*Wall;
                    if(CoveredEdge&&CoveredEdge(Post-Up*Wall-Along*10.,Post-Up*Wall+Along*10.))continue;
                    Beam(M.Trim,Post-Along*4.,Post+Along*4.,Right*4.,Rail-Wall,Steel,true);
                    if(!Road.Foot){
                        if(Road.Fast){
                            Beam(M.Trim,Post-Along*3.+Up*32.,Post+Along*3.+Up*32.,Right*2.1,12.,Steel,true);
                            Stud(M.Trim,Post+Up*43.,Along,Right,6.7);
                        }else Beam(M.Trim,Post-Along*7.-Out*6.,Post+Along*7.-Out*6.,Right*1.6,7.,Amber,true);
                    }
                }
            }else if(!Fork&&!Road.Foot&&!Road.Sidewalk&&!Road.Steps&&!Road.NonMotor&&(Road.Urban||Road.Fast)){
                // Sample both lips of the channel on the same bed as the asphalt.
                // Keep the vertical return welded to its upper lip on a crest.
                const double F=(Road.Fast?27.:19.)/(Road.Width*100.);
                const double Y=Side>0?1.-F:F;
                const double Finish=5.+Road.Width*.16;
                const FLinearColor Tint=Road.Fast?Dark:FLinearColor(.164f,.165f,.159f);
                struct FLip {FVector Inner,Outer;};
                auto OnBed=[&](FVector Inner,FVector Outer){
                    Inner.Z=Ground(FVector2D(Inner))+Finish+1.1;
                    Outer.Z=Ground(FVector2D(Outer))+Finish+1.2;
                    return FLip{Inner,Outer};
                };
                auto Channel=[&](auto&& Recur,const FLip& L,const FLip& R,int32 DepthLeft)->void{
                    if(DepthLeft>0&&FVector::DistSquared2D(L.Outer,R.Outer)>900.){
                        const FVector I=(L.Inner+R.Inner)*.5,O=(L.Outer+R.Outer)*.5;
                        const FLip Mid=OnBed(I,O);
                        if(FMath::Abs(Mid.Inner.Z-I.Z)>.20||FMath::Abs(Mid.Outer.Z-O.Z)>.20){
                            Recur(Recur,L,Mid,DepthLeft-1);
                            Recur(Recur,Mid,R,DepthLeft-1);
                            return;
                        }
                    }
                    Panel(M.Trim,L.Inner,R.Inner,R.Outer,L.Outer,Tint,Side<0);
                    Panel(M.Trim,L.Outer,R.Outer,R.Outer-Up*22.0,L.Outer-Up*22.0,Dark,Side<0);
                };
                Channel(Channel,OnBed(A.At(Y),P),OnBed(B.At(Y),Q),3);
            }
        }
    }
#include "NRFootbridgeAccess.inl"
    void Treads(){
        const bool bAutoStairs=Road.Foot&&NRRoadCorridor::NeedsAutoStairs(Road.Length,Slice(1.).At(.5).Z-Slice(0.).At(.5).Z);
        if(!Road.Steps&&!bAutoStairs)return;
        const FSlice S0=Slice(0.),S1=Slice(1.);
        const double Actual=FMath::Abs(S1.At(.5).Z-S0.At(.5).Z);
        if(Actual<7.)return;
        const int32 Count=FMath::Clamp(FMath::CeilToInt(Actual/16.),1,96);
        const FVector Along=FVector((Road.B-Road.A)/Road.Length,0.);
        const FVector Right(-Along.Y,Along.X,0.);
        for(int32 I=0;I<Count;++I){
            const FSlice A=Slice(double(I)/Count),B=Slice(double(I+1)/Count);
            const double StepZ=FMath::Max(A.At(.5).Z,B.At(.5).Z)+2.0;
            const double BaseZ=FMath::Min(A.At(.5).Z,B.At(.5).Z)+1.5;
            const FVector L(A.L.X,A.L.Y,StepZ),R(A.R.X,A.R.Y,StepZ);
            const FVector E(B.L.X,B.L.Y,StepZ),F(B.R.X,B.R.Y,StepZ);
            Panel(M.Trim,L,E,F,R,Stone);
            if(B.At(.5).Z>A.At(.5).Z){
                Panel(M.Trim,L,R,FVector(R.X,R.Y,BaseZ),FVector(L.X,L.Y,BaseZ),Steel);
                Panel(M.Trim,L,L+Along*3.5,R+Along*3.5,R,Pale);
            }else{
                Panel(M.Trim,E,F,FVector(F.X,F.Y,BaseZ),FVector(E.X,E.Y,BaseZ),Steel,true);
                Panel(M.Trim,E-Along*3.5,E,F,F-Along*3.5,Pale);
            }
        }
        // Solid concrete side stringers weld step edges seamlessly to the footbridge structure.
        if(Road.Deck){
            for(double Side:{-1.,1.}){
                const FVector A0=(Side<0.?S0.L:S0.R)-Right*(Side*6.)-Up*26.;
                const FVector B0=(Side<0.?S1.L:S1.R)-Right*(Side*6.)-Up*26.;
                Beam(M.Trim,A0,B0,Right*7.,30.,Stone,true);
            }
            auto GroundLanding=[&](const FSlice& S,bool AtPortal){
                if(!AtPortal)return;
                const double BaseG=FMath::Min(Ground(FVector2D(S.L)),Ground(FVector2D(S.R)))-45.;
                const double TopZ=S.At(.5).Z;
                if(Corridors&&Corridors->Driving.BlocksColumn(FVector2D(S.At(.5)),BaseG,TopZ,Road.Width*50.+10.,Road.SourceKey))return;
                if(TopZ-BaseG>12.&&TopZ-BaseG<260.){
                    const FVector C((S.L.X+S.R.X)*.5,(S.L.Y+S.R.Y)*.5,BaseG);
                    Beam(M.Trim,C-Along*28.,C+Along*28.,Right*(Road.Width*50.+6.),TopZ-BaseG,Stone,true);
                }
            };
            GroundLanding(S0,Road.PortalA);
            GroundLanding(S1,Road.PortalB);
        }
    }
};
}


namespace NRRoadRuntime {
// Clip the near aerial patch by the same ramp shapes as the colliding DEM.
void CutRamps(FNRMeshData& Data,const TArray<NRRoadTrench::Cut>& Cuts){
    if(Cuts.IsEmpty())return;
    // Index by the low corner of a triangle. One extra cell below each
    // interval covers triangles crossing a cell edge without repeated cuts.
    constexpr double CellSize=3200.;
    auto Cell=[](double X,double Y){return FIntPoint(FMath::FloorToInt(X/CellSize),FMath::FloorToInt(Y/CellSize));};
    TMap<FIntPoint,TArray<int32>> Buckets;
    TArray<int32> All;
    All.Reserve(Cuts.Num());
    const bool Indexed=Cuts.Num()>8;
    for(int32 I=0;I<Cuts.Num();++I){
        All.Add(I);
        if(!Indexed)continue;
        const auto& C=Cuts[I];
        const auto L=Cell(C.left,C.top),H=Cell(C.right,C.bottom);
        for(int32 X=L.X-1;X<=H.X;++X)for(int32 Y=L.Y-1;Y<=H.Y;++Y)
            Buckets.FindOrAdd(FIntPoint(X,Y)).Add(I);
    }
    TArray<int32> Input=MoveTemp(Data.I);Data.I.Reserve(Input.Num());
    for(int32 I=0;I+2<Input.Num();I+=3){
        const int32 A=Input[I],B=Input[I+1],C=Input[I+2];
        const auto Low=Data.V[A].ComponentMin(Data.V[B]).ComponentMin(Data.V[C]);
        const auto High=Data.V[A].ComponentMax(Data.V[B]).ComponentMax(Data.V[C]);
        bool Changed=false;
        std::vector<NRTunnel::Poly> Polys;
        const auto* Candidates=Indexed&&High.X-Low.X<=CellSize&&High.Y-Low.Y<=CellSize?
            Buckets.Find(Cell(Low.X,Low.Y)):&All;
        if(!Candidates){Data.I.Append({A,B,C});continue;}
        for(const int32 Id:*Candidates){
            const auto& Cut=Cuts[Id];
            if(!Cut.overlaps(Low.X,Low.Y,High.X,High.Y))continue;
            if(!Changed){
                NRTunnel::Poly P;
                for(int32 K:{A,B,C})P.push_back({Data.V[K].X,Data.V[K].Y,Data.V[K].Z,Data.UV[K].X,Data.UV[K].Y});
                Polys.push_back(std::move(P));Changed=true;
            }
            std::vector<NRTunnel::Poly> Next;
            for(const auto& P:Polys)Cut.subtract(P,Next);
            Polys=std::move(Next);
            if(Polys.empty())break;
        }
        if(!Changed){Data.I.Append({A,B,C});continue;}
        const auto Normal=(Data.N[A]+Data.N[B]+Data.N[C]).GetSafeNormal();
        const auto Tint=Data.C[A];
        for(const auto& P:Polys){
            const int32 Base=Data.V.Num();
            for(const auto& V:P)Data.Vertex({V.x,V.y,V.z},Normal,{V.u,V.v},Tint,FVector::RightVector);
            for(int32 J=2;J<int32(P.size());++J){
                const FVector U=Data.V[Base+J-1]-Data.V[Base],V=Data.V[Base+J]-Data.V[Base];
                if(FVector::CrossProduct(U,V).SizeSquared()>.0001)Data.I.Append({Base,Base+J-1,Base+J});
            }
        }
    }
}
}

void ANRGameMode::StageRoadNetwork(int32 Section,FObjectTile& Tile,const FVector2D& Focus){
    if(WaitingForFormation(Section))return;
    using namespace NRRoadRuntime;
    const auto Height=[&](FVector2D V){return BaseGroundHeight(V.X,V.Y);};
    // Stable bucket order keeps nearby junctions together without sorting every tick.
    TArray<TSharedPtr<FJsonValue>> Buckets[11],CloseRoad[6];
    TMap<FString,TArray<TSharedPtr<FJsonValue>>> Groups;
    for(const auto& V:Tile.Roads){
        const TSharedPtr<FJsonObject>* Row=nullptr;
        if(!V.IsValid()||!V->TryGetObject(Row)||!Row||!Row->IsValid())continue;
        FString Group;
        if((*Row)->TryGetStringField(TEXT("tunnelGroup"),Group)&&!Group.IsEmpty()&&Group.Len()<=180){
            Groups.FindOrAdd(Group).Add(V);continue;
        }
        const auto* AV=(*Row)->Values.Find(TEXT("a"));const auto* BV=(*Row)->Values.Find(TEXT("b"));FVector2D A,B;
        if(!AV||!BV||!Point(*AV,A)||!Point(*BV,B))continue;
        const FVector2D Way=B-A;
        const double Closest=FMath::Clamp(FVector2D::DotProduct(Focus-A,Way)/FMath::Max(1.,Way.SizeSquared()),0.,1.);
        const double Distance=(A+Way*Closest-Focus).Size();
        const int32 Bucket=FMath::Clamp(int32(Distance/24000.),0,4)*2;
        const bool Structural=(*Row)->HasField(TEXT("structure"));
        if(!Structural&&Distance<9000.)CloseRoad[FMath::Clamp(FMath::FloorToInt(Distance/1500.),0,5)].Add(V);
        else Buckets[Structural&&Distance<1600.?0:Bucket+(Structural?1:2)].Add(V);
    }
    Tile.Roads.Reset();
    Tile.Roads.Append(MoveTemp(Buckets[0]));
    for(auto& Rows:CloseRoad)Tile.Roads.Append(MoveTemp(Rows));
    for(int32 I=1;I<UE_ARRAY_COUNT(Buckets);++I)Tile.Roads.Append(MoveTemp(Buckets[I]));
    Tile.RoadStaged=true;
    const double Half=RegionSize*50./TileWidth;
    const FVector2D Origin=TileCenter(Section);
    bool Added=false;
    for(const auto& Pair:Groups){
        if(Pair.Value.Num()<3||Pair.Value.Num()>192||
            (Tile.Replacement?Tile.Replacement->Cuts.Num():Tile.RampCuts.Num())>=64)continue;
        FBatch Batch;
        TArray<NRRoadTrench::Cut> Cuts;
        TMap<FIntVector,int32> Ends;
        TArray<FVector> Probes;
        int32 Mouths=0;bool Valid=true;
        for(const auto& V:Pair.Value){
            FSpan Road;
            if(!Road.Read(V)||!Road.Tube||Road.Length>100000.||Road.Width<2.5||Batch.Count()>48000){Valid=false;break;}
            auto End=[&](FVector2D P,double Rise){
                return FIntVector(FMath::RoundToInt(P.X*10.),FMath::RoundToInt(P.Y*10.),FMath::RoundToInt(Rise*10.));
            };
            Ends.FindOrAdd(End(Road.A,Road.Rise0))++;Ends.FindOrAdd(End(Road.B,Road.Rise1))++;
            Mouths+=int32(Road.MouthA)+int32(Road.MouthB);
            FDeck Builder{Road,Batch,Height,&Viaducts};
            const auto A=Builder.Slice(0.),B=Builder.Slice(1.);
            if(!Road.Covered){
                NRRoadTrench::Cut Cut;
                int32 K=0;
                for(const auto& Corner:{A.L,B.L,B.R,A.R}){
                    const FVector2D Relative=FVector2D(Corner)-Origin;
                    if(FMath::Abs(Relative.X)>Half||FMath::Abs(Relative.Y)>Half)Valid=false;
                    Cut.p[K++]={Corner.X,Corner.Y};
                }
                if(!Valid||!Cut.prepare()){Valid=false;break;}
                Cuts.Add(Cut);
            }else if(FMath::Max(Road.Rise0,Road.Rise1)>-550.){Valid=false;break;}
            const int32 Steps=FMath::Max(1,FMath::CeilToInt(Road.Length/375.));
            Builder.Surface(Steps,2);
            for(int32 I=0;I<Steps;++I)Probes.Add(Builder.Slice((I+.5)/Steps).At(.5));
        }
        int32 Portals=0;
        for(const auto& E:Ends){
            if(E.Key.Z==0&&E.Value==1)++Portals;
            else if(E.Value!=2)Valid=false;
        }
        if(!Valid||Portals!=2||Mouths!=2||Cuts.Num()<2||Cuts.Num()>48)continue;
        auto* Mesh=Batch.Publish(GetWorld(),SurfaceMaterial,true,CityAsphaltMaterial.Get());
        if(!Mesh)continue;
        FCollisionQueryParams Query(SCENE_QUERY_STAT(NRApproachFloor),true);
        for(const auto& P:Probes){
            FHitResult Hit;
            if(!Mesh->LineTraceComponent(Hit,P+Up*75.,P-Up*75.,Query)||Hit.ImpactNormal.Z<.83||FMath::Abs(Hit.ImpactPoint.Z-P.Z)>30.){
                Valid=false;break;
            }
        }
        if(!Valid){Mesh->GetOwner()->Destroy();continue;}
        // Register the collision floor first. A rejected or partial group never removes terrain.
        if(Tile.Replacement){
            Mesh->SetVisibility(false);Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            auto& Part=Tile.Replacement->Pieces.AddDefaulted_GetRef();
            Part.Mesh=Mesh;Part.Physical=true;
            Tile.Replacement->Cuts.Append(Cuts);
        }else{
            Tile.RoadVisuals.Add(Mesh);Tile.RampCuts.Append(Cuts);Added=true;FixtureDeckChanged=FPlatformTime::Seconds();
        }
        UE_LOG(LogTemp,Display,TEXT("NightRelay mapped tunnel %s | %d ramp cuts / %d floor probes"),*Pair.Key,Cuts.Num(),Probes.Num());
    }
    if(Added&&TerrainTiles.Contains(Section)){
        AddTerrainTile(Section,true,true);
        if(NearPhotoVisibleSection==Section&&NearPhotoMesh.IsValid()){
            NearPhotoMesh->GetOwner()->Destroy();NearPhotoMesh.Reset();NearPhotoId.Reset();NearPhotoVisibleSection=INDEX_NONE;NextNearPhoto=0.;
        }
    }
}

bool ANRGameMode::RoadFloorNear(const FVector& Estimate,double Tolerance,double& FloorZ) const{
    FCollisionQueryParams Query(SCENE_QUERY_STAT(NRRebaseRoad),true);
    const FVector Offset(0.,0.,Tolerance);
    double Nearest=Tolerance;
    bool Found=false;
    auto Probe=[&](const TWeakObjectPtr<UProceduralMeshComponent>& Weak){
        auto* Mesh=Weak.Get();
        if(!Mesh||!Mesh->IsVisible()||!Mesh->IsRegistered()||Mesh->GetCollisionEnabled()==ECollisionEnabled::NoCollision||
           !Mesh->Bounds.GetBox().ExpandBy(Tolerance).IsInsideOrOn(Estimate))return;
        FHitResult Hit;
        if(!Mesh->LineTraceComponent(Hit,Estimate+Offset,Estimate-Offset,Query)||Hit.ImpactNormal.Z<.82)return;
        const double Distance=FMath::Abs(Hit.ImpactPoint.Z-Estimate.Z);
        if(Distance<=Nearest){Nearest=Distance;FloorZ=Hit.ImpactPoint.Z;Found=true;}
    };
    for(const auto& Pair:ObjectTiles)for(const auto& Weak:Pair.Value.RoadVisuals)Probe(Weak);
    for(const auto& Weak:CorridorGraph.Meshes)Probe(Weak);
    return Found;
}

void ANRGameMode::BuildRoadBatch(FObjectTile& Tile,TSharedPtr<FJsonValue> PriorityRoad,bool bSparseBudget){
    if(WaitingForFormation(Tile.DeckOwnerSection))return;
    // Commit the grade and its ownership before indexing any elevated spans.
    if(!bDeckWindowIndexed){
        const double When=FPlatformTime::Seconds();
        if(When<RetryCorridorAfter)return;
        if(!BuildCorridorGraph()){RetryCorridorAfter=When+.025;return;}
        RetryCorridorAfter=0.;
    }
    if(Viaducts.Dirty)PrepareViaducts();
    using namespace NRRoadRuntime;
    FBatch SurfaceBatch,DeckBatch;
    if(!Tile.WalkCoverage)Tile.WalkCoverage=MakeShared<NRStreets::FPavement>();
    SurfaceBatch.WalkOwners=DeckBatch.WalkOwners=Tile.WalkCoverage.Get();
    NRFormation::FPaving Replay;Replay.Owner=Tile.DeckOwnerSection;
#if !UE_BUILD_SHIPPING
    SurfaceBatch.bContactAudit=FApp::IsUnattended()&&FParse::Param(FCommandLine::Get(),TEXT("NRCityPavingCrossfall"))&&
        !FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_SAVE_DIR")).IsEmpty()&&
        !FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_WORLD_DIR")).IsEmpty();
    DeckBatch.bContactAudit=FApp::IsUnattended()&&FParse::Param(FCommandLine::Get(),TEXT("NRVisitChainQA"))&&
        !FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_SAVE_DIR")).IsEmpty();
#endif
    auto Height=[&](FVector2D V){return GroundHeight(V.X,V.Y);};
    auto Bin=[](const FVector2D& V){return FIntPoint(FMath::FloorToInt(V.X/2200.),FMath::FloorToInt(V.Y/2200.));};
    auto Adjacent=[&](int32 A,int32 B){
        return A>=0&&B>=0&&TileWidth>0&&FMath::Abs(A%TileWidth-B%TileWidth)<=1&&FMath::Abs(A/TileWidth-B/TileWidth)<=1;
    };
    if(!bDeckWindowIndexed){
        bDeckWindowIndexed=true;
        struct FNode {FSpan Span;TWeakPtr<FJsonValue> Row;int32 Owner=INDEX_NONE;};
        TMap<const FJsonValue*,FNode> DeckSpans;
        TMap<FIntPoint,TArray<const FJsonValue*>> Starts;
        auto JunctionKey=[](FVector2D V){return FIntPoint(FMath::FloorToInt(V.X/24.),FMath::FloorToInt(V.Y/24.));};
        int32 AdmittedDeckCount=0;
        for(const auto& Entry:ObjectTiles)for(const auto& Source:Entry.Value.Roads){
            FSpan Span;if(CorridorGraph.OwnsRow(Source.Get())||!Span.Read(Source)||!Span.Deck||Span.Foot||(!Span.Fast&&!(Span.MappedCorridor&&Span.Avenue))||Span.Grade<=0)continue;
            const FIntPoint Lo=Bin(FVector2D(FMath::Min(Span.A.X,Span.B.X)-1600.,FMath::Min(Span.A.Y,Span.B.Y)-1600.));
            const FIntPoint Hi=Bin(FVector2D(FMath::Max(Span.A.X,Span.B.X)+1600.,FMath::Max(Span.A.Y,Span.B.Y)+1600.));
            if(Hi.X-Lo.X>24||Hi.Y-Lo.Y>24)continue;
            for(int32 Y=Lo.Y;Y<=Hi.Y;++Y)for(int32 X=Lo.X;X<=Hi.X;++X)
                DeckWindowCells.FindOrAdd(FIntPoint(X,Y)).Add({Source,Entry.Key});
            ++AdmittedDeckCount;
            if(Span.InferredDeckHeight&&Span.HasChain){
                DeckSpans.Add(Source.Get(),{Span,Source,Entry.Key});Starts.FindOrAdd(JunctionKey(Span.A)).Add(Source.Get());
            }
        }
        // Join stable source rows, never transient batch positions. Sections
        // may be streamed/reordered independently while the map window lives.
        TMap<const FJsonValue*,const FJsonValue*> Next,Previous;
        TMap<const FJsonValue*,int32> Incoming;
        int32 Across=0;
        TMap<const FJsonValue*,const FJsonValue*> SeamCandidates;
        TMap<const FJsonValue*,int32> SeamIncoming;
        auto CutNeighbors=[&](int32 A,int32 B,const FVector2D& P,const FVector2D& Q){
            if(!Adjacent(A,B)||A==B)return false;
            const int32 RX=FMath::Abs(A%TileWidth-B%TileWidth),RY=FMath::Abs(A/TileWidth-B/TileWidth);
            if(RX+RY!=1)return false;
            const FVector2D Mid=(TileCenter(A)+TileCenter(B))*.5;
            return RX?FMath::Abs(P.Y-Mid.Y)<=24.&&FMath::Abs(Q.Y-Mid.Y)<=24.:
                FMath::Abs(P.X-Mid.X)<=24.&&FMath::Abs(Q.X-Mid.X)<=24.;
        };
        for(const auto& Row:DeckSpans){
            const FSpan& From=Row.Value.Span;const FIntPoint Key=JunctionKey(From.B);
            const FJsonValue* Continuation=nullptr;int32 Matches=0;
            const FJsonValue* Seam=nullptr;int32 SeamMatches=0;
            for(int32 Y=-1;Y<=1;++Y)for(int32 X=-1;X<=1;++X){
                const auto* StartsHere=Starts.Find(Key+FIntPoint(X,Y));if(!StartsHere)continue;
                for(const FJsonValue* Peer:*StartsHere){
                    if(Peer==Row.Key)continue;
                    const auto& Other=DeckSpans.FindChecked(Peer);const FSpan& To=Other.Span;
                    // Clipping into geographic tiles can put the two endpoints
                    // a few centimeters apart and restart source stationing.
                    // A transverse same-grade seam is accepted only if uniquely
                    // matched on the actual shared tile boundary, not a fork.
                    if(!From.Branch1&&!To.Branch0&&From.Grade==To.Grade&&
                        FMath::Abs(From.Width-To.Width)<=.28&&FMath::Abs(From.Rise1-To.Rise0)<=8.&&
                        FVector2D::DistSquared(From.B,To.A)<=324.&&
                        FVector2D::DotProduct((From.B-From.A)/From.Length,(To.B-To.A)/To.Length)>=.993&&
                        FVector2D::DistSquared(From.RightJoint,To.LeftJoint)<=900.&&
                        CutNeighbors(Row.Value.Owner,Other.Owner,From.B,To.A)){
                        Seam=Peer;++SeamMatches;
                    }
                    if(!Adjacent(Row.Value.Owner,Other.Owner)||From.Grade!=To.Grade||FVector2D::DistSquared(From.B,To.A)>64.||
                       FMath::Abs(From.Rise1-To.Rise0)>12.||FMath::Abs(From.U1-To.U0)>.08||
                       (From.U1-From.U0)*(To.U1-To.U0)<=0.||
                       FVector2D::DotProduct((From.B-From.A)/From.Length,(To.B-To.A)/To.Length)<.97||
                       FVector2D::DistSquared(From.RightJoint,To.LeftJoint)>40000.)continue;
                    Continuation=Peer;++Matches;
                }
            }
            if(Matches==1){Next.Add(Row.Key,Continuation);++Incoming.FindOrAdd(Continuation);}
            if(SeamMatches==1){SeamCandidates.Add(Row.Key,Seam);++SeamIncoming.FindOrAdd(Seam);}
        }
        for(const auto& Pair:SeamCandidates)if(SeamIncoming.FindRef(Pair.Value)==1)
            DeckWindowSeams.Add(Pair.Key,DeckSpans.FindChecked(Pair.Value).Row);
        for(const auto& Link:Next)if(Incoming.FindRef(Link.Value)==1){
            Previous.Add(Link.Value,Link.Key);
            Across+=int32(DeckSpans.FindChecked(Link.Key).Owner!=DeckSpans.FindChecked(Link.Value).Owner);
        }
        for(const auto& Row:DeckSpans){
            if(!Row.Value.Span.GroundPortal)continue;
            for(bool Forward:{false,true}){
                const FJsonValue* I=Row.Key;double Distance=0.;
                for(;Distance<=6500.;){
                    const FSpan& Span=DeckSpans.FindChecked(I).Span;
                    if(FMath::Min(Span.Rise0,Span.Rise1)>345.)break;
                    DeckWindowRampRoutes.Add(I);Distance+=Span.Length;
                    const FJsonValue* const* Link=Forward?Next.Find(I):Previous.Find(I);
                    if(!Link||(Forward&&Incoming.FindRef(*Link)!=1)||*Link==Row.Key)break;
                    I=*Link;
                }
            }
        }
        if(AdmittedDeckCount)
            UE_LOG(LogTemp,Display,TEXT("NightRelay active deck envelope | %d sections %d spans %d cells | %d cross-section continuations | %d inferred ramp spans | %d pavement seam stitches"),
                ObjectTiles.Num(),AdmittedDeckCount,DeckWindowCells.Num(),Across,DeckWindowRampRoutes.Num(),DeckWindowSeams.Num());
        // Unified real-time corridor pairing: mark split divided-boulevard halves
        // so one-way twin carriageways never draw opposing centerlines inside one half.
        DividedMedianSide.Reset();
        DividedMedianNoOrange.Reset();
        PairedBridgeDecks.Reset();
        BridgeSidewalkSides.Reset();
        struct FCorridorCandidate{const FJsonValue* Key;TSharedPtr<FJsonValue> Row;FVector2D A,B,Dir,Mid;double HalfW;bool Fast,Motorway,Trunk,Ave,Deck;int32 Grade;};
        struct FWalkCandidate{FVector2D A,B,Dir;double HalfW;bool Foot;};
        TArray<FCorridorCandidate> GroundBlvds;
        TArray<FWalkCandidate> WalkCands;
        TMap<FIntPoint,TArray<int32,TInlineAllocator<6>>> BlvBins,WalkBins;
        auto BlvBin=[](FVector2D V){return FIntPoint(FMath::FloorToInt(V.X/4500.),FMath::FloorToInt(V.Y/4500.));};
        for(const auto& Entry:ObjectTiles)for(const auto& Source:Entry.Value.Roads){
            FSpan Span;
            if(CorridorGraph.OwnsRow(Source.Get())||!Span.Read(Source)||Span.Tube||Span.Length<20.)continue;
            if(Span.Sidewalk||Span.Foot){
                const FVector2D Dir=(Span.B-Span.A)/Span.Length;
                const int32 WId=WalkCands.Add({Span.A,Span.B,Dir,Span.Width*50.,Span.Foot});
                const int32 NW=FMath::Clamp(FMath::CeilToInt(Span.Length/3500.),1,24);
                for(int32 S=0;S<=NW;++S)WalkBins.FindOrAdd(BlvBin(FMath::Lerp(Span.A,Span.B,double(S)/NW))).Add(WId);
                continue;
            }
            if(Span.NonMotor||Span.Steps||Span.Width<3.2)continue;
            if(!Span.Fast&&!Span.Avenue&&Span.Width<9.0)continue;
            const FVector2D Dir=(Span.B-Span.A)/Span.Length;
            const FVector2D Mid=(Span.A+Span.B)*.5;
            const int32 Id=GroundBlvds.Add({Source.Get(),Source,Span.A,Span.B,Dir,Mid,Span.Width*50.,Span.Fast,Span.Motorway,Span.Trunk,Span.Avenue,Span.Deck,Span.Grade});
            const int32 NCells=FMath::Clamp(FMath::CeilToInt(Span.Length/3500.),1,24);
            for(int32 S=0;S<=NCells;++S)BlvBins.FindOrAdd(BlvBin(FMath::Lerp(Span.A,Span.B,double(S)/NCells))).Add(Id);
        }
        for(int32 I=0;I<GroundBlvds.Num();++I){
            const auto& A=GroundBlvds[I];
            const FVector2D Right(-A.Dir.Y,A.Dir.X);
            const FIntPoint B=BlvBin(A.Mid);
            int8 Side=0;double BestGap=NRRoadCorridor::MaxGapCm;int32 BestDeckPeer=INDEX_NONE;int8 BestDeckSide=0;double BestDeckGap=NRRoadCorridor::MaxGapCm;
            for(int32 DY=-1;DY<=1;++DY)for(int32 DX=-1;DX<=1;++DX){
                const auto* List=BlvBins.Find(FIntPoint(B.X+DX,B.Y+DY));if(!List)continue;
                for(int32 J:*List){
                    if(J==I)continue;
                    const auto& Other=GroundBlvds[J];
                    if(FMath::Abs(A.Grade-Other.Grade)>1)continue;
                    if(!NRRoadCorridor::IsCompatiblePair(A.HalfW*.02,Other.HalfW*.02,A.Fast,Other.Fast,A.Ave,Other.Ave,false))continue;
                    for(int8 S:{int8(-1),int8(1)}){
                        for(const FVector2D& ProbePt:{A.Mid,FMath::Lerp(A.A,A.B,.15),FMath::Lerp(A.A,A.B,.85)}){
                            double Gap=0.,CC=0.;
                            if(NRRoadCorridor::ComputeParallelGap(ProbePt,A.Dir,Right*double(S),A.HalfW,Other.A,Other.B,Other.HalfW,Gap,CC)){
                                if(Gap<BestGap){BestGap=Gap;Side=S;}
                                if(A.Deck&&Other.Deck&&FMath::Abs(A.Grade)<=1&&FMath::Abs(Other.Grade)<=1&&Gap<BestDeckGap){BestDeckGap=Gap;BestDeckPeer=J;BestDeckSide=S;}
                            }
                        }
                    }
                }
            }
            if(Side!=0){
                DividedMedianSide.Add(A.Key,Side);
                // Deterministic world-space canonical owner prevents double orange lines across narrow seams (<320cm).
                if(BestGap<320.){
                    const FVector2D OutDir=Right*double(Side);
                    const bool bCanonical=(OutDir.X>0.04)||(FMath::Abs(OutDir.X)<=0.04&&OutDir.Y>0.0);
                    if(!bCanonical)DividedMedianNoOrange.Add(A.Key);
                }
            }
            // The approaches of twin bores can be at different heights.
            // Keep each parapet instead of spanning the gap with a median.
            if(BestDeckPeer!=INDEX_NONE&&!BoreApproaches.Contains(A.Key)&&
               !BoreApproaches.Contains(GroundBlvds[BestDeckPeer].Key))
                PairedBridgeDecks.Add(A.Key,{GroundBlvds[BestDeckPeer].Row,BestDeckSide});
            // Decide integrated outer bridge sidewalks using the single shared national-road rule.
            if(A.Deck&&FMath::Abs(A.Grade)<=1&&NRRoadCorridor::NationalSidewalkWidthCm(A.HalfW*.02,A.Motorway,A.Trunk,A.Ave)>0.){
                uint8 Mask=0;
                for(int8 S:{int8(-1),int8(1)}){
                    if(S==Side||S==BestDeckSide)continue; // Inner median side never gets a sidewalk
                    bool bMappedWalk=false;
                    const FVector2D Out=Right*double(S);
                    for(int32 DY=-1;DY<=1&&!bMappedWalk;++DY)for(int32 DX=-1;DX<=1&&!bMappedWalk;++DX){
                        const auto* WList=WalkBins.Find(FIntPoint(B.X+DX,B.Y+DY));if(!WList)continue;
                        for(int32 WI:*WList){
                            const auto& W=WalkCands[WI];
                            if(FMath::Abs(FVector2D::DotProduct(A.Dir,W.Dir))<.72)continue;
                            const double WLen=(W.B-W.A).Size();
                            const double WT=FMath::Clamp(FVector2D::DotProduct(A.Mid-W.A,W.Dir)/FMath::Max(1.,WLen),0.,1.);
                            const FVector2D Closest=FMath::Lerp(W.A,W.B,WT);
                            if(FMath::Abs(FVector2D::DotProduct(Closest-A.Mid,A.Dir))>300.)continue;
                            const double SignedOut=FVector2D::DotProduct(Closest-A.Mid,Out);
                            if(SignedOut>A.HalfW-40.&&SignedOut<A.HalfW+W.HalfW+420.){bMappedWalk=true;break;}
                        }
                    }
                    if(!bMappedWalk)Mask|=S<0?1:2;
                }
                if(Mask)BridgeSidewalkSides.Add(A.Key,Mask);
            }
        }
        if(!DividedMedianSide.IsEmpty()||!BridgeSidewalkSides.IsEmpty())
            UE_LOG(LogTemp,Display,TEXT("NightRelay unified road corridors | paired divided-boulevard spans=%d | integrated bridge sidewalks=%d"),DividedMedianSide.Num(),BridgeSidewalkSides.Num());
        // Only true at-grade landings can anchor a street. An upper walkway
        // or a flyover in the same horizontal cell is not a landing.
        BridgeEndPins.Reset();
        auto PinCell=[](FVector2D P){return FIntPoint(FMath::FloorToInt(P.X/2500.),FMath::FloorToInt(P.Y/2500.));};
        for(const auto& Entry:ObjectTiles)for(const auto& Source:Entry.Value.Roads){
            FSpan Sp;
            if(CorridorGraph.OwnsRow(Source.Get())||!Sp.Read(Source)||!Sp.Deck||Sp.Foot||Sp.Steps||Sp.Grade>1)continue;
            Sp.BindProfile(Viaducts);
            const FDeck Sample{Sp,DeckBatch,Height,&Viaducts};
            const FVector EA=Sample.Slice(0.).At(.5),EB=Sample.Slice(1.).At(.5);
            if(Sp.Rise0<35. && FMath::Abs(EA.Z-Height(Sp.A))<55.)BridgeEndPins.FindOrAdd(PinCell(Sp.A)).Add({Sp.A,EA.Z,Sp.Foot||Sp.Sidewalk});
            if(Sp.Rise1<35. && FMath::Abs(EB.Z-Height(Sp.B))<55.)BridgeEndPins.FindOrAdd(PinCell(Sp.B)).Add({Sp.B,EB.Z,Sp.Foot||Sp.Sidewalk});
        }
    }
    // Fast spatial bucket index for mapped river channels (auto-promote any un-tagged road crossing water).
    TArray<int32> RiverBuckets[128];
    const bool bHasRiverChannels=RoadFormation&&RoadFormation->Source&&!RoadFormation->Source->Channels.IsEmpty();
    const double RiverExtent=bHasRiverChannels?RoadFormation->Source->Extent:1.;
    auto RiverBucket=[&](double North){
        return FMath::Clamp(FMath::FloorToInt((RiverExtent-North)/FMath::Max(1.,2.*RiverExtent)*128.),0,127);
    };
    if(bHasRiverChannels){
        const auto& Chs=RoadFormation->Source->Channels;
        for(int32 CI=0;CI<Chs.Num();++CI){
            const auto& C=Chs[CI];if(!C.bHasWater)continue;
            const int32 B0=RiverBucket(C.North+200.),B1=RiverBucket(C.South-200.);
            for(int32 BI=FMath::Min(B0,B1);BI<=FMath::Max(B0,B1);++BI)RiverBuckets[BI].Add(CI);
        }
    }
    auto SampleRiverWater=[&](const FVector2D& Pt,double& OutWaterZ)->bool{
        if(!bHasRiverChannels)return false;
        const auto& Chs=RoadFormation->Source->Channels;
        for(int32 CI:RiverBuckets[RiverBucket(Pt.X)]){
            const auto& C=Chs[CI];
            if(Pt.X>C.North||Pt.X<C.South)continue;
            const double V=FMath::Clamp((C.North-Pt.X)/FMath::Max(1.,C.North-C.South),0.,1.);
            if(Pt.Y>=FMath::Lerp(C.LeftN,C.LeftS,V)&&Pt.Y<=FMath::Lerp(C.RightN,C.RightS,V)){OutWaterZ=C.At(Pt);return true;}
        }
        return false;
    };
    auto FindBridgePin=[&](const FVector2D& Pt,bool bFootOnly,double& OutZ)->bool{
        if(CorridorGraph.FindEndPin(Pt,bFootOnly,OutZ))return true;
        const FIntPoint Base(FMath::FloorToInt(Pt.X/2500.),FMath::FloorToInt(Pt.Y/2500.));
        double Best=75.*75.;bool Found=false;
        for(int32 DY=-1;DY<=1;++DY)for(int32 DX=-1;DX<=1;++DX){
            if(const auto* List=BridgeEndPins.Find(FIntPoint(Base.X+DX,Base.Y+DY)))for(const auto& Pin:*List){
                if(bFootOnly!=Pin.Foot)continue;
                const double D2=FVector2D::DistSquared(Pt,Pin.Pos);
                if(D2<Best){Best=D2;OutZ=Pin.Z;Found=true;}
            }
        }
        return Found;
    };
    const double Deadline=FPlatformTime::Seconds()+(bSparseBudget?FMath::Min(.00075,NRStreamBudget::RoadSeconds):NRStreamBudget::RoadSeconds);
    const bool Priority=PriorityRoad.IsValid();
    if(Priority&&Tile.PreparedDeckRows.Contains(PriorityRoad.Get()))return;
    TArray<const FJsonValue*,TInlineAllocator<32>> Prepared;
    for(int32 Count=0;(Priority?Count==0:Tile.RoadCursor<Tile.Roads.Num())&&Count<(bSparseBudget?4:256)&&(Count==0||FPlatformTime::Seconds()<Deadline);++Count){
        FSpan Road;
        const auto RoadValue=Priority?PriorityRoad:Tile.Roads[Tile.RoadCursor++];
        if(Tile.PreparedDeckRows.Contains(RoadValue.Get())||BoreApproaches.Contains(RoadValue.Get())||
           !Road.Read(RoadValue)||Road.Tube||(Priority&&!Road.Deck))continue;
        if(CorridorGraph.OwnsRow(RoadValue.Get())){if(Road.Deck)Prepared.Add(RoadValue.Get());continue;}
        if(Road.Foot)if(const auto* Walk=Viaducts.Find(Road.SourceKey)){
            for(const auto& Entry:Walk->Access)(Entry.AtStart?Road.A:Road.B)=Entry.Mouth;
            Road.Length=(Road.B-Road.A).Size();
            if(Road.Length<1.)continue;
        }
        if(Road.Deck&&!Road.Foot&&Road.InferredDeckHeight&&(Road.PortalA||Road.PortalB)){
            Road.BindLandings(RiverRoadSupports);
            Road.BindProfile(Viaducts);
            if(Road.BlendA||Road.BlendB)
                UE_LOG(LogTemp,Verbose,TEXT("NightRelay connected bridge grade taper | %.1f %.1f to %.1f %.1f | %d/%d"),Road.A.X,Road.A.Y,Road.B.X,Road.B.Y,Road.BlendA,Road.BlendB);
        }
        const bool bAutoRoadEligible=!Road.Deck&&!Road.Tube&&!Road.Steps;
        const double AutoSurf=5.+Road.Width*.16;
        TArray<double> UnifiedZBuf;TArray<bool> WetSpanBuf;
        bool bAutoWaterBridge=false,bHasEndPin=false;
        if(bAutoRoadEligible&&Road.Length>=20.){
            const FVector2D Dir=(Road.B-Road.A)/Road.Length;
            const FVector2D Right(-Dir.Y,Dir.X);
            const double HalfW=Road.Width*50.;
            const int32 SN=FMath::Clamp(FMath::CeilToInt(Road.Length/320.),2,128);
            WetSpanBuf.SetNumZeroed(SN+1);
            TArray<double> WaterZAt;WaterZAt.Init(0.,SN+1);
            double PinZA=0.,PinZB=0.;
            const bool bPinA=FindBridgePin(Road.A,Road.Foot||Road.Sidewalk,PinZA);
            const bool bPinB=FindBridgePin(Road.B,Road.Foot||Road.Sidewalk,PinZB);
            bHasEndPin=bPinA||bPinB;
            for(int32 SI=0;SI<=SN;++SI){
                const FVector2D Pt=FMath::Lerp(Road.A,Road.B,double(SI)/SN);
                double WZ=0.;
                if(SampleRiverWater(Pt,WZ)||SampleRiverWater(Pt+Right*HalfW,WZ)||SampleRiverWater(Pt-Right*HalfW,WZ)){
                    WetSpanBuf[SI]=true;WaterZAt[SI]=WZ;bAutoWaterBridge=true;
                }
            }
            if(bAutoWaterBridge||bHasEndPin){
                UnifiedZBuf.SetNumUninitialized(SN+1);
                for(int32 SI=0;SI<=SN;++SI){
                    const FVector2D Pt=FMath::Lerp(Road.A,Road.B,double(SI)/SN);
                    double BaseZ=Height(Pt)+AutoSurf;
                    UnifiedZBuf[SI]=BaseZ;
                }
                if(bAutoWaterBridge){
                    auto SearchDryBank=[&](const FVector2D& Start,const FVector2D& StepDir,double FallbackWZ,FVector2D& OutPt)->double{
                        double WZ=0.;
                        for(int32 K=1;K<=40;++K){
                            const FVector2D Q=Start+StepDir*(double(K)*400.);
                            if(!SampleRiverWater(Q,WZ)){
                                OutPt=Q;
                                double Pin=0.;
                                if(FindBridgePin(Q,Road.Foot||Road.Sidewalk,Pin))return Pin;
                                return Height(Q)+AutoSurf;
                            }
                        }
                        OutPt=Start+StepDir*400.;
                        return FallbackWZ+165.+AutoSurf;
                    };
                    for(int32 SI=0;SI<=SN;){
                        if(!WetSpanBuf[SI]){++SI;continue;}
                        int32 R=SI;while(R+1<=SN&&WetSpanBuf[R+1])++R;
                        double WZSum=0.;int32 WZCnt=0;
                        for(int32 K=SI;K<=R;++K){WZSum+=WaterZAt[K];++WZCnt;}
                        const double AvgWZ=WZSum/FMath::Max(1,WZCnt);
                        const int32 LBank=FMath::Max(0,SI-1),RBank=FMath::Min(SN,R+1);
                        FVector2D BankPtA=FMath::Lerp(Road.A,Road.B,double(LBank)/SN);
                        FVector2D BankPtB=FMath::Lerp(Road.A,Road.B,double(RBank)/SN);
                        double ZA=(SI==0&&bPinA)?PinZA:(WetSpanBuf[LBank]?SearchDryBank(Road.A,-Dir,AvgWZ,BankPtA):UnifiedZBuf[LBank]);
                        double ZB=(R==SN&&bPinB)?PinZB:(WetSpanBuf[RBank]?SearchDryBank(Road.B,Dir,AvgWZ,BankPtB):UnifiedZBuf[RBank]);
                        const FVector2D Chord=BankPtB-BankPtA;
                        const double SpanLen=FMath::Max(400.,Chord.Size());
                        bool bClamped=false;
                        NRRiver::flatBankDatum(AvgWZ,SpanLen,ZA,ZB,bClamped);
                        ZA=FMath::Max(ZA,AvgWZ+135.);ZB=FMath::Max(ZB,AvgWZ+135.);
                        const double InvLenSq=1./FMath::Max(1.,Chord.SizeSquared());
                        for(int32 K=LBank;K<=RBank;++K){
                            const FVector2D KP=FMath::Lerp(Road.A,Road.B,double(K)/SN);
                            const double F=FMath::Clamp(FVector2D::DotProduct(KP-BankPtA,Chord)*InvLenSq,0.,1.);
                            UnifiedZBuf[K]=FMath::Lerp(ZA,ZB,F);
                        }
                        SI=R+1;
                    }
                }
                if(bPinA){
                    const int32 FadeN=FMath::Clamp(FMath::CeilToInt(550./(Road.Length/SN)),1,SN);
                    for(int32 K=0;K<=FadeN;++K){
                        const double T=double(K)/FadeN;
                        const double W=1.-T*T*(3.-2.*T);
                        UnifiedZBuf[K]=FMath::Lerp(UnifiedZBuf[K],PinZA,W);
                    }
                }
                if(bPinB){
                    const int32 FadeN=FMath::Clamp(FMath::CeilToInt(550./(Road.Length/SN)),1,SN);
                    for(int32 K=0;K<=FadeN;++K){
                        const int32 Idx=SN-K;
                        const double T=double(K)/FadeN;
                        const double W=1.-T*T*(3.-2.*T);
                        UnifiedZBuf[Idx]=FMath::Lerp(UnifiedZBuf[Idx],PinZB,W);
                    }
                }
            }
        }
        auto& Batch=(Road.Deck||bAutoWaterBridge||bHasEndPin)?DeckBatch:SurfaceBatch;
        bool bGroundDetail=false;
        if(!Road.Deck&&!Road.Tube&&!Road.Foot&&!Road.Sidewalk&&!bAutoWaterBridge&&!bHasEndPin&&(!LocalRoadGrade.IsEmpty()||!TransportGrade.IsEmpty())){
            const int32 Probes=FMath::Clamp(FMath::CeilToInt(Road.Length/850.),1,48);
            for(int32 Probe=0;Probe<=Probes&&!bGroundDetail;++Probe){
                const double T0=double(Probe)/Probes;const FVector2D M=FMath::Lerp(Road.A,Road.B,T0),J=FMath::Lerp(Road.LeftJoint,Road.RightJoint,T0);
                for(const FVector2D P:{M,M-J,M+J}){
                    const int32 U=FMath::FloorToInt((P.Y/(RegionSize*100.)+.5)*(GridN-1)),V=FMath::FloorToInt((.5-P.X/(RegionSize*100.))*(GridN-1));
                    if(GroundCell(FIntPoint(U,V))){bGroundDetail=true;break;}
                }
            }
        }
        const bool DrapeGround=!Road.Deck&&!Road.Tube&&!Road.Steps&&!bAutoWaterBridge&&!bHasEndPin&&!bTunnelLocalGeo&&GridN>1&&RegionSize*100./(GridN-1)>=185.;
        const bool AtSeat=Road.Deck&&!Road.Foot&&!Road.Sidewalk&&!Road.Steps&&(Road.BlendA||Road.BlendB);
        const int32 Columns=Road.Deck?(AtSeat?2*FMath::Clamp(FMath::CeilToInt(Road.Width/3.20),1,10)+1:2):bGroundDetail?FMath::Clamp(FMath::CeilToInt(Road.Width/2.25)+1,3,16):
            FMath::Clamp(FMath::CeilToInt(Road.Width/3.)+1,2,12);
        const double SliceSpacing=Road.Foot?182.:Road.Deck?(Road.BlendA||Road.BlendB?115.:
            (Road.Smooth0||Road.Smooth1)?FMath::Clamp(Road.Length/23.,193.,398.):Road.GoreSide?265.:
            Viaducts.Find(Road.SourceKey)?345.:575.):bGroundDetail?215.:345.;
        const int32 Steps=FMath::Clamp(FMath::CeilToInt(Road.Length/SliceSpacing),1,1000);
        const int32 MeshBudget=(Steps+1)*Columns*(DrapeGround?3:1)+Steps*(Road.Deck?(Road.MappedCorridor?(Road.Fast?690:375):(Road.Fast?525:292)):16)
                               +(Road.Pier>0.?116:0)+(Road.ApronA>0.?(bGroundDetail?740:61):0)+(Road.ApronB>0.?(bGroundDetail?740:61):0);
        if(SurfaceBatch.Count()+DeckBatch.Count()>0&&!NRStreamBudget::BatchFits(SurfaceBatch.Count()+DeckBatch.Count(),MeshBudget)){if(!Priority)--Tile.RoadCursor;break;}
        FDeck Builder{Road,Batch,Height,&Viaducts};
        Builder.Corridors=&CorridorGraph;
        if(!UnifiedZBuf.IsEmpty()){Builder.UnifiedZ=&UnifiedZBuf;Builder.WetSpan=&WetSpanBuf;}
        Builder.bLocalGroundDetail=bGroundDetail;
        Builder.MedianSide=DividedMedianSide.FindRef(RoadValue.Get());
        Builder.bNoMedianOrange=DividedMedianNoOrange.Contains(RoadValue.Get());
        const auto* PairedDeck=Road.Deck&&!Road.Foot&&!Road.Steps&&Road.Grade<=1?PairedBridgeDecks.Find(RoadValue.Get()):nullptr;
        if(PairedDeck)Builder.PairedBridgeSide=PairedDeck->Side;
        if(Road.Deck&&!Road.Foot&&!Road.Steps){
            const uint8 SWMask=BridgeSidewalkSides.FindRef(RoadValue.Get());
            const double SW=NRRoadCorridor::NationalSidewalkWidthCm(Road.Width,Road.Motorway,Road.Trunk,Road.Avenue);
            if(SWMask&1)Builder.SidewalkW[0]=SW;
            if(SWMask&2)Builder.SidewalkW[1]=SW;
        }
        if(Road.Deck&&!Road.Foot&&(Road.Fast||(Road.MappedCorridor&&Road.Avenue))&&Road.Grade>0){
            if(Road.InferredDeckHeight&&(Road.ApronA>0.||Road.ApronB>0.)){
                Builder.ConnectedApronFloor=[&](const FVector2D& Node,const FVector2D& X,double NodeRise,double& Zout){
                    const auto* Peers=DeckWindowCells.Find(Bin(Node));if(!Peers)return false;
                    bool Found=false;double Best=1.e12;
                    for(const auto& Entry:*Peers){
                        FSpan Arm;const auto Source=Entry.Row.Pin();
                        if(!Adjacent(Tile.DeckOwnerSection,Entry.Section)||!Arm.Read(Source)||!Arm.Deck||Arm.Foot||(!Arm.Fast&&!(Road.MappedCorridor&&Arm.MappedCorridor&&Arm.Avenue))||
                           !Arm.InferredDeckHeight||Arm.Grade!=Road.Grade)continue;
                        const bool AtA=FVector2D::DistSquared(Node,Arm.A)<=64.,AtB=FVector2D::DistSquared(Node,Arm.B)<=64.;
                        if(AtA==AtB||FMath::Abs((AtA?Arm.Rise0:Arm.Rise1)-NodeRise)>15.)continue;
                        const FVector2D Dir=(Arm.B-Arm.A)/Arm.Length;
                        const double Along=FVector2D::DotProduct(X-Arm.A,Dir);
                        if(Along< -8.||Along>Arm.Length+8.)continue;
                        const double T=FMath::Clamp(Along/Arm.Length,0.,1.);
                        const FVector2D Mid=FMath::Lerp(Arm.A,Arm.B,T);
                        const double Cross=FVector2D::CrossProduct(Dir,X-Mid);
                        const double Half=FMath::Abs(FVector2D::CrossProduct(Dir,FMath::Lerp(Arm.LeftJoint,Arm.RightJoint,T)));
                        if(Half<1.||FMath::Abs(Cross)>Half+8.)continue;
                        Arm.BindProfile(Viaducts);
                        const FDeck Sample{Arm,Batch,Height,&Viaducts};
                        const auto Slice=Sample.Slice(T);
                        const double Q=FMath::Clamp(.5+.5*Cross/Half,0.,1.);
                        // Thin overlapping fan may fill the inside boundary of
                        // its own approaches, never cap an existing adverse step.
                        const double Z=Sample.ContactAt(Slice,T,Q).Z;
                        if(!FMath::IsFinite(Z))continue;
                        Found=true;Best=FMath::Min(Best,Z);
                    }
                    if(Found)Zout=Best;
                    return Found;
                };
            }
            Builder.CoveredEdge=[&](const FVector& P,const FVector& Q){
                const FVector2D Aim=(Road.B-Road.A)/Road.Length;
                auto Covered=[&](const FVector& X){
                    const auto* Candidates=DeckWindowCells.Find(Bin(FVector2D(X)));if(!Candidates)return false;
                    for(const auto& Entry:*Candidates){
                        const auto Source=Entry.Row.Pin();
                        if(Source==RoadValue||!Adjacent(Tile.DeckOwnerSection,Entry.Section))continue;FSpan Peer;
                        if(!Peer.Read(Source)||!Peer.Deck||Peer.Foot||(!Peer.Fast&&!(Road.MappedCorridor&&Peer.MappedCorridor&&Peer.Avenue)))continue;
                        const FVector2D Dir=(Peer.B-Peer.A)/Peer.Length;
                        // Do not erase dividers between opposing lanes, or on an intersecting upper/lower road.
                        const bool ForkArm=(Road.MappedCorridor&&Peer.MappedCorridor)&&(Road.GoreSide||Peer.GoreSide);
                        const double Alignment=FVector2D::DotProduct(Aim,Dir);
                        if(ForkArm){
                            if(FMath::Abs(Alignment)<.63)continue;
                        }else if(Alignment<.87||Road.Grade!=Peer.Grade)continue;
                        const double Along=FVector2D::DotProduct(FVector2D(X)-Peer.A,Dir);
                        if(Along< -10.||Along>Peer.Length+10.)continue;
                        const double T=FMath::Clamp(Along/Peer.Length,0.,1.);
                        const auto Mid=FMath::Lerp(Peer.A,Peer.B,T),Joint=FMath::Lerp(Peer.LeftJoint,Peer.RightJoint,T);
                        const double Width=FMath::Abs(FVector2D::CrossProduct(Dir,Joint));
                        if(FMath::Abs(FVector2D::CrossProduct(Dir,FVector2D(X)-Mid))+70.>Width)continue;
                        const double PeerRise=FMath::Lerp(Peer.Rise0,Peer.Rise1,T);
                        const double Z=Viaducts.Level(Peer.SourceKey,T,Height(Mid)+Peer.OffsetAt(T))+5.+Peer.Width*.16;
                        const double Delta=FMath::Abs(X.Z-Z);
                        if(Delta<=(ForkArm?25.:38.))return true;
                        if(Peer.Grade!=Road.Grade)continue;
                        // At an inferred ground-to-deck transition, two parallel
                        // ramps may inherit different DEM samples under their
                        // centerlines. This is not a measured median or deck lip:
                        // admit only short low rises with the same signed grade.
                        const bool ConnectedRamp=DeckWindowRampRoutes.Contains(RoadValue.Get())&&DeckWindowRampRoutes.Contains(Source.Get());
                        if(Delta>70.||!Road.InferredDeckHeight||!Peer.InferredDeckHeight||
                            !(Road.GroundPortal||Peer.GroundPortal||ConnectedRamp))continue;
                        const double SelfT=FMath::Clamp(FVector2D::DotProduct(FVector2D(X)-Road.A,Aim)/Road.Length,0.,1.);
                        const double SelfRise=FMath::Lerp(Road.Rise0,Road.Rise1,SelfT);
                        const double Run=(Road.Rise1-Road.Rise0)/Road.Length,Peers=(Peer.Rise1-Peer.Rise0)/Peer.Length;
                        const double RiseLimit=ConnectedRamp?315.:190.;
                        const double ProfileGap=ConnectedRamp?29.:22.;
                        if(SelfRise<=RiseLimit&&PeerRise<=RiseLimit&&FMath::Abs(SelfRise-PeerRise)<=ProfileGap&&
                            Run*Peers>0.&&FMath::Min(FMath::Abs(Run),FMath::Abs(Peers))>=.035&&
                            FMath::Abs(Run-Peers)<=.035)return true;
                    }
                    return false;
                };
                return Covered(P)&&Covered(FMath::Lerp(P,Q,.25))&&Covered((P+Q)*.5)&&
                    Covered(FMath::Lerp(P,Q,.75))&&Covered(Q);
            };
        }
        const int32 StartAsphalt=Batch.Asphalt.I.Num(),StartConcrete=Batch.Concrete.I.Num(),StartPaint=Batch.Paint.I.Num();
        Builder.Surface(Steps,Columns);
        if(!Road.Deck&&!bAutoWaterBridge&&!bHasEndPin&&RoadFormation){
            // Keep lightweight source handles for neighbouring asphalt that
            // may cross a later page's earthwork band. Never keep vertex copies.
            FBox2D Bounds(ForceInit);
            Bounds+=Road.A;Bounds+=Road.B;
            const double Pad=FMath::Max3(Road.Width*115.,Road.ApronA*100.,Road.ApronB*100.)+60.;
            Replay.Roads.Add({RoadValue,Steps,Columns,Bounds.ExpandBy(Pad)});
        }
        if(DrapeGround){
            NRImprint::Drape(Batch.Asphalt,StartAsphalt,GridN,RegionSize*100.,LocalRoadGrade,Height,&TransportGrade);
            NRImprint::Drape(Batch.Concrete,StartConcrete,GridN,RegionSize*100.,LocalRoadGrade,Height,&TransportGrade);
            if(Batch.Paint.I.Num()>StartPaint)
                NRImprint::Drape(Batch.Paint,StartPaint,GridN,RegionSize*100.,LocalRoadGrade,Height,&TransportGrade);
        }
        if(const auto* Seam=DeckWindowSeams.Find(RoadValue.Get())){
            FSpan To;const auto Peer=Seam->Pin();
            if(To.Read(Peer)){
                To.BindProfile(Viaducts);
                const FDeck Other{To,Batch,Height,&Viaducts};
                const double Small=FMath::Min(26.,FMath::Min(Road.Length,To.Length)*.16);
                const auto A=Builder.Slice(1.-Small/Road.Length),B=Other.Slice(Small/To.Length);
                if(FMath::Abs(A.At(.5).Z-B.At(.5).Z)<=14.){
                    // This single conservative patch uses existing road material,
                    // fills only the clipped gap and is 0.5 cm under exact
                    // surfaces at its overlaps. Never crosses an external roof.
                    const double F=FMath::Clamp(18./(100.*FMath::Min(Road.Width,To.Width)),.01,.13);
                    const FVector P=A.At(F)-Up*.5,Q=B.At(F)-Up*.5,R=B.At(1.-F)-Up*.5,S=A.At(1.-F)-Up*.5;
                    const auto Along=(Q-P).GetSafeNormal(),N=FVector::CrossProduct(Along,S-P).GetSafeNormal();
                    if(N.Z>.70){
                        auto& Data=Batch.Asphalt;const int32 Base=Data.V.Num();
                        const FLinearColor Profile(1.f,0.f,float(Road.Width/32.),1.f);
                        const double U=Road.U1,D=FMath::Max(.03,FVector::Dist2D(P,Q)*.01);
                        Data.Vertex(P,N,{U,-Road.Width/2},Profile,Along);
                        Data.Vertex(Q,N,{U+D,-Road.Width/2},Profile,Along);
                        Data.Vertex(R,N,{U+D,Road.Width/2},Profile,Along);
                        Data.Vertex(S,N,{U,Road.Width/2},Profile,Along);
                        for(int32 E=0;E<4;++E)Data.Aux.Add(Road.Margins+FVector2D(8.,8.));
#if !UE_BUILD_SHIPPING
                        const int32 First=Data.I.Num();
#endif
                        Data.I.Append({Base,Base+3,Base+1,Base+1,Base+3,Base+2});
#if !UE_BUILD_SHIPPING
                        Batch.NoteContact(Road,TEXT("pavement-seam"),First,Data.I.Num(),Batch.AsphaltRuns);
#endif
                    }
                }
            }
        }
        // Remaining unpaired source decks may share only a verified short, coplanar joint.
        if(PairedDeck&&PairedDeck->Side!=0){
            if(const auto PeerVal=PairedDeck->Peer.Pin()){
                FSpan Peer;
                if(!CorridorGraph.OwnsRow(PeerVal.Get())&&Peer.Read(PeerVal)&&Peer.Deck&&!Peer.Foot&&!Peer.Steps&&Peer.Grade==Road.Grade){
                    const FVector2D SelfMid=(Road.A+Road.B)*.5,PeerMid=(Peer.A+Peer.B)*.5;
                    const bool bSelfFirst=(SelfMid.X<PeerMid.X)||(SelfMid.X==PeerMid.X&&SelfMid.Y<PeerMid.Y);
                    Peer.BindProfile(Viaducts);
                    const FDeck PeerBuilder{Peer,Batch,Height,&Viaducts};
                    const FVector2D SelfDir=(Road.B-Road.A)/Road.Length;
                    const FVector2D SelfOut=FVector2D(-SelfDir.Y,SelfDir.X)*double(PairedDeck->Side);
                    const FVector2D PeerDir=(Peer.B-Peer.A)/Peer.Length;
                    const int32 Segs=FMath::Clamp(FMath::CeilToInt(Road.Length/320.),1,24);
                    // Smooth dark poured concrete matching NRStreetMedian's TramBed (Alpha=1.0f, zero brick/block grid).
                    const FLinearColor DeckConc(.11f,.11f,.115f,1.0f);
                    bool HavePrev=false;FVector PL,PR;
                    for(int32 SIdx=0;SIdx<=Segs;++SIdx){
                        const double T=double(SIdx)/Segs;
                        const FSlice Sl=Builder.Slice(T);
                        const FVector InnerSelf=PairedDeck->Side>0?Sl.R:Sl.L;
                        const double RawAlong=FVector2D::DotProduct(FVector2D(InnerSelf)-Peer.A,PeerDir);
                        FVector InnerPeer;double GapDist=-1.;bool bOverlap=false;
                        if(RawAlong>=-80.&&RawAlong<=Peer.Length+80.){
                            const double PT=FMath::Clamp(RawAlong/Peer.Length,0.,1.);
                            const FSlice PSl=PeerBuilder.Slice(PT);
                            InnerPeer=FVector2D::DistSquared(FVector2D(PSl.L),FVector2D(InnerSelf))<=FVector2D::DistSquared(FVector2D(PSl.R),FVector2D(InnerSelf))?PSl.L:PSl.R;
                            GapDist=FVector2D::DotProduct(FVector2D(InnerPeer-InnerSelf),SelfOut);
                            bOverlap=GapDist>1.&&GapDist<860.&&FMath::Abs(InnerPeer.Z-InnerSelf.Z)<FMath::Min(18.,GapDist*.055+2.);
                        }
                        if(!bOverlap){HavePrev=false;continue;}
                        const double ZDrop=bSelfFirst?0.55:0.70;
                        const FVector CL=InnerSelf-Up*ZDrop;
                        const FVector CR=FMath::Lerp(InnerSelf,InnerPeer,.5)-Up*ZDrop;
                        if(HavePrev&&((CR-PR)|FVector(SelfDir,0.))>.5){
                            Panel(Batch.Concrete,PL,CL,CR,PR,DeckConc,PairedDeck->Side<0);
                            Panel(Batch.Concrete,PL-Up*72.,CL-Up*72.,CR-Up*72.,PR-Up*72.,DeckConc,PairedDeck->Side>0);
                        }
                        PL=CL;PR=CR;HavePrev=true;
                    }
                    // Tram steel is generated once from published pavement.
                }
            }
        }
        if(Road.Foot||Road.Steps){Builder.Treads();Builder.AccessFlights();}
        if(Road.Deck)Prepared.Add(RoadValue.Get());
#if !UE_BUILD_SHIPPING
        Batch.NoteContact(Road,TEXT("running-surface"),StartAsphalt,Batch.Asphalt.I.Num(),Batch.AsphaltRuns);
        Batch.NoteContact(Road,TEXT("walk-surface"),StartConcrete,Batch.Concrete.I.Num(),Batch.ConcreteRuns);
#endif
    }
    SurfaceBatch.ConformGround(CorridorGraph);
    if(auto* Mesh=SurfaceBatch.Publish(GetWorld(),SurfaceMaterial,true,CityAsphaltMaterial.Get())){
        Mesh->ComponentTags.AddUnique(TEXT("NRDriveTerrain"));
        TrafficRuntime.LaneDecks().PublishParapets(Mesh,SurfaceBatch.Parapets);
        if(Tile.Replacement){
            Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);Mesh->SetVisibility(false);
            auto& Pending=Tile.Replacement->Pieces.AddDefaulted_GetRef();
            Pending.Mesh=Mesh;Pending.Physical=true;
        }else Tile.RoadVisuals.Add(Mesh);
        if(RoadFormation&&!Replay.Roads.IsEmpty()){
            Replay.Mesh=Mesh;
            if(Tile.Replacement)Tile.Replacement->Replay.Add(MoveTemp(Replay));
            else RoadFormation->Installed.Add(MoveTemp(Replay));
        }
        if(!SurfaceBatch.Asphalt.I.IsEmpty()&&Mesh->GetProcMeshSection(0)){
            // Section zero is installed from Asphalt before concrete, barriers and trim.
            // DeckBatch and tubes never enter this branch; surface paint may not use them.
            Mesh->ComponentTags.Add(TEXT("NRGroundPaving"));
            // Defer PavingGeneration bump until the tile completes so StreetScenery & RoadFixtures never thrash mid-stream.
        }
    }else if(Tile.Replacement&&SurfaceBatch.HasFaces())Tile.Replacement->Failed=true;
    NRPassage::Trim(DeckBatch.Barrier,CorridorGraph.Driving);
    NRPassage::Trim(DeckBatch.Trim,CorridorGraph.Driving);
    if(auto* Mesh=DeckBatch.Publish(GetWorld(),SurfaceMaterial,true,CityAsphaltMaterial.Get())){
        TrafficRuntime.LaneDecks().PublishParapets(Mesh,DeckBatch.Parapets);
        Mesh->ComponentTags.Add(TEXT("NRRoadDeck"));
        if(!DeckBatch.Asphalt.I.IsEmpty())Mesh->ComponentTags.Add(TEXT("NRPhysicalPavement"));
        if(Tile.Replacement){
            Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);Mesh->SetVisibility(false);
            auto& Part=Tile.Replacement->Pieces.AddDefaulted_GetRef();
            Part.Mesh=Mesh;Part.Physical=true;Part.Lanes=MoveTemp(DeckBatch.DriveStrips);
        }else{
            TrafficRuntime.LaneDecks().Publish(Mesh,DeckBatch.DriveStrips);
            Tile.RoadVisuals.Add(Mesh);
            if(!Priority&&Tile.RoadCursor==Tile.Roads.Num()){FixtureDeckChanged=FPlatformTime::Seconds();}
        }
        for(const auto* Row:Prepared)Tile.PreparedDeckRows.Add(Row);
#if !UE_BUILD_SHIPPING
        if(Priority&&FApp::IsUnattended()&&FParse::Param(FCommandLine::Get(),TEXT("NRVisitChainQA"))){
            FSpan Segment;
            if(Segment.Read(PriorityRoad))
                UE_LOG(LogTemp,Display,TEXT("NightRelay advance deck Cook | section %d grade %d chain %.3f..%.3f | collision %d"),
                    Tile.DeckOwnerSection,Segment.Grade,Segment.U0,Segment.U1,int32(Mesh->GetCollisionEnabled()!=ECollisionEnabled::NoCollision));
        }
#endif
    }else if(Tile.Replacement&&DeckBatch.HasFaces())Tile.Replacement->Failed=true;
    if(!Priority&&Tile.RoadCursor==Tile.Roads.Num()){
        Tile.WalkCoverage.Reset();
        if(!Tile.Replacement){++PavingGeneration;PavingPublishedAt=FPlatformTime::Seconds();FixtureDeckChanged=FMath::Max(FixtureDeckChanged,PavingPublishedAt);}
        if(!SurfaceBatch.Asphalt.I.IsEmpty())
            UE_LOG(LogTemp,Display,TEXT("NightRelay road network | %d rows, %d mesh batches, %d portal strips"),Tile.Roads.Num(),Tile.RoadVisuals.Num(),Tile.RampCuts.Num());
    }
}


void ANRGameMode::PrimePredictedDeck(const FVector& PawnPosition,const FVector2D& Heading,double SpeedCm){
    using namespace NRRoadRuntime;
    if(!bDeckWindowIndexed||PawnPosition.ContainsNaN()||Heading.IsNearlyZero()||!FMath::IsFinite(SpeedCm))return;
    const FVector2D Position(PawnPosition);
    const FVector2D Side(-Heading.Y,Heading.X);
    auto Bin=[](const FVector2D& P){return FIntPoint(FMath::FloorToInt(P.X/2200.),FMath::FloorToInt(P.Y/2200.));};
    auto Height=[&](FVector2D P){return GroundHeight(P.X,P.Y);};
    FBatch Scratch; // only pure cross-section queries; never publishes synthetic support
    auto Sample=[&](FSpan& R,const FVector2D& P,double& Z,double& Along,double& Lateral)->bool{
        R.BindProfile(Viaducts);
        const auto Direction=(R.B-R.A)/R.Length;
        if(FVector2D::DotProduct(Direction,Heading)<.63)return false;
        Along=FVector2D::DotProduct(P-R.A,Direction);
        if(Along< -6.||Along>R.Length+6.)return false;
        const double T=FMath::Clamp(Along/R.Length,0.,1.);
        const auto Mid=FMath::Lerp(R.A,R.B,T);
        const double Signed=FVector2D::CrossProduct(Direction,P-Mid);
        const double Half=FMath::Abs(FVector2D::CrossProduct(Direction,FMath::Lerp(R.LeftJoint,R.RightJoint,T)));
        Lateral=FMath::Abs(Signed);
        if(Half<65.||Lateral>Half-9.)return false;
        const FDeck Probe{R,Scratch,Height,&Viaducts};
        Z=Probe.ContactAt(Probe.Slice(T),T,FMath::Clamp(.5+.5*Signed/Half,0.,1.)).Z;
        return FMath::IsFinite(Z);
    };
    // Admit the active grade using the actual recently cooked surface where
    // the car stands. Grade cannot be guessed from the geometrically nearest
    // bridge, and every predicted row remains on this known layer.
    int32 Layer=INDEX_NONE;
    double BaseZ=PawnPosition.Z-78.,Grade=0.,Match=72.;
    for(double L:{0.,-56.,56.}){
        const auto P=Position+Side*L;
        const auto* Rows=DeckWindowCells.Find(Bin(P));if(!Rows)continue;
        for(const auto& Entry:*Rows){
            const auto Value=Entry.Row.Pin();
            const auto* Tile=ObjectTiles.Find(Entry.Section);
            if(!Value.IsValid()||!Tile||Tile->Replacement||!Tile->PreparedDeckRows.Contains(Value.Get()))continue;
            FSpan R;double Z=0.,Along=0.,Offset=0.;
            if(!R.Read(Value)||!Sample(R,P,Z,Along,Offset))continue;
            const double Difference=FMath::Abs(Z-BaseZ);
            const double Cost=Difference+FMath::Abs(L)*.08;
            if(Cost>=Match)continue;
            const FDeck Probe{R,Scratch,Height,&Viaducts};
            const double Run=FMath::Min(1200.,R.Length),T=FMath::Clamp(Along/R.Length,0.,1.);
            const double A=FMath::Clamp(T-Run*.5/R.Length,0.,1.),B=FMath::Clamp(T+Run*.5/R.Length,0.,1.);
            Layer=R.Grade;Match=Cost;Grade=FMath::Clamp((Probe.ContactAt(Probe.Slice(B),B,.5).Z-Probe.ContactAt(Probe.Slice(A),A,.5).Z)/FMath::Max(10.,(B-A)*R.Length),-.18,.18);
        }
    }
    if(Layer==INDEX_NONE)return;
    const double Pilot=FMath::Clamp(FMath::Max(4200.,SpeedCm*1.15),4200.,7600.);
    // At most one existing source span per call. Projection with multiple
    // tire-near points and a fixed speed floor covers departures from rest.
    TSharedPtr<FJsonValue> Pick;int32 Section=INDEX_NONE;double Best=1.e12;
    for(const double D:{210.,510.,950.,1500.,2250.,3150.,4200.,5700.,7600.}){
        if(D>Pilot)continue;
        const double Estimate=BaseZ+Grade*D;
        for(const double L:{0.,-65.,65.}){
            const auto X=Position+Heading*D+Side*L;
            const auto* Rows=DeckWindowCells.Find(Bin(X));if(!Rows)continue;
            for(const auto& Entry:*Rows){
                const auto Val=Entry.Row.Pin();const auto* Tile=ObjectTiles.Find(Entry.Section);
                if(!Val.IsValid()||!Tile||Tile->Replacement||Tile->PreparedDeckRows.Contains(Val.Get()))continue;
                FSpan R;double Z=0.,Along=0.,Offset=0.;
                if(!R.Read(Val)||R.Grade!=Layer||!Sample(R,X,Z,Along,Offset))continue;
                const double Delta=FMath::Abs(Z-Estimate);
                if(Delta>FMath::Min(115.+D*.036,440.))continue;
                const double Cost=D+Delta*1.5+Offset*.18+FMath::Abs(L)*.20;
                if(Cost>=Best)continue;
                Best=Cost;Section=Entry.Section;Pick=Val;
            }
        }
    }
    if(!Pick.IsValid())return;
    if(!TerrainTiles.Contains(Section)||FarTerrain.Contains(Section)){
        // Materialize the real terrain tile through its existing coordinator,
        // never rely on an unloaded neighbour when cooking its object mesh.
        if(!AddTerrainTile(Section,true))return;
    }
    if(auto* Tile=ObjectTiles.Find(Section))BuildRoadBatch(*Tile,Pick);
}
