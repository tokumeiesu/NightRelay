#pragma once
#include "CoreMinimal.h"

// Carriage-local centimetres. The shell, attachment pose and transfer
// camera all use the same vestibule. Positive X points to the driver.
namespace NRCoachLayout {
inline constexpr double Floor=77.,Trim=66.,SeatY=77.,RailInset=24.,RailAft=58.,Cushion=123.;
inline constexpr double Depth=24.;
inline double Door(const FString& Mode){return Mode==TEXT("bus")?408.:0.;}
inline FVector Half(const FString& Mode){
    if(Mode==TEXT("rail"))return {900.,140.,176.};
    if(Mode==TEXT("tram"))return {665.,125.,164.5};
    return {550.,125.,152.5};
}
inline int32 Bays(double Width){return FMath::Max(1,FMath::RoundToInt(Width/143.));}
inline double SeatX(const FString& Mode){
    const double Tail=Door(Mode)-Trim,Span=Tail+Half(Mode).X;
    return Tail-.5*Span/Bays(Span);
}
inline FVector Place(const FString& Mode,double Sign,double CapsuleHeight){
    // With the hips 48 cm above the character's rest plane, the centre
    // of the thigh rests 7 cm above the upholstered surface.
    return {SeatX(Mode),Sign*SeatY,Cushion+7.-48.+CapsuleHeight};
}
inline FVector Rail(const FString& Mode,double Sign,double Lift){
    return {Door(Mode)-RailAft,Sign*(Half(Mode).Y-RailInset),Lift};
}
inline double Tread(double Landing,int32 Count,int32 I){
    return Landing+(Floor-Landing)*I/(Count+1.);
}
inline double Run(int32 Count,int32 I){return (Count-I+.5)*Depth;}
}
