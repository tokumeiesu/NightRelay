#pragma once
#include "CoreMinimal.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "NRCompanion.h"
#include "NRStoryMod.h"

// Live 3D representations for:
// 1. Summoned Companion following behind the player ([E] toggle)
// 2. Wild region-locked Anomalies spawning strictly inside their Story MOD habitat rules
namespace NRCompanionWorld {

struct FWildUnit {
    TWeakObjectPtr<AActor> Actor;
    int32 EntityIdx = 0;
    FString Name;
    FVector Home = FVector::ZeroVector;
    float HpRatio = 0.55f;
    float Phase = 0.f;
};

struct FState {
    TWeakObjectPtr<AActor> SummonedActor;
    FString SummonedUid;
    TArray<FWildUnit> Wild;
    double NextSpawnCheck = 0.0;
    double NextRegionCheck = 0.0;
    int32 EligibleCountAtPlayer = 0;
    FString CurrentRegionSummary;
};
inline FState& Get() { static FState S; return S; }

inline FLinearColor ElementColor(const FString& Elem) {
    if (Elem == TEXT("雷")) return FLinearColor(1.0f, 0.85f, 0.18f);
    if (Elem == TEXT("風")) return FLinearColor(0.24f, 0.96f, 0.68f);
    if (Elem == TEXT("光")) return FLinearColor(1.0f, 0.97f, 0.80f);
    if (Elem == TEXT("重力")) return FLinearColor(0.72f, 0.36f, 1.0f);
    if (Elem == TEXT("氷")) return FLinearColor(0.38f, 0.82f, 1.0f);
    return FLinearColor(0.38f, 0.92f, 0.86f);
}

inline AActor* SpawnVisualUnit(UWorld* W, const FVector& At, const FString& Label, const FString& Elem, bool bWild) {
    if (!W) return nullptr;
    UStaticMesh* SphereMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"), nullptr, LOAD_NoWarn);
    UStaticMesh* ConeMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cone.Cone"), nullptr, LOAD_NoWarn);
    if (!SphereMesh) return nullptr;

    FActorSpawnParameters SP;
    SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    AActor* A = W->SpawnActor<AActor>(AActor::StaticClass(), At, FRotator::ZeroRotator, SP);
    if (!A) return nullptr;

    USceneComponent* Root = NewObject<USceneComponent>(A, TEXT("NRAnomalyRoot"));
    A->SetRootComponent(Root);
    A->AddInstanceComponent(Root);
    Root->SetMobility(EComponentMobility::Movable);
    Root->RegisterComponent();
    A->SetActorLocation(At);

    // Core floating orb / spirit body
    UStaticMeshComponent* Body = NewObject<UStaticMeshComponent>(A, TEXT("NRAnomalyCore"));
    A->AddInstanceComponent(Body);
    Body->SetupAttachment(Root);
    Body->SetStaticMesh(SphereMesh);
    const float Scale = bWild ? 0.85f : 0.62f;
    Body->SetRelativeScale3D(FVector(Scale, Scale, Scale * 1.18f));
    Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Body->SetCastShadow(false);
    Body->RegisterComponent();

    // Twin stylized ears / wing fins
    if (ConeMesh) {
        for (int32 Side = -1; Side <= 1; Side += 2) {
            UStaticMeshComponent* Fin = NewObject<UStaticMeshComponent>(A, FName(*FString::Printf(TEXT("NRAnomalyFin_%d"), Side + 1)));
            A->AddInstanceComponent(Fin);
            Fin->SetupAttachment(Root);
            Fin->SetStaticMesh(ConeMesh);
            Fin->SetRelativeLocation(FVector(-6.f, Side * (bWild ? 34.f : 24.f), bWild ? 28.f : 20.f));
            Fin->SetRelativeRotation(FRotator(-18.f, Side * 24.f, Side * 48.f));
            Fin->SetRelativeScale3D(FVector(0.28f, 0.22f, bWild ? 0.56f : 0.42f));
            Fin->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Fin->SetCastShadow(false);
            Fin->RegisterComponent();
        }
    }

    const FLinearColor Col = ElementColor(Elem);
    UPointLightComponent* Aura = NewObject<UPointLightComponent>(A, TEXT("NRAnomalyAura"));
    A->AddInstanceComponent(Aura);
    Aura->SetupAttachment(Root);
    Aura->SetLightColor(Col);
    Aura->SetIntensity(bWild ? 2800.f : 2200.f);
    Aura->SetAttenuationRadius(bWild ? 420.f : 320.f);
    Aura->SetCastShadows(false);
    Aura->RegisterComponent();

    UTextRenderComponent* Tag = NewObject<UTextRenderComponent>(A, TEXT("NRAnomalyTag"));
    A->AddInstanceComponent(Tag);
    Tag->SetupAttachment(Root);
    Tag->SetRelativeLocation(FVector(0.f, 0.f, bWild ? 68.f : 52.f));
    Tag->SetText(FText::FromString(Label));
    Tag->SetHorizontalAlignment(EHTA_Center);
    Tag->SetWorldSize(bWild ? 22.f : 18.f);
    Tag->SetTextRenderColor(Col.ToFColor(true));
    Tag->RegisterComponent();
    return A;
}

inline void ClearAll() {
    auto& S = Get();
    if (AActor* A = S.SummonedActor.Get()) A->Destroy();
    S.SummonedActor.Reset();
    S.SummonedUid.Reset();
    for (auto& W : S.Wild) {
        if (AActor* A = W.Actor.Get()) A->Destroy();
    }
    S.Wild.Reset();
    S.EligibleCountAtPlayer = 0;
}

inline bool TryCaptureNearestWild(const FVector& PlayerPos, double NowSec) {
    auto& S = Get();
    const auto* M = NRStoryMod::ActiveMod();
    if (!M || !NRCompanion::Enabled()) return false;
    int32 Best = INDEX_NONE;
    double BestDist = 2600.0; // 26m sphere throw range
    for (int32 I = 0; I < S.Wild.Num(); ++I) {
        AActor* A = S.Wild[I].Actor.Get();
        if (!IsValid(A)) continue;
        const double D = FVector::Dist2D(PlayerPos, A->GetActorLocation());
        if (D < BestDist) { BestDist = D; Best = I; }
    }
    if (Best == INDEX_NONE) {
        NREconomy::Get().Toast(TEXT("近くに野生怪異がいません（出現地域を確認: [F3] 人物・怪異）"), NowSec, 3.0);
        return false;
    }
    const int32 EntIdx = S.Wild[Best].EntityIdx;
    const float HpRatio = S.Wild[Best].HpRatio;
    const bool Ok = NRCompanion::CaptureWild(EntIdx, HpRatio, NowSec);
    if (Ok) {
        if (AActor* A = S.Wild[Best].Actor.Get()) A->Destroy();
        S.Wild.RemoveAt(Best);
    }
    return Ok;
}

inline void Tick(UWorld* W, APawn* Player, double Lat, double Lon, float Hour, double NowSec, float Delta) {
    auto& S = Get();
    if (!W || !Player || !NRCompanion::Enabled()) {
        if (S.SummonedActor.IsValid() || !S.Wild.IsEmpty()) ClearAll();
        return;
    }
    const FVector PPos = Player->GetActorLocation();
    const FRotator PRot = Player->GetActorRotation();

    // 1) Summoned 3D Companion Follow
    auto& CS = NRCompanion::Get();
    NRCompanion::FInstance* ActivePal = CS.bSummoned ? NRCompanion::SummonedCompanion() : nullptr;
    if (ActivePal) {
        if (!S.SummonedActor.IsValid() || S.SummonedUid != ActivePal->Uid) {
            if (AActor* Old = S.SummonedActor.Get()) Old->Destroy();
            const FVector SpawnAt = PPos + PRot.RotateVector(FVector(-95., 82., 75.));
            const FString Tag = FString::Printf(TEXT("%s Lv.%d"), *ActivePal->Name, ActivePal->Level);
            S.SummonedActor = SpawnVisualUnit(W, SpawnAt, Tag, ActivePal->Element, false);
            S.SummonedUid = ActivePal->Uid;
        }
        if (AActor* PalA = S.SummonedActor.Get()) {
            const float Bob = FMath::Sin(float(NowSec) * 3.1f) * 14.f;
            const FVector Goal = PPos + PRot.RotateVector(FVector(-105., 86., 78. + Bob));
            const double Dist = FVector::Dist(PalA->GetActorLocation(), Goal);
            const FVector Next = (Dist > 2400.) ? Goal : FMath::VInterpTo(PalA->GetActorLocation(), Goal, Delta, 6.0f);
            PalA->SetActorLocationAndRotation(Next, FRotator(0.f, PRot.Yaw, 0.f));
        }
    } else if (S.SummonedActor.IsValid()) {
        S.SummonedActor->Destroy();
        S.SummonedActor.Reset();
        S.SummonedUid.Reset();
    }

    // 2) Region-locked Wild Anomaly Spawning (only species eligible at current Lat/Lon/Hour!)
    if (NowSec >= S.NextRegionCheck) {
        S.NextRegionCheck = NowSec + 3.0;
        const TArray<int32> Eligible = NRStoryMod::EligibleEntitiesAt(Lat, Lon, Hour);
        S.EligibleCountAtPlayer = Eligible.Num();
        const auto* M = NRStoryMod::ActiveMod();
        FString Names;
        if (M) {
            for (int32 Idx : Eligible) {
                if (!Names.IsEmpty()) Names += TEXT(" / ");
                Names += M->Entities[Idx].Name;
            }
        }
        S.CurrentRegionSummary = Names.IsEmpty() ? TEXT("この地域に出現する怪異なし") : Names;

        // Despawn out-of-range or newly ineligible wild units
        for (int32 I = S.Wild.Num() - 1; I >= 0; --I) {
            AActor* A = S.Wild[I].Actor.Get();
            const bool TooFar = !IsValid(A) || FVector::Dist2D(PPos, A->GetActorLocation()) > 9500.0;
            const bool StillAllowed = Eligible.Contains(S.Wild[I].EntityIdx);
            if (TooFar || !StillAllowed) {
                if (IsValid(A)) A->Destroy();
                S.Wild.RemoveAt(I);
            }
        }

        // Spawn up to 3 wild region-locked units around the player
        if (M && S.Wild.Num() < 3 && !Eligible.IsEmpty() && NowSec >= S.NextSpawnCheck) {
            S.NextSpawnCheck = NowSec + 5.0;
            const int32 PickIdx = Eligible[FMath::RandRange(0, Eligible.Num() - 1)];
            const auto& Def = M->Entities[PickIdx];
            const float Ang = FMath::FRandRange(0.f, 360.f);
            const float Dist = FMath::FRandRange(1200.f, 2600.f);
            FVector Site = PPos + FRotator(0.f, Ang, 0.f).Vector() * Dist;
            FHitResult H;
            FCollisionQueryParams Q(SCENE_QUERY_STAT(NRWildSpawn), true, Player);
            if (W->LineTraceSingleByChannel(H, Site + FVector(0, 0, 900), Site - FVector(0, 0, 1200), ECC_Visibility, Q)) {
                Site = H.ImpactPoint + FVector(0.f, 0.f, 115.f);
            } else {
                Site.Z = PPos.Z + 115.f;
            }
            const FString Label = FString::Printf(TEXT("[野生] %s\n[Q] 捕獲"), *Def.Name);
            if (AActor* A = SpawnVisualUnit(W, Site, Label, Def.Element, true)) {
                FWildUnit Unit;
                Unit.Actor = A;
                Unit.EntityIdx = PickIdx;
                Unit.Name = Def.Name;
                Unit.Home = Site;
                Unit.HpRatio = FMath::FRandRange(0.20f, 0.65f);
                Unit.Phase = FMath::FRandRange(0.f, 6.28f);
                S.Wild.Add(MoveTemp(Unit));
            }
        }
    }

    // Gentle hover/orbit animation for active wild anomalies
    for (auto& U : S.Wild) {
        AActor* A = U.Actor.Get();
        if (!IsValid(A)) continue;
        U.Phase += Delta * 1.4f;
        const FVector Next = U.Home + FVector(FMath::Cos(U.Phase) * 90.f, FMath::Sin(U.Phase) * 90.f, FMath::Sin(U.Phase * 2.f) * 20.f);
        A->SetActorLocationAndRotation(Next, FRotator(0.f, FMath::RadiansToDegrees(U.Phase) + 90.f, 0.f));
    }
}

} // namespace NRCompanionWorld
