// A tiny math-only adapter executes the real visual detail emitter without Unreal.
#include <cassert>
#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <limits>
#include <vector>
#include <iostream>
using int32=std::int32_t;
struct FVector2D{
 double X=0,Y=0;
 FVector2D(double x=0,double y=0):X(x),Y(y){}
 static const FVector2D ZeroVector;
};
const FVector2D FVector2D::ZeroVector{};
struct FVector{
 double X=0,Y=0,Z=0;
 FVector(double x=0,double y=0,double z=0):X(x),Y(y),Z(z){}
 FVector operator+(const FVector& o)const{return {X+o.X,Y+o.Y,Z+o.Z};}
 FVector operator-(const FVector& o)const{return {X-o.X,Y-o.Y,Z-o.Z};}
 bool IsNearlyZero()const{return X*X+Y*Y+Z*Z<1.e-14;}
 double Dot(const FVector& b)const{return X*b.X+Y*b.Y+Z*b.Z;}
 FVector GetSafeNormal()const{
  if(IsNearlyZero())return {};
  double n=std::sqrt(Dot(*this));return {X/n,Y/n,Z/n};
 }
 static FVector CrossProduct(FVector a,FVector b){
  return {a.Y*b.Z-a.Z*b.Y,a.Z*b.X-a.X*b.Z,a.X*b.Y-a.Y*b.X};
 }
};
struct FLinearColor{
 float R,G,B,A;
 FLinearColor(float r,float g,float b,float a):R(r),G(g),B(b),A(a){}
 FLinearColor& operator*=(float f){R*=f;G*=f;B*=f;A*=f;return *this;}
};
template<class T> struct List:std::vector<T>{
 int32 Num()const{return int32(this->size());}
 void Append(std::initializer_list<T> add){this->insert(this->end(),add);}
};
struct FNRMeshData{
 List<FVector> V,N;
 List<int32> I;
 void Vertex(FVector p,FVector n,FVector2D,FLinearColor c,FVector t){
  assert(std::isfinite(p.X+p.Y+p.Z)&&std::abs(n.Dot(n)-1)<1.e-6);
  assert(std::abs(n.Dot(t))<1.e-6&&c.A==1);
  V.push_back(p);N.push_back(n);
 }
 void check()const{
  assert(!V.empty()&&V.size()==N.size()&&I.size()%3==0);
  for(size_t k=0;k<I.size();k+=3){
   int a=I[k],b=I[k+1],c=I[k+2];
   assert(a>=0&&b>=0&&c>=0&&a<V.Num()&&b<V.Num()&&c<V.Num());
   const auto normal=FVector::CrossProduct(V[b]-V[a],V[c]-V[a]);
   assert(normal.Dot(N[a])<0);
  }
 }
};
#include "../Source/NightRelay/NRSceneDetail.inl"
int main(){
 for(int i=0;i<128;++i){
  FVector2D lower,upper;
  assert(NRSceneDetail::RPCUV(i,0.,1.,lower)&&NRSceneDetail::RPCUV(i,1.,0.,upper));
  assert(lower.X*1024==i%16*64+2&&lower.Y*1024==i/16*64+2);
  assert((upper.X-lower.X)*1024==60&&(upper.Y-lower.Y)*1024==60);
 }
 FVector2D assigned;
 assert(!NRSceneDetail::RPCUV(128,0,.5,assigned));
 assert(!NRSceneDetail::RPCUV(12.5,1,.4,assigned));
 assert(!NRSceneDetail::RPCUV(4,-.5,.5,assigned));
 assert(NRSceneDetail::RPCPanelOffset(.8,.5,.5)==80);
 assert(NRSceneDetail::RPCPanelOffset(-.8,.5,.5)==-80);
 assert(NRSceneDetail::RPCPanelOffset(.8,0,.5)==0&&NRSceneDetail::RPCPanelOffset(.8,1,.5)==0);
 assert(NRSceneDetail::RPCPanelOffset(.8,.5,0)==0&&NRSceneDetail::RPCPanelOffset(.8,.5,1)==0);
 assert(NRSceneDetail::RPCPanelOffset(2,.5,.5)==0);
 assert(NRSceneDetail::RPCBand(.70)==0&&NRSceneDetail::RPCBand(.81)==1&&
        NRSceneDetail::RPCBand(.85)==2&&NRSceneDetail::RPCBand(.94)==3);
 assert(NRSceneDetail::RPCBand(1.)<0);
 double LocalDepth[NRSceneDetail::RPCDepthCount]{};
 LocalDepth[3*9+2]=.9;LocalDepth[3*9+6]=-.75;
 assert(NRSceneDetail::RPCDepthValid(LocalDepth));
 assert(NRSceneDetail::RPCGridOffset(LocalDepth,.25,.5)==90);
 assert(NRSceneDetail::RPCGridOffset(LocalDepth,.75,.5)==-75);
 assert(NRSceneDetail::RPCGridOffset(LocalDepth,0,.5)==0);
 assert(NRSceneDetail::RPCGridOffset(LocalDepth,.5,1)==0);
 assert(NRSceneDetail::RPCGridOffset(LocalDepth,.25-.0625,.5)==45);
 LocalDepth[0]=.1;assert(!NRSceneDetail::RPCDepthValid(LocalDepth));
 LocalDepth[0]=0;LocalDepth[2*9+1]=1.2001;assert(!NRSceneDetail::RPCDepthValid(LocalDepth));
 LocalDepth[2*9+1]=std::numeric_limits<double>::quiet_NaN();assert(!NRSceneDetail::RPCDepthValid(LocalDepth));

 std::cout << "PASS matched face atlas bounds, roughness fallback and fixed facade panel boundaries" << std::endl;

 using namespace NRSceneDetail;
 FVector2D q;
 assert(!FinishUV(-1,0,0,q)&&!FinishUV(2048,0,0,q)&&!FinishUV(.1,0,0,q));
 assert(!FinishUV(1,0,std::numeric_limits<double>::quiet_NaN(),q));
 for(int slot=0;slot<2048;++slot)for(int u=0;u<=1;++u)for(int v=0;v<=1;++v){
  assert(FinishUV(slot,u,v,q));
  assert(q.X*1024-slot%32*32>=2&&q.X*1024-slot%32*32<=30);
  assert(q.Y*1024-slot/32*16>=2&&q.Y*1024-slot/32*16<=14);
 }
 const FLinearColor color(.3f,.6f,.2f,1);
 assert(RpcSilhouettePoint(.3,.4,7.,30,104,50));
 assert(!RpcSilhouettePoint(0.,.4,7.,30,104,50));
 assert(!RpcSilhouettePoint(.3,.4,10.1,30,104,50));
 assert(!RpcSilhouettePoint(.3,.4,2.,30,-1,50));
 FNRMeshData street;
 assert(RpcSilhouetteTriangle(street,{0,0,300},{30,40,300},{30,0,300},color,color,color));
 assert(!RpcSilhouetteTriangle(street,{0,0,0},{5,5,5},{10,10,10},color,color,color));
 street.check();assert(street.I.Num()==3);

 FNRMeshData raised;
 RoofObject(raised,{10,20,30},850,630,260,color,true);
 raised.check();assert(raised.V.size()<=40);
 FNRMeshData invalid;
 RoofObject(invalid,{},1300,630,260,color,true);
 assert(invalid.V.empty());

 for(bool close:{true,false})for(int i=0;i<200;++i){
  FNRMeshData d;Crown(d,{15,28,-100},200+(i*79)%3800,50+i*2,color,.723*i,close);
  d.check();assert(d.V.size()<260);
  FNRMeshData props;RoofObject(props,{},80+i,90+i,100+i,color,close);
  props.check();assert(props.V.size()<=40);
 }
 std::cout<<"PASS 2048 atlas UV rectangles; visual crown and roof meshes, LOD, winding and normals\n";
}
