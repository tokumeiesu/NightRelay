#pragma once
#include <algorithm>
#include <cmath>
#include <map>
#include <utility>
#include <vector>

// Snap only local, same-level vertices. A fork owns a single shared
// junction instead of three opposing portal faces. Units are centimetres.
namespace NRBore {
struct Point {
    double x,y;
    Point operator-(Point b)const{return {x-b.x,y-b.y};}
    double length()const{return std::hypot(x,y);}
};
struct Path {
    std::vector<Point> points;
    double width=0.,length=0.;
    int layer=0,hubA=-1,hubB=-1,lanes=0;
    bool inferred=false,oneWay=false;
    Point acrossA{},acrossB{};
    double zA=0.,zB=0.;
};
class Routes {
    struct Joint{Point point;int grade;std::vector<int> links;};
    struct Edge{
        int a,b;double width;bool oneWay;int lanes;
        int other(int i)const{return i==a?b:a;}
    };
    std::vector<Joint> nodes;
    std::vector<Edge> edges;
    std::map<std::pair<int,int>,std::vector<int>> cells;
    int find(Point p,int grade){
        const int x=int(std::floor(p.x/80.)),y=int(std::floor(p.y/80.));
        double best=62.;int index=-1;
        for(int i=x-1;i<=x+1;++i)for(int j=y-1;j<=y+1;++j){
            const auto it=cells.find({i,j});
            if(it==cells.end())continue;
            for(int k:it->second){
                const auto& q=nodes[k];
                if(q.grade!=grade)continue;
                const double d=(p-q.point).length();
                if(d<best){index=k;best=d;}
            }
        }
        if(index>=0)return index;
        const int id=int(nodes.size());
        nodes.push_back({p,grade,{}});
        cells[{x,y}].push_back(id);
        return id;
    }
public:
    bool nearEnd(Point p,double radius)const{
        if(cells.empty())return false;
        const int x=int(std::floor(p.x/80.)),y=int(std::floor(p.y/80.)),r=int(std::ceil(radius/80.));
        for(int u=x-r;u<=x+r;++u)for(int v=y-r;v<=y+r;++v){
            auto it=cells.find({u,v});if(it==cells.end())continue;
            for(int j:it->second)if(nodes[j].links.size()==1&&(nodes[j].point-p).length()<=radius)return true;
        }
        return false;
    }
    void add(Point p,Point q,double width,int grade,bool oneWay=false,int lanes=0){
        if(!std::isfinite(p.x)||!std::isfinite(p.y)||!std::isfinite(q.x)||!std::isfinite(q.y)||
           !std::isfinite(width)||width<245.||width>3000.||grade>0||grade< -6||
           std::max({std::abs(p.x),std::abs(p.y),std::abs(q.x),std::abs(q.y)})>1.e6||
           (q-p).length()>500000.)return;
        const int a=find(p,grade),b=find(q,grade);
        if(a==b)return;
        for(int k:nodes[a].links)if(edges[k].other(a)==b){
            edges[k].width=std::max(width,edges[k].width);
            return;
        }
        const int id=int(edges.size());
        edges.push_back({a,b,width,oneWay,lanes});
        nodes[a].links.push_back(id);
        nodes[b].links.push_back(id);
    }
    // Some sources split only the feeder at a T. A shared endpoint can
    // divide a single same-level through edge, never a mere XY crossing.
    void splitBranches(){
        using Key=std::pair<int,int>;
        std::map<Key,std::vector<int>> tips;
        const auto bin=[](double x){return int(std::floor(x/1200.));};
        for(int i=0;i<int(nodes.size());++i)if(nodes[i].links.size()==1){
            const auto p=nodes[i].point;
            tips[{bin(p.x),bin(p.y)}].push_back(i);
        }
        if(tips.empty())return;
        std::map<int,std::vector<std::pair<double,int>>> breaks;
        std::map<int,int> owner;
        for(int k=0;k<int(edges.size());++k){
            const auto& e=edges[k];const auto a=nodes[e.a].point,d=nodes[e.b].point-a;
            const double length=d.length();if(length<145.)continue;
            const int n=int(std::ceil(length/1150.));
            for(int j=0;j<n;++j){
                const double u=(j+.5)/n;
                const int x=bin(a.x+u*d.x),y=bin(a.y+u*d.y);
                for(int i=x-1;i<=x+1;++i)for(int h=y-1;h<=y+1;++h){
                    const auto it=tips.find({i,h});if(it==tips.end())continue;
                    for(int tip:it->second){
                        const auto& node=nodes[tip];
                        if(tip==e.a||tip==e.b||node.grade!=nodes[e.a].grade)continue;
                        const auto delta=node.point-a;
                        const double s=(delta.x*d.x+delta.y*d.y)/length;
                        if(s<65.||s>length-65.||std::abs(delta.x*d.y-delta.y*d.x)>length*52.)continue;
                        const auto side=nodes[edges[node.links[0]].other(tip)].point-node.point;
                        if(std::abs(side.x*d.y-side.y*d.x)<.15*side.length()*length)continue;
                        auto prev=owner.find(tip);
                        if(prev!=owner.end()){if(prev->second!=k)prev->second=-1;continue;}
                        owner[tip]=k;breaks[k].push_back({s,tip});
                    }
                }
            }
        }
        for(auto& item:breaks){
            auto& list=item.second;std::sort(list.begin(),list.end());
            const int index=item.first;
            const auto orig=edges[index];
            int last=index;
            for(auto [s,tip]:list){
                (void)s;
                if(owner[tip]!=index)continue;
                edges[last].b=tip;
                nodes[tip].links.push_back(last);
                last=int(edges.size());
                edges.push_back({tip,orig.b,orig.width,orig.oneWay,orig.lanes});
                nodes[tip].links.push_back(last);
            }
            for(auto& l:nodes[orig.b].links)if(l==index){l=last;break;}
        }
    }
    std::vector<Path> paths()const{
        // A tile boundary or a change in the mapped layer can split a
        // continuous tube. Join only mutually unique, facing endpoints.
        // Crossings, forks and stacked roads never become new junctions.
        std::vector<int> candidates(nodes.size(),-1),joins(nodes.size(),-1);
        for(int i=0;i<int(nodes.size());++i){
            const auto& n=nodes[i];
            if(n.links.size()!=1)continue;
            const auto& edge=edges[n.links[0]];
            const auto a=nodes[edge.other(i)].point-n.point;
            const int x=int(std::floor(n.point.x/80.)),y=int(std::floor(n.point.y/80.));
            for(int dx=-2;dx<=2;++dx)for(int dy=-2;dy<=2;++dy){
                const auto it=cells.find({x+dx,y+dy});
                if(it==cells.end())continue;
                for(int j:it->second){
                    const auto& m=nodes[j];
                    if(j==i||j==edge.other(i)||m.links.size()!=1||std::abs(n.grade-m.grade)>1)continue;
                    const auto delta=m.point-n.point;
                    if(delta.length()>(n.grade==m.grade?115.:36.))continue;
                    const auto& next=edges[m.links[0]];
                    const auto b=nodes[next.other(j)].point-m.point;
                    if(a.x*b.x+a.y*b.y>-.89*a.length()*b.length())continue;
                    if(std::abs(delta.x*a.y-delta.y*a.x)>38.*a.length())continue;
                    if(std::max(edge.width,next.width)>1.7*std::min(edge.width,next.width))continue;
                    candidates[i]=candidates[i]==-1?j:-2;
                }
            }
        }
        for(int i=0;i<int(nodes.size());++i){
            const int j=candidates[i];
            if(j>=0&&candidates[j]==i)joins[i]=j;
        }
        std::vector<Path> out;
        std::vector<bool> seen(edges.size(),false);
        auto isHub=[&](int i){
            const auto& n=nodes[i];
            if(n.links.size()!=2)return n.links.size()>2;
            const auto u=nodes[edges[n.links[0]].other(i)].point-n.point;
            const auto v=nodes[edges[n.links[1]].other(i)].point-n.point;
            return (u.x*v.x+u.y*v.y)>-.54*u.length()*v.length();
        };
        for(int start=0;start<int(nodes.size());++start){
            if(joins[start]>=0||(nodes[start].links.size()!=1&&!isHub(start)))continue;
            for(int first:nodes[start].links){
                if(seen[first])continue;
                Path way;
                way.hubA=isHub(start)?start:-1;
                way.points.push_back(nodes[start].point);
                way.layer=nodes[start].grade;
                int i=start,k=first;
                double weight=0.;
                while(k>=0&&!seen[k]&&way.points.size()<8192){
                    seen[k]=true;
                    const auto& e=edges[k];
                    const int j=e.other(i);
                    const double ds=(nodes[i].point-nodes[j].point).length();
                    weight+=ds*e.width;way.length+=ds;
                    way.oneWay|=e.oneWay;way.lanes=std::max(way.lanes,e.lanes);
                    way.points.push_back(nodes[j].point);
                    i=j;
                    if(isHub(i)){way.hubB=i;break;}
                    if(joins[i]>=0){
                        i=joins[i];
                        const auto p=nodes[j].point,q=nodes[i].point;
                        way.points.back()={(p.x+q.x)*.5,(p.y+q.y)*.5};
                        way.layer=std::min(way.layer,nodes[i].grade);
                        k=nodes[i].links[0];
                    }else{
                        const auto& links=nodes[i].links;
                        if(links.size()!=2)break;
                        k=links[0]!=k?links[0]:links[1];
                    }
                }
                if((nodes[i].links.size()!=1&&way.hubB<0)||joins[i]>=0||way.length>900000.)continue;
                if(way.length<(way.hubA>=0||way.hubB>=0?65.:290.))continue;
                way.width=weight/way.length;
                out.push_back(std::move(way));
            }
        }
        return out;
    }
};

// Follow absolute portal elevations. A small allowance for approach slope
// avoids corners without turning the roof into a sagging copy of the DEM.
inline double profile(double a,double b,double length,double s,double slopeA,double slopeB){
    if(!(length>0.))return a;
    const double t=std::clamp(s/length,0.,1.),slope=(b-a)/length;
    const double run=std::min(2100.,length*.32);
    auto ease=[&](double x,double rate){
        if(x>=run)return 0.;
        const double k=1.-x/run;
        return x*k*k*std::clamp(rate-slope,-.038,.038);
    };
    return a+t*(b-a)+ease(t*length,slopeA)-ease((1.-t)*length,slopeB);
}
} // namespace NRBore
