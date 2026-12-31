#pragma once
#include "NRHUDMath.h"

// Pixel and design-unit transforms are shared by rendering, touch and the mouse.
namespace NRDash {
using NRHUDMath::P;
struct Layout {
    double s, w, h;
    explicit Layout(double width,double height) :
        s(std::clamp(std::min(width/1280.,height/720.),.2,4.)),w(width/s),h(height/s) {}
    static constexpr double left=21.5, radarWidth=278, radarHeight=154;
    static constexpr double radarPlayerY=.754;
    double top() const {return h-radarHeight-17.;}
    bool radarHit(double x,double y) const {
        return x/s>=left && x/s<=left+radarWidth && y/s>=top() && y/s<=top()+radarHeight;
    }
    static constexpr double Tray=305.,Gutter=267.;
    int equipmentHit(double mx,double my)const{
        const double x=mx/s-w*.5,y=my/s-h*.5;
        if(x>=Gutter&&x<Gutter+Tray){
            if(y>=-145.&&y<-93.)return 6;
            if(y>=-88.&&y<-36.)return 7;
            if(y>=179.&&y<222.)return x<Gutter+Tray*.5?11:12;
        }
        if(x<=-Gutter&&x>-Gutter-Tray&&y>=-145.&&y<44.){
            const int index=int((y+145.)/63.);
            if(index<3&&y+145.-index*63.<58.)return 8+index;
        }
        return gearHit(mx,my);
    }
    // Clockwise from the top. The center and outer ring are deliberately inert.
    int gearHit(double x,double y) const {
        const double xx=x/s-w*.5, yy=y/s-h*.5;
        const double r=std::hypot(xx,yy);
        if(!(r>=108 && r<=226)) return -1;
        return int(NRHUDMath::Heading(std::atan2(xx,-yy)*57.29577951308232+30.)/60.)%6;
    }
};
struct Projection {
    double cs,sn,span,halfX,halfY;
    Projection(double yaw,double radius):cs(std::cos(yaw*.017453292519943295)),sn(std::sin(yaw*.017453292519943295)),span(radius),halfX(108),halfY(63){}
    // Input east and negative north. The vehicle always points up.
    P project(P point) const {
        const double k=halfX/span;
        return {(cs*point.x+sn*point.y)*k,(cs*point.y-sn*point.x)*k};
    }
    bool clip(P& a,P& b) const {
        const double k=halfX/halfY;
        a.y*=k; b.y*=k;
        if(!NRHUDMath::Clip(a,b,halfX))return false;
        a.y/=k; b.y/=k;return true;
    }
    P edge(P a,double inset=7) const {
        const double scale=std::max(1.,std::max(std::abs(a.x)/(halfX-inset),std::abs(a.y)/(halfY-inset)));
        return {a.x/scale,a.y/scale};
    }
};
inline double progress(int step,int total,bool finished){
    return finished?1.:total>1?std::clamp((step-1.)/(total-1.),0.,.999):0.;
}
}
