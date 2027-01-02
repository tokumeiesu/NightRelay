#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>
#include <utility>

// Work in centimetres in the road plane. Heights and UVs are evaluated only
// after a face has won its footprint. Decks on other levels never enter this
// operation. This file has no UE dependencies so the seam rules are testable.
namespace NRPavementCut {
struct Point { double x,y; };
using Triangle=std::array<Point,3>;
using Polygon=std::vector<Point>;
using Pieces=std::vector<Polygon>;
inline double side(Point a,Point b,Point p) {
    return (b.x-a.x)*(p.y-a.y)-(b.y-a.y)*(p.x-a.x);
}
inline bool same(Point a,Point b) {
    return std::abs(a.x-b.x)<.001 && std::abs(a.y-b.y)<.001;
}
inline void append(Polygon& loop,Point p) {
    if(loop.empty() || !same(loop.back(),p))loop.push_back(p);
}
inline void finish(Polygon& loop) {
    if(loop.size()>1 && same(loop.front(),loop.back()))loop.pop_back();
}
template<class Shape> inline double twiceArea(const Shape& loop) {
    double a=0.;
    for(size_t i=2;i<loop.size();++i)a+=side(loop[0],loop[i-1],loop[i]);
    return a;
}
// Positive area overlap only. Neighbouring quads that merely share a seam
// must not fragment one another. The tolerance is a distance in cm.
template<class A,class B> inline bool separates(const A& a,const B& b) {
    const double sign=twiceArea(a)>=0.?1.:-1.;
    Point prev=a.back();
    for(const Point cur:a) {
        const double eps=.001*(std::abs(cur.x-prev.x)+std::abs(cur.y-prev.y));
        bool inside=false;
        for(const Point p:b) if(sign*side(prev,cur,p)>eps){inside=true;break;}
        if(!inside)return true;
        prev=cur;
    }
    return false;
}
template<class A,class B> inline bool overlaps(const A& a,const B& b) {
    return !separates(a,b) && !separates(b,a);
}
// Split a convex subject against the three supporting half-planes. Once
// outside an edge a piece is ours, so it is never split by the other edges.
template<class Shape> inline void subtractShape(Pieces& pieces,const Shape& clip) {
    if(clip.size()<3 || std::abs(twiceArea(clip))<.01)return;
    const double sign=twiceArea(clip)>=0.?1.:-1.;
    for(size_t k=pieces.size();k-- > 0;){
        if(!overlaps(pieces[k],clip))continue;
        Polygon current;
        current.swap(pieces[k]);
        if(k+1!=pieces.size())pieces[k].swap(pieces.back());
        pieces.pop_back();
        for(size_t edge=0;edge<clip.size() && current.size()>=3;++edge) {
            const Point a=clip[edge],b=clip[(edge+1)%clip.size()];
            Polygon outside,inside;
            outside.reserve(current.size()+1);inside.reserve(current.size()+1);
            Point p=current.back();
            double dp=sign*side(a,b,p);
            for(Point q:current) {
                const double dq=sign*side(a,b,q);
                if((dp<0.)!=(dq<0.)){
                    const double t=dp/(dp-dq);
                    const Point cut{p.x+(q.x-p.x)*t,p.y+(q.y-p.y)*t};
                    append(inside,cut);append(outside,cut);
                }
                append(dq<0.?outside:inside,q);
                p=q;dp=dq;
            }
            finish(outside);finish(inside);
            if(outside.size()>=3 && std::abs(twiceArea(outside))>.04)pieces.push_back(std::move(outside));
            current.swap(inside);
        }
    }
}
inline void subtract(Pieces& pieces,const Triangle& clip){subtractShape(pieces,clip);}
} // namespace NRPavementCut
