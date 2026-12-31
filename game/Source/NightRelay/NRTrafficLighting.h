#pragma once
#include "CoreMinimal.h"
#include "Components/SpotLightComponent.h"
#include "Components/PointLightComponent.h"
#include "NRPlayerRoadPawn.h"
#include "NRTrafficRuntime.h"

// The running lenses stay on the cars. Only nearby occupied cars receive
// movable lights. They inherit the vehicle pitch and roll every frame.
struct FNRTrafficLighting {
    struct FSource {
        AActor* Car=nullptr;
        USceneComponent* Origin=nullptr;
        double Distance=0.;
        bool Brake=false,Reverse=false,Driver=false;
        int32 Mode=0;
    };
    struct FSet {
        TWeakObjectPtr<AActor> Car;
        TWeakObjectPtr<USpotLightComponent> Left,Right;
        TWeakObjectPtr<UPointLightComponent> Rear;
        double Last=0.,Probe=0.,Covered=0.;
        float Level=0.f,Tail=0.f;
        void Drop(){
            if(auto* L=Left.Get())L->DestroyComponent();
            if(auto* L=Right.Get())L->DestroyComponent();
            if(auto* L=Rear.Get())L->DestroyComponent();
        }
    };
    TArray<FSet> Active;
    double Next=0.,Previous=0.;
    void Clear(){for(auto& Entry:Active)Entry.Drop();Active.Reset();Next=Previous=0.;}

    template<class T> static T* Lamp(const FSource& Source,FVector Point){
        auto* L=NewObject<T>(Source.Car);
        Source.Car->AddInstanceComponent(L);
        L->SetMobility(EComponentMobility::Movable);
        L->SetupAttachment(Source.Origin);
        L->SetRelativeLocation(Point);L->SetCastShadows(false);
        L->SetIntensityUnits(ELightUnits::Lumens);L->SetIntensity(0.f);
        L->SetSourceRadius(Source.Driver?5.f:8.f);
        L->SetVolumetricScatteringIntensity(.15f);
        L->SetVisibility(false);L->RegisterComponent();
        return L;
    }
    static void Front(TWeakObjectPtr<USpotLightComponent>& Ref,const FSource& S,double Side,float Strength){
        auto* L=Ref.Get();
        if(Strength<.01f){if(L&&L->IsVisible())L->SetVisibility(false);return;}
        if(!L){L=Lamp<USpotLightComponent>(S,{S.Driver?211.:204.,Side*58.,S.Driver? -6. : 6.});Ref=L;}
        const bool Full=S.Driver&&S.Mode==2;
        const double Aim=Full?1.6:S.Driver?4.95:6.1;
        L->SetRelativeRotation(FRotator(-Aim,Side*(Full?.7:3.45),0.));
        L->SetLightColor(S.Driver?FLinearColor(.91f,.951f,1.f):FLinearColor(1.f,.891f,.75f));
        L->SetInnerConeAngle(Full?7.f:11.f);
        L->SetOuterConeAngle(Full?17.5f:S.Driver?29.f:32.f);
        L->SetAttenuationRadius(Full?9200.f:S.Driver?5150.f:2670.f);
        L->SetIntensity(Strength*(Full?2050.f:S.Driver?1120.f:1125.f));
        if(!L->IsVisible())L->SetVisibility(true);
    }
    static void Apply(FSet& Set,const FSource& S){
        Front(Set.Left,S,S.Driver?-1.:0.,Set.Level);
        if(S.Driver||Set.Right.IsValid())Front(Set.Right,S,1.,S.Driver?Set.Level:0.f);
        auto* Rear=Set.Rear.Get();
        if(Set.Tail<.015f){if(Rear&&Rear->IsVisible())Rear->SetVisibility(false);return;}
        if(!Rear){Rear=Lamp<UPointLightComponent>(S,{-223.,0.,-5.});Set.Rear=Rear;Rear->SetSourceRadius(12.f);}
        Rear->SetLightColor(S.Reverse?FLinearColor(.99f,.88f,.72f):FLinearColor(1.f,.018f,.005f));
        Rear->SetAttenuationRadius(S.Reverse?490.f:334.f);
        Rear->SetIntensity(Set.Tail*(S.Reverse?175.f:79.f));
        if(!Rear->IsVisible())Rear->SetVisibility(true);
    }
    void Tick(UWorld* World,APawn* Player,FNRTrafficRuntime& Traffic,float Night,double FrameMs){
        const double Now=World->GetTimeSeconds();
        if(Now<Next&&Now>=Previous)return;
        const double Delta=FMath::Clamp(Now-Previous,.01,.28);
        Next=Now+(FrameMs>35.?.096:.078);Previous=Now;
        const FVector Focus=Player->GetActorLocation();
        TArray<FSource,TInlineAllocator<16>> Candidates;
        if(auto* Car=Cast<ANRPlayerRoadPawn>(Player))if(Car->LampMount()){
            Candidates.Add({Car,Car->LampMount(),0.,Car->BrakeLamp(),Car->BackupLamp(),true,Car->LightingMode()});
        }
        Traffic.VisitLamps(Now,[&](AActor* Car,bool Brake){
            const double D=FVector::DistSquared(Focus,Car->GetActorLocation());
            if(D<FMath::Square(6250.)&&Car->GetRootComponent())
                Candidates.Add({Car,Car->GetRootComponent(),FMath::Sqrt(D),Brake,false,false,0});
        });
        Candidates.Sort([](const auto& A,const auto& B){return A.Distance<B.Distance;});
        const int32 Count=FMath::Min(Candidates.Num(),5+(Cast<ANRPlayerRoadPawn>(Player)?1:0));
        for(int32 I=0;I<Count;++I){
            const auto& S=Candidates[I];
            auto* Item=Active.FindByPredicate([&](const FSet& V){return V.Car.Get()==S.Car;});
            if(!Item){Item=&Active.AddDefaulted_GetRef();Item->Car=S.Car;}
            auto& Set=*Item;Set.Last=Now;
            if(Now>=Set.Probe){
                Set.Probe=Now+(S.Driver?.21:.45);
                FCollisionQueryParams Q(SCENE_QUERY_STAT(NRVehicleCover),true,S.Car);
                const FVector Roof=S.Car->GetActorLocation()+FVector(0.,0.,163.);
                FHitResult Hit;
                Set.Covered=World->LineTraceSingleByChannel(Hit,Roof,Roof+FVector(0.,0.,1240.),ECC_Visibility,Q)?1.:0.;
            }
            const float Fade=S.Driver?1.f:1.f-FMath::SmoothStep(3050.f,6200.f,float(S.Distance));
            const float Darkness=S.Mode>0?1.f:FMath::Max(Night,float(Set.Covered));
            const float Level=Darkness*Fade;
            const float Tail=Fade*(S.Reverse?1.f:S.Brake?.18f+.82f*Darkness:.085f*Darkness);
            Set.Level=FMath::FInterpTo(Set.Level,Level,float(Delta),6.f);
            Set.Tail=FMath::FInterpTo(Set.Tail,Tail,float(Delta),10.f);
            Apply(Set,S);
        }
        for(int32 I=Active.Num()-1;I>=0;--I){
            auto& Set=Active[I];if(Set.Car.IsValid()&&Set.Last==Now)continue;
            if(!Set.Car.IsValid()||Now-Set.Last>.48||Now<Set.Last){
                Set.Drop();Active.RemoveAtSwap(I);continue;
            }
            Set.Level*=.52f;Set.Tail*=.45f;
            if(auto* L=Set.Left.Get())L->SetIntensity(L->Intensity*.52f);
            if(auto* L=Set.Right.Get())L->SetIntensity(L->Intensity*.52f);
            if(auto* L=Set.Rear.Get())L->SetIntensity(L->Intensity*.45f);
        }
    }
};
