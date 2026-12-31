#include "NRHumanAnimInstance.h"
#include "NRMocapLocomotion.h"
#include "Animation/AnimNodeBase.h"
#include "BoneContainer.h"
#include "BonePose.h"
#include "ReferenceSkeleton.h"

namespace {

int32 FindTrackedBoneIndex(const FReferenceSkeleton& RefSkel, const TCHAR* Token) {
    const int32 Num = RefSkel.GetNum();
    for (int32 I = 0; I < Num; ++I) {
        const FString Name = RefSkel.GetBoneName(I).ToString().ToLower();
        // Match mixamorig_Token_XX or mixamorig:Token or bare Token.
        const int32 Pos = Name.Find(Token);
        if (Pos == INDEX_NONE) continue;
        // Avoid matching "LeftUpLeg" when searching "LeftLeg", or "Hand" inside "LeftHandThumb".
        const int32 After = Pos + FCString::Strlen(Token);
        const bool bWordStart = (Pos == 0) || Name[Pos - 1] == TEXT('_') || Name[Pos - 1] == TEXT(':');
        const bool bWordEnd = (After >= Name.Len()) || Name[After] == TEXT('_') || FChar::IsDigit(Name[After]);
        if (bWordStart && bWordEnd) return I;
    }
    return INDEX_NONE;
}

FVector DirVec(const FVector& A, const FVector& B, double AngRad) {
    return (A * FMath::Cos(AngRad) + B * FMath::Sin(AngRad)).GetSafeNormal();
}

FQuat SwingBetween(const FVector& A, const FVector& B) {
    if (A.IsNearlyZero() || B.IsNearlyZero()) return FQuat::Identity;
    return FQuat::FindBetweenNormals(A.GetSafeNormal(), B.GetSafeNormal());
}

void BlendMocapFrame(const NRMocapLocomotion::FFrame& Base,
                     const NRMocapLocomotion::FFrame& Over,
                     float Alpha,
                     NRMocapLocomotion::FFrame& Out) {
    if (Alpha <= 0.0001f) {
        Out = Base;
        return;
    }
    if (Alpha >= 0.9999f) {
        Out = Over;
        return;
    }
    Out.BobCm = FMath::Lerp(Base.BobCm, Over.BobCm, Alpha);
    for (int32 K = 0; K < static_cast<int32>(NRMocapLocomotion::EDir::Count); ++K) {
        const FVector V0(Base.D[K][0], Base.D[K][1], Base.D[K][2]);
        const FVector V1(Over.D[K][0], Over.D[K][1], Over.D[K][2]);
        const FVector Blended = (V0 * (1.f - Alpha) + V1 * Alpha).GetSafeNormal();
        Out.D[K][0] = static_cast<float>(Blended.X);
        Out.D[K][1] = static_cast<float>(Blended.Y);
        Out.D[K][2] = static_cast<float>(Blended.Z);
    }
}

bool IsUpperBodyBone(ENRHumanBone B) {
    switch (B) {
        case ENRHumanBone::Spine:
        case ENRHumanBone::Spine1:
        case ENRHumanBone::Spine2:
        case ENRHumanBone::Neck:
        case ENRHumanBone::Head:
        case ENRHumanBone::LeftShoulder:
        case ENRHumanBone::LeftArm:
        case ENRHumanBone::LeftForeArm:
        case ENRHumanBone::RightShoulder:
        case ENRHumanBone::RightArm:
        case ENRHumanBone::RightForeArm:
            return true;
        default:
            return false;
    }
}

} // namespace

void UNRHumanAnimInstance::UpdateLocomotion(float DeltaSeconds, float GroundSpeed, bool bGrounded,
                                            bool bSwimming, bool bAiming, bool bSprinting,
                                            float InComponentScale, int32 SexPreset,
                                            int32 BuildPreset, int32 AgePreset) {
    const float D = FMath::Clamp(DeltaSeconds, 0.f, 0.1f);
    Speed = FMath::Max(0.f, GroundSpeed);
    ComponentScale = FMath::Max(InComponentScale, 0.01f);
    IdleTime += D;

    // Age preset: 0=Young, 1=Adult, 2=Middle, 3=Senior
    const float TargetHunch = AgePreset == 3 ? 1.0f : (AgePreset == 2 ? 0.25f : 0.f);
    AgeHunch = FMath::FInterpTo(AgeHunch, TargetHunch, D, 4.f);

    // Sex preset: 0=Female, 1=Male, 2=Neutral
    // Build preset: 0=Slim, 1=Lean, 2=Average, 3=Athletic/Curvy, 4=Heavy
    const float BaseSh = (SexPreset == 1) ? 2.4f : (SexPreset == 0 ? -0.6f : 0.8f);
    const float BaseHip = (SexPreset == 0) ? 1.2f : (SexPreset == 1 ? -1.0f : 0.0f);
    const float BuildSh = (BuildPreset == 3) ? 1.4f : (BuildPreset == 4 ? 1.2f : (BuildPreset == 0 ? -0.8f : 0.f));
    const float BuildHip = (BuildPreset == 4) ? 1.2f : (BuildPreset == 3 && SexPreset == 0 ? 1.1f : (BuildPreset == 0 ? -0.8f : 0.f));
    ShoulderOffsetCm = FMath::Clamp(BaseSh + BuildSh, -1.8f, 4.2f);
    HipOffsetCm = FMath::Clamp(BaseHip + BuildHip, -1.8f, 3.0f);
    HeadScale = (SexPreset == 1) ? 1.03f : (SexPreset == 0 ? 0.99f : 1.0f);
    HandFootScale = (SexPreset == 1) ? 1.05f : 1.0f;

    const float TargetSwim = bSwimming ? 1.f : 0.f;
    const float TargetAir = (!bSwimming && !bGrounded) ? 1.f : 0.f;
    const float TargetAim = (!bSwimming && bAiming) ? 1.f : 0.f;
    const bool bOnGround = !bSwimming && bGrounded;

    const float MoveAlpha = bOnGround ? FMath::Clamp((Speed - 12.f) / 140.f, 0.f, 1.f) : 0.f;
    const float TargetRun = bOnGround ? FMath::Clamp((Speed - (bSprinting ? 260.f : 360.f)) / 220.f, 0.f, 1.f) : 0.f;
    const float TargetWalk = MoveAlpha * (1.f - TargetRun);

    SwimWeight = FMath::FInterpTo(SwimWeight, TargetSwim, D, 8.f);
    AirWeight = FMath::FInterpTo(AirWeight, TargetAir, D, 9.f);
    AimWeight = FMath::FInterpTo(AimWeight, TargetAim, D, 12.f);
    WalkWeight = FMath::FInterpTo(WalkWeight, TargetWalk, D, 10.f);
    RunWeight = FMath::FInterpTo(RunWeight, TargetRun, D, 10.f);

    const float AgeSlow = 1.f - AgeHunch * 0.28f;

    // Decay peak recent speed so Stop knows whether the character came from a sprint/brisk move.
    if (Speed >= PeakRecentSpeed) {
        PeakRecentSpeed = Speed;
    } else {
        PeakRecentSpeed = FMath::FInterpTo(PeakRecentSpeed, Speed, D, 1.4f);
    }

    // 4-clip mocap locomotion state machine: Idle / Walk / StartRun / Run / Stop.
    const bool bSprintRun = bOnGround && (bSprinting && Speed >= 55.f);
    const bool bFastAccel = bOnGround && Speed >= 380.f && PrevSpeed < 340.f;
    const bool bSlowStop = bOnGround && Speed < 75.f;
    const bool bRapidBrake = bOnGround && Speed < 185.f && (PrevSpeed - Speed) > 25.f && PeakRecentSpeed >= 260.f;

    if (!bOnGround) {
        LocState = ENRLocomotionState::Idle;
    } else {
        switch (LocState) {
            case ENRLocomotionState::Idle:
                if (bSprintRun || bFastAccel) {
                    LocState = ENRLocomotionState::StartRun;
                    StartRunPhase = 0.f;
                } else if (Speed >= 18.f) {
                    LocState = ENRLocomotionState::Walk;
                }
                break;

            case ENRLocomotionState::Walk:
                if ((bSprintRun && (!bPrevSprinting || PrevSpeed < 340.f || RunWeight < 0.35f)) || bFastAccel) {
                    LocState = ENRLocomotionState::StartRun;
                    StartRunPhase = (Speed > 180.f) ? 0.22f : 0.f;
                } else if (TargetRun > 0.72f) {
                    LocState = ENRLocomotionState::Run;
                } else if (bSlowStop && PeakRecentSpeed >= 185.f) {
                    LocState = ENRLocomotionState::Stop;
                    StopPhase = 0.52f; // Subtle settle foot-plant from slow walk.
                    PeakRecentSpeed = 0.f;
                } else if (Speed < 12.f) {
                    LocState = ENRLocomotionState::Idle;
                }
                break;

            case ENRLocomotionState::StartRun:
                if (Speed < 85.f && StartRunPhase > 0.16f) {
                    LocState = ENRLocomotionState::Stop;
                    StopPhase = (StartRunPhase > 0.55f) ? 0.12f : 0.42f;
                    PeakRecentSpeed = 0.f;
                } else if (Speed < 24.f) {
                    LocState = ENRLocomotionState::Idle;
                } else if (!bSprinting && Speed < 250.f && StartRunPhase > 0.25f) {
                    LocState = ENRLocomotionState::Walk;
                } else {
                    const float StartRate = (1.85f / NRMocapLocomotion::StartRunClip.DurationSec) * AgeSlow;
                    StartRunPhase += StartRate * D;
                    if (StartRunPhase >= 1.f) {
                        LocState = ENRLocomotionState::Run;
                        MocapCyclePhase = NRMocapLocomotion::kStartRunExitPhase;
                        StartRunPhase = 1.f;
                    }
                }
                break;

            case ENRLocomotionState::Run:
                if (bSlowStop || bRapidBrake) {
                    LocState = ENRLocomotionState::Stop;
                    StopPhase = 0.f;
                    PeakRecentSpeed = 0.f;
                } else if (!bSprinting && TargetRun < 0.25f && Speed >= 18.f) {
                    LocState = ENRLocomotionState::Walk;
                }
                break;

            case ENRLocomotionState::Stop:
                if (bSprintRun && Speed > 130.f) {
                    LocState = ENRLocomotionState::StartRun;
                    StartRunPhase = (StopPhase < 0.45f) ? 0.20f : 0.f;
                } else if (Speed > 220.f || (Speed > 95.f && Speed > PrevSpeed + 4.f)) {
                    LocState = (TargetRun > 0.55f) ? ENRLocomotionState::Run : ENRLocomotionState::Walk;
                } else {
                    const float StopRate = (1.95f / NRMocapLocomotion::StopClip.DurationSec) * AgeSlow;
                    StopPhase += StopRate * D;
                    if (StopPhase >= 1.f) {
                        LocState = ENRLocomotionState::Idle;
                        StopPhase = 1.f;
                    }
                }
                break;
        }
    }

    const float TargetStartW = (bOnGround && LocState == ENRLocomotionState::StartRun) ? 1.f : 0.f;
    const float TargetStopW = (bOnGround && LocState == ENRLocomotionState::Stop) ? 1.f : 0.f;
    const float TargetMocapLoopW = (bOnGround && (LocState == ENRLocomotionState::Walk || LocState == ENRLocomotionState::Run))
        ? FMath::Max(MoveAlpha, TargetRun) : 0.f;
    const float TargetMocapW = FMath::Max(TargetMocapLoopW, FMath::Max(TargetStartW, TargetStopW));

    MocapStartWeight = FMath::FInterpTo(MocapStartWeight, TargetStartW, D, TargetStartW > MocapStartWeight ? 13.f : 11.f);
    MocapStopWeight = FMath::FInterpTo(MocapStopWeight, TargetStopW, D, TargetStopW > MocapStopWeight ? 14.f : 10.f);
    MocapWeight = FMath::FInterpTo(MocapWeight, TargetMocapW, D, 11.f);

    // Speed-coupled cadence prevents foot skating across Walk (126..450 cm/s) and Run (450..700 cm/s).
    float ProcCadence = 0.f;
    float CycleHz = 0.f;
    if (bSwimming) {
        ProcCadence = 4.2f;
    } else if (MoveAlpha > 0.01f) {
        ProcCadence = FMath::Lerp(4.2f, 10.5f, TargetRun) * FMath::Clamp(Speed / FMath::Lerp(160.f, 520.f, TargetRun), 0.65f, 1.35f) * AgeSlow;
        const float WalkHz = 1.f / NRMocapLocomotion::WalkClip.DurationSec;
        const float RunHz = 1.f / NRMocapLocomotion::RunClip.DurationSec;
        const float BaseHz = FMath::Lerp(WalkHz, RunHz, TargetRun);
        const float SpdScale = FMath::Clamp(Speed / FMath::Lerp(180.f, 560.f, TargetRun), 0.68f, 1.48f);
        CycleHz = BaseHz * SpdScale * AgeSlow;
    }
    WalkPhase = FMath::Fmod(WalkPhase + ProcCadence * D, UE_TWO_PI);
    MocapCyclePhase = FMath::Fmod(MocapCyclePhase + CycleHz * D, 1.f);

    PrevSpeed = Speed;
    bPrevSprinting = bSprinting;
    bReady = true;
}

void FNRHumanAnimInstanceProxy::PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds) {
    FAnimInstanceProxy::PreUpdate(InAnimInstance, DeltaSeconds);
    if (const UNRHumanAnimInstance* Inst = Cast<UNRHumanAnimInstance>(InAnimInstance)) {
        Speed = Inst->Speed;
        WalkPhase = Inst->WalkPhase;
        MocapCyclePhase = Inst->MocapCyclePhase;
        StartRunPhase = Inst->StartRunPhase;
        StopPhase = Inst->StopPhase;
        IdleTime = Inst->IdleTime;
        WalkWeight = Inst->WalkWeight;
        RunWeight = Inst->RunWeight;
        MocapStartWeight = Inst->MocapStartWeight;
        MocapStopWeight = Inst->MocapStopWeight;
        MocapWeight = Inst->MocapWeight;
        AirWeight = Inst->AirWeight;
        AimWeight = Inst->AimWeight;
        SwimWeight = Inst->SwimWeight;
        AgeHunch = Inst->AgeHunch;
        ShoulderOffsetCm = Inst->ShoulderOffsetCm;
        HipOffsetCm = Inst->HipOffsetCm;
        HeadScale = Inst->HeadScale;
        HandFootScale = Inst->HandFootScale;
        ComponentScale = Inst->ComponentScale;
        bReady = Inst->bReady;
    }
}

bool FNRHumanAnimInstanceProxy::RebuildCache(const FBoneContainer& BoneContainer) {
    CachedSerial = BoneContainer.GetSerialNumber();
    const FReferenceSkeleton& RefSkel = BoneContainer.GetReferenceSkeleton();
    const int32 NumBones = RefSkel.GetNum();
    CachedBoneCount = NumBones;
    bValidRig = false;
    OrderedBones.Reset();
    ParentCompact.Reset();
    RefLocalRot.Reset();
    RefCSRot.Reset();
    RefCSPos.Reset();
    LeftHandIdx = FCompactPoseBoneIndex(INDEX_NONE);
    RightHandIdx = FCompactPoseBoneIndex(INDEX_NONE);
    for (int32 I = 0; I < NumTracked; ++I) {
        RefLimbDir[I] = FVector::ZeroVector;
        BoneMaskFlag[I] = 0;
    }

    static const TCHAR* Tokens[NumTracked] = {
        TEXT("hips"), TEXT("spine"), TEXT("spine1"), TEXT("spine2"), TEXT("neck"), TEXT("head"),
        TEXT("leftshoulder"), TEXT("leftarm"), TEXT("leftforearm"),
        TEXT("rightshoulder"), TEXT("rightarm"), TEXT("rightforearm"),
        TEXT("leftupleg"), TEXT("leftleg"), TEXT("leftfoot"), TEXT("lefttoebase"),
        TEXT("rightupleg"), TEXT("rightleg"), TEXT("rightfoot"), TEXT("righttoebase")
    };
    for (int32 I = 0; I < NumTracked; ++I) {
        const int32 SkelIdx = FindTrackedBoneIndex(RefSkel, Tokens[I]);
        TrackedIdx[I] = (SkelIdx != INDEX_NONE) ? BoneContainer.GetCompactPoseIndexFromSkeletonIndex(SkelIdx) : FCompactPoseBoneIndex(INDEX_NONE);
    }
    const int32 LHandSkel = FindTrackedBoneIndex(RefSkel, TEXT("lefthand"));
    const int32 RHandSkel = FindTrackedBoneIndex(RefSkel, TEXT("righthand"));
    if (LHandSkel != INDEX_NONE) LeftHandIdx = BoneContainer.GetCompactPoseIndexFromSkeletonIndex(LHandSkel);
    if (RHandSkel != INDEX_NONE) RightHandIdx = BoneContainer.GetCompactPoseIndexFromSkeletonIndex(RHandSkel);

    if (!TrackedIdx[static_cast<int32>(ENRHumanBone::Hips)].IsValid() ||
        !TrackedIdx[static_cast<int32>(ENRHumanBone::Head)].IsValid() ||
        !TrackedIdx[static_cast<int32>(ENRHumanBone::LeftUpLeg)].IsValid() ||
        !TrackedIdx[static_cast<int32>(ENRHumanBone::RightUpLeg)].IsValid()) {
        return false;
    }

    const int32 NumCompact = BoneContainer.GetCompactPoseNumBones();
    OrderedBones.Reserve(NumCompact);
    ParentCompact.SetNum(NumCompact);
    RefLocalRot.SetNum(NumCompact);
    RefCSRot.SetNum(NumCompact);
    RefCSPos.SetNum(NumCompact);

    const TArray<FTransform>& RefPose = RefSkel.GetRefBonePose();
    for (int32 CI = 0; CI < NumCompact; ++CI) {
        const FCompactPoseBoneIndex CIdx(CI);
        OrderedBones.Add(CIdx);
        const int32 SkelIdx = BoneContainer.MakeMeshPoseIndex(CIdx).GetInt();
        const int32 ParentSkel = RefSkel.GetParentIndex(SkelIdx);
        const FCompactPoseBoneIndex PIdx = (ParentSkel != INDEX_NONE) ? BoneContainer.GetCompactPoseIndexFromSkeletonIndex(ParentSkel) : FCompactPoseBoneIndex(INDEX_NONE);
        ParentCompact[CI] = PIdx;
        const FTransform& LocalT = RefPose.IsValidIndex(SkelIdx) ? RefPose[SkelIdx] : FTransform::Identity;
        RefLocalRot[CI] = LocalT.GetRotation().GetNormalized();
        if (PIdx.IsValid()) {
            const int32 ParentI = PIdx.GetInt();
            RefCSRot[CI] = (RefCSRot[ParentI] * RefLocalRot[CI]).GetNormalized();
            RefCSPos[CI] = RefCSPos[ParentI] + RefCSRot[ParentI].RotateVector(LocalT.GetTranslation());
        } else {
            RefCSRot[CI] = RefLocalRot[CI];
            RefCSPos[CI] = LocalT.GetTranslation();
        }
    }

    auto GetPos = [&](ENRHumanBone B) -> FVector {
        const FCompactPoseBoneIndex CIdx = TrackedIdx[static_cast<int32>(B)];
        return CIdx.IsValid() ? RefCSPos[CIdx.GetInt()] : FVector::ZeroVector;
    };

    const FVector HipsP = GetPos(ENRHumanBone::Hips);
    const FVector HeadP = GetPos(ENRHumanBone::Head);
    const FVector LHip = GetPos(ENRHumanBone::LeftUpLeg);
    const FVector RHip = GetPos(ENRHumanBone::RightUpLeg);

    BasisU = (HeadP - HipsP).GetSafeNormal();
    if (BasisU.IsNearlyZero()) return false;
    const FVector RRaw = RHip - LHip;
    BasisR = (RRaw - BasisU * FVector::DotProduct(RRaw, BasisU)).GetSafeNormal();
    if (BasisR.IsNearlyZero()) return false;

    FVector FProj = FVector::ZeroVector;
    if (TrackedIdx[static_cast<int32>(ENRHumanBone::LeftFoot)].IsValid() && TrackedIdx[static_cast<int32>(ENRHumanBone::LeftToeBase)].IsValid()) {
        const FVector ToeRaw = GetPos(ENRHumanBone::LeftToeBase) - GetPos(ENRHumanBone::LeftFoot);
        FProj = ToeRaw - BasisU * FVector::DotProduct(ToeRaw, BasisU) - BasisR * FVector::DotProduct(ToeRaw, BasisR);
    }
    BasisF = (FProj.Size() > 1.e-4) ? FProj.GetSafeNormal() : FVector::CrossProduct(BasisR, BasisU).GetSafeNormal();
    BasisR = (BasisR - BasisU * FVector::DotProduct(BasisR, BasisU)).GetSafeNormal();
    BasisF = (BasisF - BasisU * FVector::DotProduct(BasisF, BasisU) - BasisR * FVector::DotProduct(BasisF, BasisR)).GetSafeNormal();
    RestBasisQ = FRotationMatrix::MakeFromZX(BasisU, BasisF).ToQuat().GetNormalized();

    auto CacheArm = [&](ENRHumanBone ArmB, ENRHumanBone ForeB, double& OutAng, FVector& OutLatRef, FVector& OutLatDir) {
        if (TrackedIdx[static_cast<int32>(ArmB)].IsValid() && TrackedIdx[static_cast<int32>(ForeB)].IsValid()) {
            const FVector CurDir = (GetPos(ForeB) - GetPos(ArmB)).GetSafeNormal();
            const FVector Lat = (CurDir - BasisF * FVector::DotProduct(CurDir, BasisF)).GetSafeNormal();
            OutLatRef = Lat;
            OutAng = FMath::Acos(FMath::Clamp(FVector::DotProduct(Lat, -BasisU), -1.0, 1.0));
            OutLatDir = (Lat - (-BasisU) * FVector::DotProduct(Lat, -BasisU)).GetSafeNormal();
        }
    };
    CacheArm(ENRHumanBone::LeftArm, ENRHumanBone::LeftForeArm, ArmAngleLeft, ArmLatRefLeft, ArmLatLeft);
    CacheArm(ENRHumanBone::RightArm, ENRHumanBone::RightForeArm, ArmAngleRight, ArmLatRefRight, ArmLatRight);

    auto CacheLimb = [&](ENRHumanBone ParentB, const FCompactPoseBoneIndex& ChildIdx) {
        const int32 BI = static_cast<int32>(ParentB);
        const FCompactPoseBoneIndex PIdx = TrackedIdx[BI];
        if (PIdx.IsValid() && ChildIdx.IsValid()) {
            const FVector Diff = RefCSPos[ChildIdx.GetInt()] - RefCSPos[PIdx.GetInt()];
            if (Diff.SizeSquared() > 1.e-6) {
                RefLimbDir[BI] = Diff.GetSafeNormal();
                BoneMaskFlag[BI] = 1;
            }
        }
    };
    CacheLimb(ENRHumanBone::LeftArm, TrackedIdx[static_cast<int32>(ENRHumanBone::LeftForeArm)]);
    CacheLimb(ENRHumanBone::LeftForeArm, LeftHandIdx);
    CacheLimb(ENRHumanBone::RightArm, TrackedIdx[static_cast<int32>(ENRHumanBone::RightForeArm)]);
    CacheLimb(ENRHumanBone::RightForeArm, RightHandIdx);
    CacheLimb(ENRHumanBone::LeftUpLeg, TrackedIdx[static_cast<int32>(ENRHumanBone::LeftLeg)]);
    CacheLimb(ENRHumanBone::LeftLeg, TrackedIdx[static_cast<int32>(ENRHumanBone::LeftFoot)]);
    CacheLimb(ENRHumanBone::LeftFoot, TrackedIdx[static_cast<int32>(ENRHumanBone::LeftToeBase)]);
    CacheLimb(ENRHumanBone::RightUpLeg, TrackedIdx[static_cast<int32>(ENRHumanBone::RightLeg)]);
    CacheLimb(ENRHumanBone::RightLeg, TrackedIdx[static_cast<int32>(ENRHumanBone::RightFoot)]);
    CacheLimb(ENRHumanBone::RightFoot, TrackedIdx[static_cast<int32>(ENRHumanBone::RightToeBase)]);

    bValidRig = true;
    return true;
}

bool FNRHumanAnimInstanceProxy::Evaluate(FPoseContext& Output) {
    Output.ResetToRefPose();
    if (!bReady) return true;

    const FBoneContainer& BoneContainer = Output.Pose.GetBoneContainer();
    if (CachedSerial != BoneContainer.GetSerialNumber() || CachedBoneCount != BoneContainer.GetReferenceSkeleton().GetNum()) {
        if (!RebuildCache(BoneContainer)) return false;
    }
    if (!bValidRig) return false;

    const FVector& U = BasisU;
    const FVector& R = BasisR;
    const FVector& F = BasisF;

    auto PitchDown = [&](double Ang) { return SwingBetween(-U, DirVec(-U, F, Ang)); };
    auto PitchUp   = [&](double Ang) { return SwingBetween(U,  DirVec(U,  F, Ang)); };
    auto RollUp    = [&](double Ang) { return SwingBetween(U,  DirVec(U,  R, Ang)); };
    auto TwistYaw  = [&](double Ang) { return SwingBetween(F,  DirVec(F,  R, Ang)); };
    auto ArmTuck   = [&](bool bLeft, double TuckRad) {
        const double CurAng = bLeft ? ArmAngleLeft : ArmAngleRight;
        const FVector& LatRef = bLeft ? ArmLatRefLeft : ArmLatRefRight;
        const FVector& LatDir = bLeft ? ArmLatLeft : ArmLatRight;
        if (CurAng <= 0.12 || LatRef.IsNearlyZero() || LatDir.IsNearlyZero()) return FQuat::Identity;
        const double TargetAng = FMath::Max(0.10, CurAng - TuckRad);
        return SwingBetween(LatRef, DirVec(-U, LatDir, TargetAng));
    };

    // Normalized procedural blend weights (Idle / Air / Swim / Aim overlay / fallback).
    const float WIdle = FMath::Clamp(1.f - FMath::Max(WalkWeight, FMath::Max(RunWeight, FMath::Max(AirWeight, SwimWeight))), 0.f, 1.f);
    const float WAim = AimWeight;
    const float WLoc = FMath::Max(0.f, 1.f - AirWeight - SwimWeight);
    const float WSwim = SwimWeight;
    const float WAir = AirWeight;
    const float WRun = RunWeight * WLoc;
    const float WWalk = WalkWeight * WLoc;
    const float NormDenom = FMath::Max(WIdle * WLoc + WWalk + WRun + WAir + WSwim, 1.e-4f);

    const double S = FMath::Sin(WalkPhase);
    const double C = FMath::Cos(WalkPhase);
    const double Br = FMath::Sin(IdleTime * 1.9);
    const double Stride = 1.0 - AgeHunch * 0.35;

    double HipsBobCm = 0., HipsPitch = 0., HipsYaw = 0., HipsRoll = 0.;
    double SpinePitch = 0., SpineYaw = 0., SpineRoll = 0.;
    double HeadPitch = 0., HeadYaw = 0.;
    double LThigh = 0., RThigh = 0., LKnee = 0., RKnee = 0., LFootP = 0., RFootP = 0.;
    double LArmP = 0., RArmP = 0., LArmTuck = 0., RArmTuck = 0., LElbow = 0., RElbow = 0.;

    auto Mix = [&](double W, double hb, double hp, double hy, double hr,
                   double sp, double sy, double sr, double hdp, double hdy,
                   double lt, double rt, double lk, double rk, double lf, double rf,
                   double la, double ra, double lat, double rat, double le, double re) {
        if (W <= 1.e-4) return;
        HipsBobCm += W * hb; HipsPitch += W * hp; HipsYaw += W * hy; HipsRoll += W * hr;
        SpinePitch += W * sp; SpineYaw += W * sy; SpineRoll += W * sr;
        HeadPitch += W * hdp; HeadYaw += W * hdy;
        LThigh += W * lt; RThigh += W * rt; LKnee += W * lk; RKnee += W * rk;
        LFootP += W * lf; RFootP += W * rf;
        LArmP += W * la; RArmP += W * ra; LArmTuck += W * lat; RArmTuck += W * rat;
        LElbow += W * le; RElbow += W * re;
    };

    // 1. Idle (subtle breathing, relaxed stance, gentle head look).
    Mix((WIdle * WLoc) / NormDenom,
        0.4 * Br, 0.0, 0.0, 0.018,
        0.020 + 0.014 * Br + AgeHunch * 0.14, 0.0, -0.018,
        -AgeHunch * 0.08, 0.05 * FMath::Sin(IdleTime * 0.65),
        0.02, -0.02, 0.04, 0.05, 0.0, 0.0,
        -0.02, -0.03, 0.62, 0.62, 0.14, 0.16);

    // 2. Procedural Walk (blended out when mocap Walk is active).
    Mix(WWalk / NormDenom,
        (-2.2 * FMath::Abs(S) * Stride + 0.8), 0.025, 0.085 * S * Stride, 0.028 * C * Stride,
        (0.045 + AgeHunch * 0.12) * Stride + AgeHunch * 0.08, -0.12 * S * Stride, -0.024 * C * Stride,
        -0.035 - AgeHunch * 0.06, 0.03 * S,
        (0.38 * S + 0.02) * Stride, (-0.38 * S + 0.02) * Stride,
        FMath::Max(0.04, 0.08 + 0.60 * FMath::Max(0., C) + 0.18 * FMath::Max(0., -S)) * Stride,
        FMath::Max(0.04, 0.08 + 0.60 * FMath::Max(0., -C) + 0.18 * FMath::Max(0., S)) * Stride,
        (0.06 * S - 0.16 * FMath::Max(0., -S) - 0.08 * FMath::Max(0., C)) * Stride,
        (-0.06 * S - 0.16 * FMath::Max(0., S) - 0.08 * FMath::Max(0., -C)) * Stride,
        (-0.28 * S - 0.03) * Stride, (0.28 * S - 0.03) * Stride, 0.62, 0.62,
        0.14 + 0.16 * FMath::Max(0., -S), 0.14 + 0.16 * FMath::Max(0., S));

    // 3. Procedural Run (blended out when mocap Run is active).
    Mix(WRun / NormDenom,
        -2.0 * FMath::Cos(2. * WalkPhase), 0.08, 0.12 * S, 0.032 * C,
        0.14, -0.18 * S, -0.026 * C,
        -0.12, 0.0,
        0.62 * S + 0.08, -0.62 * S + 0.08,
        FMath::Max(0.10, 0.22 + 0.88 * FMath::Max(0., -S) + 0.62 * FMath::Max(0., C)),
        FMath::Max(0.10, 0.22 + 0.88 * FMath::Max(0., S) + 0.62 * FMath::Max(0., -C)),
        0.05 * S - 0.22 * FMath::Max(0., -S) - 0.10 * FMath::Max(0., C),
        -0.05 * S - 0.22 * FMath::Max(0., S) - 0.10 * FMath::Max(0., -C),
        -0.48 * S - 0.08, 0.48 * S - 0.08, 0.62, 0.62,
        0.82 + 0.22 * FMath::Max(0., -S), 0.82 + 0.22 * FMath::Max(0., S));

    // 4. Jump / Fall.
    Mix(WAir / NormDenom,
        4.0, 0.06, 0.0, 0.0,
        0.12, 0.0, 0.0,
        -0.08, 0.0,
        0.64, -0.22, 0.96, 0.50, -0.26, -0.32,
        0.42, -0.32, 0.34, 0.34, 0.65, 0.58);

    // 5. Swim.
    Mix(WSwim / NormDenom,
        12.0, 1.42, 0.0, 0.0,
        -0.10, 0.0, 0.0,
        -0.78, 0.0,
        0.28 * S, -0.28 * S,
        0.18 + 0.26 * FMath::Max(0., -S), 0.18 + 0.26 * FMath::Max(0., S),
        -0.45, -0.45,
        1.72 + 0.80 * S, 1.72 - 0.80 * S, 0.25, 0.25,
        0.30 + 0.32 * FMath::Max(0., C), 0.30 + 0.32 * FMath::Max(0., -C));

    // Overlay Aim upper body cleanly (preserves mocap/procedural legs when strafing/aiming).
    if (WAim > 0.01f) {
        const double A = WAim;
        SpineYaw = FMath::Lerp(SpineYaw, 0.18, A);
        SpinePitch = FMath::Lerp(SpinePitch, 0.05, A);
        HeadPitch = FMath::Lerp(HeadPitch, -0.04, A);
        HeadYaw = FMath::Lerp(HeadYaw, 0.04, A);
        RArmP = FMath::Lerp(RArmP, 1.24, A);
        RElbow = FMath::Lerp(RElbow, 0.08, A);
        RArmTuck = FMath::Lerp(RArmTuck, 0.58, A);
        LArmP = FMath::Lerp(LArmP, 1.08, A);
        LElbow = FMath::Lerp(LElbow, 0.52, A);
        LArmTuck = FMath::Lerp(LArmTuck, 0.42, A);
    }

    const int32 NumCompact = OrderedBones.Num();
    TArray<FQuat> Deltas;
    Deltas.Init(FQuat::Identity, NumCompact);
    auto SetDelta = [&](ENRHumanBone B, const FQuat& Q) {
        const FCompactPoseBoneIndex CIdx = TrackedIdx[static_cast<int32>(B)];
        if (CIdx.IsValid()) Deltas[CIdx.GetInt()] = Q;
    };

    SetDelta(ENRHumanBone::Hips,         TwistYaw(HipsYaw) * RollUp(HipsRoll) * PitchUp(HipsPitch));
    SetDelta(ENRHumanBone::Spine,        TwistYaw(SpineYaw * 0.35) * RollUp(SpineRoll * 0.4) * PitchUp(SpinePitch * 0.35));
    SetDelta(ENRHumanBone::Spine1,       TwistYaw(SpineYaw * 0.35) * RollUp(SpineRoll * 0.3) * PitchUp(SpinePitch * 0.35));
    SetDelta(ENRHumanBone::Spine2,       TwistYaw(SpineYaw * 0.30) * RollUp(SpineRoll * 0.3) * PitchUp(SpinePitch * 0.30));
    SetDelta(ENRHumanBone::Neck,         TwistYaw(HeadYaw * 0.4) * PitchUp(HeadPitch * 0.4));
    SetDelta(ENRHumanBone::Head,         TwistYaw(HeadYaw * 0.6) * PitchUp(HeadPitch * 0.6));
    SetDelta(ENRHumanBone::LeftUpLeg,    PitchDown(LThigh));
    SetDelta(ENRHumanBone::LeftLeg,      PitchDown(-LKnee));
    SetDelta(ENRHumanBone::LeftFoot,     PitchDown(LFootP));
    SetDelta(ENRHumanBone::RightUpLeg,   PitchDown(RThigh));
    SetDelta(ENRHumanBone::RightLeg,     PitchDown(-RKnee));
    SetDelta(ENRHumanBone::RightFoot,    PitchDown(RFootP));
    SetDelta(ENRHumanBone::LeftArm,      PitchDown(LArmP) * ArmTuck(true, LArmTuck));
    SetDelta(ENRHumanBone::LeftForeArm,  PitchDown(LElbow));
    SetDelta(ENRHumanBone::RightArm,     PitchDown(RArmP) * ArmTuck(false, RArmTuck));
    SetDelta(ENRHumanBone::RightForeArm, PitchDown(RElbow));

    // Pass 1: Procedural component-space pose.
    TArray<FQuat> ProcCSRot;
    ProcCSRot.SetNum(NumCompact);
    for (int32 I = 0; I < NumCompact; ++I) {
        const FCompactPoseBoneIndex PIdx = ParentCompact[I];
        const FQuat ParentWRot = PIdx.IsValid() ? ProcCSRot[PIdx.GetInt()] : FQuat::Identity;
        ProcCSRot[I] = (Deltas[I] * (ParentWRot * RefLocalRot[I])).GetNormalized();
    }

    // Pass 2: RGBMoCap ExMR component-space pose (Walk / Run / StartRun / Stop).
    const float WMocap = FMath::Clamp(MocapWeight * WLoc, 0.f, 1.f);
    TArray<FQuat> MocapCSRot;
    TArray<uint8> IsUpperCompact;
    double FinalBobCm = HipsBobCm;

    if (WMocap > 0.001f) {
        NRMocapLocomotion::FFrame WalkF, RunF, LoopF, MocapF;
        NRMocapLocomotion::Sample(NRMocapLocomotion::WalkClip, MocapCyclePhase, WalkF);
        NRMocapLocomotion::Sample(NRMocapLocomotion::RunClip, MocapCyclePhase, RunF);
        const float RunMix = (WalkWeight + RunWeight > 0.001f)
            ? FMath::Clamp(RunWeight / (WalkWeight + RunWeight), 0.f, 1.f)
            : 0.f;
        BlendMocapFrame(WalkF, RunF, RunMix, LoopF);
        MocapF = LoopF;

        if (MocapStartWeight > 0.001f) {
            NRMocapLocomotion::FFrame StartF;
            NRMocapLocomotion::Sample(NRMocapLocomotion::StartRunClip, StartRunPhase, StartF);
            BlendMocapFrame(MocapF, StartF, MocapStartWeight, MocapF);
        }
        if (MocapStopWeight > 0.001f) {
            NRMocapLocomotion::FFrame StopF;
            NRMocapLocomotion::Sample(NRMocapLocomotion::StopClip, StopPhase, StopF);
            BlendMocapFrame(MocapF, StopF, MocapStopWeight, MocapF);
        }

        auto FromCanon = [&](NRMocapLocomotion::EDir DirId) -> FVector {
            const int32 Idx = static_cast<int32>(DirId);
            return (F * MocapF.D[Idx][0] + R * MocapF.D[Idx][1] + U * MocapF.D[Idx][2]).GetSafeNormal();
        };

        auto TorsoCSRot = [&](ENRHumanBone B, NRMocapLocomotion::EDir UpId, NRMocapLocomotion::EDir FwdId,
                              double ExtraPitchRad, FQuat& OutRot) {
            const FCompactPoseBoneIndex CIdx = TrackedIdx[static_cast<int32>(B)];
            if (!CIdx.IsValid()) return;
            const FVector TargetUp = FromCanon(UpId);
            const FVector TargetFwd = FromCanon(FwdId);
            if (TargetUp.IsNearlyZero() || TargetFwd.IsNearlyZero()) return;
            const FQuat TargetQ = FRotationMatrix::MakeFromZX(TargetUp, TargetFwd).ToQuat().GetNormalized();
            FQuat DeltaQ = (TargetQ * RestBasisQ.Inverse()).GetNormalized();
            if (FMath::Abs(ExtraPitchRad) > 1.e-4) {
                DeltaQ = (PitchUp(ExtraPitchRad) * DeltaQ).GetNormalized();
            }
            OutRot = (DeltaQ * RefCSRot[CIdx.GetInt()]).GetNormalized();
        };

        TArray<int32> TrackedEnumByCompact;
        TrackedEnumByCompact.Init(INDEX_NONE, NumCompact);
        IsUpperCompact.Init(0, NumCompact);
        for (int32 E = 0; E < NumTracked; ++E) {
            const FCompactPoseBoneIndex CIdx = TrackedIdx[E];
            if (!CIdx.IsValid()) continue;
            const int32 CI = CIdx.GetInt();
            TrackedEnumByCompact[CI] = E;
            if (IsUpperBodyBone(static_cast<ENRHumanBone>(E))) {
                IsUpperCompact[CI] = 1;
            }
        }

        // Propagate upper-body mask to descendants (e.g., fingers, jaw, eyes) for clean Aim overlay.
        for (int32 I = 0; I < NumCompact; ++I) {
            const FCompactPoseBoneIndex PIdx = ParentCompact[I];
            if (PIdx.IsValid() && IsUpperCompact[PIdx.GetInt()]) {
                IsUpperCompact[I] = 1;
            }
        }

        MocapCSRot.SetNum(NumCompact);
        for (int32 I = 0; I < NumCompact; ++I) {
            const FCompactPoseBoneIndex PIdx = ParentCompact[I];
            const FQuat ParentWRot = PIdx.IsValid() ? MocapCSRot[PIdx.GetInt()] : FQuat::Identity;
            const FQuat ParentDelta = PIdx.IsValid()
                ? (MocapCSRot[PIdx.GetInt()] * RefCSRot[PIdx.GetInt()].Inverse()).GetNormalized()
                : FQuat::Identity;
            FQuat OutRot = (ParentWRot * RefLocalRot[I]).GetNormalized();

            const int32 E = TrackedEnumByCompact[I];
            if (E != INDEX_NONE) {
                const ENRHumanBone BoneId = static_cast<ENRHumanBone>(E);
                switch (BoneId) {
                    case ENRHumanBone::Hips:
                        TorsoCSRot(BoneId, NRMocapLocomotion::EDir::HipsUp, NRMocapLocomotion::EDir::HipsFwd, 0.0, OutRot);
                        break;
                    case ENRHumanBone::Spine:
                        TorsoCSRot(BoneId, NRMocapLocomotion::EDir::SpineUp, NRMocapLocomotion::EDir::SpineFwd, AgeHunch * 0.05, OutRot);
                        break;
                    case ENRHumanBone::Spine1:
                        TorsoCSRot(BoneId, NRMocapLocomotion::EDir::Spine1Up, NRMocapLocomotion::EDir::Spine1Fwd, AgeHunch * 0.05, OutRot);
                        break;
                    case ENRHumanBone::Spine2:
                        TorsoCSRot(BoneId, NRMocapLocomotion::EDir::Spine2Up, NRMocapLocomotion::EDir::Spine2Fwd, AgeHunch * 0.04, OutRot);
                        break;
                    case ENRHumanBone::Neck:
                        TorsoCSRot(BoneId, NRMocapLocomotion::EDir::NeckUp, NRMocapLocomotion::EDir::NeckFwd, -AgeHunch * 0.032, OutRot);
                        break;
                    case ENRHumanBone::Head:
                        TorsoCSRot(BoneId, NRMocapLocomotion::EDir::HeadUp, NRMocapLocomotion::EDir::HeadFwd, -AgeHunch * 0.048, OutRot);
                        break;
                    case ENRHumanBone::LeftArm:
                    case ENRHumanBone::LeftForeArm:
                    case ENRHumanBone::RightArm:
                    case ENRHumanBone::RightForeArm:
                    case ENRHumanBone::LeftUpLeg:
                    case ENRHumanBone::LeftLeg:
                    case ENRHumanBone::LeftFoot:
                    case ENRHumanBone::RightUpLeg:
                    case ENRHumanBone::RightLeg:
                    case ENRHumanBone::RightFoot: {
                        if (BoneMaskFlag[E]) {
                            NRMocapLocomotion::EDir TargetId = NRMocapLocomotion::EDir::LArmDir;
                            switch (BoneId) {
                                case ENRHumanBone::LeftArm:      TargetId = NRMocapLocomotion::EDir::LArmDir; break;
                                case ENRHumanBone::LeftForeArm:  TargetId = NRMocapLocomotion::EDir::LForeDir; break;
                                case ENRHumanBone::RightArm:     TargetId = NRMocapLocomotion::EDir::RArmDir; break;
                                case ENRHumanBone::RightForeArm: TargetId = NRMocapLocomotion::EDir::RForeDir; break;
                                case ENRHumanBone::LeftUpLeg:    TargetId = NRMocapLocomotion::EDir::LThighDir; break;
                                case ENRHumanBone::LeftLeg:      TargetId = NRMocapLocomotion::EDir::LLegDir; break;
                                case ENRHumanBone::LeftFoot:     TargetId = NRMocapLocomotion::EDir::LFootDir; break;
                                case ENRHumanBone::RightUpLeg:   TargetId = NRMocapLocomotion::EDir::RThighDir; break;
                                case ENRHumanBone::RightLeg:     TargetId = NRMocapLocomotion::EDir::RLegDir; break;
                                case ENRHumanBone::RightFoot:    TargetId = NRMocapLocomotion::EDir::RFootDir; break;
                                default: break;
                            }
                            const FQuat CarriedRot = (ParentDelta * RefCSRot[I]).GetNormalized();
                            const FVector CarriedDir = ParentDelta.RotateVector(RefLimbDir[E]).GetSafeNormal();
                            const FVector TargetDir = FromCanon(TargetId);
                            OutRot = (SwingBetween(CarriedDir, TargetDir) * CarriedRot).GetNormalized();
                        }
                        break;
                    }
                    default:
                        break;
                }
            }
            MocapCSRot[I] = OutRot;
        }

        FinalBobCm = FMath::Lerp(HipsBobCm, static_cast<double>(MocapF.BobCm), static_cast<double>(WMocap));
    }

    // Pass 3: Blend procedural & mocap component-space rotations and write local pose.
    TArray<FQuat> NewCSRot;
    NewCSRot.SetNum(NumCompact);
    const float InvScale = 1.f / FMath::Max(ComponentScale, 0.01f);
    for (int32 I = 0; I < NumCompact; ++I) {
        const FCompactPoseBoneIndex CIdx = OrderedBones[I];
        const FCompactPoseBoneIndex PIdx = ParentCompact[I];
        const FQuat ParentWRot = PIdx.IsValid() ? NewCSRot[PIdx.GetInt()] : FQuat::Identity;

        FQuat DesiredWRot = ProcCSRot[I];
        if (WMocap > 0.001f) {
            const float BoneMocapW = (IsUpperCompact[I] != 0) ? (WMocap * (1.f - WAim)) : WMocap;
            if (BoneMocapW >= 0.999f) {
                DesiredWRot = MocapCSRot[I];
            } else if (BoneMocapW > 0.001f) {
                DesiredWRot = FQuat::Slerp(ProcCSRot[I], MocapCSRot[I], static_cast<double>(BoneMocapW)).GetNormalized();
            }
        }

        const FQuat NewLocalRot = (ParentWRot.Inverse() * DesiredWRot).GetNormalized();
        Output.Pose[CIdx].SetRotation(NewLocalRot);
        NewCSRot[I] = DesiredWRot;

        // Apply bob on Hips and shear-free silhouette offsets on shoulders/hips.
        if (CIdx == TrackedIdx[static_cast<int32>(ENRHumanBone::Hips)] && FMath::Abs(FinalBobCm) > 0.01) {
            const FQuat ParentRefInv = PIdx.IsValid() ? RefCSRot[PIdx.GetInt()].Inverse() : FQuat::Identity;
            Output.Pose[CIdx].AddToTranslation(ParentRefInv.RotateVector(U * (FinalBobCm * InvScale)));
        }
        if (CIdx == TrackedIdx[static_cast<int32>(ENRHumanBone::LeftShoulder)] && FMath::Abs(ShoulderOffsetCm) > 0.05f) {
            const FQuat ParentRefInv = PIdx.IsValid() ? RefCSRot[PIdx.GetInt()].Inverse() : FQuat::Identity;
            Output.Pose[CIdx].AddToTranslation(ParentRefInv.RotateVector(-R * (ShoulderOffsetCm * 0.5f * InvScale)));
        }
        if (CIdx == TrackedIdx[static_cast<int32>(ENRHumanBone::RightShoulder)] && FMath::Abs(ShoulderOffsetCm) > 0.05f) {
            const FQuat ParentRefInv = PIdx.IsValid() ? RefCSRot[PIdx.GetInt()].Inverse() : FQuat::Identity;
            Output.Pose[CIdx].AddToTranslation(ParentRefInv.RotateVector(R * (ShoulderOffsetCm * 0.5f * InvScale)));
        }
        if (CIdx == TrackedIdx[static_cast<int32>(ENRHumanBone::LeftUpLeg)] && FMath::Abs(HipOffsetCm) > 0.05f) {
            const FQuat ParentRefInv = PIdx.IsValid() ? RefCSRot[PIdx.GetInt()].Inverse() : FQuat::Identity;
            Output.Pose[CIdx].AddToTranslation(ParentRefInv.RotateVector(-R * (HipOffsetCm * 0.5f * InvScale)));
        }
        if (CIdx == TrackedIdx[static_cast<int32>(ENRHumanBone::RightUpLeg)] && FMath::Abs(HipOffsetCm) > 0.05f) {
            const FQuat ParentRefInv = PIdx.IsValid() ? RefCSRot[PIdx.GetInt()].Inverse() : FQuat::Identity;
            Output.Pose[CIdx].AddToTranslation(ParentRefInv.RotateVector(R * (HipOffsetCm * 0.5f * InvScale)));
        }
        if (CIdx == TrackedIdx[static_cast<int32>(ENRHumanBone::Head)] && FMath::Abs(HeadScale - 1.f) > 0.005f) {
            Output.Pose[CIdx].SetScale3D(FVector(HeadScale));
        }
    }

    return true;
}
