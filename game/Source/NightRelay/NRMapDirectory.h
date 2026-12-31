#pragma once
#include "CoreMinimal.h"

// The drawer owns snapshots, never pointers into a streamed tile or actor.
namespace NRPlaces {
enum class ETab : uint8 { Shops, Transit, Parking, Places, Saved, Recent, Count };
enum class ESource : uint8 { Local, Door, Transit, Driveway, ParkingPin, Place, Building };
struct FSpot {
    FVector2D Geo=FVector2D::ZeroVector;
    FString Name,Detail,Access;
    ESource Source=ESource::Local;
    double Metres=0.;
    bool At(FVector2D Here)const {
        return FMath::Abs(Geo.X-Here.X)<.000002 && FMath::Abs(FMath::UnwindDegrees(Geo.Y-Here.Y))<.000002;
    }
};
struct FHit {
    double Left=0.,Top=0.,Right=0.,Bottom=0.;
    FSpot Point;
    bool Contains(double X,double Y)const{return X>=Left&&Y>=Top&&X<Right&&Y<Bottom;}
};
struct FDirectory {
    static constexpr int32 PageSize=6,Limit=96,RecentCount=16;
    ETab Tab=ETab::Shops;
    bool Open=false,Read=false,Locked=false,HasPicked=false;
    int32 Index=0;
    TArray<FSpot> Saved,Recent,Rows;
    TArray<FHit> Hits;
    FSpot Picked;
    double Refresh=0.,MessageUntil=0.;
    double LastViewLat=999.,LastViewLon=999.,LastViewZoom=-1.;
    int32 InViewCount=0;
    bool bShowingFallback=false;
    FString Message;
    bool Owns(FVector2D Geo)const{return HasPicked&&Picked.At(Geo);}
    int32 PageStart()const{return (Index/PageSize)*PageSize;}
    int32 Pages()const{return FMath::Max(1,(Rows.Num()+PageSize-1)/PageSize);}
    int32 Stored(FVector2D Geo)const{return Saved.IndexOfByPredicate([&](const FSpot& P){return P.At(Geo);});}
    void Move(int32 Delta){
        if(Rows.IsEmpty())return;
        if(FMath::Abs(Delta)==PageSize){
            const int32 Page=(Index/PageSize+Pages()+(Delta>0?1:-1))%Pages();
            Index=FMath::Min(Rows.Num()-1,PageSize*Page+Index%PageSize);
        }else Index=(Index+Rows.Num()+Delta)%Rows.Num();
    }
    void Tell(FString Text){Message=MoveTemp(Text);MessageUntil=FPlatformTime::Seconds()+2.6;}
    void Remember(const FSpot& Spot){
        Recent.RemoveAll([&](const FSpot& Old){return Old.At(Spot.Geo);});
        Recent.Insert(Spot,0);
        if(Recent.Num()>RecentCount)Recent.SetNum(RecentCount,EAllowShrinking::No);
    }
    void Touch(double L,double T,double R,double B,FVector2D Geo,const FString& Name,ESource Source){
        Hits.Add(FHit{L,T,R,B,FSpot{Geo,Name,{}, {},Source,0.}});
    }
};
// Hit tests and the canvas use the same design units as NRDash::Layout.
struct FPanel {
    static constexpr double X=22.,Y=92.,Width=388.,TabY=144.,TabH=35.,RowY=186.,RowH=51.,NavY=498.;
    static constexpr double TabW=(Width-20.)/int32(ETab::Count);
    enum { None=-1,Background=0,Toggle=1,Save=2,Back=3,Next=4,Reload=5,Tab=10,Row=20 };
    static int32 Hit(double U,double V,bool IsOpen){
        if(U>=X&&U<X+166.&&V>=Y&&V<Y+44.)return Toggle;
        if(U>=X+172.&&U<X+Width&&V>=Y&&V<Y+44.)return Save;
        if(!IsOpen||U<X||U>=X+Width||V<Y||V>=NavY+53.)return None;
        if(U<X+10.||U>=X+Width-10.)return Background;
        const double H=U-X-10.;
        if(V>=TabY&&V<TabY+TabH)return Tab+FMath::Clamp(int32(H/TabW),0,int32(ETab::Count)-1);
        if(V>=RowY&&V<RowY+FDirectory::PageSize*RowH)return Row+int32((V-RowY)/RowH);
        if(V>=NavY&&V<NavY+40.)return H<89.?Back:H>279.?Next:Reload;
        return Background;
    }
};
}

