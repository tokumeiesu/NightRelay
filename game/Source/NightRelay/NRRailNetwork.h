#pragma once
#include "NRTransportRail.h"
#include "NRRoadTrench.h"

// Immutable during play. The topology solver fills this on the corridor
// worker, then it is published together with the draw and collision sections.
namespace NRTransportRail {
struct FSpan3 {
    FVector A,B;
    bool Tram=false,Metro=false,Bridge=false,Tunnel=false;
    int32 Grade=0;
};
struct FPin {
    FVector P=FVector::ZeroVector,Heading=FVector::ForwardVector;
    double Distance=DBL_MAX;
    bool Bridge=false,Tunnel=false,Tram=false,Metro=false;
    int32 Index=INDEX_NONE;
};
struct FPlatform {
    FVector Track=FVector::ZeroVector,Facing=FVector::ForwardVector,Side=FVector::RightVector;
    FVector Center=FVector::ZeroVector;
    double Half=0.,Width=0.;
    FString Name,Key;
    bool Underground=false,Tram=false;
    // Sampled centreline of the platform, in the local forward frame.
    // Car doors, the edge treatment, stair landings and floor recovery use
    // the same curve. The centre of each coach is at rail-head level.
    int32 Grade=-100;
    static constexpr double StepHeight=78.2,TrainClear=178.;
    struct FRow {FVector Center,Out;};
    TArray<FRow> Curve;
    FRow Section(double S)const{
        if(Curve.Num()<2||Half<1.)return {Center+Facing*S,Side};
        const double F=FMath::Clamp((S+Half)/(2.*Half),0.,1.)*(Curve.Num()-1);
        const int32 I=FMath::Clamp(FMath::FloorToInt(F),0,Curve.Num()-2);
        return {FMath::Lerp(Curve[I].Center,Curve[I+1].Center,F-I),
                FMath::Lerp(Curve[I].Out,Curve[I+1].Out,F-I).GetSafeNormal2D()};
    }
    FVector At(double S,double Across=0.,double Z=0.)const{
        const auto Row=Section(S);
        return Row.Center+Row.Out*Across+FVector::UpVector*Z;
    }
    FVector RailAt(double S)const{
        if(!Underground)return Track+Facing*S;
        const auto Row=Section(S);
        return Row.Center-Row.Out*(Width*.5+TrainClear)-FVector::UpVector*StepHeight;
    }
    double Along(FVector P)const{
        double S=FMath::Clamp((P-Center)|Facing,-Half,Half);
        if(Curve.Num()>=2)for(int32 Pass=0;Pass<2;++Pass){
            const auto Row=Section(S);
            S=FMath::Clamp(S+((P-Row.Center)|FVector::CrossProduct(Row.Out,FVector::UpVector)),-Half,Half);
        }
        return S;
    }
};
struct FRoute {
    FString Id,Origin,Destination,End;
    TArray<FVector> Points;
    TArray<double> Length;
    FVector BeginDoor=FVector::ZeroVector,EndDoor=FVector::ZeroVector;
    struct FCallingPoint{
        FString Key,Name;
        FVector Platform=FVector::ZeroVector;
        double At=0.;
    };
    TArray<FCallingPoint> Stops;
    bool Metro=false,Tram=false;
    int32 NextStop(double Position,bool Reverse)const{
        for(int32 I=0;I<Stops.Num();++I){
            const int32 K=Reverse?Stops.Num()-1-I:I;
            if(Reverse?Stops[K].At<Position-.001:Stops[K].At>Position+.001)return K;
        }
        return INDEX_NONE;
    }
    int32 StationAt(double Position)const{
        return Stops.IndexOfByPredicate([&](const auto& H){return FMath::Abs(H.At-Position)<.01;});
    }
    FVector At(double Distance)const{
        if(Points.Num()<2)return Points.IsEmpty()?FVector::ZeroVector:Points[0];
        int32 L=0,H=Length.Num()-1;
        while(H-L>1){const int32 M=(L+H)/2;if(Length[M]<Distance)L=M;else H=M;}
        const double Alpha=FMath::Clamp((Distance-Length[L])/FMath::Max(.0001,Length[H]-Length[L]),0.,1.);
        return FMath::Lerp(Points[L],Points[H],Alpha);
    }
};
struct FFootway {FVector A,B;double Half;};
struct FAccess {
    FVector Entrance,Foot,Front;
    FString Label;
    int32 Station=INDEX_NONE;
};
struct FNetwork {
    TArray<FSpan3> Spans;
    TMap<FIntPoint,TArray<int32,TInlineAllocator<8>>> Index;
    TArray<NRRoadTrench::Cut> Cuts;
    TMap<FIntPoint,TArray<FFootway>> Floors;
    TMap<FString,FAccess> Access;
    TArray<FPlatform> Platforms;
    TArray<TSharedPtr<const FRoute>> Services;
    TSet<FString> Managed;
    static constexpr double CellSize=3600.;
    static FIntPoint Bin(FVector2D P){
        return FIntPoint(FMath::FloorToInt(P.X/CellSize),FMath::FloorToInt(P.Y/CellSize));
    }
    void Floor(FVector A,FVector B,double Half){
        // Keep the cell footprint of a long diagonal passage proportional
        // to its length. Floor recovery only examines the cell underfoot.
        const int32 Count=FMath::Max(1,FMath::CeilToInt(FVector::Dist2D(A,B)/CellSize));
        const auto Pad=FVector(Half+49.);
        for(int32 K=0;K<Count;++K){
            const auto P=FMath::Lerp(A,B,double(K)/Count),Q=FMath::Lerp(A,B,double(K+1)/Count);
            const auto Lo=Bin(FVector2D(P.ComponentMin(Q)-Pad)),Hi=Bin(FVector2D(P.ComponentMax(Q)+Pad));
            for(int32 X=Lo.X;X<=Hi.X;++X)for(int32 Y=Lo.Y;Y<=Hi.Y;++Y)
                Floors.FindOrAdd(FIntPoint(X,Y)).Add({P,Q,Half});
        }
    }
    void Add(FSpan3 Span){
        const int32 Id=Spans.Add(Span);
        if(Span.Tunnel)Floor(Span.A-FVector(0,0,17.),Span.B-FVector(0,0,17.),237.);
        const FIntPoint A=Bin(FVector2D(Span.A)),B=Bin(FVector2D(Span.B));
        for(int32 U=FMath::Min(A.X,B.X);U<=FMath::Max(A.X,B.X);++U)
            for(int32 V=FMath::Min(A.Y,B.Y);V<=FMath::Max(A.Y,B.Y);++V)
                Index.FindOrAdd({U,V}).Add(Id);
    }
    bool Nearest(FVector2D XY,double Radius,FPin& Hit,FVector2D Aim=FVector2D::ZeroVector,
                 int32 Tram=-1,int32 Metro=-1,double LastZ=DBL_MAX,int32 Layer=INDEX_NONE-99,
                 int32 Buried=-1,bool ExactLevel=false,double VerticalTolerance=DBL_MAX)const{
        if(Spans.IsEmpty()||Radius<=0.)return false;
        const auto Lo=Bin(XY-FVector2D(Radius,Radius)),Hi=Bin(XY+FVector2D(Radius,Radius));
        const auto F=Aim.GetSafeNormal();
        double Score=DBL_MAX;bool Found=false;
        for(int32 U=Lo.X;U<=Hi.X;++U)for(int32 V=Lo.Y;V<=Hi.Y;++V){
            const auto* Candidates=Index.Find(FIntPoint(U,V));if(!Candidates)continue;
            for(int32 Id:*Candidates){
                const auto& S=Spans[Id];
                if(Tram>=0&&int32(S.Tram)!=Tram)continue;
                if(Buried>=0&&int32(S.Tunnel)!=Buried)continue;
                if(ExactLevel&&Layer!=-100&&S.Grade!=Layer)continue;
                if(Metro==1&&!S.Metro&&!S.Tunnel)continue;
                const FVector2D A(S.A),D=FVector2D(S.B)-A;
                const double T=FMath::Clamp(((XY-A)|D)/FMath::Max(1.,D.SizeSquared()),0.,1.);
                const auto P=FMath::Lerp(S.A,S.B,T);
                const double R=(FVector2D(P)-XY).Size();if(R>Radius)continue;
                if(LastZ!=DBL_MAX&&FMath::Abs(LastZ-P.Z)>VerticalTolerance)continue;
                const double Alignment=F.IsNearlyZero()?1.:(F|D.GetSafeNormal());
                const double Error=R+(1.-FMath::Abs(Alignment))*FMath::Min(1820.,Radius*.57)
                    +(Metro>=0&&int32(S.Metro)!=Metro?Radius*.81:0.)
                    +(Layer!=-100&&S.Grade!=Layer?640.:0.)
                    +(LastZ==DBL_MAX?0.:FMath::Min(3000.,FMath::Abs(P.Z-LastZ)*2.1));
                if(Error>=Score)continue;
                Score=Error;Found=true;
                Hit={P,(S.B-S.A).GetSafeNormal()*(Alignment<0.?-1.:1.),R,S.Bridge,S.Tunnel,S.Tram,S.Metro,Id};
            }
        }
        return Found;
    }
    // Keep station concrete and stairs out of every live track envelope,
    // including sidings, parallel tracks and lines crossing at other depths.
    bool InTrainWay(FVector P,double Radius,double RoomHeight)const{
        const double Limit=Radius+158.;
        const auto Pad=FVector2D(Limit,Limit);
        const auto Lo=Bin(FVector2D(P)-Pad),Hi=Bin(FVector2D(P)+Pad);
        for(int32 X=Lo.X;X<=Hi.X;++X)for(int32 Y=Lo.Y;Y<=Hi.Y;++Y){
            const auto* Group=Index.Find({X,Y});if(!Group)continue;
            for(int32 Id:*Group){
                const auto& S=Spans[Id];
                const FVector2D D(S.B-S.A);
                const double T=FMath::Clamp((FVector2D(P-S.A)|D)/FMath::Max(1.,D.SizeSquared()),0.,1.);
                const auto At=FMath::Lerp(S.A,S.B,T);
                if(P.Z-43.>At.Z+412.||P.Z+RoomHeight<At.Z-42.)continue;
                if(FVector::DistSquared2D(At,P)<Limit*Limit)return true;
            }
        }
        return false;
    }
    // Sweep a complete span, including its clearance, against a sloping
    // rectangular structure. Point samples alone miss diagonal crossings.
    bool InPlatformWay(FVector A,FVector B,FVector Across,double HalfWidth,double Below,double Above)const{
        if(Spans.IsEmpty())return false;
        const auto Forward=(B-A).GetSafeNormal2D();
        const double Length=FVector::Dist2D(A,B);
        if(Length<.1||Forward.IsNearlyZero())return false;
        const auto Side=Across.GetSafeNormal2D();
        const FVector Pad(HalfWidth+186.);
        const auto Lo=Bin(FVector2D(A.ComponentMin(B)-Pad)),Hi=Bin(FVector2D(A.ComponentMax(B)+Pad));
        for(int32 X=Lo.X;X<=Hi.X;++X)for(int32 Y=Lo.Y;Y<=Hi.Y;++Y){
            const auto* List=Index.Find(FIntPoint(X,Y));if(!List)continue;
            for(int32 K:*List){
                const auto& Rail=Spans[K];
                const FVector P=Rail.A-A,D=Rail.B-Rail.A;
                const double Margin=Rail.Tram?131.:155.;
                double Start=0.,End=1.;
                auto Clip=[&](double Base,double Rate,double Low,double High){
                    if(FMath::Abs(Rate)<1.e-6)return Base>=Low&&Base<=High;
                    const double First=(Low-Base)/Rate,Last=(High-Base)/Rate;
                    Start=FMath::Max(Start,FMath::Min(First,Last));
                    End=FMath::Min(End,FMath::Max(First,Last));
                    return Start<=End;
                };
                if(!Clip(P|Forward,D|Forward,-Margin,Length+Margin)||
                   !Clip(P|Side,D|Side,-HalfWidth-Margin,HalfWidth+Margin))continue;
                const double Grade=(B.Z-A.Z)/Length;
                if(Clip(P.Z-Grade*(P|Forward),D.Z-Grade*(D|Forward),-Below-408.,Above+36.))return true;
            }
        }
        return false;
    }
    // Only carve the portion inside the passage, preserving overlying streets,
    // the hilltop and neighboring tracks that pass at other elevations.
    void Aperture(FVector A,FVector B,FVector SideA,FVector SideB,double Bottom,double Top,bool Open=true){
        auto U=FVector2D(B-A);const double L=U.SizeSquared();if(L<1.)return;
        NRRoadTrench::Cut C;int32 K=0;
        for(const auto& P:{A-SideA,B-SideB,B+SideB,A+SideA})C.p[K++]={P.X,P.Y,P.Z};
        if(!C.prepare())return;
        const FVector2D G=U*((B.Z-A.Z)/L);
        const double D=A.Z-(G|FVector2D(A));
        C.limits.push_back({-G.X,-G.Y,1.,-D-Bottom});
        C.limits.push_back({G.X,G.Y,-1.,D+Top});
        C.daylight=Open;Cuts.Add(MoveTemp(C));
    }
};
}
