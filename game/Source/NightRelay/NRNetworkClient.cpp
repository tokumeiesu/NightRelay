#include "NRNetworkClient.h"
#if NR_WITH_EOS
#include "EOSSettings.h"
#include "OnlineSubsystem.h"
#include "Interfaces/OnlineIdentityInterface.h"
#include "Interfaces/OnlineSessionInterface.h"
#include "Interfaces/OnlineAchievementsInterface.h"
#include "Interfaces/OnlineExternalUIInterface.h"
#include "OnlineStats.h"
#include "Serialization/JsonSerializer.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#elif NR_WITH_STEAM
#include "OnlineSubsystem.h"
#include "Interfaces/OnlineIdentityInterface.h"
#include "Interfaces/OnlineAchievementsInterface.h"
#include "Interfaces/OnlineExternalUIInterface.h"
#include "OnlineStats.h"
#endif

namespace NRNetwork {
#if NR_WITH_EOS
namespace {
struct FClient {
    IOnlineIdentityPtr Identity;
    IOnlineAchievementsPtr Achievements;
    IOnlineExternalUIPtr ExternalUI;
    FDelegateHandle Login,Logout;
    FString Message=TEXT("EOS クライアント　設定はまだ読み込んでいません");
    bool Loaded=false,Busy=false,HasSessions=false,EnableOverlay=false;
    double Started=0.;
    void Clear(){
        if(Identity.IsValid()){
            if(Login.IsValid())Identity->ClearOnLoginCompleteDelegate_Handle(0,Login);
            if(Logout.IsValid())Identity->ClearOnLogoutCompleteDelegate_Handle(0,Logout);
        }
        Login.Reset();Logout.Reset();Busy=false;
    }
    bool SignedIn()const{return Identity.IsValid()&&Identity->GetLoginStatus(0)==ELoginStatus::LoggedIn;}
};
FClient Client;
// Read strictly from %LOCALAPPDATA%\NightRelay\Online\eos-client.json.
// Never bundle ClientSecret or ClientEncryptionKey in source/releases.
FString Location(){
    FString Folder=FPlatformMisc::GetEnvironmentVariable(TEXT("LOCALAPPDATA"));
    if(Folder.IsEmpty())Folder=FPlatformProcess::UserSettingsDir();
    return FPaths::Combine(Folder,TEXT("NightRelay"),TEXT("Online"),TEXT("eos-client.json"));
}
bool ReadClient(FArtifactSettings& Result,bool& OutOverlay){
    OutOverlay=false;
    const FString Path=Location();
    const int64 Size=IFileManager::Get().FileSize(*Path);
    if(Size<2||Size>16384)return false;
    FString Raw;
    if(!FFileHelper::LoadFileToString(Raw,*Path))return false;
    TSharedPtr<FJsonObject> Data;
    if(!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Raw),Data)||!Data)return false;
    auto Read=[&](const TCHAR* Key,FString& To){
        if(!Data->TryGetStringField(Key,To)||To.IsEmpty()||To.Len()>512||To!=To.TrimStartAndEnd())return false;
        for(const TCHAR C:To)if(C<32||C==127)return false;
        return true;
    };
    if(!Read(TEXT("artifactName"),Result.ArtifactName)||!Read(TEXT("productId"),Result.ProductId)||
       !Read(TEXT("sandboxId"),Result.SandboxId)||!Read(TEXT("deploymentId"),Result.DeploymentId)||
       !Read(TEXT("clientId"),Result.ClientId)||!Read(TEXT("clientSecret"),Result.ClientSecret)||
       !Read(TEXT("clientEncryptionKey"),Result.ClientEncryptionKey))return false;
    if(Result.ClientEncryptionKey.Len()!=64)return false;
    for(TCHAR C:Result.ClientEncryptionKey)if(!FChar::IsHexDigit(C))return false;
    Data->TryGetBoolField(TEXT("overlay"),OutOverlay);
    return true;
}
}
void ReadProfile(){
    if(Client.Busy||Client.Identity.IsValid())return;
    FArtifactSettings Artifact;
    bool UseOverlay=false;
    if(!ReadClient(Artifact,UseOverlay)){
        Client.Message=TEXT("外部の EOS クライアント設定が未登録、または不足しています");
        Client.Loaded=false;return;
    }
    auto* Defaults=GetMutableDefault<UEOSSettings>();
    Defaults->DefaultArtifactName=Artifact.ArtifactName;
    Defaults->Artifacts.Reset();Defaults->Artifacts.Add(MoveTemp(Artifact));
    Defaults->bUseEAS=true;Defaults->bUseEOSConnect=true;Defaults->bUseEOSRTC=false;
    Defaults->bUseNamedPlatformConfig=false;Defaults->bPreferPersistentAuth=false;
    Defaults->bEnableOverlay=UseOverlay;Defaults->bEnableSocialOverlay=UseOverlay;
    Client.EnableOverlay=UseOverlay;
    Client.Loaded=true;Client.Message=TEXT("設定を読み込みました　まだサインインしていません");
}
void Account(){
    if(!Client.Loaded||Client.Busy)return;
    if(!Client.Identity.IsValid()){
        auto* Named=IOnlineSubsystem::Get(FName(TEXT("EOS")));
        if(!Named){Client.Message=TEXT("EOS を初期化できませんでした。設定と配布環境をご確認ください");return;}
        Client.Identity=Named->GetIdentityInterface();
        Client.Achievements=Named->GetAchievementsInterface();
        Client.ExternalUI=Named->GetExternalUIInterface();
        Client.HasSessions=Named->GetSessionInterface().IsValid();
        if(!Client.Identity.IsValid()){Client.Message=TEXT("認証機能が利用できません");return;}
    }
    Client.Clear();Client.Busy=true;Client.Started=FPlatformTime::Seconds();
    if(Client.SignedIn()){
        Client.Message=TEXT("サインアウトしています");
        Client.Logout=Client.Identity->AddOnLogoutCompleteDelegate_Handle(0,
            FOnLogoutCompleteDelegate::CreateLambda([](int32 User,bool Ok){
                if(User!=0)return;
                Client.Clear();Client.Message=Ok?TEXT("サインアウトしました"):TEXT("サインアウトできませんでした");
            }));
        if(!Client.Identity->Logout(0)&&Client.Busy){Client.Clear();Client.Message=TEXT("サインアウトを開始できませんでした");}
    }else{
        Client.Message=TEXT("Epic のアカウント画面で認証を完了してください");
        Client.Login=Client.Identity->AddOnLoginCompleteDelegate_Handle(0,
            FOnLoginCompleteDelegate::CreateLambda([](int32 User,bool Ok,const FUniqueNetId&,const FString&){
                if(User!=0)return;
                Client.Clear();Client.Message=Ok?TEXT("EOS 認証完了"):TEXT("認証は完了しませんでした");
            }));
        if(!Client.Identity->Login(0,FOnlineAccountCredentials(TEXT("accountportal"),TEXT(""),TEXT("")))&&Client.Busy){
            Client.Clear();Client.Message=TEXT("Epic の認証を開始できませんでした");
        }
    }
}
bool UnlockAchievement(FName Id){
    if(Id.IsNone()||!Client.SignedIn()||!Client.Achievements.IsValid())return false;
    auto UserId=Client.Identity->GetUniquePlayerId(0);
    if(!UserId.IsValid())return false;
    FOnlineAchievementsWritePtr Write=MakeShareable(new FOnlineAchievementsWrite());
    Write->SetFloatStat(Id,100.f);
    FOnlineAchievementsWriteRef Ref=Write.ToSharedRef();
    Client.Achievements->WriteAchievements(*UserId,Ref);
    return true;
}
bool ShowOverlay(){
    if(!Client.EnableOverlay||!Client.ExternalUI.IsValid())return false;
    return Client.ExternalUI->ShowFriendsUI(0);
}
FString PlatformName(){return TEXT("EOS");}
FState State(){
    if(Client.Busy&&FPlatformTime::Seconds()-Client.Started>180.){
        Client.Clear();Client.Message=TEXT("認証待ちがタイムアウトしました");
    }
    return {true,Client.Loaded,Client.SignedIn(),Client.Busy,Client.HasSessions,Client.Message};
}
void Stop(){
    Client.Clear();Client.Identity.Reset();Client.Achievements.Reset();Client.ExternalUI.Reset();Client.HasSessions=false;
}
#elif NR_WITH_STEAM
namespace {
struct FSteamClient {
    IOnlineIdentityPtr Identity;
    IOnlineAchievementsPtr Achievements;
    IOnlineExternalUIPtr ExternalUI;
    bool Ready=false;
    void Ensure(){
        if(Ready)return;
        auto* Sub=IOnlineSubsystem::Get(FName(TEXT("STEAM")));
        if(!Sub)return;
        Identity=Sub->GetIdentityInterface();
        Achievements=Sub->GetAchievementsInterface();
        ExternalUI=Sub->GetExternalUIInterface();
        Ready=Identity.IsValid();
    }
};
FSteamClient Steam;
}
void ReadProfile(){Steam.Ensure();}
void Account(){Steam.Ensure();}
bool UnlockAchievement(FName Id){
    Steam.Ensure();
    if(Id.IsNone()||!Steam.Ready||!Steam.Achievements.IsValid())return false;
    auto UserId=Steam.Identity->GetUniquePlayerId(0);
    if(!UserId.IsValid())return false;
    FOnlineAchievementsWritePtr Write=MakeShareable(new FOnlineAchievementsWrite());
    Write->SetFloatStat(Id,100.f);
    FOnlineAchievementsWriteRef Ref=Write.ToSharedRef();
    Steam.Achievements->WriteAchievements(*UserId,Ref);
    return true;
}
bool ShowOverlay(){
    Steam.Ensure();
    return Steam.ExternalUI.IsValid()&&Steam.ExternalUI->ShowFriendsUI(0);
}
FString PlatformName(){return TEXT("Steam");}
FState State(){
    Steam.Ensure();
    const bool Signed=Steam.Ready&&Steam.Identity->GetLoginStatus(0)==ELoginStatus::LoggedIn;
    return {true,Steam.Ready,Signed,false,false,Signed?TEXT("Steam 接続済み"):TEXT("Steam 未接続 / オフライン")};
}
void Stop(){Steam=FSteamClient();}
#else
FState State(){return {false,false,false,false,false,TEXT("ローカル版　オンライン SDK は未組み込み")};}
void ReadProfile(){}
void Account(){}
bool UnlockAchievement(FName){return false;}
bool ShowOverlay(){return false;}
FString PlatformName(){return TEXT("Local");}
void Stop(){}
#endif
}
