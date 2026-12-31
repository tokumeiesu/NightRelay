#pragma once
#include "NRRoadPatch.h"
namespace NRObstruction {
// A candidate is NOT proof of an unwanted object. Never change visual geometry or disable original collision.
inline bool IsolatedRise(const NRRoadPatch::Sample& center,const std::array<NRRoadPatch::Sample,4>& edges,double reference){
    if(!center.hit||!std::isfinite(center.z)||!std::isfinite(center.up)||center.up<.9||center.up>1.001)return false;
    const auto base=NRRoadPatch::Evaluate({},edges,reference,.5,true,false);
    if(!base.valid)return false;
    const double rise=center.z-base.z;
    return rise>=.12&&rise<=.35&&std::abs(center.z-reference)<=.35;
}
}
