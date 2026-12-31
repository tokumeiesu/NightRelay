#pragma once
#include <cstdint>
#include <cmath>
namespace NRMeasuredStream {
// Cache targets, not hard VRAM caps: visible/required tiles may exceed them.
// Ground and original-color mesh always retain priority; supplementary layers
// are visual only and cannot starve initial ground certification.
enum class Role { Terrain, Primary, Feature, VisualOnly };
struct Budget { int loads; std::int64_t bytes; double sse; bool ancestors; bool siblings; };
constexpr std::int64_t MiB=1024*1024;
constexpr int MaxFeatures=5;
constexpr Budget For(Role role) {
 switch(role){
 case Role::Terrain: return {6,128*MiB,8.,true,false};
 case Role::Primary: return {8,384*MiB,4.,true,false};
 case Role::Feature: return {2,32*MiB,8.,false,false};
 case Role::VisualOnly: return {8,384*MiB,4.,false,false};
 }
 return {2,32*MiB,8.,false,false};
}
// Hysteresis: optional layers back off only after sustained frame pressure.
// Primary measured source keeps its original color and LOD target.
struct Pressure {
 bool limited=false; int streak=0;
 bool Update(double ms){if(!std::isfinite(ms)||ms<=0){streak=0;return false;}const bool change=limited?ms<25.:ms>40.;if(!change){streak=0;return false;}if(++streak<8)return false;streak=0;limited=!limited;return true;}
};
constexpr Budget FeatureBudget(bool limited){return limited?Budget{1,32*MiB,16.,false,false}:For(Role::Feature);}
constexpr bool CanStartFeature(bool groundReady,bool landing,bool held,int next,int total){
 return groundReady&&!landing&&!held&&next>=0&&next<total&&next<MaxFeatures;
}
}
