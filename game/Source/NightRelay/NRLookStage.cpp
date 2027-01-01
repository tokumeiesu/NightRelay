#include "NRLookStage.h"
#include "NRCharacter.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "NRSessionStore.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/AudioComponent.h"
#include "Engine/Texture2D.h"
#include "Sound/SoundWaveProcedural.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "Engine/Scene.h"
#include "Misc/FileHelper.h"

void FNRLook::Open(int32 Slot){
    const auto Profile=NRSession::ReadObject(*NRSession::AppearanceFile(Slot),32768);
    *this=FNRLook{};
    Face=NRSession::ReadFace(Profile);
    if(!Profile)return;
    auto Choice=[&](const TCHAR* Key,int32 Upper,int32 Default){
        return Profile->HasField(Key)?NRSession::ReadChoice(Profile,Key,Upper):Default;
    };
    Outfit=Choice(TEXT("outfit"),3,0);Height=Choice(TEXT("height"),4,2);
    Build=Choice(TEXT("build"),4,2);Skin=Choice(TEXT("skin"),3,1);
    Hair=Choice(TEXT("hair"),4,0);Cloth=Choice(TEXT("cloth"),4,0);
}
bool FNRLook::Save(int32 Slot)const{
    return NRSession::PutAppearance(Slot,Face.Model,Outfit,Height,Build,Skin,Hair,Cloth,&Face);
}
void FNRLook::Apply(ANRCharacter* Who)const{
    if(!Who)return;
    Who->ApplyAppearanceFull(Face.Model,Outfit,Height,Build,Skin,Hair,Cloth);
    Who->SetFace(Face);
}
void FNRLook::Change(int32 Row,int32 Direction){
    const int32 D=Direction<0?-1:1;
    auto Next=[&](int32& V,int32 Num){V=(V+D+Num)%Num;};
    if(!Row){Next(Category,3);Portrait=true;return;}
    if(Row==8){Turn=FMath::RoundToInt(FRotator::NormalizeAxis(float(Turn+D*15)));return;}
    if(Row==9){Portrait=!Portrait;return;}
    if(Row==10){Next(Mood,8);Portrait=true;return;}
    if(Row<1||Row>7)return;
    if(Category){
        const int32 Offset=6*(Category-1);
        if(Row==7){
            for(int32 I=0;I<6;I++)Face.Value[Offset+I]=Direction<0?0:FMath::RandRange(-7,7);
        }else{
            auto& V=Face.Value[Offset+Row-1];V=FMath::Clamp(V+D,-10,10);
        }
        Portrait=true;return;
    }
    switch(Row){
    case 1:Next(Face.Model,FNRFaceShape::Models);break;
    case 2:Height=FMath::Clamp(Height+D,0,4);Portrait=false;break;
    case 3:Build=FMath::Clamp(Build+D,0,4);Portrait=false;break;
    case 4:Next(Skin,4);Portrait=true;break;
    case 5:Next(Hair,5);Portrait=true;break;
    case 6:Next(Cloth,5);Portrait=false;break;
    case 7:Next(Outfit,4);Portrait=false;break;
    default:break;
    }
}
FString FNRLook::Title(int32 Row)const{
    static const TCHAR* Basic[]={TEXT("編集項目"),TEXT("モデル"),TEXT("身長"),TEXT("体格"),TEXT("肌の色調"),TEXT("髪の色調"),TEXT("服の色調"),TEXT("配色"),
        TEXT("向き"),TEXT("表示範囲"),TEXT("表情を見る"),TEXT("適用して保存"),TEXT("変更を破棄")};
    static const TCHAR* FacePart[]={TEXT("顔の幅"),TEXT("顔の長さ"),TEXT("あご"),TEXT("目の大きさ"),TEXT("目の間隔"),TEXT("鼻の高さ"),
        TEXT("口の幅"),TEXT("頬の丸み"),TEXT("眉の高さ"),TEXT("個性 Ⅰ"),TEXT("個性 Ⅱ"),TEXT("個性 Ⅲ")};
    if(Category&&Row>=1&&Row<=7)return Row==7?TEXT("このページ"):FacePart[(Category-1)*6+Row-1];
    return Basic[FMath::Clamp(Row,0,12)];
}
FString FNRLook::Label(int32 Row)const{
    static const TCHAR* Tabs[]={TEXT("全体"),TEXT("顔と目"),TEXT("口元と個性")};
    static const TCHAR* Skins[]={TEXT("暖色"),TEXT("オリジナル"),TEXT("日焼け"),TEXT("深い色")};
    static const TCHAR* Hairs[]={TEXT("オリジナル"),TEXT("栗色"),TEXT("ゴールド"),TEXT("銀色"),TEXT("ワイン")};
    static const TCHAR* Cloths[]={TEXT("オリジナル"),TEXT("チャコール"),TEXT("ワイン"),TEXT("サンド"),TEXT("シアン")};
    static const TCHAR* Emotions[]={TEXT("自然"),TEXT("笑顔"),TEXT("不安"),TEXT("驚き"),TEXT("集中"),TEXT("怒り"),TEXT("息切れ"),TEXT("会話")};
    if(!Row)return Tabs[Category];
    if(Row==8)return FString::Printf(TEXT("%+d°"),Turn);
    if(Row==9)return Portrait?TEXT("顔"):TEXT("全身");
    if(Row==10)return Emotions[Mood];
    if(Row>10)return {};
    if(Category)return Row==7?FString(TEXT("初期化 / お任せ")):FString::Printf(TEXT("%+d"),Face.Value[(Category-1)*6+Row-1]*10);
    if(Row==1)return FString::Printf(TEXT("%03d / %d"),Face.Model+1,FNRFaceShape::Models);
    if(Row==2||Row==3)return FString::Printf(TEXT("%d%%"),90+5*(Row==2?Height:Build));
    if(Row==4)return Skins[Skin];
    if(Row==5)return Hairs[Hair];
    if(Row==6)return Cloths[Cloth];
    return FString::Printf(TEXT("%d / 4"),Outfit+1);
}

ANRLookStage::ANRLookStage(){
    PrimaryActorTick.bCanEverTick=true;PrimaryActorTick.bTickEvenWhenPaused=true;
    PrimaryActorTick.TickGroup=TG_PostUpdateWork;
    Person=CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("StudioSubject"));
    SetRootComponent(Person);Person->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Person->SetCanEverAffectNavigation(false);Person->SetGenerateOverlapEvents(false);
    Person->SetVisibleInSceneCaptureOnly(true);Person->SetCastShadow(false);
    Lens=CreateDefaultSubobject<USceneCaptureComponent2D>(TEXT("StudioCamera"));Lens->SetupAttachment(Person);
    Lens->CaptureSource=ESceneCaptureSource::SCS_FinalColorLDR;
    Lens->PrimitiveRenderMode=ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;
    Lens->bCaptureEveryFrame=false;Lens->bCaptureOnMovement=false;Lens->bAlwaysPersistRenderingState=false;
    Lens->ShowFlags.SetFog(false);Lens->ShowFlags.SetAtmosphere(false);Lens->ShowFlags.SetMotionBlur(false);
    Lens->ShowFlags.SetBloom(false);Lens->ShowFlags.SetTemporalAA(false);Lens->ShowFlags.SetDynamicShadows(false);
    Lens->PostProcessSettings.bOverride_AutoExposureMethod=true;
    Lens->PostProcessSettings.AutoExposureMethod=AEM_Manual;
    Lens->PostProcessSettings.bOverride_AutoExposureApplyPhysicalCameraExposure=true;
    Lens->PostProcessSettings.AutoExposureApplyPhysicalCameraExposure=false;
    Lens->PostProcessSettings.bOverride_AutoExposureBias=true;
    Lens->PostProcessSettings.AutoExposureBias=0.f;
    Cyclorama=CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("StudioBackdrop"));
    Cyclorama->SetupAttachment(Person);
    Cyclorama->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Cyclorama->SetCanEverAffectNavigation(false);Cyclorama->SetGenerateOverlapEvents(false);
    Cyclorama->SetCastShadow(false);Cyclorama->SetVisibleInSceneCaptureOnly(true);
}
void ANRLookStage::Present(const FNRLook& Look){
    if(!Target){
        Target=NewObject<UTextureRenderTarget2D>(this);
        Target->ClearColor=FLinearColor(.014f,.023f,.042f,1.f);
        Target->InitCustomFormat(944,1180,PF_B8G8R8A8,false);
        CastSheet=NRGnm::Atlas();
        auto* Back=Cast<UMaterialInstanceDynamic>(NRGnm::StudioMaterial(Cyclorama,nullptr,0,false));
        if(Back){
            Back->SetScalarParameterValue(TEXT("StudioMode"),3.f);Cyclorama->SetMaterial(0,Back);
            Lens->ShowOnlyComponent(Cyclorama);
        }
        Lens->TextureTarget=Target;Lens->ShowOnlyComponent(Person);
        SetActorLocation(FVector(0.,0.,900000.));
    }
    bGeometryDirty|=!bPresented||Style.Height!=Look.Height||Style.Build!=Look.Build||Style.Skin!=Look.Skin||
        Style.Hair!=Look.Hair||Style.Cloth!=Look.Cloth||Style.Outfit!=Look.Outfit||Style.Mood!=Look.Mood||
        Style.Focus!=Look.Focus||Style.Portrait!=Look.Portrait||Style.Mode!=Look.Mode||
        Style.Drawing!=Look.Drawing||Style.Shell!=Look.Shell||Style.Face.Model!=Look.Face.Model||
        Style.Face.Genome!=Look.Face.Genome||FMemory::Memcmp(Style.Face.Value,Look.Face.Value,sizeof Style.Face.Value)!=0;
    if(LastMode!=Look.Mode){
        Body=FNRBodyInstance{};LastMode=Look.Mode;LastSource=nullptr;StudioSkin=nullptr;
        bPresented=false;
    }
    const bool Preload=!bPresented||Style.Face.Model!=Look.Face.Model;
    Style=Look;bPending=true;
    if(Preload)FNRBodyInstance::Prime(Style.Face.Model,true,true);
}
void ANRLookStage::Tick(float Delta){
    Super::Tick(Delta);
    const double Now=FPlatformTime::Seconds();
    if(!Target||Now<Next)return;
    if(!bPending&&(Style.Mood!=7||Style.Mode))return;
    Next=Now+.029;
    FNRBodySettings Params;
    Params.Face=Style.Face;Params.Studio=Params.Player=Params.Near=true;
    Params.Skin=Style.Skin;Params.Hair=Style.Hair;Params.Fabric=Style.Cloth;Params.Outfit=Style.Outfit;
    if(Style.Mood>0&&Style.Mood<7)Params.Emotion[Style.Mood-1]=.94f;
    if(Style.Mood==7)for(int I=0;I<3;I++)Params.Emotion[6+I]=.79f*FMath::Max(0.f,float(FMath::Sin(Now*13.+I*2.094)));
    const double H=.9+.05*Style.Height,W=.9+.05*Style.Build;
    FTransform P[15];
    auto Put=[&](int32 Joint,FVector At,FQuat Rot=FQuat::Identity){
        P[Joint]=FTransform(Rot,At*FVector(1.,W,H),Joint<2?FVector(W,W,H):FVector(1.,1.,H));
    };
    Put(0,{0,0,89});Put(1,{0,0,89});Put(2,{2.66,0,161});
    auto Bone=[&](int32 J,FVector A,FVector B,double Length){
        A*=FVector(1.,W,H);B*=FVector(1.,W,H);
        P[J]=FTransform(FRotationMatrix::MakeFromZX(B-A,FVector::ForwardVector).ToQuat(),A,FVector(1,1,(B-A).Size()/Length));
    };
    for(int32 I=0;I<2;I++){
        const int32 J=3+I*6;const double Side=I?1.:-1.;
        FVector Knee(2.,10.5*Side,48.),Foot(.5,11.5*Side,8.9);
        Bone(J,{0,8.83*Side,89},Knee,41);Bone(J+1,Knee,Foot,40);
        Put(J+2,Foot,FRotator(0,Side*7.,0).Quaternion());
        FVector A(-.63,20.45*Side,135.7),B(-2.4,25.*Side,106.),C(4.,26.4*Side,80.);
        Bone(J+3,A,B,30);Bone(J+4,B,C,27);Put(J+5,C,P[J+4].GetRotation());
    }
    const int32 Focus=Style.Portrait?1:Style.Focus;
    Params.Height=float(H)*(1.f+.01f*Style.Face.Genome.X[102]);Params.Width=float(W);
    bool ReadyNow=false;FVector Center=LastCenter;
    if(!bGeometryDirty&&(Style.Mood!=7||Style.Mode))ReadyNow=true;
    else if(!Style.Mode){
        ReadyNow=Body.Update(Person,P,Params,bPending?1.f:.055f);
        if(!Body.Bound||(!ReadyNow&&bPresented&&Body.Solve))return;
        if(Body.SourceMaterial.IsValid()&&(LastSource.Get()!=Body.SourceMaterial.Get()||!StudioSkin)){
            LastSource=Body.SourceMaterial.Get();
            StudioSkin=NRGnm::StudioMaterial(Person,Body.FullTexture?LastSource.Get():nullptr,0,false);
        }
        if(StudioSkin)Person->SetMaterial(0,StudioSkin);
        Center=Focus==1?Body.HeadCenter:Focus==2?Body.LeftPalm:Focus==3?Body.RightPalm:FVector(0.,0.,85.*Params.Height);
    }else{
        ReadyNow=NRGnm::Present(Person,Style.Face.Genome,Style.Mode==2,Style.Drawing,Style.Shell,Center,Focus,H,W);
        if(!ReadyNow)return;
    }
    bGeometryDirty=!ReadyNow;LastCenter=Center;
    const bool Close=Focus>0||Style.Mode==2;
    const double Width=(Style.Mode==2?34.:Focus==1?38.:Focus>=2?33.:165.*Params.Height)/Style.Zoom;
    Center.Z+=Style.Pan;
    const FRotator Orbit(Style.Pitch,Style.Turn,0);
    Lens->FOVAngle=Close?26.f:29.f;
    const double Tan=FMath::Tan(FMath::DegreesToRadians(.5*Lens->FOVAngle));
    const FVector Offset=Orbit.Vector()*(Width*.5/Tan);
    const auto Eye=Center+Offset;const auto Rot=(-Offset).Rotation();
    Lens->SetRelativeLocationAndRotation(Eye,Rot);
    const FVector Back=Eye+Rot.Vector()*1450.;
    const FVector Across=Rot.RotateVector(FVector(0.,Tan*1451.,0.));
    const FVector Up=Rot.RotateVector(FVector(0.,0.,Tan*1451.*1.25));
    TArray<FVector> Points={Back-Across+Up,Back+Across+Up,Back+Across-Up,Back-Across-Up};
    TArray<int32> Tris={0,1,2,0,2,3};
    TArray<FVector> Normals;Normals.Init(-Rot.Vector(),4);
    TArray<FVector2D> UV={{0,0},{1,0},{1,1},{0,1}};
    TArray<FColor> Col;Col.Init(FColor::White,4);
    TArray<FProcMeshTangent> Tangents;
    if(Cyclorama->GetNumSections())Cyclorama->UpdateMeshSection(0,Points,Normals,UV,Col,Tangents);
    else Cyclorama->CreateMeshSection(0,Points,Tris,Normals,UV,Col,Tangents,false);
    Lens->CaptureScene();bPresented=true;bPending=!ReadyNow;
}

// Short voiced vowel burst using three moving formants. No online service
// or audio files are required. Same voice index is used during gameplay.
void ANRLookStage::Speak(int32 Voice){
    if(Vocal)Vocal->Stop();
    Vocal=NRGnm::VoiceSample(this,Voice,true);
}