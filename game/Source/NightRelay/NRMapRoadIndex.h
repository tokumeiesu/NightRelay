#pragma once
#include "CoreMinimal.h"

// One horizontal segment. Width is in metres. Draw lower decks first,
// independent of the order in which streaming tiles completed.
struct FNRMapStroke {
    FVector4 Line = FVector4(0.,0.,0.,0.);
    float Width=5.f;
    int8 Grade=0;
    bool Express=false,Pedestrian=false,Motor=false,OneWay=false,Rail=false;
    uint8 Lanes=0;
    bool Dam=false;
    FString Reference;
    bool Bridge()const{return Grade>0;}
    bool Tunnel()const{return Grade<0;}
    float Priority()const{return (Dam?26.f:Rail?18.f:Express?50.f:0.f)+(Grade?22.f:0.f)+(Pedestrian?-4.f:Width);}
};
