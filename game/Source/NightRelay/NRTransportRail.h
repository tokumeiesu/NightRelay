#pragma once
#include "CoreMinimal.h"

// Local centimetres. One axis describes a pair of rails, not a paved strip.
// The two directions of a double track remain separate even on a shared slab.
namespace NRTransportRail {
struct FAxis {
    FVector2D A, B, Dir;
    FVector2D RightA, RightB;
    double Length, HalfGauge;
    bool bMapped, bWire, bBridge;
};

struct FIndex {
    TArray<FAxis> Axes;
    TMap<FIntPoint,TArray<int32,TInlineAllocator<8>>> Cells;
    int32 MappedCount = 0;
    static constexpr double CellCm = 1600.;
    static FIntPoint Key(const FVector2D& P) {
        return {FMath::FloorToInt32(P.X/CellCm), FMath::FloorToInt32(P.Y/CellCm)};
    }
    bool Near(const FVector2D& P, double Radius, FVector2D Axis = FVector2D::ZeroVector,
              double MinDot = .82, bool bRequireMapped = false) const {
        if (Axes.IsEmpty()) return false;
        const FVector2D Pad(Radius,Radius);
        const auto Lo = Key(P-Pad), Hi = Key(P+Pad);
        for (int32 Y=Lo.Y; Y<=Hi.Y; ++Y) for (int32 X=Lo.X; X<=Hi.X; ++X)
            if (const auto* Ids=Cells.Find(FIntPoint(X,Y))) for (int32 I:*Ids) {
                const auto& T=Axes[I];
                if ((bRequireMapped && !T.bMapped) ||
                    (!Axis.IsNearlyZero() && FMath::Abs(Axis|T.Dir)<MinDot)) continue;
                const double Along=FMath::Clamp((P-T.A)|T.Dir,0.,T.Length);
                if ((T.A+T.Dir*Along-P).SizeSquared()<=Radius*Radius) return true;
            }
        return false;
    }

    void Add(FVector2D A, FVector2D B, double HalfGauge, bool bMapped, bool bWire, bool bBridge,
             FVector2D RA=FVector2D::ZeroVector, FVector2D RB=FVector2D::ZeroVector) {
        const double L=(B-A).Size();
        if (!FMath::IsFinite(L) || L<3. || L>12000. || Axes.Num()>=100000) return;
        const FVector2D Dir=(B-A)/L, Right(-Dir.Y,Dir.X);
        auto Joint=[&](FVector2D V) {
            const double D=Right|V;
            if (!FMath::IsFinite(D) || FMath::Abs(D)<.88 || V.SizeSquared()>1.7) return Right;
            return D<0. ? -V : V;
        };
        RA=Joint(RA); RB=Joint(RB);
        // Supplied fixture paths have priority. Clip fallback coverage in short
        // pieces so a partial provider overlap never erases the end of a route.
        const int32 N=FMath::Max(1,FMath::CeilToInt32(L/180.));
        for (int32 I=0; I<N; ++I) {
            const double U=double(I)/N, V=double(I+1)/N;
            const auto P=FMath::Lerp(A,B,U), Q=FMath::Lerp(A,B,V);
            const auto M=(P+Q)*.5;
            if ((!bMapped && Near(M,95.,Dir,.95,true)) ||
                (Near(M,15.,Dir,.997) && Near(P,18.,Dir,.997) && Near(Q,18.,Dir,.997))) continue;
            const int32 Id=Axes.Add({P,Q,Dir,FMath::Lerp(RA,RB,U),FMath::Lerp(RA,RB,V),
                                    L/N,HalfGauge,bMapped,bWire,bBridge});
            if (bMapped) ++MappedCount;
            const auto K0=Key(P), K1=Key(Q);
            for (int32 Y=FMath::Min(K0.Y,K1.Y);Y<=FMath::Max(K0.Y,K1.Y);++Y)
                for (int32 X=FMath::Min(K0.X,K1.X);X<=FMath::Max(K0.X,K1.X);++X)
                    Cells.FindOrAdd(FIntPoint(X,Y)).Add(Id);
        }
    }
};

struct FTrackSource{
    FString Id;
    TArray<FVector2D,TInlineAllocator<2>> Points;
    FVector2D RightA=FVector2D::ZeroVector,RightB=FVector2D::ZeroVector;
    double HalfGauge=71.75,Height=0.,WireHeight=550.;
    int32 Grade=0;
    bool Tram=false,Shared=false,Crossing=false,Wire=false;
    bool Subway=false,Tunnel=false,Covered=false,EndA=false,EndB=false,Seam=false;
    double Depth=0.;
    FString Way;
};
struct FTrackStation{
    FVector Head;
    FVector2D Right;
    bool Flush=false,Bridge=false,Embedded=false,Tunnel=false,Subway=false,Covered=false;
};
struct FTrackPlan{
    TArray<FTrackStation> Stations;
    double HalfGauge=71.75,WireHeight=550.;
    bool Wire=false,Tram=false;
};
struct FStop {
    FString Id,Name,Parent;
    FVector2D Point=FVector2D::ZeroVector,Anchor=FVector2D::ZeroVector,Out=FVector2D::ZeroVector;
    bool HasAnchor=false,Entry=false,Metro=false,Tram=false;
    int32 Grade=0;
};
struct FSourceTile {
    FString Receipt;
    TArray<FAxis> Lines;
    TArray<FTrackSource> Tracks;
    TArray<FStop> Stops;
};
} // namespace NRTransportRail
