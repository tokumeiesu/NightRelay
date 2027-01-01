#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
namespace NRRecovery {
enum class Height {ShadowEstimate, PhotoEstimate, Floors, MappedHeight, RelativeLaser, Invalid};
enum class Roof {PhotoColor, PhotoRidge, LaserFit, Invalid};
inline bool Eligible(bool marked,bool visualOnly,bool mappedOptical,bool mappedLaser,bool currentPhoto,
        Height source,Roof shape,double height,bool roofColor,bool wallColor){
    if(!marked||!visualOnly||mappedOptical==mappedLaser||!std::isfinite(height)||!wallColor||shape==Roof::Invalid)return false;
    if(mappedLaser)return source==Height::RelativeLaser&&shape==Roof::LaserFit&&height>=2.15&&height<=95.;
    if(!currentPhoto||!roofColor||shape==Roof::LaserFit)return false;
    switch(source){
        case Height::ShadowEstimate:return height>=2.5&&height<=160.;
        case Height::PhotoEstimate:return height>=2.5&&height<=26.;
        case Height::Floors:return height>=3.&&height<=39.;
        case Height::MappedHeight:return height>=2.4&&height<=160.;
        case Height::RelativeLaser:return height>=2.4&&height<=65.;
        default:return false;
    }
}
// The verified laser height is relative measurements. Losing absolute
// registration does not validate its measured mesh, but an independently
// current roof photograph can still support a separately labelled visual.
// Width alone never proves a building height. An independently checked
// image perimeter can bound that one fallback; real ground is verified in UE.
inline bool GroundedEnvelope(bool opticalColour,bool surfaceColour,bool roofJoins,
                             Height source,bool confirmedPerimeter){
    if(!roofJoins||(!opticalColour&&!surfaceColour)||source==Height::Invalid)return false;
    if(source==Height::PhotoEstimate||source==Height::ShadowEstimate)return opticalColour&&confirmedPerimeter;
    return source==Height::Floors||source==Height::MappedHeight||source==Height::RelativeLaser;
}
// Independent measured fit can supplement only the unobserved roof.
inline bool MeasuredRidge(double height,double peak,double rise,double samples,double residual){
    return std::isfinite(height)&&std::isfinite(peak)&&std::isfinite(rise)&&std::isfinite(samples)&&std::isfinite(residual)&&
        height>=2.15&&height<=95.&&std::abs(peak-height)<=2.&&rise>=.38&&rise<=4.&&peak-rise>=1.5&&
        samples>=9.&&samples<=160.&&samples==std::floor(samples)&&residual>=0.&&residual<=1.35;
}
inline bool MeasuredPlane(double height,double peak,double rise,double samples,double residual,double coverage){
    return std::isfinite(height)&&std::isfinite(peak)&&std::abs(peak-height)<2.75&&
        rise>=.24&&rise<=5.&&peak-rise>=1.75&&samples>=10.&&samples<=360.&&samples==std::floor(samples)&&
        residual>=0.&&residual<=.35&&coverage>=.45&&coverage<=1.1;
}
enum class OnSite {Protect, WallsOnly, RelativePhoto};
inline OnSite ResolveOnSite(bool measuredRoofCommitted,bool anyObservedOverlap,bool unfinished,bool currentRoofImage){
    if(unfinished)return OnSite::Protect;
    if(measuredRoofCommitted)return OnSite::WallsOnly;
    if(anyObservedOverlap||!currentRoofImage)return OnSite::Protect;
    return OnSite::RelativePhoto;
}
struct Point{double u,v;};
struct Bounds{
    double u0=std::numeric_limits<double>::infinity(),v0=std::numeric_limits<double>::infinity(),
        u1=-std::numeric_limits<double>::infinity(),v1=-std::numeric_limits<double>::infinity();
};
inline void Add(Bounds& b,Point a){b.u0=std::min(b.u0,a.u);b.v0=std::min(b.v0,a.v);b.u1=std::max(b.u1,a.u);b.v1=std::max(b.v1,a.v);}
inline double Cross(Point a,Point b,Point c){return (b.u-a.u)*(c.v-a.v)-(b.v-a.v)*(c.u-a.u);}
inline bool Inside(const Point* p,int n,Point q){
    bool inside=false;
    for(int i=0,j=n-1;i<n;j=i++){
        auto a=p[i],b=p[j];
        if(std::abs(Cross(a,b,q))<1e-10&&q.u>=std::min(a.u,b.u)-1e-8&&q.u<=std::max(a.u,b.u)+1e-8&&
           q.v>=std::min(a.v,b.v)-1e-8&&q.v<=std::max(a.v,b.v)+1e-8)return true;
        if((a.v>q.v)!=(b.v>q.v)&&q.u<(b.u-a.u)*(q.v-a.v)/(b.v-a.v)+a.u)inside=!inside;
    }
    return inside;
}
inline bool Footprint(const Point* p,int n,const int* tris,int count,double span){
    if(!p||!tris||n<3||n>32||count!=3*(n-2)||!std::isfinite(span)||span<15.||span>400.)return false;
    for(int i=0;i<n;++i)if(!std::isfinite(p[i].u)||!std::isfinite(p[i].v)||p[i].u<-.35||p[i].u>1.35||p[i].v<-.35||p[i].v>1.35)return false;
    double area=0.;
    for(int i=0;i<n;++i){
        Point a=p[i],b=p[(i+1)%n];
        if(std::hypot(b.u-a.u,b.v-a.v)*span<.12)return false;
        area+=a.u*b.v-a.v*b.u;
        for(int j=i+2;j<n;++j){
            if(i==0&&j==n-1)continue;
            const auto c=p[j],d=p[(j+1)%n];
            if(std::max(a.u,b.u)+1e-9<std::min(c.u,d.u)||std::max(c.u,d.u)+1e-9<std::min(a.u,b.u)||
               std::max(a.v,b.v)+1e-9<std::min(c.v,d.v)||std::max(c.v,d.v)+1e-9<std::min(a.v,b.v))continue;
            const double x=Cross(a,b,c),y=Cross(a,b,d),u=Cross(c,d,a),v=Cross(c,d,b);
            if(x*y<=0.&&u*v<=0.)return false;
        }
    }
    const double sq=std::abs(area)*span*span*.5;
    if(sq<4.||sq>18000.)return false;
    double covered=0.;std::uint8_t links[32][32]{};
    for(int i=0;i<count;i+=3){
        const int i0=tris[i],i1=tris[i+1],i2=tris[i+2];
        if(i0<0||i0>=n||i1<0||i1>=n||i2<0||i2>=n)return false;
        const auto a=p[i0],b=p[i1],c=p[i2];const double d=Cross(a,b,c);
        if(std::abs(d)<1e-9||d*area<=0.||!Inside(p,n,{(a.u+b.u+c.u)/3.,(a.v+b.v+c.v)/3.}))return false;
        if(++links[i0][i1]>1||++links[i1][i2]>1||++links[i2][i0]>1)return false;
        covered+=std::abs(d);
    }
    for(int i=0;i<n;++i)for(int j=i+1;j<n;++j){
        const int forward=links[i][j],reverse=links[j][i];
        if(j==i+1){if(forward!=1||reverse)return false;}
        else if(i==0&&j==n-1){if(forward||reverse!=1)return false;}
        else if(forward!=reverse)return false;
    }
    return std::abs(covered-std::abs(area))<=std::max(1e-8,std::abs(area)*1e-4);
}
// Roof colour evidence remains valid when the verified image has no GPU
// material. Only a current canonical decoded texture can be projected.
constexpr int RoofPartCount=4;
struct PartialRoofReceipt {
    unsigned parts=0;
    bool valid=true;
    bool Add(double index,bool hasDigest){
        if(!hasDigest||!std::isfinite(index)||index<0.||index>=RoofPartCount||index!=std::floor(index))return valid=false;
        const unsigned bit=1u<<int(index);
        if(parts&bit)return valid=false;
        parts|=bit;return valid;
    }
    bool Ready(int declared,unsigned decoded)const{
        if(!valid||declared<1||declared>RoofPartCount||!parts||parts!=decoded)return false;
        int count=0;for(unsigned u=parts;u;u>>=1)count+=int(u&1u);
        return count==declared;
    }
};
inline bool PartialObservedRidgeSupport(unsigned parts,Bounds roof,bool provenRidge,double padding){
    if(!provenRidge||parts==0u||(parts&~15u)!=0u||!std::isfinite(padding)||padding<12./512.||
       !std::isfinite(roof.u0)||!std::isfinite(roof.u1)||!std::isfinite(roof.v0)||!std::isfinite(roof.v1)||
       roof.u0>=roof.u1||roof.v0>=roof.v1) return false;
    roof.u0-=padding;roof.u1+=padding;roof.v0-=padding;roof.v1+=padding;
    if(roof.u0<0.||roof.v0<0.||roof.u1>=1.||roof.v1>=1.) return false;
    for(int y=int(roof.v0*2.);y<=int(roof.v1*2.);++y)
        for(int x=int(roof.u0*2.);x<=int(roof.u1*2.);++x)
            if(!(parts&(1u<<(y*2+x)))) return false;
    return true;
}
struct RoofProof {bool colour=false,texture=false;};
inline RoofProof Evidence(bool currentCanonical,bool checkedLocalTint,bool observedRoofPixel,
                          bool textureEligible,bool currentAtlas){
    return {observedRoofPixel&&(currentCanonical||checkedLocalTint),
            observedRoofPixel&&currentCanonical&&textureEligible&&currentAtlas};
}
inline bool SegmentHits(Point a,Point b,Bounds box){
    double low=0.,high=1.;
    const double lo[]={box.u0,box.v0},hi[]={box.u1,box.v1},start[]={a.u,a.v},d[]={b.u-a.u,b.v-a.v};
    for(int i=0;i<2;++i){
        if(std::abs(d[i])<1e-12){if(start[i]<lo[i]||start[i]>hi[i])return false;continue;}
        double t0=(lo[i]-start[i])/d[i],t1=(hi[i]-start[i])/d[i];
        if(t0>t1)std::swap(t0,t1);
        low=std::max(low,t0);high=std::min(high,t1);
        if(low>high)return false;
    }
    return true;
}
inline bool PolygonHits(const Point* p,int n,Bounds b){
    for(int i=0;i<n;++i)if(SegmentHits(p[i],p[(i+1)%n],b))return true;
    const Point center{(b.u0+b.u1)*.5,(b.v0+b.v1)*.5};
    if(n==3&&std::abs(Cross(p[0],p[1],p[2]))<1e-12)return false;
    return n>=3&&Inside(p,n,center);
}
struct Mask {
    std::array<std::uint64_t,64> rows{};
    static bool Cover(Bounds b,int& x0,int& y0,int& x1,int& y1){
        if(!std::isfinite(b.u0)||!std::isfinite(b.u1)||!std::isfinite(b.v0)||!std::isfinite(b.v1)||
            b.u0>b.u1||b.v0>b.v1||b.u0>1.||b.u1<0.||b.v0>1.||b.v1<0.)return false;
        auto cell=[](double x){return std::min(63,int(std::clamp(x,0.,1.)*64.));};
        x0=cell(b.u0);y0=cell(b.v0);x1=cell(b.u1);y1=cell(b.v1);return true;
    }
    static std::uint64_t Bits(int x0,int x1){
        return (UINT64_MAX<<x0)&(UINT64_MAX>>(63-x1));
    }
    void Mark(Bounds b){int x0,y0,x1,y1;if(Cover(b,x0,y0,x1,y1))for(int y=y0;y<=y1;++y)rows[y]|=Bits(x0,x1);}
    bool Overlap(Bounds b)const{int x0,y0,x1,y1;if(Cover(b,x0,y0,x1,y1))for(int y=y0;y<=y1;++y)if(rows[y]&Bits(x0,x1))return true;return false;}
    static Bounds Cell(int x,int y){return {x/64.,y/64.,(x+1)/64.,(y+1)/64.};}
    void MarkTriangle(const Point (&p)[3]){
        Bounds b;for(auto a:p)Add(b,a);
        int x0,y0,x1,y1;
        if(Cover(b,x0,y0,x1,y1))for(int y=y0;y<=y1;++y)for(int x=x0;x<=x1;++x)
            if(PolygonHits(p,3,Cell(x,y)))rows[y]|=std::uint64_t(1)<<x;
    }
    bool OverlapsShape(const Point* p,int n)const{
        if(!p||n<2||n>32)return false;
        Bounds b;for(int i=0;i<n;++i)Add(b,p[i]);
        int x0,y0,x1,y1;
        if(Cover(b,x0,y0,x1,y1))for(int y=y0;y<=y1;++y){
            const auto bits=rows[y]&Bits(x0,x1);
            if(bits)for(int x=x0;x<=x1;++x)if((bits&(std::uint64_t(1)<<x))&&PolygonHits(p,n,Cell(x,y)))return true;
        }
        return false;
    }

};
}
