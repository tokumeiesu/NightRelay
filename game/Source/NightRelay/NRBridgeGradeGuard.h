#pragma once
#include <algorithm>
#include <cmath>
namespace NRBridgeGrade {
inline constexpr double VehicleMarginCm=400.;
inline constexpr double BlendWidthCm=1200.;
inline double Weight(double X,double Y,double AX,double AY,double BX,double BY,double HalfWidth){
    const double DX=BX-AX,DY=BY-AY;
    const double Along=std::clamp(((X-AX)*DX+(Y-AY)*DY)/std::max(1.,DX*DX+DY*DY),0.,1.);
    const double Edge=std::hypot(X-AX-DX*Along,Y-AY-DY*Along)-HalfWidth-VehicleMarginCm;
    const double F=std::clamp(Edge/BlendWidthCm,0.,1.);
    return F*F*(3.-2.*F);
}
}
