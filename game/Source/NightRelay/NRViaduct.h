#pragma once
#include "CoreMinimal.h"
class FJsonValue;
// Absolute bridge centre elevations (cm) are separate from the terrain
// underneath. A table lives only as long as the current tangent plane.
namespace NRViaduct {
struct FProfile {
    TWeakPtr<FJsonValue> Source;
    bool GroundA=false,GroundB=false;
    bool EndCapA=false,EndCapB=false;
    double Support=-1.;
    struct FAccess {
        FVector2D Mouth,Landing,Toe;
        double Width,Top,Bottom;
        bool AtStart;
    };
    TArray<FAccess> Access;
    struct FWalkJoin {
        FVector2D Anchor,Out;
        double Length,Half,Elevation;
        bool AtStart;
    };
    TArray<FWalkJoin> WalkJoins;
    struct FKnot {double Z,Rate;};
    TArray<FKnot,TInlineAllocator<4>> Curve;
    double At(double T)const{
        const double U=FMath::Clamp(T,0.,1.)*(Curve.Num()-1);
        const int32 I=FMath::Min(Curve.Num()-2,int32(U));
        const double V=U-I;
        const auto& A=Curve[I];const auto& B=Curve[I+1];
        return FMath::Lerp(A.Z,B.Z,V*V*(3.-2.*V))+V*(1.-V)*((1.-V)*A.Rate-V*B.Rate);
    }
};
struct FTable {
    TMap<const FJsonValue*,FProfile> Profiles;
    bool Dirty=false;
    void Reset(){Profiles.Reset();Dirty=false;}
    const FProfile* Find(const FJsonValue* Key)const{
        const auto* P=Key?Profiles.Find(Key):nullptr;
        return P&&P->Curve.Num()>1&&P->Source.IsValid()?P:nullptr;
    }
    double Level(const FJsonValue* Key,double T,double Fallback)const{
        const auto* P=Find(Key);return P?P->At(T):Fallback;
    }
};
}
