#pragma once
#include "CoreMinimal.h"

class UTexture2D;
class UAudioComponent;
class AActor;
class UProceduralMeshComponent;
class UMaterialInterface;
struct FNRGarmentBinding;

// The first 42 parameters are the published interactive GNM Body shape basis.
// 42..51 are the separate Head identity basis. Shared expressions have ONE
// value regardless of which view was used to edit them.
struct FNRGenome {
    enum : int32 { Body=0,Head=42,Expr=52,Pose=73,HeadPose=92,Size=102,Joint=106,
        Tint=Joint+3*64,Voice=Tint+12,Count=Voice+1 };
    float X[Count]{};
    static float Min(int32 I);
    static float Max(int32 I);
    static FString Label(int32 I);
    float Get(int32 I)const{return X[I];}
    void Put(int32 I,float V){
        if(I>=0&&I<Count)X[I]=FMath::IsFinite(V)?FMath::Clamp(V,Min(I),Max(I)):0.f;
    }
    void Stance(int32 N);
    bool operator!=(const FNRGenome& B)const{return FMemory::Memcmp(X,B.X,sizeof X)!=0;}
    FLinearColor TintFor(int32 T)const{
        const float* A=X+Tint+3*T;
        return {1.f+A[0],1.f+A[1],1.f+A[2],1.f};
    }
};
namespace NRGnm {
    using FMatrix34=float[3][4];
    TSharedPtr<FNRGarmentBinding> ReadBinding(const FString& Folder,int32 Model,bool Detailed,int32 Count);
    struct FTables;
    // Only requested on the game thread. Workers retain immutable buffers.
    TSharedPtr<const FTables> Tables(bool& Pending);
    void Fit(const FTables& Source,const FNRGenome& Shape,const FNRGarmentBinding& Map,bool Studio,TArray<FVector3f>& Displacement);
    const FMatrix34& Reference(const FNRGarmentBinding& Map,int32 Index);
    UTexture2D* Atlas();
    UAudioComponent* VoiceSample(AActor* Speaker,int32 Voice,bool Preview);
    UMaterialInterface* StudioMaterial(UObject* Owner,UMaterialInterface* Skin,int32 Drawing,bool XRay,UTexture2D* Grid=nullptr);
    // Native GNM preview. Drawing = smooth / edge flow / wire. Shell = solid / see-through / section.
    bool Present(UProceduralMeshComponent* Model,const FNRGenome& Shape,bool HeadOnly,int32 Drawing,int32 Shell,
        FVector& Target,int32 Focus,double Height,double Width);
}
