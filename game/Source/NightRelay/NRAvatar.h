#pragma once
#include "CoreMinimal.h"
#include "NRGenome.h"
#include "ProceduralMeshComponent.h"

class UProceduralMeshComponent;
class UMaterialInterface;
struct FNRBodyModel;
struct FNRBodySolve;

// Model IDs are stable order in living-479/people/cast.txt. One shape is
// persisted per slot. Expression envelopes are intentionally transient.
struct FNRFaceShape {
    static constexpr int32 Channels=12;
    static constexpr int32 Models=111;
    int32 Model=0;
    FNRGenome Genome;
    int32 Value[Channels]{};
    static FNRFaceShape Citizen(uint32 Seed,bool Police,bool Shop){
        FRandomStream R(int32(Seed&0x7fffffffu));
        FNRFaceShape F;
        F.Model=Police?R.RandRange(94,101):Shop?(Seed%5==0?51:R.RandRange(40,50)):
            (Seed%16==0?R.RandRange(104,109):Seed%19==0?R.RandRange(52,61):R.RandRange(0,50));
        for(int32 I=0;I<Channels;I++)F.Value[I]=R.RandRange(-6,6);
        for(int32 I=0;I<52;I++)F.Genome.X[I]=R.FRandRange(-1.f,1.f)*(I<16?.27f:.65f);
        F.Genome.X[FNRGenome::Voice]=R.RandRange(0,5);
        for(int32 I=103;I<106;I++)F.Genome.X[I]=R.FRandRange(-9.f,11.f);
        return F;
    }
};
struct FNRBodySettings {
    FNRFaceShape Face;
    float Height=1.f,Width=1.f,Wet=0.f,FloorOffset=89.f;
    int32 Skin=1,Hair=0,Fabric=0,Outfit=0;
    bool Near=false,Player=false,First=false,Uniform=false,Studio=false,StandingPose=false;
    FLinearColor Apron=FLinearColor::White;
    float Curl[2]{};
    float Emotion[10]{}; // smile, worry, surprise, focus, anger, exertion, A/O/E, blink
};
struct FNRBodyInstance {
    TSharedPtr<FNRBodyModel> Bound;
    TSharedPtr<FNRBodySolve> Solve;
    TWeakObjectPtr<UMaterialInterface> SourceMaterial;
    bool FullTexture=false;
    TArray<FVector> V,N;
    TArray<FProcMeshTangent> Tangents;
    TArray<FColor> Colors;
    TArray<FVector3f> Identity,Stance;
    float IdleMix=0.f;
    FVector HeadCenter=FVector::ZeroVector,LeftPalm=FVector::ZeroVector,RightPalm=FVector::ZeroVector;
    float Blend[10]{};
    FNRFaceShape LastFace;
    int32 LastStyle=INDEX_NONE;
    bool FirstView=false;
    bool Update(UProceduralMeshComponent* Target,const FTransform* Pose,const FNRBodySettings& Settings,float Elapsed);
    static void Prime(int32 Model,bool Near,bool Player);
};
