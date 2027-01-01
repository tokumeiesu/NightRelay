#pragma once
#include "CoreMinimal.h"

// Single source of truth for real-time road corridor grouping around the player.
// Pairs divided carriageways, detects center tram reservations, anchors sidewalks
// to the road-edge datum, and promotes steep footbridge spans to stairs.
// Coordinates and widths are in centimetres in the active local tangent plane.
namespace NRRoadCorridor {
constexpr double MaxGapCm = 1950.0;        // Max edge-to-edge gap between twin carriageways (19.5 m)
constexpr double MaxCenterCm = 4200.0;     // Max center-to-center distance (42 m, covers double-track tram boulevards)
constexpr double MinAlignDot = 0.87;       // ~29.5 deg tolerance for curved urban boulevards
constexpr double FlushGapCm = 65.0;        // Gaps narrower than 65 cm fuse flush as a single asphalt surface
constexpr double SidewalkCurbRiseCm = 12.0;
constexpr double SidewalkMaxCrossSlope = 0.03;
constexpr double AutoStairMinDropCm = 24.0;
constexpr double AutoStairMinSlope = 0.12; // 12% grade (~6.8 deg) -> render real stairs with treads/risers/stringers

enum class EInfill : uint8 {
    None,
    FlushSeam,
    RaisedMedian,
    TramReservation,
    IntersectionFlush
};

inline bool IsCompatiblePair(double WidthAM, double WidthBM, bool FastA, bool FastB, bool AveA, bool AveB, bool bConfirmedOppose) {
    const double MinW = FMath::Min(WidthAM, WidthBM);
    const double MaxW = FMath::Max(WidthAM, WidthBM);
    if (MinW < 2.8) return false;
    if (bConfirmedOppose) return MaxW <= MinW * 2.8;
    if (!(FastA || AveA) || !(FastB || AveB)) return false;
    return MinW >= 3.2 && MaxW <= MinW * 2.35;
}

inline bool ComputeParallelGap(
    const FVector2D& Point, const FVector2D& Axis, const FVector2D& OutNormal, double HalfSelfCm,
    const FVector2D& OtherA, const FVector2D& OtherB, double HalfOtherCm,
    double& OutGapCm, double& OutCenterDistCm)
{
    const FVector2D Delta = OtherB - OtherA;
    const double Len = Delta.Size();
    if (Len < 20.0) return false;
    const FVector2D OtherDir = Delta / Len;
    if (FMath::Abs(FVector2D::DotProduct(Axis, OtherDir)) < MinAlignDot) return false;
    const double T = FMath::Clamp(FVector2D::DotProduct(Point - OtherA, OtherDir) / Len, 0.0, 1.0);
    const FVector2D Closest = FMath::Lerp(OtherA, OtherB, T);
    // Require genuine longitudinal overlap while tolerating staggered parallel bridge ends.
    const double AlongOff = FMath::Abs(FVector2D::DotProduct(Closest - Point, Axis));
    if (AlongOff > 650.0) return false;
    const double SignedCenter = FVector2D::DotProduct(Closest - Point, OutNormal);
    if (SignedCenter <= 0.0 || SignedCenter > MaxCenterCm) return false;
    const double Gap = SignedCenter - HalfSelfCm - HalfOtherCm;
    if (Gap < -80.0 || Gap > MaxGapCm) return false;
    OutGapCm = Gap;
    OutCenterDistCm = SignedCenter;
    return true;
}

// Shared single source of truth for wide national/trunk/arterial road sidewalks on both ground and bridges.
// Expressways (motorway) are excluded; general trunk national roads (国道) and wide arterials always receive outer sidewalks.
inline double NationalSidewalkWidthCm(double WidthM, bool bMotorway, bool bTrunk, bool bAvenue) {
    if (bMotorway || WidthM < 3.35) return 0.0;
    if (bTrunk || WidthM >= 9.0) return FMath::Clamp(WidthM * 30.0, 272.0, 348.0);
    if (bAvenue && WidthM >= 5.0) return FMath::Clamp(WidthM * 32.0, 175.0, 280.0);
    return 0.0;
}

inline double FootwayWidth(double WidthM,bool Motorway,bool Trunk,bool Avenue,bool Residential,double Hint){
    if(Motorway||Hint==-1.)return 0.;
    if(Hint>0.)return FMath::Clamp(Hint,90.,540.);
    const double Main=NationalSidewalkWidthCm(WidthM,false,Trunk,Avenue);
    if(Main>0.)return Main;
    if(Hint==-2.)return FMath::Clamp(WidthM*28.,135.,252.);
    if(Residential&&WidthM>=5.4)return FMath::Clamp(WidthM*24.,128.,205.);
    return 0.;
}

// Compute outer sidewalk elevation tightly anchored to the verified road-edge datum.
// Prevents floating brick ribbons when a road is cut into a steep hillside.
inline double ClampedSidewalkOuterZ(double RoadEdgeZ, double RawTerrainZ, double WidthCm, double CurbRiseCm = SidewalkCurbRiseCm) {
    const double Base = RoadEdgeZ + CurbRiseCm;
    const double MaxDelta = FMath::Clamp(WidthCm * SidewalkMaxCrossSlope, 2.0, 12.0);
    return Base + FMath::Clamp(RawTerrainZ - Base, -MaxDelta, MaxDelta);
}

inline bool NeedsAutoStairs(double LengthCm, double DeltaZCm) {
    return LengthCm >= 40.0 && FMath::Abs(DeltaZCm) >= AutoStairMinDropCm &&
           FMath::Abs(DeltaZCm) / FMath::Max(1.0, LengthCm) >= AutoStairMinSlope;
}

inline EInfill ClassifyInfill(double GapCm, bool bHasTram, bool bIntersection) {
    if (bIntersection) return EInfill::IntersectionFlush;
    if (bHasTram) return EInfill::TramReservation;
    if (GapCm < FlushGapCm) return EInfill::FlushSeam;
    if (GapCm <= MaxGapCm) return EInfill::RaisedMedian;
    return EInfill::None;
}

inline int32 PriorityRank(const FString& Category) {
    if (Category == TEXT("motorway") || Category == TEXT("motorway_link")) return 6;
    if (Category == TEXT("trunk") || Category == TEXT("trunk_link")) return 5;
    if (Category == TEXT("primary") || Category == TEXT("primary_link")) return 4;
    if (Category == TEXT("secondary") || Category == TEXT("secondary_link")) return 3;
    if (Category == TEXT("tertiary") || Category == TEXT("tertiary_link")) return 2;
    if (Category == TEXT("residential") || Category == TEXT("living_street") || Category == TEXT("unclassified")) return 1;
    return 0;
}

// Single source of truth for lane count: trust mapped DeckLanes whenever available
// instead of inflating widths with Width / 3.15 (which doubled urban dashed lines).
inline int32 EffectiveLaneCount(double WidthM, int32 DeckLanes, bool bDividedOrOneWay) {
    if (bDividedOrOneWay) {
        if (DeckLanes >= 1) return FMath::Clamp(DeckLanes, 1, 5);
        if (WidthM < 5.2) return 1;
        return FMath::Clamp(FMath::RoundToInt((WidthM - 1.2) / 3.6), 1, 5);
    }
    if (DeckLanes >= 4) return (DeckLanes >= 6) ? 6 : 4;
    if (DeckLanes >= 1) return 2;
    if (WidthM >= 15.6) return 6;
    if (WidthM >= 11.4) return 4;
    if (WidthM >= 5.2) return 2;
    return 1;
}
} // namespace NRRoadCorridor
