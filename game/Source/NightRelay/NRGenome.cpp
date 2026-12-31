#include "NRGenome.h"
#include "Async/Async.h"
#include "NRGameModeInternal.h"
#include "Misc/FileHelper.h"
#include "Misc/Compression.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"

namespace NRGnm {
struct FRange {const TCHAR* Caption;int32 Low,High;};
static const FRange PoseLimits[]={
    {TEXT("体幹のひねり"),-45,45},{TEXT("体幹の傾き"),-25,35},{TEXT("顔の向き"),-60,60},{TEXT("顔の上下"),-35,35},{TEXT("顔の傾き"),-30,30},
    {TEXT("左腕を上げる"),-45,95},{TEXT("左腕を前に"),-35,85},{TEXT("左肘を曲げる"),0,130},{TEXT("左前腕のひねり"),-85,85},
    {TEXT("右腕を上げる"),-45,95},{TEXT("右腕を前に"),-35,85},{TEXT("右肘を曲げる"),0,130},{TEXT("右前腕のひねり"),-85,85},
    {TEXT("左手の握り"),-10,75},{TEXT("右手の握り"),-10,75},{TEXT("左股関節"),-30,75},{TEXT("左膝"),0,115},{TEXT("右股関節"),-30,75},{TEXT("右膝"),0,115},
    {TEXT("首・上下"),-25,25},{TEXT("首・左右"),-35,35},{TEXT("首・傾き"),-20,20},{TEXT("頭・上下"),-30,30},{TEXT("頭・左右"),-45,45},{TEXT("頭・傾き"),-25,25},
    {TEXT("左目・上下"),-25,25},{TEXT("左目・左右"),-35,35},{TEXT("右目・上下"),-25,25},{TEXT("右目・左右"),-35,35}
};
static FString Bone(int32 I){
    static const TCHAR* Core[]={TEXT("骨盤"),TEXT("腰"),TEXT("背中"),TEXT("胸"),TEXT("首"),TEXT("頭"),TEXT("左目"),TEXT("右目")};
    static const TCHAR* Upper[]={TEXT("肩"),TEXT("上腕"),TEXT("肘"),TEXT("手首")};
    static const TCHAR* Fingers[]={TEXT("親指"),TEXT("人差し指"),TEXT("中指"),TEXT("薬指"),TEXT("小指")};
    static const TCHAR* Lower[]={TEXT("股関節"),TEXT("膝"),TEXT("足首"),TEXT("爪先")};
    if(I<8)return Core[I];
    const FString Side=(I<32||(I>=56&&I<60))?TEXT("右"):TEXT("左");
    if(I>=56)return Side+Lower[(I-56)%4];
    const int32 K=(I-8)%24;
    if(K<4)return Side+Upper[K];
    return Side+Fingers[K/4-1]+FString::Printf(TEXT(" %d"),1+K%4);
}
}
float FNRGenome::Min(int32 I){
    if(I==67)return -.5f;
    if(I<Pose)return -3.f;
    if(I<Size)return NRGnm::PoseLimits[I-Pose].Low;
    if(I<Joint)return -25.f;
    if(I<Tint)return -90.f;
    return I<Voice?-.9f:0.f;
}
float FNRGenome::Max(int32 I){
    if(I==67)return 1.5f;
    if(I<Pose)return 3.f;
    if(I<Size)return NRGnm::PoseLimits[I-Pose].High;
    if(I<Joint)return 25.f;
    if(I<Tint)return 90.f;
    return I<Voice?.85f:5.f;
}
FString FNRGenome::Label(int32 I){
    static const TCHAR* Proportion[]={TEXT("背骨の長さ"),TEXT("首の長さ"),TEXT("肩幅"),TEXT("上腕の長さ"),TEXT("前腕の長さ"),TEXT("腰幅"),TEXT("太ももの長さ"),TEXT("すねの長さ")};
    static const TCHAR* Scale[]={TEXT("身長"),TEXT("胴体の太さ"),TEXT("腕の太さ"),TEXT("脚の太さ")};
    auto PC=[I](const TCHAR* Group,int32 Start){return FString::Printf(TEXT("%s %02d"),Group,1+I-Start);};
    if(I<8)return PC(TEXT("骨格 PCA"),0);
    if(I<16)return Proportion[I-8];
    if(I<24)return PC(TEXT("体形 PC"),16);
    if(I<34)return PC(TEXT("顔形 PC"),24);
    if(I<42)return PC(TEXT("手 PC"),34);
    if(I<47)return PC(TEXT("頭部 PC"),42);
    if(I<50)return PC(TEXT("歯 PC"),47);
    if(I<52)return PC(TEXT("眼球 PC"),50);
    if(I<57)return PC(TEXT("左目"),52);
    if(I<62)return PC(TEXT("右目"),57);
    if(I<67)return PC(TEXT("口元"),62);
    if(I==67)return TEXT("舌の基準形");
    if(I<72)return PC(TEXT("舌"),68);
    if(I==72)return TEXT("瞳孔の開き");
    if(I<Size)return NRGnm::PoseLimits[I-Pose].Caption;
    if(I<Joint)return Scale[I-Size];
    if(I<Tint)return NRGnm::Bone((I-Joint)/3)+TEXT("  ")+FString::Chr(TEXT("XYZ")[(I-Joint)%3]);
    if(I<Voice)return FString::Chr(TEXT("赤緑青")[(I-Tint)%3]);
    return TEXT("ボイス");
}
void FNRGenome::Stance(int32 N){
    for(int32 I=Pose;I<Size;I++)X[I]=0.f;
    for(int32 I=Joint;I<Tint;I++)X[I]=0.f;
    if(N==1)X[78]=X[82]=46.f;
    if(N==2||N==3){
        constexpr float Wave[19]={12,0,-14,0,0,74,18,88,35,-24,0,24,0,0,28,8,10,0,0};
        constexpr float Walk[19]={-14,0,10,0,0,-26,32,45,0,-26,-22,28,0,24,24,-18,24,28,34};
        FMemory::Memcpy(X+Pose,N==2?Wave:Walk,sizeof Wave);
    }
}
namespace NRGnm {
static FString Path(const FString& File){
    return FPaths::Combine(NRGameModeInternal::WorldDir(),TEXT("living-479/studio-v1"),File);
}
struct FReader {
    TArray<uint8> Bytes;int32 At=0;
    bool Load(const FString& File,const char* Magic){
        TArray<uint8> Z;uint32 N=0;
        if(!FFileHelper::LoadFileToArray(Z,*File)||Z.Num()<9||Z.Num()>48000000||FMemory::Memcmp(Z.GetData(),Magic,4))return false;
        FMemory::Memcpy(&N,Z.GetData()+4,4);
        if(!N||N>48000000)return false;
        Bytes.SetNumUninitialized(N);At=0;
        return FCompression::UncompressMemory(NAME_Zlib,Bytes.GetData(),N,Z.GetData()+8,Z.Num()-8);
    }
    bool Copy(void* To,int64 Size){
        if(Size<0||Size>Bytes.Num()-At)return false;
        if(Size)FMemory::Memcpy(To,Bytes.GetData()+At,Size);
        At+=int32(Size);return true;
    }
    template<typename T> bool Read(TArray<T>& A,int32 Count){
        if(Count<0||int64(Count)*sizeof(T)>uint64(Bytes.Num()-At))return false;
        A.SetNumUninitialized(Count);return Copy(A.GetData(),Count*sizeof(T));
    }
};
struct FWeights {
    TArray<uint16> Index;
    TArray<uint8> Weight;
    bool Read(FReader& R,int32 Count,int32 Upper){
        if(!R.Read(Index,Count*4)||!R.Read(Weight,Count*4))return false;
        for(uint16 N:Index)if(N>=Upper)return false;
        return true;
    }
    FVector3f Sample(int32 I,const TArray<FVector3f>& Source)const{
        FVector3f D=FVector3f::ZeroVector;int32 Sum=0;
        for(int32 K=4*I;K<4*I+4;K++){D+=Source[Index[K]]*float(Weight[K]);Sum+=Weight[K];}
        return D/float(FMath::Max(1,Sum));
    }
};
struct FBasis {
    TArray<uint16> Id;
    TArray<int16> Delta;
    float Scale=0.f;
    void Add(TArray<FVector3f>& Points,float Factor)const{
        if(!Factor)return;
        const float W=Scale*Factor;
        for(int32 K=0;K<Id.Num();K++)Points[Id[K]]+=W*FVector3f(Delta[K*3],Delta[K*3+1],Delta[K*3+2]);
    }
};
struct FSurface {
    TArray<FVector3f> V,J,JointD;
    TArray<FVector2f> UV;
    TArray<float> Axes,Fraction,Weight;
    TArray<int32> Parent,Control,Driver;
    TArray<uint8> Skin,Tag;
    TArray<uint16> Remap,Tri;
    TArray<FBasis> Basis;
    bool Head=false;
    bool Load(const FString& Folder,bool HeadOnly){
        Head=HeadOnly;
        FReader R;
        int32 Q[7]{};
        if(!R.Load(Folder/(Head?TEXT("head.nrg"):TEXT("body.nrg")),"NRG4")||!R.Copy(Q,sizeof Q))return false;
        const int32 N=Q[0],C=Q[1],D=Q[2],K=Q[3],E=Q[4],U=Q[5],T=Q[6];
        if(N!=(Head?17821:37105)||C!=(Head?4:64)||D!=(Head?4:88)||K!=(Head?10:42)||E!=(Head?21:16)||
            U<1||U>65535||T<3||T>500000||T%3)return false;
        if(!R.Read(V,N)||!R.Read(J,C)||!R.Read(Parent,C)||!R.Read(Axes,C*9)||!R.Read(Control,D)||
            !R.Read(Driver,D)||!R.Read(Fraction,D)||!R.Read(Skin,N*5)||!R.Read(Weight,N*5)||!R.Read(JointD,C*K)||
            !R.Read(Remap,U)||!R.Read(UV,U)||!R.Read(Tag,U)||!R.Read(Tri,T))return false;
        for(int32 I=0;I<C;I++)if(Parent[I]>=I||Parent[I]<(I?0:-1))return false;
        for(int32 I=0;I<D;I++)if(Control[I]<0||Control[I]>=C||Driver[I]<-1||Driver[I]>=C)return false;
        for(int32 I=0;I<Skin.Num();I++)if(Skin[I]>=D&&Weight[I]!=0.f)return false;
        for(uint16 I:Remap)if(I>=N)return false;
        for(uint16 I:Tri)if(I>=U)return false;
        Basis.SetNum(K+E);
        for(auto& A:Basis){
            int32 M=0;
            if(!R.Copy(&M,4)||M<0||M>N||!R.Copy(&A.Scale,4)||!FMath::IsFinite(A.Scale)||!R.Read(A.Id,M)||!R.Read(A.Delta,3*M))return false;
            for(uint16 I:A.Id)if(I>=N)return false;
        }
        return R.At==R.Bytes.Num();
    }
};
struct FTables {
    FSurface Body,Head;
    TArray<uint16> Bridge;
    FWeights Links;
    bool Load(const FString& Folder){
        if(!Body.Load(Folder,false)||!Head.Load(Folder,true))return false;
        FReader R;int32 N=0;
        if(!R.Load(Folder/TEXT("bridge.nrg"),"NRG5")||!R.Copy(&N,4)||N<0||N>Body.V.Num()||
            !R.Read(Bridge,N)||!Links.Read(R,N,Head.V.Num()))return false;
        for(uint16 I:Bridge)if(I>=Body.V.Num())return false;
        return true;
    }
};
TSharedPtr<const FTables> Tables(bool& Pending){
    check(IsInGameThread());
    static TSharedPtr<const FTables> Cached;
    static TFuture<TSharedPtr<FTables>> Job;
    static double RetryAt=0;
    if(Job.IsValid()&&Job.IsReady()){
        Cached=Job.Get();Job=TFuture<TSharedPtr<FTables>>{};
        if(!Cached)RetryAt=FPlatformTime::Seconds()+30.;
    }
    if(!Job.IsValid()&&!Cached&&FPlatformTime::Seconds()>RetryAt){
        const FString Folder=Path(TEXT(""));
        Job=Async(EAsyncExecution::ThreadPool,[Folder]{
            auto Data=MakeShared<FTables>();
            if(!Data->Load(Folder))return TSharedPtr<FTables>{};
            return TSharedPtr<FTables>(Data);
        });
    }
    Pending=Job.IsValid();return Cached;
}
}
struct FNRGarmentBinding {
    NRGnm::FMatrix34 Rest[15];
    NRGnm::FWeights Suit,Face;
    TArray<uint16> Mask;
};
namespace NRGnm {
TSharedPtr<FNRGarmentBinding> ReadBinding(const FString& Folder,int32 Model,bool Detailed,int32 Count){
    FReader R;int32 Q[2]{};
    const FString File=Folder/FString::Printf(TEXT("%03d.%s"),Model,Detailed?TEXT("nrag"):TEXT("nrlg"));
    if(!R.Load(File,"NRB4")||!R.Copy(Q,sizeof Q)||Q[0]!=Count||Q[1]<0||Q[1]>Count)return {};
    auto B=MakeShared<FNRGarmentBinding>();
    if(!R.Copy(B->Rest,sizeof B->Rest)||!B->Suit.Read(R,Count,37105)||!R.Read(B->Mask,Q[1])||!B->Face.Read(R,Q[1],17821))return {};
    for(uint16 I:B->Mask)if(I>=Count)return {};
    return B;
}
const FMatrix34& Reference(const FNRGarmentBinding& Map,int32 Index){return Map.Rest[Index];}
static FVector3f World(const FVector3f& P){return {P.Z,-P.X,P.Y};}
static constexpr int32 SharedExpr[]={0,1,2,3,5,6,7,8,10,11,12,13,14,15,16,20};
static FVector3f Extra(const float* X,int32 I){
    if(I==0)return {X[92],X[93],X[94]};
    if(I==1)return {X[95],X[96],X[97]};
    return I==2?FVector3f(X[98],X[99],0):FVector3f(X[100],X[101],0);
}
static void Articulate(const float* X,FVector3f* Local){
    for(int32 I=0;I<64;I++){
        const float* P=X+FNRGenome::Joint+3*I;
        Local[I]={P[0],P[1],P[2]};
    }
    for(int32 I=1;I<=3;I++){
        const float W=I==3?.30f:.35f;
        Local[I].Z+=X[73]*W;Local[I].Y+=X[74]*W;
    }
    Local[4]+=FVector3f(.35f*X[77],.35f*X[76],.4f*X[75]);
    Local[5]+=FVector3f(.65f*X[77],.65f*X[76],.6f*X[75]);
    for(int32 S=0;S<2;S++){
        const int32 A=S?9:33,L=S?56:60,Base=78+S*4;
        Local[A-1].X-=.15f*X[Base];Local[A].X-=.85f*X[Base];
        Local[A].Y+=X[Base+1];Local[A+1].Y+=X[Base+2];Local[A+2].Z+=X[Base+3];
        for(int32 F=0;F<4;F++)for(int32 K=0;K<3;K++)Local[A+7+4*F+K].Y+=X[86+S];
        Local[L].Y-=X[88+2*S];Local[L+1].Y+=X[89+2*S];
    }
}
// Reshape around the actual bone segment. Do this before LBS, so elbows
// and clothing follow the same changes as the limbs.
static FVector3f SizeDelta(const FSurface& M,const FVector3f& V,int32 I,const TArray<FVector3f>& J,const float* X){
    FVector3f D=FVector3f::ZeroVector;
    for(int32 A=5*I;A<5*I+5;A++){
        if(M.Weight[A]<=0.f)continue;
        int32 C=M.Control[M.Skin[A]],Group=0;
        if(C<=3){Group=103;C=FMath::Min(2,C);}
        else if(C==9||C==10||C==33||C==34)Group=104;
        else if(C==56||C==57||C==60||C==61)Group=105;
        if(!Group||X[Group]==0)continue;
        const FVector3f Axis=(J[C+1]-J[C]).GetSafeNormal(),Arm=V-J[C];
        D+=(Arm-Axis*FVector3f::DotProduct(Axis,Arm))*(X[Group]*.01f*M.Weight[A]);
    }
    return D;
}
struct FSolved {
    TArray<FVector3f> Points;
    FVector3f Pivot[64];
    FQuat4f Q[64];
    void Evaluate(const FSurface& M,const FNRGenome& Shape,bool Pose,bool ExtrasOnly=false){
        const float* X=Shape.X;
        const int32 K=M.Head?10:42,C=M.J.Num();
        TArray<FVector3f> J=M.J;
        Points=M.V;
        for(int32 I=0;I<K;I++){
            const float Value=X[I+(M.Head?42:0)];
            if(Value==0.f)continue;
            M.Basis[I].Add(Points,Value);
            for(int32 L=0;L<C;L++)J[L]+=Value*M.JointD[I*C+L];
        }
        for(int32 I=0;I<M.Basis.Num()-K;I++){
            if(ExtrasOnly&&I!=4&&I!=9&&(I<17||I>19))continue;
            M.Basis[I+K].Add(Points,X[52+(M.Head?I:SharedExpr[I])]);
        }
        FVector3f Local[64];
        for(auto& A:Local)A=FVector3f::ZeroVector;
        if(!M.Head&&Pose)Articulate(X,Local);
        FQuat4f R[64],Rig[88];
        FVector3f Offset[88];
        for(int32 I=0;I<C;I++){
            const auto& H=Local[I];const float* B=M.Axes.GetData()+9*I;
            FVector3f A(B[0]*H.X+B[1]*H.Y+B[2]*H.Z,B[3]*H.X+B[4]*H.Y+B[5]*H.Z,B[6]*H.X+B[7]*H.Y+B[8]*H.Z);
            const int32 HeadIndex=M.Head?I:I-4;
            if(HeadIndex>=0&&HeadIndex<4&&(Pose||HeadIndex>1))A+=Extra(X,HeadIndex);
            const float Angle=A.Size();
            R[I]=Angle>.0001f?FQuat4f(A/Angle,FMath::DegreesToRadians(Angle)):FQuat4f::Identity;
            const int32 P=M.Parent[I];
            Q[I]=I?Q[P]*R[I]:R[I];
            Pivot[I]=I?Pivot[P]+Q[P].RotateVector(J[I]-J[P]):J[0];
        }
        for(int32 I=0;I<M.Control.Num();I++){
            const int32 B=M.Control[I],D=M.Driver[I];Rig[I]=Q[B];
            if(D>=0){
                const float* H=M.Axes.GetData()+9*B;
                const FVector3f Axis(H[2],H[5],H[8]);
                const float Projection=R[D].X*Axis.X+R[D].Y*Axis.Y+R[D].Z*Axis.Z;
                const float Angle=2.f*FMath::Atan2(Projection,R[D].W)*(M.Fraction[I]-(D==B?1.f:0.f));
                Rig[I]=Rig[I]*FQuat4f(Axis,Angle);
            }
            Offset[I]=Pivot[B]-Rig[I].RotateVector(J[B]);
        }
        const bool Resize=!M.Head&&(X[103]!=0||X[104]!=0||X[105]!=0);
        for(int32 I=0;I<Points.Num();I++){
            FVector3f Bind=Points[I];
            if(Resize)Bind+=SizeDelta(M,Bind,I,J,X);
            FVector3f V=FVector3f::ZeroVector;
            for(int32 A=I*5;A<I*5+5;A++)if(M.Weight[A]>0.f){
                const int32 D=M.Skin[A];
                V+=M.Weight[A]*(Rig[D].RotateVector(Bind)+Offset[D]);
            }
            Points[I]=V;
        }
    }
};
static void ExtraHead(const FTables& Data,const FNRGenome& Shape,const FSolved& Body,TArray<FVector3f>& Out,bool Pose){
    bool Used=false;
    for(int32 I=42;I<52;I++)Used|=Shape.X[I]!=0;
    for(int32 I:{56,61,69,70,71})Used|=Shape.X[I]!=0;
    if(!Used)return;
    // Evaluate only the independent Head displacement. The shared 16
    // expressions, articulation and ocular rotation already exist in Body.
    FNRGenome Head=Shape;
    for(int32 I=92;I<102;I++)Head.X[I]=0;
    FSolved Face;Face.Evaluate(Data.Head,Head,false,true);
    Out=MoveTemp(Face.Points);
    for(int32 I=0;I<Out.Num();I++)Out[I]=Body.Q[5].RotateVector(Out[I]-Data.Head.V[I]);
}
static float Ground(const TArray<FVector3f>& V){
    float Lowest=MAX_flt;
    for(const auto& P:V)Lowest=FMath::Min(Lowest,P.Y);
    return Lowest;
}
void Fit(const FTables& Source,const FNRGenome& Shape,const FNRGarmentBinding& Map,bool Studio,TArray<FVector3f>& D){
    const FTables* Data=&Source;
    FSolved Body;Body.Evaluate(Data->Body,Shape,Studio);
    TArray<FVector3f> Extras;
    ExtraHead(*Data,Shape,Body,Extras,Studio);
    const float Lift=Ground(Data->Body.V)-Ground(Body.Points);
    for(int32 I=0;I<Body.Points.Num();I++){
        auto& V=Body.Points[I];V.Y+=Lift;V=World(V-Data->Body.V[I]);
    }
    D.SetNumUninitialized(Map.Suit.Index.Num()/4);
    for(int32 I=0;I<D.Num();I++)D[I]=Map.Suit.Sample(I,Body.Points);
    if(!Extras.IsEmpty())for(int32 I=0;I<Map.Mask.Num();I++)D[Map.Mask[I]]+=World(Map.Face.Sample(I,Extras));
}
static UTexture2D* Texture(const TCHAR* Name,bool AtlasImage){
    static TWeakObjectPtr<UTexture2D> Cached[3];
    const int32 Key=AtlasImage?0:FCString::Strcmp(Name,TEXT("head.weave"))==0?1:2;
    if(Cached[Key].IsValid())return Cached[Key].Get();
    FReader R;const int32 W=AtlasImage?1728:2048,H=AtlasImage?1800:2048;
    if(!R.Load(Path(Name),AtlasImage?"NRA4":"NRG6")||R.Bytes.Num()!=W*H*(AtlasImage?4:1))return nullptr;
    TArray64<uint8> B;B.SetNumUninitialized(W*H*4);
    if(AtlasImage)FMemory::Memcpy(B.GetData(),R.Bytes.GetData(),B.Num());
    else for(int32 I=0;I<W*H;I++){
        const uint8 Y=R.Bytes[I];
        B[4*I+2]=B[4*I+1]=B[4*I]=Y;B[4*I+3]=255;
    }
    auto* T=UTexture2D::CreateTransient(W,H,PF_B8G8R8A8,NAME_None,B);
    if(T){
        T->NeverStream=true;T->SRGB=true;T->Filter=TF_Bilinear;
        T->AddressX=T->AddressY=TA_Clamp;T->UpdateResource();Cached[Key]=T;
    }
    return T;
}
UTexture2D* Atlas(){return Texture(TEXT("people.atlas"),true);}
UMaterialInterface* StudioMaterial(UObject* Owner,UMaterialInterface* Skin,int32 Drawing,bool XRay,UTexture2D* Grid){
    const TCHAR* Id=Drawing==2?TEXT("M_NRStudioWire"):XRay?TEXT("M_NRStudioGlass"):TEXT("M_NRStudio");
    auto* Parent=LoadObject<UMaterialInterface>(nullptr,*FString::Printf(TEXT("/Game/NightRelayGenerated/%s.%s"),Id,Id),nullptr,LOAD_NoWarn);
    if(!Parent)return Skin;
    auto* MID=UMaterialInstanceDynamic::Create(Parent,Owner);
    if(!MID)return Skin;
    UTexture* Photo=Grid;
    if(Skin)Skin->GetTextureParameterValue(FMaterialParameterInfo(TEXT("Photo")),Photo);
    if(Photo)MID->SetTextureParameterValue(TEXT("Photo"),Photo);
    MID->SetScalarParameterValue(TEXT("StudioMode"),Skin?1.f:Grid?2.f:0.f);
    return MID;
}
bool Present(UProceduralMeshComponent* Model,const FNRGenome& Shape,bool HeadOnly,int32 Drawing,int32 Shell,
        FVector& Target,int32 Focus,double Height,double Width){
    bool Pending=false;const auto Data=Tables(Pending);
    if(!Data||!Model)return false;
    const auto& M=HeadOnly?Data->Head:Data->Body;
    FSolved Result;
    Result.Evaluate(M,Shape,true);
    if(!HeadOnly){
        TArray<FVector3f> Extras;
        ExtraHead(*Data,Shape,Result,Extras,true);
        if(!Extras.IsEmpty())for(int32 K=0;K<Data->Bridge.Num();K++)Result.Points[Data->Bridge[K]]+=Data->Links.Sample(K,Extras);
    }
    const FVector Size=HeadOnly?FVector(1):FVector(Width,Width,Height*(1.+.01*Shape.X[102]));
    const int32 EyeJoint=HeadOnly?2:6;
    const FVector Eyes=FVector(World((Result.Pivot[EyeJoint]+Result.Pivot[EyeJoint+1])*.5f))*Size;
    if(HeadOnly)Target=Eyes+FVector(-4.,0.,-5.5);
    else if(Focus==1)Target=Eyes+FVector(-4.,0.,-3.);
    else if(Focus>=2)Target=FVector(World(Result.Pivot[Focus==2?44:20]))*Size;
    else Target=FVector(World(Result.Pivot[0]))*Size;
    TArray<FVector> V,N;
    TArray<FVector2D> Tex;
    TArray<FColor> Col;
    TArray<int32> Tris;
    TArray<FVector3f> Smooth;
    TArray<FProcMeshTangent> Tangent;
    const int32 U=M.Remap.Num();
    Smooth.SetNumZeroed(M.V.Num());V.Reserve(U);Tex.Reserve(U);N.Reserve(U);Col.Reserve(U);Tris.Reserve(M.Tri.Num());
    static const FLinearColor Dyes[]={{.19f,.62f,.97f},{.89f,.96f,1},{.1f,.42f,.62f},{.014f,.027f,.061f},{.94f,.94f,.93f},{.82f,.25f,.32f},{.93f,.33f,.47f}};
    for(int32 I=0;I<U;I++){
        V.Add(FVector(World(Result.Points[M.Remap[I]]))*Size);
        const int32 Part=FMath::Min(6,int32(M.Tag[I]));
        FLinearColor Color=Dyes[Part];if(Part==2)Color*=Shape.TintFor(2);
        Color.A=Part==0?.23f:1.f;
        Col.Add(Color.ToFColor(false));
        Tex.Emplace(M.UV[I].X,1.f-M.UV[I].Y);
    }
    for(int32 I=0;I<M.Tri.Num();I+=3){
        const int32 A=M.Tri[I],B=M.Tri[I+1],C=M.Tri[I+2];
        if(Shell==2&&!M.Tag[A]&&(V[A].Y+V[B].Y+V[C].Y)/3.>Target.Y)continue;
        const FVector3f Face(FVector::CrossProduct(V[C]-V[A],V[B]-V[A]));
        for(int32 P:{A,B,C}){Smooth[M.Remap[P]]+=Face;Tris.Add(P);}
    }
    for(uint16 P:M.Remap)N.Add(FVector(Smooth[P].GetSafeNormal()));
    auto* Grid=Drawing==1?Texture(HeadOnly?TEXT("head.weave"):TEXT("body.weave"),false):nullptr;
    auto* Surface=StudioMaterial(Model,nullptr,Drawing,Shell==1,Grid);
    if(!Surface)return false;
    Model->SetMaterial(0,Surface);
    Model->CreateMeshSection(0,V,Tris,N,Tex,Col,Tangent,false);
    return true;
}
}
#include "NRAudio.h"
UAudioComponent* NRGnm::VoiceSample(AActor* Speaker,int32 Voice,bool Preview){
    if(!Speaker||NRAudio::MasterVolume()<.001f)return nullptr;
    constexpr int32 Rate=24000;
    const float Base[]={111.f,137.f,169.f,193.f,213.f,242.f};
    const float Resonance[]={.87f,.95f,.92f,1.09f,1.04f,1.17f};
    const int32 Id=FMath::Clamp(Voice,0,5);
    TArray<int16> Wave;
    const float Length=Preview?.61f:.29f;
    Wave.SetNumUninitialized(int32(Rate*Length));
    float Phase=0.f;
    // A breathy onset followed by two open vowels, modelled with damped resonators.
    float Y[3]{},Prev[3]{};
    FRandomStream Noise(184+Voice);
    for(int32 I=0;I<Wave.Num();I++){
        const float T=float(I)/Rate,F=T/Length;
        const float Blend=FMath::SmoothStep(.29f,.72f,F);
        const float Pitch=Base[Id]*(1.09f-.14f*F+.085f*FMath::Sin(9.f*F));
        Phase=FMath::Frac(Phase+Pitch/Rate);
        const float Pulse=(Phase<.37f?FMath::Sin(PI*Phase/.37f):0.f)-.235f+Noise.FRandRange(-.023f,.023f);
        const float Formant[]={740.f-310.f*Blend,1220.f+1000.f*Blend,2600.f+210.f*Blend};
        float Sum=0.f;
        for(int32 K=0;K<3;K++){
            const float R=.985f-.005f*K;
            const float Value=Pulse+2.f*R*FMath::Cos(2.f*PI*Resonance[Id]*Formant[K]/Rate)*Y[K]-R*R*Prev[K];
            Prev[K]=Y[K];Y[K]=Value;Sum+=Value*(.014f+.002f*K);
        }
        const float Gain=FMath::SmoothStep(0.f,.065f,F)*(1.f-FMath::SmoothStep(.71f,1.f,F))*(1.f-.44f*FMath::Exp(-FMath::Square(14.f*(F-.41f))));
        Wave[I]=int16(22000.f*Gain*FMath::Clamp(Sum,-1.f,1.f));
    }
    auto* Audio=NewObject<USoundWaveProcedural>();
    Audio->NumChannels=1;Audio->SetSampleRate(Rate);Audio->Duration=Length;
    Audio->QueueAudio(reinterpret_cast<const uint8*>(Wave.GetData()),Wave.Num()*sizeof(int16));
    const float Gain=NRAudio::MasterVolume()*(Preview?.76f:.37f);
    auto* C=Preview?UGameplayStatics::SpawnSound2D(Speaker,Audio,Gain):
        UGameplayStatics::SpawnSoundAtLocation(Speaker,Audio,Speaker->GetActorLocation(),FRotator::ZeroRotator,Gain);
    if(C)C->StopDelayed(Length+.04f);
    return C;
}
