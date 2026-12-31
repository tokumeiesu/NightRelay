#pragma once
#include "CoreMinimal.h"
#include "NRLaneSupport.h"
#include "Misc/Paths.h"
#include <cmath>
#include "Async/Async.h"
#include "NRSHA256.h"
#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Serialization/JsonSerializer.h"

// A route endpoint is an Overture connector, never a spatially nearby crossing.
// Only directed links admitted by the road rule and driving-side worker enter
// the index. An actor holds its own current link across graph rebuilds.
class FNRLaneIndex {
public:
    struct FSeed {
        FString Key,From,To;
        TArray<FVector2D> Geo;
        double Limit=0.,Cruise=0.;
        bool ContinuationOnly=false,Ramp=false;
        FString DirectedWay;
        TArray<FString> Avoid;
        TArray<FNRLaneFloor> Decks;
        FBox2D Bounds=FBox2D(ForceInit);
    };
    struct FCursor{
        FString Key,From,To,DirectedWay;
        double NextProbe=0.,IncomingPace=0.;
        TArray<FString> Avoid;
        TArray<FNRLaneFloor> Incoming;
        FNRLaneFloors Floors;
        void Take(const FSeed& Link){
            Key=Link.Key;From=Link.From;To=Link.To;DirectedWay=Link.DirectedWay;NextProbe=0.;
            Avoid=Link.Avoid;Incoming=Link.Decks;IncomingPace=Link.Cruise;
            if(Floors.Limits.IsEmpty())Floors.LimitAt(0.,IncomingPace);
        }
    };
private:
    struct FPage {
        TArray<FSeed> Links;
        TMultiMap<FString,int32> Outgoing;
        FDateTime Stamp,Compact;
    };
    TMap<FString,FPage> Pages;
    FString Loaded,Reading;
    TArray<FString> Window;
    FVector2D View=FVector2D::ZeroVector;
    TFuture<FPage> Future;
    double NextRead=0.;
    static bool Details(const FJsonObject& Item,FSeed& Link){
        FString Prefix,Direction,Way,Offset;
        if(Link.Key.Split(TEXT(":"),&Prefix,&Direction,ESearchCase::CaseSensitive,ESearchDir::FromEnd)&&
           Prefix.Split(TEXT(":"),&Way,&Offset,ESearchCase::CaseSensitive,ESearchDir::FromEnd)&&
           (Direction==TEXT("forward")||Direction==TEXT("backward"))&&!Way.IsEmpty())
            Link.DirectedWay=Way+TEXT(":")+Direction;
        const TArray<TSharedPtr<FJsonValue>>* Values=nullptr;
        if(Item.HasField(TEXT("avoid"))){
            if(!Item.TryGetArrayField(TEXT("avoid"),Values)||Values->Num()>24)return false;
            for(const auto& V:*Values){
                FString Id;if(!V.IsValid()||!V->TryGetString(Id)||Id.IsEmpty()||Id.Len()>230)return false;
                Link.Avoid.AddUnique(Id);
            }
            Link.ContinuationOnly=true;
        }
        if(Item.HasField(TEXT("deckSpans"))){
            if(!Item.TryGetArrayField(TEXT("deckSpans"),Values)||Values->IsEmpty()||Values->Num()>16)return false;
            double Last=0.;
            for(const auto& V:*Values){
                const TArray<TSharedPtr<FJsonValue>>* Parts=nullptr;
                double A=0.,B=0.,G=0.;
                if(!V.IsValid()||!V->TryGetArray(Parts)||Parts->Num()!=3||
                  !(*Parts)[0].IsValid()||!(*Parts)[1].IsValid()||!(*Parts)[2].IsValid()||
                  !(*Parts)[0]->TryGetNumber(A)||!(*Parts)[1]->TryGetNumber(B)||!(*Parts)[2]->TryGetNumber(G)||
                  !FMath::IsFinite(A)||!FMath::IsFinite(B)||!FMath::IsFinite(G)||A<Last||B<=A||B>1.||G<0.||G>5.||int32(G)!=G)return false;
                Link.Decks.Add({A,B,int32(G)});Last=B;
            }
            Link.ContinuationOnly=true;
        }
        Item.TryGetBoolField(TEXT("ramp"),Link.Ramp);
        if(Link.Ramp)Link.ContinuationOnly=true;
        return true;
    }
    static TArray<FSeed> Decode(const FString& File,FDateTime S,const FString& Source=FString()){
        auto& FS=IFileManager::Get();const int64 Size=FS.FileSize(*File);
        if(Size<1||Size>24*1024*1024)return {};
        const FString ReceiptFile=File+TEXT(".sha256");FString Hash,JSON;TArray<uint8> Bytes;
        if(FS.FileSize(*ReceiptFile)<64||FS.FileSize(*ReceiptFile)>128||!FFileHelper::LoadFileToArray(Bytes,*File)||
            Bytes.Num()!=Size||!FFileHelper::LoadFileToString(Hash,*ReceiptFile))return {};
        Hash.TrimStartAndEndInline();
        if(!NRSHA256::Matches(NRSHA256::Hash(Bytes.GetData(),std::size_t(Bytes.Num())),*Hash,Hash.Len())||FS.GetTimeStamp(*File)!=S)return {};
        FFileHelper::BufferToString(JSON,Bytes.GetData(),Bytes.Num());
        TSharedPtr<FJsonObject> Doc;const TArray<TSharedPtr<FJsonValue>>* Links=nullptr;double Version=0.,Lanes=0.;
        if(!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(JSON),Doc)||!Doc.IsValid()||
            !Doc->TryGetNumberField(TEXT("rulesVersion"),Version)||Version!=2||
            !Doc->TryGetNumberField(TEXT("laneVersion"),Lanes)||Lanes!=1||
            !Doc->TryGetArrayField(TEXT("simulationLinks"),Links))return {};
        if(!Source.IsEmpty()){
            double Schema=0.;FString Origin;
            if(!Doc->TryGetNumberField(TEXT("schema"),Schema)||Schema!=1||!Doc->TryGetStringField(TEXT("source"),Origin)||Origin!=Source)return {};
        }
        TArray<FSeed> New;
        for(const auto& Item:*Links){
            if(New.Num()>=(Source.IsEmpty()?4096:12288))break;
            const TSharedPtr<FJsonObject>* Row=nullptr;const TArray<TSharedPtr<FJsonValue>>* Shape=nullptr;
            double Kph=0.;FString Lane;FSeed R;
            if(!Item.IsValid()||!Item->TryGetObject(Row)||!Row||!Row->IsValid()||
                !(*Row)->TryGetStringField(TEXT("key"),R.Key)||R.Key.IsEmpty()||R.Key.Len()>256||
                !(*Row)->TryGetStringField(TEXT("lane"),Lane)||(Lane!=TEXT("left")&&Lane!=TEXT("right")&&Lane!=TEXT("oneway"))||
                !(*Row)->TryGetArrayField(TEXT("shape"),Shape)||Shape->Num()<2||Shape->Num()>128||
                !(*Row)->TryGetNumberField(TEXT("speedKph"),Kph)||!FMath::IsFinite(Kph)||Kph<=0.||Kph>20.)continue;
            bool Valid=true;
            for(const auto& P:*Shape){
                const TArray<TSharedPtr<FJsonValue>>* XY=nullptr;double Lon=0.,Lat=0.;
                if(!P.IsValid()||!P->TryGetArray(XY)||XY->Num()!=2||!(*XY)[0].IsValid()||!(*XY)[1].IsValid()||
                   !(*XY)[0]->TryGetNumber(Lon)||!(*XY)[1]->TryGetNumber(Lat)||!FMath::IsFinite(Lon)||!FMath::IsFinite(Lat)||
                   FMath::Abs(Lon)>180||FMath::Abs(Lat)>85){Valid=false;break;}
                R.Geo.Add(FVector2D(Lat,Lon));R.Bounds+=FVector2D(Lat,Lon);
            }
            if(Valid&&(*Row)->TryGetStringField(TEXT("from"),R.From)&&(*Row)->TryGetStringField(TEXT("to"),R.To)&&
               !R.From.IsEmpty()&&!R.To.IsEmpty()&&R.From!=R.To&&R.From.Len()<=256&&R.To.Len()<=256){
                (*Row)->TryGetBoolField(TEXT("continuationOnly"),R.ContinuationOnly);
                if(!Details(*Row->Get(),R))continue;
                R.Limit=FMath::Min(Kph/3.6,5.55);R.Cruise=R.Limit;
                double Pace=0.;
                if(!Source.IsEmpty()&&(*Row)->TryGetNumberField(TEXT("cruiseKph"),Pace)&&
                   FMath::IsFinite(Pace)&&Pace>0.&&Pace<=58.&&Kph>=FMath::Min(20.,Pace)-.02)
                    R.Cruise=Pace/3.6;
                New.Add(MoveTemp(R));
            }
        }
        return New;
    }
    static FPage ReadPage(const FString& File,FDateTime Stamp,FDateTime Small){
        FPage Result;Result.Stamp=Stamp;Result.Compact=Small;
        auto& FS=IFileManager::Get();
        const auto Receipt=File+TEXT(".sha256");
        FString Hash;
        if(Small>=Stamp&&FS.FileSize(*Receipt)>=64&&FS.FileSize(*Receipt)<=128&&FFileHelper::LoadFileToString(Hash,*Receipt)){
            Hash.TrimStartAndEndInline();
            if(Hash.Len()==64)Result.Links=Decode(File+TEXT(".drives"),Small,Hash);
        }
        if(Result.Links.IsEmpty())Result.Links=Decode(File,Stamp);
        for(int32 I=0;I<Result.Links.Num();++I)Result.Outgoing.Add(Result.Links[I].From,I);
        return Result;
    }
public:
    const TArray<FSeed>& Links()const{
        static const TArray<FSeed> Empty;
        const auto* Current=Pages.Find(Loaded);
        return Current?Current->Links:Empty;
    }
    bool CanSpawn(const FSeed& Link)const{
        if(Link.ContinuationOnly)return false;
        const double V=FMath::Max(.075,std::cos(View.X*UE_DOUBLE_PI/180.));
        const auto& B=Link.Bounds;
        return View.X+.00145>=B.Min.X&&View.X-.00145<=B.Max.X&&
            (B.Max.Y-B.Min.Y>180.||FMath::Abs(View.Y)>179.98||(View.Y+.00145/V>=B.Min.Y&&View.Y-.00145/V<=B.Max.Y));
    }
    void Clear(){
        // In-flight work owns only a path and stamps. A map change must
        // never wait on disk I/O just to forget an unrelated guest vehicle.
        Future=TFuture<FPage>();Pages.Reset();Window.Reset();Loaded.Empty();Reading.Empty();NextRead=0.;
    }
    void Read(const FString& File,double Now,FVector2D Grid){
        if(Loaded!=File){Loaded=File;Window.Reset();NextRead=0.;}
        if(Future.IsValid()){
            if(!Future.IsReady())return;
            auto Sheet=Future.Get();Future=TFuture<FPage>();
            const bool Accepted=Window.Contains(Reading)||Loaded==Reading;
            if(Accepted&&!Sheet.Links.IsEmpty()){
                Pages.Add(Reading,MoveTemp(Sheet));
                NextRead=Now+.03;
            }else if(Accepted){
                // A valid tile can contain no eligible lanes. Cache its stamp
                // and keep scanning the adjoining tiles without a busy loop.
                if(!Pages.Contains(Reading))Pages.Add(Reading,MoveTemp(Sheet));
                NextRead=Now+.65;
            }
        }
        if(File.IsEmpty()||Now<NextRead)return;
        NextRead=Now+1.25;
        constexpr int32 N=1<<14;
        View={std::atan(std::sinh(UE_DOUBLE_PI*(1.-2.*Grid.Y/N)))*180./UE_DOUBLE_PI,Grid.X*360./N-180.};
        Window.Reset();Window.Add(File);
        const int32 X=FMath::FloorToInt(Grid.X),Y=FMath::FloorToInt(Grid.Y);
        const double Margin=FMath::Clamp(.18/FMath::Max(.1,std::cos(View.X*UE_DOUBLE_PI/180.)),.15,.47);
        const double FracX=Grid.X-X,FracY=Grid.Y-Y;
        const int32 HX=FracX<Margin?-1:FracX>1.-Margin?1:0,HY=FracY<Margin?-1:FracY>1.-Margin?1:0;
        auto Neighbor=[&](int32 DX,int32 DY){
            if((!DX&&!DY)||Y+DY<0||Y+DY>=N)return;
            Window.AddUnique(FPaths::Combine(FPaths::GetPath(File),FString::Printf(TEXT("14-%d-%d.json.traffic.json"),(X+DX+N)%N,Y+DY)));
        };
        Neighbor(HX,0);Neighbor(0,HY);Neighbor(HX,HY);
        for(auto It=Pages.CreateIterator();It;++It)if(!Window.Contains(It.Key()))It.RemoveCurrent();
        for(const auto& Key:Window){
            auto& FS=IFileManager::Get();
            const auto Stamp=FS.GetTimeStamp(*Key),Small=FS.GetTimeStamp(*(Key+TEXT(".drives")));
            if(Stamp==FDateTime::MinValue())continue;
            if(const auto* Known=Pages.Find(Key))if(Known->Stamp==Stamp&&Known->Compact==Small)continue;
            Reading=Key;
            Future=Async(EAsyncExecution::ThreadPool,[Path=FString(Key),Stamp,Small]{return ReadPage(Path,Stamp,Small);});
            break;
        }
    }
    bool Bind(const TArray<FVector2D>& Shape,FCursor& C)const{
        if(Shape.Num()<2)return false;
        for(const auto& Link:Links())if(!Link.ContinuationOnly&&Link.Geo.Num()==Shape.Num()&&Link.Geo[0].Equals(Shape[0],1.e-8)&&Link.Geo.Last().Equals(Shape.Last(),1.e-8)){
            C.Take(Link);return true;
        }
        return false;
    }
    bool Continue(FCursor& Cursor,const FVector& End,const FVector& Forward,double Now,
                  TFunctionRef<bool(const FVector2D&,FVector&)> Project,TArray<FVector>& Extension,double& Speed)const{
        if(Cursor.To.IsEmpty()||Now<Cursor.NextProbe)return false;
        Cursor.NextProbe=Now+1.1;
        const FSeed* Best=nullptr;double Quality=-DBL_MAX;
        for(const auto& PageName:Window){
          const auto* Page=Pages.Find(PageName);if(!Page)continue;
          for(auto It=Page->Outgoing.CreateConstKeyIterator(Cursor.To);It;++It){
            const auto& Link=Page->Links[It.Value()];
            FString PriorWay,PriorDirection,NextWay,NextDirection;
            const bool bReverseWay=Cursor.DirectedWay.Split(TEXT(":"),&PriorWay,&PriorDirection,ESearchCase::CaseSensitive,ESearchDir::FromEnd)&&
                 Link.DirectedWay.Split(TEXT(":"),&NextWay,&NextDirection,ESearchCase::CaseSensitive,ESearchDir::FromEnd)&&PriorWay==NextWay&&PriorDirection!=NextDirection;
            if(bReverseWay||Link.To==Cursor.From||Link.Key==Cursor.Key||Link.Geo.Num()<2||
               (!Cursor.Avoid.IsEmpty()&&(Link.DirectedWay.IsEmpty()||Cursor.Avoid.Contains(Link.DirectedWay))))continue;
            FVector A,B;if(!Project(Link.Geo[0],A)||!Project(Link.Geo[1],B))continue;
            const auto Dir=(B-A).GetSafeNormal2D();
            const double Gap=FVector::Dist2D(A,End),Alignment=Dir|Forward;
            if(Gap>460.||Alignment<-.18||Dir.IsNearlyZero()||
               (Gap>100.&&Alignment>.68&&FVector::DotProduct((A-End).GetSafeNormal2D(),Forward)<-.18))continue;
            bool Exit=false;
            for(const auto& Name:Window){
                const auto* Ahead=Pages.Find(Name);if(!Ahead)continue;
                for(auto K=Ahead->Outgoing.CreateConstKeyIterator(Link.To);K;++K){
                    const auto& After=Ahead->Links[K.Value()];
                    if(After.To==Link.From||After.To==Cursor.From||
                       (!Link.Avoid.IsEmpty()&&(After.DirectedWay.IsEmpty()||Link.Avoid.Contains(After.DirectedWay))))continue;
                    Exit=true;break;
                }
                if(Exit)break;
            }
            const double Score=Alignment-.00045*Gap+.014*(GetTypeHash(Link.Key)%5u)+(Exit?.86:0.)-(Link.Ramp?.08:0.);
            if(Score<=Quality)continue;
            TArray<FVector> Candidate;
            for(const auto& LL:Link.Geo){
                FVector P;if(!Project(LL,P)||P.ContainsNaN()){Candidate.Reset();break;}
                if(Candidate.IsEmpty()||FVector::Dist2D(Candidate.Last(),P)>24.)Candidate.Add(P);
            }
            if(Candidate.Num()<2)continue;
            Quality=Score;Extension=MoveTemp(Candidate);Best=&Link;
          }
        }
        if(!Best)return false;
        Speed=Best->Limit;Cursor.Take(*Best);
        return true;
    }
    // Round the entry and exit tangents of a junction without moving the car.
    // The existing collision/grade probes still run along the resulting curve.
    static void Join(TArray<FVector>& Path,const TArray<FVector>& Next,FCursor& Cursor){
        if(Path.Num()<2||Next.Num()<2)return;
        const auto A=Path.Last(),B=Next[0];
        const auto In=(A-Path.Last(1)).GetSafeNormal2D(),Out=(Next[1]-B).GetSafeNormal2D();
        const double D=FMath::Min3(375.,FVector::Dist2D(Path.Last(1),A)*.43,FVector::Dist2D(B,Next[1])*.43);
        const auto P=A-In*D,Q=B+Out*D;
        double Start=0.,Span=0.;
        for(int32 I=1;I<Path.Num();++I)Start+=FVector::Dist2D(Path[I-1],Path[I]);
        for(int32 I=1;I<Next.Num();++I)Span+=FVector::Dist2D(Next[I-1],Next[I]);
        const int32 Original=Path.Num();
        Path.Last()=P;
        for(int32 I=1;I<=6;++I){
            const double T=I/6.,U=1.-T;
            const auto Point=P*(U*U*U)+A*(3.*U*U*T)+B*(3.*U*T*T)+Q*(T*T*T);
            if(FVector::DistSquared2D(Path.Last(),Point)>16.)Path.Add(Point);
        }
        for(int32 I=1;I<Next.Num();++I)Path.Add(Next[I]);
        double End=Start-D;
        for(int32 I=Original;I<Path.Num();++I)End+=FVector::Dist2D(Path[I-1],Path[I]);
        const double Seam=(Start+End-Span)*.5;
        if(Cursor.Floors.Runs.Num()&&FMath::Abs(Cursor.Floors.Runs.Last().End-Start)<.1)
            Cursor.Floors.Runs.Last().End=Seam;
        Cursor.Floors.LimitAt(Seam,Cursor.IncomingPace);
        Cursor.Floors.Append(Seam,End,Cursor.Incoming);Cursor.Incoming.Reset();
    }
};
