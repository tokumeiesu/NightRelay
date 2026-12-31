#pragma once
// Pure math used by the HUD and portable regression test. Orthographic globe,
// with continuously scaled radius, uses the same forward/inverse for all zooms.
#include <cmath>
#include <algorithm>
namespace NRMapProjection {
constexpr double Pi=3.14159265358979323846;
struct Point {double x,y,z;};
struct Geo {double lat,lon;};
inline double rad(double v){return v*Pi/180.;}
inline double deg(double v){return v*180./Pi;}
inline double wrap(double lon){return std::fmod(std::fmod(lon+180.,360.)+360.,360.)-180.;}
inline double radius(double base,double zoom){return base*(.81+.19*std::clamp(zoom/2.,0.,1.))*std::pow(2.,zoom);}
inline Point forward(double lat,double lon,double centerLat,double centerLon){double a=rad(lat),b=rad(wrap(lon-centerLon)),c=rad(centerLat);return {std::cos(a)*std::sin(b),std::cos(c)*std::sin(a)-std::sin(c)*std::cos(a)*std::cos(b),std::sin(c)*std::sin(a)+std::cos(c)*std::cos(a)*std::cos(b)};}
inline Geo inverse(double x,double y,double centerLat,double centerLon){double z=std::sqrt(std::max(0.,1.-x*x-y*y)),c=rad(centerLat);return {deg(std::asin(std::clamp(y*std::cos(c)+z*std::sin(c),-1.,1.))),wrap(centerLon+deg(std::atan2(x,z*std::cos(c)-y*std::sin(c))))};}
}
namespace NRMapProjection {
// Find the north-up view center that keeps a geographic anchor under a screen point.
// If the cursor leaves the disk or a pole makes that constraint impossible, keep the previous center.
inline bool anchoredCenter(Geo anchor,double x,double y,Geo old,Geo& result){
 if(x*x+y*y>=1.-1e-10)return false;
 const double z=std::sqrt(1.-x*x-y*y),m=std::hypot(y,z);
 if(m<1e-10)return false;
 const double q=std::sin(rad(anchor.lat))/m;if(std::abs(q)>1.+1e-10)return false;const double a=std::asin(std::clamp(q,-1.,1.)),phi=std::atan2(y,z);
 double best=1e9;bool found=false;for(double b:{a,Pi-a,-Pi-a}){double c=deg(b-phi);if(c< -89.9||c>89.9)continue;double l=wrap(anchor.lon-deg(std::atan2(x,z*std::cos(rad(c))-y*std::sin(rad(c)))));auto p=forward(anchor.lat,anchor.lon,c,l);if(p.z<0||std::hypot(p.x-x,p.y-y)>1e-7)continue;double score=std::abs(c-old.lat)+std::abs(wrap(l-old.lon))*.01;if(score<best){best=score;result={c,l};found=true;}}return found;
}
inline double fade(double seconds){double t=std::clamp(seconds/.35,0.,1.);return t*t*(3.-2.*t);}
}

namespace NRMapProjection {
// Shared design-unit boundaries for the map marker, map panel and action.
constexpr double MapHeader=56.,MapFooter=136.;
constexpr double RecenterRight=26.,RecenterWidth=146.,RecenterTop=12.,RecenterHeight=32.;
inline bool recenterHit(double x,double y,double width){
 return x>=width-RecenterRight-RecenterWidth&&x<=width-RecenterRight&&y>=RecenterTop&&y<=RecenterTop+RecenterHeight;
}
inline bool validGeo(Geo p){
 return std::isfinite(p.lat)&&std::isfinite(p.lon)&&std::abs(p.lat)<=90.&&std::abs(p.lon)<=180.;
}
enum class PlayerMarkerKind { Unavailable,Position,Offscreen,Behind };
struct PlayerMarker {
 PlayerMarkerKind kind=PlayerMarkerKind::Unavailable;
 double x=0.,y=0.,dx=0.,dy=0.; // screen units; direction only has meaning if hasDirection.
 bool hasDirection=false;
};
inline PlayerMarker playerMarker(Geo here,Geo ahead,bool hasAhead,Geo center,double r,double width,double height){
 if(!validGeo(here)||!validGeo(center)||!std::isfinite(r)||r<=0.||!std::isfinite(width)||!std::isfinite(height))
   return {};
 const auto p=forward(here.lat,here.lon,center.lat,center.lon);
 if(p.z<=1.e-9)return {PlayerMarkerKind::Behind};
 const double left=15.,right=width-15.,top=MapHeader+15.,bottom=height-MapFooter-15.;
 const double x=width*.5+r*p.x,y=height*.48-r*p.y;
 if(right<=left||bottom<=top||!std::isfinite(x)||!std::isfinite(y))return {};
 if(x<left||x>right||y<top||y>bottom){
  const double ox=(left+right)*.5,oy=(top+bottom)*.5;
  const double vx=x-ox,vy=y-oy,len=std::hypot(vx,vy);
  if(!std::isfinite(len)||len<=0.)return {};
  const double edge=std::max(std::abs(vx)/(right-left),std::abs(vy)/(bottom-top))*2.;
  return {PlayerMarkerKind::Offscreen,ox+vx/edge,oy+vy/edge,vx/len,vy/len,true};
 }
 PlayerMarker out{PlayerMarkerKind::Position,x,y};
 if(hasAhead&&validGeo(ahead)){
  const auto q=forward(ahead.lat,ahead.lon,center.lat,center.lon);
  const double dx=q.x-p.x,dy=p.y-q.y,len=std::hypot(dx,dy);
  if(len>1.e-10&&std::isfinite(len)){out.dx=dx/len;out.dy=dy/len;out.hasDirection=true;}
 }
 return out;
}
}

namespace NRMapProjection {
struct LabelRect{double x0,y0,x1,y1;};
inline bool overlaps(LabelRect a,LabelRect b){
 return a.x0<b.x1&&b.x0<a.x1&&a.y0<b.y1&&b.y0<a.y1;
}
inline bool mapLabelBox(double x,double y,double textWidth,double width,double height,bool left,LabelRect& out){
 if(!std::isfinite(x)||!std::isfinite(y)||!std::isfinite(textWidth)||!std::isfinite(width)||!std::isfinite(height)||textWidth<=0.||textWidth>240.)return false;
 if(x<5.||x>width-5.||y<MapHeader+25.||y>height-MapFooter-6.)return false;
 const double origin=left?x-textWidth-9.:x+9.;
 out={origin-3.,y-9.,origin+textWidth+3.,y+9.};
 return out.x0>=5.&&out.x1<=width-5.&&out.y0>=MapHeader+25.&&out.y1<=height-MapFooter-6.;
}
}
