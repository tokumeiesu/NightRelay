#include "NRAvatar.h"
#include "NRGameModeInternal.h"
#include "Async/Async.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/Compression.h"
#include "Misc/FileHelper.h"

namespace NRBody {
constexpr int32 BoneCount=15, Morphs=22;
// Layout written by living_people.py. One skin draw per person, four weights.
struct FPoint {
    float XYZ[3];
    int8 Normal[4],Tangent[4];
    uint16 UV[2];
    uint8 Bone[4],Weight[4],Tint[4];
    FVector3f P()const{return {XYZ[0],XYZ[1],XYZ[2]};}
    FVector3f N()const{return FVector3f(Normal[0],Normal[1],Normal[2])/127.f;}
    FVector3f T()const{return FVector3f(Tangent[0],Tangent[1],Tangent[2])/127.f;}
};
static_assert(sizeof(FPoint)==36);
struct FAffine {
    float Row[3][4];
    FVector3f C(int32 K)const{return {Row[0][K],Row[1][K],Row[2][K]};}
};
struct FFrame {
    FVector3f A,B,C,D;
    void Set(const FAffine& From,const FTransform& To){
        const FTransform3f T(To);
        A=T.TransformVector(From.C(0));B=T.TransformVector(From.C(1));C=T.TransformVector(From.C(2));
        D=T.TransformPosition(From.C(3));
    }
    FORCEINLINE FVector3f Direction(FVector3f P)const{return A*P.X+B*P.Y+C*P.Z;}
};
struct FDelta {int16 X,Y,Z;};
static_assert(sizeof(FDelta)==6);
struct FBytes {
    const uint8* Cursor;
    int64 Remaining;
    bool Take(void* Dest,int64 Bytes){
        if(Bytes<0||Remaining<Bytes)return false;
        if(Bytes)FMemory::Memcpy(Dest,Cursor,Bytes);
        Cursor+=Bytes;Remaining-=Bytes;return true;
    }
    template<typename T> bool Read(TArray<T>& Array,int32 Count){
        if(Count<0||int64(sizeof(T))*Count>Remaining)return false;
        Array.SetNumUninitialized(Count);return Take(Array.GetData(),sizeof(T)*int64(Count));
    }
};
}
struct FNRBodyModel {
    int32 Model=-1;
    NRBody::FAffine Local[NRBody::BoneCount];
    TSharedPtr<FNRGarmentBinding> Garment;
    TArray<NRBody::FPoint> Points;
    TArray<int32> Indices,FaceIds;
    TArray<NRBody::FDelta> Deltas;
    TArray<FVector2D> UV;
    TArray64<uint8> Diffuse,Normal;
    TWeakObjectPtr<UMaterialInterface> Surface;
    bool Near=false;
    FVector3f Offset(int32 Channel,int32 I)const{
        const auto& D=Deltas[Channel*FaceIds.Num()+I];return FVector3f(D.X,D.Y,D.Z)*(1.f/4096.f);
    }
};
namespace NRBody {
// Only POD, arrays and file I/O here. No UObject access on a worker.
static TSharedPtr<FNRBodyModel> Decode(const FString& File,int32 Model,bool Near){
    TArray<uint8> Z;
    if(!FFileHelper::LoadFileToArray(Z,*File)||Z.Num()<9||Z.Num()>32000000||FMemory::Memcmp(Z.GetData(),"NRA2",4))return {};
    uint32 Bytes=0;FMemory::Memcpy(&Bytes,Z.GetData()+4,4);
    if(Bytes<20||Bytes>32000000u)return {};
    TArray<uint8> Raw;Raw.SetNumUninitialized(Bytes);
    if(!FCompression::UncompressMemory(NAME_Zlib,Raw.GetData(),Bytes,Z.GetData()+8,Z.Num()-8))return {};
    FBytes Reader{Raw.GetData(),Raw.Num()};
    int32 Count[5]{};
    if(!Reader.Take(Count,sizeof Count))return {};
    const int32 V=Count[0],I=Count[1],M=Count[2];
    if(V<=0||V>65000||I<3||I>390000||I%3||M<0||M>V||Count[3]!=(Near?2048:0)||Count[4]!=(Near?1024:0))return {};
    auto Data=MakeShared<FNRBodyModel>();
    Data->Model=Model;Data->Near=Near;
    Data->Garment=NRGnm::ReadBinding(FPaths::GetPath(FPaths::GetPath(File))/TEXT("studio-v1"),Model,Near,V);
    if(!Reader.Take(Data->Local,sizeof Data->Local)||!Reader.Read(Data->Points,V)||
        !Reader.Read(Data->Indices,I)||!Reader.Read(Data->FaceIds,M)||!Reader.Read(Data->Deltas,M*Morphs))return {};
    for(int32 Id:Data->Indices)if(!Data->Points.IsValidIndex(Id))return {};
    for(int32 Id:Data->FaceIds)if(!Data->Points.IsValidIndex(Id))return {};
    Data->UV.Reserve(V);
    for(const FPoint& P:Data->Points){
        for(uint8 Id:P.Bone)if(Id>=BoneCount)return {};
        if(P.P().ContainsNaN())return {};
        Data->UV.Emplace(double(P.UV[0])/65535.,double(P.UV[1])/65535.);
    }
    if(Near){
        constexpr int32 Pixels=2048*1024;
        Data->Diffuse.SetNumUninitialized(4*Pixels);Data->Normal.SetNumUninitialized(4*Pixels);
        if(!Reader.Take(Data->Diffuse.GetData(),4*Pixels)||Reader.Remaining!=2*Pixels)return {};
        for(int32 J=0;J<Pixels;J++){
            auto* D=Data->Normal.GetData()+4*J;D[0]=255;D[1]=Reader.Cursor[2*J+1];D[2]=Reader.Cursor[2*J];D[3]=255;
        }
    }
    return Data;
}
struct FRequest {
    TFuture<TSharedPtr<FNRBodyModel>> Task;
    TSharedPtr<FNRBodyModel> Data;
    double Seen=0.,RetryAt=0.;
    bool Failed=false;
};
static TSharedPtr<FNRBodyModel> Acquire(int32 Id,bool Near,bool Player){
    check(IsInGameThread());
    static TMap<int32,FRequest> Requests;
    static uint64 Pumped=MAX_uint64;
    const double Now=FPlatformTime::Seconds();
    const int32 Key=Id*2+int32(Near);
    if(Pumped!=GFrameCounter){
        Pumped=GFrameCounter;
        for(auto It=Requests.CreateIterator();It;++It){
            auto& Job=It.Value();
            if(Job.Task.IsValid()&&Job.Task.IsReady()){
                Job.Data=Job.Task.Get();Job.Task=TFuture<TSharedPtr<FNRBodyModel>>{};
                Job.Failed=!Job.Data;Job.RetryAt=Now+15.;
                if(Job.Failed)UE_LOG(LogTemp,Warning,TEXT("Night Relay | unavailable Rocketbox resource %d"),It.Key());
            }
            if(!Job.Task.IsValid()&&(!Job.Data||Job.Data.IsUnique())&&Now-Job.Seen>(Job.Failed?12.:(It.Key()%2?.85:6.)))It.RemoveCurrent();
        }
    }
    if(auto* R=Requests.Find(Key)){
        R->Seen=Now;
        if((R->Failed&&Now>=R->RetryAt)||(R->Data&&Near&&!R->Data->Surface.IsValid()&&R->Data->Diffuse.IsEmpty())){
            R->Data.Reset();Requests.Remove(Key);
        }else return R->Data;
    }
    int32 Active=0,Large=0;
    for(auto& Pair:Requests){
        auto& R=Pair.Value;
        if(R.Task.IsValid())++Active;
        if((Pair.Key&1)&&!R.Failed&&(R.Task.IsValid()||(R.Data&&!R.Data.IsUnique())))++Large;
    }
    if(Active>=(Player?3:2)||(Near&&!Player&&Large>=7))return {};
    const FString File=FPaths::Combine(NRGameModeInternal::WorldDir(),TEXT("living-479/people"),
        FString::Printf(TEXT("%03d.%s"),Id,Near?TEXT("nra"):TEXT("nrl")));
    auto& R=Requests.Add(Key);R.Seen=Now;
    R.Task=Async(EAsyncExecution::ThreadPool,[File,Id,Near](){return Decode(File,Id,Near);});
    return {};
}
static UMaterialInterface* Surface(FNRBodyModel& Model,UProceduralMeshComponent* Target){
    if(Model.Surface.IsValid())return Model.Surface.Get();
    auto* Base=LoadObject<UMaterialInterface>(nullptr,Model.Near?
        TEXT("/Game/NightRelayGenerated/M_NRLiving.M_NRLiving"):TEXT("/Game/NightRelayGenerated/M_NRPortrait.M_NRPortrait"),nullptr,LOAD_NoWarn);
    if(!Model.Near){Model.Surface=Base;return Base;}
    if(Model.Diffuse.IsEmpty())return nullptr;
    static uint64 Published=MAX_uint64;
    if(Published==GFrameCounter)return nullptr;
    Published=GFrameCounter;
    if(!Base)Base=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/NightRelayGenerated/M_Surface.M_Surface"));
    if(!Base)return nullptr;
    auto* MID=UMaterialInstanceDynamic::Create(Base,GetTransientPackage());
    if(!MID)return nullptr;
    auto Map=[](const TArray64<uint8>& Bytes){
        UTexture2D* T=UTexture2D::CreateTransient(2048,1024,PF_B8G8R8A8,NAME_None,Bytes);
        if(T){T->SRGB=true;T->NeverStream=true;T->Filter=TF_Bilinear;T->AddressX=T->AddressY=TA_Clamp;T->UpdateResource();}
        return T;
    };
    auto* Pigment=Map(Model.Diffuse);auto* Detail=Map(Model.Normal);
    if(!Pigment||!Detail)return nullptr;
    MID->SetTextureParameterValue(TEXT("Photo"),Pigment);
    MID->SetScalarParameterValue(TEXT("PhotoWeight"),1.f);
    MID->SetTextureParameterValue(TEXT("DetailMap"),Detail);
    Model.Surface=MID;Model.Diffuse.Empty();Model.Normal.Empty();return MID;
}
static FColor Colour(const FPoint& P,const FNRBodySettings& S){
    static const FLinearColor Skin[]={{1.f,.96f,.89f},{1.f,1.f,1.f},{.85f,.68f,.54f},{.52f,.37f,.28f}};
    static const FLinearColor Hair[]={{1,1,1},{.82f,.48f,.27f},{1,.87f,.53f},{.75f,.81f,.90f},{.72f,.33f,.38f}};
    static const FLinearColor Fabric[]={{1,1,1},{.54f,.61f,.71f},{.99f,.46f,.54f},{1,.83f,.67f},{.4f,.93f,.96f}};
    static const FLinearColor Wardrobe[]={{1,1,1},{.61f,.74f,1},{1,.68f,.52f},{.61f,.87f,.74f}};
    const int32 Tag=P.Normal[3];
    FLinearColor C=Tag==1?Skin[FMath::Clamp(S.Skin,0,3)]:Tag==2?Hair[FMath::Clamp(S.Hair,0,4)]:
        Tag==3?FLinearColor::White:Tag==4?Wardrobe[S.Outfit&3]:S.Uniform?S.Apron:Fabric[FMath::Clamp(S.Fabric,0,4)]*Wardrobe[S.Outfit&3];
    C*=S.Face.Genome.TintFor(Tag>0&&Tag<4?Tag-1:3);
    if(!S.Near)C*=FLinearColor::FromSRGBColor(FColor(P.Tint[0],P.Tint[1],P.Tint[2],255));
    C*=1.f-S.Wet*(Tag==1?.09f:.26f);
    C.A=(Tag==1||Tag==3)?.50f:.04f;
    return C.ToFColor(false);
}
}


struct FNRBodySolve {
    struct FBuffers {TArray<FVector3f> Identity,Stance;};
    TFuture<TSharedPtr<FBuffers>> Running;
    FNRFaceShape Face;
    TSharedPtr<FNRBodyModel> Model;
    static TSharedPtr<FBuffers> Make(const FNRBodyModel& Data,const FNRBodySettings& S,const NRGnm::FTables* Tables){
        auto Result=MakeShared<FBuffers>();
        auto& Identity=Result->Identity;
        auto& Stance=Result->Stance;
        const int32 Count=Data.Points.Num(),Moving=Data.FaceIds.Num();
        Identity.SetNumUninitialized(Count);
        TArray<FVector3f> Shift;
        if(Tables&&Data.Garment){
            bool Edited=false;
            for(int32 I=FNRGenome::Pose;I<FNRGenome::Size;I++)Edited|=S.Face.Genome.X[I]!=0;
            for(int32 I=FNRGenome::Joint;I<FNRGenome::Tint;I++)Edited|=S.Face.Genome.X[I]!=0;
            if(!S.Studio)NRGnm::Fit(*Tables,S.Face.Genome,*Data.Garment,false,Shift);
            if(S.Studio||(Edited&&S.Player))NRGnm::Fit(*Tables,S.Face.Genome,*Data.Garment,true,Stance);
        }
        // Invert each point's actual four-weight bind, not the orientation
        // of a nearby bone. This keeps seams closed at shoulders and cuffs.
        for(int32 J=0;J<Count;J++){
            const auto& P=Data.Points[J];Identity[J]=P.P();
            if(Shift.IsEmpty())continue;
            FVector3f Rows[3]={FVector3f::ZeroVector,FVector3f::ZeroVector,FVector3f::ZeroVector};
            for(int32 K=0;K<4&&P.Weight[K];K++){
                const auto& R=NRGnm::Reference(*Data.Garment,P.Bone[K]);
                for(int32 A=0;A<3;A++)Rows[A]+=FVector3f(R[A][0],R[A][1],R[A][2])*(float(P.Weight[K])/255.f);
            }
            const FVector3f BC=FVector3f::CrossProduct(Rows[1],Rows[2]),CA=FVector3f::CrossProduct(Rows[2],Rows[0]),AB=FVector3f::CrossProduct(Rows[0],Rows[1]);
            const float Det=FVector3f::DotProduct(Rows[0],BC);
            if(FMath::Abs(Det)>1.e-9f)Identity[J]+=(Shift[J].X*BC+Shift[J].Y*CA+Shift[J].Z*AB)/Det;
        }
        for(int32 M=0;M<Moving;M++){
            const int32 J=Data.FaceIds[M];
            FVector3f Offset=FVector3f::ZeroVector;
            for(int32 K=0;K<12;K++)if(S.Face.Value[K])Offset+=Data.Offset(K,M)*(.1f*S.Face.Value[K]);
            Identity[J]+=Offset.GetClampedToMaxSize(1.9f);
        }
        return Result;
    }
    static bool Same(const FNRFaceShape& A,const FNRFaceShape& B){
        return A.Model==B.Model&&!FMemory::Memcmp(A.Value,B.Value,sizeof A.Value)&&
            !FMemory::Memcmp(A.Genome.X,B.Genome.X,FNRGenome::Tint*sizeof(float));
    }
};

void FNRBodyInstance::Prime(int32 Model,bool Near,bool Player){
    bool Pending=false;NRGnm::Tables(Pending);
    NRBody::Acquire(FMath::Clamp(Model,0,FNRFaceShape::Models-1),Near,Player);
}
bool FNRBodyInstance::Update(UProceduralMeshComponent* Target,const FTransform* Pose,const FNRBodySettings& S,float Elapsed){
    using namespace NRBody;
    const int32 Id=FMath::Clamp(S.Face.Model,0,FNRFaceShape::Models-1);
    auto Model=Acquire(Id,S.Near,S.Player);
    UMaterialInterface* Material=Model?Surface(*Model,Target):nullptr;
    if(!Material&&S.Near&&(!Bound||Bound->Model!=Id||!Bound->Near)){
        Model=Acquire(Id,false,S.Player);Material=Model?Surface(*Model,Target):nullptr;
    }
    if(!Model||!Material){
        if(!Bound)return false;
        Model=Bound;Material=Model->Surface.Get();
        if(!Material)return false;
    }
    // Never publish an old fit over a newer edit. A fast drag owns one job,
    // then schedules the latest value only, regardless of the number of input events.
    const bool Reshape=Bound!=Model||!FNRBodySolve::Same(LastFace,S.Face);
    TSharedPtr<FNRBodySolve::FBuffers> Ready;
    if(Solve&&Solve->Running.IsReady()){
        auto Finished=Solve->Running.Get();
        if(Solve->Model==Model&&FNRBodySolve::Same(Solve->Face,S.Face))Ready=MoveTemp(Finished);
        Solve.Reset();
    }
    if(Reshape&&!Ready&&!Solve){
        bool Pending=false;const auto Tables=NRGnm::Tables(Pending);
        if(!Pending||!Model->Garment){
            Solve=MakeShared<FNRBodySolve>();Solve->Face=S.Face;Solve->Model=Model;
            Solve->Running=Async(EAsyncExecution::ThreadPool,[Model,S,Tables]{
                return FNRBodySolve::Make(*Model,S,Tables.Get());
            });
        }
    }
    const bool Waiting=Reshape&&!Ready;
    if(Waiting){
        if(!Bound||S.Studio)return false;
        Model=Bound;Material=Model->Surface.Get();
        if(!Material)return false;
    }
    const bool Changed=Bound!=Model,Rebuild=Changed||S.First!=FirstView;
    auto& Data=*Model;SourceMaterial=Material;FullTexture=Data.Near;
    const int32 Count=Data.Points.Num(),Moving=Data.FaceIds.Num();
    if(Changed){
        Bound=Model;Target->SetMaterial(0,Material);
        V.SetNumUninitialized(Count);N.SetNumUninitialized(Count);Tangents.SetNum(Count);
        Colors.SetNumUninitialized(Count);
    }
    if(Ready){
        Identity=MoveTemp(Ready->Identity);Stance=MoveTemp(Ready->Stance);
        if(Stance.Num()!=Count)IdleMix=0.f;
    }
    const int32 Style=S.Skin+8*S.Hair+64*S.Fabric+512*S.Outfit+2048*int32(S.Uniform)+4096*FMath::RoundToInt(S.Wet*20.f);
    if(Changed||LastStyle!=Style||FMemory::Memcmp(LastFace.Genome.X+FNRGenome::Tint,S.Face.Genome.X+FNRGenome::Tint,12*sizeof(float))){
        LastStyle=Style;FNRBodySettings Active=S;Active.Near=Data.Near;
        for(int32 J=0;J<Count;J++)Colors[J]=Colour(Data.Points[J],Active);
    }
    if(!Waiting)LastFace=S.Face;
    int32 Active[10],Num=0;
    for(int32 K=0;K<10;K++){
        const float Response=K==9?1.f:1.f-FMath::Exp(-FMath::Max(.002f,Elapsed)*(K>=6?20.f:7.7f));
        Blend[K]=FMath::Lerp(Blend[K],S.Emotion[K],Response);
        if(Blend[K]>.004f)Active[Num++]=K;
    }
    NRBody::FFrame Frames[BoneCount];
    for(int32 B=0;B<BoneCount;B++)Frames[B].Set(Data.Local[B],Pose[B]);
    if(S.Studio)IdleMix=1.f;
    else IdleMix=FMath::FInterpConstantTo(IdleMix,S.StandingPose&&!Stance.IsEmpty()?1.f:0.f,Elapsed,3.4f);
    const bool UseStance=IdleMix>0.f&&Stance.Num()==Count&&Data.Garment;
    NRBody::FFrame Ref[BoneCount];
    if(UseStance)for(int32 B=0;B<BoneCount;B++){
        const auto& R=NRGnm::Reference(*Data.Garment,B);
        auto Col=[&](int32 K){return FVector3f(R[0][K],R[1][K],R[2][K]);};
        Ref[B]={Col(0),Col(1),Col(2),Col(3)};
    }
    const int32 Limit=S.First?0:Moving;
    FBox FaceBox(ForceInit),PalmBox(ForceInit),OtherHand(ForceInit);
    int32 M=0;
    for(int32 J=0;J<Count;J++){
        const auto& P=Data.Points[J];
        FVector3f Source=Identity[J];
        if(M<Limit&&Data.FaceIds[M]==J){
            for(int32 L=0;L<Num;L++){
                const int32 K=Active[L];Source+=Data.Offset(K+12,M)*Blend[K];
            }
            M++;
        }
        FVector3f Position=FVector3f::ZeroVector,Normal=FVector3f::ZeroVector,Tangent=FVector3f::ZeroVector;
        const FVector3f N0=P.N(),T0=P.T();
        for(int32 K=0;K<4&&P.Weight[K];K++){
            const auto& X=Frames[P.Bone[K]];const float W=P.Weight[K]*(1.f/255.f);
            Position+=(X.Direction(Source)+X.D)*W;Normal+=X.Direction(N0)*W;Tangent+=X.Direction(T0)*W;
        }
        if(UseStance){
            FVector3f Q=Stance[J],Up=FVector3f::ZeroVector,Side=FVector3f::ZeroVector;
            const FVector3f Initial=S.Studio?Source:P.P()+(Source-Identity[J]);
            for(int32 K=0;K<4&&P.Weight[K];K++){
                const auto& X=Ref[P.Bone[K]];const float W=P.Weight[K]/255.f;
                Q+=(X.Direction(Initial)+X.D)*W;Up+=X.Direction(N0)*W;Side+=X.Direction(T0)*W;
            }
            Q*=FVector3f(S.Width,S.Width,S.Height);
            if(!S.Studio)Q.Z-=S.FloorOffset;
            Position=FMath::Lerp(Position,Q,IdleMix);
            Normal=FMath::Lerp(Normal,Up,IdleMix);Tangent=FMath::Lerp(Tangent,Side,IdleMix);
        }
        // Rocketbox variants have different finger lengths. Curl the distal palm
        // vertices progressively around the handle, leaving the wrist unaltered.
        const int32 Hand=P.Bone[0];
        if((Hand==8||Hand==14)&&S.Curl[Hand==14?1:0]>.001f){
            const FTransform& Palm=Pose[Hand];
            const FVector From=Palm.InverseTransformPosition(FVector(Position));
            if(From.Z>7.3){
                const double D=FMath::Clamp(From.Z-7.3,0.,13.);
                const double Arc=2.38*S.Curl[Hand==14?1:0]*D/10.3;
                const double R=D/FMath::Max(.0001,Arc);
                const FQuat Roll(FVector::RightVector,Arc);
                const FVector Curled=FVector(R*(1.-FMath::Cos(Arc)),From.Y,7.3+R*FMath::Sin(Arc))+Roll.RotateVector(FVector(From.X,0,0));
                const FQuat Rotation=Palm.GetRotation()*Roll*Palm.GetRotation().Inverse();
                Position=FVector3f(Palm.TransformPosition(Curled));
                Normal=FVector3f(Rotation.RotateVector(FVector(Normal)));
                Tangent=FVector3f(Rotation.RotateVector(FVector(Tangent)));
            }
        }
        V[J]=FVector(Position);N[J]=FVector(Normal.GetSafeNormal());
        if(S.Studio){
            if(P.Bone[0]==2&&P.Normal[3]!=2)FaceBox+=V[J];
            if(P.Bone[0]==8)PalmBox+=V[J];
            if(P.Bone[0]==14)OtherHand+=V[J];
        }
        Tangents[J]=FProcMeshTangent(FVector(Tangent.GetSafeNormal()),P.Tangent[3]<0);
    }
    if(S.Studio){
        HeadCenter=FaceBox.IsValid?FaceBox.GetCenter():FVector(4,0,156.*S.Height);
        RightPalm=OtherHand.IsValid?OtherHand.GetCenter():FVector(0,55,88.*S.Height);
        LeftPalm=PalmBox.IsValid?PalmBox.GetCenter():FVector(0,-55,88.*S.Height);
    }
    if(Rebuild){
        FirstView=S.First;
        TArray<int32> Hands;
        if(S.First){
            auto IsArm=[&](int32 J){const int32 B=Data.Points[J].Bone[0];return (B>=6&&B<=8)||B>=12;};
            for(int32 L=0;L<Data.Indices.Num();L+=3){
                const int32* Triangle=Data.Indices.GetData()+L;
                if(IsArm(Triangle[0])&&IsArm(Triangle[1])&&IsArm(Triangle[2]))Hands.Append(Triangle,3);
            }
        }
        Target->CreateMeshSection(0,V,S.First?Hands:Data.Indices,N,Data.UV,Colors,Tangents,false);
    }else Target->UpdateMeshSection(0,V,N,Data.UV,Colors,Tangents);
    return !Waiting&&Data.Model==Id&&Data.Near==S.Near;
}
