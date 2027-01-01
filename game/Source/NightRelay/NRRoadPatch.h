#pragma once
#include <array>
#include <cmath>
#include <algorithm>
namespace NRRoadPatch {
// Metres, local road-aligned coordinates. Reference is independent surveyed ground.
// Center and 4 adjacent ray hits from the SAME observed mesh/LOD, not raw DEM alone.
struct Sample { bool hit=false; double z=0,up=0; };
struct Patch { bool valid=false; double z=0; bool hole=false; std::array<double,4> edges{}; };
inline Patch Evaluate(const Sample& center,const std::array<Sample,4>& edges,double reference,double spacing,bool roadConfirmed,bool protectedFeature){
 if(!roadConfirmed||protectedFeature||!std::isfinite(reference)||!std::isfinite(spacing)||spacing<.2||spacing>1.)return {};
 double lo=edges[0].z,hi=lo,sum=0;for(auto e:edges){if(!e.hit||!std::isfinite(e.z)||!std::isfinite(e.up)||e.up<.9||e.up>1.001||std::abs(e.z-reference)>.35)return {};lo=std::min(lo,e.z);hi=std::max(hi,e.z);sum+=e.z;}
 const double target=sum*.25;if(hi-lo>spacing*.25||std::abs(target-reference)>.15)return {};
 // Reject a real step / large gap. Do not patch walls or multi-level geometry.
 if(center.hit){if(!std::isfinite(center.z)||!std::isfinite(center.up)||center.up<.65||center.up>1.001||std::abs(center.z-reference)>.35)return {};const double d=std::abs(center.z-target);if(d<.12||d>.35||!(center.z<lo||center.z>hi))return {};}
 return {true,target,!center.hit,{edges[0].z,edges[1].z,edges[2].z,edges[3].z}};
}
// Additive collision repair only: never suppress or cut the source mesh.
inline Patch Fillable(const Sample& center,const std::array<Sample,4>& edges,double reference,double spacing,bool roadConfirmed,bool protectedFeature){
 auto patch=Evaluate(center,edges,reference,spacing,roadConfirmed,protectedFeature);
 if(!patch.valid||(!patch.hole&&!(center.z<patch.z&&center.up>=.9)))return {};
 return patch;
}
}
