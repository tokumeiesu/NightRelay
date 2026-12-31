#include "NRMassTrafficSubsystem.h"
#include "MassEntityManager.h"
#include "MassEntitySubsystem.h"
#include "MassEntityView.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonSerializer.h"
#include "Misc/FileHelper.h"
#include "HAL/FileManager.h"
#include "Modules/ModuleManager.h"
IMPLEMENT_MODULE(FDefaultModuleImpl,NRMassTraffic)
void UNRMassTrafficSubsystem::SetGraph(const FString& Path){Requested=Path;}
void UNRMassTrafficSubsystem::ResetAgents(){auto* S=GetWorld()->GetSubsystem<UMassEntitySubsystem>();if(S){auto& M=S->GetMutableEntityManager();if(M.IsProcessing())return;for(auto& L:Links)for(auto E:L.Agents)if(M.IsEntityValid(E))M.DestroyEntity(E);}Links.Reset();Active.Empty();ActiveStamp=FDateTime();Accumulator=0;++Generation;}
void UNRMassTrafficSubsystem::Deinitialize(){ResetAgents();Super::Deinitialize();}
bool UNRMassTrafficSubsystem::Load(const FString& Path){
    auto* S=GetWorld()->GetSubsystem<UMassEntitySubsystem>();if(!S||S->GetMutableEntityManager().IsProcessing())return false;auto& M=S->GetMutableEntityManager();
    const FDateTime Stamp=IFileManager::Get().GetTimeStamp(*Path);
    if(IFileManager::Get().FileSize(*Path)<1||IFileManager::Get().FileSize(*Path)>24*1024*1024)return false;FString Text;TSharedPtr<FJsonObject> Doc;if(!FFileHelper::LoadFileToString(Text,*Path)||!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),Doc)||!Doc.IsValid())return false;
    double Version=0,LaneVersion=0;const TArray<TSharedPtr<FJsonValue>>* Entries=nullptr;if(IFileManager::Get().GetTimeStamp(*Path)!=Stamp||!Doc->TryGetNumberField(TEXT("rulesVersion"),Version)||Version!=2||!Doc->TryGetNumberField(TEXT("laneVersion"),LaneVersion)||LaneVersion!=1||!Doc->TryGetArrayField(TEXT("simulationLinks"),Entries))return false;
    TArray<const UScriptStruct*> Types{FNRMassRoadAgent::StaticStruct()};const auto Archetype=M.CreateArchetype(Types);int32 Count=0;
    for(const auto& V:*Entries){if(Count>=4096)break;const TSharedPtr<FJsonObject>* O=nullptr;if(!V.IsValid()||!V->TryGetObject(O)||!O||!O->IsValid())continue;double Length=0,Speed=0;FString Lane;if(!(*O)->TryGetStringField(TEXT("lane"),Lane)||(Lane!=TEXT("left")&&Lane!=TEXT("right")&&Lane!=TEXT("oneway"))||!(*O)->TryGetNumberField(TEXT("meters"),Length)||!(*O)->TryGetNumberField(TEXT("speedKph"),Speed)||!FMath::IsFinite(Length)||!FMath::IsFinite(Speed)||Length<30||Length>2000||Speed<=0||Speed>20)continue;FLink L;L.Length=Length;L.Limit=Speed/3.6;
        const TArray<TSharedPtr<FJsonValue>>* Shape=nullptr;if(!(*O)->TryGetArrayField(TEXT("shape"),Shape)||Shape->Num()<2||Shape->Num()>128)continue;bool Valid=true;for(const auto& P:*Shape){const TArray<TSharedPtr<FJsonValue>>* A=nullptr;double Lon=0,Lat=0;if(!P.IsValid()||!P->TryGetArray(A)||A->Num()!=2||!(*A)[0]->TryGetNumber(Lon)||!(*A)[1]->TryGetNumber(Lat)||!FMath::IsFinite(Lon)||!FMath::IsFinite(Lat)||FMath::Abs(Lon)>180||FMath::Abs(Lat)>85){Valid=false;break;}L.Shape.Add(FVector2D(Lat,Lon));}if(!Valid)continue;
        // Front to rear ordering. No unsignalled junction transitions.
        for(double D=Length-10;D>=5&&Count<4096;D-=12){auto E=M.CreateEntity(Archetype);if(!M.IsEntityValid(E))break;auto& F=M.GetFragmentDataChecked<FNRMassRoadAgent>(E);F.Distance=D;F.Speed=0;L.Agents.Add(E);++Count;}if(L.Agents.Num())Links.Add(MoveTemp(L));}
    Active=Path;ActiveStamp=Stamp;return true;
}
void UNRMassTrafficSubsystem::Tick(float D){Super::Tick(D);auto* S=GetWorld()->GetSubsystem<UMassEntitySubsystem>();if(!S||S->GetMutableEntityManager().IsProcessing())return;auto& M=S->GetMutableEntityManager();const double Now=FPlatformTime::Seconds();if(Requested!=Active&&Requested.IsEmpty())ResetAgents();if(Now>=NextLoad){NextLoad=Now+5.;if(Requested!=Active||(!Active.IsEmpty()&&IFileManager::Get().GetTimeStamp(*Active)!=ActiveStamp)){ResetAgents();if(!Requested.IsEmpty())Load(Requested);}}Accumulator=FMath::Min(Accumulator+double(FMath::Max(0.f,D)),.25);if(Accumulator<.1)return;double Step=Accumulator;Accumulator=0;
    for(auto& L:Links){L.Agents.RemoveAll([&](FMassEntityHandle E){return !M.IsEntityValid(E);});L.Agents.Sort([&](FMassEntityHandle A,FMassEntityHandle B){return M.GetFragmentDataChecked<FNRMassRoadAgent>(A).Distance>M.GetFragmentDataChecked<FNRMassRoadAgent>(B).Distance;});double Ahead=L.Length-5;for(auto E:L.Agents){auto& F=M.GetFragmentDataChecked<FNRMassRoadAgent>(E);if(F.Physical){Ahead=FMath::Min(Ahead,F.Distance-8);continue;}double Gap=FMath::Max(0.,Ahead-F.Distance);double Target=FMath::Min(L.Limit,FMath::Sqrt(6.*Gap));F.Speed=FMath::Max(0.,FMath::Min(Target,F.Speed+2.*Step));F.Distance+=FMath::Min(Gap,F.Speed*Step);Ahead=FMath::Min(Ahead,F.Distance-8);}}
}

void UNRMassTrafficSubsystem::Candidates(const FString& Path,const FVector2D& LatLon,TArray<FNRMassVehicleTicket>& Out){
    Out.Reset();auto* S=GetWorld()->GetSubsystem<UMassEntitySubsystem>();if(Path!=Active||!S||S->GetMutableEntityManager().IsProcessing())return;auto& M=S->GetMutableEntityManager();
    // Rank actual per-entity position, not just a road endpoint. Approximate local metres.
    struct FNear{double Range;FNRMassVehicleTicket Ticket;};TArray<FNear> Near;
    const double Scale=111195.,Cos=FMath::Cos(FMath::DegreesToRadians(LatLon.X));
    auto XY=[&](FVector2D LL){double DL=FMath::Fmod(LL.Y-LatLon.Y+540.,360.)-180.;return FVector2D(DL*Cos*Scale,(LL.X-LatLon.X)*Scale);};
    for(int32 I=0;I<Links.Num();++I){auto& L=Links[I];TArray<FVector2D> P;TArray<double> Dist;Dist.Add(0.);for(auto G:L.Shape){P.Add(XY(G));if(P.Num()>1)Dist.Add(Dist.Last()+FVector2D::Distance(P[P.Num()-2],P.Last()));}if(P.Num()<2||Dist.Last()<1)continue;
        for(auto E:L.Agents){if(!M.IsEntityValid(E))continue;const auto& F=M.GetFragmentDataChecked<FNRMassRoadAgent>(E);if(F.Physical)continue;double D=FMath::Clamp(F.Distance/L.Length,0.,1.)*Dist.Last();int32 J=1;while(J<Dist.Num()-1&&Dist[J]<D)++J;const double T=(D-Dist[J-1])/FMath::Max(.0001,Dist[J]-Dist[J-1]);double Range=FMath::Lerp(P[J-1],P[J],T).Size();if(Range<15||Range>80)continue;FNRMassVehicleTicket Ticket;Ticket.Entity=E;Ticket.Generation=Generation;Ticket.Link=I;Ticket.Distance=F.Distance;Ticket.Speed=F.Speed;Ticket.Length=L.Length;Ticket.Limit=L.Limit;Ticket.Shape=L.Shape;Near.Add({Range,MoveTemp(Ticket)});}}
    Near.Sort([](const FNear& A,const FNear& B){return A.Range<B.Range;});for(int32 I=0;I<FMath::Min(16,Near.Num());++I)Out.Add(MoveTemp(Near[I].Ticket));
}
bool UNRMassTrafficSubsystem::Claim(const FNRMassVehicleTicket& T){auto* S=GetWorld()->GetSubsystem<UMassEntitySubsystem>();if(!S||S->GetMutableEntityManager().IsProcessing()||T.Generation!=Generation||!Links.IsValidIndex(T.Link)||!Links[T.Link].Agents.Contains(T.Entity))return false;auto& M=S->GetMutableEntityManager();if(!M.IsEntityValid(T.Entity))return false;auto& F=M.GetFragmentDataChecked<FNRMassRoadAgent>(T.Entity);if(F.Physical)return false;F.Physical=true;return true;}
bool UNRMassTrafficSubsystem::UpdatePhysical(const FNRMassVehicleTicket& T,double Distance,double Speed,bool Release){auto* S=GetWorld()->GetSubsystem<UMassEntitySubsystem>();if(!S||S->GetMutableEntityManager().IsProcessing()||T.Generation!=Generation||!Links.IsValidIndex(T.Link)||!Links[T.Link].Agents.Contains(T.Entity)||!FMath::IsFinite(Distance)||!FMath::IsFinite(Speed))return false;auto& M=S->GetMutableEntityManager();if(!M.IsEntityValid(T.Entity))return false;auto& F=M.GetFragmentDataChecked<FNRMassRoadAgent>(T.Entity);if(!F.Physical)return false;const auto& L=Links[T.Link];F.Distance=FMath::Clamp(Distance,0.,L.Length-5.);F.Speed=FMath::Clamp(Speed,0.,L.Limit);if(Release)F.Physical=false;return true;}
