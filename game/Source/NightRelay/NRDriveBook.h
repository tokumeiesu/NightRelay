#pragma once
#include "CoreMinimal.h"
#include "Dom/JsonObject.h"

// Maneuvers in route metres, indexed by the directed connector walk.
// Computed at guidance frequency, not during every canvas paint.
struct FNRDriveBook {
    struct FCue {
        double At=0.;
        FString Kind,Label;
        int32 Side=0,Number=0;
        FString Text()const{
            if(Kind==TEXT("circle"))return Number>0?FString::Printf(TEXT("環状交差点　%d番目で出る"),Number):TEXT("環状交差点へ");
            if(Kind==TEXT("leave"))return TEXT("環状交差点を出る");
            if(Kind==TEXT("merge"))return TEXT("本線に合流");
            if(Kind==TEXT("exit"))return Side>0?TEXT("右の出口へ"):Side<0?TEXT("左の出口へ"):TEXT("出口へ");
            if(Kind==TEXT("ramp"))return Side>0?TEXT("右のランプへ"):Side<0?TEXT("左のランプへ"):TEXT("ランプへ");
            if(Kind==TEXT("keep"))return Side>0?TEXT("分岐を右へ"):TEXT("分岐を左へ");
            return Side>0?TEXT("右折"):TEXT("左折");
        }
    };
    TArray<FCue> Cues;
    TArray<FVector2D> Decks;
    TArray<double> Arc;
    double Travelled=0.,Gap=DBL_MAX;
    int32 Edge=0,Next=0;
    void Reset(){Arc.Reset();Cues.Reset();Decks.Reset();Travelled=0.;Gap=DBL_MAX;Edge=Next=0;}
    bool HasPath(int32 Count)const{return Count>=2&&Count==Arc.Num();}
    bool IsDeck(double At)const{
        int32 A=0,B=Decks.Num();
        while(A<B){const int32 Mid=(A+B)/2;if(Decks[Mid].Y<At)A=Mid+1;else B=Mid;}
        return Decks.IsValidIndex(A)&&Decks[A].X<=At;
    }
    const FCue* Upcoming()const{return Cues.IsValidIndex(Next)?&Cues[Next]:nullptr;}
    double Remaining()const{return Arc.IsEmpty()?0.:FMath::Max(0.,Arc.Last()-Travelled);}
    static FVector2D Offset(FVector2D A,FVector2D B,double East){
        return {(B.X-A.X)*111195.,FMath::UnwindDegrees(B.Y-A.Y)*East};
    }
    void Read(const FJsonObject& Route,const TArray<FVector2D>& Points,double Length){
        Reset();
        const TSharedPtr<FJsonObject>* Data=nullptr;
        const TArray<TSharedPtr<FJsonValue>> *Turns=nullptr,*Bridges=nullptr;
        double Revision=0.;
        if(!Route.TryGetObjectField(TEXT("book"),Data)||!Data||!Data->IsValid()||
           !(*Data)->TryGetNumberField(TEXT("revision"),Revision)||Revision!=1.||
           !(*Data)->TryGetArrayField(TEXT("cues"),Turns)||!Turns||Turns->Num()>1024||
           !(*Data)->TryGetArrayField(TEXT("decks"),Bridges)||!Bridges||Bridges->Num()>1024)return;
        for(const auto& Entry:*Turns){
            const TArray<TSharedPtr<FJsonValue>>* Parts=nullptr;
            if(!Entry||!Entry->TryGetArray(Parts)||!Parts||Parts->Num()!=5)continue;
            const auto& R=*Parts;
            FCue Cue;double Dir=0.,Exit=0.;
            if(!R[0]||!R[1]||!R[2]||!R[3]||!R[4]||
               !R[0]->TryGetNumber(Cue.At)||!R[1]->TryGetString(Cue.Kind)||!R[2]->TryGetNumber(Dir)||
               !R[3]->TryGetNumber(Exit)||!R[4]->TryGetString(Cue.Label)||
               !FMath::IsFinite(Cue.At)||!FMath::IsFinite(Dir)||!FMath::IsFinite(Exit)||
               Cue.At<0.||Cue.At>Length+.1||(!Cues.IsEmpty()&&Cues.Last().At>Cue.At)||
               FMath::Abs(Dir)>1.||Exit<0.||Exit>12.)continue;
            if(Cue.Kind!=TEXT("circle")&&Cue.Kind!=TEXT("leave")&&Cue.Kind!=TEXT("merge")&&Cue.Kind!=TEXT("exit")&&
               Cue.Kind!=TEXT("ramp")&&Cue.Kind!=TEXT("keep")&&Cue.Kind!=TEXT("turn"))continue;
            Cue.Side=int32(Dir);Cue.Number=int32(Exit);Cue.Label.LeftInline(52);
            Cue.Label.ReplaceInline(TEXT("\n"),TEXT(" "));Cue.Label.ReplaceInline(TEXT("\r"),TEXT(" "));
            Cues.Add(MoveTemp(Cue));
        }
        for(const auto& Entry:*Bridges){
            const TArray<TSharedPtr<FJsonValue>>* Parts=nullptr;FVector2D P;
            if(!Entry||!Entry->TryGetArray(Parts)||!Parts||Parts->Num()!=2||!(*Parts)[0]||!(*Parts)[1]||
               !(*Parts)[0]->TryGetNumber(P.X)||!(*Parts)[1]->TryGetNumber(P.Y)||
               P.ContainsNaN()||P.X<0||P.Y>P.X+Length||P.Y>Length+.1||P.X>=P.Y)continue;
            if(!Decks.IsEmpty()&&Decks.Last().Y>=P.X-.15)Decks.Last().Y=FMath::Max(Decks.Last().Y,P.Y);
            else Decks.Add(P);
        }
        Arc.Reserve(Points.Num());Arc.Add(0.);
        for(int32 I=1;I<Points.Num();++I){
            const double East=111195.*FMath::Cos(FMath::DegreesToRadians((Points[I-1].X+Points[I].X)*.5));
            const double End=Arc.Last()+Offset(Points[I-1],Points[I],East).Size();
            Arc.Add(End);
        }
        if(FMath::Abs(Arc.Last()-Length)>FMath::Max(1.,Length*.003))Reset();
    }

    void Locate(const TArray<FVector2D>& Points,FVector2D Here,int32 Layer,double Bearing){
        if(Arc.Num()<2||Points.Num()<Arc.Num())return;
        const double East=111195.*FMath::Cos(FMath::DegreesToRadians(Here.X));
        const bool Oriented=FMath::Abs(Bearing)<=360.;
        const FVector2D Face=FVector2D(FMath::Cos(FMath::DegreesToRadians(Bearing)),FMath::Sin(FMath::DegreesToRadians(Bearing)));
        const double Before=Travelled;
        const bool Follow=Edge>0&&Gap<30.;
        double Rank=DBL_MAX;
        const auto Scan=[&](int32 First,int32 Last){
            FVector2D A=Offset(Here,Points[First-1],East);
            for(int32 I=First;I<=Last;++I){
                const auto B=Offset(Here,Points[I],East),V=B-A;
                const double Sq=V.SizeSquared();
                if(Sq>.0001){
                    const double U=FMath::Clamp(-FVector2D::DotProduct(A,V)/Sq,0.,1.);
                    const double D=(A+V*U).Size();
                    if(D<Rank){
                        const double At=FMath::Lerp(Arc[I-1],Arc[I],U);
                        const double Grade=Layer>=0&&!Decks.IsEmpty()&&IsDeck(At)!=(Layer>0)?14.:0.;
                        const double Angle=Oriented?5.*(1.-FMath::Clamp(FVector2D::DotProduct(V,Face)/FMath::Sqrt(Sq),-1.,1.)):0.;
                        const double Continuity=Follow?FMath::Min(17.,FMath::Max(0.,FMath::Abs(At-Before)-13.)*.23):0.;
                        const double Score=D+Grade+Angle+Continuity;
                        if(Score<Rank){Rank=Score;Travelled=At;Edge=I;Gap=D;}
                    }
                }
                A=B;
            }
        };
        if(Follow){
            const int32 Last=FMath::Min(Arc.Num()-1,Edge+52);
            Scan(FMath::Max(1,Edge-22),Last);
        }
        if(!Follow||Rank>11.)Scan(1,Arc.Num()-1);
        int32 A=0,B=Cues.Num();
        while(A<B){const int32 Mid=(A+B)/2;if(Cues[Mid].At<Travelled-2.5)A=Mid+1;else B=Mid;}
        Next=A;
    }
};
