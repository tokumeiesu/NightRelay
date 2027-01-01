#pragma once
#include "CoreMinimal.h"
#include "NRRoadCorridor.h"

class FJsonValue;

// Dimensions in world centimetres. Index the *resolved* carriageway, including
// both halves of a fused boulevard, not the original (possibly clipped) ways.
// The same swept widths are used by the footway, portal and paint passes.
namespace NRDriveSpace {
enum EFlags : uint16 {
    Bridge=1, OneWay=2, Motorway=4, Arterial=8, BuiltUp=16, Paired=32,
    Junction=64, Express=128, Embedded=256, Minor=512, Link=1024
};
struct FArm {
    FVector2D Dir=FVector2D::ZeroVector;
    double Half=0.,Z=0.,Offset=0.;
    double Opening=0.,PavedRun=0.;
    uint16 Flags=0;
    int32 Lanes=0;
    bool In=true,Out=true;
    FVector2D Right()const{return {-Dir.Y,Dir.X};}
    bool Has(uint16 Mask)const{return (Flags&Mask)!=0;}
};
struct FIntersection {
    FVector2D Point;
    double Z=0.;
    TArray<FArm> Arms;
    // Approach measured from this arm's actual, possibly offset, centre.
    void Measure(){
        for(auto& A:Arms){
            double Edge=0.,Overlap=0.;
            for(const auto& B:Arms){
                const double Cos=A.Dir|B.Dir;
                if(Cos<-.818||Cos>.976)continue;
                const double Sin=A.Dir|B.Right();
                if(FMath::Abs(Sin)<.19)continue;
                const double Cross=(B.Offset-A.Offset*Cos)/Sin;
                const double Along=Cross+B.Half/FMath::Abs(Sin);
                if(((A.Dir*Along+A.Right()*A.Offset)|B.Dir)<-A.Half-65.)continue;
                Edge=FMath::Max(Edge,Along+FMath::Min(A.Half,540.)*FMath::Abs(Cos)*.74/FMath::Abs(Sin));
                Overlap=FMath::Max(Overlap,Along+A.Half*FMath::Abs(Cos/Sin));
            }
            A.Opening=FMath::Clamp(Edge,95.,3160.);
            A.PavedRun=FMath::Clamp(Overlap+85.,A.Opening+55.,3850.);
        }
    }
};
struct FStrip {
    FVector2D A,B,Dir;
    double Length=0.,H0=0.,H1=0.,Z0=0.,Z1=0.;
    const FJsonValue* Key=nullptr;
    int32 Chain=INDEX_NONE;
    uint16 Flags=0;
    uint8 Lanes=0;
    double Median=0.;
    double Run(FVector2D P)const{return (P-A)|Dir;}
    double T(FVector2D P)const{return FMath::Clamp(Run(P)/Length,0.,1.);}
    double Half(double TVal)const{return FMath::Lerp(H0,H1,TVal);}
    double Z(double TVal)const{return FMath::Lerp(Z0,Z1,TVal);}
    FVector2D Right()const{return {-Dir.Y,Dir.X};}
    bool Has(uint16 Mask)const{return (Flags&Mask)!=0;}
    bool Inside(FVector2D P,double Pad=0.)const{
        const double S=Run(P);
        return S>=-Pad&&S<=Length+Pad&&FMath::Abs((P-A)|Right())<=Half(FMath::Clamp(S/Length,0.,1.))+Pad;
    }
};
struct FNetwork {
    TArray<FStrip> Strips;
    TMap<FIntPoint,TArray<int32>> Bins;
    static FIntPoint Cell(FVector2D P){return {FMath::FloorToInt32(P.X/1800.),FMath::FloorToInt32(P.Y/1800.)};}
    #include "NRMedianEnvelope.inl"
    void Clear(){Strips.Reset();Bins.Reset();Reserves.Reset();ReserveCells.Reset();}
    void Add(FVector2D A,FVector2D B,double H0,double H1,double Z0,double Z1,int32 Chain,
             const FJsonValue* Key,uint16 Flags,int32 Lanes,double Median=0.){
        const double Len=(B-A).Size();
        if(!FMath::IsFinite(Len)||Len<4.||Len>500000.||!FMath::IsFinite(Z0)||!FMath::IsFinite(Z1)
           ||!(H0>=70.&&H1>=70.&&H0<5500.&&H1<5500.)||Strips.Num()>=360000)return;
        const auto D=(B-A)/Len;
        const int32 Id=Strips.Add({A,B,D,Len,H0,H1,Z0,Z1,Key,Chain,Flags,uint8(FMath::Clamp(Lanes,0,16)),Median});
        const double Pad=FMath::Max(H0,H1)+675.;
        const FVector2D M(Pad,Pad);
        // Long slanting roads are sliced for indexing, not for projection.
        const int32 Steps=FMath::Max(1,FMath::CeilToInt(Len/1600.));
        for(int32 I=0;I<Steps;++I){
            const auto P=FMath::Lerp(A,B,double(I)/Steps),Q=FMath::Lerp(A,B,double(I+1)/Steps);
            const auto Lo=Cell(FVector2D(FMath::Min(P.X,Q.X),FMath::Min(P.Y,Q.Y))-M);
            const auto Hi=Cell(FVector2D(FMath::Max(P.X,Q.X),FMath::Max(P.Y,Q.Y))+M);
            for(int32 X=Lo.X;X<=Hi.X;++X)for(int32 Y=Lo.Y;Y<=Hi.Y;++Y){
                auto& Bucket=Bins.FindOrAdd(FIntPoint(X,Y));
                if(Bucket.IsEmpty()||Bucket.Last()!=Id)Bucket.Add(Id);
            }
        }
    }
    template<class Func> void Visit(FVector2D P,Func&& Fn)const{
        if(const auto* Ids=Bins.Find(Cell(P)))for(const int32 I:*Ids)Fn(Strips[I]);
    }
    // One mapped walking path can intersect independent one-way decks.
    // Intersect the actual tapered strips, not a single nearest-road snap
    // at the path's midpoint. That midpoint may be on a tram reservation.
    struct FCrossingCut {
        int32 Strip=INDEX_NONE;
        double Along=0.,Half=0.,Z=0.,Cost=0.;
    };
    using FCrossingCuts=TArray<FCrossingCut,TInlineAllocator<6>>;
    FCrossingCuts CrossedStrips(FVector2D A,FVector2D B,bool OnDeck)const{
        FCrossingCuts Cuts;
        const double Length=(B-A).Size();
        if(Length<55.||Length>8100.||!FMath::IsFinite(Length))return Cuts;
        const auto Across=(B-A)/Length;
        const int32 Steps=FMath::Clamp(FMath::CeilToInt(Length/805.),1,11);
        FIntPoint Last(MAX_int32,MAX_int32);
        for(int32 K=0;K<=Steps;++K){
            const auto At=Cell(FMath::Lerp(A,B,double(K)/Steps));
            if(At==Last)continue;
            Last=At;
            const auto* Bucket=Bins.Find(At);
            if(!Bucket)continue;
            for(const int32 Id:*Bucket){
                const auto& S=Strips[Id];
                if(S.Has(Bridge)!=OnDeck||S.Has(Motorway))continue;
                const double Cos=Across|S.Right();
                if(FMath::Abs(Cos)<.864)continue;
                const double Along=((S.A-A)|S.Right())/Cos;
                if(Along< -85.||Along>Length+85.)continue;
                const auto P=A+Across*Along;
                const double Run=S.Run(P);
                const double Over=FMath::Max3(0.,-Run,Run-S.Length);
                if(Over>79.)continue;
                const double T=S.T(P),Half=S.Half(T)/FMath::Abs(Cos);
                const double Span=FMath::Min(Length,Along+Half)-FMath::Max(0.,Along-Half);
                if(Half<115.||Span<FMath::Min(115.,.54*Half))continue;
                const double Z=S.Z(T);
                const double Cost=Over*2.+(1.-FMath::Abs(Cos))*304.+(S.Chain==INDEX_NONE?11.:0.)-
                    (S.Median>0.?17.:0.);
                FCrossingCut Candidate{Id,Along,Half,Z,Cost};
                bool Covered=false;
                for(auto& Prev:Cuts){
                    if(Prev.Strip==Id){Covered=true;break;}
                    if(FMath::Abs(Prev.Along-Along)>.74*(Prev.Half+Half))continue;
                    if(Cost<Prev.Cost||(Cost==Prev.Cost&&Id<Prev.Strip))Prev=Candidate;
                    Covered=true;break;
                }
                if(!Covered&&Cuts.Num()<8)Cuts.Add(Candidate);
            }
        }
        Cuts.Sort([](const FCrossingCut& X,const FCrossingCut& Y){return X.Along<Y.Along;});
        return Cuts;
    }
    // Test the full shaft and its footing. A check just at deck height
    // misses the traffic passing underneath an elevated road or stair.
    bool BlocksColumn(FVector2D P,double Base,double Top,double Radius,const FJsonValue* Owner=nullptr)const{
        bool Hit=false;
        Visit(P,[&](const FStrip& S){
            if((Owner&&S.Key==Owner)||!S.Inside(P,Radius+42.))return;
            const double Z=S.Z(S.T(P));
            if(Z<Top-15.&&Z+508.>Base-24.)Hit=true;
        });
        return Hit;
    }
    bool Occupied(FVector2D P,double Z,double Pad=0.,double Tolerance=175.)const{
        bool Hit=false;
        Visit(P,[&](const FStrip& R){
            if(!Hit&&R.Inside(P,Pad)&&FMath::Abs(R.Z(R.T(P))-Z)<Tolerance)Hit=true;
        });
        return Hit;
    }
    // Intersect a transverse ray with the four half-planes of each neighbouring
    // ribbon. A squared-off end keeps the *far* kerb of a T junction continuous.
    // Return a negative value when even a parapet would be in the way.
    double Shoulder(FVector2D Edge,FVector2D Out,double Z,double Desired,int32 Own=INDEX_NONE,
                    const FJsonValue* Key=nullptr,bool DividedSide=false)const{
        if(Out.IsNearlyZero()||Desired<0.)return -1.;
        Out.Normalize();
        if(InMedian(Edge+Out*18.,Z,8.)||InMedian(Edge+Out*FMath::Min(88.,Desired),Z,8.))return -1.;
        double Room=Desired;
        Visit(Edge,[&](const FStrip& R){
            if(Room<0.||(Own>=0&&R.Chain==Own)||(Key&&Key==R.Key))return;
            const double S=R.Run(Edge),T=FMath::Clamp(S/R.Length,0.,1.);
            const double Level=R.Z(T);
            if(FMath::Abs(Z-Level)>195.)return;
            const auto Side=R.Right();
            const double U=Out|R.Dir,V=Out|Side,W=(Edge-R.A)|Side;
            const double Signed=((R.A+R.Dir*(T*R.Length))-Edge)|Out;
            // Neighbouring pieces of the same through road meet at a miter.
            // Never mistake their *inside* edge for the other carriageway.
            if(FMath::Abs(V)>.87&&Signed< -R.Half(T)+15.)return;
            const double AlongGap=FMath::Max(-S,S-R.Length);
            if(FMath::Abs(V)>.86&&Signed>0.&&AlongGap<52.&&
               (DividedSide||R.Has(Paired|OneWay|Bridge))&&Signed-R.Half(T)<FMath::Max(415.,Desired+120.)){
                Room=-1.;return;
            }
            double L=-8.,H=Room+14.;
            auto Cut=[&](double A,double B){
                if(FMath::Abs(B)<1.e-8)return A<=0.;
                if(B>0.)H=FMath::Min(H,-A/B);else L=FMath::Max(L,-A/B);
                return L<=H;
            };
            const double Slope=(R.H1-R.H0)/R.Length,Half=R.H0+Slope*S;
            if(!Cut(-S-7.,-U)||!Cut(S-R.Length-7.,U)||
               !Cut(W-Half-6.,V-Slope*U)||!Cut(-W-Half-6.,-V-Slope*U))return;
            if(FMath::Abs(R.Z(R.T(Edge+Out*L))-Z)>165.)return;
            Room=L<23.?-1.:FMath::Min(Room,L-10.);
        });
        return Room;
    }
    double WalkRun(FVector A,FVector B,FVector OutA,FVector OutB,double Desired,int32 Own=INDEX_NONE,
                   const FJsonValue* Key=nullptr,bool PairedSide=false)const{
        const double Len=FVector::Dist2D(A,B);
        if(Len<3.)return -1.;
        const int32 N=FMath::Clamp(FMath::CeilToInt(Len/95.),2,36);
        double W=Desired;
        for(int32 I=0;I<=N;++I){
            const double T=FMath::Clamp(double(I)/N,.012,.988);
            const FVector At=FMath::Lerp(A,B,T),Out=FMath::Lerp(OutA,OutB,T);
            W=FMath::Min(W,Shoulder(FVector2D(At),FVector2D(Out),At.Z,W,Own,Key,PairedSide));
            if(W<0.)return -1.;
        }
        return W<88.?0.:W;
    }
};
} // namespace NRDriveSpace
