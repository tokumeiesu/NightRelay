#pragma once
#include "CoreMinimal.h"
#include "NRCharacter.h"
#include "NRMovingPanel.h"
#include "NRCoachLayout.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Engine/StaticMesh.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "Misc/DateTime.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include <cmath>
#include "NRRailNetwork.h"
#include "NRStopLink.h"
#include "NRUserModels.h"

// Scheduled services and separately identified, map-connected local shuttles.
class FNRTransitScene {
    struct FSample {FVector2D Geo,Tail,FrontBogie,RearBogie;bool HasTail=false;FString Stop;bool Pickup=false,Dropoff=false;};
    struct FCall {FString Id,Name;double Arrival=0.,Departure=0.;bool Alight=false;};
    struct FService {TArray<FCall> Calls;FString Id,Mode,Name;double Start=0.;TArray<FSample> Samples;bool Metro=false;};
    struct FVisual {TWeakObjectPtr<AActor> Actor,TailActor;TArray<TWeakObjectPtr<USceneComponent>> Doors;TWeakObjectPtr<UStaticMeshComponent> Coupler;FString Mode,Stop,Name,Landing,ServedStop;
        TArray<TWeakObjectPtr<USceneComponent>> TailDoors;
        TWeakObjectPtr<USceneComponent> Steps[2];
        double StepSide=0.,Extension=0.;
        double Hand=0.,Wait=0.,Aperture[2]{},AtSample=-1.,Dwell=0.,Delay=0.,Sustained=0.;
        bool Closing=false;
        double Stationary=0.;
        bool Local=false;bool Pickup=false,Dropoff=false;bool Stopped=false;bool Interrupted=false;};
    struct FTransfer {FString First,Second,Origin,Transfer,Destination;double Expires=0;};
    FTransfer Plan,ActivePlan;TWeakObjectPtr<ANRCharacter> Passenger;int32 PassengerPhase=0;
    TArray<FService> Services;TMap<FString,FVisual> Visuals;double Epoch=0;FString Riding;
    TWeakObjectPtr<ANRCharacter> Rider;FVector LastBoard;
    static bool ReadPoint(const TSharedPtr<FJsonObject>& Obj,FVector2D& Geo){const TArray<TSharedPtr<FJsonValue>>* P=nullptr;double Lon=0,Lat=0;if(!Obj->TryGetArrayField(TEXT("position"),P)||P->Num()!=2||!(*P)[0]->TryGetNumber(Lon)||!(*P)[1]->TryGetNumber(Lat)||!FMath::IsFinite(Lat)||!FMath::IsFinite(Lon)||FMath::Abs(Lat)>85||FMath::Abs(Lon)>180)return false;Geo=FVector2D(Lat,Lon);return true;}
    static FVector Local(FVector2D Geo,double Span,int32 X,int32 Y){double MX=(Geo.Y+180.)/360.*16384,MY=(1.-std::asinh(std::tan(FMath::DegreesToRadians(Geo.X)))/PI)*8192;double DX=MX-X-.5;DX-=std::round(DX/16384.)*16384.;return FVector((Y+.5-MY)*Span,DX*Span,0);}
    static UStaticMeshComponent* MeshPart(AActor* A,UStaticMesh* Mesh,FVector Location,FVector Scale){auto* C=NewObject<UStaticMeshComponent>(A);A->AddInstanceComponent(C);C->SetMobility(EComponentMobility::Movable);C->SetStaticMesh(Mesh);C->SetCollisionEnabled(ECollisionEnabled::NoCollision);if(!A->GetRootComponent())A->SetRootComponent(C);else C->SetupAttachment(A->GetRootComponent());C->SetRelativeLocation(Location);C->SetRelativeScale3D(Scale);C->RegisterComponent();return C;}
    static FString NormalizeTransitMode(const FString& Raw){
        const FString M=Raw.ToLower();
        if(M==TEXT("rail")||M==TEXT("train")||M==TEXT("subway")||M==TEXT("metro")||M==TEXT("monorail")||M==TEXT("heavy_rail"))return TEXT("rail");
        if(M==TEXT("tram")||M==TEXT("light_rail")||M==TEXT("lrt")||M==TEXT("streetcar"))return TEXT("tram");
        return TEXT("bus");
    }
    static bool AttachUserTransitModel(AActor* A,const FString& ModeIn){
        const FString Mode=NormalizeTransitMode(ModeIn);
        const FString Key=Mode==TEXT("rail")?TEXT("Train"):Mode==TEXT("tram")?TEXT("Tram"):TEXT("CityBus");
        const double TargetLen=NRCoachLayout::Half(Mode).X*2.;
        struct FCachedPart { TArray<TWeakObjectPtr<UStaticMesh>> Static; TArray<TWeakObjectPtr<USkeletalMesh>> Skeletal; FBox Bounds; bool bAttempted=false; bool bValid=false; };
        static TMap<FString,FCachedPart> Cache;
        FCachedPart& Entry=Cache.FindOrAdd(Key);
        if(Entry.bAttempted&&Entry.bValid){
            for(const auto& W:Entry.Static)if(!W.IsValid()){Entry.bAttempted=false;break;}
            if(Entry.bAttempted)for(const auto& W:Entry.Skeletal)if(!W.IsValid()){Entry.bAttempted=false;break;}
        }
        if(!Entry.bAttempted){
            Entry.bAttempted=true;Entry.bValid=false;Entry.Static.Reset();Entry.Skeletal.Reset();
            Entry.Bounds=FBox(ForceInit);
            const NRUserModels::FModelInfo Info=NRUserModels::Find(Key);
            if(Info.bFound){
                for(const FString& P:Info.StaticMeshes){
                    if(auto* M=LoadObject<UStaticMesh>(nullptr,*P,nullptr,LOAD_NoWarn)){
                        Entry.Static.Add(M);Entry.Bounds+=M->GetBoundingBox();
                    }
                }
                if(Entry.Static.IsEmpty()){
                    for(const FString& P:Info.SkeletalMeshes){
                        if(auto* SM=LoadObject<USkeletalMesh>(nullptr,*P,nullptr,LOAD_NoWarn)){
                            Entry.Skeletal.Add(SM);Entry.Bounds+=SM->GetBounds().GetBox();
                        }
                    }
                }
                Entry.bValid=Entry.Bounds.IsValid&&(!Entry.Static.IsEmpty()||!Entry.Skeletal.IsEmpty());
                UE_LOG(LogTemp,Display,TEXT("NightRelay user transit loaded | %s (%s) static=%d skel=%d valid=%d size=(%.2f,%.2f,%.2f)"),
                    *Mode,*Key,Entry.Static.Num(),Entry.Skeletal.Num(),int32(Entry.bValid),
                    Entry.Bounds.IsValid?Entry.Bounds.GetSize().X:0.,
                    Entry.Bounds.IsValid?Entry.Bounds.GetSize().Y:0.,
                    Entry.Bounds.IsValid?Entry.Bounds.GetSize().Z:0.);
            }
        }
        if(!Entry.bValid||Entry.Static.IsEmpty())return false;
        const FVector Size=Entry.Bounds.GetSize();
        const double Longest=FMath::Max(1.0,FMath::Max(Size.X,Size.Y));
        const double Scale=TargetLen/Longest;
        const float YawDeg=(Size.Y>Size.X)?-90.f:0.f;
        const FVector Center=Entry.Bounds.GetCenter();
        auto* Pivot=NewObject<USceneComponent>(A);
        A->AddInstanceComponent(Pivot);Pivot->SetMobility(EComponentMobility::Movable);
        Pivot->SetupAttachment(A->GetRootComponent());
        Pivot->SetRelativeRotation(FRotator(0.f,YawDeg,0.f));
        const double Cross=(Mode==TEXT("rail")?280.:250.)/FMath::Max(1.,FMath::Min(Size.X,Size.Y));
        const double Tall=(Mode==TEXT("rail")?352.:Mode==TEXT("tram")?329.:305.)/FMath::Max(1.,Size.Z);
        const FVector Fit=Size.Y>Size.X?FVector(Cross,Scale,Tall):FVector(Scale,Cross,Tall);
        Pivot->SetRelativeScale3D(Fit);
        const FVector LocalShift(-Center.X,-Center.Y,-Entry.Bounds.Min.Z);
        Pivot->SetRelativeLocation(FRotator(0.f,YawDeg,0.f).RotateVector(LocalShift*Fit));
        Pivot->RegisterComponent();
        TArray<UStaticMeshComponent*> Parts;
        for(const auto& WM:Entry.Static)if(UStaticMesh* M=WM.Get()){
            auto* C=NewObject<UStaticMeshComponent>(A);A->AddInstanceComponent(C);
            C->SetMobility(EComponentMobility::Movable);C->SetStaticMesh(M);
            C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            C->SetCanEverAffectNavigation(false);
            C->SetupAttachment(Pivot);C->RegisterComponent();Parts.Add(C);
        }
        if(!CarveCabin(Parts,A,Mode)){
            for(auto* Part:Parts)Part->DestroyComponent();
            Pivot->DestroyComponent();return false;
        }
        LineBus(A,Mode);
        A->Tags.AddUnique(TEXT("NRUserTransit"));
        return true;
    }
    static double DoorX(const FString& Mode){return NRCoachLayout::Door(Mode);}
    static double DoorY(const FString& Mode){return NRCoachLayout::Half(Mode).Y;}
    static FVector TransitHalfExtent(const FString& Mode){return NRCoachLayout::Half(Mode);}
    static bool CarveCabin(const TArray<UStaticMeshComponent*>& Parts,AActor* Coach,const FString& Mode){
        const double X=DoorX(Mode),W=DoorY(Mode);
        const double Seat=NRCoachLayout::SeatX(Mode);
        // Remove the full transverse entry, the aisle and just the first
        // seating bay. Preserve outer side walls, pillars, cabs and roof.
        const double Edge=NRCoachLayout::Trim;
        return NRPanel::Separate(Parts,Coach->GetRootComponent(),{
            {FBox(FVector(X-Edge,-215.,76.),FVector(X+Edge,215.,280.)),nullptr},
            {FBox(FVector(Seat-59.,-W+17.,77.),FVector(X-Edge+.15,W-17.,272.)),nullptr}
        });
    }
    static void AttachTransitHull(AActor* A,const FString& Mode){
        if(!A||!A->GetRootComponent())return;
        auto* Root=A->GetRootComponent();const auto Half=TransitHalfExtent(Mode);const double Door=DoorX(Mode);
        auto Box=[&](FVector Center,FVector E){if(auto* B=NRPanel::Block(Root,Center,E,true)){
            B->SetCollisionObjectType(ECC_Vehicle);B->SetCollisionResponseToChannel(ECC_WorldStatic,ECR_Block);
            B->SetCollisionResponseToChannel(ECC_WorldDynamic,ECR_Block);
        }};
        Box({0.,0.,47.},{Half.X,Half.Y-1.,30.});Box({0.,0.,Half.Z*2.-8.},{Half.X,Half.Y,8.});
        for(double S:{-1.,1.}){
            const double Y=S*(Half.Y-4.);
            for(double End:{-1.,1.}){
                const double From=End<0.?-Half.X:Door+66.,To=End<0.?Door-66.:Half.X;
                Box({(From+To)*.5,Y,Half.Z},{(To-From)*.5,4.,Half.Z-11.});
            }
            Box({S*(Half.X-6.),0.,Half.Z},{6.,Half.Y-8.,Half.Z-14.});
            Box({Door,Y,Half.Z+140.},{66.,4.,Half.Z-140.});
        }
        A->Tags.AddUnique(TEXT("NRTransitActor"));
    }
    static bool IsVehicleOrPerson(const AActor* HitActor){
        if(!HitActor)return false;
        return HitActor->IsA<APawn>()||
               HitActor->ActorHasTag(TEXT("NRStreetTraffic"))||
               HitActor->ActorHasTag(TEXT("NRTransitActor"))||
               HitActor->ActorHasTag(TEXT("NRUserTransit"))||
               HitActor->ActorHasTag(TEXT("NRLotVehicle"));
    }
    static bool BlockedAhead(UWorld* W,AActor* Self,const FVector& At,const FVector& Tangent,const FString& Mode,double LookCm,const AActor* IgnoreRider=nullptr,const AActor* IgnorePass=nullptr){
        if(!W||Tangent.IsNearlyZero()||LookCm<=10.)return false;
        const FVector Half=TransitHalfExtent(Mode);
        const FVector Fwd=Tangent.GetSafeNormal2D();
        const FQuat Rot=Fwd.Rotation().Quaternion();
        const FVector Start=At+Fwd*(Half.X+42.)+FVector(0,0,Half.Z+24.);
        const FVector End=Start+Fwd*LookCm;
        const FCollisionShape Box=FCollisionShape::MakeBox(FVector(36.f,FMath::Max(60.f,Half.Y-16.f),FMath::Max(50.f,Half.Z-30.f)));
        FCollisionObjectQueryParams Objects;
        Objects.AddObjectTypesToQuery(ECC_Vehicle);
        Objects.AddObjectTypesToQuery(ECC_Pawn);
        FCollisionQueryParams Q(SCENE_QUERY_STAT(NRTransitYield),false,Self);
        if(IgnoreRider)Q.AddIgnoredActor(IgnoreRider);
        if(IgnorePass)Q.AddIgnoredActor(IgnorePass);
        FHitResult H;
        return W->SweepSingleByObjectType(H,Start,End,Rot,Objects,Box,Q);
    }
    static AActor* Spawn(UWorld* W,const FString& Mode,FVector P,FRotator R){auto* Cube=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube"));if(!Cube)return nullptr;auto* A=W->SpawnActor<AActor>();if(!A)return nullptr;
        auto* Root=NewObject<USceneComponent>(A);A->AddInstanceComponent(Root);A->SetRootComponent(Root);Root->SetMobility(EComponentMobility::Movable);Root->RegisterComponent();A->SetActorLocationAndRotation(P,R);
        AttachTransitHull(A,Mode);
        // The current custom Tram alias is a road Metro trolleybus FBX.
        if(Mode==TEXT("tram")&&BuildCoach(A,Mode))return A;
        if(AttachUserTransitModel(A,Mode))return A;
        FString Asset;if(GConfig)GConfig->GetString(TEXT("NightRelay.Transit"),Mode==TEXT("rail")?TEXT("RailMesh"):Mode==TEXT("tram")?TEXT("TramMesh"):TEXT("BusMesh"),Asset,GGameIni);
        if(auto* Imported=Asset.IsEmpty()?nullptr:LoadObject<UStaticMesh>(nullptr,*Asset)){
            auto* Part=MeshPart(A,Imported,FVector::ZeroVector,FVector::OneVector);
            if(CarveCabin({Part},A,Mode)){LineBus(A,Mode);return A;}
            Part->DestroyComponent();
        }
        if(BuildCoach(A,Mode))return A;
        // Built-in schematic vehicles only; separate from observed world meshes.
        const auto Dims=TransitHalfExtent(Mode);
        const double Length=Dims.X*2.,Width=Dims.Y*2.,Roof=Dims.Z*2.-10.,Door=DoorX(Mode);
        // Keep the fallback cabin hollow, with the same doorway and floor as the generated model.
        MeshPart(A,Cube,FVector(0,0,65),FVector(Length/100.,Width/100.,.2));MeshPart(A,Cube,FVector(0,0,Roof),FVector(Length/100.,Width/100.,.2));
        for(double X:{-Length*.5+8,Length*.5-8})MeshPart(A,Cube,FVector(X,0,(Roof+65)*.5),FVector(.16,Width/100.,(Roof-65)/100.));
        for(double Side:{-1.,1.}){const double Y=Side*(Width*.5-5);for(int32 Segment=0;Segment<2;++Segment){const double L=Segment==0?-Length*.5:Door+65,SegmentRight=Segment==0?Door-65:Length*.5;MeshPart(A,Cube,FVector((L+SegmentRight)*.5,Y,112),FVector((SegmentRight-L)/100.,.1,.74));MeshPart(A,Cube,FVector((L+SegmentRight)*.5,Y,Roof-30),FVector((SegmentRight-L)/100.,.1,.4));}
            for(double X=-Length*.5+45;X<Length*.5-20;X+=125)if(FMath::Abs(X-Door)>80)MeshPart(A,Cube,FVector(X,Y,(Roof+65)*.5),FVector(.12,.1,(Roof-65)/100.));
            const double Seat=NRCoachLayout::SeatX(Mode);
            for(double X=Seat;X>-Length*.5+34.;X-=118.){
                const double Row=Side*NRCoachLayout::SeatY;
                MeshPart(A,Cube,FVector(X,Row,118),FVector(.46,.41,.1));
                MeshPart(A,Cube,FVector(X-19.,Row,151.5),FVector(.08,.41,.57));
            }
            MeshPart(A,Cube,NRCoachLayout::Rail(Mode,Side,174.),FVector(.035,.035,1.94));
        }
        if(auto* Wheel=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Sphere.Sphere")))for(double X:{-Length*.35,Length*.35})for(double Y:{-110.,110.})MeshPart(A,Wheel,FVector(X,Y,40),FVector(.75,.35,.75));return A;
    }
    #include "NRCoachAccess.inl"
    static bool Ground(UWorld* W,FVector At,double Ref,AActor* Ignore,FVector& Result,bool OnlyRoad=false){
        // Skip vehicles, pedestrians, parked cars, and transit hulls so buses/trams
        // never treat a car roof as drivable road surface and leap over traffic.
        FCollisionQueryParams Q(SCENE_QUERY_STAT(NRTransitGround),true,Ignore);
        for(int32 Try=0;Try<8;++Try){
            FHitResult H;
            if(!W->LineTraceSingleByChannel(H,FVector(At.X,At.Y,Ref+350),FVector(At.X,At.Y,Ref-350),ECC_Visibility,Q))return false;
            AActor* HitActor=H.GetActor();
            if(IsVehicleOrPerson(HitActor)){Q.AddIgnoredActor(HitActor);continue;}
            if(H.ImpactNormal.Z<.85)return false;
            if(OnlyRoad){const auto* C=H.GetComponent();if(!C||(!C->ComponentHasTag(TEXT("NRGroundPaving"))&&!C->ComponentHasTag(TEXT("NRRoadDeck"))))return false;}
            Result=H.ImpactPoint;return true;
        }
        return false;
    }
    #include "NRCoachPassenger.inl"
    #include "NRLocalTransit.inl"
public:
    void LeaveForTravel(){Detach(false);Travel=FVector2D::ZeroVector;}
    bool IsRiding()const{return Rider.IsValid();}
    AActor* RideActor()const{const auto* V=Visuals.Find(Riding);return Rider.IsValid()&&V?V->Actor.Get():nullptr;}
    FString RideType()const{const auto* V=Visuals.Find(Riding);return V?V->Mode:FString();}
    double CurrentSpeed()const{const auto* R=Runs.Find(Riding);return R?R->Speed:Motion().Size()*.01;}
    const FString& ServiceId()const{return Riding;}
    double ServiceTime()const{const auto* V=Visuals.Find(Riding);return V&&!V->Local?V->AtSample:-1.;}
    bool Operating()const{return Manual&&Rider.IsValid();}
    bool TakeControls(){
        const auto* V=Visuals.Find(Riding);
        if(!IsRiding()||Crossing.Active||!V||!V->Local||V->Interrupted||!Runs.Contains(Riding))return false;
        Manual=!Manual;Throttle=0;Emergency=false;NeedNeutral=true;
        return true;
    }
    void SetCabInput(float SpeedLever,bool Stop){
        Throttle=FMath::Clamp(SpeedLever,-1.f,1.f);Emergency=Stop;
        if(FMath::Abs(Throttle)<.12f)NeedNeutral=false;
    }
    #include "NRTransitWindow.inl"
    void Clear(){Travel=FVector2D::ZeroVector;ReleasePassenger();Detach(true);for(auto& Pair:Visuals){if(auto* A=Pair.Value.Actor.Get())A->Destroy();if(auto* T=Pair.Value.TailActor.Get())T->Destroy();}Visuals.Reset();Services.Reset();Runs.Reset();LocalLinks.Reset();Landings.Reset();TrackMap=nullptr;TrackSerial=MAX_uint64;LinkPriority.Reset();RankAfter=-1.;Plan=FTransfer();Epoch=0;}
    void Read(const TSharedPtr<FJsonObject>& Doc){double NewEpoch=0;const TArray<TSharedPtr<FJsonValue>>* Entries=nullptr;if(!Doc->TryGetNumberField(TEXT("epoch"),NewEpoch)||!FMath::IsFinite(NewEpoch)||!Doc->TryGetArrayField(TEXT("vehicles"),Entries))return;
        Plan=FTransfer();const TArray<TSharedPtr<FJsonValue>>* Plans=nullptr;if(Doc->TryGetArrayField(TEXT("npcPlans"),Plans)&&Plans->Num()){const TSharedPtr<FJsonObject>* O=nullptr;if((*Plans)[0]->TryGetObject(O)&&O&&O->IsValid()){FTransfer P;if((*O)->TryGetStringField(TEXT("first"),P.First)&&P.First.Len()==64&&(*O)->TryGetStringField(TEXT("second"),P.Second)&&P.Second.Len()==64&&P.First!=P.Second&&(*O)->TryGetStringField(TEXT("origin"),P.Origin)&&(*O)->TryGetStringField(TEXT("transfer"),P.Transfer)&&(*O)->TryGetStringField(TEXT("destination"),P.Destination)&&(*O)->TryGetNumberField(TEXT("expires"),P.Expires)&&FMath::IsFinite(P.Expires)&&P.Expires>NewEpoch&&P.Expires<NewEpoch+2400)Plan=MoveTemp(P);}}
        TArray<FService> New;TSet<FString> Seen;for(const auto& V:*Entries){if(New.Num()>=24)break;const TSharedPtr<FJsonObject>* O=nullptr;if(!V.IsValid()||!V->TryGetObject(O)||!O||!O->IsValid())continue;FService S;const TArray<TSharedPtr<FJsonValue>>* Samples=nullptr;if(!(*O)->TryGetStringField(TEXT("id"),S.Id)||S.Id.Len()!=64||Seen.Contains(S.Id)||!(*O)->TryGetStringField(TEXT("mode"),S.Mode)||!(*O)->TryGetArrayField(TEXT("samples"),Samples)||Samples->Num()<2||Samples->Num()>61)continue;S.Metro=S.Mode==TEXT("subway")||S.Mode==TEXT("metro");(*O)->TryGetBoolField(TEXT("metro"),S.Metro);S.Mode=NormalizeTransitMode(S.Mode);(*O)->TryGetStringField(TEXT("name"),S.Name);bool Good=true;for(const auto& Item:*Samples){const TSharedPtr<FJsonObject>* P=nullptr;double T=-1;FSample Sample;if(!Item.IsValid()||!Item->TryGetObject(P)||!P||!P->IsValid()||!(*P)->TryGetNumberField(TEXT("t"),T)||T!=S.Samples.Num()||!ReadPoint(*P,Sample.Geo)){Good=false;break;}const TArray<TSharedPtr<FJsonValue>>* Formation=nullptr;if((*P)->TryGetArrayField(TEXT("formation"),Formation)&&Formation->Num()==2){const TSharedPtr<FJsonObject>* TailObj=nullptr;if((*Formation)[1]->TryGetObject(TailObj)&&TailObj&&TailObj->IsValid()){auto ReadGeo=[&](const TCHAR* Key,FVector2D& Out){const TArray<TSharedPtr<FJsonValue>>* Arr=nullptr;double Lon=0,Lat=0;if(!(*TailObj)->TryGetArrayField(Key,Arr)||Arr->Num()!=2||!(*Arr)[0]->TryGetNumber(Lon)||!(*Arr)[1]->TryGetNumber(Lat)||!FMath::IsFinite(Lon)||!FMath::IsFinite(Lat)||FMath::Abs(Lon)>180||FMath::Abs(Lat)>85)return false;Out=FVector2D(Lat,Lon);return true;};Sample.HasTail=ReadGeo(TEXT("center"),Sample.Tail)&&ReadGeo(TEXT("frontBogie"),Sample.FrontBogie)&&ReadGeo(TEXT("rearBogie"),Sample.RearBogie);}}(*P)->TryGetStringField(TEXT("stop"),Sample.Stop);(*P)->TryGetBoolField(TEXT("pickup"),Sample.Pickup);(*P)->TryGetBoolField(TEXT("dropoff"),Sample.Dropoff);S.Samples.Add(MoveTemp(Sample));}if(Good){S.Start=NewEpoch;
                const TArray<TSharedPtr<FJsonValue>>* Calls=nullptr;
                if((*O)->TryGetArrayField(TEXT("calls"),Calls)&&Calls)for(const auto& Call:*Calls){
                    const TSharedPtr<FJsonObject>* Row=nullptr;FCall Dest;
                    if(!Call.IsValid()||!Call->TryGetObject(Row)||!Row||!Row->IsValid()||
                        !(*Row)->TryGetStringField(TEXT("stop"),Dest.Id)||Dest.Id.IsEmpty()||
                        !(*Row)->TryGetStringField(TEXT("name"),Dest.Name)||Dest.Name.IsEmpty()||
                        !(*Row)->TryGetNumberField(TEXT("arrival"),Dest.Arrival)||!(*Row)->TryGetNumberField(TEXT("departure"),Dest.Departure)||
                        !FMath::IsFinite(Dest.Arrival)||!FMath::IsFinite(Dest.Departure)||Dest.Arrival>Dest.Departure)continue;
                    (*Row)->TryGetBoolField(TEXT("dropoff"),Dest.Alight);
                    Dest.Name=Dest.Name.Left(64);S.Calls.Add(MoveTemp(Dest));
                    if(S.Calls.Num()>=12)break;
                }
                double Start=0.;
                if(S.Id==Riding&&(*O)->TryGetNumberField(TEXT("start"),Start)&&FMath::IsFinite(Start)&&
                    FMath::Abs(Start-ServiceTime())<62.&&Start<=NewEpoch+2.)S.Start=Start;
                Seen.Add(S.Id);New.Add(MoveTemp(S));}}
        // Keep a look-behind when the worker replaces its minute of samples.
        // A rider who held the doors at the stop must not jump to wall time.
        for(auto& Old:Services){
            if(!Visuals.Contains(Old.Id))continue;
            auto* Match=New.FindByPredicate([&](const FService& S){return S.Id==Old.Id;});
            if(!Match){
                if((Old.Id==Riding||IsHeld(Visuals.FindChecked(Old.Id)))&&Old.Start+Old.Samples.Num()+15.>NewEpoch)New.Add(MoveTemp(Old));
                continue;
            }
            const int32 SpanSec=FMath::RoundToInt(Match->Start-Old.Start);
            if(Old.Id==Riding&&(Match->Start>ServiceTime()+1.||Match->Start+Match->Samples.Num()<Old.Start+Old.Samples.Num()-1.)){
                *Match=MoveTemp(Old);continue;
            }
            if(SpanSec<=0||SpanSec>Old.Samples.Num())continue;
            const int32 Retain=FMath::Min(SpanSec,42);
            Match->Samples.Insert(Old.Samples.GetData()+SpanSec-Retain,Retain,0);Match->Start-=Retain;
        }
        if(!Riding.IsEmpty())for(int32 J=1;J<New.Num();++J)if(New[J].Id==Riding){New.Swap(J,0);break;}
        Services=MoveTemp(New);Epoch=NewEpoch;
    }
    void Tick(UWorld* W,APawn* Player,double Span,int32 X,int32 Y,double RegionHalf,const NRTransportRail::FNetwork& TrackNetwork,uint64 GraphSerial,const TArray<ANRCharacter*>& Walkers,TFunctionRef<bool(const FVector&,const FVector&,int32,FVector&)> BusLane){if(!W||!Player||Span<=0)return;AdoptTracks(TrackNetwork,GraphSerial);const FDateTime Clock=FDateTime::UtcNow();const double Now=Clock.ToUnixTimestamp()+Clock.GetMillisecond()/1000.;TSet<FString> Keep;
        const double Dt=FMath::Clamp(double(W->GetDeltaSeconds()),0.,.18);
        const auto* Vehicle=RideActor();const FVector Previous=Vehicle?Vehicle->GetActorLocation():FVector::ZeroVector;
        for(const auto& S:Services){
            if(Keep.Num()>=12&&S.Id!=Riding)continue;
            auto* Existing=Visuals.Find(S.Id);auto* Actor=Existing?Existing->Actor.Get():nullptr;
            if(Actor&&(IsHeld(*Existing)||HoldForExit(*Existing,Dt))){
                Existing->Delay+=Dt;Keep.Add(S.Id);continue;
            }
            if(Actor&&Existing->Extension>.01){Existing->Delay+=Dt;Keep.Add(S.Id);continue;}
            if(Actor&&Existing->Dwell>0.){
                Existing->Dwell=FMath::Max(0.,Existing->Dwell-Dt);Existing->Delay+=Dt;
                Existing->Closing=false;Keep.Add(S.Id);continue;
            }
            double Time=Now-S.Start-(Existing?Existing->Delay:0.);
            if(Existing&&Existing->AtSample>=0.){
                const double Earliest=Existing->AtSample-S.Start;
                Time=FMath::Clamp(Time,Earliest,Earliest+Dt*1.12);
            }
            const int32 I=FMath::FloorToInt(Time);
            if(I<0||I>=S.Samples.Num())continue;
            const auto& A=S.Samples[I];
            const bool Boardable=!A.Stop.IsEmpty()&&(A.Pickup||A.Dropoff);
            const bool Dwelling=Boardable&&(!Existing||Existing->ServedStop!=A.Stop);
            if(!Dwelling&&I+1>=S.Samples.Num())continue;
            if(Actor&&!Dwelling&&(Existing->Aperture[0]>.01||Existing->Aperture[1]>.01)&&
               (!Boardable||A.Stop!=S.Samples[I+1].Stop)){
                Existing->Closing=true;Existing->Delay+=Dt;Keep.Add(S.Id);continue;
            }
            const auto& B=Dwelling?A:S.Samples[I+1];
            FVector P=Local(A.Geo,Span,X,Y),Next=Local(B.Geo,Span,X,Y);if(FVector::Dist2D(P,Player->GetActorLocation())>25000||FVector::Dist2D(P,Next)>10000)continue;FVector At=FMath::Lerp(P,Next,Time-I),Hit;if(FMath::Max(FMath::Abs(At.X),FMath::Abs(At.Y))>RegionHalf)continue;
            double Ref=Actor?Actor->GetActorLocation().Z:Player->GetActorLocation().Z;
            const bool Bus=S.Mode==TEXT("bus");
            const bool Streetcar=S.Mode==TEXT("tram");
            FVector Aim=Next-P,TrackDir;
            if(Aim.Size2D()<2.)Aim=Actor?Actor->GetActorForwardVector():FVector::ZeroVector;
            const bool Aligned=!Bus&&RailPosition(At,Aim,Actor?Ref:DBL_MAX,Streetcar,S.Metro?1:-1,Hit,&TrackDir);
            if(!Aligned){
                if(!Bus&&(S.Metro||!TrackNetwork.Spans.IsEmpty()))continue;
                if(!Ground(W,At,Ref,Actor,Hit,Bus)){
                    if(Bus&&Actor&&S.Id!=Riding)Keep.Add(S.Id);continue;
                }
            }
            if(Actor){const FVector Prev=Actor->GetActorLocation();if(FVector::Dist2D(Prev,Hit)>FMath::Max(500.,10200.*Dt)){continue;} // Do not jump over missing ground or stale samples.
                FVector Mid;if((!Aligned&&!Ground(W,(Prev+Hit)*.5,Prev.Z,Actor,Mid))||FMath::Abs(Hit.Z-Prev.Z)>FMath::Min(35.,FMath::Max(12.,FVector::Dist2D(Prev,Hit)*.25)))continue;
                if(BlockedAhead(W,Actor,Prev,(Hit-Prev).GetSafeNormal2D(),S.Mode,FMath::Max(200.,FVector::Dist2D(Prev,Hit)+120.),Rider.Get(),Passenger.Get())){
                    if(!Boardable)Existing->Stopped=Existing->Pickup=Existing->Dropoff=Existing->Closing=false;
                    Keep.Add(S.Id);continue;
                }}
            FVector Dir=Next-P;Dir.Z=0;FRotator Rot=Actor?Actor->GetActorRotation():FRotator::ZeroRotator;if(Dir.Size()>2)Rot=Dir.Rotation();else if(!Actor){for(int32 J=I+1;J<S.Samples.Num();++J){Dir=Local(S.Samples[J].Geo,Span,X,Y)-P;if(Dir.Size()>20){Rot=Dir.Rotation();break;}}}
            if(Aligned){
                if((TrackDir|Aim)<0.)TrackDir=-TrackDir;
                Rot=TrackDir.Rotation();
            }
            if(!Actor){Actor=Spawn(W,S.Mode,Hit,Rot);if(!Actor)continue;}else Actor->SetActorLocationAndRotation(Hit,Rot,false,nullptr,ETeleportType::None);
            auto& V=Visuals.FindOrAdd(S.Id);V.Actor=Actor;V.Mode=S.Mode;V.Name=S.Name;V.Stop=A.Stop;V.Landing.Empty();V.Hand=0.;
            double BestSide=1300.;
            for(const auto& Landing:Landings){
                const auto* Site=LocalLinks.Find(Landing.Key);
                if(!Site||Site->Mode!=S.Mode)continue;
                const auto Offset=Landing.Value-Hit;
                if(Offset.Size2D()<BestSide&&FMath::Abs(Offset.Z)<180.){
                    BestSide=Offset.Size2D();V.Landing=Landing.Key;V.Hand=FVector::DotProduct(Offset,Actor->GetActorRightVector())>0.?1.:-1.;
                }
            }
            PlatformSide(V,Hit,Actor);
            V.AtSample=S.Start+Time;V.Sustained=0.;
            if(Dwelling){
                const double DwellSec=Bus?8.5:12.;
                int32 End=I;while(End+1<S.Samples.Num()&&S.Samples[End+1].Stop==A.Stop)++End;
                V.Dwell=FMath::Max(0.,DwellSec-double(End-I));V.ServedStop=A.Stop;
            }else if(A.Stop.IsEmpty())V.ServedStop.Reset();
            V.Stopped=Boardable&&A.Stop==B.Stop&&FVector::Dist2D(P,Next)<2.;
            V.Closing=V.Dwell<=0.&&V.Stopped&&I+2<S.Samples.Num()&&S.Samples[I+2].Stop!=A.Stop&&Time-I>.2;
            V.Interrupted=false;V.Pickup=V.Stopped&&A.Pickup&&B.Pickup;V.Dropoff=V.Stopped&&A.Dropoff&&B.Dropoff;
            if(!V.Stopped&&Existing&&(V.Aperture[0]>.01||V.Aperture[1]>.01)){V.Closing=true;}
            bool TailReady=false;if(S.Mode==TEXT("rail")&&A.HasTail&&B.HasTail){const FVector TailAt=FMath::Lerp(Local(A.Tail,Span,X,Y),Local(B.Tail,Span,X,Y),Time-I);const FVector Front=FMath::Lerp(Local(A.FrontBogie,Span,X,Y),Local(B.FrontBogie,Span,X,Y),Time-I),Rear=FMath::Lerp(Local(A.RearBogie,Span,X,Y),Local(B.RearBogie,Span,X,Y),Time-I);FVector TG,FG,RG;
                auto Bogie=[&](FVector AtPoint,double Z,FVector& Out){
                    return Aligned?RailPosition(AtPoint,Front-Rear,Z,false,S.Metro?1:-1,Out):Ground(W,AtPoint,Z,Actor,Out);
                };
                if(FVector::Dist2D(TailAt,Hit)<2500&&Bogie(TailAt,Hit.Z,TG)&&Bogie(Front,TG.Z,FG)&&Bogie(Rear,TG.Z,RG)&&FVector::Dist2D(FG,RG)>800&&FMath::Abs(FG.Z-RG.Z)<200){FRotator TailRot=(FG-RG).Rotation();if(auto* Tail=V.TailActor.Get()){if(FVector::Dist2D(Tail->GetActorLocation(),TG)<500){Tail->SetActorLocationAndRotation(TG,TailRot);TailReady=true;}}else{V.TailActor=Spawn(W,S.Mode,TG,TailRot);TailReady=V.TailActor.IsValid();}}}if(TailReady){if(auto* Tail=V.TailActor.Get()){const FVector A0=Actor->GetActorLocation()-Actor->GetActorForwardVector()*900+FVector(0,0,65),B0=Tail->GetActorLocation()+Tail->GetActorForwardVector()*900+FVector(0,0,65);const double Gap=FVector::Distance(A0,B0);if(Gap>5&&Gap<250){if(!V.Coupler.IsValid())if(auto* Cube=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube")))V.Coupler=MeshPart(Actor,Cube,FVector::ZeroVector,FVector::OneVector);if(auto* Link=V.Coupler.Get()){Link->SetWorldLocationAndRotation((A0+B0)*.5,(B0-A0).Rotation());Link->SetWorldScale3D(FVector(Gap/100.,.18,.18));Link->SetVisibility(true);}}else if(auto* Link=V.Coupler.Get())Link->SetVisibility(false);}}
            if(!TailReady&&Crossing.Coach.IsValid()&&Crossing.Coach==V.TailActor){if(auto* Tail=V.TailActor.Get())Tail->SetActorLocationAndRotation(Hit-Actor->GetActorForwardVector()*1830.,Rot);TailReady=true;}
            if(!TailReady){if(auto* Tail=V.TailActor.Get())Tail->Destroy();V.TailActor.Reset();if(auto* Link=V.Coupler.Get())Link->SetVisibility(false);}Keep.Add(S.Id);
        }
        TickLinks(W,Player,Span,X,Y,RegionHalf,Keep,BusLane);
        for(auto It=Visuals.CreateIterator();It;++It){
            auto& V=It.Value();
            if(!Keep.Contains(It.Key())){
                if((It.Key()==Riding&&Rider.IsValid())||(Passenger.IsValid()&&
                   ((PassengerPhase==1&&It.Key()==ActivePlan.First)||(PassengerPhase==3&&It.Key()==ActivePlan.Second)))){
                    V.Sustained+=Dt;
                    if(V.Sustained>(It.Key()==Riding?7.5:1.5)&&!IsHeld(V)){V.Pickup=V.Dropoff=V.Stopped=V.Closing=false;V.Interrupted=true;}
                }else{
                    if(auto* A=V.Actor.Get())A->Destroy();if(auto* Tail=V.TailActor.Get())Tail->Destroy();It.RemoveCurrent();continue;
                }
            }
            UpdateDoors(V,V.Actor.Get());
        }
        if(auto* Live=Visuals.Find(Riding);Live&&Vehicle&&Live->Actor.Get()==Vehicle){
            const bool Halt=FVector::DistSquared2D(Previous,Vehicle->GetActorLocation())<.01;
            if(IsHeld(*Live)||Live->Stopped||Live->Closing||!Halt||(Manual&&Throttle<=.12f)){
                Live->Stationary=0.;
            }else if((Live->Stationary+=Dt)>11.){
                Live->Interrupted=true;Live->Pickup=false;Live->Dropoff=false;
            }
        }
        RiderTick(W);SampleTravel(Previous,Dt);TickPassenger(W,Walkers,Now);
    }
    #include "NRTransitBoarding.inl"
    #include "NRPassengerInfo.inl"
};
