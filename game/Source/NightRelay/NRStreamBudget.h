#pragma once
namespace NRStreamBudget {
constexpr double RoadSeconds=.0015, BuildingSeconds=.002;
constexpr int RoadVertices=4096;
inline bool BatchFits(int used,int required){return used>=0&&required>0&&(used==0||used+required<=RoadVertices*2);}
// Every source segment has at most 1000 subdivisions. Never starve a valid segment.
inline bool RoadFits(int existing,int steps){return existing>=0&&steps>=1&&steps<=1000&&existing<=RoadVertices-2*(steps+1);}
// Strict separation only: retain edge-touching geometry for clipping.
inline bool Overlaps(double a,double b,double c,double d,double l,double t,double r,double bot){return !(c<l||a>r||d<t||b>bot);}
// First fill missing imagery with cheap base tiles, then initial detail, then upgrades.
inline int PhotoPriority(bool detail,bool resident){return resident?2:detail?1:0;}
}
