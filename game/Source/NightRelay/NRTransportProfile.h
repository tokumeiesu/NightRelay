#pragma once
#include <algorithm>
#include <cmath>
#include <functional>
#include <queue>
#include <utility>
#include <vector>

// Elevations in centimetres. A common junction is a single vertex regardless of
// the number of carriageways or the orientation of its incoming centre lines.
namespace NRTransportProfile {
class Network {
    using Item=std::pair<double,int>;
    struct Link { int To, Next; double Rise; };
    struct Vertex {
        double Sum=0., Weight=0., Minimum=-1.e9, Z=0.;
        int Head=-1;
    };
    std::vector<Link> Links;
    std::vector<Vertex> Vertices;
    std::vector<std::pair<int,double>> Ceilings;

    // Minimum cost envelope. Start only at violated constraints, so an already
    // graded street incurs a linear scan and no priority-queue allocations.
    void Envelope(std::vector<double>& V) const {
        std::priority_queue<Item,std::vector<Item>,std::greater<Item>> Pending;
        auto Relax=[&](int Id) {
            const double Value=V[Id];
            for (int I=Vertices[Id].Head;I>=0;I=Links[I].Next) {
                const auto& E=Links[I];
                const double Limit=Value+E.Rise;
                if (V[E.To]>Limit+1.e-7) {
                    V[E.To]=Limit;
                    Pending.emplace(Limit,E.To);
                }
            }
        };
        for (int I=0;I<int(V.size());++I) Relax(I);
        while (!Pending.empty()) {
            auto Front=Pending.top();
            Pending.pop();
            if (V[Front.second]>=Front.first) Relax(Front.second);
        }
    }
public:
    explicit Network(int Shared=0):Vertices(Shared) {}
    int Add(double Target,double Weight,double Floor=-1.e9,int Joint=-1) {
        if (Joint<0) { Joint=int(Vertices.size()); Vertices.emplace_back(); }
        auto& V=Vertices[Joint];
        V.Sum+=Target*Weight; V.Weight+=Weight;
        V.Minimum=std::max(V.Minimum,Floor);
        return Joint;
    }
    void LinkPair(int A,int B,double MaxRise) {
        if (A==B) return;
        for (int I:{A,B}) {
            auto& V=Vertices[I];
            Links.push_back({I==A?B:A,V.Head,std::max(0.,MaxRise)});
            V.Head=int(Links.size())-1;
        }
    }
    void Cap(int Id,double Limit) {
        if (Id>=0 && std::isfinite(Limit)) Ceilings.emplace_back(Id,Limit);
    }
    void Solve() {
        std::vector<double> High,Low,Clearance;
        High.reserve(Vertices.size()); Low.reserve(Vertices.size()); Clearance.reserve(Vertices.size());
        for (auto& V:Vertices) {
            const double Z=V.Weight>0.?V.Sum/V.Weight:0.;
            High.push_back(Z); Low.push_back(-Z); Clearance.push_back(-V.Minimum);
        }
        Envelope(High);
        Envelope(Low);
        Envelope(Clearance);
        // Carry portal cuts back along the same bounded approach gradients.
        // A water or crossing clearance remains a hard lower bound.
        std::vector<double> Upper;
        if (!Ceilings.empty()) {
            Upper.assign(Vertices.size(),1.e9);
            for (const auto& C:Ceilings) Upper[C.first]=std::min(Upper[C.first],C.second);
            Envelope(Upper);
        }
        for (int I=0;I<int(Vertices.size());++I) {
            const double Target=(High[I]-Low[I])*.5;
            Vertices[I].Z=std::max(-Clearance[I],Upper.empty()?Target:std::min(Target,Upper[I]));
        }
    }
    double At(int I) const { return Vertices[I].Z; }
};
} // namespace NRTransportProfile
