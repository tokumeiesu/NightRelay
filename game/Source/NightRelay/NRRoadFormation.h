#pragma once
#include "CoreMinimal.h"
#include "Async/Future.h"
#include "NRRiverTerrain.h"

// All coordinates and heights here are in centimetres in the active tangent plane.
// The original DEM and its provenance are retained separately by the region.
class UProceduralMeshComponent;
class FJsonValue;
class AActor;
namespace NRFormation {
enum class ERider : uint8 { Character,Driver,StreetCar,SimulatedCar,Parked };
struct FRider {
    TWeakObjectPtr<AActor> Actor;
    // Preserve wheel/capsule clearance separately from the change of origin.
    double Offset;
    ERider Kind;
};
struct FCell {
    int32 N=1,FarN=1;
    TArray<float> Z;
    // Uniform power-of-two sublattices share the same SW-NE diagonal.
    // Their largest deviation occurs at one of the original vertices.
    int32 Partition(double MaxError)const{
        for(int32 Div=1;Div<N;Div*=2){
            const int32 Skip=N/Div,Pitch=N+1;
            bool Fits=true;
            for(int32 Y=0;Y<=N&&Fits;++Y)for(int32 X=0;X<=N;++X){
                if(X%Skip==0&&Y%Skip==0)continue;
                const int32 L=FMath::Min((X/Skip)*Skip,N-Skip),T=FMath::Min((Y/Skip)*Skip,N-Skip);
                const int32 A=T*Pitch+L,B=A+Skip,C=A+Skip*Pitch,D=C+Skip;
                const double U=double(X-L)/Skip,V=double(Y-T)/Skip;
                const double H=U+V<=1.?Z[A]+(Z[B]-Z[A])*U+(Z[C]-Z[A])*V:
                                         Z[D]+(Z[C]-Z[D])*(1.-U)+(Z[B]-Z[D])*(1.-V);
                if(FMath::Abs(Z[Y*Pitch+X]-H)>MaxError){Fits=false;break;}
            }
            if(Fits)return Div;
        }
        return N;
    }
    int32 BorderDivision(int32 Edge,double Budget)const{
        auto H=[&](int32 I)->double{
            return Z[Edge==0?I*(N+1):Edge==1?I*(N+1)+N:Edge==2?I:N*(N+1)+I];
        };
        for(int32 Div=1;Div<N;Div*=2){
            const int32 Skip=N/Div;bool Fits=true;
            for(int32 I=1;I<N;++I){
                if(I%Skip==0)continue;
                const int32 A=I-I%Skip;
                if(FMath::Abs(H(I)-FMath::Lerp(H(A),H(A+Skip),double(I-A)/Skip))>Budget){Fits=false;break;}
            }
            if(Fits)return Div;
        }
        return N;
    }
    void Downsample(int32 Div){
        if(Div>=N||Div<=0)return;
        const int32 Skip=N/Div;
        for(int32 Y=0;Y<=Div;++Y)for(int32 X=0;X<=Div;++X)
            Z[Y*(Div+1)+X]=Z[(Y*(N+1)+X)*Skip];
        N=Div;
        Z.SetNum((N+1)*(N+1),EAllowShrinking::Yes);
    }
    double At(double X,double Y) const {
        const double U=FMath::Clamp(X,0.,1.)*N,V=FMath::Clamp(Y,0.,1.)*N;
        const int32 I=FMath::Min(int32(U),N-1),J=FMath::Min(int32(V),N-1),K=J*(N+1)+I;
        const double A=U-I,B=V-J;
        // The same diagonal is used for the visual tile, photo overlay and Chaos.
        return A+B<=1. ? Z[K]+(Z[K+1]-Z[K])*A+(Z[K+N+1]-Z[K])*B
                       : Z[K+N+2]+(Z[K+N+1]-Z[K+N+2])*(1.-A)+(Z[K+1]-Z[K+N+2])*(1.-B);
    }
};
using FCells=TMap<FIntPoint,FCell>;
struct FAxis {
    FVector2D A,B;
    double Half,Limit,HubA,HubB;
};
struct FKeep {
    FVector2D A,B;
    double Half,Feather;
};
struct FParcel {
    FVector2D Min,Max;
    TArray<FVector2D,TInlineAllocator<5>> Ring;
    // The broad phase is rectangular. Resolve rotated or concave lots
    // against their actual facade before attenuating a bank.
    double Clearance(FVector2D P,double Radius)const{
        if(P.X<Min.X-Radius||P.X>Max.X+Radius||P.Y<Min.Y-Radius||P.Y>Max.Y+Radius)return Radius;
        double Best=Radius*Radius;
        bool Inside=false;
        auto A=Ring.Last();
        for(const auto& B:Ring){
            const auto D=B-A,U=P-A;
            const double T=FMath::Clamp(FVector2D::DotProduct(U,D)/FMath::Max(.0001,D.SizeSquared()),0.,1.);
            Best=FMath::Min(Best,(U-D*T).SizeSquared());
            if((A.Y>P.Y)!=(B.Y>P.Y)&&P.X<A.X+D.X*U.Y/D.Y)Inside=!Inside;
            A=B;
        }
        return Inside?0.:FMath::Sqrt(Best);
    }
};
struct FLanding {
    FVector2D Joint,Deck;
    double Half;
};
struct FBridgeCeiling {
    FVector2D A,B;
    double Half,RiseA,RiseB,ZA=0.,ZB=0.;
    bool bFlatRiver=false;
};
struct FSheet {
    TArray<FAxis> Roads;
    TArray<FLanding> Landings;
    TArray<FKeep> Structures;
    TArray<FBridgeCeiling> Bridges;
    TArray<FParcel> Lots;
};
// Water scan lines are trapezoids in the same tangent plane as the DEM.
// Keep the channel itself unmodified even when a road is in the same cell.
struct FChannel {
    double North,South,LeftN,RightN,LeftS,RightS;
    double WaterZ=0.;
    bool bHasWater=false;
    struct FSheet {
        FVector2D Mid=FVector2D::ZeroVector;
        double Span=0.;
        NRRiver::ReachField Surface;
    };
    TSharedPtr<const FSheet,ESPMode::ThreadSafe> Sheet;
    double At(const FVector2D& Pt)const{
        if(!Sheet||Sheet->Span<1.||Sheet->Surface.knots.empty())return WaterZ;
        // Project bridge approaches onto the nearest valid cross-section
        // so abutments never read unobserved land knots as zero water height.
        const double X=FMath::Clamp(Pt.X,South,North);
        const double T=FMath::Clamp((North-X)/FMath::Max(.0001,North-South),0.,1.);
        const double Y=FMath::Clamp(Pt.Y,FMath::Lerp(LeftN,LeftS,T),FMath::Lerp(RightN,RightS,T));
        return Sheet->Surface.at(.5+(Y-Sheet->Mid.Y)/Sheet->Span,.5-(X-Sheet->Mid.X)/Sheet->Span);
    }
    template<class DEM>
    static void AddTile(TArray<FChannel>& Into,const TArray<NRRiver::Section>& Rows,
                        FVector2D Mid,double Span,DEM Ground){
        if(Rows.IsEmpty()||Span<1.)return;
        NRRiver::ReachField Field;
        Field.build(Rows.GetData(),Rows.Num(),Span,[&](double U,double V){
            return Ground(FVector2D(Mid.X+(.5-V)*Span,Mid.Y+(U-.5)*Span));
        });
        auto Shared=MakeShared<FSheet,ESPMode::ThreadSafe>();
        Shared->Mid=Mid;Shared->Span=Span;Shared->Surface.knots.swap(Field.knots);
        auto East=[&](double U){return Mid.Y+(U-.5)*Span;};
        for(int32 I=0;I<Rows.Num();++I){
            const auto& R=Rows[I];
            Into.Add(FChannel{Mid.X+(.5-R.y0)*Span,Mid.X+(.5-R.y1)*Span,
                East(R.l0),East(R.r0),East(R.l1),East(R.r1),Field.levels[I],true,Shared});
        }
    }
};
struct FSurvey {
    int32 Grid=0,Sections=1,Side=0;
    double Step=0.,Extent=0.;
    TArray<double> Raw;
    TArray<double> Guide;
    void BuildGuide();
    double RoadObservation(FVector2D P)const {return Interpolate(P,Guide.IsEmpty()?Raw:Guide);}
    double Height(FVector2D P)const {return Interpolate(P,Raw);}
    TSet<FIntPoint> Locked;
    TArray<FKeep> Supports;
    TArray<FChannel> Channels;
    double Interpolate(FVector2D P,const TArray<double>& Field)const {
        const double U=FMath::Clamp((P.Y+Extent)/Step,0.,double(Grid-1)),V=FMath::Clamp((Extent-P.X)/Step,0.,double(Grid-1));
        const int32 X=FMath::Min(int32(U),Grid-2),Y=FMath::Min(int32(V),Grid-2),K=Y*Grid+X;
        const double A=U-X,B=V-Y;
        return A+B<=1.? Field[K]+(Field[K+1]-Field[K])*A+(Field[K+Grid]-Field[K])*B
                      : Field[K+Grid+1]+(Field[K+Grid]-Field[K+Grid+1])*(1.-A)+(Field[K+1]-Field[K+Grid+1])*(1.-B);
    }
    FVector2D World(double X,double Y)const {return {Extent-Y*Step,X*Step-Extent};}
    int32 Owner(FIntPoint C)const {return (C.Y/Side)*Sections+C.X/Side;}
    // Clamp a collar around late page deliveries to the active window,
    // not the page edge. The last two cells blend into the old surface.
    FIntRect Bounds(int32 Section)const{
        if(Section==INDEX_NONE)return FIntRect(0,0,Grid-1,Grid-1);
        const int32 X=(Section%Sections)*Side,Y=(Section/Sections)*Side;
        const int32 Halo=FMath::Clamp(FMath::CeilToInt(7400./Step)+2,4,FMath::Max(4,Side/3));
        return FIntRect(FMath::Max(0,X-Halo),FMath::Max(0,Y-Halo),
                        FMath::Min(Grid-1,X+Side+Halo),FMath::Min(Grid-1,Y+Side+Halo));
    }
};
struct FResult {
    FCells Cells;
    TSet<int32> Owners;
    TSet<FIntPoint> Changed;
    TArray<FBridgeCeiling> Bridges;
    double Peak=0.;
};
using FSource=TSharedPtr<const FSurvey,ESPMode::ThreadSafe>;
using FPage=TSharedPtr<const FSheet,ESPMode::ThreadSafe>;
struct FRequest {
    FSource Source;
    TArray<FPage> Sheets;
    // Visible neighbour tiles keep their old surface until the whole
    // collar is ready. The worker sees no actor or component references.
    int32 Update=INDEX_NONE;
    FCells Previous;
    TArray<FKeep> CommittedSeats;
};
struct FSourceRoad {
    TWeakPtr<FJsonValue> Row;
    int32 Steps=0,Columns=0;
    FBox2D Bounds=FBox2D(ForceInit);
};
struct FPaving {
    TWeakObjectPtr<UProceduralMeshComponent> Mesh;
    TArray<FSourceRoad> Roads;
    int32 Owner=INDEX_NONE;
};
struct FSwap {
    TWeakObjectPtr<UProceduralMeshComponent> From,To;
    int32 Section=INDEX_NONE;
    bool Near=false,bCarved=false;
};
struct FPublication {
    int32 Delivery=INDEX_NONE;
    FResult Result;
    TArray<int32> TerrainQueue;
    TArray<FSwap> Surfaces,Paving;
    int32 NextPaving=0;
    double CookStartedAt=0.;
};
struct FState {
    FSource Source;
    TArray<FPage> Sheets;
    TArray<int32> Pending;
    int32 Processing=INDEX_NONE;
    TArray<FPaving> Installed;
    TUniquePtr<FPublication> Next;
    bool bCollect=false;
    TWeakObjectPtr<UProceduralMeshComponent> Prepared;
    TFuture<FResult> Job;
};
} // namespace NRFormation
