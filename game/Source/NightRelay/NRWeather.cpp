#include "NRWeather.h"
#include "NRGameMode.h"
#include "NRSessionStore.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"
#include "ProceduralMeshComponent.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "CollisionQueryParams.h"
#include "NRAudio.h"
#include "Async/Async.h"

struct FNRWeatherScene {
    struct FCell {float Roof=-1.e8f;double Stamp=-1.;float Origin=-1.e8f;};
    struct FDrop {FVector P=FVector::ZeroVector;float Velocity=0.f,Width=0.f;};
    TMap<FIntPoint,FCell> SkyGrid;
    uint32 Canopy[11]{};
    bool HasShelter=false;
    FVector GridCenter=FVector::ZeroVector;
    TArray<FDrop> Drops;
    // Topology, UVs and upload capacity persist through a storm.
    TArray<FVector> V,N;
    TArray<FVector2D> UV;
    TArray<int32> Index;
    TArray<FColor> Tint;
    int32 Capacity=0;
    double MaterialRetry=0.,CollectionRetry=0.;
    TFuture<TArray<int16>> Sound;
    bool SoundUnderRoof=false;
    TWeakObjectPtr<UProceduralMeshComponent> Curtain;
    TWeakObjectPtr<UMaterialParameterCollection> Collection;
    FRandomStream Random{311007};
    double Poll=0.,Draw=0.,Audio=0.,CycleTime=0.;
    FVector LastEye=FVector(1.e11),Here=FVector::ZeroVector;
    float Rate=0.f,Wet=0.f,Cover=0.f,Ceiling=-1.e8f;
    int32 Last=-1,Cursor=0;
};
namespace NRWeather {
static int32 Selected=-1;
void SetMode(int32 Mode){Selected=FMath::Clamp(Mode,0,5);}
float Intensity(const ANRGameMode* Game){return Game&&Game->WeatherScene?Game->WeatherScene->Rate:0.f;}
static FNRWeatherScene* Find(const UWorld* World){
    auto* M=World?World->GetAuthGameMode<ANRGameMode>():nullptr;
    return M?M->WeatherScene.Get():nullptr;
}
float Moisture(const UWorld* World){auto* S=Find(World);return S?S->Wet:0.f;}
static FIntPoint Cell(const FVector& P){return FIntPoint(FMath::FloorToInt(P.X/250.),FMath::FloorToInt(P.Y/250.));}
float Exposure(const UWorld* W,const FVector& P){
    auto* S=Find(W);if(!S||S->Rate<.01f)return 0.f;
    auto* C=S->SkyGrid.Find(Cell(P));
    if(C&&W&&W->GetTimeSeconds()-C->Stamp<1.4&&C->Roof>P.Z+30.)return 0.f;
    return S->Rate;
}
static float RoofAt(UWorld* W,APawn* Pawn,const FVector& Origin){
    FCollisionQueryParams Params(SCENE_QUERY_STAT(NRWeatherCover),true,Pawn);
    FHitResult H;
    if(W->LineTraceSingleByChannel(H,Origin,Origin+FVector(0,0,16000.),ECC_Visibility,Params))return float(H.ImpactPoint.Z);
    return -1.e8f;
}
static void Cover(UWorld* W,APawn* Pawn,FNRWeatherScene& S,FVector Eye,double Now){
    if(FVector::DistSquared(S.LastEye,Eye)>FMath::Square(2000.)||FMath::Abs(S.LastEye.Z-Eye.Z)>209.){
        S.Drops.Reset();S.SkyGrid.Reset();S.Cursor=0;
    }
    S.LastEye=Eye;
    const FIntPoint Origin=Cell(Eye);
    if(S.SkyGrid.Num()>460){
        for(auto It=S.SkyGrid.CreateIterator();It;++It)if(Now-It.Value().Stamp>2.)It.RemoveCurrent();
    }
    const float EyeZ=float(Eye.Z);
    S.Ceiling=RoofAt(W,Pawn,Eye);
    S.SkyGrid.Add(Origin,{S.Ceiling,Now,EyeZ});
    const double Speed=Pawn->GetVelocity().Size2D();
    const double TTL=Speed<140.?.85:.38;
    const int32 Budget=Speed>1200.?32:23;
    int32 Taken=0;
    for(int32 I=0;I<121&&Taken<Budget;I++){
        // A coprime stride covers the nearby square evenly on the first few ticks.
        S.Cursor=(S.Cursor+37)%121;
        const FIntPoint Key=Origin+FIntPoint(S.Cursor%11-5,S.Cursor/11-5);
        if(auto* Sample=S.SkyGrid.Find(Key);Sample&&Now-Sample->Stamp<TTL&&FMath::Abs(Sample->Origin-EyeZ)<75.f)continue;
        const FVector P((Key.X+.5)*250.,(Key.Y+.5)*250.,Eye.Z-24.);
        S.SkyGrid.Add(Key,{RoofAt(W,Pawn,P),Now,EyeZ});++Taken;
    }
    S.Cover=S.Ceiling>Eye.Z?1.f:0.f;
    S.GridCenter=FVector((Origin.X+.5)*250.,(Origin.Y+.5)*250.,Eye.Z);
    S.HasShelter=false;
    for(int32 Y=0;Y<=10;++Y){
        uint32 Mask=0;
        for(int32 X=0;X<=10;++X){
            const auto* C=S.SkyGrid.Find(Origin+FIntPoint(X-5,Y-5));
            const float Height=(C&&Now-C->Stamp<1.6?C->Roof:S.Ceiling)-EyeZ;
            const uint32 Class=Height<=0.f?0u:Height<285.f?1u:Height<700.f?2u:3u;
            Mask|=Class<<(X*2);
        }
        S.HasShelter|=Mask!=0;S.Canopy[Y]=Mask;
    }
}
static void Publish(UWorld* W,FNRWeatherScene& S){
    if(!S.Collection.IsValid()&&W->GetTimeSeconds()>=S.CollectionRetry){
        S.CollectionRetry=W->GetTimeSeconds()+12.;
        S.Collection=LoadObject<UMaterialParameterCollection>(nullptr,
            TEXT("/Game/NightRelayGenerated/MPC_NRWeather.MPC_NRWeather"),nullptr,LOAD_NoWarn);
    }
    if(!S.Collection.IsValid())return;
    if(auto* M=W->GetParameterCollectionInstance(S.Collection.Get())){
        M->SetScalarParameterValue(TEXT("NRWetFilm"),S.Wet);
        M->SetScalarParameterValue(TEXT("NRRainRate"),S.Rate);
        M->SetScalarParameterValue(TEXT("NRRoofRadius"),S.HasShelter?1.f:0.f);
        if(S.HasShelter){
            static const FName Bands[]={FName(TEXT("NRCanopy0")),FName(TEXT("NRCanopy1")),FName(TEXT("NRCanopy2")),FName(TEXT("NRCanopy3")),FName(TEXT("NRCanopy4")),FName(TEXT("NRCanopy5")),FName(TEXT("NRCanopy6")),FName(TEXT("NRCanopy7")),FName(TEXT("NRCanopy8")),FName(TEXT("NRCanopy9")),FName(TEXT("NRCanopy10"))};
            M->SetScalarParameterValue(TEXT("NRRoofX"),float(S.GridCenter.X));
            M->SetScalarParameterValue(TEXT("NRRoofY"),float(S.GridCenter.Y));
            M->SetScalarParameterValue(TEXT("NRRoofZ"),float(S.GridCenter.Z));
            for(int32 I=0;I<11;++I)M->SetScalarParameterValue(Bands[I],float(S.Canopy[I]));
        }
    }
}
static UProceduralMeshComponent* Curtains(UWorld* World,FNRWeatherScene& S){
    if(S.Curtain.IsValid())return S.Curtain.Get();
    if(World->GetTimeSeconds()<S.MaterialRetry)return nullptr;
    S.MaterialRetry=World->GetTimeSeconds()+8.;
    auto* Material=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/NightRelayGenerated/M_NRRain.M_NRRain"),nullptr,LOAD_NoWarn);
    if(!Material)return nullptr;
    auto* Owner=World->SpawnActor<AActor>();if(!Owner)return nullptr;
    auto* Mesh=NewObject<UProceduralMeshComponent>(Owner);Owner->AddInstanceComponent(Mesh);Owner->SetRootComponent(Mesh);
    Mesh->SetCanEverAffectNavigation(false);Mesh->SetCastShadow(false);Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Mesh->SetMaterial(0,Material);Mesh->RegisterComponent();S.Curtain=Mesh;S.Capacity=0;return Mesh;
}
static void Draw(UWorld* W,FNRWeatherScene& S,FVector Eye,FRotator Aim,double Now,double D,float Day){
    if(S.Rate<.015f){
        if(S.Curtain.IsValid())S.Curtain->SetVisibility(false);
        S.Drops.Reset();return;
    }
    auto* Mesh=Curtains(W,S);if(!Mesh)return;
    const int32 Count=FMath::RoundToInt(1450.f*S.Rate);
    const FVector Wind(128.+58.*FMath::Sin(.3*Now),-70.+37.*FMath::Sin(.77*Now),0.);
    S.Drops.SetNum(Count,EAllowShrinking::No);
    const FVector Front=Aim.Vector(),Right=Aim.RotateVector(FVector::RightVector);
    auto& V=S.V;auto& N=S.N;auto& C=S.Tint;
    const bool Resize=S.Capacity<Count;
    if(Resize){
        S.Capacity=Count<=360?360:Count<=900?900:1450;
        S.Index.Reset(S.Capacity*6);S.UV.Reset(S.Capacity*4);
        for(int32 I=0;I<S.Capacity;++I){
            const int32 B=I*4;
            S.Index.Append({B,B+1,B+2,B,B+2,B+3});
            S.UV.Append({{0,0},{1,0},{1,1},{0,1}});
        }
    }
    V.Reset(S.Capacity*4);C.Reset(S.Capacity*4);N.Reset(S.Capacity*4);
    const bool SnowMode=(Selected==4);
    for(auto& A:S.Drops){
        const bool New=A.Velocity==0.;
        const FVector Drift=SnowMode?FVector(36.*FMath::Sin(Now*0.9+A.Width*11.),28.*FMath::Cos(Now*0.7+A.Width*7.),0.):Wind;
        A.P+=(Drift-FVector(0,0,A.Velocity))*D;
        if(New||A.P.Z<Eye.Z-340.||FVector::DistSquared2D(A.P,Eye)>FMath::Square(1370.)){
            A.P=Eye+FVector(S.Random.FRandRange(-967,967),S.Random.FRandRange(-967,967),New?S.Random.FRandRange(-330,885):S.Random.FRandRange(650,899));
            A.Velocity=SnowMode?S.Random.FRandRange(135,245):S.Random.FRandRange(852,1283);
            A.Width=SnowMode?S.Random.FRandRange(2.2f,4.1f):S.Random.FRandRange(.41f,1.04f);
        }
        const double Dist=FVector::DotProduct(A.P-Eye,Front);
        if(Dist<42.)continue;
        const auto* Roof=S.SkyGrid.Find(Cell(A.P));
        if((Roof&&Roof->Roof>A.P.Z-5.)||(!Roof&&S.Cover>0.f))continue;
        const double Weight=FMath::Clamp(Dist*.002,.18,1.);
        const FVector Edge=Right*(A.Width*(.5+.74*Weight));
        const FVector Span=SnowMode?FVector(0,0,-A.Width*1.4):(Drift-FVector(0,0,A.Velocity))*(.016+.009*S.Rate);
        V.Append({A.P-Edge,A.P+Edge,A.P+Edge+Span,A.P-Edge+Span});
        const float Alpha=SnowMode?float(FMath::Clamp(.85-.25*Weight,.45,.95)):float(FMath::Clamp(.36-.17*Weight,.08,.41)*FMath::Min(1.,Dist/143.));
        const FColor Ink=SnowMode
            ?FLinearColor(.92f,.95f,1.f,Alpha).ToFColor(false)
            :FLinearColor(.244f+.38f*Day,.392f+.37f*Day,.52f+.37f*Day,Alpha).ToFColor(false);
        for(int32 J=0;J<4;J++){C.Add(Ink);N.Add(-Front);}
    }
    const bool Visible=!V.IsEmpty();
    if(Visible!=Mesh->IsVisible())Mesh->SetVisibility(Visible);
    if(!Visible&&!Resize)return;
    // Hidden slots collapse to one point by the lens. They contribute
    // neither pixels nor a spurious world-sized bounding box at (0,0,0).
    while(V.Num()<S.Capacity*4){V.Add(Eye);N.Add(-Front);C.Add(FColor::Transparent);}
    const TArray<FProcMeshTangent> T;
    if(Resize||!Mesh->GetProcMeshSection(0))Mesh->CreateMeshSection(0,V,S.Index,N,S.UV,C,T,false);
    else Mesh->UpdateMeshSection(0,V,N,S.UV,C,T);
}
static void Ambience(UWorld* W,FNRWeatherScene& S,double Now){
    constexpr int32 Rate=22050;
    if(S.Sound.IsValid()&&S.Sound.IsReady()&&Now>=S.Audio){
        auto Wave=S.Sound.Get();
        if(S.Rate>=.09f&&S.SoundUnderRoof==(S.Cover>0.f)){
            NRAudio::EmitPCM(W,W,FVector::ZeroVector,Wave,Rate,S.Rate*(S.SoundUnderRoof?.154f:.31f),1.f,true);
            S.Audio=Now+1.85;
        }
    }
    if(S.Rate<.09||S.Sound.IsValid()||Now<S.Audio-.31)return;
    const bool Inside=S.Cover>0.f;S.SoundUnderRoof=Inside;
    S.Sound=Async(EAsyncExecution::ThreadPool,[Now,Inside,Rain=S.Rate](){
    constexpr int32 SampleRate=22050;
    TArray<int16> Wave;Wave.SetNumUninitialized(SampleRate*2);
    float Short=0.f,Slow=0.f,Pulse=0.f;
    FRandomStream Noise(271+FMath::RoundToInt(Now*10.));
    for(int32 I=0;I<Wave.Num();I++){
        const float X=Noise.FRandRange(-1,1);
        Short+=.57f*(X-Short);Slow+=.084f*(X-Slow);
        if(Noise.FRand()<.0018f*Rain)Pulse=Noise.FRandRange(.32f,1.44f);
        Pulse*=.975f;
        float Sample=(Inside?Slow*1.75f:Short*.78f+Slow*.37f)+(X-Short)*Pulse;
        Wave[I]=int16(10500.f*FMath::Clamp(Sample,-1.f,1.f)*FMath::Clamp(FMath::Min(I,Wave.Num()-I)/3300.f,0.f,1.f));
    }
    return Wave;
    });
}
void Tick(ANRGameMode* Game,APawn* Pawn,float Delta){
    if(!Game||!Pawn||!Game->GroundGameplayReady()){
        if(Game&&Game->WeatherScene&&Game->WeatherScene->Curtain.IsValid())Game->WeatherScene->Curtain->SetVisibility(false);
        return;
    }
    if(!Game->WeatherScene)Game->WeatherScene=MakeShared<FNRWeatherScene>();
    auto& S=*Game->WeatherScene;
    if(Selected<0)Selected=NRSession::ReadChoice(NRSession::ReadObject(TEXT("display-v1.json"),1024),TEXT("weather"),5);
    auto* W=Game->GetWorld();auto* PC=W->GetFirstPlayerController();
    if(!PC||!PC->PlayerCameraManager)return;
    const APlayerCameraManager* Lens=PC->PlayerCameraManager.Get();
    const auto Eye=Lens->GetCameraLocation();const double Now=W->GetTimeSeconds();
    S.CycleTime+=Delta;
    const float H=Game->GetHour(),Day=FMath::SmoothStep(-.15f,.23f,FMath::Sin((H-6.f)*PI/12.f));
    // A weather front lasts several in-game hours. The same region will
    // have the same front across cell streaming, irrespective of frame rate.
    if(S.Poll<=Now){
        const double Step=S.Poll>0.?FMath::Clamp(Now-S.Poll+.113,.001,.4):.113;
        S.Poll=Now+.113;
        const FVector2D LL=Game->GeographicPosition(Pawn->GetActorLocation());
        const double A=.42*LL.X+.31*LL.Y;
        const double Clock=double(H)*(PI/12.);
        const float Front=float(.44*FMath::Sin(Clock*3.+A)+.28*FMath::Sin(Clock*5.-A*.74)+.21*FMath::Cos(Clock+A*1.3));
        const float Rates[]={FMath::SmoothStep(.22f,.68f,Front),0.f,.27f,.64f,1.f,0.f};
        if(S.Last!=Selected){
            if(S.Last<0){S.Rate=Rates[Selected];S.Wet=.73f*S.Rate;}
            if(Selected==5)S.Wet=1.f;
            S.Last=Selected;
        }
        S.Rate=FMath::FInterpConstantTo(S.Rate,Rates[Selected],float(Step),.185f);
        S.Wet=FMath::Clamp(S.Wet+float(Step)*(S.Rate*.125f-(.0035f+Day*.0065f)*(1.f-S.Rate)),0.f,1.f);
        if(S.Wet>.0001f||S.Rate>.0001f)Cover(W,Pawn,S,Eye,Now);
        else{S.Cover=0.f;S.HasShelter=false;S.SkyGrid.Reset();}
        Publish(W,S);Ambience(W,S,Now);
    }
    if(Now>=S.Draw){
        const double Elapsed=FMath::Clamp(Now-S.Draw+.021,.001,.093);S.Draw=Now+.021;
        Draw(W,S,Eye,Lens->GetCameraRotation(),Now,Elapsed,Day);
    }
}
}
