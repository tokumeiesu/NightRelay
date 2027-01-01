#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
namespace NRTerrainAppearance {
struct RGB { double r,g,b; };
inline double unit(double x){return std::clamp(x,0.,1.);}
inline double mix(double a,double b,double f){return a+(b-a)*f;}
inline RGB mix(RGB a,RGB b,double f){return {mix(a.r,b.r,f),mix(a.g,b.g,f),mix(a.b,b.b,f)};}
inline double grad(std::int64_t x,std::int64_t y){
 auto h=std::uint32_t(x)*0x9e3779b1u+std::uint32_t(y)*0x85ebca77u+0x632be59bu;
 h^=h>>16;h*=0x7feb352du;h^=h>>15;h*=0x846ca68bu;h^=h>>16;return double(h>>8)/16777215.;
}
inline double noise(double x,double y){
 const auto ix=static_cast<std::int64_t>(std::floor(x)),iy=static_cast<std::int64_t>(std::floor(y));
 double a=x-ix,b=y-iy;a=a*a*(3.-2.*a);b=b*b*(3.-2.*b);
 return mix(mix(grad(ix,iy),grad(ix+1,iy),a),mix(grad(ix,iy+1),grad(ix+1,iy+1),a),b);
}
// Artistic, photo-less terrain only: slope and measured relief lead, and
// geographically anchored broad variation avoids obvious repeated bands.
inline RGB tint(double east,double south,double normalZ,double roughness){
 const double slope=std::sqrt(std::max(0.,1.-unit(normalZ)*unit(normalZ)));
 const double broad=noise(east*8.3,south*8.3),detail=noise(east*39.7+17.2,south*39.7+8.1);
 const double exposure=unit((slope-.13)*1.54+unit(roughness)*.49);
 const RGB quiet=mix({.091,.111,.074},{.136,.146,.105},.75*broad+.25*detail);
 const RGB rock=mix({.167,.152,.131},{.212,.200,.177},.67*broad+.33*detail);
 return mix(quiet,rock,exposure);
}
}
