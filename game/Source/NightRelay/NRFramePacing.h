#pragma once
#include "CoreMinimal.h"

// Per-world scheduling. Gameplay, input, player support and traffic are never
// queued here. Only independent scenery work competes for leftover frame time.
struct FNRFramePacing {
    enum EJob : int32 {
        Terrain,Road,Architecture,Fixtures,Retail,Life,Paint,Volumes,Plants,
        Composite,Scenery,Nature,Colour,Context,Enrichment,Prefetch,LivePhoto,
        WaterPoll,WaterDisplay,Landscape,Count
    };
    struct FCost {
        double Recent=.17,Last=-1.,Next=0.,Period=0.;
        int32 Deferrals=0;
    };
    FCost Queue[Count];
    double Average=16.67,Pressure=0.,Allowance=3.5,Used=0.;
    double NextMemoryCheck=0.,NextMemoryLog=0.,NextTrimAt=0.;
    bool Constrained=false;
    int32 Cursor=0,Admissions=0;
    void Start(float Delta){
        if(FMath::IsFinite(Delta)&&Delta>0.){
            const double Ms=FMath::Clamp(double(Delta)*1000.,3.,95.);
            Average=FMath::Lerp(Average,Ms,Ms>Average?.115:.041);
            const double Target=FMath::Clamp((Average-17.8)*.054,0.,1.);
            Pressure=FMath::Lerp(Pressure,Target,Target>Pressure?.18:.06);
        }
        Allowance=FMath::Lerp(3.65,1.32,Pressure);
        Used=0.;Admissions=0;Cursor=(Cursor+1)%Count;
    }
    double Slice(double MaxSeconds,double Guaranteed=.00028)const{
        return FMath::Clamp((Allowance-Used)*.001,Guaranteed,FMath::Max(Guaranteed,MaxSeconds));
    }
    template<class F> bool Run(int32 Id,F&& Task,double Period=0.,bool Essential=false){
        auto& Item=Queue[Id];const double Now=FPlatformTime::Seconds();
        if(!Essential&&Now<Item.Next)return false;
        // Aging and a rotating priority prevent long-running jobs or a fixed
        // iteration order from starving the final passes on a busy street.
        const double Cost=FMath::Clamp(Item.Recent,.035,Allowance*.86);
        const int32 Limit=Period>0.?8:(Id==Retail||Id==Life?3:5);
        const bool Due=Item.Deferrals>=Limit||(Id==Cursor&&Item.Deferrals>=1);
        if(!Essential&&!Due&&Used+Cost>Allowance){
            ++Item.Deferrals;return false;
        }
        const double T=FPlatformTime::Seconds();
        Task();
        const double Time=FPlatformTime::Seconds();
        const double Ms=FMath::Max(0.,(Time-T)*1000.);
        Used+=Ms;
        if(!Essential)++Admissions;
        Item.Last=Time;Item.Period=Period;Item.Deferrals=0;
        Item.Recent=FMath::Lerp(Item.Recent,FMath::Clamp(Ms,.012,8.),Ms>Item.Recent?.32:.12);
        // Spacing a heavy publication avoids doing it on adjacent frames.
        // The period is never tied to the scene's LOD, material or density.
        const double Cool=Essential?0.:Ms>30.?.14:Ms>7.?.057:Ms>3.?.024:0.;
        Item.Next=Time+FMath::Max(Period,Cool);
        return true;
    }
};
