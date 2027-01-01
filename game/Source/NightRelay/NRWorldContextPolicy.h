#pragma once
#include <array>
#include <cmath>
#include <algorithm>
namespace NRWorldContext {
constexpr int Extent=16384;
// Continuous Z14 coordinates, matching the game projection but available to
// road intake regardless of where its .inl is included in the Unreal TU.
struct Projected {double x,y;};
inline Projected WebMercator14(double latitude,double longitude){
 constexpr double pi=3.14159265358979323846;
 if(!std::isfinite(latitude)||!std::isfinite(longitude))return {0.,-1.};
 const double radians=std::clamp(latitude,-85.,85.)*(pi/180.);
 return {(longitude+180.)/360.*Extent,(1.-std::asinh(std::tan(radians))/pi)*.5*Extent};
}

struct Tile {int x=-1,y=-1; constexpr bool valid()const{return x>=0&&x<Extent&&y>=0&&y<Extent;} constexpr bool operator==(Tile b)const{return x==b.x&&y==b.y;} constexpr bool operator!=(Tile b)const{return !(*this==b);} };
inline Tile At(double x,double y){if(!std::isfinite(x)||!std::isfinite(y)||y<0||y>=Extent)return {};x=std::fmod(x,Extent);if(x<0)x+=Extent;return {int(std::floor(x)),int(std::floor(y))};}
inline Tile Ahead(double x,double y,double px,double py){auto c=At(x,y),p=At(px,py);if(!c.valid()||!p.valid())return {};int dx=std::abs(c.x-p.x);if(std::min(dx,Extent-dx)>1||std::abs(c.y-p.y)>1||p==c)return {};return p;}
enum class Kind{None,Roads,Places};
struct Job{Kind kind=Kind::None;Tile tile;};
struct Entry{Tile tile;double due=0,used=0;int failures=0;};
class Scheduler {
 std::array<Entry,64> roads{}; Entry places{}; bool placesReady=false;
 Entry& Road(Tile t,double now){for(auto& e:roads)if(e.tile==t){e.used=now;return e;}auto* p=&roads[0];for(auto& e:roads){if(!e.tile.valid()){p=&e;break;}if(e.used<p->used)p=&e;}*p={t,0,now,0};return *p;}
 static void Record(Entry& e,bool ok,double now){e.used=now;if(ok){e.failures=0;e.due=now+600.;}else{e.failures=std::min(4,e.failures+1);e.due=now+15.*(1<<(e.failures-1));}}
public:
 void Move(Tile t){if(places.tile!=t){places={t,0,0,0};placesReady=false;}}
 void ResetPlaces(){places={};placesReady=false;}
 Job Select(Tile center,Tile ahead,double now){if(!center.valid()||!std::isfinite(now))return {};Move(center);if(now>=Road(center,now).due)return {Kind::Roads,center};if(!placesReady&&now>=places.due)return {Kind::Places,center};if(ahead.valid()&&ahead!=center&&now>=Road(ahead,now).due)return {Kind::Roads,ahead};return {};}
 void Finish(Job j,bool ok,double now){if(!j.tile.valid()||!std::isfinite(now))return;if(j.kind==Kind::Roads)Record(Road(j.tile,now),ok,now);else if(j.kind==Kind::Places&&places.tile==j.tile){Record(places,ok,now);placesReady=ok;}}
};
// Runtime display only: neither a place point nor a ground sample proves entrance access.
inline double DistanceMeters(double lat,double lon,double lat2,double lon2){constexpr double r=0.017453292519943295;const double dl=std::remainder(lon2-lon,360.)*r,dp=(lat2-lat)*r;const double h=std::sin(dp/2)*std::sin(dp/2)+std::cos(lat*r)*std::cos(lat2*r)*std::sin(dl/2)*std::sin(dl/2);return 12742000.*std::asin(std::sqrt(std::clamp(h,0.,1.)));}
}
