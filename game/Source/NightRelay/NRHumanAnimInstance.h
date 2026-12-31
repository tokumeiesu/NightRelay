#pragma once
#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "BoneIndices.h"
#include "NRHumanAnimInstance.generated.h"

struct FPoseContext;

UENUM()
enum class ENRHumanBone : uint8 {
    Hips = 0,
    Spine,
    Spine1,
    Spine2,
    Neck,
    Head,
    LeftShoulder,
    LeftArm,
    LeftForeArm,
    RightShoulder,
    RightArm,
    RightForeArm,
    LeftUpLeg,
    LeftLeg,
    LeftFoot,
    LeftToeBase,
    RightUpLeg,
    RightLeg,
    RightFoot,
    RightToeBase,
    Count
};

enum class ENRLocomotionState : uint8 {
    Idle = 0,
    Walk,
    StartRun,
    Run,
    Stop
};

struct FNRHumanAnimInstanceProxy : public FAnimInstanceProxy {
    FNRHumanAnimInstanceProxy() = default;
    explicit FNRHumanAnimInstanceProxy(UAnimInstance* Instance) : FAnimInstanceProxy(Instance) {}

    virtual void PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds) override;
    virtual bool Evaluate(FPoseContext& Output) override;

private:
    static constexpr int32 NumTracked = static_cast<int32>(ENRHumanBone::Count);
    uint16 CachedSerial = 0;
    int32 CachedBoneCount = -1;
    bool bValidRig = false;
    FCompactPoseBoneIndex TrackedIdx[NumTracked];
    FCompactPoseBoneIndex LeftHandIdx = FCompactPoseBoneIndex(INDEX_NONE);
    FCompactPoseBoneIndex RightHandIdx = FCompactPoseBoneIndex(INDEX_NONE);
    TArray<FCompactPoseBoneIndex> OrderedBones;
    TArray<FCompactPoseBoneIndex> ParentCompact;
    TArray<FQuat> RefLocalRot;
    TArray<FQuat> RefCSRot;
    TArray<FVector> RefCSPos;
    FVector BasisU = FVector::UpVector;
    FVector BasisR = FVector::RightVector;
    FVector BasisF = FVector::ForwardVector;
    FQuat RestBasisQ = FQuat::Identity;
    FVector RefLimbDir[NumTracked];
    uint8 BoneMaskFlag[NumTracked];
    double ArmAngleLeft = 0.7;
    double ArmAngleRight = 0.7;
    FVector ArmLatLeft = FVector::ZeroVector;
    FVector ArmLatRight = FVector::ZeroVector;
    FVector ArmLatRefLeft = FVector::ZeroVector;
    FVector ArmLatRefRight = FVector::ZeroVector;

    // Copied game-thread parameters (thread-safe read in Evaluate).
    float Speed = 0.f;
    float WalkPhase = 0.f;
    float MocapCyclePhase = 0.f;
    float StartRunPhase = 0.f;
    float StopPhase = 0.f;
    float IdleTime = 0.f;
    float WalkWeight = 0.f;
    float RunWeight = 0.f;
    float MocapStartWeight = 0.f;
    float MocapStopWeight = 0.f;
    float MocapWeight = 0.f;
    float AirWeight = 0.f;
    float AimWeight = 0.f;
    float SwimWeight = 0.f;
    float AgeHunch = 0.f;
    float ShoulderOffsetCm = 0.f; // +male/broad, -female/narrow
    float HipOffsetCm = 0.f;      // +female/curvy, -male/narrow
    float HeadScale = 1.f;
    float HandFootScale = 1.f;
    float ComponentScale = 100.f;
    bool bReady = false;

    bool RebuildCache(const FBoneContainer& BoneContainer);
};

// Pure C++ Mixamo/Kara animation instance driven by RGBMoCap ExMR baked clips
// (Walk, Run, StartRun, Stop in NRMocapLocomotion.h) with procedural Idle,
// Jump/Fall, Swim, Aim upper-body overlay, age posture, and shear-free
// sex/build silhouette proportions directly in component space.
UCLASS()
class NIGHTRELAY_API UNRHumanAnimInstance : public UAnimInstance {
    GENERATED_BODY()
public:
    float Speed = 0.f;
    float WalkPhase = 0.f;
    float MocapCyclePhase = 0.f;
    float StartRunPhase = 0.f;
    float StopPhase = 0.f;
    float IdleTime = 0.f;
    float WalkWeight = 0.f;
    float RunWeight = 0.f;
    float MocapStartWeight = 0.f;
    float MocapStopWeight = 0.f;
    float MocapWeight = 0.f;
    float AirWeight = 0.f;
    float AimWeight = 0.f;
    float SwimWeight = 0.f;
    float AgeHunch = 0.f;
    float ShoulderOffsetCm = 0.f;
    float HipOffsetCm = 0.f;
    float HeadScale = 1.f;
    float HandFootScale = 1.f;
    float ComponentScale = 100.f;
    ENRLocomotionState LocState = ENRLocomotionState::Idle;
    float PrevSpeed = 0.f;
    float PeakRecentSpeed = 0.f;
    bool bPrevSprinting = false;
    bool bReady = false;

    void UpdateLocomotion(float DeltaSeconds, float GroundSpeed, bool bGrounded, bool bSwimming,
                          bool bAiming, bool bSprinting, float InComponentScale,
                          int32 SexPreset, int32 BuildPreset, int32 AgePreset);

protected:
    virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override {
        return new FNRHumanAnimInstanceProxy(this);
    }
    virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy) override {
        delete InProxy;
    }
};
