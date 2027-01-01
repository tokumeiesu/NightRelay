#pragma once
#include <algorithm>
#include <cmath>
namespace NRPathMath {
struct Point {double X,Y;};
inline double Distance(Point A,Point B){return std::hypot(A.X-B.X,A.Y-B.Y);}
inline double Steering(Point F,Point D){double L=std::hypot(D.X,D.Y),N=std::hypot(F.X,F.Y);if(L<1e-9||N<1e-9)return 0;return std::clamp(std::atan2(F.X*D.Y-F.Y*D.X,F.X*D.X+F.Y*D.Y)/.75,-1.,1.);}
inline double CornerSpeed(Point A,Point B,Point C,double Limit){double U=Distance(A,B),V=Distance(B,C);if(U<1e-6||V<1e-6)return 0;double Cos=std::clamp(((B.X-A.X)*(C.X-B.X)+(B.Y-A.Y)*(C.Y-B.Y))/(U*V),-1.,1.);return std::min(Limit,Limit*std::max(.15,(1+Cos)*.5));}
struct Projection {double Along=0,Total=0,Error=0;int Segment=0;};
inline Projection Project(const Point* Points,int Count,Point P){Projection R;R.Error=1e30;for(int I=1;I<Count;++I){Point A=Points[I-1],B=Points[I];double DX=B.X-A.X,DY=B.Y-A.Y,L=std::hypot(DX,DY);if(L<1e-8)continue;double T=std::clamp(((P.X-A.X)*DX+(P.Y-A.Y)*DY)/(L*L),0.,1.);double E=Distance(P,{A.X+T*DX,A.Y+T*DY});if(E<R.Error){R.Error=E;R.Along=R.Total+T*L;R.Segment=I;}R.Total+=L;}return R;}
inline bool NearMode(bool physical,double distance){return std::isfinite(distance)&&distance>=0&&distance<=(physical?120.:80.);}
}
