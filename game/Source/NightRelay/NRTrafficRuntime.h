#pragma once
#include "CoreMinimal.h"
#include <cmath>
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformTime.h"
#include "CollisionQueryParams.h"
#include "NRTrafficMath.h"
#include "NRForwardOnlyDrive.h"
#include "NRPathMath.h"
#include "NRLocalTraffic.h"
#include "NRVehicleImpact.h"
#include "GameFramework/Pawn.h"
#if NR_WITH_CHAOS
#include "WheeledVehiclePawn.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/FileHelper.h"
#include "UObject/SoftObjectPath.h"
#include "Serialization/JsonSerializer.h"
#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "CollisionShape.h"
#if NR_WITH_MASS
#include "NRMassTrafficSubsystem.h"
#endif
// Visual actors own their lifetimes. Mass tickets are optional backing state.
class FNRTrafficRuntime {
    struct FAgent {TWeakObjectPtr<AWheeledVehiclePawn> Car; TArray<FVector> Path; int32 Target=1; double Limit=0, LastProgress=0; FVector ProgressPoint=FVector::ZeroVector;
        FNRTrafficSight::FLifetime Life;FNRLaneIndex::FCursor Link;
#if NR_WITH_MASS
        FNRMassVehicleTicket Ticket;TArray<NRPathMath::Point> FullPath;double LastDistance=0,LastSpeed=0;bool Linked=false;
#endif
    };
    TArray<FAgent> Agents; FNRLocalTraffic Local; double Next=0,NextSpawn=0,NextMass=0,RetryRig=0; FString Loaded;
#if NR_WITH_MASS
    TWeakObjectPtr<UNRMassTrafficSubsystem> MassRuntime;
    bool Sync(FAgent& Agent,bool Release){if(!Agent.Linked)return true;auto* Mass=MassRuntime.Get();if(!Mass)return false;if(auto* Car=Agent.Car.Get()){const FVector P=Car->GetActorLocation();auto R=NRPathMath::Project(Agent.FullPath.GetData(),Agent.FullPath.Num(),{P.X,P.Y});if(R.Total>0&&R.Error<450){Agent.LastDistance=R.Along/R.Total*Agent.Ticket.Length;Agent.LastSpeed=Car->GetVelocity().Size()/100.;}else if(!Release)return false;}return Mass->UpdatePhysical(Agent.Ticket,Agent.LastDistance,Agent.LastSpeed,Release);}
    void SpawnMass(UWorld* W,APawn* Player,const FString& File,double Span,int32 X,int32 Y,const FNRTrafficSight& Sight){auto* Mass=MassRuntime.Get();if(!Mass)return;const FVector PP=Player->GetActorLocation();const double MX=X+.5+PP.Y/Span,MY=Y+.5-PP.X/Span;const FVector2D LL(FMath::RadiansToDegrees(std::atan(std::sinh(PI*(1.-2.*MY/16384.)))),FMath::Fmod(FMath::Fmod(MX,16384.)+16384.,16384.)/16384.*360.-180.);TArray<FNRMassVehicleTicket> Tickets;Mass->Candidates(File,LL,Tickets);
        FString ClassPath;if(GConfig)GConfig->GetString(TEXT("NightRelay.Vehicle"),TEXT("PawnClass"),ClassPath,GGameIni);auto* Cls=ClassPath.IsEmpty()?nullptr:FSoftClassPath(ClassPath).TryLoadClass<AWheeledVehiclePawn>();if(!Cls)return;
        for(const auto& T:Tickets){if(Agents.Num()>=4)break;TArray<FVector> Full;TArray<double> Dist;Dist.Add(0.);FAgent Agent;for(auto G:T.Shape){double DX=(G.Y+180.)/360.*16384-X-.5;DX-=std::round(DX/16384.)*16384.;double TY=(1.-std::asinh(std::tan(FMath::DegreesToRadians(G.X)))/PI)*8192;FVector P((Y+.5-TY)*Span,DX*Span,0);Full.Add(P);Agent.FullPath.Add({P.X,P.Y});if(Full.Num()>1)Dist.Add(Dist.Last()+FVector::Dist2D(Full[Full.Num()-2],P));}if(Full.Num()<2||Dist.Last()<100||T.Length<=0)continue;
            double Along=FMath::Clamp(T.Distance/T.Length,0.,1.)*Dist.Last();int32 I=1;while(I<Dist.Num()-1&&Dist[I]<Along)++I;FVector At=FMath::Lerp(Full[I-1],Full[I],(Along-Dist[I-1])/FMath::Max(1.,Dist[I]-Dist[I-1]));if(Dist.Last()-Along<800||FVector::Dist2D(At,PP)<1500||FVector::Dist2D(At,PP)>8000)continue;FVector Dir=(Full[I]-Full[I-1]).GetSafeNormal();if(Dir.IsNearlyZero())continue;
            // Validate a continuous initial 8m of support before claiming the far entity.
            FCollisionQueryParams Q(SCENE_QUERY_STAT(NRMassSpawn),true,Player);FHitResult H;bool Valid=true;double Prev=0;for(int32 K=0;K<=4;++K){FVector Probe=At+Dir*K*200.;Probe.Z=PP.Z;if(!FNRLaneSupport::SpawnFloor(W,H,Probe,2000.,Q)||H.ImpactNormal.Z<.9||(K&&FMath::Abs(H.ImpactPoint.Z-Prev)>70)){Valid=false;break;}Prev=H.ImpactPoint.Z;if(!K)At.Z=Prev+90.;}if(!Valid)continue;
            if(!Sight.CanEnter(At)||!Local.Lanes.Bind(T.Shape,Agent.Link)||Agents.ContainsByPredicate([&](const auto& Other){
                return Other.Car.IsValid()&&FVector::DistSquared2D(Other.Car->GetActorLocation(),At)<FMath::Square(1050.);
            }))continue;
            FTransform Spawn(Dir.Rotation(),At);auto* Car=W->SpawnActorDeferred<AWheeledVehiclePawn>(Cls,Spawn,nullptr,nullptr,ESpawnActorCollisionHandlingMethod::DontSpawnIfColliding);if(!Car)continue;Car->AutoPossessPlayer=EAutoReceiveInput::Disabled;Car->AutoPossessAI=EAutoPossessAI::Disabled;Car->FinishSpawning(Spawn);auto* M=Cast<UChaosWheeledVehicleMovementComponent>(Car->GetVehicleMovement());bool Rig=M&&Car->GetMesh()&&Car->GetMesh()->GetPhysicsAsset()&&M->GetNumWheels()>=4;if(Rig)for(const auto& Wheel:M->WheelSetups)if(!Wheel.WheelClass||Car->GetMesh()->GetBoneIndex(Wheel.BoneName)==INDEX_NONE)Rig=false;
            if(!Rig||!Mass->Claim(T)){Car->Destroy();continue;}NRForwardOnlyDrive::Configure(*M);Car->GetMesh()->SetPhysicsLinearVelocity(Dir*FMath::Min(T.Speed,3.)*100.);M->SetHandbrakeInput(false);Agent.Car=Car;Agent.LastProgress=FPlatformTime::Seconds();Agent.ProgressPoint=At;Agent.Path.Add(At);for(int32 J=I;J<Full.Num();++J)Agent.Path.Add(Full[J]);Agent.Limit=FMath::Min(T.Limit,3.);Agent.Ticket=T;Agent.LastDistance=T.Distance;Agent.LastSpeed=T.Speed;Agent.Linked=true;Car->Tags.AddUnique(TEXT("NRStreetTraffic"));UNRVehicleImpact::Attach(Car->GetMesh());Agents.Add(MoveTemp(Agent));}
    }
#endif
public:
    FNRLaneSupport& LaneDecks(){return Local.Decks;}
    void VisitVehicles(TFunctionRef<void(AActor*,bool)> Visit)const{
        Local.VisitVehicles(Visit);
        for(const auto& A:Agents)if(auto* Car=A.Car.Get())Visit(Car,true);
    }
    void VisitLamps(double Time,TFunctionRef<void(AActor*,bool)> Visit)const{
        Local.VisitLamps(Time,Visit);
        for(const auto& A:Agents)if(auto* Car=A.Car.Get()){
            auto* M=Cast<UChaosWheeledVehicleMovementComponent>(Car->GetVehicleMovement());
            Visit(Car,Car->GetVelocity().SizeSquared2D()<225.||(M&&M->GetBrakeInput()>.08f));
        }
    }
    void Rebase(FVector From,FVector To,double Scale){
        Local.Rebase(From,To,Scale);
        auto Move=[&](const FVector& P){const FVector D=P-From;return To+FVector(D.X*Scale,D.Y*Scale,D.Z);};
        for(auto& A:Agents){
#if NR_WITH_MASS
            if(A.Linked){Sync(A,true);A.Linked=false;}
#endif
            if(auto* Car=A.Car.Get())Car->SetActorLocation(Move(Car->GetActorLocation()),false,nullptr,ETeleportType::TeleportPhysics);
            for(auto& P:A.Path)P=Move(P);
            A.ProgressPoint=Move(A.ProgressPoint);A.Link.Floors.Shift(0.,Scale);
            A.Link.NextProbe=0.;A.Life.OnMove();
        }
    }
    void Clear(){for(auto& A:Agents){
#if NR_WITH_MASS
        Sync(A,true);
#endif
        if(A.Car.IsValid())A.Car->Destroy();}Agents.Reset();Local.Clear();Loaded.Empty();Next=NextSpawn=NextMass=RetryRig=0.;}
    void Tick(UWorld* W,APawn* Player,const FString& Path,double Span,int32 X,int32 Y,TFunctionRef<bool(const FVector2D&,FVector&)> Project,bool bAllowMass,double Dt,FVector2D Grid,const NRSignal::FPlan& Signals){
        if(!W||!Player||FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_NPC"))!=TEXT("1")){if(Agents.Num()||Local.Num())Clear();return;}
        if(!Loaded.IsEmpty()&&Loaded!=Path){
#if NR_WITH_MASS
            for(auto& A:Agents)if(A.Linked){Sync(A,true);A.Linked=false;}
#endif
            NextSpawn=0.;
        }
        Loaded=Path;
#if NR_WITH_MASS
        MassRuntime=bAllowMass?W->GetSubsystem<UNRMassTrafficSubsystem>():nullptr;
#endif
        const double Now=FPlatformTime::Seconds();
        // Step every frame for smooth motion when the optional rig is absent/stuck.
        Local.Tick(W,Player,Path,Project,Dt,Agents.IsEmpty()&&(Now<RetryRig||Local.Num()>0),Grid,Signals);
        if(Now<Next)return;Next=Now+.2;
        const FNRTrafficSight Sight(W,Player,&Local.Seen);
        for(int32 I=Agents.Num()-1;I>=0;--I){
            auto& Agent=Agents[I];auto* Car=Agent.Car.Get();
            bool Done=false;
            if(Car)Done=Now-Agent.LastProgress>12.||
                (Agent.Path.Num()&&FVector::DistSquared2D(Car->GetActorLocation(),Agent.Path.Last())<FMath::Square(580.));
            const bool Remove=!Car||Agent.Life.Retire(Sight,*Car,Done,.2);
#if NR_WITH_MASS
            if(Agent.Linked&&(!Sync(Agent,Remove)||Remove)){
                if(!Remove)Sync(Agent,true);
                Agent.Linked=false;
            }
#endif
            if(Remove){if(Car)Car->Destroy();Agents.RemoveAtSwap(I);}
        }
        for(auto& A:Agents){auto* V=A.Car.Get();if(!V||A.Path.Num()<2)continue;auto* M=Cast<UChaosWheeledVehicleMovementComponent>(V->GetVehicleMovement());if(!M)continue;
            FVector P=V->GetActorLocation();
            if(FVector::DistSquared2D(P,A.Path.Last())<FMath::Square(5700.)&&Now>=A.Link.NextProbe){
                TArray<FVector> Extra;
                if(Local.Lanes.Continue(A.Link,A.Path.Last(),(A.Path.Last()-A.Path.Last(1)).GetSafeNormal2D(),Now,Project,Extra,A.Limit)){
#if NR_WITH_MASS
                    if(A.Linked){Sync(A,true);A.Linked=false;}
#endif
                    const int32 Trim=FMath::Max(0,A.Target-2);
                    if(Trim){
                        double Cut=0.;for(int32 J=1;J<=Trim;++J)Cut+=FVector::Dist2D(A.Path[J-1],A.Path[J]);
                        A.Link.Floors.Shift(Cut);A.Path.RemoveAt(0,Trim,EAllowShrinking::No);A.Target-=Trim;
                    }
                    FNRLaneIndex::Join(A.Path,Extra,A.Link);
                }
            }
            while(A.Target<A.Path.Num()-1){
                const auto DirIn=(A.Path[A.Target]-A.Path[A.Target-1]).GetSafeNormal2D();
                const auto Over=P-A.Path[A.Target];
                if(Over.SizeSquared2D()>=FMath::Square(250.)&&
                    ((Over|DirIn)<0.||Over.SizeSquared2D()>FMath::Square(730.)))break;
                ++A.Target;
            }
            FVector Dir=A.Path[A.Target]-P;Dir.Z=0;double Dist=Dir.Size(),Remaining=Dist;for(int32 I=A.Target+1;I<A.Path.Num();++I)Remaining+=FVector::Dist2D(A.Path[I-1],A.Path[I]);
            const FVector Heading=V->GetActorForwardVector();const double S=V->GetVelocity().Size()/100.,Aim=FVector::DotProduct(Heading,Dir.GetSafeNormal());
            const FVector Forward=Dir.GetSafeNormal();FCollisionQueryParams Q(SCENE_QUERY_STAT(NRNPC),true,V);Q.bReturnFaceIndex=true;FHitResult Hit;const double Reach=FMath::Min(Remaining,FMath::Clamp(S*S/4.1+S*.8+5.,6.,48.)*100.);
            if(FVector::DistSquared2D(P,A.ProgressPoint)>=2500.){A.ProgressPoint=P;A.LastProgress=Now;}
            // A red light, blockage, or the end of verified coverage is a
            // stopping condition. Only the visibility policy can retire it.
            if(Remaining>530.&&Now-A.LastProgress>12.)RetryRig=Now+12.;
            // Trace road support separately. The old 100 cm sphere at the
            // axle-height origin began intersecting normal pavement.
            const FVector Lift(0,0,NRTrafficMath::ObstacleLiftCm);
            FCollisionObjectQueryParams Traffic;Traffic.AddObjectTypesToQuery(ECC_Pawn);Traffic.AddObjectTypesToQuery(ECC_Vehicle);
            const FCollisionShape Body=FCollisionShape::MakeSphere(NRTrafficMath::ObstacleRadiusCm);
            FCollisionQueryParams Simple=Q;Simple.bTraceComplex=false;
            FHitResult Ground;bool Block=!W->LineTraceSingleByChannel(Ground,P+FVector(0,0,30),P-FVector(0,0,300),ECC_Visibility,Q)||Ground.ImpactNormal.Z<.79;
            double Along=0.;
            if(!A.Link.Floors.Runs.IsEmpty()||!A.Link.Floors.Limits.IsEmpty()){
                for(int32 J=1;J<A.Target;++J)Along+=FVector::Dist2D(A.Path[J-1],A.Path[J]);
                const auto To=A.Path[A.Target]-A.Path[A.Target-1];
                Along+=FMath::Clamp((P-A.Path[A.Target-1])|To.GetSafeNormal2D(),0.,To.Size2D());
                }
            if(!Block&&!Local.Decks.Supports(Ground,Forward,A.Link.Floors.Required(Along)))Block=true;
            double Prev=Block?0.:Ground.ImpactPoint.Z;FVector FromBody=P+Lift;
            double OpenCm=0.,Station=0.,Corner=FMath::Min(11.2,A.Link.Floors.Cruise(Along,A.Limit));
            int32 Destination=A.Target;
            FVector Prior=P,Direction=Forward;
            // Follow the sampled elevation along the sweep so an uphill road
            // is not judged against a flat obstacle ray at the starting height.
            for(double From=0.;!Block&&From<Reach-1e-6;){
                const double Step=FMath::Min(Reach,From+150.);
                while(Destination<A.Path.Num()-1&&Station+FVector::Dist2D(Prior,A.Path[Destination])<Step){
                    Station+=FVector::Dist2D(Prior,A.Path[Destination]);Prior=A.Path[Destination++];
                }
                const auto Track=(A.Path[Destination]-Prior).GetSafeNormal2D();
                const double Deflection=FMath::Acos(FMath::Clamp(Track|Direction,-1.,1.));
                if(Deflection>.02)Corner=FMath::Min(Corner,FMath::Sqrt(FMath::Max(6.25,3.2/Deflection)+.041*From));
                Direction=Track;
                FVector At=Prior+Direction*(Step-Station);At.Z=Prev;
                Block=!W->LineTraceSingleByChannel(Ground,At+FVector(0,0,100),At-FVector(0,0,110),ECC_Visibility,Q)||
                    !NRTrafficMath::GroundStep(Ground.ImpactNormal.Z,Ground.ImpactPoint.Z-Prev,Step-From)||
                    !Local.Decks.Supports(Ground,Direction,A.Link.Floors.Required(Along+Step));
                if(!Block){
                    At.Z=FromBody.Z+Ground.ImpactPoint.Z-Prev;
                    Block=W->SweepSingleByChannel(Hit,FromBody,At,FQuat::Identity,ECC_Visibility,Body,Q)||
                        W->SweepSingleByObjectType(Hit,FromBody,At,FQuat::Identity,Traffic,Body,Simple);
                    Prev=Ground.ImpactPoint.Z;FromBody=At;
                    if(!Block)OpenCm=Step;
                }
                From=Step;
            }
            if(Block)Corner=NRTrafficMath::StopSpeed((OpenCm-295.)*.01,Corner);
            Corner=Signals.Limit(P,Heading.GetSafeNormal2D(),S,W->GetTimeSeconds(),Corner);
            if(Corner<.05)A.LastProgress=Now;
            const double Limit=(Aim>.35&&Remaining>500)?NRTrafficMath::StopSpeed(Remaining/100.-5.,Corner):0.;
            M->SetSteeringInput(float(NRPathMath::Steering({Heading.X,Heading.Y},{Dir.X,Dir.Y})));NRForwardOnlyDrive::Apply(*M,FVector::DotProduct(V->GetVelocity(),Forward)/100.,Limit,.2f,.8f,.25,.1);}
        if(Local.Num()>0||Now<RetryRig)return;
#if NR_WITH_MASS
        if(MassRuntime.IsValid()&&Agents.Num()<4&&Now>=NextMass){NextMass=Now+2.;SpawnMass(W,Player,Path,Span,X,Y,Sight);}
#endif
        // An enabled Mass subsystem is not proof that it obtained a ticket.
        if(Agents.Num()>=6||Now<NextSpawn||Local.Lanes.Links().IsEmpty())return;
        NextSpawn=Now+2.;
        const int32 Previous=Agents.Num();
        FString ClassPath;if(GConfig)GConfig->GetString(TEXT("NightRelay.Vehicle"),TEXT("PawnClass"),ClassPath,GGameIni);
        auto* Cls=ClassPath.IsEmpty()?nullptr:FSoftClassPath(ClassPath).TryLoadClass<AWheeledVehiclePawn>();
        if(!Cls){RetryRig=Now+30.;return;}
        for(const auto& Link:Local.Lanes.Links()){
            if(Agents.Num()>=6)break;
            if(!Local.Lanes.CanSpawn(Link)||Agents.ContainsByPredicate([&](const auto& Existing){return Existing.Link.Key==Link.Key;}))continue;
            TArray<FVector> Route;bool Valid=true;
            for(const auto& G:Link.Geo){
                FVector At;if(!Project(G,At)){Valid=false;break;}
                if(Route.IsEmpty()||FVector::Dist2D(Route.Last(),At)>100.)Route.Add(At);
            }
            if(!Valid||Route.Num()<2)continue;
            double Len=0;for(int32 I=1;I<Route.Num();++I)Len+=FVector::Dist2D(Route[I-1],Route[I]);if(Len<3000||Len>15000||FVector::Dist2D(Route[0],Route[1])<1000||FVector::Dist2D(Route.Last(),Route[Route.Num()-2])<1000)continue;
            FVector Dir=(Route[1]-Route[0]).GetSafeNormal2D();Route[0]+=Dir*600;
            const FVector PP=Player->GetActorLocation();if(FVector::Dist2D(Route[0],PP)<1500||FVector::Dist2D(Route[0],PP)>8000)continue;
            FCollisionQueryParams Q(SCENE_QUERY_STAT(NRNPCSpawn),true);Q.AddIgnoredActor(Player);FHitResult Hit;double Prev=0;bool First=true;
            for(int32 I=1;I<Route.Num()&&Valid;++I){const FVector A=Route[I-1],B=Route[I];const double Length=FVector::Dist2D(A,B);const int32 N=FMath::Max(1,FMath::CeilToInt(Length/200.));for(int32 K=0;K<=N;++K){FVector T=FMath::Lerp(A,B,double(K)/N);T.Z=PP.Z;if(!FNRLaneSupport::SpawnFloor(W,Hit,T,2000.,Q,&Local.Decks)||Hit.ImpactNormal.Z<.9||(!First&&FMath::Abs(Hit.ImpactPoint.Z-Prev)>70)){Valid=false;break;}Prev=Hit.ImpactPoint.Z;if(First)Route[0].Z=Prev+90;First=false;}}
            if(!Valid||!Sight.CanEnter(Route[0])||Agents.ContainsByPredicate([&](const auto& Existing){
                return Existing.Car.IsValid()&&FVector::DistSquared2D(Existing.Car->GetActorLocation(),Route[0])<FMath::Square(940.);
            }))continue;
            FTransform Spawn(Dir.Rotation(),Route[0]);auto* V=W->SpawnActorDeferred<AWheeledVehiclePawn>(Cls,Spawn,nullptr,nullptr,ESpawnActorCollisionHandlingMethod::DontSpawnIfColliding);if(!V)continue;V->AutoPossessPlayer=EAutoReceiveInput::Disabled;V->AutoPossessAI=EAutoPossessAI::Disabled;V->FinishSpawning(Spawn);auto* M=Cast<UChaosWheeledVehicleMovementComponent>(V->GetVehicleMovement());if(!M||!V->GetMesh()||!V->GetMesh()->GetPhysicsAsset()||M->GetNumWheels()<4){V->Destroy();continue;}bool Rig=true;for(const auto& Wheel:M->WheelSetups)if(!Wheel.WheelClass||V->GetMesh()->GetBoneIndex(Wheel.BoneName)==INDEX_NONE)Rig=false;if(!Rig){V->Destroy();continue;}NRForwardOnlyDrive::Configure(*M);M->SetHandbrakeInput(true);FAgent Agent;Agent.Car=V;Agent.LastProgress=Now;Agent.ProgressPoint=Route[0];Agent.Path=MoveTemp(Route);Agent.Limit=Link.Limit;Agent.Link.Take(Link);V->Tags.AddUnique(TEXT("NRStreetTraffic"));UNRVehicleImpact::Attach(V->GetMesh());Agents.Add(MoveTemp(Agent));}
        if(Agents.IsEmpty()&&Previous==0)RetryRig=Now+15.;
    }
};
#else
class FNRTrafficRuntime {
    FNRLocalTraffic Local;
public:
    FNRLaneSupport& LaneDecks(){return Local.Decks;}
    void VisitVehicles(TFunctionRef<void(AActor*,bool)> Visit)const{Local.VisitVehicles(Visit);}
    void VisitLamps(double Time,TFunctionRef<void(AActor*,bool)> Visit)const{Local.VisitLamps(Time,Visit);}
    void Rebase(FVector From,FVector To,double Scale){Local.Rebase(From,To,Scale);}
    void Clear(){Local.Clear();}
    void Tick(UWorld* W,APawn* Player,const FString& Path,double,int32,int32,TFunctionRef<bool(const FVector2D&,FVector&)> Project,bool,double Dt,FVector2D Grid,const NRSignal::FPlan& Signals){
        if(!W||!Player||FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_NPC"))!=TEXT("1")){if(Local.Num())Clear();return;}
        Local.Tick(W,Player,Path,Project,Dt,true,Grid,Signals);
    }
};
#endif
