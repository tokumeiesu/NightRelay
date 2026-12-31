#pragma once
#include <cmath>
namespace NRLODPolicy {
inline bool Relevant(bool samePawn,bool sameEpoch,double age,double distanceSquared){return samePawn&&sameEpoch&&std::isfinite(age)&&age>=0&&age<=3.&&std::isfinite(distanceSquared)&&distanceSquared>=0&&distanceSquared<=300.*300.;}
inline bool Promote(bool allContactsVerified,bool oldSupportsPawn){return allContactsVerified&&!oldSupportsPawn;}
}
