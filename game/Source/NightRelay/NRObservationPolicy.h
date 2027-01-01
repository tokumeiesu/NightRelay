#pragma once
#include <algorithm>
#include <cmath>
#include <string_view>
namespace NRObservation {
constexpr int MaxHints=384,MaxHintEdges=32;
// Footprints/heights and uniform aerial color cannot authorize a solid shell.
// Direct observed meshes never enter this proxy-generation policy.
enum class Appearance {Outline,ObservedFaces};
inline bool MeasuredAnchor(std::string_view proof,bool allowNC){
 return proof=="plateau:measuredHeight"||proof=="overture:height"||(allowNC&&proof=="gba:height");
}
inline Appearance AppearanceFor(bool registeredFacade,bool calibratedRPC){
 return (registeredFacade||calibratedRPC)?Appearance::ObservedFaces:Appearance::Outline;
}
inline bool HintPoint(double u,double v){return std::isfinite(u)&&std::isfinite(v)&&u>=-1&&u<=2&&v>=-1&&v<=2;}
inline bool HintEdge(double lengthCM){return std::isfinite(lengthCM)&&lengthCM>=20&&lengthCM<=36000;}
inline double ObstructionPost(double actualHeightCm){return std::isfinite(actualHeightCm)&&actualHeightCm>0?std::min(120.,actualHeightCm):0.;}
// First observed photogrammetry batch takes precedence; alternate after it rather
// than starving existing registered observations while a long view is streamed.
inline bool PrioritizePhotogrammetry(bool waiting,bool first,bool legacyWaiting,bool nextPhoto){
 return waiting&&(first||!legacyWaiting||nextPhoto);
}
}
