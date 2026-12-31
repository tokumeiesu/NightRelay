#pragma once
#include <cmath>
namespace NRRoadEvidence {
struct Row {
    double Width=0;
    int WidthQuality=0, Lanes=0, Direction=0;
    bool MappedTunnel=false;
};
inline bool WidthKnown(double w) { return std::isfinite(w)&&w>=1.&&w<=30.; }
inline bool LanesKnown(int n) { return n>=1&&n<=9; }
inline bool Drops(const Row& a,const Row& b) {
    return (a.MappedTunnel&&!b.MappedTunnel)||(a.WidthQuality>0&&WidthKnown(a.Width)&&(b.WidthQuality<a.WidthQuality||!WidthKnown(b.Width)))||
           (LanesKnown(a.Lanes)&&!LanesKnown(b.Lanes))||(a.Direction!=0&&b.Direction==0);
}
inline bool Changes(const Row& a,const Row& b) {
    if(Drops(a,b))return false;
    return (b.MappedTunnel&&!a.MappedTunnel)||(b.WidthQuality>0&&WidthKnown(b.Width)&&(a.WidthQuality==0||!WidthKnown(a.Width)||std::abs(a.Width-b.Width)>=.05-1e-9))||
           (LanesKnown(b.Lanes)&&a.Lanes!=b.Lanes)||(b.Direction!=0&&a.Direction!=b.Direction);
}
template<class Lookup>
inline bool Preserves(const Lookup& oldRows,const Lookup& nextRows) {
    for(const auto& [key,row]:oldRows){
        const auto it=nextRows.find(key);
        if(it==nextRows.end()||Drops(row,it->second))return false;
    }
    return true;
}
template<class Lookup>
inline bool CanReplace(bool sameWindow,bool fresh,bool safe,const Lookup& oldRows,const Lookup& nextRows) {
    if(!sameWindow||!fresh||!safe||nextRows.empty()||!Preserves(oldRows,nextRows))return false;
    for(const auto& [key,row]:oldRows)if(Changes(row,nextRows.find(key)->second))return true;
    return nextRows.size()>oldRows.size();
}
}