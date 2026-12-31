#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "NRAvatar.h"
#include "NRLookStage.generated.h"

class USceneCaptureComponent2D;
class UTextureRenderTarget2D;

struct FNRLook {
    FNRFaceShape Face;
    int32 Outfit=0,Height=2,Build=2,Skin=1,Hair=0,Cloth=0;
    int32 Category=0,Turn=0,Mood=0;
    int32 Focus=0,Mode=0,Drawing=0,Shell=0;
    float Zoom=1.f,Pan=0.f,Pitch=0.f;
    bool Portrait=false;
    void Frame(int32 Part){Focus=Part;Portrait=Part==1;Pan=Pitch=0.f;Zoom=1.f;}
    void ResetView(){Turn=-12;Frame(Mode==2?1:Focus);}
    void Change(int32 Row,int32 Direction);
    FString Title(int32 Row)const;
    FString Label(int32 Row)const;
    void Open(int32 Slot);
    bool Save(int32 Slot)const;
    void Apply(class ANRCharacter* Who)const;
};

// Dedicated preview figure. Unsaved changes never touch a pawn or its collision.
UCLASS(Transient,NotPlaceable)
class NIGHTRELAY_API ANRLookStage : public AActor {
    GENERATED_BODY()
public:
    ANRLookStage();
    void Present(const FNRLook& Look);
    virtual void Tick(float Delta)override;
    UTextureRenderTarget2D* Image()const{return Target;}
    bool Ready()const{return bPresented;}
    UTexture2D* Choices()const{return CastSheet;}
    void Speak(int32 Voice);
private:
    UPROPERTY() TObjectPtr<UTextureRenderTarget2D> Target;
    UPROPERTY() TObjectPtr<USceneCaptureComponent2D> Lens;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> Person;
    UPROPERTY() TObjectPtr<UTexture2D> CastSheet;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> Cyclorama;
    UPROPERTY() TObjectPtr<class UAudioComponent> Vocal;
    UPROPERTY() TObjectPtr<UMaterialInterface> StudioSkin;
    UPROPERTY() TObjectPtr<UMaterialInterface> LastSource;
    FVector LastCenter=FVector::ZeroVector;
    bool bGeometryDirty=true;
    FNRBodyInstance Body;
    int32 LastMode=-1;
    bool LastDetail=false;
    FNRLook Style;
    bool bPresented=false,bPending=true;
    double Next=0.;
};
