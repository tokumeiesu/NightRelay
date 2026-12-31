#pragma once
#include <array>
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace NRPhotogrammetry {
constexpr int MaxFaces=3072, MaxAnchors=12, MinAnchors=4, UploadFaces=96, AtlasSlots=3, MaxUploads=32, MaxSections=MaxUploads*(1+AtlasSlots);
constexpr int AtlasMaxSide=1600, AtlasMaxPixels=1600000, AtlasMaxBytes=8*1024*1024;
// Publication limits are distinct from the per-pair processing window.
constexpr int MaxObservationCandidates=480, MaxOriginalObservations=48, MaxObservationPairs=32, MaxObservationDates=48;
inline bool WholeCount(double n,int min,int max){
 return std::isfinite(n)&&n>=min&&n<=max&&n==std::floor(n);
}
inline bool ValidObservationCounts(double candidates,double registered,double attempted,double contributed){
 return WholeCount(candidates,0,MaxObservationCandidates)&&WholeCount(registered,0,MaxOriginalObservations)&&
        WholeCount(attempted,0,MaxOriginalObservations)&&WholeCount(contributed,0,MaxOriginalObservations)&&
        contributed!=1&&contributed<=attempted&&attempted<=registered&&registered<=candidates;
}
struct Coord {double u,v,h;};
struct Point {double x,y,z;}; // metres; independent of engine handedness
struct UV {double u,v;};
inline int AtlasSlot(double s){return std::isfinite(s)&&s>=0&&s<AtlasSlots&&s==std::floor(s)?int(s):-1;}
inline bool AtlasShape(int width,int height){return width>=16&&height>=16&&width<=AtlasMaxSide&&height<=AtlasMaxSide&&width*height<=AtlasMaxPixels;}
inline bool TextureFace(const UV (&a)[3]){
 for(const auto& p:a)if(!std::isfinite(p.u)||!std::isfinite(p.v)||p.u<0||p.u>1||p.v<0||p.v>1)return false;
 return std::abs((a[1].u-a[0].u)*(a[2].v-a[0].v)-(a[2].u-a[0].u)*(a[1].v-a[0].v))>1e-12;
}
struct Bounds {double west,south,east,north;};
struct Anchor {double x,y,shift;};
struct Datum {double shift=0;bool verified=false;int inliers=0;double span=0.,area=0.,median=0.;};
// Missing streamed terrain is not a bad geodetic registration. A small
// finite retry budget prevents a waiting patch monopolising mesh batches.
enum class DatumState {Unchecked, AwaitingTerrain, Ready, NoControls, Disagrees, TerrainTimeout};
constexpr int DatumMaxProbes=4;
constexpr double MaxLaserDatumShiftM=65.;
struct DatumRetry {
 DatumState state=DatumState::Unchecked;
 double waitUntil=0., probeAt=0.;
 std::uint64_t revision=0;
 int attempts=0, seen=0;
 bool Due(double now,std::uint64_t terrainRevision)const{
  return state==DatumState::Unchecked||(state==DatumState::AwaitingTerrain&&attempts<DatumMaxProbes&&
         (now>=waitUntil||(terrainRevision!=revision&&now>=probeAt+.5)));
 }
 void Observe(bool verified,int usable,int eligible,double now,std::uint64_t terrainRevision){
  ++attempts;seen=usable;probeAt=now;revision=terrainRevision;
  if(verified){state=DatumState::Ready;return;}
  if(eligible<MinAnchors){state=DatumState::NoControls;return;}
  // Four live controls were available: do not turn a failed datum/coverage
  // check into a relaxed acceptance. A changed input descriptor resets this.
  if(usable>=MinAnchors){state=DatumState::Disagrees;return;}
  if(attempts>=DatumMaxProbes){state=DatumState::TerrainTimeout;return;}
  state=DatumState::AwaitingTerrain;waitUntil=now+(attempts==1?1.:attempts==2?3.:8.);
 }
 bool Terminal()const{return state==DatumState::NoControls||state==DatumState::Disagrees||state==DatumState::TerrainTimeout;}
};
inline bool OriginalRgbProof(bool knownMethod,double faces,int actual){
 return knownMethod&&std::isfinite(faces)&&actual>=1&&actual<=MaxFaces&&faces==actual;
}
inline bool SurveyPhotoColour(bool providerRgb,bool roofOnly,int index,int roofFaces){
 return index>=0&&(providerRgb||(roofOnly&&index<roofFaces));
}
enum class WallFusion { Independent, Withhold, Rgb, Atlas };
inline WallFusion WallFusionFor(int matches,bool exactId,bool registeredStereo,bool originalRgb,bool opaqueAtlas,double maxOff) {
 if(matches==0)return WallFusion::Independent;
 if(matches!=1||!exactId||!registeredStereo||!std::isfinite(maxOff)||maxOff<0.)return WallFusion::Withhold;
 if(opaqueAtlas&&maxOff<=.32)return WallFusion::Atlas;
 if(originalRgb&&maxOff<=.16)return WallFusion::Rgb;
 return WallFusion::Withhold;
}
enum class Appearance { Reject, Survey, OriginalRgb, OriginalAtlas };
inline Appearance AppearanceFor(bool survey,bool originalRgb,bool atlasReady,bool verifiedOpaque){
 if(survey)return Appearance::Survey;
 if(atlasReady&&(originalRgb||verifiedOpaque))return Appearance::OriginalAtlas;
 return originalRgb?Appearance::OriginalRgb:Appearance::Reject;
}
inline bool Vertex(Coord p){
 return std::isfinite(p.u)&&std::isfinite(p.v)&&std::isfinite(p.h)&&p.u>=0&&p.u<=1&&p.v>=0&&p.v<=1&&p.h>=-500&&p.h<=10000;
}
inline bool Byte(double x){return std::isfinite(x)&&x>=0&&x<=255&&x==std::floor(x);}
inline bool Intersects(Bounds a,Bounds b){return a.east>=b.west&&b.east>=a.west&&a.north>=b.south&&b.north>=a.south;}
inline Bounds Box(const Coord (&p)[3]){
 return {std::min({p[0].u,p[1].u,p[2].u}),std::min({p[0].v,p[1].v,p[2].v}),
         std::max({p[0].u,p[1].u,p[2].u}),std::max({p[0].v,p[1].v,p[2].v})};
}
struct Facade {Point vertices[3]{},outward{};double maxOff=0.;bool aligned=false;};
// Snap only little, nearly vertical observed panels onto one witnessed wall.
inline Facade AlignFacade(const Point (&p)[3],Point a,Point b,double wallTop,double side){
 Facade f;
 const double dx=b.x-a.x,dy=b.y-a.y,L=std::hypot(dx,dy);
 if(!std::isfinite(L)||L<.6||!std::isfinite(wallTop)||(side!=1.&&side!=-1.))return f;
 const double tx=dx/L,ty=dy/L,nx=side*ty,ny=-side*tx;
 const Point u{p[1].x-p[0].x,p[1].y-p[0].y,p[1].z-p[0].z},v{p[2].x-p[0].x,p[2].y-p[0].y,p[2].z-p[0].z};
 const Point w{u.y*v.z-u.z*v.y,u.z*v.x-u.x*v.z,u.x*v.y-u.y*v.x};
 const double n=std::hypot(w.x,w.y,w.z);
 if(!std::isfinite(n)||n<.001||std::abs(w.z/n)>.22||std::abs((w.x*nx+w.y*ny)/n)<.90)return f;
 double lo=L,hi=0.,minZ=wallTop,maxZ=-10001.;
 for(int i=0;i<3;++i){
  const double off=(p[i].x-a.x)*nx+(p[i].y-a.y)*ny,t=(p[i].x-a.x)*tx+(p[i].y-a.y)*ty;
  if(!std::isfinite(off)||!std::isfinite(t)||!std::isfinite(p[i].z)||std::abs(off)>.32||t<.05||t>L-.05||
      p[i].z<a.z+(b.z-a.z)*t/L+.05||p[i].z>wallTop-.08)return Facade{};
  // Move along the side normal only. Elevation and photographic UVs are unchanged.
  f.vertices[i]={a.x+tx*t+nx*.015,a.y+ty*t+ny*.015,p[i].z}; f.maxOff=std::max(f.maxOff,std::abs(off));
  lo=std::min(lo,t);hi=std::max(hi,t);minZ=std::min(minZ,p[i].z);maxZ=std::max(maxZ,p[i].z);
 }
 f.outward={nx,ny,0.};
 f.aligned=(hi-lo)>=.25&&(maxZ-minZ)>=.30;
 return f;
}
// An overlay must not paint over trusted geometry where its image is masked.
// Check every texel in its sampling footprint, conservatively over its UV box
// and a one-pixel bilinear guard. Packed coverage costs <=200kB per atlas.
inline bool OpaqueFace(const UV (&uv)[3],int width,int height,const std::uint8_t* bits,int count){
 if(!AtlasShape(width,height)||!TextureFace(uv)||!bits||count!=(width*height+7)/8)return false;
 auto boxLo=[](double a,double b,double c,int extent){return std::max(0,int(std::floor(std::min({a,b,c})*extent))-1);};
 auto boxHi=[](double a,double b,double c,int extent){return std::min(extent-1,int(std::floor(std::max({a,b,c})*extent))+1);};
 const int x0=boxLo(uv[0].u,uv[1].u,uv[2].u,width),x1=boxHi(uv[0].u,uv[1].u,uv[2].u,width);
 const int y0=boxLo(uv[0].v,uv[1].v,uv[2].v,height),y1=boxHi(uv[0].v,uv[1].v,uv[2].v,height);
 if((x1-x0+1)*(y1-y0+1)>4096)return false;
 for(int y=y0;y<=y1;++y)for(int x=x0;x<=x1;++x){const int i=y*width+x;if(!(bits[i/8]&(1u<<(i%8))))return false;}
 return true;
}
// For a verified facade only: keep even a single native visible texel inside
// its projected triangle. The opaque material uses per-face RGB in masked gaps.
inline bool SparseFacadeTexels(const UV (&tri)[3],int width,int height,const std::uint8_t* bits,int count){
 if(!AtlasShape(width,height)||!TextureFace(tri)||!bits||count!=(width*height+7)/8)return false;
 const auto cross=[](const UV& a,const UV& b,const UV& p){return (b.u-a.u)*(p.v-a.v)-(b.v-a.v)*(p.u-a.u);};
 const int x0=std::max(0,int(std::floor(std::min({tri[0].u,tri[1].u,tri[2].u})*width)));
 const int y0=std::max(0,int(std::floor(std::min({tri[0].v,tri[1].v,tri[2].v})*height)));
 const int x1=std::min(width-1,int(std::floor(std::max({tri[0].u,tri[1].u,tri[2].u})*width)));
 const int y1=std::min(height-1,int(std::floor(std::max({tri[0].v,tri[1].v,tri[2].v})*height)));
 if((x1-x0+1)*(y1-y0+1)>4096||x0>x1||y0>y1)return false;
 for(int y=y0;y<=y1;++y)for(int x=x0;x<=x1;++x){
  const int i=y*width+x;if(!(bits[i/8]&(1u<<(i%8))))continue;
  const UV p{(x+.5)/width,(y+.5)/height};
  const double a=cross(tri[0],tri[1],p),b=cross(tri[1],tri[2],p),c=cross(tri[2],tri[0],p);
  if((a>=0&&b>=0&&c>=0)||(a<=0&&b<=0&&c<=0))return true;
 }
 return false;
}
inline bool FacadeReviewGroundMask(double code){
 return std::isfinite(code)&&code>=11.&&code<=16.&&code==std::floor(code);
}
inline int Quota(double frameMs){return !std::isfinite(frameMs)||frameMs>28?12:frameMs>18?24:48;}
inline bool Accept(Point a,Point b,Point c,const double (&aboveGround)[3]){
 // No fake curtains across invalid depth gaps, no near-zero triangles. Use
 // all three dimensions so a genuine vertical face isn't rejected.
 auto length=[](Point p,Point q){return std::hypot(p.x-q.x,p.y-q.y,p.z-q.z);};
 for(double h:aboveGround)if(!std::isfinite(h)||h<-.35||h>38.)return false;
 for(double e:{length(a,b),length(b,c),length(c,a)})if(!std::isfinite(e)||e<.025||e>24.)return false;
 const Point u{b.x-a.x,b.y-a.y,b.z-a.z},v{c.x-a.x,c.y-a.y,c.z-a.z};
 return std::hypot(u.y*v.z-u.z*v.y,u.z*v.x-u.x*v.z,u.x*v.y-u.y*v.x)>=.001;
}
inline Datum Align(bool sameDatum,const Anchor* points,int n){
 if(sameDatum)return {0,true};
 if(!points||n<MinAnchors||n>MaxAnchors)return {};
 std::array<double,MaxAnchors> ordered{};
 for(int i=0;i<n;++i){
  if(!std::isfinite(points[i].x)||!std::isfinite(points[i].y)||!std::isfinite(points[i].shift)||std::abs(points[i].shift)>120.)return {};
  ordered[i]=points[i].shift;
 }
 std::sort(ordered.begin(),ordered.begin()+n);
 const double median=(ordered[(n-1)/2]+ordered[n/2])/2.;
 int inliers=0;double span=0,area=0;
 for(int i=0;i<n;++i)if(std::abs(points[i].shift-median)<=.45){
  ++inliers;
  for(int j=0;j<i;++j)if(std::abs(points[j].shift-median)<=.45){
   const double x=points[j].x-points[i].x,y=points[j].y-points[i].y;
   span=std::max(span,std::hypot(x,y));
   for(int k=0;k<j;++k)if(std::abs(points[k].shift-median)<=.45)
    area=std::max(area,std::abs(x*(points[k].y-points[i].y)-y*(points[k].x-points[i].x)));
  }
 }
 const bool valid=inliers>=MinAnchors&&inliers*5>=n*4&&span>=18.&&area>=36.;
 return {valid?median:0.,valid,inliers,span,area,median};
}
// These photos and terrain are already in the same orthometric datum.
 // A plausible shared shift is not permission to change the altitude.
inline Datum AlignLocalOrthometric(bool sameTerrain,const Anchor* points,int n){
 if(!sameTerrain||!points||n<MinAnchors||n>MaxAnchors)return {};
 auto result=Align(false,points,n);
 std::array<double,MaxAnchors> residual{};
 for(int i=0;i<n;++i){
  if(!std::isfinite(points[i].shift))return {};
  residual[i]=std::abs(points[i].shift);
 }
 std::sort(residual.begin(),residual.begin()+n);
 if(std::abs(result.median)>.75||residual[(9*n+9)/10-1]>2.)result.verified=false;
 result.shift=0.;
 return result;
}
// Evaluation only: require live terrain across the intended patch but
// do not fit a ground-height offset. The mesh must remain non-colliding.
inline Datum AlignLocalVisual(bool sameTerrain,const Anchor* points,int n){
 if(!sameTerrain||!points||n<MinAnchors||n>MaxAnchors)return {};
 std::array<Anchor,MaxAnchors> positions{};
 for(int i=0;i<n;++i){
  if(!std::isfinite(points[i].shift))return {};
  positions[i]={points[i].x,points[i].y,0.};
 }
 return Align(false,positions.data(),n);
}
// Mixed terrain is not promoted to JGD. For rendering only, independently
// sampled anchors must cover the patch and agree on a small datum offset.
inline Datum AlignMixedRegionalVisual(const Anchor* points,int n){
 if(!points||n<MinAnchors||n>MaxAnchors)return {};
 auto shape=AlignLocalVisual(true,points,n);if(!shape.verified)return {};
 std::array<double,MaxAnchors> ordered{};
 for(int i=0;i<n;++i)ordered[i]=points[i].shift;
 std::sort(ordered.begin(),ordered.begin()+n);
 const double median=(ordered[(n-1)/2]+ordered[n/2])*.5;
 if(!std::isfinite(median)||std::abs(median)>6.)return {};
 std::array<double,MaxAnchors> error{};
 for(int i=0;i<n;++i)error[i]=std::abs(points[i].shift-median);
 std::sort(error.begin(),error.begin()+n);
 if(error[(9*n+9)/10-1]>3.5)return {};
 shape.shift=median;shape.median=median;return shape;
}
inline bool VisualPlacement(double count,double median,double spread,double offset){
 return WholeCount(count,5,12)&&std::isfinite(median)&&std::abs(median)<=45.&&
        std::isfinite(spread)&&spread>=0.&&spread<=10.&&std::isfinite(offset)&&
        std::abs(offset)<=45.&&std::abs(median+offset)<.002;
}
inline bool LocalVisualProof(double points,double blocks,double median,double p90,double xy,double image){
 return WholeCount(points,4,300)&&WholeCount(blocks,3,int(points))&&
        std::isfinite(median)&&std::abs(median)<=80.&&std::isfinite(p90)&&p90>=0.&&p90<=120.&&
        std::isfinite(xy)&&xy>=0.&&xy<=8.&&std::isfinite(image)&&image>=0.&&image<=1.4;
}
inline bool LocalGroundProof(double points,double blocks,double median,double p90,double xy,double image){
 return WholeCount(points,12,300)&&WholeCount(blocks,4,int(points))&&
        std::isfinite(median)&&std::abs(median)<=.75&&std::isfinite(p90)&&p90>=0.&&p90<=2.&&
        std::isfinite(xy)&&xy>=0.&&xy<=2.&&std::isfinite(image)&&image>=0.&&image<=.67;
}
// Professional survey is checked at ingestion against a geodetic DEM,
// then aligned independently against the terrain that is actually drawn.
inline bool LaserProof(double roof,double wall,double checks,int count,int anchors){
 return std::isfinite(roof)&&std::isfinite(wall)&&std::isfinite(checks)&&roof>=3.&&roof<=3000.&&wall>=0.&&wall<=380.&&
  std::floor(roof)==roof&&std::floor(wall)==wall&&roof+wall==count&&count<=3000&&checks==anchors&&anchors>=MinAnchors&&anchors<=MaxAnchors;
}
// A verified official JGD archive has an independent dense DEM holdout.
// In mixed regional terrain it is not safe to vertically shift the archive
// to a minority of live terrain cells. Keep zero shift, and gate each building
// against nearby agreeing live controls before rendering.
inline Datum AlignOfficialArchive(const Anchor* anchors,int n){
 if(!anchors||n<8||n>MaxAnchors)return {};
 auto fit=Align(false,anchors,n);
 fit.shift=0.;
 fit.verified=fit.inliers>=8&&fit.inliers*3>=2*n&&std::abs(fit.median)<=.3&&fit.span>=80.&&fit.area>=1500.;
 return fit;
}
inline bool OfficialArchiveFootprint(const Anchor* anchors,int n,double x,double y){
 if(!anchors||n<8||n>MaxAnchors||!std::isfinite(x)||!std::isfinite(y))return false;
 double good=1e9,bad=1e9;
 for(int i=0;i<n;++i){
  if(!std::isfinite(anchors[i].x)||!std::isfinite(anchors[i].y)||!std::isfinite(anchors[i].shift))return false;
  const double d=std::hypot(anchors[i].x-x,anchors[i].y-y);
  if(std::abs(anchors[i].shift)<=.45)good=std::min(good,d);
  else bad=std::min(bad,d);
 }
 return good<=85.&&bad>good+10.;
}

inline Datum AlignLaser(const Anchor* points,int n){
 auto fit=Align(false,points,n);
 if(fit.verified&&std::abs(fit.shift)>MaxLaserDatumShiftM){fit.verified=false;fit.shift=0.;}
 return fit;
}
}
