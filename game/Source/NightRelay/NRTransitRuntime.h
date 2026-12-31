#pragma once
#include "CoreMinimal.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformTime.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonSerializer.h"
// Schedule estimates only; no physical aircraft or train motion authorization.
class FNRTransitRuntime {
public:
    struct FMarker {FVector2D Geo;FString Mode,Name,State;};
    TArray<FMarker> Markers; FString Credit; TSharedPtr<FJsonObject> Snapshot; uint64 Revision=0;
    void Clear(){if(FeedProc.IsValid()){FPlatformProcess::TerminateProc(FeedProc,true);FPlatformProcess::CloseProc(FeedProc);FeedProc=FProcHandle();}FeedNext=0;if(Proc.IsValid()){FPlatformProcess::TerminateProc(Proc,true);FPlatformProcess::CloseProc(Proc);Proc=FProcHandle();}if(!Result.IsEmpty())IFileManager::Get().Delete(*Result);Result.Empty();Markers.Reset();Credit.Empty();Snapshot.Reset();++Revision;Next=0;LastRide.Reset();}
    void Tick(const FString& WorldDir,const FVector2D& LL,const FString& Ride=FString(),double Clock=-1.){
        const double Now=FPlatformTime::Seconds();
        bool Prioritize=Ride.Len()==64&&FMath::IsFinite(Clock)&&Clock>0.;
        for(int32 I=0;Prioritize&&I<Ride.Len();++I)Prioritize=FChar::IsHexDigit(Ride[I]);
        if(Prioritize&&LastRide!=Ride){LastRide=Ride;Next=0.;}
        if(!Prioritize)LastRide.Reset();
        if(FeedProc.IsValid()&&(!FPlatformProcess::IsProcRunning(FeedProc)||Now-FeedStarted>240.)){if(FPlatformProcess::IsProcRunning(FeedProc))FPlatformProcess::TerminateProc(FeedProc,true);FPlatformProcess::CloseProc(FeedProc);FeedProc=FProcHandle();}
        if(!FeedProc.IsValid()&&(Now>=FeedNext||FVector2D::Distance(LL,FeedRequested)>.15)){
            const FString Python=FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_GEO_PYTHON")),BaseScript=FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_TRANSIT_WORKER"));
            const FString Refresh=FPaths::Combine(FPaths::GetPath(BaseScript),TEXT("regional-transit.py")),Dir=FPaths::Combine(WorldDir,TEXT("transit"));
            FeedNext=Now+900.;FeedRequested=LL;
            if(FPaths::FileExists(Python)&&FPaths::FileExists(Refresh)){IFileManager::Get().MakeDirectory(*Dir,true);const FString Args=FString::Printf(TEXT("-B \"%s\" \"%s\" --region %.8f %.8f"),*Refresh,*Dir,LL.X,LL.Y);FeedProc=FPlatformProcess::CreateProc(*Python,*Args,false,true,true,nullptr,0,nullptr,nullptr);FeedStarted=Now;}
        }
        if(Proc.IsValid()){if(FPlatformProcess::IsProcRunning(Proc)){if(Now-Started>90){Clear();Next=Now+60.;}return;}int32 Code=-1;FPlatformProcess::GetProcReturnCode(Proc,&Code);FPlatformProcess::CloseProc(Proc);Proc=FProcHandle();
            FString Text;TSharedPtr<FJsonObject> Doc;if(Code==0&&IFileManager::Get().FileSize(*Result)>0&&IFileManager::Get().FileSize(*Result)<2*1024*1024&&FFileHelper::LoadFileToString(Text,*Result)&&FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),Doc)&&Doc.IsValid()&&FVector2D::Distance(LL,Requested)<.15){const TArray<TSharedPtr<FJsonValue>>* List=nullptr;if(Doc->TryGetArrayField(TEXT("markers"),List)){TArray<FMarker> New;for(const auto& V:*List){if(New.Num()>=1024)break;const TSharedPtr<FJsonObject>* O=nullptr;if(!V.IsValid()||!V->TryGetObject(O)||!O||!O->IsValid())continue;const TArray<TSharedPtr<FJsonValue>>* P=nullptr;double Lat=0,Lon=0;if(!(*O)->TryGetArrayField(TEXT("position"),P)||P->Num()!=2||!(*P)[0]->TryGetNumber(Lon)||!(*P)[1]->TryGetNumber(Lat)||!FMath::IsFinite(Lat)||!FMath::IsFinite(Lon)||FMath::Abs(Lat)>90||FMath::Abs(Lon)>180)continue;FMarker M;M.Geo=FVector2D(Lat,Lon);(*O)->TryGetStringField(TEXT("mode"),M.Mode);(*O)->TryGetStringField(TEXT("name"),M.Name);(*O)->TryGetStringField(TEXT("state"),M.State);New.Add(MoveTemp(M));}Markers=MoveTemp(New);Snapshot=Doc;++Revision;Credit.Empty();const TArray<TSharedPtr<FJsonValue>>* Credits=nullptr;if(Doc->TryGetArrayField(TEXT("credits"),Credits))for(const auto& C:*Credits){FString S;if(C.IsValid()&&C->TryGetString(S))Credit+=S+TEXT("; ");}}}IFileManager::Get().Delete(*Result);Result.Empty();}
        if(FVector2D::Distance(LL,Requested)>.15){Markers.Reset();Credit.Empty();if(Snapshot.IsValid()){Snapshot.Reset();++Revision;}}if(Now<Next)return;Next=Now+(Prioritize?24.:45.);const FString Dir=FPaths::Combine(WorldDir,TEXT("transit"));if(!IFileManager::Get().DirectoryExists(*Dir))return;
        const FString Python=FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_GEO_PYTHON")),Script=FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_TRANSIT_WORKER"));if(!FPaths::FileExists(Python)||!FPaths::FileExists(Script))return;
        Requested=LL;Result=FPaths::Combine(Dir,FGuid::NewGuid().ToString(EGuidFormats::Digits)+TEXT(".snapshot.json"));FString Args=FString::Printf(TEXT("-B \"%s\" snapshot \"%s\" %.8f %.8f \"%s\""),*Script,*Dir,LL.X,LL.Y,*Result);
        if(Prioritize)Args+=FString::Printf(TEXT(" --rider %s --clock %lld"),*Ride,static_cast<long long>(Clock));
        Proc=FPlatformProcess::CreateProc(*Python,*Args,false,true,true,nullptr,0,nullptr,nullptr);Started=Now;
    }
private:FString LastRide;FProcHandle Proc,FeedProc;double FeedNext=0,FeedStarted=0;FVector2D FeedRequested=FVector2D(1000,1000);FString Result;double Next=0,Started=0;FVector2D Requested=FVector2D(1000,1000);
};
