#pragma once
#include <algorithm>
#include <cmath>

namespace NRBuildingWindowHandoff {
constexpr double ProbeCm=22000.;
constexpr int MaxRows=64;
struct Snapshot {
    double OldEdgeCm, SpeedCmPerSecond;
    int ResidentNear, IncomingNear, ActiveVisuals;
    bool bExplicitWarp, bComparableFrames;
};
inline double ServiceMargin(double Speed){
    return std::max(32000.,std::min(80000.,10000.+6.*std::max(0.,Speed)));
}
inline bool NeedsRecenter(double Edge,double Speed){return !std::isfinite(Edge)||Edge<=ServiceMargin(Speed);}
inline bool ShouldHold(const Snapshot& S){
    if(S.bExplicitWarp||!S.bComparableFrames||!std::isfinite(S.OldEdgeCm)||
       !std::isfinite(S.SpeedCmPerSecond)||S.OldEdgeCm<=ServiceMargin(S.SpeedCmPerSecond)||
       S.ResidentNear<8||S.ActiveVisuals<4||S.IncomingNear<0)return false;
    // Compare the same geographic neighbourhood, not a regional total.
    // A failed or sparse update cannot erase known nearby buildings while
    // there is enough supported ground ahead to retry.
    return S.IncomingNear<3||(S.ResidentNear>=18&&S.IncomingNear*3<S.ResidentNear);
}
inline double WrappedTiles(double Delta,double Period=16384.){
    return std::remainder(Delta,Period);
}
}
