#pragma once
#include "CoreMinimal.h"
#include "NRTrafficMath.h"
#include "NRTrafficSight.h"
#include "NRSignalCycle.h"
#include "NRLaneIndex.h"
#include "NRStreetCars.h"
#include "NRBreakage.h"
#include "NRSHA256.h"
#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Pawn.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "Misc/FileHelper.h"
#include "Serialization/JsonSerializer.h"

// NPC-only substitute when a local Chaos wheel rig cannot be spawned. It uses
// the same verified direction/geometry as the physical preview, never generic roads.
class FNRLocalTraffic {
    struct FAgent {
        TWeakObjectPtr<AActor> Car;
        FNRLaneIndex::FCursor Link;
        TArray<NRPathMath::Point> Path;
        FNRTrafficSight::FLifetime Life;
        FNRStreetCar Appearance;
        double Along=0.,End=0.,Speed=0.,Limit=0.,Stopped=0.;
    };
    TArray<FAgent> Agents;
    double NextSpawn=0.;
    static constexpr double HalfHeight=64.;
    static bool Ground(UWorld* W,const FVector& At,double Base,double Window,const FCollisionQueryParams& Q,FHitResult& H){
        const FVector P(At.X,At.Y,Base);
        return W->LineTraceSingleByChannel(H,P+FVector(0,0,Window),P-FVector(0,0,Window),ECC_Visibility,Q)&&
             H.ImpactNormal.Z>=.79;
    }
    // A parked kinematic NPC also needs a live floor after a stream swap.
    // Roofs, another car, rails and a disabled draft cannot carry a lane.
    static bool RunningFace(const FHitResult& Hit){
        const auto* Mesh=Hit.GetComponent();
        if(!Mesh||!Mesh->IsVisible()||Mesh->ComponentHasTag(TEXT("NRRoadDraft")))return false;
        if(Mesh->GetCollisionObjectType()!=ECC_WorldStatic&&
           (Mesh->GetCollisionObjectType()==ECC_Vehicle||Mesh->GetCollisionObjectType()==ECC_Pawn))return false;
        if(Mesh->ComponentHasTag(TEXT("NRRoadDeck")))
            return Mesh->ComponentHasTag(TEXT("NRPhysicalPavement"))||Mesh->ComponentHasTag(TEXT("NRMappedBore"))||
                   Mesh->ComponentHasTag(TEXT("NRPortalBridge"))||Mesh->ComponentHasTag(TEXT("NRBoreJunction"));
        return Mesh->ComponentHasTag(TEXT("NRGroundPaving"))||Mesh->ComponentHasTag(TEXT("NRDriveTerrain"))||
               Mesh->ComponentHasTag(TEXT("NRGroundTerrain"))||Mesh->ComponentHasTag(TEXT("NRTerrain"));
    }
    static FVector AsPosition(const NRTrafficMath::LaneSample& At,double Z){return FVector(At.Position.X*100.,At.Position.Y*100.,Z);}
    static FQuat AsRotation(const NRTrafficMath::LaneSample& At){return FVector(At.Direction.X,At.Direction.Y,0.).ToOrientationQuat();}
    static FQuat RoadAngle(const NRTrafficMath::LaneSample& At,const FVector& Normal){
        const auto Forward=FVector(At.Direction.X,At.Direction.Y,0.);
        const auto Surface=FVector::VectorPlaneProject(Forward,Normal).GetSafeNormal();
        return Surface.IsNearlyZero()?AsRotation(At):FRotationMatrix::MakeFromXZ(Surface,Normal).ToQuat();
    }
    static FVector Shape(){return FVector(184.,78.,HalfHeight-18.);}
    static bool Obstacles(UWorld* W,const FVector& A,const FVector& B,const FQuat& Angle,const FCollisionQueryParams& Q){
        FHitResult H;
        const FCollisionShape Body=FCollisionShape::MakeBox(Shape());
        if(W->SweepSingleByChannel(H,A,B,Angle,ECC_Visibility,Body,Q))return true;
        // Gameplay pawns can ignore Visibility (Character default). Check their
        // collision object independently without treating support as an obstacle.
        FCollisionObjectQueryParams People;People.AddObjectTypesToQuery(ECC_Pawn);People.AddObjectTypesToQuery(ECC_Vehicle);
        FCollisionQueryParams Simple=Q;Simple.bTraceComplex=false;
        return W->SweepSingleByObjectType(H,A,B,Angle,People,Body,Simple);
    }
    AActor* Spawn(UWorld* W,const FVector& At,const FQuat& Rotation,FAgent& Agent){
        FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        auto* C=W->SpawnActor<AActor>(AActor::StaticClass(),At,Rotation.Rotator(),P);if(!C)return nullptr;
        auto* Root=NewObject<UBoxComponent>(C);C->AddInstanceComponent(Root);C->SetRootComponent(Root);
        Root->SetMobility(EComponentMobility::Movable);Root->InitBoxExtent(Shape());Root->SetCollisionProfileName(TEXT("BlockAllDynamic"));
        Root->SetCollisionObjectType(ECC_Vehicle);Root->SetGenerateOverlapEvents(false);Root->SetCanEverAffectNavigation(false);
        Root->SetWorldLocationAndRotation(At,Rotation);Root->RegisterComponent();
        C->Tags.AddUnique(TEXT("NRStreetTraffic"));
        Agent.Appearance.Build(C,Root,GetTypeHash(Agent.Link.Key));
        return C;
    }
    void Advance(UWorld* W,const FNRTrafficSight& Sight,double Dt,double Now,TFunctionRef<bool(const FVector2D&,FVector&)> Project,const NRSignal::FPlan& Signals){
        for(int32 I=Agents.Num()-1;I>=0;--I){
            auto& A=Agents[I];auto* Car=A.Car.Get();
            if(!Car){Agents.RemoveAtSwap(I);continue;}
            const bool Done=NRTrafficMath::Recycle(A.End-A.Along,A.Speed,A.Stopped);
            if(A.Life.Retire(Sight,*Car,Done,Dt)){
                Car->Destroy();Agents.RemoveAtSwap(I);continue;
            }
            if(A.End-A.Along<FMath::Max(36.,23.+A.Speed*A.Speed/4.2)&&A.Path.Num()>=2&&Now>=A.Link.NextProbe){
                const auto Last=A.Path.Last(),Earlier=A.Path.Last(1);
                const FVector End(Last.X*100.,Last.Y*100.,0.);
                const auto Forward=FVector(Last.X-Earlier.X,Last.Y-Earlier.Y,0.).GetSafeNormal();
                TArray<FVector> NextPath;
                if(Lanes.Continue(A.Link,End,Forward,Now,Project,NextPath,A.Limit)){
                    TArray<FVector> Whole;
                    for(const auto& P:A.Path)Whole.Add({P.X*100.,P.Y*100.,0.});
                    FNRLaneIndex::Join(Whole,NextPath,A.Link);
                    // Trim the consumed tail in metres, keeping one span behind
                    // the vehicle. There is no new actor and no position reset.
                    int32 Start=0;
                    while(Start+2<Whole.Num()){
                        const double Cut=FVector::Dist2D(Whole[Start],Whole[Start+1])*.01;
                        if(A.Along<Cut+4.)break;
                        A.Along-=Cut;A.Link.Floors.Shift(Cut*100.);++Start;
                    }
                    A.End=0.;A.Path.Reset();
                    for(int32 J=Start;J<Whole.Num();++J){
                        A.Path.Add({Whole[J].X*.01,Whole[J].Y*.01});
                        if(J>Start)A.End+=FVector::Dist2D(Whole[J-1],Whole[J])*.01;
                    }
                    A.End=NRTrafficMath::DriveEnd(A.End);
                }
            }
            FVector Here=Car->GetActorLocation();NRTrafficMath::LaneSample First,Look;
            const double Cruise=A.Link.Floors.Cruise(A.Along*100.,A.Limit);
            const double LookS=FMath::Min(A.End,A.Along+FMath::Clamp(4.+.68*A.Speed+A.Speed*A.Speed/4.15,8.,80.));
            const bool Samples=NRTrafficMath::At(A.Path.GetData(),A.Path.Num(),A.Along,First)&&NRTrafficMath::At(A.Path.GetData(),A.Path.Num(),LookS,Look);
            FCollisionQueryParams Q(SCENE_QUERY_STAT(NRLocalTraffic),true,Car);
            FHitResult H;bool Open=Samples;double Prev=Here.Z-HalfHeight;
            if(Samples){
                const auto Facing=FVector(First.Direction.X,First.Direction.Y,0.);
                const int32 Grade=A.Link.Floors.Required(A.Along*100.);
                if(!Ground(W,Here,Prev,114.,Q,H)||!RunningFace(H)||!Decks.Supports(H,Facing,Grade)){
                    Car->Destroy();Agents.RemoveAtSwap(I);continue;
                }
                if(FMath::Abs(H.ImpactPoint.Z-Prev)>2.){
                    Prev=H.ImpactPoint.Z;Here.Z=Prev+HalfHeight;
                    Car->SetActorLocationAndRotation(Here,RoadAngle(First,H.ImpactNormal),false,nullptr,ETeleportType::TeleportPhysics);
                }
            }
            // Check support + body clearance on the lane itself, not a chord
            // cutting across a bend or the pavement beyond an intersection.
            FVector From=Here;double Verified=A.Along;
            double Curve=0.,CornerLimit=Cruise;
            double PreviousYaw=Samples?AsRotation(First).Rotator().Yaw:0.;
            for(double S=A.Along;Open&&S<LookS-1e-6;){
                const double Next=FMath::Min(LookS,S+(S-A.Along<4.?.95:S-A.Along<16.?1.5:2.6));NRTrafficMath::LaneSample At;
                Open=NRTrafficMath::At(A.Path.GetData(),A.Path.Num(),Next,At)&&Ground(W,AsPosition(At,0.),Prev,180.,Q,H)&&RunningFace(H)&&
                    Decks.Supports(H,FVector(At.Direction.X,At.Direction.Y,0.),A.Link.Floors.Required(Next*100.))&&
                    NRTrafficMath::GroundStep(H.ImpactNormal.Z,H.ImpactPoint.Z-Prev,(Next-S)*100.);
                if(Open){
                    const auto Facing=RoadAngle(At,H.ImpactNormal);
                    const FVector To=AsPosition(At,H.ImpactPoint.Z+HalfHeight);
                    Open=!Obstacles(W,From,To,Facing,Q);
                    if(Open){
                        Verified=Next;
                        const auto Delta=FMath::FindDeltaAngleDegrees(AsRotation(First).Rotator().Yaw,Facing.Rotator().Yaw);
                        if(S-A.Along<12.&&FMath::Abs(Delta)>FMath::Abs(Curve))Curve=Delta;
                        // Allow braking distance before a curve. A distant
                        // sharp corner must not impose its apex speed now.
                        const double Radians=FMath::DegreesToRadians(FMath::Abs(FMath::FindDeltaAngleDegrees(PreviousYaw,Facing.Rotator().Yaw)));
                        if(Radians>.022){
                            const double Radius=(Next-S)/Radians;
                            CornerLimit=FMath::Min(CornerLimit,FMath::Sqrt(FMath::Max(5.76,Radius*2.35)+4.6*FMath::Max(0.,S-A.Along-1.6)));
                        }
                        PreviousYaw=Facing.Rotator().Yaw;
                    }
                    From=To;Prev=H.ImpactPoint.Z;
                }
                S=Next;
            }
            const double Seconds=W->GetTimeSeconds();
            const double Gap=Open?A.End-A.Along:FMath::Max(0.,Verified-A.Along-1.15);
            if(!Samples||(!Open&&Gap<=.025)){A.Appearance.Roll(0.,0.,Curve,true,Seconds,Dt);A.Speed=0.;A.Stopped+=Dt;continue;}
            const double Bend=Curve;
            const double Limit=Signals.Limit(Here,FVector(First.Direction.X,First.Direction.Y,0.),A.Speed,Seconds,CornerLimit);
            // The first blocked sample caps the target speed. Approach a
            // waiting queue progressively, preserving room behind its bumper.
            const double Buffer=FMath::Min(1.5,A.Speed*.15);
            const double FreeGap=FMath::Max(0.,Gap-Buffer);
            const double Target=Open?Limit:FMath::Min(Limit,FMath::Min(Gap*1.1,FMath::Sqrt(4.25*FreeGap)));
            double Speed=A.Speed;const double Progress=NRTrafficMath::Advance(Speed,Gap,Target,Dt);
            NRTrafficMath::LaneSample At;
            if(Progress>0.&&NRTrafficMath::At(A.Path.GetData(),A.Path.Num(),A.Along+Progress,At)&&
                Ground(W,AsPosition(At,0.),Here.Z-HalfHeight,180.,Q,H)&&RunningFace(H)&&
                Decks.Supports(H,FVector(At.Direction.X,At.Direction.Y,0.),A.Link.Floors.Required((A.Along+Progress)*100.))&&
                NRTrafficMath::GroundStep(H.ImpactNormal.Z,H.ImpactPoint.Z-(Here.Z-HalfHeight),Progress*100.)){
                const FVector To=AsPosition(At,H.ImpactPoint.Z+HalfHeight);
                const auto Desired=RoadAngle(At,H.ImpactNormal).Rotator();
                const auto Orientation=FMath::RInterpTo(Car->GetActorRotation(),Desired,Dt,12.);
                const auto Rot=Orientation.Quaternion();FHitResult Hit;
                if(!Obstacles(W,Here,To,Rot,Q)&&Car->SetActorLocationAndRotation(To,Rot,true,&Hit)&&!Hit.bBlockingHit){
                    if(Speed>2.2)NRImpact::Bumper(Car,Here,To,Rot,FVector(204.,86.,HalfHeight),Speed);
                    A.Appearance.Roll(Progress,Speed,Bend,Speed<A.Speed-.009||(!Open&&Gap<1.),Seconds,Dt);
                    A.Along+=Progress;A.Speed=Speed;A.Stopped=0.;continue;
                }
            }
            A.Appearance.Roll(0.,0.,Bend,true,Seconds,Dt);
            A.Speed=0.;if(Limit>.01)A.Stopped+=Dt;else A.Stopped=0.;
        }
    }
public:
    FNRLaneIndex Lanes;
    FNRLaneSupport Decks;
    FNRTrafficSight::FHistory Seen;
    int32 Num() const{return Agents.Num();}
    void VisitVehicles(TFunctionRef<void(AActor*,bool)> Visit)const{
        for(const auto& A:Agents)if(auto* Car=A.Car.Get())Visit(Car,false);
    }
    void VisitLamps(double Time,TFunctionRef<void(AActor*,bool)> Visit)const{
        for(const auto& A:Agents)if(auto* Car=A.Car.Get())Visit(Car,A.Appearance.BrakeUntil>Time);
    }
    void Clear(){for(auto& A:Agents)if(auto* C=A.Car.Get())C->Destroy();Agents.Reset();Lanes.Clear();Seen.Reset();NextSpawn=0.;}
    void Rebase(FVector From,FVector To,double Scale){
        Seen.Reset();
        for(auto& A:Agents){
            if(auto* V=A.Car.Get()){
                const FVector D=V->GetActorLocation()-From;
                V->SetActorLocation(To+FVector(D.X*Scale,D.Y*Scale,D.Z),false,nullptr,ETeleportType::TeleportPhysics);
            }
            for(auto& P:A.Path){
                P.X=(P.X-From.X*.01)*Scale+To.X*.01;
                P.Y=(P.Y-From.Y*.01)*Scale+To.Y*.01;
            }
            A.Along*=Scale;A.End*=Scale;A.Link.Floors.Shift(0.,Scale);A.Link.NextProbe=0.;A.Life.OnMove();
        }
    }
    void Tick(UWorld* W,APawn* Player,const FString& Graph,TFunctionRef<bool(const FVector2D&,FVector&)> Project,double Dt,bool AllowSpawn,FVector2D Grid,const NRSignal::FPlan& Signals){
        const auto Here=Player->GetActorLocation();
        const double Now=FPlatformTime::Seconds();Lanes.Read(Graph,Now,Grid);
        const FNRTrafficSight Sight(W,Player,&Seen);
        Advance(W,Sight,FMath::Clamp(Dt,0.,.10),Now,Project,Signals);
        const auto& Seeds=Lanes.Links();
        if(!AllowSpawn||Agents.Num()>=9||Graph.IsEmpty()||Now<NextSpawn||Seeds.IsEmpty())return;
        NextSpawn=Now+.8;
        struct FOption {int32 Index;double Along,Range,End;TArray<NRPathMath::Point> Shape;};
        TArray<FOption> Options;int32 Index=-1;
        for(const auto& Seed:Seeds){
            ++Index;if(!Lanes.CanSpawn(Seed)||Agents.ContainsByPredicate([&](const FAgent& A){return A.Link.Key==Seed.Key;}))continue;
            // A bounded 2 km link with no vertex near the player cannot
            // contribute. A crossing segment can still pass the distance test.
            TArray<NRPathMath::Point> Shape;
            bool All=true;
            for(const auto& G:Seed.Geo){FVector Local;if(!Project(G,Local)||Local.ContainsNaN()||
                    (Shape.IsEmpty()&&FVector::DistSquared2D(Local,Here)>FMath::Square(234000.))){All=false;break;}
                if(Shape.IsEmpty())Shape.Reserve(Seed.Geo.Num());Shape.Add({Local.X/100.,Local.Y/100.});}
            if(!All)continue;
            const auto Foot=NRPathMath::Project(Shape.GetData(),Shape.Num(),{Here.X/100.,Here.Y/100.});
            if(Foot.Error>100.||Foot.Total<30.||Foot.Total>2250.)continue;
            for(double Shift:{-45.,45.,-72.,72.,0.}){
                const double Along=NRTrafficMath::SpawnAlong(Foot.Along,Foot.Total,Shift);
                NRTrafficMath::LaneSample Sample;
                if(Along<0.||!NRTrafficMath::At(Shape.GetData(),Shape.Num(),Along,Sample))continue;
                const auto Position=AsPosition(Sample,Here.Z);
                const double Range=FVector::Dist2D(Position,Here)*.01;
                if(Range>100.||!Sight.CanEnter(Position))continue;
                Options.Add({Index,Along,Range,NRTrafficMath::DriveEnd(Foot.Total),MoveTemp(Shape)});break;
            }
        }
        Options.Sort([](const FOption& A,const FOption& B){return A.Range<B.Range;});
        for(int32 I=0;I<FMath::Min(Options.Num(),24);++I){
            auto& O=Options[I];FHitResult H;FCollisionQueryParams Q(SCENE_QUERY_STAT(NRLocalTrafficSpawn),true);
            NRTrafficMath::LaneSample At;double Prev=Here.Z-80.;FVector Origin,From;FQuat Rotation;bool Open=true;
            for(int K=0;K<=5;++K){
                Open=NRTrafficMath::At(O.Shape.GetData(),O.Shape.Num(),O.Along+K*1.,At)&&
                    (K?Ground(W,AsPosition(At,0.),Prev,180.,Q,H):FNRLaneSupport::SpawnFloor(W,H,AsPosition(At,Prev),2250.,Q))&&
                    (!K||NRTrafficMath::GroundStep(H.ImpactNormal.Z,H.ImpactPoint.Z-Prev,100.));
                if(!Open)break;
                Prev=H.ImpactPoint.Z;const FVector To=AsPosition(At,Prev+HalfHeight);const auto Angle=RoadAngle(At,H.ImpactNormal);
                if(K==0){Origin=From=To;Rotation=Angle;}
                if(Obstacles(W,From,To+FVector(0,0,1),Angle,Q)){Open=false;break;}From=To;
            }
            if(!Open||!Sight.CanEnter(Origin))continue;
            FAgent New;New.Link.Take(Seeds[O.Index]);
            if(auto* C=Spawn(W,Origin,Rotation,New)){
                New.Car=C;New.Path=MoveTemp(O.Shape);New.Along=O.Along;New.End=O.End;New.Limit=Seeds[O.Index].Limit;
                Agents.Add(MoveTemp(New));return;
            }
        }
    }
};
