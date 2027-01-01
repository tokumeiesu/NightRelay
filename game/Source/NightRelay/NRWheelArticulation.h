#pragma once
#include "NRRoadCarMath.h"
#include "NRRoadQAPolicy.h"
namespace NRWheelArticulation {
inline double residual(const std::array<double,4>& h){
  return .25*std::abs(h[0]+h[3]-h[1]-h[2]);
}
inline NRRoadCar::Surface supported(const std::array<double,4>& h,const std::array<double,4>& up,bool sameTerrain,bool witnessed,double normalAgreement,double oldPitch=0.,double oldRoll=0.){
  const auto strict=NRRoadCar::Support(h,up);
  if(strict.supported||!sameTerrain||!witnessed||!std::isfinite(normalAgreement)||normalAgreement<.88)return strict;
  for(int i=0;i<4;++i)if(!std::isfinite(h[i])||!std::isfinite(up[i])||up[i]<.82)return strict;
  // A conservative 14cm suspension stroke per wheel relative to the best
  // rigid plane, not 56cm of step clearance or permission to cross a gap.
  const double travel=residual(h);
  if(travel>.14)return strict;
  const double fore=(h[0]+h[1]-h[2]-h[3])*.5,side=(h[1]+h[3]-h[0]-h[2])*.5;
  const auto range=std::minmax_element(h.begin(),h.end());
  if(*range.second-*range.first>.98||std::abs(fore)>.80)return strict;
  const double pitch=std::atan2(fore,2.46),roll=std::atan2(side,1.24);
  // Only an already fitted chassis can follow a continuous measured bank.
  // Stronger coplanarity than the twist path, no cross-layer inference, and
  // the very same pose and angle limits as the full swept chassis below.
  if(std::abs(side)>.47){
    constexpr double Deg=57.29577951308232;
    if(normalAgreement<.95||travel>.04||oldRoll*(-roll)<=0.||std::abs(oldRoll)<18.1||
       !NRRoadQA::ContinueMeasuredBank(oldPitch,oldRoll,pitch*Deg,-roll*Deg))return strict;
  }
  return {(h[0]+h[1]+h[2]+h[3])*.25,pitch,roll,true};
}
}
