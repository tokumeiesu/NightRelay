#pragma once
#include "NRTunnelCut.h"

// A portal ramp can bend and change width. Clip by the actual four deck
// corners, including their joint mitres. Interpolate DEM height and photo UV.
namespace NRRoadTrench {
using NRTunnel::Poly;
using NRTunnel::Vertex;
struct Cut {
    std::array<Vertex,4> p{};
    double left=0,top=0,right=0,bottom=0;
    // Optional 3-D half spaces in the local map frame.
    // Legacy ramp cuts have no height limits. A bore only removes triangles
    // inside its lining, preserving the hill and any roads above or below it.
    struct Plane {
        double x,y,z,d;
        double eval(const Vertex& v)const{return x*v.x+y*v.y+z*v.z+d;}
    };
    std::vector<Plane> limits;
    bool daylight=true;
    double distance(int i,const Vertex& q) const {
        if(i>=4)return limits[i-4].eval(q);
        const auto& a=p[i]; const auto& b=p[(i+1)%4];
        return (b.x-a.x)*(q.y-a.y)-(b.y-a.y)*(q.x-a.x);
    }
    bool prepare() {
        left=right=p[0].x; top=bottom=p[0].y;
        for(int i=0;i<4;++i){
            if(!std::isfinite(p[i].x)||!std::isfinite(p[i].y)||distance(i,p[(i+2)%4])<=.1)return false;
            left=std::min(left,p[i].x); right=std::max(right,p[i].x);
            top=std::min(top,p[i].y); bottom=std::max(bottom,p[i].y);
        }
        return right-left<=100000.&&bottom-top<=100000.;
    }
    bool overlaps(double x0,double y0,double x1,double y1)const{
        return x1>left&&x0<right&&y1>top&&y0<bottom;
    }
    // A half-plane split produces at most one additional convex polygon per edge.
    static double surfaceArea(const Poly& P){
        if(P.size()<3)return 0.;
        double Sum=0.;
        const auto& A=P.front();
        for(std::size_t I=2;I<P.size();++I){
            const auto& B=P[I-1];const auto& C=P[I];
            const double X=(B.y-A.y)*(C.z-A.z)-(B.z-A.z)*(C.y-A.y);
            const double Y=(B.z-A.z)*(C.x-A.x)-(B.x-A.x)*(C.z-A.z);
            const double Z=(B.x-A.x)*(C.y-A.y)-(B.y-A.y)*(C.x-A.x);
            Sum+=std::sqrt(X*X+Y*Y+Z*Z)*.5;
        }
        return Sum;
    }
    void subtract(const Poly& original,std::vector<Poly>& result,bool Spatial=false)const{
        const int count=4+int(limits.size());
        for(int i=0;i<count;++i){
            if(std::none_of(original.begin(),original.end(),[&](const Vertex& q){return distance(i,q)>.001;})){
                result.push_back(original);return;
            }
        }
        Poly part=original;
        for(int i=0;i<count&&part.size()>=3;++i){
            Poly outside,inside;
            for(std::size_t j=0;j<part.size();++j){
                const auto& a=part[j];const auto& b=part[(j+1)%part.size()];
                const double x=distance(i,a),y=distance(i,b);
                if(x<=0.)outside.push_back(a);
                if(x>=0.)inside.push_back(a);
                if((x<0&&y>0)||(x>0&&y<0)){
                    const auto q=a.lerp(b,x/(x-y));inside.push_back(q);outside.push_back(q);
                }
            }
            if(outside.size()>=3&&(Spatial?surfaceArea(outside):NRTunnel::area(outside))>.001)result.push_back(std::move(outside));
            part=std::move(inside);
        }
    }
};
}
