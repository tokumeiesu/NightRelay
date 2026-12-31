#pragma once
#include <algorithm>
#include <cmath>
#include <functional>
#include <queue>
#include <utility>
#include <vector>

// One walking graph per connected upper structure. All lengths, elevations and
// costs are centimetres. A junction has one elevation, even at a tile seam.
namespace NRFootbridge {
struct Joint {
    double Ground=0., Rise=0., Z=0.;
    bool Surveyed=false, Portal=false, Top=false, Landing=false, Access=false;
    std::vector<int> Links;
};
struct Span {
    int A,B;
    double Length;
    bool Steps;
    double Minimum;  // absolute clearance above a crossed lower surface
    double Across;   // transverse road/track overlap, excluding parallel walks
    int Other(int K) const { return K==A?B:A; }
};

class Plan {
    struct State {
        bool Visited=false, Ground=false, Core=false, Protected=false, Flight=false;
        int Degree=0;
        double ToTop=1.e30,ToBase=1.e30,BaseZ=0.,DeckZ=0.;
    };
    std::vector<State> Work;

    // Distances come from the actual flights, including turns and split ways.
    // A short intermediate landing spends almost none of the vertical rise.
    void Distances(const std::vector<int>& Group,bool FromBase) {
        using Item=std::pair<double,int>;
        std::priority_queue<Item,std::vector<Item>,std::greater<Item>> Queue;
        for (int I:Group) {
            auto& W=Work[I];
            if (!(FromBase?W.Ground:W.Core)) continue;
            if (FromBase) { W.ToBase=0.; W.BaseZ=Nodes[I].Z; }
            else { W.ToTop=0.; W.DeckZ=Nodes[I].Z; }
            Queue.emplace(0.,I);
        }
        while (!Queue.empty()) {
            const auto Q=Queue.top();
            Queue.pop();
            const auto& W=Work[Q.second];
            if (Q.first>(FromBase?W.ToBase:W.ToTop)) continue;
            for (int Id:Nodes[Q.second].Links) {
                const auto& E=Edges[Id];
                const int I=E.Other(Q.second);
                auto& Next=Work[I];
                if (Next.Ground || Next.Core || Nodes[I].Surveyed) continue;
                const bool Flat=!E.Steps && E.Length<330. && (W.Flight||Next.Flight);
                const double Cost=Q.first+E.Length*(Flat?.025:1.);
                auto& D=FromBase?Next.ToBase:Next.ToTop;
                if (Cost>=D) continue;
                D=Cost;
                if (FromBase) Next.BaseZ=W.BaseZ; else Next.DeckZ=W.DeckZ;
                Queue.emplace(Cost,I);
            }
        }
    }
    void Component(const std::vector<int>& Group) {
        bool HasFlights=false;
        int Highest=Group.front();
        for (int I:Group) {
            auto& N=Nodes[I]; auto& W=Work[I];
            N.Z=N.Ground+N.Rise;
            if (N.Rise>Nodes[Highest].Rise) Highest=I;
            for (int Id:N.Links) {
                const auto& E=Edges[Id];
                W.Flight|=E.Steps;
                if (!E.Steps) {
                    ++W.Degree;
                    if (std::min(N.Rise,Nodes[E.Other(I)].Rise)>290. &&
                        std::abs(N.Rise-Nodes[E.Other(I)].Rise)<35.) W.Protected=true;
                }
            }
            HasFlights|=W.Flight;
        }
        // A line tagged bridge often represents only the top. The two
        // ground connections then belong to missing side flights, not to
        // the ends of an arch. Retain surveyed heights and explicit stairs.
        if (!HasFlights) {
            bool Simple=true;
            int Ends=0;
            double Length=0.,Across=0.,Clear=-1.e9,Bank=-1.e9;
            for (int I:Group) {
                const auto& N=Nodes[I];
                Simple&=!N.Surveyed && N.Links.size()<=2;
                if (N.Links.size()==1) { ++Ends; Bank=std::max(Bank,N.Ground); }
                for (int Id:N.Links) {
                    const auto& E=Edges[Id];
                    if (E.A!=I) continue;
                    Length+=E.Length;
                    Across+=E.Across;
                    if (E.Across>0.) Clear=std::max(Clear,E.Minimum);
                }
            }
            if (Simple && Ends==2 && Length>=490. && Length<18000. &&
                Across>=std::min(360.,Length*.34) && Clear>-1.e8) {
                const double Upper=std::max(Clear,Bank+115.);
                for (int I:Group) {
                    auto& N=Nodes[I];
                    N.Z=Upper;
                    N.Top=true;
                    N.Access=N.Links.size()==1 && Upper-N.Ground>45.;
                }
                return;
            }
        }
        // Do not turn a short side landing beside an actual flight into a
        // second near-vertical staircase just because a map way ends there.
        for (int I:Group) {
            auto& N=Nodes[I]; auto& W=Work[I];
            const bool Terminal=N.Links.size()==1;
            W.Ground=(N.Portal||Terminal) && N.Rise<=30.;
            if (W.Ground && Terminal && HasFlights && !N.Surveyed) {
                const auto& E=Edges[N.Links.front()];
                if (!E.Steps && E.Length<670. && Nodes[E.Other(I)].Links.size()>=3) {
                    W.Ground=false;
                    W.Protected=true;
                    N.Landing=true;
                }
            }
            if (W.Ground && !N.Surveyed) N.Z=N.Ground;
            W.Protected|=!W.Ground && W.Flight && W.Degree>0 && N.Rise>210. &&
                (N.Links.size()>2 || N.Rise>470.);
            // An actual crossing is an upper landing. A short branch of a
            // multi-way skywalk must never be peeled down across traffic.
            for(int Id:N.Links){
                const auto& SpanLink=Edges[Id];
                if(SpanLink.Steps||SpanLink.Across<1.||SpanLink.Minimum< -1.e8||N.Surveyed)continue;
                if(W.Ground&&Terminal){N.Access=true;N.Landing=true;}
                W.Ground=false;W.Protected=true;
            }
            W.Core=!W.Ground && W.Degree>0;
        }
        // Peel walks leading to the ground. Non-stair links BETWEEN upper
        // anchors stay horizontal, including branches whose individual inferred
        // rise fell toward an unrelated portal.
        std::vector<int> Leaves;
        for (int I:Group) {
            auto& W=Work[I];
            if (W.Ground || (W.Core && !W.Protected && W.Degree<=1)) Leaves.push_back(I);
        }
        for (std::size_t K=0;K<Leaves.size();++K) {
            const int I=Leaves[K];
            Work[I].Core=false;
            for (int Id:Nodes[I].Links) {
                const auto& E=Edges[Id];
                if (E.Steps) continue;
                const int J=E.Other(I);
                auto& W=Work[J];
                if (W.Core && !W.Protected && --W.Degree==1) Leaves.push_back(J);
            }
        }
        bool Any=false;
        for (int I:Group) Any|=Work[I].Core;
        if (!Any && Nodes[Highest].Rise>80.) Work[Highest].Core=true;
        // Disconnected upper decks linked by a real flight can have different
        // elevations. Flood only over the retained non-stair links.
        for (int Root:Group) {
            if (!Work[Root].Core || Nodes[Root].Top) continue;
            std::vector<int> Floor{Root}; Nodes[Root].Top=true;
            double Clear=-1.e9;
            std::vector<double> Levels;
            for (std::size_t K=0;K<Floor.size();++K) {
                const int I=Floor[K];
                const auto& N=Nodes[I];
                if (N.Rise>260. || Floor.size()==1) Levels.push_back(N.Z);
                Clear=std::max(Clear,N.Ground+45.);
                for (int Id:N.Links) {
                    const auto& E=Edges[Id];
                    const int J=E.Other(I);
                    if (E.Steps || !Work[J].Core) continue;
                    Clear=std::max(Clear,E.Minimum);
                    if (!Nodes[J].Top) { Nodes[J].Top=true; Floor.push_back(J); }
                }
            }
            std::sort(Levels.begin(),Levels.end());
            const double Level=std::max(Clear,Levels[Levels.size()/2]);
            for (int I:Floor) if (!Nodes[I].Surveyed) Nodes[I].Z=Level;
        }
        Distances(Group,true);
        Distances(Group,false);
        for (int I:Group) {
            auto& N=Nodes[I]; const auto& W=Work[I];
            if (W.Core || W.Ground || N.Surveyed) continue;
            if (W.ToBase<1.e29 && W.ToTop<1.e29)
                N.Z=W.BaseZ+(W.DeckZ-W.BaseZ)*W.ToBase/std::max(1.,W.ToBase+W.ToTop);
            else if (W.ToTop<1.e29 && !W.Flight) N.Z=W.DeckZ;
        }
    }
public:
    std::vector<Joint> Nodes;
    std::vector<Span> Edges;
    int Groups=0;
    int Add(double Ground,double Rise,bool Surveyed,bool Portal) {
        Joint J;J.Ground=Ground;J.Rise=Rise;J.Surveyed=Surveyed;J.Portal=Portal;
        Nodes.push_back(J);
        return int(Nodes.size())-1;
    }
    void Connect(int A,int B,double Length,bool Steps,double Clearance,double Across=0.) {
        const int Id=int(Edges.size());
        Edges.push_back({A,B,Length,Steps,Clearance,Across});
        Nodes[A].Links.push_back(Id);Nodes[B].Links.push_back(Id);
    }
    void Solve() {
        Work.assign(Nodes.size(),State{});
        Groups=0;
        for (int I=0;I<int(Nodes.size());++I) {
            Nodes[I].Top=false;
            Nodes[I].Landing=Nodes[I].Access=false;
        }
        for (int Root=0;Root<int(Nodes.size());++Root) {
            if (Work[Root].Visited) continue;
            std::vector<int> Group{Root};
            Work[Root].Visited=true;
            for (std::size_t K=0;K<Group.size();++K) {
                const int I=Group[K];
                for (int Id:Nodes[I].Links) {
                    const int J=Edges[Id].Other(I);
                    if (Work[J].Visited) continue;
                    Work[J].Visited=true;
                    Group.push_back(J);
                }
            }
            Component(Group);
            ++Groups;
        }
    }
};
} // namespace NRFootbridge
