#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <string_view>
#include <vector>

namespace NRRoadPaint {
struct XY {
    double x=0,y=0;
    XY operator+(XY q)const{return {x+q.x,y+q.y};}
    XY operator-(XY q)const{return {x-q.x,y-q.y};}
    XY operator*(double q)const{return {x*q,y*q};}
};
struct P { XY xy;double z=0; };
using Quad=std::array<P,4>;
using Triangle=std::array<P,3>;
enum class Kind { None,Zebra,CrossingLines,StopLine,LaneLine,EdgeLine,YellowLane,YellowEdge,DashWhite,DashYellow,LaneApprox,OpposingApprox,OpposingDeck,TurnApproach,GoreHatch,GoreOutline,AgencyWhite,AgencyYellow };
inline bool PavementOnly(Kind kind){return kind==Kind::Zebra||kind==Kind::CrossingLines||kind==Kind::StopLine||kind==Kind::TurnApproach||kind==Kind::GoreHatch||kind==Kind::GoreOutline;}
// Tile, country and agency are not surface evidence. Only the published
// ground asphalt section can receive these source-mapped markings.
inline bool BoundSurface(bool groundAsphalt,bool elevatedDeck,bool visible){
    return groundAsphalt&&!elevatedDeck&&visible;
}
// A mapped type alone is not geometry. Caller must also supply a finite way.
inline Kind Type(std::string_view kind,std::string_view tag){
    if(kind=="crossing-zebra"&&(tag=="crossing:markings=zebra"||tag=="crossing=zebra"||
        tag=="crossing_ref=zebra"||tag=="footway:crossing:markings=zebra"))return Kind::Zebra;
    if(kind=="crossing-lines"&&tag=="crossing:markings=lines")return Kind::CrossingLines;
    if(kind=="stop-line"&&(tag=="road_marking=stop_line"||tag=="road_marking=solid_stop_line"))return Kind::StopLine;
    if(kind=="white-lane-solid"&&tag=="road_marking=lane_divider;stroke=solid;colour=white")return Kind::LaneLine;
    if(kind=="white-edge-solid"&&tag=="road_marking=edge_line;stroke=solid;colour=white")return Kind::EdgeLine;
    if(kind=="yellow-lane-solid"&&tag=="road_marking=lane_divider;stroke=solid;colour=yellow")return Kind::YellowLane;
    if(kind=="yellow-edge-solid"&&tag=="road_marking=edge_line;stroke=solid;colour=yellow")return Kind::YellowEdge;
    if((kind=="white-lane-dashed"&&tag=="road_marking=lane_divider;stroke=dashed;colour=white")||
       (kind=="white-edge-dashed"&&tag=="road_marking=edge_line;stroke=dashed;colour=white"))return Kind::DashWhite;
    if((kind=="yellow-lane-dashed"&&tag=="road_marking=lane_divider;stroke=dashed;colour=yellow")||
       (kind=="yellow-edge-dashed"&&tag=="road_marking=edge_line;stroke=dashed;colour=yellow"))return Kind::DashYellow;
    if(kind=="agency-white-dash-fragment"&&(tag=="agency=seattle-sdot;style=published-dash-pattern"||tag=="agency=public-road-paint;style=published-dash-pattern"))return Kind::AgencyWhite;
    if(kind=="agency-yellow-dash-fragment"&&(tag=="agency=seattle-sdot;style=published-dash-pattern"||tag=="agency=public-road-paint;style=published-dash-pattern"))return Kind::AgencyYellow;
    if((kind=="white-turn-approach"||kind=="white-turn-divider")&&(tag=="turn:lanes=dedicated"||tag=="turn:lanes=inferred-existing-width"))return Kind::TurnApproach;
    if(kind=="white-gore-outline"&&tag=="road_marking=gore_chevron")return Kind::GoreOutline;
    if(kind=="white-gore-hatch"&&tag=="road_marking=gore_chevron")return Kind::GoreHatch;
    if(kind=="orange-opposing-deck-layout"&&tag=="lanes=mapped;position=even-model;boundary=opposing;surface=verified-deck")return Kind::OpposingDeck;
    if(kind=="orange-opposing-lane-layout"&&tag=="lanes=mapped;position=even-model;boundary=opposing")return Kind::OpposingApprox;
    if(kind=="white-lane-layout"&&(tag=="lanes=mapped;position=even-model"||tag=="lanes=mapped;position=even-model;total=direction-counts"))return Kind::LaneApprox;
    return Kind::None;
}
inline double Length(XY a){return std::hypot(a.x,a.y);}
inline bool Valid(XY a){return std::isfinite(a.x)&&std::isfinite(a.y)&&std::abs(a.x)<=1.e7&&std::abs(a.y)<=1.e7;}
inline XY Side(XY a){return {-a.y,a.x};}
inline double Dot(XY a,XY b){return a.x*b.x+a.y*b.y;}

// Clip a mapped paint strip to one actual pavement triangle. No ground
// interpolation or extrapolation beyond the asphalt, even at a junction.
inline std::vector<P> OnPavement(const Quad& strip,const Triangle& pavement){
    const auto cross=[](XY a,XY b){return a.x*b.y-a.y*b.x;};
    const XY a=pavement[0].xy, ab=pavement[1].xy-a, ac=pavement[2].xy-a;
    const double area=cross(ab,ac),sgn=area<0.?-1.:1.;
    if(!std::isfinite(area)||std::abs(area)<.5||
        !std::all_of(pavement.begin(),pavement.end(),[](P p){return Valid(p.xy)&&std::isfinite(p.z);}))return {};
    std::vector<XY> poly{strip[0].xy,strip[1].xy,strip[3].xy,strip[2].xy};
    for(std::size_t k=0;k<3&&!poly.empty();++k){
        const auto begin=pavement[k].xy, edge=pavement[(k+1)%3].xy-begin;
        const auto dist=[&](XY point){return sgn*cross(edge,point-begin);};
        std::vector<XY> keep;
        XY from=poly.back();double d0=dist(from);
        for(const auto to:poly){
            const double d1=dist(to);
            if((d0>=0.)!=(d1>=0.))keep.push_back(from+(to-from)*(d0/(d0-d1)));
            if(d1>=0.)keep.push_back(to);
            from=to;d0=d1;
        }
        poly.swap(keep);
    }
    if(poly.size()<3)return {};
    double clipped=0.;
    for(std::size_t k=2;k<poly.size();++k)clipped+=cross(poly[k-1]-poly[0],poly[k]-poly[0]);
    if(std::abs(clipped)<.5)return {};
    std::vector<P> out;out.reserve(poly.size());
    for(const XY q:poly){
        const XY rel=q-a;
        const double v=cross(rel,ac)/area,w=cross(ab,rel)/area;
        out.push_back({q,pavement[0].z+v*(pavement[1].z-pavement[0].z)+w*(pavement[2].z-pavement[0].z)+1.5});
    }
    return out;
}

// Georeferenced way endpoints locate the marking. Width and zebra stripe
// spacing are a symbol convention unless independently surveyed; never a
// claim of exact measured paint extent. All distances use Unreal cm.
// A mapped crossing often includes both sidewalk approaches. Re-space the
// bars over the contiguous asphalt part of the path. Never move it sideways,
// span a dry gap, or borrow the elevation of another level.
template<class Sample>
bool FitCrossing(std::vector<XY>& way,double barLength,const Sample& pavement){
    if(way.size()<2)return false;
    const XY start=way.front(),delta=way.back()-start;
    const double chord=Length(delta);
    if(!std::isfinite(chord)||chord<200.||chord>2650.)return false;
    const XY axis=delta*(1./chord),side=Side(axis);
    double last=0.;
    for(std::size_t i=1;i<way.size();++i){
        const XY offset=way[i]-start;
        const double along=Dot(offset,axis);
        if(along<=last+.25||std::abs(Dot(offset,side))>40.)return false;
        last=along;
    }
    const int count=int(std::ceil(chord/12.));
    const double step=chord/count;
    const double edge=std::clamp(barLength>0.?barLength*.29:chord*.1,35.,150.);
    int first=0,best=0,run=0;
    double previous=0.;
    for(int i=0;i<count;++i){
        const XY here=start+axis*(step*(i+.5));
        double z=0.,left=0.,right=0.;
        if(!pavement(here,z)||!std::isfinite(z)||
           !((pavement(here-side*edge,left)&&std::abs(left-z)<edge*.25+4.)||
             (pavement(here+side*edge,right)&&std::abs(right-z)<edge*.25+4.))){
            run=0;continue;
        }
        if(run&&std::abs(previous-z)>step*.24+2.)run=0;
        previous=z;
        if(++run>best){best=run;first=i-run+1;}
    }
    if(best*step<199.99||best*step<chord*.26)return false;
    if(best!=count)way={start+axis*(first*step),start+axis*((first+best)*step)};
    return true;
}
template<class Sample>
bool Drape(Kind kind,const std::vector<XY>& way,const Sample& ground,std::vector<Quad>& output,double dashPhaseCm=-1.,double paintWidthCm=-1.,double crosswalkCm=-1.,bool jpGore=false){
    if(kind==Kind::None||way.size()<2||way.size()>8||
        !std::all_of(way.begin(),way.end(),[](XY v){return Valid(v);}))return false;
    const bool crossing=kind==Kind::Zebra||kind==Kind::CrossingLines;
    const bool agency=kind==Kind::AgencyWhite||kind==Kind::AgencyYellow;
    XY delta=way.back()-way.front();const double chord=Length(delta);
    if(chord<(crossing?200.:agency?9.:(kind==Kind::OpposingApprox||kind==Kind::OpposingDeck)?3.:(kind==Kind::TurnApproach||kind==Kind::GoreHatch||kind==Kind::GoreOutline)?25.:70.)||chord>(crossing?2650.:3000.))return false;
    const XY axis=delta*(1./chord),side=Side(axis);
    double sorted=0;
    for(std::size_t j=1;j<way.size();++j){
        const XY offset=way[j]-way.front();
        const double u=Dot(offset,axis);
        if(u<=sorted+.25||std::abs(Dot(offset,side))>(crossing?40.:55.))return false;
        sorted=u;
    }
    std::vector<Quad> triangles;
    const auto put=[&](XY a,XY b,double half){
        const double width=Length(b-a);
        const XY edge=Side(b-a)*(half/width);
        const std::array<XY,4> p={a-edge,a+edge,b-edge,b+edge};
        const auto sample=[&](XY q,double& z){return ground(q,z)&&std::isfinite(z)&&std::abs(z)<1.e7;};
        Quad mark;
        for(std::size_t k=0;k<mark.size();++k){mark[k].xy=p[k];if(!sample(p[k],mark[k].z))return false;}
        double middle=0;
        if(!sample((a+b)*.5,middle)||std::abs(middle-(mark[0].z+mark[1].z+mark[2].z+mark[3].z)*.25)>12.)return false;
        // A jump or unsupported deck is not enough to claim a painted plane.
        for(std::size_t k=0;k<mark.size();++k)for(std::size_t j=0;j<k;++j)
            if(std::abs(mark[k].z-mark[j].z)>15.+.33*Length(p[k]-p[j]))return false;
        triangles.push_back(mark);return true;
    };
    if(kind==Kind::Zebra&&std::isfinite(crosswalkCm)&&crosswalkCm>=80.&&crosswalkCm<=1200.){
        // Japan 201: pedestrian-axis bars 45 cm wide, equal 45 cm gaps.
        // crosswalkCm is the length of a bar, not the road-crossing distance.
        const int n=int(std::floor((chord+45.)/90.));
        const double margin=(chord-(90.*n-45.))*.5;
        for(int i=0;i<n;++i){const XY a=way.front()+axis*(margin+i*90.);if(!put(a,a+axis*45.,crosswalkCm*.5))return false;}
    }else if(kind==Kind::Zebra){
        const int n=std::clamp(int(std::lround(chord/73.)),3,36);
        const double step=chord/n,crossHalf=std::clamp(chord*.17,85.,135.);
        for(int i=0;i<n;++i){
            const double offset=(i+.5)*step,bar=.23*step;
            const XY mid=way.front()+axis*offset;
            if(!put(mid-axis*bar,mid+axis*bar,crossHalf))return false;
        }
    }else if(kind==Kind::CrossingLines){
        // The mapped path fixes position and heading; use the same symbolic
        // crosswalk width as zebra, never infer actual strip dimensions.
        const double spacing=std::clamp(chord*.17,85.,135.)-6.;
        const int segments=std::max(1,int(std::ceil(chord/125.)));
        for(const double edge:{-spacing,spacing})for(int i=0;i<segments;++i){
            const XY a=way.front()+side*edge;
            if(!put(a+delta*(double(i)/segments),a+delta*(double(i+1)/segments),6.))return false;
        }
    }else if(kind==Kind::DashWhite||kind==Kind::DashYellow||kind==Kind::LaneApprox){
        // This is an explicitly mapped broken line. Paint cadence is a
        // display convention, not a claim of surveyed gap endpoints.
        if(kind!=Kind::LaneApprox&&std::isfinite(dashPhaseCm)&&dashPhaseCm>=0.&&dashPhaseCm<600.){
            // Phase comes from original mapped-way chainage, not tile-local endpoints.
            // Overlap with the half-open visible interval preserves the same dash across clips.
            for(double a=180.-dashPhaseCm-600.;a<chord;a+=600.){
                const double lo=std::max(a,0.),hi=std::min(a+240.,chord);
                if(hi-lo>.25&&!put(way.front()+axis*lo,way.front()+axis*hi,7.))return false;
            }
            output.insert(output.end(),triangles.begin(),triangles.end());return !triangles.empty();
        }
        const int N=std::clamp(int(std::floor(chord/600.+.5)),1,8);
        for(int I=0;I<N;++I){
            const XY M=way.front()+axis*((I+.5)*chord/N);
            const double Ext=std::min(120.,chord/(4.*N));
            if(!put(M-axis*Ext,M+axis*Ext,7.))return false;
        }
    }else{
        for(std::size_t j=1;j<way.size();++j){
            const XY a=way[j-1],d=way[j]-a;
            const int n=std::max(1,int(std::ceil(Length(d)/125.)));
            for(int i=0;i<n;++i)if(!put(a+d*(double(i)/n),a+d*(double(i+1)/n),kind==Kind::StopLine?17.:kind==Kind::GoreOutline?7.5:kind==Kind::GoreHatch?(jpGore?22.5:12.):(agency&&std::isfinite(paintWidthCm)&&paintWidthCm>=10.&&paintWidthCm<=21.?paintWidthCm*.5:7.))&&kind!=Kind::OpposingDeck)return false;
        }
    }
    output.insert(output.end(),triangles.begin(),triangles.end());return !triangles.empty();
}
}

