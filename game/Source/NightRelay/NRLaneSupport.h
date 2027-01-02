#pragma once
#include "CoreMinimal.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/World.h"
#include "CollisionQueryParams.h"
#include "ProceduralMeshComponent.h"
#include "GameFramework/Actor.h"

// Centimetres along the assembled route. Only bridge interiors require
// a tagged, driveable deck. A small portal margin accepts the ground joint.
struct FNRLaneFloor {
    double Begin=0.,End=0.;
    int32 Grade=0;
};
struct FNRLaneFloors {
    TArray<FNRLaneFloor> Runs;
    struct FChange {double At,Pace;};
    TArray<FChange> Limits;
    void LimitAt(double Station,double Pace){
        if(Pace>0.&&(Limits.IsEmpty()||FMath::Abs(Limits.Last().Pace-Pace)>.01))
            Limits.Add({Station,Pace});
    }
    double Cruise(double At,double Default)const{
        if(Limits.IsEmpty())return Default;
        double Target=Limits[0].Pace;
        for(int32 I=1;I<Limits.Num();++I){
            const auto& V=Limits[I];
            const double Distance=(V.At-At)*.01;
            if(Distance<=0.)Target=V.Pace;
            else Target=FMath::Min(Target,FMath::Sqrt(V.Pace*V.Pace+4.2*Distance));
        }
        return Target;
    }
    void Shift(double Cut,double Scale=1.){
        for(auto& L:Limits)L.At=(L.At-Cut)*Scale;
        while(Limits.Num()>1&&Limits[1].At<=0.)Limits.RemoveAt(0,1,EAllowShrinking::No);
        for(auto& Run:Runs){Run.Begin=(Run.Begin-Cut)*Scale;Run.End=(Run.End-Cut)*Scale;}
        Runs.RemoveAll([](const auto& Run){return Run.End<=0.;});
    }
    void Append(double Start,double End,const TArray<FNRLaneFloor>& Relative){
        for(const auto& Run:Relative){
            const double A=FMath::Lerp(Start,End,Run.Begin),B=FMath::Lerp(Start,End,Run.End);
            if(B-A<1.)continue;
            if(Runs.Num()&&Runs.Last().Grade==Run.Grade&&FMath::Abs(Runs.Last().End-A)<85.)
                Runs.Last().End=B;
            else Runs.Add({A,B,Run.Grade});
        }
    }
    int32 Required(double At)const{
        for(const auto& Run:Runs){
            const double Portal=FMath::Min(235.,(Run.End-Run.Begin)*.18);
            if(At>=Run.Begin+Portal&&At<=Run.End-Portal)return Run.Grade;
        }
        return INDEX_NONE;
    }
};

// A runtime lookup of the actual asphalt strips. Feet-only bridges and
// scenery do not participate. Weak references follow tile lifetime.
class FNRLaneSupport {
public:
    struct FStrip {
        FVector A,B;
        double Half=0.;
        int32 Grade=0;
    };
private:
    struct FContact {
        TWeakObjectPtr<UPrimitiveComponent> Owner;
        FStrip Strip;
    };
    TMap<FIntPoint,TArray<FContact>> Cells;
    int32 Published=0;
    static FIntPoint Cell(const FVector& P){return FIntPoint(static_cast<int32>(FMath::FloorToInt(P.X/1800.)),static_cast<int32>(FMath::FloorToInt(P.Y/1800.)));}
    static bool Stale(const FContact& C){
        const auto* Owner=C.Owner.Get();
        return !Owner||!Owner->IsRegistered()||!Owner->IsVisible()||Owner->ComponentHasTag(TEXT("NRRoadDraft"))||Owner->GetCollisionEnabled()==ECollisionEnabled::NoCollision;
    }
public:
    // Added only for the spans which actually emitted a concrete side wall.
    // Keep mounts separate from the lane floor so they can never support a car.
    struct FParapet {
        FVector A,B;
        FVector2D Out;
    };
private:
    struct FRailFace {
        TWeakObjectPtr<UPrimitiveComponent> Owner;
        FParapet Span;
    };
    TMap<FIntPoint,TArray<FRailFace>> Parapets;
    int32 RailPages=0;
public:
    void PublishParapets(UPrimitiveComponent* Mesh,const TArray<FParapet>& Mounts){
        if(!Mesh||Mounts.IsEmpty())return;
        if(++RailPages%20==0){
            for(auto It=Parapets.CreateIterator();It;++It){
                It.Value().RemoveAllSwap([](const FRailFace& E){return !E.Owner.IsValid();},EAllowShrinking::No);
                if(It.Value().IsEmpty())It.RemoveCurrent();
            }
        }
        const FVector Pad(105.,105.,0.);
        for(const auto& Run:Mounts){
            if(Run.A.ContainsNaN()||Run.B.ContainsNaN()||Run.Out.ContainsNaN()||
               FVector::DistSquared2D(Run.A,Run.B)>FMath::Square(9000.))continue;
            const auto Lo=Cell(Run.A.ComponentMin(Run.B)-Pad),Hi=Cell(Run.A.ComponentMax(Run.B)+Pad);
            for(int32 I=Lo.X;I<=Hi.X;++I)for(int32 J=Lo.Y;J<=Hi.Y;++J)
                Parapets.FindOrAdd(FIntPoint(I,J)).Add({Mesh,Run});
        }
    }
    bool ParapetAt(FVector2D Edge,FVector2D Out,double Z,FVector& Cap)const{
        const auto* Found=Parapets.Find(Cell(FVector(Edge,Z)));
        if(!Found)return false;
        double Best=1.e12;
        for(const auto& Entry:*Found){
            const auto* Mesh=Entry.Owner.Get();
            if(!Mesh||!Mesh->IsRegistered()||!Mesh->IsVisible())continue;
            const auto& R=Entry.Span;
            if((Out|R.Out)<.93)continue;
            const auto Axis=FVector2D(R.B-R.A);
            const double Length=Axis.Size();
            if(Length<37.)continue;
            const double T=FMath::Clamp(((Edge-FVector2D(R.A))|Axis)/(Length*Length),15./Length,1.-15./Length);
            const auto P=FMath::Lerp(R.A,R.B,T);
            const auto Shift=FVector2D(P)-Edge;
            const double DZ=FMath::Abs(P.Z-Z-65.);
            if(DZ>46.||(Shift|Out)<-37.||(Shift|Out)>31.||Shift.SizeSquared()>FMath::Square(55.))continue;
            const double Score=Shift.SizeSquared()+DZ*DZ;
            if(Score>=Best)continue;
            Best=Score;Cap=P;
        }
        return Best<1.e11;
    }
    void Publish(UPrimitiveComponent* Mesh,const TArray<FStrip>& Strips){
        if(!Mesh||Strips.IsEmpty())return;
        if(++Published%32==0){
            for(auto It=Cells.CreateIterator();It;++It){
                It.Value().RemoveAllSwap([](const FContact& Entry){return Stale(Entry)&&(!Entry.Owner.IsValid()||!Entry.Owner->ComponentHasTag(TEXT("NRRoadDraft")));},EAllowShrinking::No);
                if(It.Value().IsEmpty())It.RemoveCurrent();
            }
        }
        for(const auto& S:Strips){
            if(S.A.ContainsNaN()||S.B.ContainsNaN()||S.Half<=0.||S.Half>2400.)continue;
            const FVector Pad(S.Half+50.,S.Half+50.,0.);
            const FIntPoint Lo=Cell(S.A.ComponentMin(S.B)-Pad),Hi=Cell(S.A.ComponentMax(S.B)+Pad);
            if(Hi.X-Lo.X>10||Hi.Y-Lo.Y>10)continue;
            for(int32 X=Lo.X;X<=Hi.X;++X)for(int32 Y=Lo.Y;Y<=Hi.Y;++Y)
                Cells.FindOrAdd(FIntPoint(X,Y)).Add(FContact{Mesh,S});
        }
    }
    // FBatch always places asphalt first. Collision faces in the next
    // sections can be kerbs, barriers, stairs, the bore roof or rail parts.
    static bool RunningFace(const FHitResult& Hit){
        auto* Mesh=Cast<UProceduralMeshComponent>(Hit.GetComponent());
        if(!Mesh||!Mesh->IsRegistered()||!Mesh->IsVisible()||Mesh->bHiddenInGame||
           Mesh->GetCollisionEnabled()==ECollisionEnabled::NoCollision||
           !Mesh->GetOwner()||Mesh->GetOwner()->IsHidden()||Mesh->ComponentHasTag(TEXT("NRRoadDraft"))||
           Hit.bStartPenetrating||Hit.ImpactPoint.ContainsNaN()||!(Hit.ImpactNormal.Z>=.79))return false;
        if(!Mesh->ComponentHasTag(TEXT("NRGroundPaving"))&&!Mesh->ComponentHasTag(TEXT("NRPhysicalPavement"))&&
           !Mesh->ComponentHasTag(TEXT("NRMappedBore"))&&!Mesh->ComponentHasTag(TEXT("NRPortalBridge"))&&
           !Mesh->ComponentHasTag(TEXT("NRBoreJunction")))return false;
        const auto* Top=Mesh->GetProcMeshSection(0);
        if(!Top||!Top->bSectionVisible||!Top->bEnableCollision||Top->ProcIndexBuffer.Num()<3)return false;
        if(Hit.FaceIndex==INDEX_NONE)return Mesh->GetNumSections()==1;
        return Hit.FaceIndex>=0&&Hit.FaceIndex<Top->ProcIndexBuffer.Num()/3;
    }
    bool Supports(const FHitResult& Hit,const FVector& Heading,int32 Grade)const{
        if(!RunningFace(Hit))return false;
        if(Grade==INDEX_NONE)return true;
        const auto* Mesh=Hit.GetComponent();
        if(!Mesh||!Mesh->IsVisible()||Mesh->ComponentHasTag(TEXT("NRRoadDraft"))||!Mesh->ComponentHasTag(TEXT("NRRoadDeck")))return false;
        const auto* List=Cells.Find(Cell(Hit.ImpactPoint));if(!List)return false;
        for(const auto& C:*List){
            if(C.Owner.Get()!=Mesh||Stale(C))continue;
            const auto& S=C.Strip;
            if(S.Grade<0||(Grade>0&&S.Grade>0&&S.Grade!=Grade))continue;
            const auto D=S.B-S.A;
            const double L=D.SizeSquared2D();
            if(L<1.||FMath::Abs(D.GetSafeNormal2D()|Heading)<.61)continue;
            const FVector T=Hit.ImpactPoint-S.A;
            const double U=(T.X*D.X+T.Y*D.Y)/L;
            if(U<-.12||U>1.12)continue;
            const FVector Delta=T-D*U;
            if(FMath::Abs(Delta.Z)<48.&&Delta.SizeSquared2D()<=FMath::Square(S.Half+24.))return true;
        }
        return false;
    }
    // Seed only on a published surface road. The same city component
    // can contain both an upper deck and a road at grade. Descend past
    // an upper hit rather than ignoring both floors of the component.
    bool AtGrade(const FHitResult& Hit)const{
        const auto* Owner=Hit.GetComponent();
        if(!RunningFace(Hit))return false;
        if(!Owner->ComponentHasTag(TEXT("NRRoadDeck")))return true;
        if(!Owner->ComponentHasTag(TEXT("NRCorridorMesh")))return false;
        const auto* Entries=Cells.Find(Cell(Hit.ImpactPoint));
        if(!Entries)return false;
        for(const auto& C:*Entries){
            if(C.Owner.Get()!=Owner||C.Strip.Grade!=0||Stale(C))continue;
            const FVector Axis=C.Strip.B-C.Strip.A,Off=Hit.ImpactPoint-C.Strip.A;
            const double T=FMath::Clamp((Off.X*Axis.X+Off.Y*Axis.Y)/FMath::Max(1.,Axis.SizeSquared2D()),0.,1.);
            const FVector Delta=Off-Axis*T;
            if(FMath::Abs(Delta.Z)<36.&&Delta.SizeSquared2D()<=FMath::Square(C.Strip.Half+12.))return true;
        }
        return false;
    }
    static bool SpawnFloor(UWorld* World,FHitResult& Hit,FVector Center,double Range,FCollisionQueryParams Query,
                           const FNRLaneSupport* Network=nullptr){
        if(!World||Range<=0.)return false;
        Query.bReturnFaceIndex=true;Query.bTraceComplex=true;
        const FVector Up(0.,0.,Range),End=Center-Up;
        FVector Start=Center+Up;
        for(int32 I=0;I<12&&Start.Z>End.Z;++I){
            if(!World->LineTraceSingleByChannel(Hit,Start,End,ECC_Visibility,Query))return false;
            auto* Primitive=Hit.GetComponent();if(!Primitive)return false;
            if(Network?Network->AtGrade(Hit):(!Primitive->ComponentHasTag(TEXT("NRRoadDeck"))&&RunningFace(Hit)))return true;
            if(Primitive->ComponentHasTag(TEXT("NRRoadDeck"))&&!Hit.bStartPenetrating&&Hit.ImpactPoint.Z<=Start.Z){
                Start.Z=Hit.ImpactPoint.Z-4.;continue;
            }
            Query.AddIgnoredComponent(Primitive);
        }
        return false;
    }
};
