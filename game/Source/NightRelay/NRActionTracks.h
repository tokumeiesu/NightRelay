#pragma once
#include "CoreMinimal.h"

// Reference time is expressed in source frames at 24 fps. Monotone tangents
// keep a held contact stationary and avoid overshooting the latch or a foot.
namespace NRTrack {
template<class Key,size_t Count> inline double At(const Key (&Keys)[Count],double Frame,double Key::*Value){
    static_assert(Count>1);
    if(Frame<=Keys[0].F)return Keys[0].*Value;
    if(Frame>=Keys[Count-1].F)return Keys[Count-1].*Value;
    size_t J=1;
    while(J+1<Count&&Keys[J].F<Frame)++J;
    auto Slope=[&](size_t I){return (Keys[I+1].*Value-Keys[I].*Value)/(Keys[I+1].F-Keys[I].F);};
    auto Tangent=[&](size_t I){
        if(I==0||I+1==Count)return 0.;
        const double L=Slope(I-1),R=Slope(I);
        return L*R>0.?2.*L*R/(L+R):0.;
    };
    const double Delta=Keys[J].F-Keys[J-1].F;
    const double U=FMath::Clamp((Frame-Keys[J-1].F)/Delta,0.,1.);
    return FMath::Lerp(Keys[J-1].*Value,Keys[J].*Value,U*U*(3.-2.*U))+
        Delta*U*(1.-U)*((1.-U)*Tangent(J-1)-U*Tangent(J));
}
struct FStep { double F,V; };
template<size_t Count> inline double Value(const FStep (&Keys)[Count],double Frame){return At(Keys,Frame,&FStep::V);}
inline double Ease(double F,double A,double B){return FMath::SmoothStep(A,B,F);}
inline double Window(double F,double A,double B,double C,double D){return Ease(F,A,B)*(1.-Ease(F,C,D));}
}
namespace NRBoard {
inline constexpr double Last=101.,Sill=54.;
inline FVector SeatEye(FVector Seat,double Half){return Seat+FVector(-5.,0.,110.-Half);}
inline FVector Wheel(){return FVector(46.,0.,-33.1);}
inline FVector Starter(){return FVector(52.5,20.,-24.2);}
inline FVector Selector(){return FVector(31.,33.5,-48.);}
inline FVector Grasp(int32 Hand,double Roll){
    return Wheel()+FRotator(0.,0.,Roll).Quaternion().RotateVector({-1.3,Hand?15.8:-15.8,5.});
}
inline double Time(double Seconds,bool Sliding,bool Exit){
    double F=Seconds*24.;
    if(Sliding){
        // A pocket door has more travel. Only stretch the two strokes.
        if(F>10.)F=F<30.?10.+(F-10.)*.65:F-7.;
        if(F>42.)F=F<57.?42.+(F-42.)*.6:F-6.;
    }
    return Exit?Sill-F:F;
}
inline double Open(double F){
    static constexpr NRTrack::FStep V[]={{0,0},{10,0},{13,.055},{16,.24},{19,.59},{22,.92},{25,1.},{41,1.},{44,.83},{47,.39},{50,.035},{51,0},{55,0}};
    return NRTrack::Value(V,F);
}
inline double Across(double F){
    static constexpr NRTrack::FStep V[]={{0,0},{22,0},{28,.11},{34,.30},{39,.53},{43,.73},{47,.94},{51,1.}};
    return NRTrack::Value(V,F);
}
// Frame-relative eye fixed to the actual seat, sill and exterior handle.
// Heading looks into the cabin, then back toward the inside pull.
struct FEye { double F,Forward,Side,Height,Pitch,Yaw,Bank,Lens; };
inline constexpr FEye View[]={
 {0,-28,-70,70,-19,46,-1.3,84},{5,-22,-58,68,-21,48,-2.,82},{10,-15,-47,65,-21,48,-2.6,81},
 {14,-17,-51,64,-20,46,-2.,81},{19,-20,-66,62,-17,41,-1.,82},{24,-14,-68,59,-16,39,0,83},
 {28,-4,-59,57,-17,37,1.,83},{34,6,-39,49,-17,32,3.7,84},{38,10,-19,34,-18,17,5.4,85},
 {42,9,-5,21,-20,-8,4.,87},{45,5,0,11,-20,-22,3.,87},{48,2,0,5,-16,-13,1.,87},
 {52,0,0,-1.5,-15,-2,-.6,87},{56,0,0,0,-16,3.,0.,86},{63,0,0,0,-15,5,0,85},
 {73,0,0,0,-13,7,.3,85},{83,0,0,0,-11,6,0,85},{96,0,0,0,-6,1,0,87},{101,0,0,0,-4.8,0,0,88}};
inline void Eye(double F,const FVector& Seat,const FVector& Handle,FVector& P,FRotator& R,float& Fov){
    auto V=[&](double FEye::*Field){return NRTrack::At(View,F,Field);};
    const double Inside=NRTrack::Ease(F,29.,50.);
    const auto Origin=FMath::Lerp(Handle,Seat,Inside);
    const double Mirror=Handle.Y>0.?-1.:1.;
    P=Origin+FVector(V(&FEye::Forward),Mirror*V(&FEye::Side),V(&FEye::Height));
    R=FRotator(V(&FEye::Pitch),Mirror*V(&FEye::Yaw),Mirror*V(&FEye::Bank));Fov=float(V(&FEye::Lens));
}
}
