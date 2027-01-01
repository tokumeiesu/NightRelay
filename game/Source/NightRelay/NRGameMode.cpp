#include "NRGameMode.h"
#include "NREconomy.h"
#include "NRGameplayUI.h"
#include "NRBreakage.h"
#include "NRWeather.h"
#include "Engine/TextureRenderTarget2D.h"
#include "NRGameModeInternal.h"
using NRGameModeInternal::WorldDir;
#include "PhysicsEngine/BodySetup.h"
#include "NRAudio.h"
#include "HAL/PlatformMemory.h"
#include "NRLog.h"
#include "NRParkedFleet.h"
#include "NRTrafficLighting.h"
#include "UObject/UObjectIterator.h"
#include "NRRiverTerrain.h"
#include "NRBuildingWindowHandoff.h"
#include "NRCityPublishPolicy.h"
#include "Components/TextRenderComponent.h"
#include "Components/WidgetComponent.h"
#include "Components/ChildActorComponent.h"
#include "Components/BoxComponent.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Layout/SBox.h"
#include "NRCityAppend.h"
#include <string>
#include "UnrealClient.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Algo/AllOf.h"
#include "NRTerrainGrid.h"
#include <limits>
#include "NRFrontage.h"
#include "NRCharacter.h"
#include "NRHUDMath.h"
#include "NRTerrainAppearance.h"
#include "Misc/Base64.h"
#include "Misc/Compression.h"
#include "NRWaterStream.h"
#include "NRDashCanvas.h"
#include "NRWeaponGlyph.h"
#include "NRSessionStore.h"
#include "NRNetworkClient.h"
#include "NRCraftSite.h"
#include "NRTransportPawn.h"
#include "NRVehicleController.h"
#include "NRPlayerRoadPawn.h"
#include "NRObstruction.h"
#include "NRLODPolicy.h"
#include "NRStreamBudget.h"
#include "NRPrefetchPolicy.h"
#include "NRDriveStream.h"
#include "NRRoadQAPolicy.h"
#include "NRNearPhotoPolicy.h"
#include "NRObservationPolicy.h"
#include "NRSHA256.h"
#include "NRWarpDiagnosticIdentity.h"
#include "NRStreetPages.h"
#include "HAL/PlatformFileManager.h"
#include "GenericPlatform/GenericPlatformFile.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/CapsuleComponent.h"
#include "Misc/Guid.h"
#include "Misc/App.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include <cmath>
#include "NRMapProjection.h"
#include "NRRealityPolicy.h"
#include "NRMeasuredStreamPolicy.h"
#include "NRVehicleLookahead.h"
#include "NRTriangleSample.h"
#include "NRPhotoClip.h"
#include "NRLoadedMesh.h"
#if NR_WITH_MASS
#include "NRMassTrafficSubsystem.h"
#endif
#include "NRRoadPatch.h"
#include "NRRoadPaint.h"
#include "NRRoadCorridor.h"
#include "NRWaterMotion.h"
#if NR_WITH_CHAOS
#include "WheeledVehiclePawn.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#endif
#if NR_WITH_RDG
#include "NRRepairCompute.h"
#endif
#include "ProceduralMeshComponent.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/Texture2D.h"
#include "ImageUtils.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "Modules/ModuleManager.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpectatorPawn.h"
#include "GameFramework/DefaultPawn.h"
#if NR_WITH_CESIUM
#include "CollisionShape.h"
#include "CesiumGeoreference.h"
#include "Cesium3DTileset.h"
#include "CesiumCreditSystem.h"
#include "CesiumSampleHeightResult.h"
#include "CesiumWebMapServiceRasterOverlay.h"
#if __has_include("CesiumUrlTemplateRasterOverlay.h")
#include "CesiumUrlTemplateRasterOverlay.h"
#define NR_HAS_XYZ_OVERLAY 1
#else
#define NR_HAS_XYZ_OVERLAY 0
#endif
#endif
#include "Components/ActorComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/LightComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/SkyLight.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/PointLight.h"
#include "Components/PointLightComponent.h"
#include "Engine/ExponentialHeightFog.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "HAL/FileManager.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "Engine/Level.h"
#include "UObject/UObjectGlobals.h"
#include "CollisionQueryParams.h"
#include "Engine/Canvas.h"
#include "InputCoreTypes.h"
#include "CanvasItem.h"
#include "Async/Async.h"
#include "Async/ParallelFor.h"
#include "Engine/Engine.h"
#include "GameFramework/PlayerStart.h"
#include "HAL/PlatformMisc.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Engine/OverlapResult.h"
#include "CompGeom/PolygonTriangulation.h"
#include "NRRoadAdmission.h"
#include "NRWindowsMacroFence.h"
namespace {
#if NR_WITH_CESIUM
void ApplyMeasuredBudget(ACesium3DTileset* Actor,NRMeasuredStream::Role Role){
    const auto B=NRMeasuredStream::For(Role);Actor->MaximumSimultaneousTileLoads=B.loads;Actor->MaximumCachedBytes=B.bytes;Actor->MaximumScreenSpaceError=B.sse;Actor->PreloadAncestors=B.ancestors;Actor->PreloadSiblings=B.siblings;Actor->ForbidHoles=true;Actor->ShowCreditsOnScreen=true;
}
// Cesium 2.32's implicit credit loader can dereference an unavailable engine
// subsystem during native packaged startup. Use the real cooked credit BP,
// in the persistent level, before constructing any tileset. Never substitute
// a bare credit actor: its widget class is supplied by the Blueprint.
ACesiumCreditSystem* EnsureMeasuredCredits(UWorld* World){
    if(!IsValid(World)||!IsValid(World->PersistentLevel))return nullptr;
    const FName CreditTag(TEXT("DEFAULT_CREDITSYSTEM"));
    for(TActorIterator<ACesiumCreditSystem> It(World);It;++It){
        auto* Existing=*It;
        if(IsValid(Existing)&&Existing->GetLevel()==World->PersistentLevel&&Existing->ActorHasTag(CreditTag))return Existing;
    }
    UClass* CreditClass=LoadClass<ACesiumCreditSystem>(nullptr,TEXT("/CesiumForUnreal/CesiumCreditSystemBP.CesiumCreditSystemBP_C"));
    if(!IsValid(CreditClass)||!CreditClass->IsChildOf(ACesiumCreditSystem::StaticClass())){
        UE_LOG(LogTemp,Error,TEXT("NightRelay measured startup blocked: Cesium credit Blueprint missing from cooked content"));return nullptr;
    }
    FActorSpawnParameters Params;Params.OverrideLevel=World->PersistentLevel;Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto* Credits=World->SpawnActor<ACesiumCreditSystem>(CreditClass,FVector::ZeroVector,FRotator::ZeroRotator,Params);
    if(!IsValid(Credits)){UE_LOG(LogTemp,Error,TEXT("NightRelay measured startup blocked: Cesium credit actor could not be created"));return nullptr;}
    Credits->Tags.AddUnique(CreditTag);
    UE_LOG(LogTemp,Display,TEXT("NightRelay measured startup: explicit Cesium credit Blueprint ready"));return Credits;
}
// Configure all tilesets before OnConstruction can resolve defaults or load data.
ACesium3DTileset* BeginMeasuredTiles(UWorld* World,ACesiumGeoreference* Geo){
    if(!IsValid(Geo))return nullptr;
    auto* Credits=EnsureMeasuredCredits(World);if(!IsValid(Credits))return nullptr;
    auto* Actor=World->SpawnActorDeferred<ACesium3DTileset>(ACesium3DTileset::StaticClass(),FTransform::Identity,nullptr,nullptr,ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
    if(!IsValid(Actor))return nullptr;
    Actor->SetCreditSystem(TSoftObjectPtr<ACesiumCreditSystem>(Credits));
    Actor->SetGeoreference(TSoftObjectPtr<ACesiumGeoreference>(Geo));
    return Actor;
}
bool FinishMeasuredTiles(ACesium3DTileset* Actor){
    if(!IsValid(Actor))return false;
    Actor->FinishSpawning(FTransform::Identity);return IsValid(Actor);
}
#endif
struct FNRMeshData {
    TArray<FVector> V,N; TArray<int32> I; TArray<FVector2D> UV,Aux; TArray<FLinearColor> C; TArray<FProcMeshTangent> T;
    void Vertex(const FVector& P,const FVector& Normal,const FVector2D& Tex,const FLinearColor& Color,const FVector& Tangent){V.Add(P);N.Add(Normal);UV.Add(Tex);C.Add(Color);T.Add(FProcMeshTangent(Tangent,false));}
    void Append(FNRMeshData&& Other){
        const int32 Base=V.Num();
        if(Other.Aux.Num()==Other.V.Num()&&Other.V.Num()>0){
            if(Aux.Num()<Base)Aux.AddZeroed(Base-Aux.Num());
            Aux.Append(MoveTemp(Other.Aux));
        }else if(!Aux.IsEmpty())Aux.AddZeroed(Other.V.Num());
        V.Append(MoveTemp(Other.V));N.Append(MoveTemp(Other.N));UV.Append(MoveTemp(Other.UV));C.Append(MoveTemp(Other.C));T.Append(MoveTemp(Other.T));
        for(const int32 Index:Other.I)I.Add(Base+Index);
    }
    static void Pack(FNRMeshData&& Data,FProcMeshSection& Out,bool Collision){
        const int32 Count=Data.V.Num();
        if(Count==0||Data.I.IsEmpty()||Data.N.Num()!=Count||Data.UV.Num()!=Count||
           Data.C.Num()!=Count||Data.T.Num()!=Count)return;
        Out.bEnableCollision=Collision;
        Out.ProcVertexBuffer.SetNum(Count);
        for(int32 I=0;I<Count;++I){
            auto& P=Out.ProcVertexBuffer[I];
            P.Position=Data.V[I];P.Normal=Data.N[I];P.Tangent=Data.T[I];P.UV0=Data.UV[I];
            P.Color=Data.C[I].ToFColor(false);
            if(Data.Aux.IsValidIndex(I))P.UV1=Data.Aux[I];
            Out.SectionLocalBox+=P.Position;
        }
        Out.ProcIndexBuffer.Reserve(Data.I.Num());
        for(int32 I=2;I<Data.I.Num();I+=3){
            const uint32 A=Data.I[I-2],B=Data.I[I-1],C=Data.I[I];
            if(A>=uint32(Count)||B>=uint32(Count)||C>=uint32(Count)||A==B||A==C||B==C)continue;
            Out.ProcIndexBuffer.Append({A,B,C});
        }
        Data=FNRMeshData{};
    }
    void Section(UProceduralMeshComponent* Mesh,int32 Index,bool bCollision){
        if(!Aux.IsEmpty()&&Aux.Num()==V.Num()){
            const TArray<FVector2D> Empty;
            Mesh->CreateMeshSection_LinearColor(Index,V,I,N,UV,Aux,Empty,Empty,C,T,bCollision,false);
        }else Mesh->CreateMeshSection_LinearColor(Index,V,I,N,UV,C,T,bCollision);
    }
};
#include "NRSceneDetail.inl"
#include "NRHouseDetail.inl"
#include "NRBuildingOpenings.inl"
#include "NRCityArchitecture.inl"
UProceduralMeshComponent* MakeMesh(UWorld* W){auto* Owner=W->SpawnActor<AActor>();if(!Owner)return nullptr;auto* Mesh=NewObject<UProceduralMeshComponent>(Owner);Owner->SetRootComponent(Mesh);Owner->AddInstanceComponent(Mesh);Mesh->SetCollisionProfileName(TEXT("BlockAll"));Mesh->bUseAsyncCooking=false;Mesh->RegisterComponent();return Mesh;}
UMaterialInterface* NamedMaterial(const TCHAR* Name){FString P=FString::Printf(TEXT("/Game/NightRelayGenerated/%s.%s"),Name,Name);return LoadObject<UMaterialInterface>(nullptr,*P);}
UMaterialInterface* Surface(){return LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/NightRelayGenerated/M_Surface.M_Surface"));}
UMaterialInterface* Facade(){return LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/NightRelayGenerated/M_Facade.M_Facade"));}
UInstancedStaticMeshComponent* Instances(UWorld* W,UStaticMesh* Mesh,bool Collision){
    AActor* Owner=W->SpawnActor<AActor>();
    auto* C=NewObject<UInstancedStaticMeshComponent>(Owner); Owner->AddInstanceComponent(C);Owner->SetRootComponent(C); C->SetStaticMesh(Mesh); C->SetMobility(EComponentMobility::Movable); C->SetCollisionProfileName(Collision?FName(TEXT("BlockAll")):FName(TEXT("NoCollision"))); C->RegisterComponent();return C;
}
void Box(UInstancedStaticMeshComponent* C,FVector Pos,FVector Size,float Yaw=0){C->AddInstance(FTransform(FRotator(0,Yaw,0),Pos,Size/100.f));}
FString RegionalBuildingKey(const TArray<FVector2D>& Points,double Height,const FString& Provenance){
    if(Points.Num()<3||!FMath::IsFinite(Height))return {};
    FVector2D Lo(1.e12,1.e12),Hi(-1.e12,-1.e12);
    for(const auto& P:Points){if(P.ContainsNaN())return {};Lo.X=FMath::Min(Lo.X,P.X);Lo.Y=FMath::Min(Lo.Y,P.Y);Hi.X=FMath::Max(Hi.X,P.X);Hi.Y=FMath::Max(Hi.Y,P.Y);}
    FString Match=FString::Printf(TEXT("%s:%d:%d:%d:%d:%d"),*Provenance,FMath::RoundToInt(Lo.X/10.),FMath::RoundToInt(Lo.Y/10.),FMath::RoundToInt(Hi.X/10.),FMath::RoundToInt(Hi.Y/10.),FMath::RoundToInt(Height*100.));
    TArray<FIntPoint> Ring;for(const auto& P:Points)Ring.Add(FIntPoint(FMath::RoundToInt(P.X/10.),FMath::RoundToInt(P.Y/10.)));
    Ring.Sort([](const FIntPoint& A,const FIntPoint& B){return A.X!=B.X?A.X<B.X:A.Y<B.Y;});
    for(const auto& P:Ring)Match+=FString::Printf(TEXT(":%d,%d"),P.X,P.Y);return Match;
}
bool ReadMapName(const TSharedPtr<FJsonObject>& Row,bool Building,ANRGameMode::FMapName& Out){
    if(!Row.IsValid()||!Row->TryGetStringField(TEXT("name"),Out.Name)||Out.Name.Len()>120||!Row->TryGetStringField(TEXT("id"),Out.Id)||Out.Id.IsEmpty()||Out.Id.Len()>160||
       !Row->TryGetNumberField(TEXT("lat"),Out.Geo.X)||!Row->TryGetNumberField(TEXT("lon"),Out.Geo.Y)||!NRReality::ValidLocation(Out.Geo.X,Out.Geo.Y))return false;
    for(const TCHAR C:Out.Name)if(C<32||(C>=127&&C<=159)||(C>=0x202a&&C<=0x202e)||(C>=0x2066&&C<=0x2069))return false;
    Out.Name.TrimStartAndEndInline();Out.bBuilding=Building;
    FString Kind,Role;Row->TryGetStringField(TEXT("visitKind"),Kind);Row->TryGetStringField(TEXT("role"),Role);
    Out.bParking=!Building&&(Role==TEXT("parking")||Kind==TEXT("parking"));
    Out.bVisit=Out.bParking||(!Building&&(Kind==TEXT("sight")||Kind==TEXT("open-space")));
    return !Out.Name.IsEmpty();
}
bool GeoPair(const TSharedPtr<FJsonValue>& Value,FVector2D& Out) {
            const TArray<TSharedPtr<FJsonValue>>* PairValues=nullptr;
            double Lon=0.,Lat=0.;
            if(!Value.IsValid()||!Value->TryGetArray(PairValues)||!PairValues||PairValues->Num()!=2||
               !(*PairValues)[0]->TryGetNumber(Lon)||!(*PairValues)[1]->TryGetNumber(Lat)||
               !FMath::IsFinite(Lon)||!FMath::IsFinite(Lat))return false;
            Out=FVector2D(Lon,Lat);return true;
        }
bool Point(const TSharedPtr<FJsonValue>& Value,FVector2D& P){if(!Value.IsValid())return false;const TArray<TSharedPtr<FJsonValue>>* A=nullptr;if(!Value->TryGetArray(A)||A->Num()!=2)return false;double X,Y;if(!(*A)[0]->TryGetNumber(X)||!(*A)[1]->TryGetNumber(Y)||!FMath::IsFinite(X)||!FMath::IsFinite(Y)||FMath::Abs(X)>10000||FMath::Abs(Y)>10000)return false;P=FVector2D(-Y*100,X*100);return true;}
}
ANRGameMode::ANRGameMode(){DefaultPawnClass=ANRCharacter::StaticClass();HUDClass=ANRHUD::StaticClass();PlayerControllerClass=ANRVehicleController::StaticClass();PrimaryActorTick.bCanEverTick=true;}
void ANRGameMode::InitGame(const FString& MapName,const FString& Options,FString& ErrorMessage){
    Super::InitGame(MapName,Options,ErrorMessage);
    UWorld* W=GetWorld();if(!W)return;
    bool Interactive=!FApp::IsUnattended();
#if !UE_BUILD_SHIPPING
    Interactive|=FParse::Param(FCommandLine::Get(),TEXT("NRStartupMenuQA"))&&
        !FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_SAVE_DIR")).IsEmpty();
#endif
    bStartupProfileMenu=Interactive&&FApp::CanEverRender()&&!GIsEditor&&!IsRunningDedicatedServer()&&
        !UGameplayStatics::HasOption(Options,TEXT("NRPlay"));
    if(bStartupProfileMenu)return;
    bResumeProfile=UGameplayStatics::HasOption(Options,TEXT("NRPlay"));
#if !UE_BUILD_SHIPPING
    bResumeProfile|=FApp::IsUnattended()&&FParse::Param(FCommandLine::Get(),TEXT("NRProfileSaveQA"))&&
        !FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_SAVE_DIR")).IsEmpty()&&
        !FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_WORLD_DIR")).IsEmpty();
#endif
    UStaticMesh* Cube=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube"));if(!Cube){UE_LOG(LogTemp,Error,TEXT("NightRelay bootstrap cube missing"));return;}
    bEarthPreview=StartPreferredWorld();
    if(!bEarthPreview){bInitialRequest=BuildLocalRegion(FPaths::Combine(WorldDir(),TEXT("region.json")),true);if(bInitialRequest){NextRequest=FPlatformTime::Seconds()+3.;if(TerrainSource.Contains(TEXT("ETOPO"))||bTerrainCoverageStale||
            (TileWidth>1&&TerrainDatum==TEXT("mean-sea-level")&&TerrainSource.Contains(TEXT("Mapzen"))&&CenterLat>=24.&&CenterLat<=46.&&CenterLon>=123.&&CenterLon<=146.))bInitialRequest=false;}}
    if(!WorldModeNote.IsEmpty())UE_LOG(LogTemp,Display,TEXT("NightRelay world source: %s"),*WorldModeNote);
    W->SpawnActor<APlayerStart>(StartPosition,bEarthPreview?FRotator(-25,0,0):FRotator::ZeroRotator);
    Sun=W->SpawnActor<ADirectionalLight>();
    if(Sun){
        if(ULightComponent* SunLight=Sun->GetLightComponent()){
            SunLight->SetMobility(EComponentMobility::Movable);
            SunLight->SetIntensity(4.f);
            if(auto* Directional=Cast<UDirectionalLightComponent>(SunLight))Directional->SetAtmosphereSunLight(true);
        }
        Sun->SetActorRotation(FRotator(-(Hour-6.f)*15.f,35.f,0));
    }
    W->SpawnActor<ASkyAtmosphere>();
    StartCityLighting();
    UE_LOG(LogTemp,Display,TEXT("NightRelay bootstrap: %s"),bEarthPreview?TEXT("Cesium development preview"):bImported?TEXT("local region"):TEXT("temporary loading platform (not geographic data)"));
}
#include "NROpenVolume.inl"
#include "NROpenGround.inl"
#include "NRCityStudio.inl"
#include "NRTerrainImprint.inl"
#include "NRContour.inl"
#include "NRRoadPaintRuntime.inl"
#include "NRRoadRuntime.inl"
#include "NRTransportInput.inl"
#include "NRTransportSnapshots.inl"
#include "NRTransportRail.inl"
#include "NRCorridorEngine.inl"
#include "NRTransportTunnels.inl"
#include "NRTransportTerrain.inl"
#include "NRCityPublish.inl"
#include "NRRoadReplacement.inl"
#include "NRTransitCoach.inl"
namespace {
// Applied once, before both the driving and the rendering indices are built.
// This covers the first few frames of a legacy scene awaiting an offline upgrade.
void RepairLegacyCrossSection(FJsonObject& O){
    double Width=0.,Measured=0.,Lanes=0.;FString Class,Evidence;
    if(!O.TryGetNumberField(TEXT("width"),Width)||Width<1.||Width>30.||!FMath::IsFinite(Width)||
       !O.TryGetStringField(TEXT("class"),Class))return;
    O.TryGetStringField(TEXT("widthEvidence"),Evidence);
    if(Evidence==TEXT("survey"))return;
    const bool Fast=Class==TEXT("motorway")||Class==TEXT("trunk");
    const bool Street=Class==TEXT("residential")||Class==TEXT("unclassified")||Class==TEXT("minor");
    const double Main=Class==TEXT("motorway")?10.5:Class==TEXT("trunk")?9.0:Class==TEXT("primary")?7.5:
        Class==TEXT("secondary")?6.8:Class==TEXT("tertiary")?6.0:Street?4.8:Class==TEXT("living_street")?3.6:Class==TEXT("service")?3.4:0.;
    if(Main==0.)return;
    bool Ramp=false,Single=false;O.TryGetBoolField(TEXT("ramp"),Ramp);O.TryGetBoolField(TEXT("oneway"),Single);
    if(!O.TryGetNumberField(TEXT("deckLanes"),Lanes)&&!O.TryGetNumberField(TEXT("mappedLanes"),Lanes))O.TryGetNumberField(TEXT("lanes"),Lanes);
    if(!FMath::IsFinite(Lanes)||Lanes<1.||Lanes>9.||Lanes!=FMath::FloorToDouble(Lanes))Lanes=0.;
    const double MinimumLane=Fast?2.75:2.35;
    // Existing mapped widths stay exact unless this same cached row explicitly
    // proves that the mapped width cannot fit its lane count.
    if(Evidence==TEXT("mapped")&&(Lanes==0.||Width>=Lanes*MinimumLane))return;
    const double PerLane=Class==TEXT("motorway")?3.45:Class==TEXT("trunk")?3.30:
        Class==TEXT("primary")?3.12:Class==TEXT("secondary")?3.05:Class==TEXT("tertiary")?2.89:
        Class==TEXT("service")?2.6:2.65;
    const double Floor=Lanes>0.?FMath::Min(30.,Lanes*PerLane+(Fast?1.24:Class==TEXT("service")?.25:.62)):
        Ramp||Single?FMath::Min(Main,Fast?4.8:Class==TEXT("primary")?4.2:Class==TEXT("secondary")?4.0:3.8):Main;
    double NewWidth=FMath::Max(Width,Floor);
    if(O.TryGetNumberField(TEXT("mappedWidth"),Measured)&&Measured>=(Fast?3.1:2.2)&&Measured<=30.&&Measured>=Lanes*(Fast?2.75:2.35))NewWidth=Measured;
    if(FMath::Abs(NewWidth-Width)>.02){
        O.SetNumberField(TEXT("width"),NewWidth);
        // Old join vectors refer to the old half-width. Scale the miter, retaining the bevel angle.
        for(const TCHAR* Key:{TEXT("joinA"),TEXT("joinB")}){
            const TArray<TSharedPtr<FJsonValue>>* Pair=nullptr;double X,Y;
            if(!O.TryGetArrayField(Key,Pair)||!Pair||Pair->Num()!=2||!(*Pair)[0]->TryGetNumber(X)||!(*Pair)[1]->TryGetNumber(Y))continue;
            O.SetArrayField(Key,{MakeShared<FJsonValueNumber>(X*NewWidth/Width),MakeShared<FJsonValueNumber>(Y*NewWidth/Width)});
        }
    }
}
std::map<std::string,NRRoadEvidence::Row> RoadGeometryEvidence(const FJsonObject& Root){
    std::map<std::string,NRRoadEvidence::Row> Rows;
    const TArray<TSharedPtr<FJsonValue>>* Roads=nullptr;
    if(!Root.TryGetArrayField(TEXT("roads"),Roads)||!Roads)return Rows;
    TSet<FString> Ambiguous;
    for(const auto& V:*Roads){
        const TSharedPtr<FJsonObject>* O=nullptr;
        if(!V.IsValid()||!V->TryGetObject(O)||!O||!O->IsValid())continue;
        const auto& J=**O;
        NRRoadEvidence::Row R;
        FString Proof,Kind;
        J.TryGetStringField(TEXT("widthEvidence"),Proof);
        if(!J.TryGetStringField(TEXT("class"),Kind)||Kind.IsEmpty()||Kind.Len()>32)continue;
        double W=0.,L=0.;
        if(Proof==TEXT("survey")&&J.TryGetNumberField(TEXT("width"),W)&&NRRoadEvidence::WidthKnown(W)){
            R.Width=W;R.WidthQuality=2;
        }else if(Proof==TEXT("mapped")&&J.TryGetNumberField(TEXT("mappedWidth"),W)&&W>=2.2&&NRRoadEvidence::WidthKnown(W)){
            R.Width=W;R.WidthQuality=1;
        }
        if((J.TryGetNumberField(TEXT("deckLanes"),L)||J.TryGetNumberField(TEXT("mappedLanes"),L))&&
           L>=1&&L<=9&&L==FMath::FloorToDouble(L))R.Lanes=int(L);
        bool bOneWay=false;
        if(R.Lanes>0&&J.TryGetBoolField(TEXT("oneway"),bOneWay))R.Direction=bOneWay?1:-1;
        FString TunnelSource;
        bool IsTube=false;
        R.MappedTunnel=J.TryGetBoolField(TEXT("tunnel"),IsTube)&&IsTube&&
            J.TryGetStringField(TEXT("tunnelEvidence"),TunnelSource)&&TunnelSource==TEXT("mapped-tunnel-flag");
        if(!R.WidthQuality&&!R.Lanes&&!R.MappedTunnel)continue;
        const auto Endpoint=[&](const TCHAR* Name,FIntPoint& P){
            const TArray<TSharedPtr<FJsonValue>>* A=nullptr;double X=0.,Y=0.;
            if(!J.TryGetArrayField(Name,A)||!A||A->Num()!=2||!(*A)[0]->TryGetNumber(X)||!(*A)[1]->TryGetNumber(Y)||
               !FMath::IsFinite(X)||!FMath::IsFinite(Y)||FMath::Abs(X)>100000||FMath::Abs(Y)>100000)return false;
            P=FIntPoint(FMath::RoundToInt32(X*10.),FMath::RoundToInt32(Y*10.));return true;
        };
        FIntPoint A,B;
        if(!Endpoint(TEXT("a"),A)||!Endpoint(TEXT("b"),B)||A==B)continue;
        if(A.X>B.X||(A.X==B.X&&A.Y>B.Y))Swap(A,B);
        bool Bridge=false,Tunnel=false;double Level=0.;
        J.TryGetBoolField(TEXT("bridge"),Bridge);J.TryGetBoolField(TEXT("tunnel"),Tunnel);
        J.TryGetNumberField(TEXT("level"),Level);
        if(!FMath::IsFinite(Level)||FMath::Abs(Level)>8.)continue;
        const FString Key=FString::Printf(TEXT("%d:%d:%d:%d:%s:%d:%d:%d"),A.X,A.Y,B.X,B.Y,*Kind,
            int(Bridge),int(Tunnel),FMath::RoundToInt(Level));
        if(Ambiguous.Contains(Key))continue;
        const auto [It,bInserted]=Rows.emplace(TCHAR_TO_UTF8(*Key),R);
        if(!bInserted&&(NRRoadEvidence::Drops(It->second,R)||NRRoadEvidence::Drops(R,It->second)||
            NRRoadEvidence::Changes(It->second,R)||NRRoadEvidence::Changes(R,It->second))){
            Rows.erase(It);Ambiguous.Add(Key);
        }
    }
    return Rows;
}
void NormalizeLegacyDeckRows(FJsonObject& Root){
    if(Root.HasField(TEXT("measuredLocalGeo")))return;
    const TArray<TSharedPtr<FJsonValue>>* Rows=nullptr;
    if(!Root.TryGetArrayField(TEXT("roads"),Rows)||!Rows)return;
    if(!Root.HasField(TEXT("tunnelProfiles")))NRTransportTunnel::RestoreAutomaticGroups(*Rows);
    int32 Grounded=0;
    for(const auto& V:*Rows){
        const TSharedPtr<FJsonObject>* Ptr=nullptr;
        if(!V.IsValid()||!V->TryGetObject(Ptr)||!Ptr||!Ptr->IsValid())continue;
        auto& O=**Ptr;
        FString Kind,Proof,Approach,Rise;
        bool Bridge=false,Tunnel=false;
        O.TryGetStringField(TEXT("structure"),Kind);O.TryGetBoolField(TEXT("bridge"),Bridge);O.TryGetBoolField(TEXT("tunnel"),Tunnel);
        if(Tunnel||Kind==TEXT("tunnel"))continue;
        if(Kind!=TEXT("footbridge"))RepairLegacyCrossSection(O);
        if(!Bridge&&Kind!=TEXT("bridge")&&Kind!=TEXT("footbridge"))continue;
        O.TryGetStringField(TEXT("bridgeEvidence"),Proof);O.TryGetStringField(TEXT("approachEvidence"),Approach);
        O.TryGetStringField(TEXT("riseEvidence"),Rise);
        if(Proof==TEXT("mapped-bridge-flag")||Proof==TEXT("osm-bridge-alignment")||
           Proof==TEXT("layer-with-lower-crossing")||Approach==TEXT("bounded-gap-between-decks")||
           Approach==TEXT("continuous-approach-to-mapped-crossing")||
           Approach==TEXT("mapped-ramp-to-verified-bridge")||Rise==TEXT("surveyed-deck-profile"))continue;
        O.SetBoolField(TEXT("bridge"),false);O.SetNumberField(TEXT("level"),0.);
        for(const TCHAR* Key:{TEXT("structure"),TEXT("pier"),TEXT("riseA"),TEXT("riseB"),TEXT("riseEvidence"),
             TEXT("portalA"),TEXT("portalB"),TEXT("gore"),TEXT("deckLanes"),TEXT("approachEvidence")})O.RemoveField(Key);
        ++Grounded;
    }
    if(Grounded)UE_LOG(LogTemp,Display,TEXT("NightRelay unverified bridge rows kept at grade | %d"),Grounded);
    NRTransportInput::Canonicalize(Root, *Rows);
}
}
bool ANRGameMode::LoadRegion(UInstancedStaticMeshComponent* Roads,UInstancedStaticMeshComponent* Buildings,const FString& File,TSharedPtr<FJsonObject> Prepared){
    FString Dir=FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_WORLD_DIR"));if(Dir.IsEmpty())Dir=FPaths::Combine(FPaths::ProjectSavedDir(),TEXT("World"));
    TSharedPtr<FJsonObject> Root=Prepared;if(!Root.IsValid()){FString Text;const int64 Size=IFileManager::Get().FileSize(*File);if(Size<1||Size>32*1024*1024||!FFileHelper::LoadFileToString(Text,*File)||!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),Root)||!Root.IsValid())return false;} double Schema;if(!Root->TryGetNumberField(TEXT("schema"),Schema)||Schema!=1)return false;bool UsesNC=false;Root->TryGetBoolField(TEXT("usesNoncommercial"),UsesNC);if(UsesNC&&FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_NONCOMMERCIAL"))==TEXT("0"))return false;
    double SourceLat=0,SourceLon=0;if(Root->TryGetNumberField(TEXT("lat"),SourceLat)&&Root->TryGetNumberField(TEXT("lon"),SourceLon)&&FMath::IsFinite(SourceLat)&&FMath::IsFinite(SourceLon)&&FMath::Abs(SourceLat)<=84.99&&SourceLon>=-180&&SourceLon<180){CenterLat=SourceLat;CenterLon=SourceLon;}
    if(!LoadTerrain(Root))return false;Root->TryGetStringField(TEXT("source"),VectorSource);
    LoadedRoadGeometryEvidence=RoadGeometryEvidence(*Root);
    NormalizeLegacyDeckRows(*Root);
    double SceneDetailGeneration=0.;Root->TryGetNumberField(TEXT("sceneDetailGeneration"),SceneDetailGeneration);
    bSceneCacheUpgradeNeeded=SceneDetailGeneration<5.&&!Root->HasField(TEXT("measuredLocalGeo"));
    if(SceneDetailGeneration>=1.)UE_LOG(LogTemp,Display,TEXT("NightRelay scene cache generation %.0f loaded"),SceneDetailGeneration);
    const TSharedPtr<FJsonObject>* Tile=nullptr;double X=0,Y=0;
    if(Root->TryGetObjectField(TEXT("tile"),Tile)&&Tile&&(*Tile)->TryGetNumberField(TEXT("x"),X)&&(*Tile)->TryGetNumberField(TEXT("y"),Y)){CenterX=int32(X);CenterY=int32(Y);}
    // Start only after LoadTerrain has validated the lattice and the new window has its actual geographic centre.
    if(!bTunnelLocalGeo)PrimeWarpPhotoFromTerrain();

    const TSharedPtr<FJsonObject>* T=nullptr;bTerrainCoverageStale=false;if(Root->TryGetObjectField(TEXT("terrain"),T)&&T){
        (*T)->TryGetStringField(TEXT("source"),TerrainSource);
        const TSharedPtr<FJsonObject>* Coverage=nullptr;double Version=0,Changed=0,Unconfirmed=0;
        const bool Checked=(*T)->TryGetObjectField(TEXT("coverage"),Coverage)&&Coverage&&Coverage->IsValid()&&(*Coverage)->TryGetNumberField(TEXT("version"),Version)&&Version==1;
        bTerrainCoverageStale=!Checked&&(TerrainSource.Contains(TEXT("Mapzen"))||TerrainSource.Contains(TEXT("Mapterhorn")));
        const TSharedPtr<FJsonObject>* Refined=nullptr;double LocalMeasured=0.,LocalChanged=0.;
        if((*T)->TryGetObjectField(TEXT("localRefinement"),Refined)&&Refined&&Refined->IsValid()&&
            (*Refined)->TryGetNumberField(TEXT("changed"),LocalChanged)&&(*Refined)->TryGetNumberField(TEXT("measured"),LocalMeasured))
            UE_LOG(LogTemp,Display,TEXT("NightRelay terrain local survey: %.0f changed vertices / %.0f direct ground elevations"),LocalChanged,LocalMeasured);
        if(Checked){(*Coverage)->TryGetNumberField(TEXT("changed"),Changed);(*Coverage)->TryGetNumberField(TEXT("unconfirmed"),Unconfirmed);if(Changed||Unconfirmed)UE_LOG(LogTemp,Display,TEXT("NightRelay terrain coverage: %.0f local pits corroborated by source and parent DEM, %.0f not modified"),Changed,Unconfirmed);}
    }
    const TArray<TSharedPtr<FJsonValue>>* List=nullptr;
    // Source heights protect collision; calibrated images own building appearance.
    // Bridge grades are inferred only on mapped links. Keep their physics across building updates.
    QueueObjects(Root);
    // Work from the same normalised spans, tile coordinates and portal masks as the mesh builder.
    BuildLocalRoadGrade(Root);
    Viaducts.Dirty=true;
    PrepareViaducts();
    IndexClearanceDecks(Root);
    StartPosition.Z=GroundHeight(0,0)+250.;
    if(HasTerrain()) StreamTerrain(FVector2D(StartPosition.X,StartPosition.Y),true);
    RuntimeStatus=TEXT("Terrain ready | imagery and source geometry streaming");
#if !UE_BUILD_SHIPPING
    if(FApp::IsUnattended()&&VectorSource==TEXT("NIGHT RELAY SYNTHETIC TUNNEL QA")&&FPlatformMisc::GetEnvironmentVariable(TEXT("NR_TUNNEL_QA"))==TEXT("1"))RunTunnelDriveQA();
    if(FApp::IsUnattended()&&bTunnelLocalGeo&&FPlatformMisc::GetEnvironmentVariable(TEXT("NR_REAL_TUNNEL_QA"))==TEXT("1"))RunRegisteredTunnelQA(Root);
#endif
    return HasTerrain();
}
namespace {
bool IndexableNearBuilding(const TSharedPtr<FJsonObject>& Object) {
    FString HeightSource, Footprint;
    Object->TryGetStringField(TEXT("heightProvenance"),HeightSource);
    Object->TryGetStringField(TEXT("cityFootprintEvidence"),Footprint);
    return HeightSource==TEXT("overture:height")||HeightSource==TEXT("plateau:measuredHeight")||
        HeightSource==TEXT("gba:height")||HeightSource==TEXT("open:source-height")||Footprint==TEXT("open-geodata-outline-v1")||Footprint==TEXT("overture-licensed-outline-v1")||
        Footprint==TEXT("openfreemap-odbl-outline-v1");
}
}
void ANRGameMode::QueueObjects(const TSharedPtr<FJsonObject>& Root){
    // Old app-generated Overture-only windows predate the row marker. Recover
    // their actual outlines on read even in offline mode. Never accept mixed,
    // unnamed, satellite-only, measured or inferred sources by substring.
    FString Credit,Mode;double Schema=0.;
    const TSharedPtr<FJsonObject>* CityRules=nullptr;
    const FString OvertureCredit=TEXT("OpenStreetMap contributors / Overture Maps Foundation (ODbL); https://docs.overturemaps.org/attribution/");
    const bool LegacyOverture=Root->TryGetNumberField(TEXT("schema"),Schema)&&Schema==1.&&
        Root->TryGetStringField(TEXT("source"),Credit)&&(Credit==OvertureCredit||Credit==TEXT("Mapzen / AWS Terrain Tiles (Terrarium) | ")+OvertureCredit)&&
        Root->TryGetObjectField(TEXT("cityRules"),CityRules)&&CityRules&&CityRules->IsValid()&&
        (*CityRules)->TryGetStringField(TEXT("mode"),Mode)&&Mode==TEXT("source-only");
    const FString VectorCredit=TEXT("OpenFreeMap / OpenMapTiles / OpenStreetMap (ODbL)");
    const FString MapzenCredit=TEXT("Mapzen / AWS Terrain Tiles; source credits: https://github.com/tilezen/joerd/blob/master/docs/attribution.md | same tile road fallback: ");
    const bool bKnownLegacyVector=Root->TryGetNumberField(TEXT("schema"),Schema)&&Schema==1.&&
        Root->TryGetStringField(TEXT("source"),Credit)&&(Credit==VectorCredit||Credit==MapzenCredit+VectorCredit)&&
        !Root->HasField(TEXT("measuredLocalGeo"));
    int32 CanonicalLegacyOutlines=0,RestoredVectorOutlines=0;
    auto RestoreVector=[&](const TSharedPtr<FJsonObject>& Row,const TArray<TSharedPtr<FJsonValue>>& Ring) {
        FString Evidence;
        const bool Tagged=Row->TryGetStringField(TEXT("cityFootprintEvidence"),Evidence)&&Evidence==TEXT("openfreemap-odbl-outline-v1");
        if((!Tagged&&(!bKnownLegacyVector||Row->HasField(TEXT("cityFootprintEvidence"))||Row->HasField(TEXT("id"))))||
           Row->HasField(TEXT("heightProvenance"))||Row->HasField(TEXT("observedHeight"))||Ring.Num()>129)return;
        double H=0.,Base=0.,Floor=0.;
        if(!Row->TryGetNumberField(TEXT("height"),H)||!FMath::IsFinite(H)||H<3.||H>300.)return;
        if((Row->TryGetNumberField(TEXT("minHeight"),Base)&&Base!=0.)||
           (Row->TryGetNumberField(TEXT("minFloor"),Floor)&&Floor!=0.))return;
        const TArray<TSharedPtr<FJsonValue>>* Existing=nullptr;
        if(Row->TryGetArrayField(TEXT("triangles"),Existing)&&Existing&&Existing->Num()==3*(Ring.Num()-2)){
            Row->SetStringField(TEXT("cityFootprintEvidence"),TEXT("openfreemap-odbl-outline-v1"));++RestoredVectorOutlines;return;
        }
        TArray<FVector2D> Points;TArray<TSharedPtr<FJsonValue>> Clean;
        for(const auto& V:Ring){FVector2D P;if(!Point(V,P))return;
            if(Points.IsEmpty()||!P.Equals(Points.Last(),.001)){Points.Add(P);Clean.Add(V);}}
        if(Points.Num()>1&&Points[0].Equals(Points.Last(),.001)){Points.Pop();Clean.Pop();}
        if(Points.Num()<3||Points.Num()>128)return;
        const FVector2D Origin=Points[0];
        auto Cross=[](const FVector2D& A,const FVector2D& B,const FVector2D& C){return FVector2D::CrossProduct(B-A,C-A);};
        double Area=0.;
        for(int32 I=0;I<Points.Num();++I){
            const int32 Next=(I+1)%Points.Num();
            const auto A=Points[I],B=Points[Next];Area+=Cross(Origin,A,B);
            for(int32 J=I+1;J<Points.Num();++J){
                const int32 After=(J+1)%Points.Num();if(J==Next||After==I)continue;
                const auto C=Points[J],D=Points[After];
                if(FMath::Max(FMath::Min(A.X,B.X),FMath::Min(C.X,D.X))>FMath::Min(FMath::Max(A.X,B.X),FMath::Max(C.X,D.X))+.001||
                   FMath::Max(FMath::Min(A.Y,B.Y),FMath::Min(C.Y,D.Y))>FMath::Min(FMath::Max(A.Y,B.Y),FMath::Max(C.Y,D.Y))+.001)continue;
                auto Sign=[](double V){return V>.001?1:V<-.001?-1:0;};
                if(Sign(Cross(A,B,C))*Sign(Cross(A,B,D))<=0&&Sign(Cross(C,D,A))*Sign(Cross(C,D,B))<=0)return;
            }
        }
        if(FMath::Abs(Area)<100.)return;
        TArray<UE::Geometry::FIndex3i> Mesh;
        PolygonTriangulation::TriangulateSimplePolygon(Points,Mesh,false);
        if(Mesh.Num()!=Points.Num()-2)return;
        TArray<TSharedPtr<FJsonValue>> Tid;
        double Covered=0.;
        for(const auto& T:Mesh){
            if(!Points.IsValidIndex(T.A)||!Points.IsValidIndex(T.B)||!Points.IsValidIndex(T.C))return;
            const double A=FMath::Abs(Cross(Points[T.A],Points[T.B],Points[T.C]));if(A<.001)return;
            Covered+=A;for(int32 Id:{T.A,T.B,T.C})Tid.Add(MakeShared<FJsonValueNumber>(Id));
        }
        if(FMath::Abs(Covered-FMath::Abs(Area))>FMath::Max(1.,FMath::Abs(Area)*.00001))return;
        Row->SetArrayField(TEXT("ring"),MoveTemp(Clean));Row->SetArrayField(TEXT("triangles"),MoveTemp(Tid));
        Row->SetStringField(TEXT("cityFootprintEvidence"),TEXT("openfreemap-odbl-outline-v1"));++RestoredVectorOutlines;
    };
    ResetDeckWindow();ObjectTiles.Empty();++MapNameEpoch;BuildingMapNames.Reset();const TArray<TSharedPtr<FJsonValue>>* List=nullptr;
    auto Section=[&](FVector2D P){double Span=RegionSize*100/TileWidth;int32 X=FMath::Clamp(int32(std::floor(P.Y/Span+TileWidth*.5)),0,TileWidth-1),Y=FMath::Clamp(int32(std::floor(-P.X/Span+TileWidth*.5)),0,TileWidth-1);return Y*TileWidth+X;};
    if(Root->TryGetArrayField(TEXT("roads"),List))for(const auto& V:*List){const TSharedPtr<FJsonObject>* O=nullptr;if(!V->TryGetObject(O)||!O||!O->IsValid())continue;const auto* A=(*O)->Values.Find(TEXT("a"));const auto* B=(*O)->Values.Find(TEXT("b"));FVector2D P,Q;if(A&&B&&Point(*A,P)&&Point(*B,Q)){double S=0;int32 Index=(*O)->TryGetNumberField(TEXT("tileSection"),S)&&FMath::IsFinite(S)&&S>=0&&S<TileWidth*TileWidth&&S==int32(S)?int32(S):Section((P+Q)*.5);auto& RoadsTile=ObjectTiles.FindOrAdd(Index);RoadsTile.DeckOwnerSection=Index;RoadsTile.Roads.Add(V);}}
    auto LoadCorridorPolys=[&](const TCHAR* Field,bool bFoot,TArray<NRCorridorGraph::FPolyline>& Out){
        const TArray<TSharedPtr<FJsonValue>>* Arr=nullptr;
        if(!Root->TryGetArrayField(Field,Arr)||!Arr)return;
        for(const auto& Item:*Arr){
            const TSharedPtr<FJsonObject>* Obj=nullptr;const TArray<TSharedPtr<FJsonValue>>* Pts=nullptr;
            if(!Item.IsValid()||!Item->TryGetObject(Obj)||!Obj||!Obj->IsValid()||!(*Obj)->TryGetArrayField(TEXT("pts"),Pts)||!Pts||Pts->Num()<2)continue;
            NRCorridorGraph::FPolyline Poly;Poly.bFoot=bFoot;Poly.Pts.Reserve(Pts->Num());
            FVector2D P;
            for(const auto& QV:*Pts)if(Point(QV,P))Poly.Pts.Add(P);
            if(Poly.Pts.Num()>=2)Out.Add(MoveTemp(Poly));
        }
    };
    LoadCorridorPolys(TEXT("trams"),false,CorridorGraph.LoadedTrams);
    LoadCorridorPolys(TEXT("footways"),true,CorridorGraph.LoadedFootways);
#if !UE_BUILD_SHIPPING
    const bool bAudit=FApp::IsUnattended()&&FPlatformMisc::GetEnvironmentVariable(TEXT("NR_CITY_PUBLISH_TRACE"))==TEXT("1");
    const bool bSinglePass=!(bAudit&&FParse::Param(FCommandLine::Get(),TEXT("NRCityIngestReference")));
    const double IndexStart=bAudit?FPlatformTime::Seconds():0.;
#else
    constexpr bool bSinglePass=true;
#endif
    if(Root->TryGetArrayField(TEXT("buildings"),List))for(const auto& V:*List){const TSharedPtr<FJsonObject>* O=nullptr;const TArray<TSharedPtr<FJsonValue>>* Ring=nullptr;if(!V->TryGetObject(O)||!O||!O->IsValid()||!(*O)->TryGetArrayField(TEXT("ring"),Ring)||Ring->Num()<3||Ring->Num()>2000)continue;
        if(LegacyOverture&&Ring->Num()<=256&&!(*O)->HasField(TEXT("cityFootprintEvidence"))&&
           !(*O)->HasField(TEXT("heightProvenance"))&&!(*O)->HasField(TEXT("observedHeight"))){
            FString StableId;FGuid Uuid;double Offset=0.,MinLevel=0.;
            (*O)->TryGetNumberField(TEXT("minHeight"),Offset);(*O)->TryGetNumberField(TEXT("minFloor"),MinLevel);
            if(Offset<=0.&&MinLevel<=0.&&(*O)->TryGetStringField(TEXT("id"),StableId)&&
               FGuid::ParseExact(StableId,EGuidFormats::DigitsWithHyphens,Uuid)&&Uuid.IsValid()){
                (*O)->SetStringField(TEXT("cityFootprintEvidence"),TEXT("overture-licensed-outline-v1"));
                ++CanonicalLegacyOutlines;
            }
        }
        RestoreVector(*O,*Ring);
        (*O)->TryGetArrayField(TEXT("ring"),Ring);
        double S=0.;
        const bool bKnownSection=(*O)->TryGetNumberField(TEXT("tileSection"),S)&&FMath::IsFinite(S)&&
            S>=0&&S<TileWidth*TileWidth&&S==int32(S);
        FVector2D First(0.,0.);
        bool bFirst=false;
        int32 Id=INDEX_NONE;
        if(bKnownSection){Id=int32(S);if(bSinglePass)bFirst=Point((*Ring)[0],First);}
        else{
            FVector2D Sum(0.,0.);int32 N=0;bool bValid=true;
            for(const auto& P:*Ring){
                FVector2D Q;if(!Point(P,Q)){bValid=false;break;}
                if(N++==0){First=Q;bFirst=true;}Sum+=Q;
            }
            if(!bValid)continue;
            Id=Section(Sum/Ring->Num());
        }
        auto& Tile=ObjectTiles.FindOrAdd(Id);
        const int32 RowIndex=Tile.Buildings.Add(V);
        if(bSinglePass){
            if(bFirst&&IndexableNearBuilding(*O)){
                constexpr double Cell=8000.;
                const FIntPoint Bin(FMath::FloorToInt(First.X/Cell),FMath::FloorToInt(First.Y/Cell));
                Tile.NearBuildingCells.FindOrAdd(Bin).Add({RowIndex,FVector2f(First)});
            }
            Tile.IndexedBuildingRows=Tile.Buildings.Num();
            const TSharedPtr<FJsonObject>* Label=nullptr;FMapName Item;
            if((*O)->TryGetObjectField(TEXT("mapLabel"),Label)&&Label&&ReadMapName(*Label,true,Item)){
                auto& Names=BuildingMapNames.FindOrAdd(Id);if(Names.Num()<512)Names.Add(MoveTemp(Item));
            }
        }
    }
    if(RestoredVectorOutlines>0)UE_LOG(LogTemp,Display,TEXT("NightRelay resolved %d mapped OpenFreeMap footprints | provisional heights | original imagery unchanged"),RestoredVectorOutlines);
    if(CanonicalLegacyOutlines>0)UE_LOG(LogTemp,Display,TEXT("NightRelay restored %d source-only legacy Overture outlines (provisional; on-read, no disk migration)"),CanonicalLegacyOutlines);
    if(!OpenVolumes)OpenVolumes=MakeShared<FOpenVolumes>();
    OpenVolumes->ReadAssets(*this,*Root);
    const TSharedPtr<FJsonObject>* OpenWindow=nullptr;
    const TArray<TSharedPtr<FJsonValue>>* OpenTiles=nullptr;
    if(Root->TryGetObjectField(TEXT("window"),OpenWindow)&&OpenWindow&&OpenWindow->IsValid()&&
        (*OpenWindow)->TryGetArrayField(TEXT("tiles"),OpenTiles)&&OpenTiles&&OpenTiles->Num()<=25){
        for(const auto& Value:*OpenTiles){
            const TSharedPtr<FJsonObject>* Row=nullptr;double IX=0.,IY=0.;FString Stamp;
            if(!Value.IsValid()||!Value->TryGetObject(Row)||!Row||!Row->IsValid()||
               !(*Row)->TryGetStringField(TEXT("openRevision"),Stamp)||Stamp.Len()!=24||
               !(*Row)->TryGetNumberField(TEXT("ix"),IX)||!(*Row)->TryGetNumberField(TEXT("iy"),IY)||
               !FMath::IsFinite(IX)||!FMath::IsFinite(IY)||IX<0.||IY<0.||IX>=TileWidth||IY>=TileWidth)continue;
            auto& SectionState=ObjectTiles.FindOrAdd(int32(IY)*TileWidth+int32(IX));
            SectionState.OpenSurveyId=Stamp;
            OpenVolumes->ReadLayers(**Row,int32(IY)*TileWidth+int32(IX));
            const int32 SX=(CenterX+int32(IX)-TileWidth/2+16384)%16384,SY=CenterY+int32(IY)-TileWidth/2;
            OpenVolumes->ReadStructures(*this,int32(IY)*TileWidth+int32(IX),SX,SY);
            (*Row)->TryGetStringField(TEXT("openCity"),SectionState.OpenCityId);
            (*Row)->TryGetStringField(TEXT("openRoad"),SectionState.OpenRoadId);
        }
    }
    // Cached startup vectors also carry exact polygon labels when available.
    if(!bSinglePass){
    for(auto& Pair:ObjectTiles)IndexNearBuildings(Pair.Value);
    for(const auto& Pair:ObjectTiles)for(const auto& Value:Pair.Value.Buildings){
        const TSharedPtr<FJsonObject>* Row=nullptr,* Label=nullptr;FMapName Item;
        if(!Value.IsValid()||!Value->TryGetObject(Row)||!Row||!Row->IsValid()||
           !(*Row)->TryGetObjectField(TEXT("mapLabel"),Label)||!Label||!ReadMapName(*Label,true,Item))continue;
        auto& Names=BuildingMapNames.FindOrAdd(Pair.Key);if(Names.Num()<512)Names.Add(MoveTemp(Item));
    }
    }
#if !UE_BUILD_SHIPPING
    if(bAudit){
        int32 Rows=0,Indexed=0,Labels=0;
        for(const auto& Tile:ObjectTiles){Rows+=Tile.Value.Buildings.Num();for(const auto& Bin:Tile.Value.NearBuildingCells)Indexed+=Bin.Value.Num();}
        for(const auto& Pair:BuildingMapNames)Labels+=Pair.Value.Num();
        UE_LOG(LogTemp,Display,TEXT("NightRelay city ingest | single %d | rows %d indexed %d labels %d | %.3f ms"),
            int32(bSinglePass),Rows,Indexed,Labels,(FPlatformTime::Seconds()-IndexStart)*1000.);
    }
#endif


}
void ANRGameMode::ReleaseObjects(int32 Section,bool bKeepRoads){if(auto* T=ObjectTiles.Find(Section)){
    if(!bKeepRoads&&T->Replacement){
        T->Replacement->Discard();T->Roads=MoveTemp(T->Replacement->Incoming);T->Replacement.Reset();
    }
    if(!bKeepRoads&&!T->RoadVisuals.IsEmpty()){++PavingGeneration;PavingPublishedAt=FPlatformTime::Seconds();}for(auto& A:T->Actors)if(A.IsValid())A->Destroy();T->Actors.Empty();if(!bKeepRoads){for(auto& M:T->RoadVisuals)if(M.IsValid())M->GetOwner()->Destroy();T->RoadVisuals.Empty();T->WalkCoverage.Reset();T->RoadStaged=false;T->RampCuts.Empty();T->PreparedDeckRows.Empty();T->RoadCursor=0;}for(auto It=RegionalBuildings.CreateIterator();It;++It)if(!It.Value().Mesh.IsValid())It.RemoveCurrent();for(auto& Entry:RoofBindings)Entry.Value.RemoveAll([](const FPhotoRoofBinding& B){return !B.Mesh.IsValid();});T->PhotoRoofs.Empty();T->RoadMesh.Reset();T->BuildingMesh.Reset();T->MarkMesh.Reset();T->WalkMesh.Reset();T->BridgeMesh.Reset();T->PierMesh.Reset();T->WindowMesh.Reset();T->DoorMesh.Reset();T->NearBuildingCells.Empty();T->PlacedFootprints.Reset();T->ReflowCursor=0;T->PendingProvisional.Empty();T->EarlyCityDeadlines.Empty();T->CorridorJobs=T->IndexedBuildingRows=T->NearMade=T->ForwardMade=T->BuildingCursor=T->MappedObstacles=T->VisibleMeasured=T->VisibleProvisional=0;T->bBuildingTotalsLogged=false;T->DeferredBuildings.Empty();T->RetryBuildings.Empty();T->BuildingsBuiltAhead.Empty();}}
FVector2D ANRGameMode::DriveStreamVelocity() const{
    const auto* PC=GetWorld()?GetWorld()->GetFirstPlayerController():nullptr;
    const auto* Pawn=PC?static_cast<APawn*>(PC->GetPawn()):nullptr;
    if(TransitScene.IsRiding())return TransitScene.Motion();
    if(!Pawn||!Cast<ANRPlayerRoadPawn>(Pawn))return FVector2D::ZeroVector;
    const FVector V=Pawn->GetVelocity();return NRDriveStream::Active(V.X,V.Y)?FVector2D(V.X,V.Y):FVector2D::ZeroVector;
}
struct ANRGameMode::FProvisionalCityBatch{
    FNRMeshData Roof,Walls,UpperGlazing;
    TArray<FVector2D> FaceData;
    TArray<NRCityArchitecture::FHouse> Plans;
    double ReadyAt=0.;
    FVector2D AnchorSum=FVector2D::ZeroVector;
    int32 Rows=0,Near=0,Forward=0,ReleasedRows=0;
};
void ANRGameMode::PublishProvisionalBuildings(const FVector2D& Position,const FVector2D& Drive,bool bUploadFree){
    // Mesh construction already has a proximity lane. Reserve the same
    // visibility lane at publication; neither queue can consume both slots
    // when near and predicted batches are ready in the same frame.
    const double Now=FPlatformTime::Seconds();
    const auto* Local=GetWorld()?GetWorld()->GetFirstPlayerController():nullptr;
    const bool bDrivingLocal=Local&&Cast<ANRPlayerRoadPawn>(Local->GetPawn())!=nullptr;
#if !UE_BUILD_SHIPPING
    const bool bTrace=FApp::IsUnattended()&&FPlatformMisc::GetEnvironmentVariable(TEXT("NR_CITY_PUBLISH_TRACE"))==TEXT("1");
    if(bTrace&&CityPublishAuditStart<0.)CityPublishAuditStart=Now;
    const bool bEarly=bDrivingLocal&&bUploadFree&&!bCityNearPublishReference;
#else
    const bool bEarly=bDrivingLocal&&bUploadFree;
#endif
    NRCityPublish::Schedule Schedule;
    NRCityPublish::Choice Expedited;
    for(auto& Pair:ObjectTiles){
      if(Pair.Value.TrafficPending()||Pair.Value.bReflowCity||WaitingForFormation(Pair.Key))continue;
      for(auto It=Pair.Value.EarlyCityDeadlines.CreateIterator();It;++It)if(It.Value().ReadyAt<=Now)It.RemoveCurrent();
      for(const auto& Entry:Pair.Value.PendingProvisional){
        if(!Entry.Value.IsValid()||Entry.Value->Rows<1)continue;
        const auto& P=*Entry.Value;
        const FVector2D Anchor=P.AnchorSum/double(P.Rows);
        const double D=(Anchor-Position).SizeSquared();
        const double ETA=D>FMath::Square(NRCityPublish::NearDistanceCm)&&!Drive.IsNearlyZero()?
           NRDriveStream::Arrival(Position.X,Position.Y,Drive.X,Drive.Y,Anchor.X,Anchor.Y,6500.):NRDriveStream::NoArrival;
        const NRCityPublish::Choice ReadyChoice{Pair.Key,Entry.Key.X,Entry.Key.Y,P.Rows,P.ReadyAt,D,ETA,false,P.ReleasedRows};
        Schedule.consider(ReadyChoice,Now);
        if(NRCityPublish::EarlyAllowed(ReadyChoice,Now,LastEarlyCityPublish,ContextFrameMs,P.Near,bEarly)&&
           (!Expedited.valid()||D<Expedited.dist2||(D==Expedited.dist2&&NRCityPublish::Older(ReadyChoice,Expedited)))){
            Expedited=ReadyChoice;Expedited.expedited=true;
        }
      }
    }
    const auto First=Schedule.first(),Second=Schedule.second();
    const auto A=NRCityPublish::Spare(First,Second,Expedited,true);
    const auto B=NRCityPublish::Spare(First,Second,Expedited,false);
    for(const auto& Pick:{A,B}){
        if(!Pick.valid())continue;
        auto* Tile=ObjectTiles.Find(Pick.section);if(!Tile)continue;
        const FIntPoint Cell(Pick.x,Pick.y);
        const auto* Entry=Tile->PendingProvisional.Find(Cell);if(!Entry||!Entry->IsValid())continue;
        auto& P=**Entry;
        auto* Mesh=MakeMesh(GetWorld());if(!Mesh)return;
        Mesh->SetCastShadow(false);Mesh->SetCullDistance(90000.f);
        Mesh->ComponentTags.Add(TEXT("NRProvisionalBuildingBatch"));
        P.Roof.Section(Mesh,0,true);
        const TArray<FVector2D> NoUV;
        Mesh->CreateMeshSection_LinearColor(1,P.Walls.V,P.Walls.I,P.Walls.N,P.Walls.UV,P.FaceData,NoUV,NoUV,P.Walls.C,P.Walls.T,true);
        if(SurfaceMaterial){Mesh->SetMaterial(0,SurfaceMaterial);Mesh->SetMaterial(1,MappedFacadeMaterial?MappedFacadeMaterial.Get():SurfaceMaterial.Get());}
        if(CityRoofMaterial)Mesh->SetMaterial(0,CityRoofMaterial);
        if(CityGlassMaterial&&!P.UpperGlazing.I.IsEmpty()){
            P.UpperGlazing.Section(Mesh,2,false);Mesh->SetMaterial(2,CityGlassMaterial);
        }
#if !UE_BUILD_SHIPPING
        int32 Exact90=0;
        if(bTrace)for(const auto& House:P.Plans)
            if(FVector2D::DistSquared(House.Center,Position)<=FMath::Square(NRCityPublish::EarlyNearCm))++Exact90;
#endif
        NRImpact::Register(Mesh,NRImpact::EPart::Wall,1);
        if(Mesh->GetNumSections()>2)NRImpact::Register(Mesh,NRImpact::EPart::Glass,2);
        if(CityStudio)for(auto& House:P.Plans)CityStudio->Add(MoveTemp(House),Mesh);
        Tile->Actors.Add(Mesh->GetOwner());Tile->VisibleProvisional+=P.Rows;Tile->NearMade+=P.Near;Tile->ForwardMade+=P.Forward;
        if(Pick.expedited){
            LastEarlyCityPublish=Now;
            Tile->EarlyCityDeadlines.Add(Cell,{P.ReadyAt,P.Rows+P.ReleasedRows});
        }
#if !UE_BUILD_SHIPPING
        if(bTrace){
            UE_LOG(LogTemp,Display,TEXT("NightRelay city publish | frame %llu lane %s | rows %d | distance %.1f m | ETA %.2f s | delay %.1f ms | since stream %.1f ms | expedited %d | near rows %d | exact90 %d"),
              (unsigned long long)GFrameCounter,NRCityPublish::Near(Pick)?TEXT("near"):NRCityPublish::Ahead(Pick)?TEXT("ahead"):TEXT("background"),P.Rows,
              FMath::Sqrt(Pick.dist2)*.01,std::isfinite(Pick.eta)?Pick.eta:-1.,(Now-(P.ReadyAt-NRCityPublish::BatchHoldSeconds))*1000.,
              (Now-CityPublishAuditStart)*1000.,int32(Pick.expedited),P.Near,Exact90);
        }
#endif
        Tile->PendingProvisional.Remove(Cell);
    }
}
void ANRGameMode::IndexNearBuildings(FObjectTile& Tile){
    // Append-only changes preserve old indices. A replacement/eviction clears
    // the index alongside its source/cursor in ReleaseObjects.
    constexpr double Cell=8000.;
    // Build only at snapshot ingestion; query each cell from its most recent
    // indexed end and discard already produced rows. No JSON probes per frame.
    for(int32 I=Tile.IndexedBuildingRows;I<Tile.Buildings.Num();++I){
        const auto& V=Tile.Buildings[I];
        const TSharedPtr<FJsonObject>* O=nullptr;const TArray<TSharedPtr<FJsonValue>>* Ring=nullptr;
        FVector2D Pos;
        if(V.IsValid()&&V->TryGetObject(O)&&O&&O->IsValid()&&(*O)->TryGetArrayField(TEXT("ring"),Ring)&&Ring&&!Ring->IsEmpty()&&Point((*Ring)[0],Pos)){
            if(!IndexableNearBuilding(*O))continue;
            const FIntPoint Bin(FMath::FloorToInt(Pos.X/Cell),FMath::FloorToInt(Pos.Y/Cell));
            Tile.NearBuildingCells.FindOrAdd(Bin).Add({I,FVector2f(Pos)});
        }
    }
    Tile.IndexedBuildingRows=Tile.Buildings.Num();
}
void ANRGameMode::StreamObjects(const FVector2D& Position,bool bVisual){
#if !UE_BUILD_SHIPPING
    static const bool RefRequested=FApp::IsUnattended()&&FParse::Param(FCommandLine::Get(),TEXT("NRNearLoadReference"))&&
        !FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_WORLD_DIR")).IsEmpty()&&
        !FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_SAVE_DIR")).IsEmpty();
    bCityNearPublishReference=RefRequested;
#endif

    const FVector2D Drive=DriveStreamVelocity();
    // Existing long-range time horizon remains in charge of the region.
    // This short, bounded cook queue gets physical support ahead of the nose
    // even before velocity-based streaming wakes up in a newly entered car.
    if((GFrameCounter&1u)==0){
        const auto* PC=GetWorld()?GetWorld()->GetFirstPlayerController():nullptr;
        const auto* Car=PC?Cast<ANRPlayerRoadPawn>(PC->GetPawn()):nullptr;
        if(Car){
            const FVector Velocity=Car->GetVelocity();
            const FVector2D V(Velocity.X,Velocity.Y);
            const FVector2D Forward(Car->GetActorForwardVector());
            const FVector2D Heading=V.SizeSquared()>FMath::Square(120.)?V.GetSafeNormal():Forward.GetSafeNormal();
            PrimePredictedDeck(Car->GetActorLocation(),Heading,V.Size());
        }
    }
#if !UE_BUILD_SHIPPING
    static const bool bBoundaryAudit=FApp::IsUnattended()&&FParse::Param(FCommandLine::Get(),TEXT("NRCityBoundaryAudit"))&&
        !FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_WORLD_DIR")).IsEmpty()&&
        !FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_SAVE_DIR")).IsEmpty();
    static const bool bBoundaryReference=bBoundaryAudit&&FParse::Param(FCommandLine::Get(),TEXT("NRBoundaryReference"));
#else
    constexpr bool bBoundaryReference=false;
#endif
    const double H=RegionSize*50./TileWidth;
    const bool bBoundaryDrive=!Drive.IsNearlyZero()&&TileWidth>1;
    const auto PositionSection=[&](const FVector2D& P){
        const double Span=2.*H;
        const int32 X=FMath::Clamp(FMath::FloorToInt(P.Y/Span+TileWidth*.5),0,TileWidth-1);
        const int32 Y=FMath::Clamp(FMath::FloorToInt(-P.X/Span+TileWidth*.5),0,TileWidth-1);
        return Y*TileWidth+X;
    };
    const int32 Current=bBoundaryDrive?PositionSection(Position):INDEX_NONE;
    [[maybe_unused]] int32 BoundaryRoadJob=0;
    int32 Due=INDEX_NONE;double ETA=NRDriveStream::NoArrival,DueD=TNumericLimits<double>::Max();
    if(!Drive.IsNearlyZero()){
        const double Half=RegionSize*50./TileWidth;
        for(auto& Pair:ObjectTiles){auto& Tile=Pair.Value;
            if(WaitingForFormation(Pair.Key)||Tile.RoadCursor>=Tile.Roads.Num()||!TerrainTiles.Contains(Pair.Key)||FarTerrain.Contains(Pair.Key))continue;
            const FVector2D C=TileCenter(Pair.Key);const double Soon=NRDriveStream::Arrival(Position.X,Position.Y,Drive.X,Drive.Y,C.X,C.Y,Half);
            const double D=(C-Position).SizeSquared();if(std::isfinite(Soon)&&NRDriveStream::Prefer(Soon,ETA,D,DueD)){Due=Pair.Key;ETA=Soon;DueD=D;}
        }
        const bool bFastBoundary=Drive.SizeSquared()>=FMath::Square(7000.);
        const bool bVisualRoadBudget=bVisual&&ContextFrameMs<=17.5;
        if(!bBoundaryReference&&(bVisualRoadBudget||bFastBoundary)){
            const auto* Present=ObjectTiles.Find(Current);
            if(Present&&Present->RoadStaged&&!Present->RoadVisuals.IsEmpty()&&TerrainTiles.Contains(Current)&&!FarTerrain.Contains(Current)){
                // At motorway speeds allow the already-budgeted job to favour
                // the nearest ready join, even on a held visual frame.
                int32 Fresh=INDEX_NONE;double First=bVisualRoadBudget?3.5:1.15;
                for(const auto& Pair:ObjectTiles){
                    if(WaitingForFormation(Pair.Key)||Pair.Key==Current||Pair.Value.RoadStaged||!Pair.Value.RoadVisuals.IsEmpty()||Pair.Value.Roads.IsEmpty()||
                        !TerrainTiles.Contains(Pair.Key)||FarTerrain.Contains(Pair.Key))continue;
                    const auto C=TileCenter(Pair.Key);
                    const double Enter=NRDriveStream::Arrival(Position.X,Position.Y,Drive.X,Drive.Y,C.X,C.Y,H);
                    if(Enter>.08&&Enter<First){Fresh=Pair.Key;First=Enter;}
                }
                // Spend just one of the existing road batches at the join.
                // StageRoadNetwork marks the section, so it cannot repeatedly
                // steal the road slot if a section has no drawable pavement.
                if(Fresh!=INDEX_NONE){BoundaryRoadJob=Fresh!=Due?1:0;Due=Fresh;ETA=First;}
            }
        }
        if(Due!=INDEX_NONE){auto& Tile=ObjectTiles.FindChecked(Due);if(!Tile.RoadStaged)StageRoadNetwork(Due,Tile,Position);BuildRoadBatch(Tile);}
#if !UE_BUILD_SHIPPING
        const double Now=FPlatformTime::Seconds();if(FApp::IsUnattended()&&Now>=DriveTraceNext&&FPlatformMisc::GetEnvironmentVariable(TEXT("NR_DRIVE_STREAM_TRACE"))==TEXT("1")){
            DriveTraceNext=Now+1.;UE_LOG(LogTemp,Display,TEXT("NightRelay drive stream | %.1f km/h | horizon %.0f s / %.1f m | road section %d ETA %.3f s | visual frame %d"),Drive.Size()*.036,NRDriveStream::HorizonSeconds,NRDriveStream::Distance(Drive.X,Drive.Y)*.01,Due,Due==INDEX_NONE?-1.:ETA,int32(bVisual));
            int32 ActiveMeasured=0,ActiveProvisional=0,Rows=0,NearBuilt=0,ForwardBuilt=0,Corridor=0;
            for(const auto& S:ObjectTiles){ActiveMeasured+=S.Value.VisibleMeasured;ActiveProvisional+=S.Value.VisibleProvisional;Rows+=S.Value.Buildings.Num();NearBuilt+=S.Value.NearMade;ForwardBuilt+=S.Value.ForwardMade;Corridor+=S.Value.CorridorJobs;}
            UE_LOG(LogTemp,Display,TEXT("NightRelay city moving | %.1f km/h | staged %d | grounded measured %d provisional %d | processed near %d ahead %d corridor %d"),
                Drive.Size()*.036,Rows,ActiveMeasured,ActiveProvisional,NearBuilt,ForwardBuilt,Corridor);
        }
#endif
    }
    const bool Sparse=!bVisual;
    // Dispatch physical transport for a stationary player too. Previously
    // building jobs won the local slot whenever there was no vehicle ETA.
    if(Due==INDEX_NONE&&(bVisual||!bDeckWindowIndexed)){
        int32 Pick=INDEX_NONE;
        double BestCost=1.e30;
        for(const auto& Pair:ObjectTiles){
            const auto& Tile=Pair.Value;
            if(WaitingForFormation(Pair.Key)||!TerrainTiles.Contains(Pair.Key)||FarTerrain.Contains(Pair.Key))continue;
            // A rail-only area still needs the grade worker and the station/tunnel
            // collision pass even if every paved road list in this window is empty.
            const bool Dirty=!bDeckWindowIndexed;
            if(Tile.RoadCursor>=Tile.Roads.Num()&&!Dirty)continue;
            const auto Delta=TileCenter(Pair.Key)-Position;
            const double Dx=FMath::Max(0.,FMath::Abs(Delta.X)-H),Dy=FMath::Max(0.,FMath::Abs(Delta.Y)-H);
            const double Cost=Dx*Dx+Dy*Dy+Delta.SizeSquared()*.0001;
            if(Cost<BestCost||(Cost==BestCost&&Pair.Key<Pick)){Pick=Pair.Key;BestCost=Cost;}
        }
        if(Pick!=INDEX_NONE){
            auto& Tile=ObjectTiles.FindChecked(Pick);
            if(!Tile.RoadStaged)StageRoadNetwork(Pick,Tile,Position);
            BuildRoadBatch(Tile,{},Sparse);
            Due=Pick;
        }
    }
    if(bDeckWindowIndexed&&bVisual)RefreshCityPlacements();
    int32 CloseSection[2]={INDEX_NONE,INDEX_NONE};
    double CloseDistance[2]={TNumericLimits<double>::Max(),TNumericLimits<double>::Max()};
    int32 CloseWork=0;
    const auto* ScopePC=GetWorld()?GetWorld()->GetFirstPlayerController():nullptr;
    const bool bOnFoot=ScopePC&&Cast<ANRCharacter>(ScopePC->GetPawn())&&!TransitScene.IsRiding();
#if !UE_BUILD_SHIPPING
    static const bool bAssemblyReference=FApp::IsUnattended()&&FParse::Param(FCommandLine::Get(),TEXT("NRCityFootAssemblyReference"))&&
        !FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_WORLD_DIR")).IsEmpty()&&
        !FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_SAVE_DIR")).IsEmpty();
#else
    constexpr bool bAssemblyReference=false;
#endif
    // Reallocate up to two existing assembly slots to the closest indexed
    // buildings while a local section is warming, without early publication,
    // extra geometry, or concurrent work on photo-upload frames.
    const double WarmupStart=FPlatformTime::Seconds();
    int32 ExtraWarmup=bOnFoot&&!bAssemblyReference&&!Sparse&&ContextFrameMs<17.?2:0;
    if(bVisual||(GFrameCounter&3u)==0){
        // Find touching tiles independently of heading, including the one just left.
        for(const auto& Pair:ObjectTiles){
            const auto& T=Pair.Value;
            if(T.TrafficPending()||T.bReflowCity||T.BuildingCursor>=T.Buildings.Num()||!TerrainTiles.Contains(Pair.Key)||FarTerrain.Contains(Pair.Key))continue;
            const FVector2D Delta=TileCenter(Pair.Key)-Position;
            const double X=FMath::Max(0.,FMath::Abs(Delta.X)-H),Y=FMath::Max(0.,FMath::Abs(Delta.Y)-H);
            const double D=X*X+Y*Y+.0001*Delta.SizeSquared();
            if(D>22000.*22000.)continue;
            const int32 Slot=D<CloseDistance[0]?0:(D<CloseDistance[1]?1:INDEX_NONE);
            if(Slot==INDEX_NONE)continue;
            if(Slot==0){CloseSection[1]=CloseSection[0];CloseDistance[1]=CloseDistance[0];}
            CloseSection[Slot]=Pair.Key;CloseDistance[Slot]=D;
        }
        for(const int32 Section:CloseSection)if(Section!=INDEX_NONE){
            auto& T=ObjectTiles.FindChecked(Section);
            if(T.IndexedBuildingRows!=T.Buildings.Num())IndexNearBuildings(T);
            const bool bWarmup=T.NearMade<12;
            // Keep the normal nearest job first, then look for nearby companions
            // only inside 90 m. A second section can still use its regular slot.
            for(int32 Job=0;Job==0||(bWarmup&&ExtraWarmup>0&&
                FPlatformTime::Seconds()-WarmupStart<.001);++Job){
            const double Search=Job==0?22000.:9000.;
            int32 Pick=INDEX_NONE;double BestNear=Search*Search;
            constexpr double Unit=8000.;
            const int32 X0=FMath::FloorToInt((Position.X-Search)/Unit),X1=FMath::FloorToInt((Position.X+Search)/Unit);
            const int32 Y0=FMath::FloorToInt((Position.Y-Search)/Unit),Y1=FMath::FloorToInt((Position.Y+Search)/Unit);
            for(int32 Y=Y0;Y<=Y1;++Y)for(int32 X=X0;X<=X1;++X){
                const double DX=FMath::Max(0.,FMath::Abs((X+.5)*Unit-Position.X)-Unit*.5);
                const double DY=FMath::Max(0.,FMath::Abs((Y+.5)*Unit-Position.Y)-Unit*.5);
                const double D=DX*DX+DY*DY+.0005*FVector2D::DistSquared(Position,FVector2D((X+.5)*Unit,(Y+.5)*Unit));
                if(D>=BestNear)continue;
                auto* Cell=T.NearBuildingCells.Find(FIntPoint(X,Y));if(!Cell)continue;
                while(!Cell->IsEmpty()&&(Cell->Last().Index<T.BuildingCursor||T.BuildingsBuiltAhead.Contains(Cell->Last().Index)))Cell->Pop(EAllowShrinking::No);
                                for(int32 I=Cell->Num()-1;I>=FMath::Max(0,Cell->Num()-4);--I){
                    const auto& Hit=(*Cell)[I];
                    if(Hit.Index<T.BuildingCursor||T.BuildingsBuiltAhead.Contains(Hit.Index))continue;
                    const double Actual=FVector2D::DistSquared(Position,FVector2D(Hit.Anchor));
                    if(Actual<BestNear){BestNear=Actual;Pick=Hit.Index;}
                }
            }
            if(Pick==INDEX_NONE)break;
            ++CloseWork;BuildObjectBatch(Section,T,false,false,Sparse,Pick);
            if(Job>0){
                --ExtraWarmup;
#if !UE_BUILD_SHIPPING
                if(FApp::IsUnattended()&&FPlatformMisc::GetEnvironmentVariable(TEXT("NR_CITY_PUBLISH_TRACE"))==TEXT("1"))
                    UE_LOG(LogTemp,Display,TEXT("NightRelay city foot assembly | section %d | row %d | anchor %.1f m"),Section,Pick,FMath::Sqrt(BestNear)*.01);
#endif
            }
            }
        }
    }
#if !UE_BUILD_SHIPPING
    if(bBoundaryAudit&&bBoundaryDrive){
        static double NextSample=0.;static int32 Previous=INDEX_NONE;static bool bShot=false;
        static int32 HandoffJobs=0;HandoffJobs+=BoundaryRoadJob;
        const double Now=FPlatformTime::Seconds();
        int32 Target=INDEX_NONE;
        if(FParse::Value(FCommandLine::Get(),TEXT("NRCityBoundarySection="),Target)&&Target!=INDEX_NONE&&
            (Now>=NextSample||Previous!=Current)){
            NextSample=Now+.12;
            int32 Near=0,TargetNear=0;
            if(CityStudio)for(const auto& Block:CityStudio->Blocks)for(const auto& House:Block.Value.Rows){
                if(!House.Source.IsValid()||FVector2D::DistSquared(House.Center,Position)>90.*100.*90.*100.)continue;
                ++Near;if(PositionSection(House.Center)==Target)++TargetNear;
            }
            const auto* Tile=ObjectTiles.Find(Target);
            const bool bPaving=Tile&&Tile->RoadStaged&&!Tile->RoadVisuals.IsEmpty();
            UE_LOG(LogTemp,Display,TEXT("NightRelay boundary sample | section %d target %d | XY %.1f %.1f | speed %.2f | near %d across %d | ground %d paving %d | frame %.3f ms | jobs %d"),
                Current,Target,Position.X,Position.Y,Drive.Size()*.036,Near,TargetNear,
                int32(TerrainTiles.Contains(Current)&&!FarTerrain.Contains(Current)),int32(bPaving),ContextFrameMs,HandoffJobs);
            if(!bShot&&Previous!=INDEX_NONE&&Previous!=Target&&Current==Target&&FParse::Param(FCommandLine::Get(),TEXT("NRBoundaryScreenshot"))){
                bShot=true;FScreenshotRequest::RequestScreenshot(FPaths::Combine(FPaths::ProjectSavedDir(),TEXT("NightRelay-Boundary-QA.png")),false,false,false);
            }
            Previous=Current;
        }
    }
#endif
    // A persistently over-budget frame must not leave road surfaces absent
    // while the terrain, wheels and neighbours are already active.
    // Moving keeps its existing ETA slot; this is an alternate, small seat
    // in that same slot, not a second batch. The cursor and mesh caps stay shared.
    bool bMinimumPavingUsed=false;
    if((Sparse||ContextFrameMs>40.)&&Due==INDEX_NONE&&TileWidth>0&&!bBoundaryReference){
        const double PavingNow=FPlatformTime::Seconds();
        if(PavingNow>=NextSparseRoadAt){
            const int32 Below=PositionSection(Position);
            const int32 Ahead=Drive.IsNearlyZero()?Below:PositionSection(Position+Drive.GetSafeNormal()*8500.);
            int32 PickRoad=INDEX_NONE;
            for(const int32 RoadSectionOption:{Below,Ahead}){
                const auto* Tile=ObjectTiles.Find(RoadSectionOption);
                if(!Tile||WaitingForFormation(RoadSectionOption)||!TerrainTiles.Contains(RoadSectionOption)||
                   FarTerrain.Contains(RoadSectionOption)||Tile->RoadCursor>=Tile->Roads.Num())continue;
                PickRoad=RoadSectionOption;break;
            }
            if(PickRoad!=INDEX_NONE){
                NextSparseRoadAt=PavingNow+.12;
                auto& Tile=ObjectTiles.FindChecked(PickRoad);
                if(!Tile.RoadStaged)StageRoadNetwork(PickRoad,Tile,Position);
                BuildRoadBatch(Tile,{},true);
                bMinimumPavingUsed=true;
#if !UE_BUILD_SHIPPING
                if(FApp::IsUnattended()&&FParse::Param(FCommandLine::Get(),TEXT("NRCityPavingCrossfall")))
                    UE_LOG(LogTemp,Verbose,TEXT("NightRelay sparse paving floor | section %d cursor %d/%d"),PickRoad,Tile.RoadCursor,Tile.Roads.Num());
#endif
            }
        }
    }
    if(Sparse&&(GFrameCounter&3u)!=0)return;PublishProvisionalBuildings(Position,Drive,!Sparse);
    double BestETA=NRDriveStream::NoArrival;
    int32 Best=INDEX_NONE;double Distance=TNumericLimits<double>::Max();for(auto& Pair:ObjectTiles){auto& T=Pair.Value;if(WaitingForFormation(Pair.Key)||!TerrainTiles.Contains(Pair.Key)||FarTerrain.Contains(Pair.Key))continue;if(T.BuildingCursor>=T.Buildings.Num()&&T.RetryBuildings.IsEmpty()&&!T.DeferredBuildings.IsEmpty()&&(T.DeferredAt-Position).SizeSquared()>40000.){T.RetryBuildings=MoveTemp(T.DeferredBuildings);T.DeferredBuildings.Reset();}if(T.TrafficPending()||T.bReflowCity||(T.BuildingCursor>=T.Buildings.Num()&&T.RetryBuildings.IsEmpty()))continue;double D=(TileCenter(Pair.Key)-Position).SizeSquared();const double BuildETA=(T.BuildingCursor<T.Buildings.Num()||!T.RetryBuildings.IsEmpty())?NRDriveStream::Arrival(Position.X,Position.Y,Drive.X,Drive.Y,TileCenter(Pair.Key).X,TileCenter(Pair.Key).Y,RegionSize*50./TileWidth):NRDriveStream::NoArrival;if(NRDriveStream::Prefer(BuildETA,BestETA,D,Distance)){Best=Pair.Key;Distance=D;BestETA=BuildETA;}}
    if(Best!=INDEX_NONE){auto& T=ObjectTiles.FindChecked(Best);if(Due==INDEX_NONE&&!T.RoadStaged&&!T.Roads.IsEmpty())StageRoadNetwork(Best,T,Position);BuildObjectBatch(Best,T,!Sparse&&Due==INDEX_NONE&&!bMinimumPavingUsed,std::isfinite(BestETA),Sparse,INDEX_NONE,CloseWork);}
}
void ANRGameMode::BuildObjectBatch(int32 Section,FObjectTile& Tile,bool bBuildRoads,bool bForward,bool bSparse,int32 NearRow,int32 ReservedNear){
    if(WaitingForFormation(Section))return;
    if(bBuildRoads&&Tile.RoadCursor<Tile.Roads.Num())BuildRoadBatch(Tile);
    if(Tile.TrafficPending()||Tile.bReflowCity)return;
    const int32 NormalQuota=(bForward&&ContextFrameMs<18.)?24:(ContextFrameMs<18.?16:8);const int32 Quota=(bSparse||NearRow!=INDEX_NONE)?1:FMath::Max(1,NormalQuota-ReservedNear); const double Deadline=FPlatformTime::Seconds()+(bSparse?.00035:Pacing.Slice(NRStreamBudget::BuildingSeconds));
    for(int32 Count=0;(Tile.BuildingCursor<Tile.Buildings.Num()||!Tile.RetryBuildings.IsEmpty())&&Count<Quota&&(Count==0||FPlatformTime::Seconds()<Deadline);++Count){
                while(Tile.BuildingCursor<Tile.Buildings.Num()&&Tile.BuildingsBuiltAhead.Remove(Tile.BuildingCursor)>0)++Tile.BuildingCursor;
        if(Tile.BuildingCursor>=Tile.Buildings.Num()&&Tile.RetryBuildings.IsEmpty())break;
        int32 BuildingIndex=NearRow;
        if(NearRow!=INDEX_NONE){if(NearRow<Tile.BuildingCursor||Tile.BuildingsBuiltAhead.Contains(NearRow))break;Tile.BuildingsBuiltAhead.Add(NearRow);}
        else BuildingIndex=Tile.BuildingCursor<Tile.Buildings.Num()?Tile.BuildingCursor++:Tile.RetryBuildings.Pop();
        // One extra forward job per batch: read spatial bins along the
        // same ten-second corridor as the roads, rather than the next JSON rows.
        // Leave the stable cursor, proximity jobs and geometry/pigments intact.
        if(bForward&&NearRow==INDEX_NONE&&Count==1&&BuildingIndex==Tile.BuildingCursor-1){
            const auto* PC=GetWorld()->GetFirstPlayerController();const APawn* Pawn=PC?static_cast<APawn*>(PC->GetPawn()):nullptr;
            if(Pawn){
                if(Tile.IndexedBuildingRows!=Tile.Buildings.Num())IndexNearBuildings(Tile);
                const FVector Here=Pawn->GetActorLocation();const FVector2D Vel=DriveStreamVelocity();
                int32 Nearest=INDEX_NONE;double Quick=NRDriveStream::NoArrival,NearestSide=TNumericLimits<double>::Max();
                TSet<FIntPoint> Probed;Probed.Reserve(40);
                for(int32 Step=1;Step<=10;++Step){
                    const FVector2D Center=FVector2D(Here)+Vel*double(Step);
                    const FIntPoint Bin(FMath::FloorToInt(Center.X/8000.),FMath::FloorToInt(Center.Y/8000.));
                    for(int32 Y=-1;Y<=1;++Y)for(int32 X=-1;X<=1;++X){
                        const FIntPoint Key=Bin+FIntPoint(X,Y);if(Probed.Contains(Key))continue;Probed.Add(Key);
                        auto* Hits=Tile.NearBuildingCells.Find(Key);if(!Hits)continue;
                        while(!Hits->IsEmpty()&&(Hits->Last().Index<Tile.BuildingCursor||Tile.BuildingsBuiltAhead.Contains(Hits->Last().Index)))Hits->Pop(EAllowShrinking::No);
                        for(int32 I=Hits->Num()-1;I>=FMath::Max(0,Hits->Num()-12);--I){
                            const auto& Hit=(*Hits)[I];if(Hit.Index<Tile.BuildingCursor||Tile.BuildingsBuiltAhead.Contains(Hit.Index))continue;
                            const FVector2D Pos(Hit.Anchor);
                            const double Arrive=NRDriveStream::Arrival(Here.X,Here.Y,Vel.X,Vel.Y,Pos.X,Pos.Y,4800.);
                            const double Lateral=FMath::Abs(FVector2D::CrossProduct(Pos-FVector2D(Here),Vel.GetSafeNormal()));
                            if(std::isfinite(Arrive)&&Lateral<=4800.&&(Arrive+.05<Quick||(FMath::IsNearlyEqual(Arrive,Quick,.05)&&Lateral<NearestSide))){
                                Nearest=Hit.Index;Quick=Arrive;NearestSide=Lateral;
                            }
                        }
                    }
                }
                if(Nearest!=INDEX_NONE){--Tile.BuildingCursor;Tile.BuildingsBuiltAhead.Add(Nearest);BuildingIndex=Nearest;++Tile.CorridorJobs;}
            }
        }
        if(!Tile.Buildings.IsValidIndex(BuildingIndex))continue;const auto Value=Tile.Buildings[BuildingIndex];const TSharedPtr<FJsonObject>* O=nullptr;
        double Height=0;FString Provenance;const TArray<TSharedPtr<FJsonValue>> *Ring=nullptr,*Tri=nullptr;
                if(!Value.IsValid()||!Value->TryGetObject(O)||!O||!O->IsValid()||!(*O)->TryGetArrayField(TEXT("ring"),Ring)||!Ring||Ring->Num()<3||Ring->Num()>256||!(*O)->TryGetArrayField(TEXT("triangles"),Tri)||!Tri||Tri->Num()!=3*(Ring->Num()-2))continue;
        NRCityArchitecture::FPlan Design;
        const bool Planned=Design.Read(**O,Ring->Num());
        (*O)->TryGetStringField(TEXT("heightProvenance"),Provenance);
        const bool Measured=(Provenance==TEXT("open:source-height")||Provenance==TEXT("plateau:measuredHeight")||Provenance==TEXT("overture:height")||
            (Provenance==TEXT("gba:height")&&FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_NONCOMMERCIAL"))!=TEXT("0")))&&
            (*O)->TryGetNumberField(TEXT("observedHeight"),Height)&&FMath::IsFinite(Height)&&Height>=1.&&Height<=1000.;
        if(!Measured){
            FString Footprint;
            if(!Provenance.IsEmpty()||(*O)->HasField(TEXT("observedHeight"))||!(*O)->TryGetStringField(TEXT("cityFootprintEvidence"),Footprint)||
               (Footprint!=TEXT("open-geodata-outline-v1")&&Footprint!=TEXT("overture-licensed-outline-v1")&&Footprint!=TEXT("openfreemap-odbl-outline-v1")))continue;
            double Levels=0.;
            Height=(*O)->TryGetNumberField(TEXT("floors"),Levels)&&FMath::IsFinite(Levels)&&Levels>=1.&&Levels<=80.&&FMath::FloorToDouble(Levels)==Levels?
                FMath::Clamp(Levels*3.,3.,150.):3.;
            double MappedEstimate=0.;FString AttributeEvidence;
            const bool HasMapHeight=(*O)->TryGetStringField(TEXT("appearanceProvenance"),AttributeEvidence)&&AttributeEvidence==TEXT("overture:same-outline-v1")&&
                (*O)->TryGetNumberField(TEXT("mappedHeight"),MappedEstimate)&&FMath::IsFinite(MappedEstimate)&&MappedEstimate>=1.&&MappedEstimate<=300.;
            if(HasMapHeight)Height=MappedEstimate;
            else if(Planned&&(!(*O)->HasField(TEXT("floors"))||Levels<1.||Levels>80.))Height=Design.EstimatedHeight();
            else if(Planned&&Levels>=1.&&Levels<=80.)Height=FMath::Clamp(Height+Design.Rise,3.,150.);
            if(Footprint==TEXT("openfreemap-odbl-outline-v1")){
                if(HasMapHeight)Height=MappedEstimate;
                else if(!Planned&&!((*O)->HasField(TEXT("floors")))&&(*O)->TryGetNumberField(TEXT("height"),MappedEstimate)&&FMath::IsFinite(MappedEstimate))Height=FMath::Clamp(MappedEstimate,3.,150.);
            }
        }
        TArray<FVector2D> Points;bool Valid=true;FVector2D Sum(0,0);for(const auto& V:*Ring){FVector2D P;if(!Point(V,P)){Valid=false;break;}Points.Add(P);Sum+=P;}if(!Valid)continue;
        TArray<int32> Indices;for(const auto& V:*Tri){double I;if(!V->TryGetNumber(I)||!FMath::IsFinite(I)||I<0||I>=Points.Num()||I!=int32(I)){Valid=false;break;}Indices.Add(int32(I));}if(!Valid)continue;
        double Minimum=0,Floor=0;(*O)->TryGetNumberField(TEXT("minHeight"),Minimum);(*O)->TryGetNumberField(TEXT("minFloor"),Floor);if(Minimum>0||Floor>0)continue;
        const FString SourceFootprint=Measured?RegionalBuildingKey(Points,Height,Provenance):FString();
        const uint32 SourceStamp=PlacementStamp(Points);
        if(!ResolveBuildingGroundRoads(Points,Sum/Points.Num(),Height*100.)){
            Tile.PlacedFootprints.Add(BuildingIndex,0u);continue;
        }
        Tile.PlacedFootprints.Add(BuildingIndex,PlacementStamp(Points));
        Sum=FVector2D::ZeroVector;for(const auto& P:Points)Sum+=P;
        const FVector2D Mid=Sum/Points.Num();
        const bool CorrectedOutline=SourceStamp!=PlacementStamp(Points);
        // Only defer the individual structure whose footprint could overlap the pawn.
        // Other buildings in the same city tile continue streaming normally.
        if(auto* LocalPC=GetWorld()->GetFirstPlayerController())if(APawn* LocalPawn=LocalPC->GetPawn()){
            const FVector LocalPos=LocalPawn->GetActorLocation();
            const FVector2D Probe(LocalPos);
            const double Padding=Cast<ANRCharacter>(LocalPawn)?65.:141.;
            bool Touch=false;
            for(int32 I=0,J=Points.Num()-1;I<Points.Num();J=I++){
                const FVector2D A=Points[J],B=Points[I],Edge=B-A;
                const double U=FMath::Clamp(FVector2D::DotProduct(Probe-A,Edge)/FMath::Max(.01,Edge.SizeSquared()),0.,1.);
                if((A+U*Edge-Probe).SizeSquared()<=Padding*Padding){Touch=true;break;}
                if((A.Y>Probe.Y)!=(B.Y>Probe.Y)&&Probe.X<A.X+Edge.X*(Probe.Y-A.Y)/Edge.Y)Touch=!Touch;
            }
            if(Touch){
                const double Surface=GroundHeight(LocalPos.X,LocalPos.Y,true);
                if(LocalPos.Z>Surface-160.&&LocalPos.Z<Surface+Height*100.+140.){
                    Tile.DeferredBuildings.AddUnique(BuildingIndex);Tile.DeferredAt=Probe;continue;
                }
            }
        }
        const double Base=GroundHeight(Mid.X,Mid.Y,true),Top=Base+Height*100;
        if(BuildingCrossesDeck(Points,Base,Top))continue;
        FNRMeshData Roof,Walls,UpperGlazing;TArray<FVector> GroundRing;
        TArray<FVector2D> FacadeData;
        FString FacadeId,BuildingUse;(*O)->TryGetStringField(TEXT("id"),FacadeId);
        if(!(*O)->TryGetStringField(TEXT("use"),BuildingUse))(*O)->TryGetStringField(TEXT("subtype"),BuildingUse);
        const uint32 Stable=FacadeId.IsEmpty()?GetTypeHash(FIntPoint(FMath::RoundToInt(Mid.X),FMath::RoundToInt(Mid.Y))):FCrc::StrCrc32(*FacadeId);
        const bool BroadBays=BuildingUse.Equals(TEXT("industrial"),ESearchCase::IgnoreCase)||BuildingUse.Equals(TEXT("commercial"),ESearchCase::IgnoreCase);
        double FloorCount=0.;
        if(!(*O)->TryGetNumberField(TEXT("floors"),FloorCount)||!FMath::IsFinite(FloorCount)||FloorCount<1.||FloorCount>150.||
           FMath::Abs(FloorCount-FMath::RoundToDouble(FloorCount))>.001||Height/FloorCount<1.9||Height/FloorCount>5.6)
            FloorCount=FMath::Clamp(FMath::RoundToDouble(Height/(BroadBays?4.25:3.05)),1.,150.);
        double RingArea=0.,Longest=0.;int32 MainEdge=INDEX_NONE;
        for(int32 J=0;J<Points.Num();++J){
            const auto U=Points[J]-Mid,V=Points[(J+1)%Points.Num()]-Mid;
            RingArea+=U.X*V.Y-U.Y*V.X;
            const double Span=(U-V).SizeSquared();
            if(Span>Longest){Longest=Span;MainEdge=J;}
        }
        if(FMath::Abs(RingArea)<1.)continue;
        const bool Reverse=RingArea<0.;
        if(Planned&&Height/Design.Levels>=1.9&&Height/Design.Levels<=6.2)FloorCount=Design.Levels;
        if(!Planned){
            // Older offline regions have a footprint but no new planning record.
            const double Area=FMath::Abs(RingArea)*.00005;
            Design.Kind=BuildingUse==TEXT("industrial")||BuildingUse==TEXT("warehouse")?5:
                BuildingUse==TEXT("retail")||BuildingUse==TEXT("commercial")?3:
                BuildingUse==TEXT("office")?4:FloorCount>=4.||Area>225.?2:1;
            Design.Front=MainEdge;Design.U=.28+.11*double(Stable%5u);
            Design.Seed=Stable%65536u;Design.Accent=int32(Stable%8u);
            Design.Bay=Design.Kind==5?5.4:Design.Kind==4?2.07:2.35+.23*(Stable%5u);
        }
        Design.Levels=int32(FloorCount);
        auto BuildingColor=[&](const TCHAR* Field,FLinearColor Otherwise){
            FString Hex;if((*O)->TryGetStringField(Field,Hex)){
                if(Hex.StartsWith(TEXT("#")))Hex.RightChopInline(1);
                if(Hex.Len()==6){bool Safe=true;for(TCHAR C:Hex)Safe&=FChar::IsHexDigit(C);
                    if(Safe){const FLinearColor C=FLinearColor::FromSRGBColor(FColor::FromHex(Hex));
                        if(FMath::Max3(C.R,C.G,C.B)<.85f&&FMath::Max3(C.R,C.G,C.B)>.025f)return FLinearColor(C.R,C.G,C.B,1.f);}
                }
            }return Otherwise;
        };
        const float Tone=.90f+float(GetTypeHash(FIntPoint(FMath::RoundToInt(Mid.X/200.),FMath::RoundToInt(Mid.Y/200.)))%21)*.01f;
        FString RoofMaterial,FacadeMaterial,RoofShape,AppearanceEvidence;
        (*O)->TryGetStringField(TEXT("roofMaterial"),RoofMaterial);
        (*O)->TryGetStringField(TEXT("facadeMaterial"),FacadeMaterial);
        (*O)->TryGetStringField(TEXT("roofShape"),RoofShape);
        (*O)->TryGetStringField(TEXT("appearanceProvenance"),AppearanceEvidence);
        const bool HasMappedAppearance=AppearanceEvidence==TEXT("overture:same-outline-v1");
        if(RoofShape.IsEmpty()||RoofShape==TEXT("unknown")){
            if(Design.Roof==1)RoofShape=TEXT("gabled");
            else if(Design.Roof==2)RoofShape=TEXT("hipped");
            else if(Design.Roof==3)RoofShape=TEXT("pyramidal");
            else if(Design.Roof==4)RoofShape=TEXT("skillion");
        }
        if(RoofMaterial.IsEmpty()&&Design.Kind==1)RoofMaterial=(Design.Accent&2)?TEXT("slate"):TEXT("tile");
        const auto RoofTint=RoofMaterial==TEXT("slate")?FLinearColor(.075f,.082f,.09f,1):
            (RoofMaterial==TEXT("tiles")||RoofMaterial==TEXT("tile"))?FLinearColor(.19f,.089f,.057f,1):
            RoofMaterial==TEXT("metal")?FLinearColor(.14f,.153f,.158f,1):FLinearColor(.13f*Tone,.115f*Tone,.099f*Tone,1.f);
        const FLinearColor RoofColor=BuildingColor(TEXT("roofColor"),RoofTint);
                const float Sand=.85f+float((Stable>>20)%26u)*.012f;
        const FVector3f Hints[5]={{.28f,.245f,.205f},{.27f,.274f,.265f},{.33f,.242f,.181f},{.24f,.256f,.277f},{.28f,.217f,.17f}};
        const auto& Hint=Hints[Stable%UE_ARRAY_COUNT(Hints)];
        const FLinearColor MaterialTint=FacadeMaterial==TEXT("brick")?FLinearColor(.26f,.122f,.079f,1):
            FacadeMaterial==TEXT("glass")?FLinearColor(.12f,.19f,.23f,1):
            FacadeMaterial==TEXT("wood")?FLinearColor(.27f,.172f,.089f,1):
            FacadeMaterial==TEXT("concrete")?FLinearColor(.21f,.223f,.228f,1):
            (FacadeMaterial==TEXT("stone")||FacadeMaterial==TEXT("sandstone")||FacadeMaterial==TEXT("limestone"))?FLinearColor(.37f,.312f,.23f,1):
            FLinearColor(Hint.X*Tone*Sand,Hint.Y*Tone*Sand,Hint.Z*Tone*Sand,1.f);
        const FLinearColor WallColor=BuildingColor(TEXT("facadeColor"),MaterialTint);
        // The roof guard and wall base consume the exact same terrain samples.
        TArray<double,TInlineAllocator<32>> FootHeights;
        auto GroundAtFoot=[&](int32 Index){
#if !UE_BUILD_SHIPPING
            if(bCityLoadReference){
                ++CityRoofTerrainProbes;
                return GroundHeight(Points[Index].X,Points[Index].Y,true);
            }
#endif
            if(FootHeights.IsEmpty()){
                FootHeights.Reserve(Points.Num());
                for(const auto& P:Points)FootHeights.Add(GroundHeight(P.X,P.Y,true));
#if !UE_BUILD_SHIPPING
                if(bCityLoadAudit)CityRoofTerrainProbes+=Points.Num();
#endif
            }
            return FootHeights[Index];
        };
        double RidgeRise=0.;
        if((Planned||HasMappedAppearance)&&Points.Num()==4&&(RoofShape==TEXT("hipped")||RoofShape==TEXT("pyramidal")||RoofShape==TEXT("gabled")||RoofShape==TEXT("skillion"))){
            bool Convex=true;double Smallest=TNumericLimits<double>::Max();
            for(int32 I=0;I<4;++I){
                const FVector2D A=Points[(I+1)%4]-Points[I],B=Points[(I+2)%4]-Points[(I+1)%4];
                const double Cross=FVector2D::CrossProduct(A,B);
                if(FMath::Abs(Cross)<100.||(Cross<0.)!=Reverse)Convex=false;
                Smallest=FMath::Min(Smallest,A.Size());
            }
            if(Convex&&Smallest>220.){
                double Explicit=0.;const bool HasRise=(*O)->TryGetNumberField(TEXT("roofHeight"),Explicit)&&FMath::IsFinite(Explicit)&&Explicit>.1&&Explicit<Height*.60;
                if(HasRise)RidgeRise=Explicit*100.;
                else if(Design.Rise>.1)RidgeRise=Design.Rise*100.;
                else RidgeRise=FMath::Clamp(Smallest*.22,45.,225.);
                if(!HasRise)RidgeRise=FMath::Min(RidgeRise,Height*100.*.30);
                const double EavesCandidate=Top-RidgeRise;
                for(int32 I=0;I<Points.Num();++I)if(GroundAtFoot(I)>EavesCandidate-70.)RidgeRise=0.;
            }
        }
        NRCityArchitecture::FCreases Creases;
        FString RoofAxis;(*O)->TryGetStringField(TEXT("roofOrientation"),RoofAxis);
        const bool Multi=Planned&&Design.Rise>.1&&Creases.Plan(Points,MainEdge,Design.Roof,RoofAxis==TEXT("across"));
        if(Multi){
            RidgeRise=FMath::Min(Design.Rise*100.,Height*29.);
            for(int32 I=0;I<Points.Num();++I)if(GroundAtFoot(I)>Top-RidgeRise-85.)RidgeRise=0.;
        }
        const double Eaves=Top-RidgeRise;
        const bool Mono=!Multi&&RidgeRise>0.&&RoofShape==TEXT("skillion");
        Design.Roof=RidgeRise<=0.?0:Multi?Design.Roof:Mono?4:RoofShape==TEXT("gabled")?1:RoofShape==TEXT("hipped")?2:3;
        const int32 RoofFinish=RidgeRise<=0.?3:RoofMaterial==TEXT("metal")?2:RoofMaterial==TEXT("slate")?4:1;
        const int32 Family=Design.Family(FacadeMaterial==TEXT("brick"));
        auto CornerZ=[&](int32 I){return Mono&&(I==MainEdge||I==(MainEdge+1)%4)?Top:Eaves;};
        bool LegacyHidden=false;
#if !UE_BUILD_SHIPPING
        LegacyHidden=FApp::IsUnattended()&&FParse::Param(FCommandLine::Get(),TEXT("NRCityLegacyHidden"))&&
            !FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_WORLD_DIR")).IsEmpty()&&
            !FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_SAVE_DIR")).IsEmpty();
#endif
        const double RoofSpan=TileWidth>0?RegionSize*100./TileWidth:0.;
        const FVector2D RoofCentre=TileCenter(Section);
        const bool SurveyModel=Measured&&!CorrectedOutline&&!LegacyHidden&&(*O)->HasField(TEXT("openShape"));
        bool PhotoRoof=Measured&&!SurveyModel&&!LegacyHidden&&RoofSpan>0.&&Section>=0&&Section<TileWidth*TileWidth;
#if !UE_BUILD_SHIPPING
        PhotoRoof=PhotoRoof||(RoofSpan>0.&&Section>=0&&Section<TileWidth*TileWidth&&
            FApp::IsUnattended()&&FParse::Param(FCommandLine::Get(),TEXT("NRCityRoofReview"))&&
            !FParse::Param(FCommandLine::Get(),TEXT("NRLegacyCityRoofs"))&&
            !FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_WORLD_DIR")).IsEmpty()&&
            !FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_SAVE_DIR")).IsEmpty());
#endif
        for(const auto& P:Points){
            GroundRing.Add(FVector(P.X,P.Y,GroundAtFoot(GroundRing.Num())));
            const FVector2D UV=RoofSpan>0.?FVector2D((P.Y-RoofCentre.Y)/RoofSpan+.5,.5-(P.X-RoofCentre.X)/RoofSpan):FVector2D::ZeroVector;
            PhotoRoof=PhotoRoof&&UV.X>=.002&&UV.X<=.998&&UV.Y>=.002&&UV.Y<=.998;
            Roof.Vertex(FVector(P.X,P.Y,CornerZ(GroundRing.Num()-1)),FVector::UpVector,UV,RoofColor,FVector::RightVector);
        }
        if(Multi&&RidgeRise>0.){
            Creases.Build(Roof,Points,Indices,Eaves,RidgeRise,RoofCentre,RoofSpan,RoofColor);
        }else if(RidgeRise<=0.||Mono)for(int32 I=0;I<Indices.Num();I+=3){
            const int32 A=Indices[I],B=Indices[I+1],C=Indices[I+2];
            if(FVector::CrossProduct(Roof.V[B]-Roof.V[A],Roof.V[C]-Roof.V[A]).Z>0.)Roof.I.Append({A,C,B});
            else Roof.I.Append({A,B,C});
        }
        else {
            // Four-corner mapped outlines only. A ridge above lowered eaves stays
            // inside the source outline and never increases its established top.
            int32 RidgeEdge=(MainEdge+1)%4;FString Orientation;
            if((*O)->TryGetStringField(TEXT("roofOrientation"),Orientation)&&Orientation==TEXT("across"))RidgeEdge=MainEdge;
            const int32 Opposite=(RidgeEdge+2)%4;
            const FVector2D EndA=(Points[RidgeEdge]+Points[(RidgeEdge+1)%4])*.5,EndB=(Points[Opposite]+Points[(Opposite+1)%4])*.5;
            const double Pull=RoofShape==TEXT("gabled")?0.:RoofShape==TEXT("pyramidal")?.5:.24;
            const FVector2D A=FMath::Lerp(EndA,EndB,Pull),B=FMath::Lerp(EndB,EndA,Pull);
            for(const auto& R:{A,B}){
                const FVector2D UV=RoofSpan>0.?FVector2D((R.Y-RoofCentre.Y)/RoofSpan+.5,.5-(R.X-RoofCentre.X)/RoofSpan):FVector2D::ZeroVector;
                Roof.Vertex(FVector(R.X,R.Y,Top),FVector::UpVector,UV,RoofColor,FVector::RightVector);
            }
            auto RoofTri=[&](int32 X,int32 Y,int32 Z){if(!Reverse)Swap(Y,Z);Roof.I.Append({X,Y,Z});};
            for(int32 I=0;I<4;++I){const int32 J=(I+1)%4;
                if(I==RidgeEdge){if(Pull>0.)RoofTri(I,J,4);}
                else if(I==Opposite){if(Pull>0.)RoofTri(I,J,5);}
                else if(I==(RidgeEdge+1)%4){RoofTri(I,J,5);if(Pull<.5)RoofTri(I,5,4);}
                else {RoofTri(I,J,4);if(Pull<.5)RoofTri(I,4,5);}
            }
        }
        NRCityArchitecture::FHouse House;
        House.Plan=Design;House.Family=Family;
        (*O)->TryGetBoolField(TEXT("railStation"),House.Station);
        if(House.Station)(*O)->TryGetStringField(TEXT("stationName"),House.StationName);
        House.Station|=BuildingUse.Equals(TEXT("train_station"),ESearchCase::IgnoreCase)||BuildingUse.Equals(TEXT("station"),ESearchCase::IgnoreCase)||BuildingUse.Equals(TEXT("transportation_station"),ESearchCase::IgnoreCase);
        House.HasPhoto=PhotoRoof||SurveyModel;
        if(SurveyModel)House.Protected.Init(1,GroundRing.Num());
        const TArray<TSharedPtr<FJsonValue>>* Slabs=nullptr;
        if((*O)->TryGetArrayField(TEXT("openStoreys"),Slabs)&&Slabs&&Slabs->Num()==Design.Levels){
            for(const auto& Slab:*Slabs){
                double H=0.;
                if(!Slab.IsValid()||!Slab->TryGetNumber(H)||!FMath::IsFinite(H)||H<0.||H>Height-1.9||
                    (House.SurveyStoreys.IsEmpty()?H>.01:H*100.-House.SurveyStoreys.Last()<210.)){
                    House.SurveyStoreys.Reset();break;
                }
                House.SurveyStoreys.Add(H*100.);
            }
        }
        House.Japan=CenterLat>=24.&&CenterLat<=46.&&CenterLon>=123.&&CenterLon<=146.;
        House.Paint=WallColor;House.Slates=RoofColor;House.RidgeZ=Top;
        House.Base=GroundRing;
        House.Profile(Roof);
        for(int32 I=0;I<GroundRing.Num();++I)House.Cornice.Add(CornerZ(I));
        House.Shape();
        for(int32 I=0;I<GroundRing.Num();++I){
            const auto A=GroundRing[I],B=GroundRing[(I+1)%GroundRing.Num()];
            const FVector Edge(B.X-A.X,B.Y-A.Y,0);
            if(A.Z>=Top||B.Z>=Top||Edge.SizeSquared()<1){Valid=false;break;}
            const FVector T=Edge.GetSafeNormal(),N=FVector(Edge.Y,-Edge.X,0).GetSafeNormal()*(Reverse?-1.:1.);
            const uint32 FaceSeed=HashCombineFast(Stable,uint32(FMath::RoundToInt((N.X+2.)*17.+(N.Y+2.)*31.)));
            const bool Blind=Design.Shared(I)||Edge.Size()<160.;
            const double Scalar=(Blind?0.:Family*256.)+double(FaceSeed%255u)+1.;
            const double Span=FMath::Clamp(FMath::RoundToDouble(Edge.Size()/(100.*Design.Bay)),1.,320.);
            const double Entrance=I==House.Plan.Front&&!Blind&&Edge.Size()>=205.&&FMath::Abs(A.Z-B.Z)<180.?
                1.+FMath::Clamp(FMath::FloorToDouble(Span*Design.U),0.,Span-1.):0.;
            const double Pitch=FMath::Max(1.,(Eaves-Base)/FloorCount);
            if(!Blind&&!LegacyHidden&&CityGlassMaterial&&FloorCount>=5.&&GroundRing.Num()<=24&&UpperGlazing.V.Num()<576)
                NRCityArchitecture::UpperBays(UpperGlazing,A,B,N,CornerZ(I),CornerZ((I+1)%GroundRing.Num()),
                    Base,Pitch,int32(FloorCount),int32(Span),Family,FaceSeed,
                    FMath::Min(576-UpperGlazing.V.Num(),FMath::Max(24,576/GroundRing.Num())));

            const float Side=.93f+float((FaceSeed>>10)%15u)*.01f;
            const int32 K=Walls.V.Num();int32 C=0;
            for(const FVector& P:{A,B,FVector(B.X,B.Y,CornerZ((I+1)%GroundRing.Num())),FVector(A.X,A.Y,CornerZ(I))}){
                Walls.Vertex(P,N,FVector2D(C==1||C==2?Span:0.,(P.Z-Base)/Pitch),WallColor*Side,T);
                FacadeData.Emplace(Scalar,Entrance);++C;
            }
            if(Reverse)Walls.I.Append({K,K+1,K+2,K,K+2,K+3});
            else Walls.I.Append({K,K+2,K+1,K,K+3,K+2});
            if(Multi&&RidgeRise>0.){
                Creases.Close(Walls,FacadeData,Points[I],Points[(I+1)%Points.Num()],Eaves,RidgeRise,
                    FloorCount,N,T,WallColor*Side,double(FaceSeed%255u)+1.,Reverse);
            }else if(RidgeRise>0.&&RoofShape==TEXT("gabled")){
                const FVector R=(A+B)*.5;
                const int32 Ridge=Walls.V.Num();
                if((FVector2D(R)-FVector2D(Roof.V[4])).SizeSquared()<.01||(FVector2D(R)-FVector2D(Roof.V[5])).SizeSquared()<.01){
                    Walls.Vertex(FVector(R.X,R.Y,Top),N,FVector2D(Span*.5,FloorCount),WallColor*Side,T);
                    FacadeData.Emplace(Scalar,0.);
                    if(Reverse)Walls.I.Append({K+3,K+2,Ridge});else Walls.I.Append({K+3,Ridge,K+2});
                }
            }
        }
        if(!Valid)continue;
        if(RidgeRise>0.||!PhotoRoof){
            // Keep orthophoto registration while generating a continuous metric
            // grain direction for each untextured roof plane.
            FNRMeshData Facets;
            for(int32 I=0;I+2<Roof.I.Num();I+=3){
                const int32 A=Roof.I[I],B=Roof.I[I+1],C=Roof.I[I+2];
                const auto A0=Roof.V[A],B0=Roof.V[B],C0=Roof.V[C];
                FVector Normal=FVector::CrossProduct(B0-A0,C0-A0).GetSafeNormal();
                if(Normal.IsNearlyZero())continue;
                if(Normal.Z<0.)Normal=-Normal;
                FVector Tangent=FVector::CrossProduct(FVector::UpVector,Normal).GetSafeNormal();
                if(Tangent.IsNearlyZero())Tangent=FVector((Points[(MainEdge+1)%Points.Num()]-Points[MainEdge]).GetSafeNormal(),0.);
                const FVector Across=FVector::CrossProduct(Normal,Tangent);
                const int32 K=Facets.V.Num();
                for(int32 Index:{A,B,C}){
                    const FVector Delta=Roof.V[Index]-FVector(Mid,Base);
                    const FVector2D UV((Delta|Tangent)*.01,(Delta|Across)*.01);
                    Facets.Vertex(Roof.V[Index],Normal,PhotoRoof?Roof.UV[Index]:UV,Roof.C[Index],Tangent);
                    Facets.Aux.Emplace(RoofFinish*256.+Design.Seed%255u+1.,double(Design.Accent));
                }
                Facets.I.Append({K,K+1,K+2});
            }
            if(!Facets.I.IsEmpty())Roof=MoveTemp(Facets);
        }

        if(!Measured&&!LegacyHidden&&!PhotoRoof){
            constexpr double CellSize=16000.;
            const FIntPoint Cell(FMath::FloorToInt(Mid.X/CellSize),FMath::FloorToInt(Mid.Y/CellSize));
            auto& Batch=Tile.PendingProvisional.FindOrAdd(Cell);
            if(!Batch){
                Batch=MakeShared<FProvisionalCityBatch>();
                const double Now=FPlatformTime::Seconds();
                Batch->ReadyAt=Now+NRCityPublish::BatchHoldSeconds;
                if(const auto* History=Tile.EarlyCityDeadlines.Find(Cell)){
                    if(History->ReadyAt>Now){Batch->ReadyAt=History->ReadyAt;Batch->ReleasedRows=History->ReleasedRows;}
                    Tile.EarlyCityDeadlines.Remove(Cell);
                }
            }
            Batch->Roof.Append(MoveTemp(Roof));Batch->Walls.Append(MoveTemp(Walls));Batch->FaceData.Append(MoveTemp(FacadeData));
            Batch->UpperGlazing.Append(MoveTemp(UpperGlazing));Batch->Plans.Add(MoveTemp(House));
            Batch->AnchorSum+=Mid;++Batch->Rows;if(NearRow!=INDEX_NONE)++Batch->Near;else if(bForward)++Batch->Forward;
            continue;
        }
        const FString BuildingMatch=SourceFootprint;
        FString BuildingSourceId;
        if(!BuildingMatch.IsEmpty()){
            (*O)->TryGetStringField(TEXT("id"),BuildingSourceId);
            if(BuildingSourceId.Len()>160)BuildingSourceId.Reset();
            const auto* Existing=RegionalBuildings.Find(BuildingMatch);
            if(Existing&&Existing->Mesh.IsValid()&&!BuildingSourceId.IsEmpty()&&Existing->SourceId==BuildingSourceId&&
               Existing->Mesh->ComponentHasTag(TEXT("NRVisibleMappedBase"))&&
               Tile.Actors.ContainsByPredicate([&](const TWeakObjectPtr<AActor>& Actor){return Actor.Get()==Existing->Mesh->GetOwner();}))
                continue;
        }
        auto* Mesh=MakeMesh(GetWorld());if(!Mesh)continue;
        Mesh->bUseAsyncCooking=true;Mesh->SetCastShadow(false);Mesh->SetCullDistance(Measured?180000.f:90000.f);
        Mesh->ComponentTags.Add(TEXT("NRMappedBuilding"));
        if(!Measured)Mesh->ComponentTags.Add(TEXT("NRProvisionalBuilding"));
        if(SurveyModel)Mesh->ComponentTags.AddUnique(TEXT("NROpenShape"));
        if(!LegacyHidden)Mesh->ComponentTags.Add(TEXT("NRVisibleMappedBase"));
                Roof.Section(Mesh,0,Measured||!LegacyHidden);
        const TArray<FVector2D> EmptyUV;
        Mesh->CreateMeshSection_LinearColor(1,Walls.V,Walls.I,Walls.N,Walls.UV,FacadeData,EmptyUV,EmptyUV,Walls.C,Walls.T,Measured||!LegacyHidden);
        if(SurfaceMaterial){Mesh->SetMaterial(0,SurfaceMaterial);Mesh->SetMaterial(1,MappedFacadeMaterial?MappedFacadeMaterial.Get():SurfaceMaterial.Get());}
        if(!PhotoRoof&&CityRoofMaterial)Mesh->SetMaterial(0,CityRoofMaterial);
        if(CityGlassMaterial&&!UpperGlazing.I.IsEmpty()){
            UpperGlazing.Section(Mesh,2,false);Mesh->SetMaterial(2,CityGlassMaterial);
        }
        NRImpact::Register(Mesh,NRImpact::EPart::Wall,1);
        if(Mesh->GetNumSections()>2)NRImpact::Register(Mesh,NRImpact::EPart::Glass,2);
        if(SurveyModel){
            FVector2D Anchor=Mid;
            if(const auto* V=(*O)->Values.Find(TEXT("openAnchor"))){
                FVector2D Sample;if(Point(*V,Sample)&&FVector2D::DistSquared(Mid,Sample)<FMath::Square(180000.))Anchor=Sample;
            }
            if(!OpenVolumes)OpenVolumes=MakeShared<FOpenVolumes>();
            OpenVolumes->Register(**O,FVector(Anchor,Base),Section,Mesh);
        }
        if(!LegacyHidden&&CityStudio)CityStudio->Add(MoveTemp(House),Mesh);
        Mesh->SetMeshSectionVisible(0,!LegacyHidden);Mesh->SetMeshSectionVisible(1,!LegacyHidden);
        if(!Measured&&LegacyHidden)Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        if(!LegacyHidden){if(Measured)++Tile.VisibleMeasured;else ++Tile.VisibleProvisional;if(NearRow!=INDEX_NONE)++Tile.NearMade;else if(bForward)++Tile.ForwardMade;}
        if(PhotoRoof){
            Mesh->ComponentTags.Add(TEXT("NRRegionalPhotoRoof"));
            RoofBindings.FindOrAdd(Section).Add({Mesh,0});
            const bool SourceReady=PhotoTiles.ContainsByPredicate([&](const FPhotoTile& P){
                return P.Section==Section&&P.DisplayedPixels>=512&&!P.Attribution.IsEmpty();
            });
            if(SourceReady)if(auto* Entry=ResidentPhotoMaterials.Find(Section))if(IsValid(Entry->Get())){
                Mesh->SetMaterial(0,Entry->Get());Mesh->SetMeshSectionVisible(0,true);
                if(++RegionalPhotoRoofs==1||RegionalPhotoRoofs%128==0)
                    UE_LOG(LogTemp,Display,TEXT("NightRelay city mapped roofs with resident orthophoto %d (no facade claim)"),RegionalPhotoRoofs);
            }
        }
        Tile.Actors.Add(Mesh->GetOwner());if(!Measured)continue;++Tile.MappedObstacles;
        if(LastWarpAccepted>0.&&!bWarpSourceLogged){
            bWarpSourceLogged=true;const double VisibleAt=FPlatformTime::Seconds();
            UE_LOG(LogTemp,Display,TEXT("NightRelay warp first mapped collision: after-request=%.0f ms after-ground=%.0f ms provenance=%s"),
                (VisibleAt-LastWarpAccepted)*1000.,(VisibleAt-SceneGroundReady)*1000.,*Provenance);
        }
        if(!BuildingMatch.IsEmpty()){
            const auto* Prior=RegionalBuildings.Find(BuildingMatch);
            if(!Prior||!Prior->Mesh.IsValid())RegionalBuildings.Add(BuildingMatch,FRegionalBuildingBinding{Mesh,MoveTemp(BuildingSourceId)});
            else if(Prior->Mesh.Get()!=Mesh){AmbiguousRegionalBuildings.Add(BuildingMatch);InvalidateCompositeSection(Section);}
        }

    }
}

namespace {
constexpr double Tiles=16384.;
FVector2D Mercator(double Lat,double Lon){Lat=FMath::Clamp(Lat,-85.,85.);return FVector2D((Lon+180.)/360.*Tiles,(1.-std::asinh(std::tan(FMath::DegreesToRadians(Lat)))/PI)*.5*Tiles);}
FVector2D LatLon(double X,double Y){return FVector2D(FMath::RadiansToDegrees(std::atan(std::sinh(PI*(1.-2.*Y/Tiles)))),FMath::Fmod(FMath::Fmod(X,Tiles)+Tiles,Tiles)/Tiles*360.-180.);}
}
bool ANRGameMode::BuildLocalRegion(const FString& File,bool Fallback,TSharedPtr<FJsonObject> Prepared){
    auto* W=GetWorld();auto* Cube=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube"));if(!W||!Cube)return false;
    TSet<AActor*> Before;for(TActorIterator<AActor> It(W);It;++It)Before.Add(*It);
    auto* Roads=Instances(W,Cube,false);auto* Buildings=Instances(W,Cube,true);
    if(auto* M=NamedMaterial(TEXT("M_Road")))Roads->SetMaterial(0,M);
    bImported=LoadRegion(Roads,Buildings,File,Prepared);
    if(!bImported&&Fallback){auto* Ground=Instances(W,Cube,true);Box(Ground,FVector(0,0,-100),FVector(250000,250000,200));}
    for(TActorIterator<AActor> It(W);It;++It)if(!Before.Contains(*It))RegionActors.Add(*It);
    if(bImported&&File==FPaths::Combine(WorldDir(),TEXT("region.json")))TrackLoadedWindow(File);
    return bImported;
}
void ANRGameMode::TrackLoadedWindow(const FString& File){
    LoadedWindowBytes=IFileManager::Get().FileSize(*File);
    LoadedWindowStamp=IFileManager::Get().GetTimeStamp(*File);
    LoadedWindowEpoch=RegionEpoch;
}
void ANRGameMode::ClearRegion(bool KeepTraffic,bool CarryRide){
    LastEarlyCityPublish=-1.;
#if !UE_BUILD_SHIPPING
    CityPublishAuditStart=-1.;
#endif
OpenHeights.Reset();OpenSurveys.Reset();NewOpenHeights.Reset();ReliefFocus.Reset();NextReliefAt=0.;
    if(OpenVolumes){OpenVolumes->Clear();OpenVolumes.Reset();}
    Grove.Clear();ClearNature();ClearCityArchitecture();CityGroundMaterials.Empty();ClearVerifiedTunnelMouths();ClearCompositeWorld();ClearRoadPaint();ClearMappedRoadFixtures();RegionalBuildings.Empty();AmbiguousRegionalBuildings.Empty();++RegionEpoch;StopPrefetch();ClearNearPhoto();if(EnrichWorker.IsValid()){if(FPlatformProcess::IsProcRunning(EnrichWorker))FPlatformProcess::TerminateProc(EnrichWorker,true);FPlatformProcess::CloseProc(EnrichWorker);EnrichWorker=FProcHandle();IFileManager::Get().Delete(*EnrichFile);if(!bEnrichPreviewScheduled)IFileManager::Get().Delete(*(EnrichFile+TEXT(".preview")));}PrefetchX=PrefetchY=-1;bPrefetchReady=false;NextPrefetch=0;ActionRoad.Clear();
    if(CarryRide)TransitScene.HoldForRebase();
    else {TransitScene.Clear();TransitRevision=0;TransitRuntime.Clear();}
    if(!KeepTraffic){if(TrafficLighting)TrafficLighting->Clear();TrafficRuntime.Clear();if(ParkedFleet)ParkedFleet->Clear();}
    PedestrianRuntime.Clear();
#if NR_WITH_MASS
    if(auto* Mass=GetWorld()->GetSubsystem<UNRMassTrafficSubsystem>())Mass->SetGraph(FString());
#endif
    if(auto* PC=Cast<ANRVehicleController>(GetWorld()->GetFirstPlayerController()))PC->OnLocalRegionChange();
    PendingBuildings.Empty();LastGbaRevision.Empty();SceneDone.Empty();SceneRetry.Empty();SceneEvidence.Empty();NextEnrich=0;NextGba=0;NextLivePhoto=0;
    for(auto& Pair:ObjectTiles)ReleaseObjects(Pair.Key);ResetDeckWindow();ObjectTiles.Empty();++MapNameEpoch;BuildingMapNames.Reset();PlaceMapNames.Reset();++MapNameEpoch;PlaceTileBuildingNames.Reset();FacilityCredit.Empty();NextLocalMapPlaces=0;
    for(auto& Pair:TerrainTiles)if(IsValid(Pair.Value.Get()))Pair.Value->GetOwner()->Destroy();TerrainTiles.Empty();FarTerrain.Empty();for(auto& Pair:WaterVisualActors)if(IsValid(Pair.Value.Get()))Pair.Value->Destroy();WaterVisualActors.Empty();WaterPatches.Reset();WaterVisualDone.Empty();RiverBedsApplied.Empty();WaterVisualNext=0;TerrainDatum.Empty();
    for(auto& Pair:VegetationActors)if(IsValid(Pair.Value.Get()))Pair.Value->Destroy();VegetationActors.Empty();LandscapeBuilt.Reset();LandscapeLegacy.Reset();LandscapePending.Reset();LandscapeCounts.Reset();LandscapeNext=0.;
    for(auto& A:RegionActors)if(IsValid(A.Get()))A->Destroy();RegionActors.Empty();
    ClearTerrainBakes();CancelRoadPublication();RoadFormation.Reset();GradedSections.Reset();LocalRoadGrade.Reset();TransportGrade.Reset();TransportSections.Reset();
    Heights.Empty();CollisionHeights.Empty();Plants.Empty();PhotoTiles.Empty();ResidentPhotoMaterials.Empty();if(PhotoCancel)PhotoCancel->store(true);PendingPhotoMesh.Reset();WarpPhotoPrimeDest.Reset();bWarpPhotoPrimed=false;RoofBindings.Empty();SuppressedRegionalRoofs.Empty();SuppressedRegionalWalls.Empty();RegionalPhotoRoofs=0;GridN=0;RegionSize=0;StartPosition=FVector(0,0,250);bPhotoDisplayed=false;bGsiPhotoDisplayed=false;DetailAttribution.Empty();TerrainSource.Empty();VectorSource.Empty();CenterX=CenterY=-1;
}
FVector2D ANRGameMode::GeographicPosition(const FVector& P) const {
    #if NR_WITH_CESIUM
    if(auto* Geo=Cast<ACesiumGeoreference>(EarthGeo.Get())){auto LL=Geo->TransformUnrealPositionToLongitudeLatitudeHeight(P);return FVector2D(LL.Y,LL.X);}
#endif
    if(bTunnelLocalGeo){const FVector2D LL=TunnelGeoOrigin+TunnelGeoEast*(P.Y/100.)+TunnelGeoNorth*(P.X/100.);return {LL.Y,LL.X};}
    if(CenterX<0||RegionSize<=0)return FVector2D(CenterLat,CenterLon);
    const double Span=RegionSize*100./TileWidth;return LatLon(CenterX+.5+P.Y/Span,CenterY+.5-P.X/Span);
}
bool ANRGameMode::TryMapPlayerLocation(const APawn* Pawn,FVector2D& Location,FVector2D& Ahead,bool& bHasHeading) const {
    bHasHeading=false;
    if(!IsValid(Pawn)||Pawn->GetWorld()!=GetWorld())return false;
    // GeographicPosition's unlocked fallback is useful to start streaming,
    // but is not evidence that the player is at that fallback coordinate.
    if(bEarthPreview){
#if NR_WITH_CESIUM
        if(!IsValid(EarthGeo.Get())||((bEarthLanding||!bObservedGroundReady)))return false;
#else
        return false;
#endif
    }else if(!HasTerrain()||CenterX<0||CenterY<0||TileWidth<=0||!FMath::IsFinite(RegionSize)||RegionSize<=0.)return false;
    const FVector Pos=Pawn->GetActorLocation();
    if(Pos.ContainsNaN())return false;
    Location=GeographicPosition(Pos);
    if(!NRMapProjection::validGeo({Location.X,Location.Y}))return false;
    const FVector ActorFront=Pawn->GetActorForwardVector();
    if(!ActorFront.ContainsNaN()&&!ActorFront.IsNearlyZero()){
        // Transform a short baseline beside the actual pawn. A fixed yaw
        // offset is not valid after switching between local and globe axes.
        Ahead=GeographicPosition(Pos+ActorFront*1000.);
        bHasHeading=NRMapProjection::validGeo({Ahead.X,Ahead.Y});
    }
    return true;
}
bool ANRGameMode::RequestRegion(double Lat,double Lon,bool Warp,bool Detail,bool PreferObserved,bool SceneCacheRefresh){
    if(!FMath::IsFinite(Lat)||!FMath::IsFinite(Lon)||FMath::Abs(Lat)>84.99||Lon< -180||Lon>180){
        RuntimeStatus=TEXT("この緯度・経度は地図の範囲外です");return false;
    }
    if(Lon==180.)Lon=-180.;
    if(!Warp){
        if(IsMapBusy()||bWarpQueued||AtHome()||InsideBuilding()||InShop())return false;
        if(auto* Pilot=GetWorld()->GetFirstPlayerController();Pilot&&Cast<ANRTransportPawn>(Pilot->GetPawn()))return false;
        if(TransitScene.IsRiding()&&(Detail||PreferObserved||SceneCacheRefresh||bTunnelLocalGeo))return false;
    }else if(IsMapBusy()){
        // Last explicit destination wins, including a pending auto-refresh held by a lift or a tunnel.
        bWarpQueued=true;QueuedDestination=FVector2D(Lat,Lon);
        bQueuedObserved=PreferObserved;bQueuedDetail=Detail;
        RuntimeStatus=TEXT("新しい移動先を受け付けました");return true;
    }
    if(Warp){
        auto* PC=GetWorld()->GetFirstPlayerController();
        auto* VC=Cast<ANRVehicleController>(PC);
        auto* Car=PC?Cast<ANRPlayerRoadPawn>(PC->GetPawn()):nullptr;
        FVector Dest;
        if(Car&&Car->CanExit()&&(!VC||!VC->AtCarDoor())&&!bEarthPreview&&LocalPosition(FVector2D(Lat,Lon),Dest)){
            const double Limit=RegionSize*50.-500.;
            FTransform Landing;
            const double Yaw=Car->GetActorRotation().Yaw;
            for(double Radius:{0.,350.,700.,1050.,1600.,2200.})for(int32 Direction=0;Direction<(Radius>0.?8:1);++Direction){
                const double A=Direction*UE_DOUBLE_PI*.25;
                FVector P=Dest+FVector(Radius*FMath::Cos(A),Radius*FMath::Sin(A),0.);
                if(FMath::Max(FMath::Abs(P.X),FMath::Abs(P.Y))>=Limit)continue;
                P.Z=GroundHeight(P.X,P.Y);
                if(!ANRPlayerRoadPawn::SupportedSpawn(GetWorld(),P,Yaw,Car,0,Landing,true))continue;
                Car->CompleteRoadWarp(Landing);
                RuntimeStatus=TEXT("Vehicle warped | destination road and vehicle clearance verified");
                return true;
            }
            // Continue on foot when the destination cannot accept a car.
        }
    }
#if NR_WITH_CESIUM
    if(bEarthPreview&&Warp&&(Detail||PreferObserved)){
        if(!ReleaseForWarp())return false;
        BeginEarthLanding(Lat,Lon);return true;
    }
    if(bAllowObservedPreview&&!bEarthPreview&&Warp&&PreferObserved&&OverrideCovers(Lat,Lon)){
        auto* PC=GetWorld()->GetFirstPlayerController();
        if(PC&&Cast<ANRCharacter>(PC->GetPawn())&&!TransitScene.IsRiding()&&StartEarthPreview(true,Lat,Lon)){
            ReleaseForWarp();ClearRegion();bEarthPreview=true;bInitialRequest=true;BeginEarthLanding(Lat,Lon);return true;
        }
    }
#endif
#if PLATFORM_DESKTOP
    const FString Node=FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_NODE")),Script=FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_MAP_WORKER"));
    StopPrefetch();
    if(Warp&&!SceneCacheRefresh&&!bEarthPreview&&!bTunnelLocalGeo&&HasTerrain()&&TileWidth>=3){
        auto* PC=GetWorld()->GetFirstPlayerController();
        if(PC&&PC->GetPawn()){
            FVector Dest;
            if(LocalPosition(FVector2D(Lat,Lon),Dest)){
                const double Span=RegionSize*100./TileWidth;
                const int32 TX=FMath::FloorToInt(Dest.Y/Span+TileWidth*.5);
                const int32 TY=FMath::FloorToInt(-Dest.X/Span+TileWidth*.5);
                const int32 Sec=TY*TileWidth+TX;
                const double Limit=RegionSize*50.-500.;
                if(TX>=0&&TX<TileWidth&&TY>=0&&TY<TileWidth&&FMath::Abs(Dest.X)<Limit&&FMath::Abs(Dest.Y)<Limit&&
                   TerrainTiles.Contains(Sec)&&!FarTerrain.Contains(Sec)){
                    auto* Walker=ReleaseForWarp();if(!Walker)return false;
                    Dest=WarpLanding(Walker,Dest);
                    if(auto* Move=Walker->GetCharacterMovement()){
                        Move->StopMovementImmediately();Move->bForceNextFloorCheck=true;
                    }
                    Walker->SetActorLocation(Dest,false,nullptr,ETeleportType::TeleportPhysics);
                    StreamTerrain(FVector2D(Dest.X,Dest.Y),true);
                    SceneGroundReady=FPlatformTime::Seconds();
                    LastWarpAccepted=SceneGroundReady;bWarpSourceLogged=false;bWarpCompositeLogged=false;
                    NextRequest=SceneGroundReady+15.;
                    RuntimeStatus=TEXT("Destination ready | existing loaded region retained (zero rebuild)");
                    UE_LOG(LogTemp,Display,TEXT("NightRelay in-region warp retained loaded world | section %d | %.5f, %.5f"),Sec,Lat,Lon);
                    return true;
                }
            }
        }
    }
    if(!FPaths::FileExists(Node)||!FPaths::FileExists(Script)){RuntimeStatus=TEXT("Map worker missing: start via Universal Manager");return false;}
    FString Id=FGuid::NewGuid().ToString(EGuidFormats::Digits);Candidate=FPaths::Combine(WorldDir(),TEXT("runtime"),Id+TEXT(".json"));
    // Load the complete 3x3 window directly on cross-region warp instead of flashing a throwaway 1x1 world and wiping again.
    FString Args=FString::Printf(TEXT("\"%s\" %.9f %.9f %s %s"),*Script,Lat,Lon,*Id,SceneCacheRefresh?TEXT("refresh-scene"):(!HasTerrain()?TEXT("fast"):TEXT("auto")));
    uint32 PID=0;Worker=FPlatformProcess::CreateProc(*Node,*Args,false,true,true,&PID,0,nullptr,nullptr);
    if(!Worker.IsValid()){RuntimeStatus=TEXT("Map worker failed to start");return false;}
    RequestedLat=Lat;RequestedLon=Lon;bWarpRequest=Warp;bSceneCacheRefresh=SceneCacheRefresh;RequestStarted=FPlatformTime::Seconds();RuntimeStatus=TEXT("Loading destination terrain and cached details...");return true;
#else
    RuntimeStatus=TEXT("Native mobile map worker not connected yet");return false;
#endif
}
void ANRGameMode::PollRegion(){
    if(bWarpQueued){
        if(Worker.IsValid()){
            if(FPlatformProcess::IsProcRunning(Worker)&&FPlatformTime::Seconds()-RequestStarted<360.)return;
            if(FPlatformProcess::IsProcRunning(Worker))FPlatformProcess::TerminateProc(Worker,true);
            FPlatformProcess::CloseProc(Worker);Worker=FProcHandle();
        }
        if(RegionRead.IsValid()){
            if(!RegionRead.IsReady())return;
            RegionRead.Get();RegionRead=TFuture<FRegionReadResult>();
        }
        if(!Candidate.IsEmpty()){IFileManager::Get().Delete(*Candidate);IFileManager::Get().Delete(*(Candidate+TEXT(".error")));}
        bWarpQueued=false;
        RequestRegion(QueuedDestination.X,QueuedDestination.Y,true,bQueuedDetail,bQueuedObserved);
        return;
    }
    if(Worker.IsValid()){
        if(FPlatformProcess::IsProcRunning(Worker)){if(FPlatformTime::Seconds()-RequestStarted<360){RuntimeStatus=FString::Printf(TEXT("Loading map... %d s | previous terrain retained"),int32(FPlatformTime::Seconds()-RequestStarted));return;}FPlatformProcess::TerminateProc(Worker,true);}
        int32 Code=-1;FPlatformProcess::GetProcReturnCode(Worker,&Code);FPlatformProcess::CloseProc(Worker);Worker=FProcHandle();NextRequest=FPlatformTime::Seconds()+15.;
        if(Code!=0){FString Err;FFileHelper::LoadFileToString(Err,*(Candidate+TEXT(".error")));RuntimeStatus=TEXT("Map unavailable; previous region retained. ")+Err.Left(160);IFileManager::Get().Delete(*(Candidate+TEXT(".error")));IFileManager::Get().Delete(*Candidate);return;}
        const FString File=Candidate;
        const FString ActiveWindow=FPaths::Combine(WorldDir(),TEXT("region.json"));
        const FDateTime ExpectedStamp=LoadedWindowStamp;
        const int64 ExpectedBytes=LoadedWindowBytes;
        const bool bCheckEqual=bWarpRequest&&LoadedWindowEpoch==RegionEpoch&&ExpectedBytes>0&&ExpectedBytes<=32*1024*1024;
        const int32 OldCenterX=CenterX,OldCenterY=CenterY,OldGrid=GridN;
        const double OldSpan=RegionSize,OldLat=CenterLat,OldLon=CenterLon;
#if !UE_BUILD_SHIPPING
        const bool bSceneIdentityReference=FApp::IsUnattended()&&FParse::Param(FCommandLine::Get(),TEXT("NRWarpSceneIdentityReference"))&&
            !FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_WORLD_DIR")).IsEmpty()&&
            !FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_SAVE_DIR")).IsEmpty();
#else
        constexpr bool bSceneIdentityReference=false;
#endif
        RegionReadEpoch=RegionEpoch;
        RegionRead=Async(EAsyncExecution::ThreadPool,[File,ActiveWindow,ExpectedStamp,ExpectedBytes,bCheckEqual,
            OldCenterX,OldCenterY,OldGrid,OldSpan,OldLat,OldLon,bSceneIdentityReference]()->FRegionReadResult{
            FString Text;TSharedPtr<FJsonObject> Root;const auto Size=IFileManager::Get().FileSize(*File);
            if(Size<=0||Size>32*1024*1024||!FFileHelper::LoadFileToString(Text,*File)||!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),Root)||!Root.IsValid())return {};
            const TSharedPtr<FJsonObject>* Terrain=nullptr;const TArray<TSharedPtr<FJsonValue>>* A=nullptr;double N=0,S=0,Schema=0;
            if(!Root->TryGetNumberField(TEXT("schema"),Schema)||Schema!=1||!Root->TryGetObjectField(TEXT("terrain"),Terrain)||!Terrain||!Terrain->IsValid()||!(*Terrain)->TryGetNumberField(TEXT("n"),N)||!FMath::IsFinite(N)||N<2||N>321||N!=int32(N)||!Root->TryGetNumberField(TEXT("size"),S)||!FMath::IsFinite(S)||S<10||S>15000||!(*Terrain)->TryGetArrayField(TEXT("heights"),A)||A->Num()!=int32(N*N))return {};
            for(auto& H:*A){double V;if(!H.IsValid()||!H->TryGetNumber(V)||!FMath::IsFinite(V)||V< -12000||V>10000)return {};}
            const TSharedPtr<FJsonObject>* Tile=nullptr;double X=0,Y=0,Z=0,Lat=0,Lon=0;if(!Root->TryGetObjectField(TEXT("tile"),Tile)||!Tile||!Tile->IsValid()||!(*Tile)->TryGetNumberField(TEXT("x"),X)||!(*Tile)->TryGetNumberField(TEXT("y"),Y)||!(*Tile)->TryGetNumberField(TEXT("z"),Z)||Z!=14||!FMath::IsFinite(X)||!FMath::IsFinite(Y)||X<0||Y<0||X>=16384||Y>=16384||X!=int32(X)||Y!=int32(Y)||!Root->TryGetNumberField(TEXT("lat"),Lat)||!Root->TryGetNumberField(TEXT("lon"),Lon)||!NRReality::ValidLocation(Lat,Lon))return {};
            const TSharedPtr<FJsonObject>* Rules=nullptr;double RuleVersion=0;if((*Terrain)->TryGetObjectField(TEXT("conditioning"),Rules)&&Rules&&Rules->IsValid()&&(*Rules)->TryGetNumberField(TEXT("version"),RuleVersion)&&RuleVersion==1)return {};bool bEqual=false;
            // Decline a second parse for a recentered or differently sampled window.
            const bool bSameFrame=X==OldCenterX&&Y==OldCenterY&&N==OldGrid&&
                S==OldSpan&&Lat==OldLat&&Lon==OldLon;
            if(bCheckEqual&&bSameFrame&&(!bSceneIdentityReference||Size==ExpectedBytes)&&
                IFileManager::Get().FileSize(*ActiveWindow)==ExpectedBytes&&IFileManager::Get().GetTimeStamp(*ActiveWindow)==ExpectedStamp){
                FString ActiveText;
                if(FFileHelper::LoadFileToString(ActiveText,*ActiveWindow)){
                    bEqual=Text.Equals(ActiveText,ESearchCase::CaseSensitive);
                    if(!bEqual&&!bSceneIdentityReference){
                        bEqual=NRWarpDiagnosticIdentity::same(
                            std::basic_string_view<TCHAR>(*Text,Text.Len()),
                            std::basic_string_view<TCHAR>(*ActiveText,ActiveText.Len()),
                            std::basic_string_view<TCHAR>(TEXT("\"runtimeWarnings\"")));
                    }
                    bEqual=bEqual&&IFileManager::Get().GetTimeStamp(*ActiveWindow)==ExpectedStamp&&
                        IFileManager::Get().FileSize(*ActiveWindow)==ExpectedBytes;
                }
            }
            return {MoveTemp(Root),bEqual};});RuntimeStatus=TEXT("Validating region on worker thread");return;
    }
    if(!RegionRead.IsValid()||!RegionRead.IsReady())return;
    if(!bWarpRequest&&RegionReadEpoch==RegionEpoch){
        if(TransitScene.InDoorway())return;
        if(auto* Control=Cast<ANRVehicleController>(GetWorld()->GetFirstPlayerController())){
            if(Control->AtCarDoor())return;
            if(auto* Person=Cast<ANRCharacter>(Control->GetPawn());Person&&!TransitScene.IsRiding()&&Person->HandlingDoor())return;
        }
        if(!bWarpRequest&&(InShop()||AtHome()||InsideBuilding()))return;
    }
    // Both mouths are in the current window. Keep this collision mesh until
    // the journey ends, even if the next window cuts off the far portal.
    if(!TransitScene.IsRiding()&&!bWarpRequest&&(!BoreFloors.IsEmpty()||!CorridorGraph.Railway.Floors.IsEmpty())&&RegionReadEpoch==RegionEpoch){
        if(auto* Local=GetWorld()->GetFirstPlayerController())if(const APawn* Rider=Local->GetPawn()){
            double Floor=0.;
            const auto Pos=Rider->GetActorLocation();
            if(BoreFloorNear(Pos,Floor)&&Pos.Z<GroundHeight(Pos.X,Pos.Y)-35.)return;
        }
    }
    FRegionReadResult Result=RegionRead.Get();RegionRead=TFuture<FRegionReadResult>();
    if(RegionReadEpoch!=RegionEpoch){IFileManager::Get().Delete(*Candidate);RuntimeStatus=TEXT("Stale region result discarded");return;}
    TSharedPtr<FJsonObject> Root=MoveTemp(Result.Root);
    bool UsesNC=false;if(Root.IsValid())Root->TryGetBoolField(TEXT("usesNoncommercial"),UsesNC);if(!Root.IsValid()||(UsesNC&&FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_NONCOMMERCIAL"))==TEXT("0"))){RuntimeStatus=TEXT("Invalid destination terrain; previous region retained");IFileManager::Get().Delete(*Candidate);return;}
    auto* PC=GetWorld()->GetFirstPlayerController();APawn* Pawn=PC ? static_cast<APawn*>(PC->GetPawn()) : nullptr;
    if(bWarpRequest){
        Pawn=ReleaseForWarp();
        if(!Pawn){RuntimeStatus=TEXT("移動するプレイヤーがいません");IFileManager::Get().Delete(*Candidate);return;}
    }
    FVector Old=Pawn?Pawn->GetActorLocation():FVector::ZeroVector;FVector2D Dest=bWarpRequest?FVector2D(RequestedLat,RequestedLon):GeographicPosition(Old);
#if !UE_BUILD_SHIPPING
    static const bool bRetainWarpReference=FApp::IsUnattended()&&FParse::Param(FCommandLine::Get(),TEXT("NRRetainWarpReference"))&&
        !FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_WORLD_DIR")).IsEmpty()&&
        !FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_SAVE_DIR")).IsEmpty();
#else
    constexpr bool bRetainWarpReference=false;
#endif
    if(bWarpRequest&&!bRetainWarpReference&&Result.bEqualToCurrent&&LoadedWindowEpoch==RegionEpoch&&
        HasTerrain()&&!bEarthPreview&&!bTunnelLocalGeo&&!TransitScene.IsRiding()&&!InShop()&&!AtHome()&&!InsideBuilding()&&
        !Root->HasField(TEXT("measuredLocalGeo"))){
        const FString Active=FPaths::Combine(WorldDir(),TEXT("region.json"));
        FVector Position;
        if(auto* WalkingPawn=Cast<ANRCharacter>(Pawn);WalkingPawn&&LocalPosition(Dest,Position)&&
            IFileManager::Get().GetTimeStamp(*Active)==LoadedWindowStamp&&
            IFileManager::Get().FileSize(*Active)==LoadedWindowBytes){
            StreamTerrain(FVector2D(Position.X,Position.Y),true);
            const double Width=RegionSize*100./TileWidth;
            const int32 X=FMath::Clamp(FMath::FloorToInt(Position.Y/Width+TileWidth*.5),0,TileWidth-1);
            const int32 Y=FMath::Clamp(FMath::FloorToInt(-Position.X/Width+TileWidth*.5),0,TileWidth-1);
            const int32 Id=Y*TileWidth+X;
            if(const auto* Mesh=TerrainTiles.Find(Id);Mesh&&IsValid(Mesh->Get())&&!FarTerrain.Contains(Id)){
                Position=WarpLanding(WalkingPawn,Position);
                WalkingPawn->GetCharacterMovement()->StopMovementImmediately();
                WalkingPawn->SetActorLocation(Position,false,nullptr,ETeleportType::TeleportPhysics);
                IFileManager::Get().Delete(*Candidate);
                SceneGroundReady=FPlatformTime::Seconds();
                LastWarpAccepted=RequestStarted;bWarpSourceLogged=false;bWarpCompositeLogged=false;
                NextRequest=SceneGroundReady+(TileWidth==1?18.:15.);bInitialRequest=true;
                RuntimeStatus=TEXT("Destination ready | existing terrain and detail retained");
                AuditWarpReady(Dest,WalkingPawn,true);
                return;
            }
        }
    }
    const bool bRefreshHeldTerrain=bSceneCacheRefresh;const bool bHadInitialMap=bInitialRequest;
    if(bRefreshHeldTerrain){
        const TSharedPtr<FJsonObject>* RefreshTile=nullptr;const TSharedPtr<FJsonObject>* RefreshWindow=nullptr;
        double X=-1,Y=-1,Width=-1,Generation=0,Size=0;
        if(!HasTerrain()||bEarthPreview||bTunnelLocalGeo||Cast<ANRTransportPawn>(Pawn)||TransitScene.IsRiding()||
           !Root->TryGetNumberField(TEXT("sceneDetailGeneration"),Generation)||Generation!=5.||
           !Root->TryGetNumberField(TEXT("size"),Size)||!FMath::IsNearlyEqual(Size,RegionSize,0.001)||
           !Root->TryGetObjectField(TEXT("tile"),RefreshTile)||!RefreshTile||!RefreshTile->IsValid()||
           !(*RefreshTile)->TryGetNumberField(TEXT("x"),X)||!(*RefreshTile)->TryGetNumberField(TEXT("y"),Y)||X!=CenterX||Y!=CenterY||
           !Root->TryGetObjectField(TEXT("window"),RefreshWindow)||!RefreshWindow||!RefreshWindow->IsValid()||
           !(*RefreshWindow)->TryGetNumberField(TEXT("width"),Width)||Width!=TileWidth){
            RuntimeStatus=TEXT("Scene cache mismatch; previous region retained");IFileManager::Get().Delete(*Candidate);return;
        }
    }
    // A deck profile changes both the visible surface and wheel contact.
    // Use the normal level-preserving handoff for that case. An occupied
    // moving vehicle keeps its live collision until the next region load.
    const TSharedPtr<FJsonObject>* SameTile=nullptr;const TSharedPtr<FJsonObject>* SameWindow=nullptr;
    double SX=-1,SY=-1,SW=-1,SM=-1;
    const bool bSameFrame=!bWarpRequest&&!bEarthPreview&&!bTunnelLocalGeo&&HasTerrain()&&
        Root->TryGetObjectField(TEXT("tile"),SameTile)&&SameTile&&SameTile->IsValid()&&
        (*SameTile)->TryGetNumberField(TEXT("x"),SX)&&SX==CenterX&&(*SameTile)->TryGetNumberField(TEXT("y"),SY)&&SY==CenterY&&
        Root->TryGetObjectField(TEXT("window"),SameWindow)&&SameWindow&&SameWindow->IsValid()&&
        (*SameWindow)->TryGetNumberField(TEXT("width"),SW)&&SW==TileWidth&&
        Root->TryGetNumberField(TEXT("size"),SM)&&FMath::IsNearlyEqual(SM,RegionSize,.001);
    const auto* ParkedCar=Cast<ANRPlayerRoadPawn>(Pawn);
    const auto NextRoadGeometryEvidence=bSameFrame?RoadGeometryEvidence(*Root):std::map<std::string,NRRoadEvidence::Row>{};
    const bool bPreservesRoadEvidence=!bSameFrame||NRRoadEvidence::Preserves(LoadedRoadGeometryEvidence,NextRoadGeometryEvidence);
    const bool bRoadMetadataUpgrade=bSameFrame&&!bRefreshHeldTerrain&&
        !Cast<ANRTransportPawn>(Pawn)&&!TransitScene.IsRiding()&&
        (!ParkedCar||ParkedCar->CanExit())&&NRRoadEvidence::CanReplace(
            bSameFrame,RegionReadEpoch==RegionEpoch,true,LoadedRoadGeometryEvidence,NextRoadGeometryEvidence);
    if(bRoadMetadataUpgrade)UE_LOG(LogTemp,Display,TEXT("NightRelay same-window road evidence improved; publishing road geometry with collision"));
    if(bRefreshHeldTerrain||(bSameFrame&&!bRoadMetadataUpgrade)){
        // The worker refreshes cached building detail for this same coordinate
        // frame. Keep live ground/collision and publish only safe row additions.
        const TArray<TSharedPtr<FJsonValue>>* Rows=nullptr;
        TMap<int32,TArray<TSharedPtr<FJsonValue>>> Fresh;
        if(Root->TryGetArrayField(TEXT("buildings"),Rows)&&Rows)for(const auto& V:*Rows){
            const TSharedPtr<FJsonObject>* O=nullptr;double Index=-1.;
            if(V.IsValid()&&V->TryGetObject(O)&&O&&O->IsValid()&&(*O)->TryGetNumberField(TEXT("tileSection"),Index)&&
               FMath::IsFinite(Index)&&Index>=0.&&Index<TileWidth*TileWidth&&Index==int32(Index))
                Fresh.FindOrAdd(int32(Index)).Add(V);
        }
        int32 Queued=0;
        for(auto& Entry:Fresh)if(!PendingBuildings.Contains(Entry.Key)){Queued+=Entry.Value.Num();PendingBuildings.Add(Entry.Key,MoveTemp(Entry.Value));}
        if(!bPreservesRoadEvidence||!IFileManager::Get().Move(*FPaths::Combine(WorldDir(),TEXT("region.json")),*Candidate,true,true))IFileManager::Get().Delete(*Candidate);
        // The file was replaced while the live scene accepted only an additive subset.
        LoadedWindowEpoch=-1;
        NextRequest=FPlatformTime::Seconds()+30.;
        bInitialRequest=bHadInitialMap;
        UE_LOG(LogTemp,Display,TEXT("NightRelay city same-window cache ready | queued %d buildings | retained %d object tiles"),Queued,ObjectTiles.Num());
        RuntimeStatus=TEXT("Scene cache refreshed; existing world retained");
        return;
    }
    // Retain the occupied level when a geographic stream window changes
    // origin. A car on the roadway below the same bridge stays on the DEM.
    double PreviousFloor=0.;
    const auto* ExistingDriver=Cast<ANRPlayerRoadPawn>(Pawn);
    const bool OnDeck=!bWarpRequest&&!bEarthPreview&&HasTerrain()&&ExistingDriver&&
        RoadFloorNear(ExistingDriver->EstimatedContactPoint(),55.,PreviousFloor);
    const double RoadOffset=OnDeck?PreviousFloor-GroundHeight(Old.X,Old.Y):0.;
    double Clearance=bWarpRequest?250.:FMath::Clamp(Old.Z-GroundHeight(Old.X,Old.Y),200.,5000.);
    if(!bRefreshHeldTerrain&&!bWarpRequest&&!bEarthPreview&&HasTerrain()){const TSharedPtr<FJsonObject>* Tile=nullptr,*Window=nullptr,*Terrain=nullptr;double X=-1,Y=-1,Width=0,N=0;FString NewSource;
        if(Root->TryGetObjectField(TEXT("tile"),Tile)&&Tile&&(*Tile)->TryGetNumberField(TEXT("x"),X)&&(*Tile)->TryGetNumberField(TEXT("y"),Y)&&Root->TryGetObjectField(TEXT("window"),Window)&&Window&&(*Window)->TryGetNumberField(TEXT("width"),Width)&&Root->TryGetObjectField(TEXT("terrain"),Terrain)&&Terrain&&(*Terrain)->TryGetNumberField(TEXT("n"),N)&&(*Terrain)->TryGetStringField(TEXT("source"),NewSource)&&Width==1&&((TileWidth==1&&X==CenterX&&Y==CenterY&&N==GridN&&NewSource==TerrainSource)||NRTerrainGrid::RetainWide(TileWidth,int32(Width),CenterX,CenterY,int32(X),int32(Y),int32(Tiles)))){NextRequest=FPlatformTime::Seconds()+30.;IFileManager::Get().Delete(*Candidate);RuntimeStatus=TEXT("Current ground retained; neighboring tiles not ready");return;}}
    if(!bWarpRequest&&bTunnelLocalGeo){const TSharedPtr<FJsonObject>* ExistingGeo=nullptr;if(Root->TryGetObjectField(TEXT("measuredLocalGeo"),ExistingGeo)&&ExistingGeo&&ExistingGeo->IsValid()){
        const auto *Origin=(*ExistingGeo)->Values.Find(TEXT("origin")),*East=(*ExistingGeo)->Values.Find(TEXT("east")),*North=(*ExistingGeo)->Values.Find(TEXT("north"));
        FVector2D G,E,N;
        if(Origin&&East&&North&&GeoPair(*Origin,G)&&GeoPair(*East,E)&&GeoPair(*North,N)&&G.Equals(TunnelGeoOrigin,1.e-10)&&E.Equals(TunnelGeoEast,1.e-12)&&N.Equals(TunnelGeoNorth,1.e-12)){
            NextRequest=FPlatformTime::Seconds()+30.;IFileManager::Get().Delete(*Candidate);
            UE_LOG(LogTemp,Display,TEXT("NightRelay tunnel: regional reload retained active registered terrain and collision"));return;}}}
    if(IsValid(Pawn)&&!bWarpRequest&&!bEarthPreview&&!bTunnelLocalGeo&&HasTerrain()&&TileWidth>0&&
       !Root->HasField(TEXT("measuredLocalGeo"))){
        using namespace NRBuildingWindowHandoff;
        const double OldEdge=RegionSize*50.-FMath::Max(FMath::Abs(Old.X),FMath::Abs(Old.Y));
        const double Speed=TransitScene.IsRiding()?TransitScene.Motion().Size():Pawn->GetVelocity().Size2D();
        const TSharedPtr<FJsonObject>* ToTile=nullptr,*ToWindow=nullptr;
        double X=-1.,Y=-1.,Width=1.,Meters=0.;
        if(OldEdge>ServiceMargin(Speed)&&Root->TryGetObjectField(TEXT("tile"),ToTile)&&ToTile&&ToTile->IsValid()&&
           (*ToTile)->TryGetNumberField(TEXT("x"),X)&&(*ToTile)->TryGetNumberField(TEXT("y"),Y)&&Root->TryGetNumberField(TEXT("size"),Meters)){
            if(Root->TryGetObjectField(TEXT("window"),ToWindow)&&ToWindow&&ToWindow->IsValid())
                (*ToWindow)->TryGetNumberField(TEXT("width"),Width);
            if(FMath::IsFinite(Width)&&Width>=1.&&Width<=7.&&Width==int32(Width)&&Meters>10.){
                const auto Around=Mercator(Dest.X,Dest.Y);
                const double SpanNew=Meters*100./Width;
                const FVector2D NewProbe((Y+.5-Around.Y)*SpanNew,WrappedTiles(Around.X-(X+.5))*SpanNew);
                const double NewEdge=Meters*50.-FMath::Max(FMath::Abs(NewProbe.X),FMath::Abs(NewProbe.Y));
                if(NewEdge>ProbeCm){
                    const auto CountNear=[](const TArray<TSharedPtr<FJsonValue>>& Rows,const FVector2D& Probe,int32 Cap){
                        int32 Count=0;
                        for(const auto& V:Rows){
                            const TSharedPtr<FJsonObject>* O=nullptr;
                            const TArray<TSharedPtr<FJsonValue>>* Ring=nullptr;FString Evidence;
                            double Height=0.;
                            if(!V.IsValid()||!V->TryGetObject(O)||!O||!O->IsValid()||
                               !(*O)->TryGetArrayField(TEXT("ring"),Ring)||!Ring||Ring->Num()<3||Ring->Num()>2000)continue;
                            const bool Measured=(*O)->TryGetNumberField(TEXT("observedHeight"),Height)&&FMath::IsFinite(Height)&&Height>=1.;
                            const bool Outline=(*O)->TryGetStringField(TEXT("cityFootprintEvidence"),Evidence)&&
                                (Evidence==TEXT("open-geodata-outline-v1")||Evidence==TEXT("overture-licensed-outline-v1")||Evidence==TEXT("openfreemap-odbl-outline-v1"));
                            if(!Measured&&!Outline)continue;
                            FVector2D A;
                            if(Point((*Ring)[0],A)&&(A-Probe).SizeSquared()<=ProbeCm*ProbeCm&&++Count>=Cap)break;
                        }
                        return Count;
                    };
                    int32 OldCount=0,Visual=0;
                    const FVector2D OldProbe(Old.X,Old.Y);
                    const double Half=RegionSize*50./TileWidth;
                    for(const auto& Pair:ObjectTiles){
                        const FVector2D Delta=TileCenter(Pair.Key)-OldProbe;
                        if(FMath::Max(FMath::Abs(Delta.X),FMath::Abs(Delta.Y))>Half+ProbeCm)continue;
                        Visual+=Pair.Value.VisibleMeasured+Pair.Value.VisibleProvisional;
                        if(OldCount<MaxRows)OldCount+=CountNear(Pair.Value.Buildings,OldProbe,MaxRows-OldCount);
                    }
                    const TArray<TSharedPtr<FJsonValue>>* NewRows=nullptr;
                    const int32 NewCount=Root->TryGetArrayField(TEXT("buildings"),NewRows)&&NewRows?CountNear(*NewRows,NewProbe,MaxRows):0;
                    if(ShouldHold({OldEdge,Speed,OldCount,NewCount,Visual,false,true})){
                        NextRequest=FPlatformTime::Seconds()+5.;
                        IFileManager::Get().Delete(*Candidate);
                        RuntimeStatus=TEXT("Previous buildings retained; neighboring map is incomplete");
                        UE_LOG(LogTemp,Display,TEXT("NightRelay handoff retained live buildings | nearby old %d new %d | existing visuals %d"),OldCount,NewCount,Visual);
                        return;
                    }
                }
            }
        }
    }
    const bool CarryTraffic=IsValid(Pawn)&&!bWarpRequest&&!bEarthPreview&&!bTunnelLocalGeo&&RegionSize>0.&&TileWidth>0;
    TArray<NRFormation::FRider> CarriedRiders;
    if(CarryTraffic)SnapshotRoadRiders(CarriedRiders,nullptr);
    if(auto* C=Cast<ACharacter>(Pawn)){
        auto* Move=C->GetCharacterMovement();
        if(!CarryTraffic)Move->StopMovementImmediately();
        else if(Move->IsMovingOnGround()){
            const double Base=C->GetSimpleCollisionHalfHeight();
            const double Gap=Old.Z-GroundHeight(Old.X,Old.Y)-Base;
            if(FMath::Abs(Gap)<=32.)Clearance=Base+FMath::Clamp(Gap,2.2,6.);
        }
    }
    const FVector PreviousOrigin=CarryTraffic?Pawn->GetActorLocation():FVector::ZeroVector;
    const double PreviousMetres=CarryTraffic?RegionSize/TileWidth:1.;
    const bool CarryRide=CarryTraffic&&TransitScene.IsRiding();
    if(CarryRide)Clearance=PreviousOrigin.Z-GroundHeight(PreviousOrigin.X,PreviousOrigin.Y);
    ClearRegion(CarryTraffic,CarryRide);
    if(bWarpRequest&&!FParse::Param(FCommandLine::Get(),TEXT("NRWarpPhotoPrimeReference")))WarpPhotoPrimeDest=Dest;
    const bool bBuilt=BuildLocalRegion(Candidate,true,Root);
    WarpPhotoPrimeDest.Reset();
    if(!bBuilt){
        if(CarryRide)TransitScene.Clear();
        if(CarryTraffic)TrafficRuntime.Clear();
        if(bWarpPhotoPrimed&&PhotoCancel)PhotoCancel->store(true);
        bWarpPhotoPrimed=false;
        RuntimeStatus=TEXT("Destination build failed");IFileManager::Get().Delete(*Candidate);return;
    }
#if NR_WITH_CESIUM
    if(bEarthPreview){ClearWorldContext();if(EarthBuildings)EarthBuildings->Destroy();ClearObservedLayers();EarthRaster=nullptr;EarthRasterCredit.Empty();ClearRetainedGround();if(EarthTerrain)EarthTerrain->Destroy();if(EarthGeo)EarthGeo->Destroy();EarthBuildings=nullptr;EarthTerrain=nullptr;EarthGeo=nullptr;Observed3DSource.Empty();bObservedFullScene=false;bEarthPreview=false;WorldModeNote=TEXT("REALTIME COMPOSITE | regional ground (reference unavailable)");bObservedGroundReady=false;bEarthLanding=false;++EarthLandingSerial;if(auto* C=Cast<ACharacter>(Pawn))C->GetCharacterMovement()->SetMovementMode(MOVE_Walking);}
#endif
    const auto M=Mercator(Dest.X,Dest.Y);const double Span=RegionSize*100./TileWidth;double DX=M.X-(CenterX+.5);if(DX>Tiles*.5)DX-=Tiles;if(DX< -Tiles*.5)DX+=Tiles;
    const double Limit=RegionSize*50-200;FVector P(FMath::Clamp((CenterY+.5-M.Y)*Span,-Limit,Limit),FMath::Clamp(DX*Span,-Limit,Limit),0);if(bTunnelLocalGeo){FVector Exact;if(LocalPosition(Dest,Exact))P=Exact;}P.Z=GroundHeight(P.X,P.Y)+Clearance;
    StreamTerrain(FVector2D(P.X,P.Y),true);FinishPrimedWarpPhoto();Pawn=PC ? static_cast<APawn*>(PC->GetPawn()) : nullptr;
    if(IsValid(Pawn)){
        if(CarryRide&&TileWidth>0){
            TransitScene.Rebase(PreviousOrigin,P,RegionSize/(TileWidth*PreviousMetres));
        }else if(auto* RoadCar=Cast<ANRPlayerRoadPawn>(Pawn)){
            P.Z=GroundHeight(P.X,P.Y);
            if(OnDeck){
                const FVector2D Focus(P);
                const double DeckTileSpan=RegionSize*100./TileWidth;
                // Build the nearest structural segments before the first wheel trace,
                // including the neighbour when the player is on a tile boundary.
                for(auto& Pair:ObjectTiles){
                    const auto Delta=TileCenter(Pair.Key)-Focus;
                    auto& Tile=Pair.Value;
                    if(FMath::Max(FMath::Abs(Delta.X),FMath::Abs(Delta.Y))>DeckTileSpan*.5+1800.||Tile.Roads.IsEmpty())continue;
                    if(!Tile.RoadStaged)StageRoadNetwork(Pair.Key,Tile,Focus);
                    if(Tile.RoadCursor<Tile.Roads.Num())BuildRoadBatch(Tile);
                }
                double RebasedZ=0.;
                if(RoadFloorNear(P+FVector(0.,0.,RoadOffset),145.,RebasedZ))P.Z=RebasedZ;
            }
            RoadCar->RebaseToRoad(P,CarryTraffic&&!bTunnelLocalGeo);
        }else{
            if(auto* C=Cast<ACharacter>(Pawn)){
                if(!CarryTraffic||bTunnelLocalGeo)C->GetCharacterMovement()->StopMovementImmediately();
                C->GetCharacterMovement()->bForceNextFloorCheck=true;
            }
            if(bWarpRequest)if(auto* Walker=Cast<ANRCharacter>(Pawn))P=WarpLanding(Walker,P);
            Pawn->SetActorLocation(P,false,nullptr,ETeleportType::TeleportPhysics);
        }
    }
    if(CarryTraffic){
        if(IsValid(Pawn)&&!bTunnelLocalGeo&&TileWidth>0){
            const double Ratio=RegionSize/(TileWidth*PreviousMetres);
            TrafficRuntime.Rebase(PreviousOrigin,Pawn->GetActorLocation(),Ratio);
            if(ParkedFleet)ParkedFleet->Rebase(PreviousOrigin,Pawn->GetActorLocation(),Ratio);
            RefitRoadRiders(CarriedRiders,true);
        }else{TrafficRuntime.Clear();if(ParkedFleet)ParkedFleet->Clear();}
    }
    // Commit only after the candidate was successfully built; preserve per-tile caches.
    const FString Active=FPaths::Combine(WorldDir(),TEXT("region.json"));
    if(IFileManager::Get().Move(*Active,*Candidate,true,true))TrackLoadedWindow(Active);
    else IFileManager::Get().Delete(*Candidate);
    SceneGroundReady=FPlatformTime::Seconds();
    if(bWarpRequest){LastWarpAccepted=RequestStarted;bWarpSourceLogged=false;bWarpCompositeLogged=false;}
    if(bWarpRequest)AuditWarpReady(Dest,Pawn,false);

    // Allow foreground geometry to arrive before replacing the one-tile
    // reference frame with a wide window that would cancel its workers.
    NextRequest=SceneGroundReady+(TileWidth==1?(bWarpRequest?18.:30.):15.);bInitialRequest=true;
    RuntimeStatus=FString::Printf(TEXT("Terrain ready | %d imagery tiles, %d geometry sections queued"),PhotoTiles.FilterByPredicate([](const FPhotoTile& P){return P.Available;}).Num(),ObjectTiles.Num());
}
void ANRGameMode::AuditWarpReady(const FVector2D& Dest,const APawn* Pawn,bool bRetained){
#if !UE_BUILD_SHIPPING
    if(!FApp::IsUnattended()||!FParse::Param(FCommandLine::Get(),TEXT("NRCityWarpAudit"))||
        FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_SAVE_DIR")).IsEmpty())return;
    CityPublishAuditStart=SceneGroundReady;
    const FVector NowAt=Pawn?Pawn->GetActorLocation():FVector::ZeroVector;
    int32 Existing=0;
    if(CityStudio)for(const auto& Block:CityStudio->Blocks)for(const auto& House:Block.Value.Rows)
        if(House.Source.IsValid()&&FVector2D::DistSquared(House.Center,FVector2D(NowAt))<=9000.*9000.)++Existing;
    UE_LOG(LogTemp,Display,TEXT("NightRelay warp audit ground ready | %.3f ms | target %.8f %.8f | XY %.1f %.1f | retained %d near %d"),
        (SceneGroundReady-LastWarpAccepted)*1000.,Dest.X,Dest.Y,NowAt.X,NowAt.Y,int32(bRetained),Existing);
#endif
}
#if !UE_BUILD_SHIPPING
#include "NRStationIslandWalkQA.inl"
#endif
#include "NRRoadFixturesRuntime.inl"
#include "NRRetailRuntime.inl"
#include "NRWorldLife.inl"
#include "NRBuildingVisit.inl"
#include "NRWorldTravel.inl"
void ANRGameMode::ClearWorldContext(){
    ClearCompositeWorld();ClearMappedRoadFixtures();
    ++ContextSerial;ContextTile={};ContextScheduler.ResetPlaces();Facilities.Reset();PlaceMapNames.Reset();++MapNameEpoch;PlaceTileBuildingNames.Reset();NextLocalMapPlaces=0;ContextWalkTargets.Reset();FacilityNote.Empty();FacilityCredit.Empty();NextEnrich=0;
    // A previous region's result must never become the new region's facility set.
    if((bEnrichRoads||bEnrichPlaces)&&EnrichWorker.IsValid()){if(FPlatformProcess::IsProcRunning(EnrichWorker))FPlatformProcess::TerminateProc(EnrichWorker,true);FPlatformProcess::CloseProc(EnrichWorker);EnrichWorker=FProcHandle();IFileManager::Get().Delete(*EnrichFile);}
}
void ANRGameMode::RefreshWorldContext(){
    if(bEarthLanding||(!bEarthPreview&&!HasTerrain())){FacilityNote.Empty();return;}
    auto* PC=GetWorld()->GetFirstPlayerController();if(!PC||!PC->GetPawn())return;
    const auto LL=GeographicPosition(PC->GetPawn()->GetActorLocation());const auto M=Mercator(LL.X,LL.Y);const auto Here=NRWorldContext::At(M.X,M.Y);
    if(Here!=ContextTile){++ContextSerial;ContextTile=Here;ContextScheduler.Move(Here);Facilities.Reset();PlaceMapNames.Reset();++MapNameEpoch;PlaceTileBuildingNames.Reset();NextLocalMapPlaces=0;ContextWalkTargets.Reset();FacilityCredit.Empty();NextEnrich=0;
        if(bEnrichPlaces&&EnrichWorker.IsValid()&&ContextJob.tile!=Here){if(FPlatformProcess::IsProcRunning(EnrichWorker))FPlatformProcess::TerminateProc(EnrichWorker,true);FPlatformProcess::CloseProc(EnrichWorker);EnrichWorker=FProcHandle();IFileManager::Get().Delete(*EnrichFile);}}

    if(!Here.valid()||!bEarthPreview){FacilityNote.Empty();ContextWalkTargets.Reset();return;}
    // Nearby mapped transit points may orient preview pedestrians, but are not
    // schedules, entrances, or authorization to spawn a vehicle. Bound per-link work.
    ContextWalkTargets.Reset();for(const auto& Mark:TransitRuntime.Markers){if(ContextWalkTargets.Num()>=32)break;if((Mark.Mode==TEXT("stop")||Mark.Mode==TEXT("airport"))&&NRWorldContext::DistanceMeters(LL.X,LL.Y,Mark.Geo.X,Mark.Geo.Y)<250.)ContextWalkTargets.Add(Mark);}
    for(const auto& F:Facilities){if(ContextWalkTargets.Num()>=64)break;if(F.Role!=TEXT("rail")&&F.Role!=TEXT("bus")&&F.Role!=TEXT("airport"))continue;if(NRWorldContext::DistanceMeters(LL.X,LL.Y,F.Geo.X,F.Geo.Y)>=250.)continue;FNRTransitRuntime::FMarker Mark;Mark.Geo=F.Geo;Mark.Mode=F.Role==TEXT("airport")?TEXT("airport"):TEXT("stop");Mark.Name=F.Name;Mark.State=TEXT("mapped point / access unverified");ContextWalkTargets.Add(MoveTemp(Mark));}
    const FFacility* Best=nullptr;double Distance=150.;for(const auto& F:Facilities){const double D=NRWorldContext::DistanceMeters(LL.X,LL.Y,F.Geo.X,F.Geo.Y);if(D<Distance){Distance=D;Best=&F;}}
    if(!Best){FacilityNote=FString::Printf(TEXT("GAME credits %d | mapped roles %d"),ContextWallet.credits,Facilities.Num());return;}
    const bool Service=(Best->Role==TEXT("medical")||Best->Role==TEXT("retail"))&&Distance<=30.&&GroundGameplayReady();
    FacilityNote=FString::Printf(TEXT("GAME %s | %.0fm | credits %d%s"),*Best->Role,Distance,ContextWallet.credits,Service?TEXT(" | J virtual service"):TEXT(""));
}
void ANRGameMode::ReceiveWorldContext(const TSharedPtr<FJsonObject>& Root){
    const double Now=FPlatformTime::Seconds();bool Ready=false;FString Mode;double X=-1,Y=-1,Z=-1;const TSharedPtr<FJsonObject>* Tile=nullptr;
    bool Valid=Root.IsValid()&&Root->TryGetStringField(TEXT("mode"),Mode)&&Mode==(bEnrichPlaces?TEXT("places"):TEXT("roads"))&&Root->TryGetBoolField(TEXT("ready"),Ready)&&Ready&&Root->TryGetObjectField(TEXT("tile"),Tile)&&Tile&&Tile->IsValid()&&(*Tile)->TryGetNumberField(TEXT("x"),X)&&(*Tile)->TryGetNumberField(TEXT("y"),Y)&&(*Tile)->TryGetNumberField(TEXT("z"),Z)&&X==ContextJob.tile.x&&Y==ContextJob.tile.y&&Z==14;
    if(bEnrichRoads){ContextScheduler.Finish(ContextJob,Valid,Now);if(Valid&&bEarthPreview&&bGroundHeld&&ContextJob.tile==ContextTile)bRepairRequested=false;return;}
    if(EnrichContextSerial!=ContextSerial||ContextJob.tile!=ContextTile||(!bEarthPreview&&EnrichRegionEpoch!=RegionEpoch))return;
    const TArray<TSharedPtr<FJsonValue>>* Rows=nullptr;double Schema=0;FString Source;TArray<FFacility> Checked;TSet<FString> Seen;
    Valid=Valid&&Root->TryGetNumberField(TEXT("schema"),Schema)&&Schema==1&&Root->TryGetStringField(TEXT("source"),Source)&&Source.StartsWith(TEXT("Overture Maps Foundation / Places"))&&Root->TryGetArrayField(TEXT("places"),Rows)&&Rows&&Rows->Num()<=2048;
    if(Valid)for(const auto& V:*Rows){const TSharedPtr<FJsonObject>* O=nullptr;FFacility F;double Lat=0,Lon=0;bool Access=true;
        if(!V.IsValid()||!V->TryGetObject(O)||!O||!O->IsValid()||!(*O)->TryGetStringField(TEXT("id"),F.Id)||F.Id.IsEmpty()||F.Id.Len()>160||Seen.Contains(F.Id)||!(*O)->TryGetStringField(TEXT("role"),F.Role)||!(*O)->TryGetNumberField(TEXT("lat"),Lat)||!(*O)->TryGetNumberField(TEXT("lon"),Lon)||!NRReality::ValidLocation(Lat,Lon)||!(*O)->TryGetBoolField(TEXT("accessVerified"),Access)||Access){Valid=false;break;}
        const auto M=Mercator(Lat,Lon);if(NRWorldContext::At(M.X,M.Y)!=ContextTile){Valid=false;break;}
        if(F.Role!=TEXT("police")&&F.Role!=TEXT("rail")&&F.Role!=TEXT("bus")&&F.Role!=TEXT("airport")&&F.Role!=TEXT("port")&&F.Role!=TEXT("medical")&&F.Role!=TEXT("auto")&&F.Role!=TEXT("fuel")&&F.Role!=TEXT("parking")&&F.Role!=TEXT("property")&&F.Role!=TEXT("retail")){Valid=false;break;}
        (*O)->TryGetStringField(TEXT("category"),F.Category);F.Category=F.Category.Left(90);
        (*O)->TryGetStringField(TEXT("name"),F.Name);F.Name=F.Name.Left(120);F.Geo=FVector2D(Lat,Lon);Seen.Add(F.Id);Checked.Add(MoveTemp(F));
    }
    ContextScheduler.Finish(ContextJob,Valid,Now);
    if(!bEarthPreview)NextLocalMapPlaces=Now+(Valid?900.:90.);
    if(!Valid)return;
    TArray<FMapName> Names;const TArray<TSharedPtr<FJsonValue>>* Labels=nullptr;
    if(Root->TryGetArrayField(TEXT("mapLabels"),Labels)&&Labels&&Labels->Num()<=1536){
        TSet<FString> NameIds;
        for(const auto& V:*Labels){const TSharedPtr<FJsonObject>* Row=nullptr;FMapName Item;
            if(!V.IsValid()||!V->TryGetObject(Row)||!Row||!ReadMapName(*Row,false,Item)||NameIds.Contains(Item.Id))continue;
            auto M=Mercator(Item.Geo.X,Item.Geo.Y);if(NRWorldContext::At(M.X,M.Y)!=ContextTile)continue;
            NameIds.Add(Item.Id);Names.Add(MoveTemp(Item));
        }
    }else if(!Root->HasField(TEXT("mapLabels"))){
        // Older, hash-verified Places caches only have named role rows.
        for(const auto& V:*Rows){const TSharedPtr<FJsonObject>* Row=nullptr;FMapName Item;
            if(V.IsValid()&&V->TryGetObject(Row)&&Row&&ReadMapName(*Row,false,Item))Names.Add(MoveTemp(Item));}
    }
    // Older verified caches expose named parking through the role list.
    TMap<FString,int32> NameById;
    for(int32 I=0;I<Names.Num();++I)NameById.Add(Names[I].Id,I);
    for(const auto& V:*Rows){const TSharedPtr<FJsonObject>* Row=nullptr;FMapName Item;
        if(!V.IsValid()||!V->TryGetObject(Row)||!Row||!ReadMapName(*Row,false,Item)||!Item.bVisit)continue;
        if(const int32* Found=NameById.Find(Item.Id)){if(Names[*Found].Geo.Equals(Item.Geo,1.e-8)){Names[*Found].bVisit=true;Names[*Found].bParking|=Item.bParking;}}
        else {NameById.Add(Item.Id,Names.Num());Names.Add(MoveTemp(Item));}
    }
    PlaceMapNames=MoveTemp(Names);
    ++MapNameEpoch;PlaceTileBuildingNames.Reset();
    if(Root->TryGetArrayField(TEXT("buildingLabels"),Labels)&&Labels&&Labels->Num()<=512){
        TSet<FString> Ids;
        for(const auto& V:*Labels){const TSharedPtr<FJsonObject>* Row=nullptr;FMapName Item;
            if(!V.IsValid()||!V->TryGetObject(Row)||!Row||!ReadMapName(*Row,true,Item)||Ids.Contains(Item.Id))continue;
            const auto P=Mercator(Item.Geo.X,Item.Geo.Y);if(NRWorldContext::At(P.X,P.Y)!=ContextTile)continue;
            Ids.Add(Item.Id);PlaceTileBuildingNames.Add(MoveTemp(Item));}
    }
    Facilities=MoveTemp(Checked);FacilityCredit=Source;UE_LOG(LogTemp,Display,TEXT("NightRelay context tile %d/%d: %d mapped role hints; access unverified"),ContextTile.x,ContextTile.y,Facilities.Num());
}
bool ANRGameMode::UseFacility(APlayerController* PC){
    if(AtHome())return UseHome(PC);
    if(InShop())return RetailBuy(PC);
    if(VendingBuy(PC))return true;
    if(!PC||!bEarthPreview||!GroundGameplayReady())return false;auto* C=Cast<ANRCharacter>(PC->GetPawn());if(!C||!C->GetCharacterMovement()->IsMovingOnGround())return false;
    const auto LL=GeographicPosition(C->GetActorLocation());const auto M=Mercator(LL.X,LL.Y);if(NRWorldContext::At(M.X,M.Y)!=ContextTile)return false;
    const FFacility* Best=nullptr;double Distance=30.00001;for(const auto& F:Facilities){if(F.Role!=TEXT("medical")&&F.Role!=TEXT("retail"))continue;const double D=NRWorldContext::DistanceMeters(LL.X,LL.Y,F.Geo.X,F.Geo.Y);if(D<Distance){Distance=D;Best=&F;}}
    if(!Best){PC->ClientMessage(TEXT("30m以内に利用できる施設がありません"));return false;}
    const auto ServiceRole=Best->Role==TEXT("medical")?NRFacility::Role::Medical:NRFacility::Role::Retail;
    if(!C->UseVirtualService(ContextWallet,ServiceRole,FPlatformTime::Seconds(),Distance)){PC->ClientMessage(TEXT("現在このサービスは利用できません（残高・待機時間・所持数）"));return false;}
    PC->ClientMessage(FString::Printf(TEXT("サービスを利用しました | クレジット %d"),ContextWallet.credits));return true;
}
void ANRGameMode::AwardTrial(){if(ContextWallet.AwardTrial(FPlatformTime::Seconds()))if(auto* PC=GetWorld()->GetFirstPlayerController())PC->ClientMessage(TEXT("タイムトライアル完了 | +25 クレジット"));}

namespace {
TSharedPtr<FJsonObject> ReadSceneSnapshot(const FString& File){
    FString Text;TSharedPtr<FJsonObject> Root;const int64 Size=IFileManager::Get().FileSize(*File);
    if(Size>0&&Size<=24*1024*1024&&FFileHelper::LoadFileToString(Text,*File))
        FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),Root);
    IFileManager::Get().Delete(*File);return Root;
}
}
void ANRGameMode::ReceiveSceneSnapshot(const TSharedPtr<FJsonObject>& Root,bool bEarly){
    if(!Root.IsValid()||EnrichRegionEpoch!=RegionEpoch||bEarthPreview||CenterX!=EnrichX||CenterY!=EnrichY||TileWidth!=EnrichWidth)return;
    bool Ready=false,Incomplete=false;double Section=-1;const TArray<TSharedPtr<FJsonValue>> *Roads=nullptr,*Buildings=nullptr;
    if(!Root->TryGetBoolField(TEXT("ready"),Ready)||!Ready||
       !Root->TryGetNumberField(TEXT("section"),Section)||Section!=EnrichSection||Section<0||Section>=TileWidth*TileWidth||
       !Root->TryGetArrayField(TEXT("roads"),Roads)||!Roads||Roads->Num()>20000||
       !Root->TryGetArrayField(TEXT("buildings"),Buildings)||!Buildings||Buildings->Num()>10000)return;
    NormalizeLegacyDeckRows(*Root);
    if (!Root->TryGetArrayField(TEXT("roads"),Roads) || !Roads) return;
    Root->TryGetBoolField(TEXT("incomplete"),Incomplete);
    auto& T=ObjectTiles.FindOrAdd(EnrichSection);
    FString OpenRevision,NextCity,NextRoad;bool AwaitingSurvey=false;
    Root->TryGetBoolField(TEXT("openPending"),AwaitingSurvey);
    Root->TryGetStringField(TEXT("openCity"),NextCity);
    Root->TryGetStringField(TEXT("openRoad"),NextRoad);
    const bool NewSurvey=!bEarly&&Root->TryGetStringField(TEXT("openRevision"),OpenRevision)&&OpenRevision.Len()==24&&OpenRevision!=T.OpenSurveyId;
    if(NewSurvey){
        if(!OpenVolumes)OpenVolumes=MakeShared<FOpenVolumes>();
        OpenVolumes->ReadAssets(*this,*Root);
        OpenVolumes->ReadLayers(*Root,EnrichSection);
        const int32 SurveyX=(CenterX+EnrichSection%TileWidth-TileWidth/2+16384)%16384;
        const int32 SurveyY=CenterY+EnrichSection/TileWidth-TileWidth/2;
        OpenVolumes->ReadStructures(*this,EnrichSection,SurveyX,SurveyY);
        ReceiveOpenGrid(*Root,EnrichSection,SurveyX,SurveyY);
        T.OpenSurveyId=OpenRevision;
    }
    auto Connected=[](const TArray<TSharedPtr<FJsonValue>>& Rows){
        for(const auto& Row:Rows){
            const TSharedPtr<FJsonObject>* O=nullptr;
            if(Row.IsValid()&&Row->TryGetObject(O)&&O&&O->IsValid()&&(*O)->HasField(TEXT("chainA")))return true;
        }
        return false;
    };
    // A connected ground/bridge cache is not a proof that tunnel topology
    // was already refreshed. Promote a complete mapped upgrade, but never
    // disturb a registered survey or replace existing active trench cuts.
    struct FTunnelProof{int32 Segments=0,Portals=0,Mouths=0;bool bMapped=false,bNear=false;};
    TMap<FString,FTunnelProof> TunnelProof;bool bRoadUpgrade=false,bTunnelUpgradeDeferred=false;
    bool bWindowTunnelUpgrade=false;
    if(!bEarly&&!bTunnelLocalGeo&&T.RampCuts.IsEmpty()){
        auto* LocalPC=GetWorld()->GetFirstPlayerController();const APawn* Player=LocalPC?static_cast<APawn*>(LocalPC->GetPawn()):nullptr;
        const FVector2D PlayerXY=Player?FVector2D(Player->GetActorLocation()):FVector2D::ZeroVector;
        // Newer tiles keep the mapped centre lines intact. Accept added
        // evidence once, without requiring a legacy, tile-local trench.
        const auto CountBoreRows=[](const TArray<TSharedPtr<FJsonValue>>& Rows){
            NRBore::Routes Routes;
            int32 Count=0;
            for(const auto& V:Rows)if(NRTransportTunnel::Collect(V,Routes))++Count;
            return Count;
        };
        if(!Incomplete&&!T.Roads.IsEmpty()&&!T.Replacement){
            const int32 NewCount=CountBoreRows(*Roads);
            bWindowTunnelUpgrade=NewCount>0&&NewCount>CountBoreRows(T.Roads);
            double Occupied=0.;
            if(bWindowTunnelUpgrade&&Player&&BoreFloorNear(Player->GetActorLocation(),Occupied))
                bTunnelUpgradeDeferred=true;
        }
        for(const auto& Row:*Roads){
            const TSharedPtr<FJsonObject>* O=nullptr;FString Type,Group,Evidence;
            if(!Row.IsValid()||!Row->TryGetObject(O)||!O||!O->IsValid()||!(*O)->TryGetStringField(TEXT("structure"),Type)||Type!=TEXT("tunnel")||
               !(*O)->TryGetStringField(TEXT("tunnelGroup"),Group)||Group.IsEmpty()||Group.Len()>180)continue;
            auto& Proof=TunnelProof.FindOrAdd(Group);++Proof.Segments;
            Proof.bMapped|=(*O)->TryGetStringField(TEXT("tunnelEvidence"),Evidence)&&Evidence==TEXT("mapped-tunnel-flag");
            bool PortalA=false,PortalB=false,MouthA=false,MouthB=false;
            (*O)->TryGetBoolField(TEXT("portalA"),PortalA);(*O)->TryGetBoolField(TEXT("portalB"),PortalB);
            (*O)->TryGetBoolField(TEXT("mouthA"),MouthA);(*O)->TryGetBoolField(TEXT("mouthB"),MouthB);
            Proof.Portals+=int32(PortalA)+int32(PortalB);Proof.Mouths+=int32(MouthA)+int32(MouthB);
            FVector2D A,B;const auto* AV=(*O)->Values.Find(TEXT("a"));const auto* BV=(*O)->Values.Find(TEXT("b"));
            if(Player&&AV&&BV&&Point(*AV,A)&&Point(*BV,B)){
                const FVector2D D=B-A;const double F=FMath::Clamp(FVector2D::DotProduct(PlayerXY-A,D)/FMath::Max(1.,D.SizeSquared()),0.,1.);
                Proof.bNear|=(A+D*F-PlayerXY).SizeSquared()<3500.*3500.;
            }
        }
        for(const auto& Entry:TunnelProof){const auto& V=Entry.Value;if(V.bMapped&&V.Segments>=3&&V.Portals==2&&V.Mouths==2){bRoadUpgrade=true;bTunnelUpgradeDeferred|=V.bNear;}}
    }
    if(bTunnelUpgradeDeferred){SceneRetry.Add(EnrichSection,FPlatformTime::Seconds()+15.);bRoadUpgrade=false;bWindowTunnelUpgrade=false;}
    TArray<TSharedPtr<FJsonValue>> Joined;
    const auto& CurrentRows=T.Replacement?T.Replacement->Incoming:T.Roads;
    const bool Joinable=!bTunnelUpgradeDeferred&&!bRoadUpgrade&&!bTunnelLocalGeo&&
        T.RampCuts.IsEmpty()&&(!T.Replacement||!T.Replacement->NeedsTunnel);
    const bool ChangedRoads=!bEarly&&(NextRoad.Len()==24?NextRoad!=T.OpenRoadId:NewSurvey);
    const bool SurveyRoads=ChangedRoads&&Roads->ContainsByPredicate([](const TSharedPtr<FJsonValue>& Row){
        const TSharedPtr<FJsonObject>* Item=nullptr;
        return Row.IsValid()&&Row->TryGetObject(Item)&&Item&&Item->IsValid()&&(*Item)->HasField(TEXT("openSource"));
    });
    const bool ConnectedUpgrade=Joinable&&!bEarly&&!Incomplete&&((!Connected(CurrentRows)&&Connected(*Roads))||SurveyRoads);
    // A newly connected survey owns the matching spans. Supplement it with
    // the missing streets from the previous page, never with a second copy
    // of the same carriageway. The old visual state remains untouched.
    const bool PreferSurvey=ConnectedUpgrade||bWindowTunnelUpgrade||bRoadUpgrade;
    bool Additional=false;
    if(PreferSurvey&&!bTunnelUpgradeDeferred&&!CurrentRows.IsEmpty()&&!Roads->IsEmpty()){
        Additional=NRTransportInput::MergeSceneRoads(*Roads,CurrentRows,false,Joined);
    }else if(Joinable)Additional=NRTransportInput::MergeSceneRoads(CurrentRows,*Roads,!bEarly&&!Incomplete,Joined);
    if(!bTunnelUpgradeDeferred&&!Roads->IsEmpty()&&(CurrentRows.IsEmpty()||Additional||ConnectedUpgrade||bRoadUpgrade||bWindowTunnelUpgrade)){
        if(bRoadUpgrade||bWindowTunnelUpgrade)UE_LOG(LogTemp,Display,TEXT("NightRelay mapped tunnel upgrade accepted over connected cache: section %d"),EnrichSection);
        BeginRoadReplacement(T,Additional?Joined:*Roads,bRoadUpgrade);
        if(SurveyRoads&&NextRoad.Len()==24)T.OpenRoadId=NextRoad;
        T.bReflowCity=true;T.ReflowCursor=0;
        for(int32 Dy=-1;Dy<=1;++Dy)for(int32 Dx=-1;Dx<=1;++Dx){
            const int32 X=EnrichSection%TileWidth+Dx,Y=EnrichSection/TileWidth+Dy;
            if(X>=0&&Y>=0&&X<TileWidth&&Y<TileWidth)
                if(auto* Neighbor=ObjectTiles.Find(Y*TileWidth+X)){Neighbor->bReflowCity=true;Neighbor->ReflowCursor=0;}
        }
        T.DeckOwnerSection=EnrichSection;
        QueueRoadFormation(EnrichSection,*Buildings);
        Viaducts.Dirty=true;
        T.PreparedDeckRows.Reset();bDeckWindowIndexed=false;bSurveyReady=false;++CorridorInputRevision;
        DeckWindowCells.Reset();DeckWindowSeams.Reset();DeckWindowRampRoutes.Reset();DividedMedianSide.Reset();
        if(!T.Replacement){++PavingGeneration;PavingPublishedAt=FPlatformTime::Seconds();}
    }
    const TArray<TSharedPtr<FJsonValue>>* Labels=nullptr;
    if(Root->TryGetArrayField(TEXT("mapLabels"),Labels)&&Labels&&Labels->Num()<=512){
        TArray<FMapName> Names;TSet<FString> Ids;
        const auto Mid=GeographicPosition(FVector(TileCenter(EnrichSection).X,TileCenter(EnrichSection).Y,0.));
        const auto M=Mercator(Mid.X,Mid.Y);const auto Tile=NRWorldContext::At(M.X,M.Y);
        for(const auto& V:*Labels){const TSharedPtr<FJsonObject>* Row=nullptr;FMapName Item;
            if(!V.IsValid()||!V->TryGetObject(Row)||!Row||!ReadMapName(*Row,true,Item)||Ids.Contains(Item.Id))continue;
            const auto P=Mercator(Item.Geo.X,Item.Geo.Y);if(NRWorldContext::At(P.X,P.Y)!=Tile)continue;
            Ids.Add(Item.Id);Names.Add(MoveTemp(Item));
        }
        if(Names.Num()>0){++MapNameEpoch;BuildingMapNames.Add(EnrichSection,MoveTemp(Names));}
    }
    auto Authority=[](const TArray<TSharedPtr<FJsonValue>>& Rows){
        int32 Rank=0;for(const auto& V:Rows){const TSharedPtr<FJsonObject>* O=nullptr;double H=0.;FString Tag;
            if(!V.IsValid()||!V->TryGetObject(O)||!O||!O->IsValid()||!(*O)->TryGetNumberField(TEXT("observedHeight"),H)||!FMath::IsFinite(H)||H<1.||
               !(*O)->TryGetStringField(TEXT("heightProvenance"),Tag))continue;
            if(Tag==TEXT("open:source-height")){
                double Tier=3.,Lod=0.;(*O)->TryGetNumberField(TEXT("openTier"),Tier);(*O)->TryGetNumberField(TEXT("openLOD"),Lod);
                if(FMath::IsFinite(Tier)&&FMath::IsFinite(Lod))Rank=FMath::Max(Rank,Tier<3.?40+int32(FMath::Clamp(Lod,0.,4.)*10.)+(Tier<2.?50:0):1);
            }
            if(Tag==TEXT("plateau:measuredHeight"))Rank=FMath::Max(Rank,90);
            if(Tag==TEXT("gba:height"))Rank=FMath::Max(Rank,2);
            if(Tag==TEXT("overture:height"))Rank=FMath::Max(Rank,1);
        }
        return Rank;
    };
    const auto* Pending=PendingBuildings.Find(EnrichSection);const auto& Baseline=Pending?*Pending:T.Buildings;
    const int32 NewRank=Authority(*Buildings),OldRank=Authority(Baseline);
    const bool SurveyCity=!bEarly&&(NextCity.Len()==24?NextCity!=T.OpenCityId:NewSurvey)&&!Buildings->IsEmpty()&&Buildings->ContainsByPredicate([](const TSharedPtr<FJsonValue>& V){
        const TSharedPtr<FJsonObject>* Item=nullptr;return V.IsValid()&&V->TryGetObject(Item)&&Item&&Item->IsValid()&&(*Item)->HasField(TEXT("openSource"));
    });
    const bool Upgrade=SurveyCity||(NewRank>0&&(NewRank>OldRank||(NewRank==OldRank&&Buildings->Num()>Baseline.Num())));
    if(SurveyCity){T.bOpenRefresh=true;T.OpenCityId=NextCity;}
    if(Upgrade)PendingBuildings.Add(EnrichSection,*Buildings);
    // New footprints or streets can reveal a previously flat patch even if
    // this source does not publish measured heights.
    FString Evidence;
    if(Root->TryGetStringField(TEXT("evidence"),Evidence)&&Evidence.Len()==64){
        const auto* Prior=SceneEvidence.Find(EnrichSection);
        if(!Prior||*Prior!=Evidence){
            SceneEvidence.Add(EnrichSection,Evidence);
            if(!Upgrade&&!PendingBuildings.Contains(EnrichSection))InvalidateCompositeSection(EnrichSection,true);
        }
    }
    FString Credit,Stage;
    Root->TryGetStringField(TEXT("stage"),Stage);
    if(Root->TryGetStringField(TEXT("source"),Credit)&&!Credit.IsEmpty()&&!VectorSource.Contains(Credit))VectorSource+=(VectorSource.IsEmpty()?TEXT(""):TEXT(" | "))+Credit.Left(500);
    if(!bEarly&&!Incomplete&&!bTunnelUpgradeDeferred){
        double NextSource=0.;Root->TryGetNumberField(TEXT("openNext"),NextSource);
        if(FMath::IsFinite(NextSource)&&NextSource>0.){
            // A ready vector tile may still be waiting for point clouds, a model, or its neighbour.
            SceneDone.Add(EnrichSection);
            SceneRetry.Add(EnrichSection,FPlatformTime::Seconds()+FMath::Clamp((SurveyRoads&&!ConnectedUpgrade)?FMath::Min(NextSource,72.):NextSource,20.,1800.));
        }else if(AwaitingSurvey||(SurveyRoads&&!ConnectedUpgrade))SceneRetry.Add(EnrichSection,FPlatformTime::Seconds()+96.);
        else {SceneDone.Add(EnrichSection);SceneRetry.Remove(EnrichSection);}
    }
    if(!bEarly&&Incomplete)SceneRetry.Add(EnrichSection,FPlatformTime::Seconds()+24.);
    // A preview may have roads and imagery before the height providers
    // respond. Report stages instead of presenting an early zero as final.
    if(bEarly&&Buildings->IsEmpty())RuntimeStatus=TEXT("Scene preview | height sources pending");
    else if(!bEarly&&Incomplete&&Buildings->IsEmpty())RuntimeStatus=TEXT("Scene streaming | height sources retrying");
    else RuntimeStatus=Buildings->IsEmpty()?TEXT("Scene ready | no mapped heights in this section"):
        FString::Printf(TEXT("Scene streaming | %d source-height buildings"),Buildings->Num());
    UE_LOG(LogTemp,Display,TEXT("NightRelay scene section %d stage=%s early=%d incomplete=%d available in %.0f ms: %d mapped roads, %d source-height buildings"),EnrichSection,*Stage.Left(64),int32(bEarly),int32(Incomplete),1000.*(FPlatformTime::Seconds()-EnrichStarted),Roads->Num(),Buildings->Num());
}
void ANRGameMode::PollEnrichment(){
#if PLATFORM_DESKTOP
    const double Now=FPlatformTime::Seconds();
    if(EnrichPreviewRead.IsValid()&&EnrichPreviewRead.IsReady()){
        auto Preview=EnrichPreviewRead.Get();EnrichPreviewRead=TFuture<TSharedPtr<FJsonObject>>();
        if(EnrichPreviewEpoch==RegionEpoch&&EnrichPreviewSection==EnrichSection)ReceiveSceneSnapshot(Preview,true);
    }
    if(EnrichWorker.IsValid()){
        if(bEnrichScene&&!bEnrichPreviewScheduled&&!EnrichPreviewRead.IsValid()){
            const FString PreviewFile=EnrichFile+TEXT(".preview");
            if(IFileManager::Get().FileExists(*PreviewFile)){
                bEnrichPreviewScheduled=true;EnrichPreviewEpoch=RegionEpoch;EnrichPreviewSection=EnrichSection;
                EnrichPreviewRead=Async(EAsyncExecution::ThreadPool,[PreviewFile](){return ReadSceneSnapshot(PreviewFile);});
            }
        }
        if(FPlatformProcess::IsProcRunning(EnrichWorker)&&Now-EnrichStarted<180)return;
        if(FPlatformProcess::IsProcRunning(EnrichWorker))FPlatformProcess::TerminateProc(EnrichWorker,true);
        int32 Code=-1;FPlatformProcess::GetProcReturnCode(EnrichWorker,&Code);FPlatformProcess::CloseProc(EnrichWorker);EnrichWorker=FProcHandle();
        if(Code!=0){IFileManager::Get().Delete(*EnrichFile);if(!bEnrichPreviewScheduled)IFileManager::Get().Delete(*(EnrichFile+TEXT(".preview")));if(bEnrichRoads||bEnrichPlaces)ReceiveWorldContext(nullptr);return;}
        const FString File=EnrichFile;const bool CleanupPreview=!bEnrichPreviewScheduled;
        EnrichRead=Async(EAsyncExecution::ThreadPool,[File,CleanupPreview](){if(CleanupPreview)IFileManager::Get().Delete(*(File+TEXT(".preview")));return ReadSceneSnapshot(File);});return;
    }
    if(EnrichRead.IsValid()){
        if(!EnrichRead.IsReady())return;auto Root=EnrichRead.Get();EnrichRead=TFuture<TSharedPtr<FJsonObject>>();
        if(bEnrichRoads||bEnrichPlaces){ReceiveWorldContext(Root);return;}
        if(!Root.IsValid()||EnrichRegionEpoch!=RegionEpoch)return;
        if(bEarthPreview||CenterX!=EnrichX||CenterY!=EnrichY||TileWidth!=EnrichWidth)return;
        if(bEnrichScene){ReceiveSceneSnapshot(Root,false);return;}
        if(FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_NONCOMMERCIAL"))==TEXT("0"))return;
        FString Revision;if(!Root->TryGetStringField(TEXT("revision"),Revision)||Revision.IsEmpty()||Revision==LastGbaRevision)return;
        const TArray<TSharedPtr<FJsonValue>>* Updates=nullptr;if(!Root->TryGetArrayField(TEXT("updates"),Updates)||Updates->Num()>25)return;
        for(const auto& V:*Updates){const TSharedPtr<FJsonObject>* O=nullptr;const TArray<TSharedPtr<FJsonValue>>* B=nullptr;double Section;if(!V->TryGetObject(O)||!O||!(*O)->TryGetNumberField(TEXT("section"),Section)||!FMath::IsFinite(Section)||Section<0||Section>=TileWidth*TileWidth||Section!=int32(Section)||!(*O)->TryGetArrayField(TEXT("buildings"),B)||B->IsEmpty()||B->Num()>10000)continue;auto ContainsPlateau=[](const TArray<TSharedPtr<FJsonValue>>& Rows){
            for(const auto& Row:Rows){const TSharedPtr<FJsonObject>* Item=nullptr;FString P;
                if(Row.IsValid()&&Row->TryGetObject(Item)&&Item&&Item->IsValid()&&((*Item)->HasField(TEXT("openSource"))||((*Item)->TryGetStringField(TEXT("heightProvenance"),P)&&(P==TEXT("plateau:measuredHeight")||P==TEXT("open:source-height")))))return true;}
            return false;
        };
        if(auto* Current=ObjectTiles.Find(int32(Section)))if(ContainsPlateau(Current->Buildings))continue;
        if(auto* Pending=PendingBuildings.Find(int32(Section)))if(ContainsPlateau(*Pending))continue;
        PendingBuildings.Add(int32(Section),*B);}LastGbaRevision=Revision;return;
    }
    if(EnrichPreviewRead.IsValid()||Now<NextEnrich||IsMapBusy()||bEarthLanding)return;
    auto* PC=GetWorld()->GetFirstPlayerController();if(!PC||!PC->GetPawn())return;
    auto LL=bEarthPreview?GeographicPosition(PC->GetPawn()->GetActorLocation()):FVector2D(CenterLat,CenterLon);
    if(!FMath::IsFinite(LL.X)||!FMath::IsFinite(LL.Y)||FMath::Abs(LL.X)>84.99||LL.Y< -180||LL.Y>=180||(!bEarthPreview&&!HasTerrain()))return;
    const FString Node=FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_NODE")),Script=FPaths::Combine(FPaths::GetPath(FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_MAP_WORKER"))),TEXT("live-enrichment.mjs"));
    if(!FPaths::FileExists(Node)||!FPaths::FileExists(Script))return;
    bEnrichRoads=false;bEnrichPlaces=false;auto M=Mercator(LL.X,LL.Y);
    if(bEarthPreview){
        const auto Here=NRWorldContext::At(M.X,M.Y);const auto FutureLL=GeographicPosition(PC->GetPawn()->GetActorLocation()+PC->GetPawn()->GetVelocity().GetClampedToMaxSize(10000.)*20.);
        const auto PM=Mercator(FutureLL.X,FutureLL.Y);const auto Ahead=NRWorldContext::Ahead(M.X,M.Y,PM.X,PM.Y);
        ContextJob=ContextScheduler.Select(Here,Ahead,Now);if(ContextJob.kind==NRWorldContext::Kind::None){NextEnrich=Now+1.;return;}
        bEnrichRoads=ContextJob.kind==NRWorldContext::Kind::Roads;bEnrichPlaces=ContextJob.kind==NRWorldContext::Kind::Places;
        EnrichContextSerial=ContextSerial;LL=LatLon(ContextJob.tile.x+.5,ContextJob.tile.y+.5);M=Mercator(LL.X,LL.Y);
    }
    EnrichX=int32(M.X);EnrichY=int32(M.Y);EnrichWidth=TileWidth;EnrichRegionEpoch=RegionEpoch;
    // Nearest missing vector section first, separate from foreground terrain/imagery.
    bEnrichScene=false;bEnrichPreviewScheduled=false;EnrichSection=INDEX_NONE;double Best=TNumericLimits<double>::Max();
    if(!bEarthPreview&&ContextTile.valid()&&Now>=NextLocalMapPlaces&&Now>=SceneGroundReady+9.){
        NextLocalMapPlaces=Now+90.;
        bEnrichPlaces=true;ContextJob={NRWorldContext::Kind::Places,ContextTile};EnrichContextSerial=ContextSerial;
        LL=LatLon(ContextTile.x+.5,ContextTile.y+.5);
    }
    if(!bEarthPreview&&!bEnrichPlaces){const FVector PawnPos=PC->GetPawn()->GetActorLocation();const FVector2D Pos(PawnPos.X,PawnPos.Y),Drive=DriveStreamVelocity();double BestTime=NRDriveStream::NoArrival;
        for(const auto& Pair:TerrainTiles){const int32 S=Pair.Key;const double* Retry=SceneRetry.Find(S);if(Retry?Now<*Retry:SceneDone.Contains(S))continue;const FVector2D C=TileCenter(S);const double Dist=(C-Pos).SizeSquared()+(SceneDone.Contains(S)?FMath::Square(RegionSize*132.):0.),ETA=NRDriveStream::Arrival(Pos.X,Pos.Y,Drive.X,Drive.Y,C.X,C.Y,RegionSize*50./TileWidth);if(NRDriveStream::Prefer(ETA,BestTime,Dist,Best)){BestTime=ETA;Best=Dist;EnrichSection=S;}}
        bEnrichScene=EnrichSection!=INDEX_NONE;
        // Give the licensed GBA source a turn after the first Overture result, without blocking terrain.
        if(!SceneDone.IsEmpty()&&(!bEnrichScene||SceneDone.Num()>=2)&&Now>=NextGba&&FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_NONCOMMERCIAL"))!=TEXT("0")){bEnrichScene=false;NextGba=Now+180.;}
        if(bEnrichScene)SceneRetry.Add(EnrichSection,Now+180.);
        else if(FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_NONCOMMERCIAL"))==TEXT("0")){NextEnrich=Now+30.;return;}
    }
    NextEnrich=Now+(bEnrichPlaces?1.:bEnrichScene?3.:bEarthPreview?.5:45.);const FString Id=FGuid::NewGuid().ToString(EGuidFormats::Digits);EnrichFile=FPaths::Combine(WorldDir(),TEXT("runtime"),Id+TEXT(".enrich.json"));
    const FString Arg=bEnrichScene?FString::FromInt(EnrichSection):(LastGbaRevision.IsEmpty()?TEXT("-"):LastGbaRevision);
    FString Args=FString::Printf(TEXT("\"%s\" %s %.9f %.9f %s %d %s"),*Script,bEnrichRoads?TEXT("roads"):bEnrichPlaces?TEXT("places"):bEnrichScene?TEXT("scene"):TEXT("gba"),LL.X,LL.Y,*Id,EnrichWidth,*Arg);
    if(bEnrichScene){
        const auto Focus=GeographicPosition(PC->GetPawn()->GetActorLocation());
        Args+=FString::Printf(TEXT(" %.9f %.9f"),Focus.X,Focus.Y);
    }
    EnrichWorker=FPlatformProcess::CreateProc(*Node,*Args,false,true,true,nullptr,0,nullptr,nullptr);EnrichStarted=Now;if(!EnrichWorker.IsValid()&&(bEnrichRoads||bEnrichPlaces))ReceiveWorldContext(nullptr);
#endif
}
namespace {
bool KeepCityAndAppend(const TArray<TSharedPtr<FJsonValue>>& Old,const TArray<TSharedPtr<FJsonValue>>& Next,
    std::vector<int>& Additions){
    using Key=std::basic_string<TCHAR>;
    const auto Id=[](const TSharedPtr<FJsonValue>& V)->Key{
        const TSharedPtr<FJsonObject>* O=nullptr;FString Name,Source;
        if(!V.IsValid()||!V->TryGetObject(O)||!O||!O->IsValid()||
           !(*O)->TryGetStringField(TEXT("id"),Name)||Name.IsEmpty()||Name.Len()>160||
           !(*O)->TryGetStringField(TEXT("heightProvenance"),Source)||Source.IsEmpty()||Source.Len()>40)return {};
        return Key(*Source)+Key(1,TCHAR(31))+Key(*Name);
    };
    return NRCityAppend::Plan<Key>(Old.Num(),Next.Num(),[&](int i){return Id(Old[i]);},[&](int i){return Id(Next[i]);},
        [&](int i,int j){return FJsonValue::CompareEqual(*Old[i],*Next[j]);},Additions);
}
}
void ANRGameMode::ApplyEnrichment(){
    if(bEarthPreview||InsideBuilding()||AtHome()||InShop()||PendingBuildings.IsEmpty())return;auto* PC=GetWorld()->GetFirstPlayerController();if(!PC||!PC->GetPawn())return;
    const FVector P=PC->GetPawn()->GetActorLocation();const FVector2D Pos(P.X,P.Y);const double Half=RegionSize*50/TileWidth;
    for(auto It=PendingBuildings.CreateIterator();It;++It){const FVector2D D=TileCenter(It.Key())-Pos;
        auto* Resident=ObjectTiles.Find(It.Key());
        std::vector<int> Additions;
        bool AllowAppend=true;
#if !UE_BUILD_SHIPPING
        if(FApp::IsUnattended()&&FParse::Param(FCommandLine::Get(),TEXT("NRCityLegacyRefresh"))&&
           !FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_WORLD_DIR")).IsEmpty())AllowAppend=false;
#endif
        const auto& Incoming=It.Value();
        const bool CanProbe=AllowAppend&&Resident&&!Incoming.IsEmpty()&&
            (Resident->AppendProbeRows!=Incoming.Num()||Resident->AppendProbeOldRows!=Resident->Buildings.Num()||
             Resident->AppendProbeFirst.Pin().Get()!=Incoming[0].Get()||Resident->AppendProbeLast.Pin().Get()!=Incoming.Last().Get());
        if(CanProbe){
            Resident->AppendProbeRows=Incoming.Num();Resident->AppendProbeOldRows=Resident->Buildings.Num();
            Resident->AppendProbeFirst=Incoming[0];Resident->AppendProbeLast=Incoming.Last();
        }
        if(CanProbe&&!Resident->bOpenRefresh&&KeepCityAndAppend(Resident->Buildings,Incoming,Additions)){
            const int32 Kept=Resident->Buildings.Num();
            Resident->Buildings.Reserve(Kept+int32(Additions.size()));
            for(const int I:Additions)Resident->Buildings.Add(It.Value()[I]);IndexNearBuildings(*Resident);
            // No actor teardown, recook, or old photo removal for exact rows.
            // New proxies use the existing per-building clearance guard.
            // Keep the visible backdrop while the compositor considers new rows.
            InvalidateCompositeSection(It.Key(),true);
            UE_LOG(LogTemp,Display,TEXT("NightRelay city continuity section %d | kept rows %d | kept resident actors %d | appended %d | road cursor %d"),
                It.Key(),Kept,Resident->Actors.Num(),int32(Additions.size()),Resident->RoadCursor);
            It.RemoveCurrent();break;
        }
        const int32 Section=It.Key();
        if(Resident&&Resident->bOpenRefresh&&OpenVolumes){
            // Refine a resident section once per immutable open-earth revision.
            // A bounded retire queue keeps thousands of destroys off one frame.
            Resident->bOpenRefresh=false;OpenVolumes->Retire(Resident->Actors);
        }
        if(Resident&&!Resident->Actors.IsEmpty()){
            // Comparisons that are not proven append-only may be incomplete,
            // stale or change a visible footprint. Never destroy a resident
            // batch and repopulate it incrementally in front of the player.
            UE_LOG(LogTemp,Display,TEXT("NightRelay city kept resident snapshot section %d | actors %d | changed candidate rows %d"),Section,Resident->Actors.Num(),Incoming.Num());
            It.RemoveCurrent();break;
        }
        InvalidateCompositeSection(Section);ReleaseObjects(Section,true);auto& T=ObjectTiles.FindOrAdd(Section);T.Buildings=MoveTemp(It.Value());T.BuildingCursor=0;IndexNearBuildings(T);bool Gba=false;for(const auto& V:T.Buildings){const TSharedPtr<FJsonObject>* O=nullptr;FString Provenance;if(V->TryGetObject(O)&&O&&(*O)->TryGetStringField(TEXT("heightProvenance"),Provenance)&&Provenance==TEXT("gba:height")){Gba=true;break;}}if(Gba&&!VectorSource.Contains(TEXT("GlobalBuildingAtlas")))VectorSource=TEXT("GlobalBuildingAtlas (CC BY-NC 4.0) | ")+VectorSource;It.RemoveCurrent();break;
    }
}
void ANRGameMode::EndPlay(const EEndPlayReason::Type Reason){
    if(bStartupProfileMenu&&NRStartup::HasActiveMenu())NRStartup::Remove();if(TrafficLighting)TrafficLighting->Clear();if(ParkedFleet)ParkedFleet->Clear();ClearCityArchitecture();StopPrefetch();ClearRoadPaint();CancelCorridorWork();ClearTerrainBakes();ClearCompositeWorld(true);ClearNearPhoto(true);ClearMappedRoadFixtures(true);ActionRoad.Clear();if(WaterWorker.IsValid()){FPlatformProcess::TerminateProc(WaterWorker,true);FPlatformProcess::CloseProc(WaterWorker);WaterWorker=FProcHandle();}TransitScene.Clear();TransitRuntime.Clear();TrafficRuntime.Clear();PedestrianRuntime.Clear();ClearRetainedGround();if(LivePhotoWorker.IsValid()){FPlatformProcess::TerminateProc(LivePhotoWorker,true);FPlatformProcess::CloseProc(LivePhotoWorker);IFileManager::Get().Delete(*LivePhotoFile);}if(EnrichWorker.IsValid()){FPlatformProcess::TerminateProc(EnrichWorker,true);FPlatformProcess::CloseProc(EnrichWorker);}if(EnrichPreviewRead.IsValid())EnrichPreviewRead.Wait();if(!EnrichFile.IsEmpty())IFileManager::Get().Delete(*(EnrichFile+TEXT(".preview")));if(EnrichRead.IsValid())EnrichRead.Wait();if(PhotoCancel)PhotoCancel->store(true);if(PhotoRead.IsValid())PhotoRead.Wait();if(Worker.IsValid()){FPlatformProcess::TerminateProc(Worker,true);FPlatformProcess::CloseProc(Worker);Worker=FProcHandle();}if(RegionRead.IsValid())RegionRead.Wait();Super::EndPlay(Reason);}
#if !UE_BUILD_SHIPPING
#include "NRDrivingQA.inl"
#endif
#if !UE_BUILD_SHIPPING
// Exercises the same capsule, floor and movement input used by the player.
// The only teleport is controlled test setup, not part of either crossing.
void ANRGameMode::TickCurbWalkQA(){
    if(CurbWalkPhase<0||!FApp::IsUnattended()||
       !FParse::Param(FCommandLine::Get(),TEXT("NRCurbWalkQA"))||
       FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_WORLD_DIR")).IsEmpty()||
       FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_SAVE_DIR")).IsEmpty()||
       FParse::Param(FCommandLine::Get(),TEXT("NRCityAudit"))||!HasTerrain()||bEarthPreview)return;
    auto* PC=GetWorld()->GetFirstPlayerController();
    auto* Person=PC?Cast<ANRCharacter>(PC->GetPawn()):nullptr;if(!Person)return;
    auto* Move=Person->GetCharacterMovement();const auto* Capsule=Person->GetCapsuleComponent();
    const double Now=FPlatformTime::Seconds();
    auto Finish=[&](const TCHAR* Status){
        UE_LOG(LogTemp,Display,TEXT("NightRelay curb walk result | %s | phase %d | corridor %.2f m | samples %d | lateral max %.1f cm | airborne %.3f s"),
            Status,CurbWalkPhase,FVector::Dist2D(CurbWalkRoad,CurbWalkSide)*.01,CurbWalkSupportSamples,
            CurbWalkMaxLateral,CurbWalkAir);
        Move->StopMovementImmediately();CurbWalkPhase=-1;
    };
    if(CurbWalkStart<=0.){
        float X=0.f,Y=0.f;FString Id;
        if(!FParse::Value(FCommandLine::Get(),TEXT("NRCurbWalkX="),X)||!FParse::Value(FCommandLine::Get(),TEXT("NRCurbWalkY="),Y)||
           !FParse::Value(FCommandLine::Get(),TEXT("NRCurbWalkId="),Id)||Id.IsEmpty()||
           !FMath::IsFinite(X)||!FMath::IsFinite(Y)||FMath::Max(FMath::Abs(X),FMath::Abs(Y))>RegionSize*50.-18000.){
            Finish(TEXT("invalid-input"));return;
        }
        Person->SetActorLocation(FVector(X,Y,GroundHeight(X,Y)+220.),false,nullptr,ETeleportType::TeleportPhysics);
        Person->DisableInput(PC);CurbWalkStart=Now;return;
    }
    auto Floor=[&](FVector P,FHitResult& Hit){
        const double Z=GroundHeight(P.X,P.Y);
        const FCollisionQueryParams Q(SCENE_QUERY_STAT(NRCurbWalkQA),true,Person);
        return GetWorld()->LineTraceSingleByChannel(Hit,FVector(P.X,P.Y,Z+98.),FVector(P.X,P.Y,Z-30.),ECC_Pawn,Q)&&
            Hit.ImpactNormal.Z>=.72&&FMath::Abs(Hit.ImpactPoint.Z-Z)<=55.;
    };
    auto IsDeck=[](const FHitResult& Hit){const auto* C=Hit.GetComponent();return C&&C->ComponentHasTag(TEXT("NRRoadDeck"));};
    // Ground asphalt is a visual overlay on terrain collision, not the elevated road-deck body.
    auto Shot=[&](const TCHAR* File){FScreenshotRequest::RequestScreenshot(FPaths::Combine(FPaths::ProjectSavedDir(),File),false,false,false);};
    if(CurbWalkPhase==0){
        if(Now-CurbWalkStart>38.){Finish(bCurbWalkMapped?TEXT("no-safe-paired-support"):TEXT("no-confirmed-mapped-apron"));return;}
        if(!bCurbWalkMapped||Now-CurbWalkStart<10.)return;
        CurbWalkRoad=CurbWalkEdge+CurbWalkDir*105.;CurbWalkSide=CurbWalkSeam-CurbWalkDir*105.;
        FHitResult Road,Side;
        if(!Floor(CurbWalkRoad,Road)||!Floor(CurbWalkSide,Side)||IsDeck(Road)||IsDeck(Side))return;
        CurbWalkRoad=Road.ImpactPoint;CurbWalkSide=Side.ImpactPoint;
        const auto Spawn=CurbWalkRoad+FVector(0,0,Capsule->GetScaledCapsuleHalfHeight()+5.);
        const FCollisionQueryParams Query(SCENE_QUERY_STAT(NRCurbWalkSpawn),false,Person);
        if(GetWorld()->OverlapBlockingTestByChannel(Spawn,FQuat::Identity,ECC_Pawn,
              FCollisionShape::MakeCapsule(Capsule->GetScaledCapsuleRadius(),Capsule->GetScaledCapsuleHalfHeight()),Query)){
            Finish(TEXT("road-start-blocked"));return;
        }
        const auto LL=GeographicPosition(CurbWalkSeam);
        UE_LOG(LogTemp,Display,TEXT("NightRelay curb walk setup | %.8f %.8f | road/side elevation delta %.1f cm"),
            LL.X,LL.Y,CurbWalkSide.Z-CurbWalkRoad.Z);
        Person->SetActorLocation(Spawn,false,nullptr,ETeleportType::TeleportPhysics);
        Move->StopMovementImmediately();Move->SetMovementMode(MOVE_Falling);
        PC->SetControlRotation(FRotator(-13.,(CurbWalkSide-CurbWalkRoad).Rotation().Yaw,0.));
        CurbWalkPhase=1;CurbWalkPhaseAt=Now;return;
    }
    if(Now-CurbWalkPhaseAt>9.){Finish(TEXT("walking-timeout"));return;}
    if(CurbWalkPhase==1){
        if(Move->IsMovingOnGround()&&Now-CurbWalkPhaseAt>.3){
            Shot(TEXT("NightRelay-Curb-Walk-Road.png"));CurbWalkPhase=2;CurbWalkPhaseAt=Now;
        }
        return;
    }
    if(CurbWalkPhase==3){if(Now-CurbWalkPhaseAt<1.)return;CurbWalkPhase=4;CurbWalkPhaseAt=Now;}
    const FVector Here=Person->GetActorLocation(),Target=CurbWalkPhase==2?CurbWalkSide:CurbWalkRoad;
    const FVector Across=(CurbWalkSide-CurbWalkRoad).GetSafeNormal2D();
    const FVector Shift=Here-CurbWalkRoad;
    const double Lateral=(Shift-Across*FVector::DotProduct(Shift,Across)).Size2D();
    CurbWalkMaxLateral=FMath::Max(Lateral,CurbWalkMaxLateral);
    if(Lateral>46.){Finish(TEXT("left-sourced-corridor"));return;}
    if(Move->IsMovingOnGround())++CurbWalkSupportSamples;
    else CurbWalkAir+=GetWorld()->GetDeltaSeconds();
    if(CurbWalkAir>.16){Finish(TEXT("lost-floor-support"));return;}
    if(FVector::Dist2D(Here,Target)<30.&&Move->IsMovingOnGround()){
        FHitResult Support;
        if(!Floor(Here,Support)||IsDeck(Support)){Finish(TEXT("wrong-end-surface"));return;}
        Move->StopMovementImmediately();
        if(CurbWalkPhase==4){
            if(CurbWalkSupportSamples<12){Finish(TEXT("insufficient-movement-samples"));return;}
            Finish(TEXT("pass"));
        }else{
            Shot(TEXT("NightRelay-Curb-Walk-Side.png"));CurbWalkPhase=3;CurbWalkPhaseAt=Now;
        }
        return;
    }
    Person->AddMovementInput((Target-Here).GetSafeNormal2D(),.27);
}
void ANRGameMode::TickCityAudit(){
#if !UE_BUILD_SHIPPING
    bCityLoadAudit=FApp::IsUnattended()&&FParse::Param(FCommandLine::Get(),TEXT("NRCityLoadAudit"))&&
        !FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_WORLD_DIR")).IsEmpty()&&
        !FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_SAVE_DIR")).IsEmpty();
    bCityLoadReference=bCityLoadAudit&&FParse::Param(FCommandLine::Get(),TEXT("NRCityLoadReference"));
#endif

    if(bCityAuditDone||!FApp::IsUnattended()||!FParse::Param(FCommandLine::Get(),TEXT("NRCityAudit"))||
       FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_WORLD_DIR")).IsEmpty()||
       FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_SAVE_DIR")).IsEmpty()||!HasTerrain()||bEarthPreview)return;
    auto* PC=GetWorld()->GetFirstPlayerController();
    APawn* Pawn=PC?static_cast<APawn*>(PC->GetPawn()):nullptr;
    if(!Pawn)return;
    Hour=14.;
    const double Now=FPlatformTime::Seconds();
#if !UE_BUILD_SHIPPING
    if(FParse::Param(FCommandLine::Get(),TEXT("NRCityWarpAudit"))){
        static double ReadySince=0.; static bool bSent=false;
        if(!bSent){
            if(ReadySince<=0.)ReadySince=Now;
            float AuditWarm=2.f;
            FParse::Value(FCommandLine::Get(),TEXT("NRWarpAuditWarm="),AuditWarm);
            if(Now-ReadySince<FMath::Clamp(FMath::IsFinite(AuditWarm)?AuditWarm:2.f,2.f,20.f))return;
            float X=0.f,Y=0.f;
            if(!FParse::Value(FCommandLine::Get(),TEXT("NRCityX="),X)||!FParse::Value(FCommandLine::Get(),TEXT("NRCityY="),Y)){
                bCityAuditDone=true;return;
            }
            const FVector2D Start=GeographicPosition(Pawn->GetActorLocation()),To=GeographicPosition(FVector(X,Y,0.));
            if(!RequestRegion(To.X,To.Y,true,false,true)){bCityAuditDone=true;return;}
            bSent=true;
            UE_LOG(LogTemp,Display,TEXT("NightRelay warp audit accepted | from %.8f %.8f | to %.8f %.8f"),Start.X,Start.Y,To.X,To.Y);
            return;
        }
        if(LastWarpAccepted<=0.)return;
    }
#endif
    if(CityAuditStarted<=0.){
        float X=0.f,Y=0.f;
        const bool bPostWarpCamera=FParse::Param(FCommandLine::Get(),TEXT("NRCityAuditFollowWarp"))&&LastWarpAccepted>0.;
        bool bHavePoint;
        if(bPostWarpCamera){const FVector At=Pawn->GetActorLocation();X=At.X;Y=At.Y;bHavePoint=true;}
        else bHavePoint=FParse::Value(FCommandLine::Get(),TEXT("NRCityX="),X)&&FParse::Value(FCommandLine::Get(),TEXT("NRCityY="),Y);
        if(!bHavePoint||!FMath::IsFinite(X)||!FMath::IsFinite(Y)||FMath::Max(FMath::Abs(X),FMath::Abs(Y))>RegionSize*50.-18000.){
            bCityAuditDone=true;return;
        }
        CityAuditPoint=FVector2D(X,Y);
        const FVector Centre(X,Y,GroundHeight(X,Y));
        Pawn->SetActorLocation(Centre+FVector(0,0,220),false,nullptr,ETeleportType::TeleportPhysics);
        Pawn->DisableInput(PC);
        const bool Detail=FParse::Param(FCommandLine::Get(),TEXT("NRCityClose"));
        FVector EyeOffset=Detail?FVector(-2200.,2800.,1350.):FVector(-11500.,13000.,12500.);
        if(Detail){
            float Ex=float(EyeOffset.X),Ey=float(EyeOffset.Y),Ez=float(EyeOffset.Z);
            FParse::Value(FCommandLine::Get(),TEXT("NRCityEyeX="),Ex);
            FParse::Value(FCommandLine::Get(),TEXT("NRCityEyeY="),Ey);
            FParse::Value(FCommandLine::Get(),TEXT("NRCityEyeZ="),Ez);
            if(FMath::IsFinite(Ex)&&FMath::IsFinite(Ey)&&FMath::IsFinite(Ez)&&FVector2D(Ex,Ey).Size()>(FParse::Param(FCommandLine::Get(),TEXT("NRCivilPortraitAudit"))?110.:500.)&&FVector2D(Ex,Ey).Size()<8800.&&Ez>(FParse::Param(FCommandLine::Get(),TEXT("NRCivilPortraitAudit"))?30.:180.)&&Ez<4500.)EyeOffset=FVector(Ex,Ey,Ez);
        }
        float TargetLift=Detail?180.f:450.f;
        if(Detail){float Z=TargetLift;if(FParse::Value(FCommandLine::Get(),TEXT("NRCityAimZ="),Z)&&FMath::IsFinite(Z)&&Z>=0.&&Z<=4200.)TargetLift=Z;}
        const FVector Eye=Centre+EyeOffset;
        auto* Camera=GetWorld()->SpawnActor<ACameraActor>(Eye,(Centre-Eye+FVector(0,0,TargetLift)).Rotation());
        if(!Camera){bCityAuditDone=true;return;}
        Camera->GetCameraComponent()->SetFieldOfView(62.f);PC->SetViewTarget(Camera);
        CityAuditStarted=Now;return;
    }
    const double Elapsed=Now-CityAuditStarted;
#if !UE_BUILD_SHIPPING
    if(FParse::Param(FCommandLine::Get(),TEXT("NRCivilSwimAudit"))){
        static bool bPlaced=false,bLogged=false;
        if(Elapsed>4.&&!bPlaced){
            if(auto* C=Cast<ANRCharacter>(Pawn)){
                const FVector P(-3924.509,24037.403,0.);
                double Z=0.;bool Wide=false;
                if(SwimSurface(P,Z,Wide)){
                    C->SetActorLocation(FVector(P.X,P.Y,Z+9.),false,nullptr,ETeleportType::TeleportPhysics);
                    bPlaced=true;
                    UE_LOG(LogTemp,Display,TEXT("NightRelay civilian swim audit | start at existing visible water %.2f | open %d"),Z,int32(Wide));
                }
            }
        }
        if(bPlaced&&!bLogged)if(auto* C=Cast<ANRCharacter>(Pawn);C&&C->InWater()){
            bLogged=true;
            UE_LOG(LogTemp,Display,TEXT("NightRelay civilian swim audit | buoyancy active | Z %.2f"),C->GetActorLocation().Z);
        }
    }
#endif
#if !UE_BUILD_SHIPPING
    if(bCityLoadAudit&&Elapsed<=19.){
        if(CityLoadPrev>0.)CityLoadIntervals.Add((Now-CityLoadPrev)*1000.);
        CityLoadPrev=Now;
        if(CityLoadFirst<0.)for(const auto& Entry:ObjectTiles){
            if(Entry.Value.VisibleMeasured+Entry.Value.VisibleProvisional>0){
                CityLoadFirst=Elapsed;break;
            }
        }
    }
#endif

    if(FParse::Param(FCommandLine::Get(),TEXT("NRCityAppendQA"))){
        if(Elapsed<15.)return;
        if(!bCityAppendBefore){
            bCityAppendBefore=true;
            FScreenshotRequest::RequestScreenshot(FPaths::Combine(FPaths::ProjectSavedDir(),TEXT("NightRelay-City-Before.png")),false,false,false);
            return;
        }
        if(Elapsed<17.)return;
        if(!bCityAppendIssued){
            bCityAppendIssued=true;
            FString Body;const FString File=FPaths::Combine(WorldDir(),TEXT("city-append-audit.json"));TSharedPtr<FJsonObject> Input;
            const int64 Bytes=IFileManager::Get().FileSize(*File);
            if(Bytes>0&&Bytes<8*1024*1024&&FFileHelper::LoadFileToString(Body,*File)&&
               FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Body),Input)&&Input.IsValid()){
                double Section=-1.;const TArray<TSharedPtr<FJsonValue>>* Rows=nullptr;
                if(Input->TryGetNumberField(TEXT("section"),Section)&&FMath::IsFinite(Section)&&Section>=0&&
                   Section<TileWidth*TileWidth&&Section==int32(Section)&&Input->TryGetArrayField(TEXT("buildings"),Rows)&&
                   Rows&&!Rows->IsEmpty()&&Rows->Num()<=NRCityAppend::MaxRows){
                    PendingBuildings.Add(int32(Section),*Rows);
                    UE_LOG(LogTemp,Display,TEXT("NightRelay city append audit payload | section %d rows %d"),int32(Section),Rows->Num());
                }
            }
            return;
        }
        if(!bCityAppendTransition){
            bCityAppendTransition=true;
            FScreenshotRequest::RequestScreenshot(FPaths::Combine(FPaths::ProjectSavedDir(),TEXT("NightRelay-City-Transition.png")),false,false,false);
            return;
        }
        if(Elapsed<27.)return;
    }else if(Elapsed<(FParse::Param(FCommandLine::Get(),TEXT("NRCityPavingCrossfall"))?45.:15.))return;
    bCityAuditDone=true;
    const auto P=CityAuditPoint;
    const auto LL=GeographicPosition(FVector(P,0.));
    const double Ground=GroundHeight(P.X,P.Y);
    const FVector A(P,Ground+9500.),B(P,Ground-1200.);
    TArray<double> Decks;int32 VisibleRoofs=0;
    FCollisionQueryParams Trace(SCENE_QUERY_STAT(NRCityAudit),true,Pawn);
    for(auto& Pair:ObjectTiles)for(auto& Weak:Pair.Value.RoadVisuals)
        if(auto* Mesh=Weak.Get();Mesh&&Mesh->ComponentHasTag(TEXT("NRRoadDeck"))&&
           Mesh->Bounds.GetBox().ExpandBy(1.).IsInsideOrOn(FVector(P,Mesh->Bounds.Origin.Z))){
            FHitResult Hit;
            if(Mesh->LineTraceComponent(Hit,A,B,Trace)&&Hit.ImpactNormal.Z>.7)
                Decks.Add(Hit.ImpactPoint.Z-Ground);
        }
    for(auto& Pair:RoofBindings)for(auto& Bind:Pair.Value)
        if(auto* Mesh=Bind.Mesh.Get();Mesh&&Mesh->IsMeshSectionVisible(Bind.Section)&&Cast<UMaterialInstanceDynamic>(Mesh->GetMaterial(Bind.Section))&&
           FVector2D::Distance(P,FVector2D(Mesh->Bounds.Origin))<=20000.)
            ++VisibleRoofs;
    int32 Rows=0,Scanned=0,BaseMeasured=0,BaseProvisional=0,NearbySolid=0;
    for(const auto& Entry:ObjectTiles){
        const auto& T=Entry.Value;Rows+=T.Buildings.Num();Scanned+=T.BuildingCursor;
        BaseMeasured+=T.VisibleMeasured;BaseProvisional+=T.VisibleProvisional;
        for(const auto& EntryActor:T.Actors)if(EntryActor.IsValid())if(auto* M=Cast<UProceduralMeshComponent>(EntryActor->GetRootComponent());M&&
            M->ComponentHasTag(TEXT("NRVisibleMappedBase"))&&M->IsMeshSectionVisible(1)&&M->IsVisible()&&
            FVector2D::Distance(P,FVector2D(M->Bounds.Origin))<=20000.)++NearbySolid;
    }
#if !UE_BUILD_SHIPPING
    if(bCityLoadAudit){
        CityLoadIntervals.Sort();
        const int32 N=CityLoadIntervals.Num();
        const double P50=N?CityLoadIntervals[(N-1)/2]:0.;
        const double P95=N?CityLoadIntervals[FMath::FloorToInt(.95*(N-1))]:0.;
        UE_LOG(LogTemp,Display,TEXT("NightRelay city load audit | reference %d | first buildings %.4f s | roof terrain %llu | deck terrain %llu | frame p50 %.3f p95 %.3f ms | n %d"),
            int32(bCityLoadReference),CityLoadFirst,static_cast<unsigned long long>(CityRoofTerrainProbes),static_cast<unsigned long long>(CityDeckTerrainProbes),P50,P95,N);
    }
#endif
    UE_LOG(LogTemp,Display,TEXT("NightRelay city solids | staged rows %d scanned %d | visible measured %d provisional %d | grounded walls within 200m %d"),
        Rows,Scanned,BaseMeasured,BaseProvisional,NearbySolid);
    Decks.Sort();
    FString Levels;
    for(double D:Decks)Levels+=FString::Printf(TEXT(" %.3f"),D*.01);
    UE_LOG(LogTemp,Display,TEXT("NightRelay city audit | lat %.8f lon %.8f | near photo roofs %d | deck collision above DEM metres:%s | deck surfaces %d"),
        LL.X,LL.Y,VisibleRoofs,*Levels,Decks.Num());
    #include "NRRiverPixelAudit.inl"
    // Restricted to the existing unattended, isolated CityAudit path.
    float R0X=0.f,R0Y=0.f,R1X=0.f,R1Y=0.f;
    if(FParse::Value(FCommandLine::Get(),TEXT("NRCityGradeAX="),R0X)&&FParse::Value(FCommandLine::Get(),TEXT("NRCityGradeAY="),R0Y)&&
       FParse::Value(FCommandLine::Get(),TEXT("NRCityGradeBX="),R1X)&&FParse::Value(FCommandLine::Get(),TEXT("NRCityGradeBY="),R1Y)&&
       FMath::IsFinite(R0X)&&FMath::IsFinite(R0Y)&&FMath::IsFinite(R1X)&&FMath::IsFinite(R1Y)){
        auto Coarse=[&](double North,double East){
            const double FX=FMath::Clamp(East/(RegionSize*100.)+.5,0.,1.)*(GridN-1),FY=FMath::Clamp(.5-North/(RegionSize*100.),0.,1.)*(GridN-1);
            const int32 IX=FMath::Min(int32(FX),GridN-2),IY=FMath::Min(int32(FY),GridN-2),K=IY*GridN+IX;
            const double DX=FX-IX,DY=FY-IY;
            const auto& G=CollisionHeights.Num()==Heights.Num()?CollisionHeights:Heights;
            const double Z=(DX+DY<=1.?G[K]+(G[K+1]-G[K])*DX+(G[K+GridN]-G[K])*DY:
                G[K+GridN+1]+(G[K+GridN]-G[K+GridN+1])*(1.-DX)+(G[K+1]-G[K+GridN+1])*(1.-DY));
            return (Z-ReferenceHeight)*100.;
        };
        const double ZA=GroundHeight(R0X,R0Y),ZB=GroundHeight(R1X,R1Y);
        FHitResult HitA,HitB;
        const bool ContactA=GetWorld()->LineTraceSingleByChannel(HitA,FVector(R0X,R0Y,ZA+350.),FVector(R0X,R0Y,ZA-350.),ECC_Visibility,Trace);
        const bool ContactB=GetWorld()->LineTraceSingleByChannel(HitB,FVector(R1X,R1Y,ZB+350.),FVector(R1X,R1Y,ZB-350.),ECC_Visibility,Trace);
        const double PhysicalDifference=ContactA&&ContactB?FMath::Abs(HitA.ImpactPoint.Z-HitB.ImpactPoint.Z):-1.;
        UE_LOG(LogTemp,Display,TEXT("NightRelay road crossfall QA | coarse %.2f cm | graded %.2f cm | physical %.2f cm | contact %d/%d"),
            FMath::Abs(Coarse(R0X,R0Y)-Coarse(R1X,R1Y)),FMath::Abs(ZA-ZB),PhysicalDifference,ContactA,ContactB);
    }
    #include "NRPavingCrossfallAudit.inl"
    FScreenshotRequest::RequestScreenshot(FPaths::Combine(FPaths::ProjectSavedDir(),TEXT("NightRelay-City-QA.png")),false,false,false);
}
#endif
void ANRGameMode::SetHour(float NewHour){
    if(!FMath::IsFinite(NewHour))return;
    Hour=FMath::Fmod(NewHour,24.f);
    if(Hour<0.f)Hour+=24.f;
    NextCityLighting=0.;
    TickCityLighting();
}
void ANRGameMode::Tick(float D){Super::Tick(D);
    using Frame=FNRFramePacing;
    Pacing.Start(D);
    ContextFrameMs=Pacing.Average;
    if(bStartupProfileMenu){
        NRStartup::Tick(this);
#if !UE_BUILD_SHIPPING
        static bool bStartupShotQueued=false;
        static double StartupShotAt=0.;
        if(!bStartupShotQueued&&FParse::Param(FCommandLine::Get(),TEXT("NRUIShots"))){
            const double Now=FPlatformTime::Seconds();
            if(StartupShotAt==0.)StartupShotAt=Now+1.2;
            else if(Now>=StartupShotAt){
                bStartupShotQueued=true;
                const FString Dir=TEXT("C:/Users/syumi/Documents/NightRelay/Logs/QA");
                IFileManager::Get().MakeDirectory(*Dir,true);
                const FString Path=FPaths::Combine(Dir,TEXT("01_startup.png"));
                FScreenshotRequest::RequestScreenshot(Path,true,false);
                UE_LOG(LogTemp,Display,TEXT("NightRelay QA UI screenshot requested: %s"),*Path);
            }
        }
#endif
        return;
    }
    if(NRStartup::IsLoading()){
        NRStartup::Remove();
        UE_LOG(LogTemp,Display,TEXT("NightRelay startup world ready"));
    }
    if(!bRuntimeTickLogged){
        bRuntimeTickLogged=true;
        if(!FApp::IsUnattended())NRStartup::RestoreGameInput(GetWorld()->GetFirstPlayerController());
        UE_LOG(LogTemp,Display,TEXT("NightRelay runtime first tick"));
    }
#if !UE_BUILD_SHIPPING
    if(FParse::Param(FCommandLine::Get(),TEXT("NRVisitChainQA")))TickVisitChainQA();else TickDrivingQA(D);
    TickCityAudit();
    TickCurbWalkQA();
    NRIslandWalkQA::Tick(this);
#endif
#if !UE_BUILD_SHIPPING
    if(FParse::Param(FCommandLine::Get(),TEXT("NRUIShots"))){
        static int32 UIShotStep=0;
        static double UIShotNext=0.;
        const double NowS=FPlatformTime::Seconds();
        if(UIShotNext==0.)UIShotNext=NowS+(FParse::Param(FCommandLine::Get(),TEXT("NRRadarStyleQA"))?9.:2.0);
        else if(UIShotStep<6&&NowS>=UIShotNext){
            if(auto* ShotPC=GetWorld()->GetFirstPlayerController())if(auto* ShotHud=Cast<ANRHUD>(ShotPC->GetHUD())){
                const FString Dir=TEXT("C:/Users/syumi/Documents/NightRelay/Logs/QA");
                IFileManager::Get().MakeDirectory(*Dir,true);
                auto Grab=[&](const TCHAR* Name){
                    const FString P=FPaths::Combine(Dir,Name);
                    FScreenshotRequest::RequestScreenshot(P,true,false);
                    UE_LOG(LogTemp,Display,TEXT("NightRelay QA UI screenshot requested: %s"),*P);
                };
                switch(UIShotStep){
                    case 0: Grab(TEXT("02_hud_foot.png")); UIShotNext=NowS+0.8; break;
                    case 1: if(!ShotHud->IsPhoneOpen())ShotHud->TogglePhone(); UIShotNext=NowS+0.6; break;
                    case 2: Grab(TEXT("03_phone_ui.png")); UIShotNext=NowS+0.6; break;
                    case 3: if(ShotHud->IsPhoneOpen())ShotHud->TogglePhone(); if(!ShotHud->IsMenuOpen())ShotHud->GameMenu(); UIShotNext=NowS+0.6; break;
                    case 4: Grab(TEXT("04_settings_menu.png")); UIShotNext=NowS+0.6; break;
                    case 5: if(ShotHud->IsMenuOpen())ShotHud->GameMenu(); break;
                }
                ++UIShotStep;
            }
        }
    }
#endif
    auto& NextMemoryCheck=Pacing.NextMemoryCheck;
    auto& NextMemoryLog=Pacing.NextMemoryLog;
    auto& NextTrimAt=Pacing.NextTrimAt;
    const double MemoryNow=FPlatformTime::Seconds();
    NRAudio::TickRadio(this,GetWorld(),MemoryNow);
    if(MemoryNow>=NextMemoryCheck){
        NextMemoryCheck=MemoryNow+10.;
        const auto Stats=FPlatformMemory::GetStats();
        const double UsedMiB=double(Stats.UsedPhysical)/(1024.*1024.);
        const double AvailMiB=double(Stats.AvailablePhysical)/(1024.*1024.);
        const double TotalMiB=FMath::Max(1024.,double(Stats.TotalPhysical)/(1024.*1024.));
        const double Low=FMath::Clamp(TotalMiB*.085,1450.,5030.);
        // A large process working set alone is not a reason to delete a
        // resident neighbourhood when the machine has abundant free RAM.
        const bool bPressure=AvailMiB<(Pacing.Constrained?Low*1.42:Low);
        Pacing.Constrained=bPressure;
        const bool bSevere=AvailMiB<FMath::Max(740.,Low*.49);
        auto* MemPC=GetWorld()->GetFirstPlayerController();
        const FVector2D HereXY=MemPC&&MemPC->GetPawn()?FVector2D(MemPC->GetPawn()->GetActorLocation()):FVector2D::ZeroVector;
        // Release distant green masks (>700m normal, >450m under pressure).
        const double GreenCutSq=FMath::Square(bPressure?45000.:70000.);
        int32 ClearedGreen=0,EvictedObj=0,EvictedComp=0;
        for(auto& PTile:PhotoTiles){
            if(PTile.GreenBits.IsValid()&&FVector2D::DistSquared(PTile.Center,HereXY)>GreenCutSq){
                PTile.GreenBits.Reset();++ClearedGreen;
            }
        }
        if(bPressure&&MemoryNow>=NextTrimAt){
            NextTrimAt=MemoryNow+20.;
            // Evict farthest loaded ObjectTiles (never touch the tile player stands on).
            const int32 MaxObj=bSevere?3:5;
            const double TileRadius=RegionSize*50./FMath::Max(TileWidth,1);

            auto OutsideView=[&](int32 I){
                if(I<0)return false;
                const FVector2D Q=TileCenter(I)-HereXY;
                const double GapX=FMath::Max(0.,FMath::Abs(Q.X)-TileRadius);
                const double GapY=FMath::Max(0.,FMath::Abs(Q.Y)-TileRadius);
                return GapX*GapX+GapY*GapY>FMath::Square(bSevere?41000.:81000.);
            };
            TArray<TPair<double,int32>> Ranked;
            for(const auto& Pair:ObjectTiles){
                if(!OutsideView(Pair.Key)||(Pair.Value.Actors.IsEmpty()&&Pair.Value.RoadVisuals.IsEmpty()))continue;
                Ranked.Emplace(FVector2D::DistSquared(TileCenter(Pair.Key),HereXY),Pair.Key);
            }
            if(!Ranked.IsEmpty()&&ObjectTiles.Num()>MaxObj){
                Ranked.Sort([](const auto& A,const auto& B){return A.Key>B.Key;});
                const int32 NeedDrop=FMath::Min(Ranked.Num(),bSevere?2:1);
                for(int32 I=0;I<NeedDrop;++I){
                    ReleaseObjects(Ranked[I].Value,false);
                    ++EvictedObj;
                }
            }
            // Keep occupied, visible, and pending replacement sections intact.
            const int32 MaxComp=bSevere?2:3;
            if(CompositePatches.Num()>MaxComp){
                TArray<TPair<double,FIntPoint>> CompRank;
                for(const auto& Pair:CompositePatches){
                    if(Pair.Key==CompositeJob||CompositeBackdrop.Contains(Pair.Key)||!OutsideView(Pair.Value.Section))continue;
                    const FVector2D C=TileCenter(Pair.Value.Section);
                    CompRank.Emplace(FVector2D::DistSquared(C,HereXY),Pair.Key);
                }
                CompRank.Sort([](const auto& A,const auto& B){return A.Key>B.Key;});
                const int32 DropComp=FMath::Min(CompRank.Num(),bSevere?2:1);
                for(int32 I=0;I<DropComp;++I){
                    if(auto* Comp=CompositePatches.Find(CompRank[I].Value)){
                        ReleaseCompositePatch(*Comp);
                    }
                    CompositePatches.Remove(CompRank[I].Value);
                    ++EvictedComp;
                }
            }
            // Non-blocking deferred GC only when resources were actually freed.
            if(ClearedGreen>0||EvictedObj>0||EvictedComp>0){
                if(bSevere&&GEngine)GEngine->ForceGarbageCollection(false);
            }
            UE_LOG(LogTemp,Display,TEXT("NightRelay memory trim | used %.1f MiB | avail %.1f MiB | green=%d objTiles=%d composites=%d"),
                UsedMiB,AvailMiB,ClearedGreen,EvictedObj,EvictedComp);
        }
        if(MemoryNow>=NextMemoryLog||bPressure){
            NextMemoryLog=MemoryNow+60.;
            UE_LOG(LogTemp,Display,TEXT("NightRelay residency | physical used %.1f MiB | physical available %.1f MiB | photo tiles %d roof materials %d composites %d object tiles %d"),
                double(Stats.UsedPhysical)/(1024.*1024.),AvailMiB,
                PhotoTiles.Num(),ResidentPhotoMaterials.Num(),CompositePatches.Num(),ObjectTiles.Num());
        }
    }
    auto RunGuarded=[&](int32 Id,bool Delayable,auto&& Fn){
        Pacing.Run(Id,Fn,0.,!Delayable);
    };
    // Driveable ground is always admitted before the cosmetic stream.
    Pacing.Run(Frame::Terrain,[&]{PumpCorridorWork();PumpTerrainBakes();UpdateRoadFormation();},0.,true);
    if(!bEarthPreview&&HasTerrain())RefreshRailInputs(MemoryNow);
    RunGuarded(Frame::Road,false,[&]{TickRoadReplacements();});
    auto* RoadFixturePC=GetWorld()->GetFirstPlayerController();
    if(RoadFixturePC&&RoadFixturePC->GetPawn()){
        const auto Eye=RoadFixturePC->GetPawn()->GetActorLocation();
        if(OpenVolumes)Pacing.Run(Frame::Volumes,[&]{OpenVolumes->Tick(*this,Eye);FocusOpenGround(Eye);});
        if(Grove.State)Pacing.Run(Frame::Plants,[&]{Grove.Pump(GetWorld(),Eye);});
    }
    RunGuarded(2,true,[&]{TickCityArchitecture(RoadFixturePC?static_cast<APawn*>(RoadFixturePC->GetPawn()):nullptr);});
    RunGuarded(3,true,[&]{TickMappedRoadFixtures(RoadFixturePC?static_cast<APawn*>(RoadFixturePC->GetPawn()):nullptr);});
    RunGuarded(4,true,[&]{TickRetail(RoadFixturePC?RoadFixturePC->GetPawn():nullptr);});
    RunGuarded(5,true,[&]{TickWorldLife(RoadFixturePC?RoadFixturePC->GetPawn():nullptr);});
    NRWeather::Tick(this,RoadFixturePC?RoadFixturePC->GetPawn():nullptr,D);
    NRImpact::Tick(this,RoadFixturePC?RoadFixturePC->GetPawn():nullptr,D);
    TickBuildings(RoadFixturePC?RoadFixturePC->GetPawn():nullptr);
    if(bEarthPreview&&!bEarthLanding&&bObservedGroundReady){PollPreparedGround();GuardObservedGround();}ActionRoad.Tick(this,GetWorld()->GetFirstPlayerController(),D);if(auto* PC=GetWorld()->GetFirstPlayerController())if(auto* HUD=Cast<ANRHUD>(PC->GetHUD()))HUD->UpdateRace(this,PC->GetPawn(),D);
    if(GroundGameplayReady()){auto* WalkPC=GetWorld()->GetFirstPlayerController();if(WalkPC&&WalkPC->GetPawn()){const auto LL=GeographicPosition(WalkPC->GetPawn()->GetActorLocation());const auto T=Mercator(LL.X,LL.Y);PedestrianRuntime.Tick(GetWorld(),WalkPC->GetPawn(),FPaths::Combine(WorldDir(),TEXT("overture-vectors-v3"),FString::Printf(TEXT("14-%d-%d.json.mobility.json"),bEarthPreview?int32(T.X):CenterX,bEarthPreview?int32(T.Y):CenterY)),RegionSize*100./TileWidth,CenterX,CenterY,bEarthPreview?ContextWalkTargets:TransitRuntime.Markers,[this](const FVector2D& G,FVector& P){return LocalPosition(G,P);});}}else PedestrianRuntime.Clear();
    if(auto* TransitPC=GetWorld()->GetFirstPlayerController())if(APawn* TransitPawn=TransitPC->GetPawn()){TransitRuntime.Tick(WorldDir(),GeographicPosition(TransitPawn->GetActorLocation()),TransitScene.ServiceId(),TransitScene.ServiceTime());if(!bEarthPreview&&HasTerrain()&&CenterX>=0&&TileWidth>0){if(TransitRevision!=TransitRuntime.Revision){TransitRevision=TransitRuntime.Revision;if(TransitRuntime.Snapshot.IsValid())TransitScene.Read(TransitRuntime.Snapshot);}TransitScene.Tick(GetWorld(),TransitPawn,RegionSize*100./TileWidth,CenterX,CenterY,RegionSize*50.-1000.,CorridorGraph.Railway,MapStructureSerial,PedestrianRuntime.Walkers(),[this](const FVector& A,const FVector& H,int32 Side,FVector& Out){return TryBusLane(A,H,Side,Out);});}else TransitScene.Clear();}
    if(GroundGameplayReady()){
        auto* TrafficPC=GetWorld()->GetFirstPlayerController();
        // GetPawn() can return TObjectPtr; normalize before the conditional.
        APawn* Player=TrafficPC?static_cast<APawn*>(TrafficPC->GetPawn()):nullptr;
        if(Player){
            const auto LL=GeographicPosition(Player->GetActorLocation());const auto T=Mercator(LL.X,LL.Y);
            const auto Graph=FPaths::Combine(WorldDir(),TEXT("overture-vectors-v3"),FString::Printf(TEXT("14-%d-%d.json.traffic.json"),int32(T.X),int32(T.Y)));
            RunGuarded(6,true,[&]{UpdateRoadPaint(Player->GetActorLocation(),FIntPoint(int32(T.X),int32(T.Y)));});
#if NR_WITH_MASS
            if(auto* Mass=GetWorld()->GetSubsystem<UNRMassTrafficSubsystem>())Mass->SetGraph(bEarthPreview?FString():Graph);
#endif
            TrafficRuntime.Tick(GetWorld(),Player,Graph,RegionSize*100./TileWidth,CenterX,CenterY,[this](const FVector2D& G,FVector& P){return TrafficProjection(G,P);},!bEarthPreview,D,T,StreetSignals);
            if(!TrafficLighting)TrafficLighting=MakeShared<FNRTrafficLighting>();
            TrafficLighting->Tick(GetWorld(),Player,TrafficRuntime,CityNight,ContextFrameMs);
        }else ClearRoadPaint();
    }else if(!bImported&&!bEarthLanding){ClearRoadPaint();}
const bool bBaseUpload=PhotoRead.IsValid()&&PhotoRead.IsReady();const bool bUploadFrame=bBaseUpload;
    // The ordinary quarter-second map tick used to wait once for process
    // exit and once more for a completed asynchronous JSON read. Recheck
    // accepted desktop warps on a short cadence, never on photo upload
    // frames. Other refreshes, timeouts and validation take the same path.
#if !UE_BUILD_SHIPPING
    static const bool bWarpPollReference=FApp::IsUnattended()&&FParse::Param(FCommandLine::Get(),TEXT("NRWarpPollReference"))&&
        !FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_WORLD_DIR")).IsEmpty()&&
        !FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_SAVE_DIR")).IsEmpty();
#else
    constexpr bool bWarpPollReference=false;
#endif
    const double ForegroundNow=FPlatformTime::Seconds();
    if(!bWarpPollReference&&bWarpRequest&&!bUploadFrame){
        if(RegionRead.IsValid()&&RegionRead.IsReady())PollRegion();
        else if(Worker.IsValid()&&ForegroundNow>=NextWarpForegroundPoll){
            NextWarpForegroundPoll=ForegroundNow+.04;
            PollRegion();
        }
    }
    if(!bUploadFrame)Pacing.Run(Frame::Composite,[&]{PollCompositeWorld();});
    if(!bEarthPreview&&HasTerrain()){
        UpdatePhotos();
        if(auto* PC=GetWorld()->GetFirstPlayerController())if(APawn* P=PC->GetPawn()){
            const auto Position=FVector2D(P->GetActorLocation());
            bool DidVisual=false;
            if(!bUploadFrame)DidVisual=Pacing.Run(Frame::Scenery,[&]{StreamObjects(Position,true);});
            if(!DidVisual)StreamObjects(Position,false);
        }
    }
    if(!bUploadFrame)Pacing.Run(Frame::Nature,[&]{TickNature();});
    // The old quarter-second burst paired network completions, disk scans,
    // geometry and texture publication. Service each queue independently.
    Pacing.Run(Frame::Colour,[&]{UpdatePhotoColorSupport();},.247);
    Pacing.Run(Frame::Context,[&]{RefreshWorldContext();},.253);
    Pacing.Run(Frame::Enrichment,[&]{PollEnrichment();ApplyEnrichment();},.227);
    Pacing.Run(Frame::Prefetch,[&]{PollPrefetch();},.249);
    Pacing.Run(Frame::LivePhoto,[&]{PollLivePhoto();},.239);
    Pacing.Run(Frame::WaterPoll,[&]{PollWater();},.263);
    if(!bUploadFrame){
        Pacing.Run(Frame::WaterDisplay,[&]{UpdateWaterVisual();},.235);
        Pacing.Run(Frame::Landscape,[&]{UpdateMappedLandscape();},.219);
    }
    PhotoTimer+=D;if(PhotoTimer>=.25f){PhotoTimer=0;
    if(bEarthPreview){PollRegion();if(bEarthPreview&&!IsMapBusy()){PollEarthLanding();PollObservedFeatures();}}else{PollRegion();auto* PC=GetWorld()->GetFirstPlayerController();if(APawn* Pawn=PC ? static_cast<APawn*>(PC->GetPawn()) : nullptr){FVector P=Pawn->GetActorLocation();FVector2D LL=GeographicPosition(P);if(!IsMapBusy()&&FPlatformTime::Seconds()>=NextRequest){if(!bRoadEvidenceRefreshAttempted&&HasTerrain()&&!bTunnelLocalGeo&&
       !TransitScene.IsRiding()&&Cast<ANRCharacter>(Pawn)&&!FApp::IsUnattended()&&FPlatformTime::Seconds()-SceneGroundReady>20.){
    bRoadEvidenceRefreshAttempted=true;
    NextRequest=FPlatformTime::Seconds()+30.;
    RequestRegion(CenterLat,CenterLon,false,true,false,false);
}else if(bSceneCacheUpgradeNeeded&&!bSceneCacheUpgradeAttempted&&HasTerrain()&&!bTunnelLocalGeo&&!TransitScene.IsRiding()&&!Cast<ANRTransportPawn>(Pawn)){
    bSceneCacheUpgradeAttempted=true;NextRequest=FPlatformTime::Seconds()+3.;RequestRegion(CenterLat,CenterLon,false,false,false,true);
}else if(!bInitialRequest||!HasTerrain()){bInitialRequest=true;NextRequest=FPlatformTime::Seconds()+30;RequestRegion(LL.X,LL.Y,false);}else{auto M=Mercator(LL.X,LL.Y);const bool SameParent=int32(M.X)==CenterX&&int32(M.Y)==CenterY;
if(TileWidth==1&&SameParent&&LastWarpAccepted>0.&&!bWarpSourceLogged&&!bWarpCompositeLogged&&bEnrichScene&&EnrichWorker.IsValid()){
    NextRequest=FPlatformTime::Seconds()+2.;
}else if(TileWidth==1||(!SameParent&&NRBuildingWindowHandoff::NeedsRecenter(RegionSize*50.-FMath::Max(FMath::Abs(P.X),FMath::Abs(P.Y)),TransitScene.IsRiding()?TransitScene.Motion().Size():Pawn->GetVelocity().Size2D()))){NextRequest=FPlatformTime::Seconds()+(TransitScene.IsRiding()?5.:30.);RequestRegion(LL.X,LL.Y,false);}}}if(HasTerrain()){const double Limit=RegionSize*50-200;FVector Clamped(FMath::Clamp(P.X,-Limit,Limit),FMath::Clamp(P.Y,-Limit,Limit),P.Z);if(!TransitScene.IsRiding()&&!P.Equals(Clamped)){Clamped.Z=FMath::Max(P.Z,GroundHeight(Clamped.X,Clamped.Y)+250);if(auto* Craft=Cast<ANRTransportPawn>(Pawn)){if(auto* Hull=Cast<UPrimitiveComponent>(Craft->GetRootComponent()))Hull->SetPhysicsLinearVelocity(FVector(0,0,0));}if(auto* RoadCar=Cast<ANRPlayerRoadPawn>(Pawn)){Clamped.Z=GroundHeight(Clamped.X,Clamped.Y);RoadCar->RebaseToRoad(Clamped);}else Pawn->SetActorLocation(Clamped,false,nullptr,ETeleportType::TeleportPhysics);}
                if(!bEarthPreview&&!bTunnelLocalGeo&&!TransitScene.IsRiding()&&!InShop()&&!AtHome()&&!InsideBuilding()){
                    if(ANRCharacter* Walker=Cast<ANRCharacter>(Pawn)){
                        if(!Walker->IsTransitManaged()){
                            const double NowSec=FPlatformTime::Seconds();
                            double GroundZ=GroundHeight(Clamped.X,Clamped.Y);
                            const float HalfH=Walker->GetCapsuleComponent()?Walker->GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight():84.f;
                            double LaneZ=0.;
                            if(Clamped.Z<GroundZ+HalfH&&BoreFloorNear(Clamped-FVector(0.,0.,HalfH),LaneZ))
                                GroundZ=LaneZ;
                            const float CapR=Walker->GetCapsuleComponent()?Walker->GetCapsuleComponent()->GetUnscaledCapsuleRadius():34.f;
                            if(FMath::IsFinite(GroundZ)&&!Walker->InWater()){
                                double SwimZ=0.;bool SwimWide=false;
                                const bool bOverWater=SwimSurface(Clamped,SwimZ,SwimWide)&&SwimWide;
                                const double SafeFloor=bOverWater?FMath::Min(GroundZ,SwimZ-200.):GroundZ;
                                if(Clamped.Z<SafeFloor-100.){
                                    const FVector Rescue(Clamped.X,Clamped.Y,GroundZ+HalfH+25.);
                                    UE_LOG(LogTemp,Warning,TEXT("NightRelay void rescue | from=(%.1f,%.1f,%.1f) groundZ=%.1f -> (%.1f,%.1f,%.1f)"),
                                        Clamped.X,Clamped.Y,Clamped.Z,GroundZ,Rescue.X,Rescue.Y,Rescue.Z);
                                    if(auto* Move=Walker->GetCharacterMovement()){
                                        Move->StopMovementImmediately();
                                        Move->SetMovementMode(MOVE_Walking);
                                        Move->bForceNextFloorCheck=true;
                                    }
                                    Walker->SetActorLocation(Rescue,false,nullptr,ETeleportType::TeleportPhysics);
                                    Clamped=Rescue;
                                }
                            }
                            static TWeakObjectPtr<ANRGameMode> LastCheckGM;
                            static double LastCheckedScene=-1.,CheckUntil=0.,NextPlayerCheck=0.;
                            static bool bLoggedPlayerCheck=false;
                            if(LastCheckGM.Get()!=this||LastCheckedScene!=SceneGroundReady){
                                LastCheckGM=this;
                                LastCheckedScene=SceneGroundReady;
                                CheckUntil=NowSec+8.;
                                NextPlayerCheck=NowSec+0.5;
                                bLoggedPlayerCheck=false;
                            }
                            if(NowSec<=CheckUntil&&NowSec>=NextPlayerCheck){
                                NextPlayerCheck=NowSec+1.0;
                                FCollisionQueryParams QP(SCENE_QUERY_STAT(NRPlayerCheck),false,Walker);
                                FHitResult DownHit,UpHit;
                                const bool bHitDown=GetWorld()->LineTraceSingleByChannel(DownHit,Clamped+FVector(0,0,120),Clamped-FVector(0,0,400),ECC_Visibility,QP);
                                const bool bHitUp=GetWorld()->LineTraceSingleByChannel(UpHit,Clamped,Clamped+FVector(0,0,600),ECC_Visibility,QP);
                                const FCollisionShape ProbeCap=FCollisionShape::MakeCapsule(FMath::Max(CapR-2.f,10.f),FMath::Max(HalfH-10.f,20.f));
                                const bool bOverlap=GetWorld()->OverlapBlockingTestByChannel(Clamped,FQuat::Identity,ECC_Pawn,ProbeCap,QP);
                                if(!bLoggedPlayerCheck||bOverlap||(!bHitDown&&bHitUp)){
                                    bLoggedPlayerCheck=true;
                                    const FString DownComp=(bHitDown&&DownHit.GetComponent())?DownHit.GetComponent()->GetName():TEXT("none");
                                    const FString UpComp=(bHitUp&&UpHit.GetComponent())?UpHit.GetComponent()->GetName():TEXT("none");
                                    UE_LOG(LogTemp,Display,TEXT("NightRelay player check | loc=(%.1f,%.1f,%.1f) groundZ=%.1f downZ=%.1f(%s) hitDown=%d overlap=%d upZ=%.1f(%s) hitUp=%d"),
                                        Clamped.X,Clamped.Y,Clamped.Z,GroundZ,
                                        bHitDown?DownHit.ImpactPoint.Z:-99999.,*DownComp,int32(bHitDown),int32(bOverlap),
                                        bHitUp?UpHit.ImpactPoint.Z:-99999.,*UpComp,int32(bHitUp));
                                }
                                if(bOverlap||(!bHitDown&&bHitUp)){
                                    static constexpr double Radii[]={400.,800.,1300.,1900.,2700.,3600.};
                                    bool bFound=false;
                                    FVector BestSpot=Clamped;
                                    for(const double R:Radii){
                                        for(int32 K=0;K<8;++K){
                                            const double Ang=K*(PI*0.25);
                                            const double SX=FMath::Clamp(Clamped.X+FMath::Cos(Ang)*R,-Limit,Limit);
                                            const double SY=FMath::Clamp(Clamped.Y+FMath::Sin(Ang)*R,-Limit,Limit);
                                            const double SG=GroundHeight(SX,SY);
                                            if(!FMath::IsFinite(SG))continue;
                                            const FVector Cand(SX,SY,SG+HalfH+25.);
                                            FHitResult CD,CU;
                                            const bool bCD=GetWorld()->LineTraceSingleByChannel(CD,Cand+FVector(0,0,150),Cand-FVector(0,0,300),ECC_Visibility,QP);
                                            const bool bCU=GetWorld()->LineTraceSingleByChannel(CU,Cand,Cand+FVector(0,0,1200),ECC_Visibility,QP);
                                            if(!bCD||bCU)continue;
                                            const FVector Placed(SX,SY,CD.ImpactPoint.Z+HalfH+15.);
                                            if(!GetWorld()->OverlapBlockingTestByChannel(Placed,FQuat::Identity,ECC_Pawn,ProbeCap,QP)){
                                                BestSpot=Placed;bFound=true;break;
                                            }
                                        }
                                        if(bFound)break;
                                    }
                                    if(bFound){
                                        UE_LOG(LogTemp,Warning,TEXT("NightRelay spawn unstuck | from=(%.1f,%.1f,%.1f) -> (%.1f,%.1f,%.1f)"),
                                            Clamped.X,Clamped.Y,Clamped.Z,BestSpot.X,BestSpot.Y,BestSpot.Z);
                                        if(auto* Move=Walker->GetCharacterMovement()){
                                            Move->StopMovementImmediately();
                                            Move->SetMovementMode(MOVE_Walking);
                                            Move->bForceNextFloorCheck=true;
                                        }
                                        Walker->SetActorLocation(BestSpot,false,nullptr,ETeleportType::TeleportPhysics);
                                        Clamped=BestSpot;
                                    }
                                }
                            }
                        }
                    }
                }
                StreamTerrain(FVector2D(Clamped.X,Clamped.Y),false,!bUploadFrame);}}}}if(!bTimeFrozen)Hour=FMath::Fmod(Hour+D/60.f,24.f);
    // Unified Economy, Real-time Accrual, Taxi Delivery, Wanted Escape, WASTED & BUSTED
    {
        auto& Ec=NREconomy::Get();
        static int32 LoadedEconSlot=-1;
        static double NextEconSave=0.;
        const int32 CurSlot=NRSession::ActiveSlot();
        const double NowS=FPlatformTime::Seconds();
        if(LoadedEconSlot!=CurSlot){
            LoadedEconSlot=CurSlot;
            NREconomy::Load();
            NextEconSave=NowS+30.;
        }
        Ec.TickRealtime(FDateTime::UtcNow().ToUnixTimestamp());
        if(NowS>=NextEconSave){NextEconSave=NowS+30.;NREconomy::Save();}
        if(auto* PC=GetWorld()->GetFirstPlayerController()){
            auto* VC=Cast<ANRVehicleController>(PC);
            APawn* P=PC->GetPawn();
            ANRCharacter* Drv=VC?VC->GameplayCharacter():Cast<ANRCharacter>(P);
            if(P&&Ec.bTaxiActive){
                const double TDist=FVector::Dist2D(P->GetActorLocation(),Ec.TaxiTarget);
                if(TDist<1400.){
                    const double Elapsed=FMath::Max(1.,NowS-Ec.TaxiStartTime);
                    const int64 Bonus=(Elapsed<75.)?1500:0;
                    const int64 Paid=Ec.TaxiReward+Bonus;
                    Ec.HandCash+=Paid;Ec.TotalEarned+=Paid;Ec.bTaxiActive=false;
                    Ec.Toast(FString::Printf(TEXT("目的地到着！報酬 %s %s"),*NREconomy::FormatYen(Paid),Bonus>0?TEXT("(スピードボーナス)"):TEXT("")),NowS,4.5);
                    NREconomy::Save();
                }
            }
            if(Drv){
                const int32 Stars=Drv->Heat().Stars();
                Ec.ActiveStars=Stars;
                if(Ec.OverlayKind!=0){
                    if(NowS>=Ec.OverlayUntil){
                        const bool bArrest=(Ec.OverlayKind==2);
                        Ec.OverlayKind=0;Ec.ArrestMeter=0.;Ec.EscapeTimer=0.;Ec.bEscaping=false;
                        if(VC&&VC->IsDrivingRoadVehicle())VC->ReleaseForTravel();
                        Drv->ResolveArrest();
                        Drv->RestAtHome();
                        if(Drv->Gear().health<=0.){
                            auto Snap=Drv->Snapshot();Snap.health=100.;Snap.heat=0.;Drv->Restore(Snap);
                        }
                        if(bArrest){
                            const FVector Resp=Drv->GetActorLocation()+FVector(650.,0.,120.);
                            FHitResult H;FCollisionQueryParams Q(SCENE_QUERY_STAT(NRBustedRespawn),true,Drv);
                            if(GetWorld()->LineTraceSingleByChannel(H,Resp+FVector(0,0,800),Resp-FVector(0,0,1200),ECC_Visibility,Q))
                                Drv->SetActorLocation(H.ImpactPoint+FVector(0,0,105.),false,nullptr,ETeleportType::TeleportPhysics);
                        }
                        Ec.Toast(bArrest?TEXT("釈放されました（銀行・自宅資産は保護済み）"):TEXT("復活しました（銀行・自宅資産は保護済み）"),NowS,4.5);
                    }
                }else if(Drv->Gear().health<=0.){
                    Ec.OverlayKind=1;Ec.OverlayUntil=NowS+3.2;
                    Ec.LoseHandCashOnly();NREconomy::Save();
                    if(NRGameplayUI::IsAnyOpen())NRGameplayUI::CloseAll();
                }else if(Stars>0&&P){
                    const bool bPoliceSaw=(Drv->Heat().since<1.5);
                    if(bPoliceSaw){
                        Ec.bEscaping=false;
                        Ec.EscapeTimer=10.0+Stars*4.0;
                    }else{
                        Ec.bEscaping=true;
                        Ec.EscapeTimer=FMath::Max(0.,Ec.EscapeTimer-double(D));
                        if(Ec.EscapeTimer<=0.){
                            Drv->ResolveArrest();Ec.bEscaping=false;Ec.ArrestMeter=0.;
                            Ec.Toast(TEXT("逃走成功！手配が解除されました"),NowS,4.0);
                        }
                    }
                    bool bClosePolice=false;
                    if(const APawn* PCr=ActionRoad.PoliceCar()){
                        if(FVector::Dist2D(PCr->GetActorLocation(),P->GetActorLocation())<560.)bClosePolice=true;
                    }
                    if(bClosePolice&&P->GetVelocity().Size2D()<250.){
                        Ec.ArrestMeter=FMath::Min(1.,Ec.ArrestMeter+double(D)/2.2);
                        if(Ec.ArrestMeter>=1.){
                            Ec.OverlayKind=2;Ec.OverlayUntil=NowS+3.2;
                            Ec.LoseHandCashOnly();NREconomy::Save();
                            if(NRGameplayUI::IsAnyOpen())NRGameplayUI::CloseAll();
                        }
                    }else{
                        Ec.ArrestMeter=FMath::Max(0.,Ec.ArrestMeter-double(D)*0.6);
                    }
                }else{
                    Ec.bEscaping=false;Ec.EscapeTimer=0.;Ec.ArrestMeter=0.;
                }
            }
        }
    }
    TickCityLighting();}
#include "NRSessionMenu.inl"
#include "NRSessionView.inl"
#include "NRCombatHUD.inl"
void ANRHUD::DrawHUD()
{
    Super::DrawHUD();
    if(!Canvas)return;
    NRSlateHUD::FFrameScope SlateFrame(this,Canvas->ClipX,Canvas->ClipY,(Menu.Open||bEquipmentOpen)?4.f:0.f);
    if(!Menu.Loaded)Menu.Read();
    if(Menu.Open){DrawSession();return;}
    PointerInput();
    auto* GM=GetWorld()->GetAuthGameMode<ANRGameMode>();
    if(GM&&GM->GroundGameplayReady()&&(bMapOpen||Menu.ShowRadar))GM->AdvanceMapRoads(bMapOpen);
    if(bMapOpen){DrawGlobe();return;}
    if(GM&&GM->GroundGameplayReady())UpdateAtlas();
    auto* P=GetOwningPawn();
    if(!P)return;
    auto* C=Cast<ANRCharacter>(P);
    auto* PC=Cast<ANRVehicleController>(GetOwningPlayerController());
    auto* Driver=PC?PC->GameplayCharacter():C;
    if(!Driver)Driver=C;
    if(!C && bEquipmentOpen)ToggleEquipment();
    using namespace NRDash;
    const Paint D(*this,Canvas);
    const float W=D.w,H=D.h;
    const bool racing=Race.running||Race.finished;
    const bool pursuing=GM&&GM->RoadActions().HasPolice();
    if(GM&&!racing){
        const auto& Visit=ActiveParkingVisit;
        GM->RefreshParkingGuide(P,BayGuide,!bParkingExit&&Visit.Path.IsValidIndex(Visit.StopIndex)?&Visit.Path[Visit.StopIndex]:nullptr);
    }else BayGuide.Hide();
    PollRoute(GM,P);
    CheckDiscoveryQA(GM,P);
    if(bMapOpen){DrawGlobe();return;}
    if(bScenicView){
        // A composition mode, not a camera/position/material override. Resume
        // the safety HUD before normal acceleration, input or another overlay.
        if(P->GetVelocity().SizeSquared2D()<FMath::Square(220.)&&!bEquipmentOpen)return;
        bScenicView=false;
    }
    const bool CombatView=C&&C->IsArmed()&&!bEquipmentOpen;
    if(CombatView&&(C->ActionState().Optic>.52||C->ActionState().Cinematic())){
        NRCombatDisplay::Main(D,*C,44);return;
    }
    if(Menu.ShowRadar&&!bEquipmentOpen)DrawMiniMap();
    if(!bEquipmentOpen&&!(CombatView&&(C->IsShoulderView()||C->ActionState().Slash.Active())))DrawWorldLife(GM,P);
    if(GM&&C&&!bEquipmentOpen){
        FNRShopScreen Shop;
        if(GM->ReadCheckout(Shop)){
            const float Width=FMath::Min(371.f,W*.38f),X=W-Width-25.f,Y=FMath::Max(153.f,H*.41f-78.f);
            const float Bottom=Y+68.f+Shop.Items.Num()*34.f;
            const float Height=Shop.AtCounter?Bottom-Y+64.f:84.f;
            D.card(X,Y,Width,Height,10.f,Obsidian,Shop.AtCounter?Tone(Aqua.R,Aqua.G,Aqua.B,.48f):Border,true);
            D.accentBar(X+1,Y+8,Height-16,Shop.AtCounter?Aqua:Muted,Shop.AtCounter?Rose:Muted,3.5f);
            D.label(Shop.Name,X+16,Y+23,18,White,0,Width-121.f,false,true);
            D.label(FString::Printf(TEXT("%d CR"),Shop.Credits),X+Width-15,Y+23,16,Gold,1,91.f,false,true);
            D.box(X+16,Y+42,Width-32,1,Border);
            if(Shop.AtCounter){
                D.label(TEXT("商品"),X+22,Y+55,11,Muted,0.f,0.f,false,true);
                D.label(TEXT("所持"),X+Width-103,Y+55,11,Muted,1.f,0.f,false,true);
                D.label(TEXT("価格"),X+Width-23,Y+55,11,Muted,1.f,0.f,false,true);
                for(int32 I=0;I<Shop.Items.Num();++I){
                    const auto& Product=Shop.Items[I];
                    const bool Sel=Shop.Selection==I;
                    const float At=Y+68.f+I*34.f;
                    if(Sel)D.rrect(X+13,At,Width-26,30,6.f,Aqua,5);
                    const auto Color=Sel?Black:White;
                    D.label(Product.Name,X+22,At+15,14,Color,0,Width-181,false,Sel);
                    D.label(FString::Printf(TEXT("%d / %d"),Product.Count,Product.Limit),X+Width-103,At+15,12,
                        Product.Count>=Product.Limit&&!Sel?Rose:Color,1,51,false,Sel);
                    D.label(FString::Printf(TEXT("%d CR"),Product.Price),X+Width-23,At+15,13,
                        Product.Price>Shop.Credits&&!Sel?Rose:Color,1,66,false,true);
                }
                const auto& Pick=Shop.Items[Shop.Selection];
                const bool CanBuy=Pick.Count<Pick.Limit&&Pick.Price<=Shop.Credits;
                const auto Prompt=Pick.Count>=Pick.Limit?TEXT("これ以上持てません"):Pick.Price>Shop.Credits?TEXT("所持金が足りません"):TEXT("J / パッド右ボタン  購入");
                D.label(Shop.Message.IsEmpty()?FString(Prompt):Shop.Message,X+20,Bottom+17,14,CanBuy?Aqua:Gold,0,Width-40,false,true);
                D.label(TEXT("← →  商品を選ぶ     B  飲食する"),X+20,Bottom+43,12,Muted,0,Width-40,false,false);
            }else{
                D.label(Shop.Message.IsEmpty()?FString::Printf(TEXT("レジまで %.1f m   /   B で飲食"),Shop.Distance):Shop.Message,
                    X+16,Y+62,14,Muted,0,Width-33,false,false);
            }
        }else{
            const FString RetailHint=GM->ShopMessage();
            auto& Routes=GM->LocalServices();
            FNRTransitScene::FJourney Ride;
            const FString Notice=RetailHint.IsEmpty()||Routes.IsRiding()?GM->TransitPrompt(C->GetActorLocation()):RetailHint;
            if(Routes.Journey(Ride)){
                const float BoxWidth=FMath::Min(572.f,W*.53f),X=(W-BoxWidth)*.5f,Y=H*.735f-57.f;
                const auto Highlight=Ride.Reserved?Gold:Aqua;
                D.card(X,Y,BoxWidth,98.f,11.f,Obsidian,Tone(Highlight.R,Highlight.G,Highlight.B,.52f),true);
                D.accentBar(X+1,Y+10,77.f,Highlight,Aqua,3.f);
                D.label(Ride.Vehicle,X+18,Y+15,12,Muted,0,BoxWidth*.61f,false,true);
                D.label(Ride.Info,X+BoxWidth-18,Y+15,12,Highlight,1,BoxWidth*.32f,false,true);
                const FString Label=Ride.Leaving?TEXT("降車　"):Ride.Waiting?TEXT("停車中　"):TEXT("次は　");
                D.label(Label+Ride.Station,X+18,Y+42,19,White,0,Ride.After.IsEmpty()?BoxWidth-36:BoxWidth*.63f,false,true);
                if(!Ride.After.IsEmpty())D.label(FString(TEXT("→  "))+Ride.After,X+BoxWidth-17,Y+43,13,Muted,1,BoxWidth*.30f,false,true);
                D.box(X+18,Y+62,BoxWidth-36,2,Tone(Muted.R,Muted.G,Muted.B,.45f));
                if(Ride.Progress>=0.)D.box(X+18,Y+62,(BoxWidth-36)*float(Ride.Progress),2,Highlight);
                D.label(Notice,X+18,Y+80,13,Highlight,0,BoxWidth-36,false,true);
            }else if(!Notice.IsEmpty()){
                const float BoxWidth=FMath::Min(560.f,W*.58f);
                D.card((W-BoxWidth)*.5f,H*.73f,BoxWidth,36.f,18.f,Obsidian,Tone(Aqua.R,Aqua.G,Aqua.B,.45f),true);
                D.label(Notice,W*.5f,H*.73f+18.f,14,Aqua,.5f,BoxWidth-24.f,false,true);
            }
        }
    }

    // Only show resources that are backed by the current character state.
    if(Driver){
        const auto& Gear=Driver->Gear();
        const float DockH=C?56.f:36.f;
        D.card(20,16,158,DockH,9.f,Obsidian,Border,true);
        auto bar=[&](float y,float f,Tone color,Tone colorEnd,int type){
            const float fillW=112.f*FMath::Clamp(f,0.f,1.f);
            D.disk(36,y,9.f,Tone(1.f,1.f,1.f,.06f),20);
            D.rrect(49,y-4,114,8,4.f,Tone(1.f,1.f,1.f,.10f),4);
            if(fillW>2.f)D.hgrad(50,y-3,fillW,6,color,colorEnd);
            if(type==0){
                D.disk(34,y-1,2.6f,color,16); D.disk(38,y-1,2.6f,color,16);
                D.poly({{31.5f,y},{40.5f,y},{36,y+4.8f}},color);
                D.box(106,y-3,1.2f,6,Obsidian);
            }else if(type==1){
                D.poly({{37,y-5},{32,y+1},{36,y+1}},color);
                D.poly({{35,y+5},{40,y-1},{36,y-1}},color);
            }else D.icon(0,36,y,.36f,color);
        };
        bar(34,float(Gear.health*.01),Gear.health<30.?Danger:Safe,Gear.health<30.?Gold:Aqua,0);
        if(C)bar(54,C->GetStamina()*.01f,Aqua,Lilac,1);
        if(C&&C->InWater())D.pill(TEXT("水泳"),188,34,19.f,Tone(Aqua.R,Aqua.G,Aqua.B,.22f),Aqua,0.f,9.f,true);
        int wanted=FMath::Clamp(Driver->Heat().Stars(),0,5);
        float row=106;
        if(wanted||pursuing){
            const auto& Ec=NREconomy::Get();
            const bool FlashStar=!Ec.bEscaping||FMath::Fmod(FPlatformTime::Seconds(),0.5)<0.25;
            D.card(W-152,row-14,132,28,14.f,Obsidian,wanted?Tone(Rose.R,Rose.G,Rose.B,.45f):Border,true);
            for(int i=0;i<5;++i){
                const float x=W-38-23*i;
                if(i<wanted&&FlashStar)D.disk(x,row,10.5f,Tone(Rose.R,Rose.G,Rose.B,.22f),18);
                D.star(x,row,8.5f,i<wanted?(FlashStar?White:Tone(Rose.R,Rose.G,Rose.B,.45f)):Tone(1.f,1.f,1.f,.14f));
            }
            row+=28;
            if(Ec.bEscaping&&wanted>0){
                D.card(W-150,row-11,130,22,11.f,Obsidian,Tone(Aqua.R,Aqua.G,Aqua.B,.7f),false);
                D.label(FString::Printf(TEXT("逃走中 %.0fs"),Ec.EscapeTimer),W-85,row,12,Aqua,.5f,120,false,true);
                row+=28;
            }else if(pursuing){
                const bool Pulse=(FPlatformTime::Seconds()-std::floor(FPlatformTime::Seconds()))<.5;
                const Tone Alert=Pulse?Danger:Aqua;
                D.card(W-126,row-11,106,22,11.f,Obsidian,Tone(Alert.R,Alert.G,Alert.B,.65f),false);
                D.disk(W-114,row,3.5f,Alert,16);
                D.label(TEXT("追跡中"),W-32,row,12,White,1.f,0.f,false,true);
                row+=28;
            }
        }
        if(C&&!bEquipmentOpen)NRCombatDisplay::Main(D,*C,row);
        if(C&&C->HurtTime()>0){
            const float A=FMath::Clamp(C->HurtTime()*.48f,0.f,.55f);
            const Tone Edge(Danger.R,Danger.G,Danger.B,A);
            const Tone Zero(Danger.R,Danger.G,Danger.B,0.f);
            D.vgrad(0,0,W,72.f,Edge,Zero);
            D.vgrad(0,H-72.f,W,72.f,Zero,Edge);
            D.hgrad(0,0,84.f,H,Edge,Zero);
            D.hgrad(W-84.f,0,84.f,H,Zero,Edge);
        }
        if(C&&Gear.health<=0)D.label(TEXT("回復中"),W*.5f,H*.44f,23,White,.5f);
    }
    if(C&&!bEquipmentOpen&&!CombatView&&(C->HasLineTarget()||C->Swinging())){
        FVector2D Point;
        if(PC->ProjectWorldLocationToScreen(C->LinePoint(),Point,true)){
            const float sx=float(Point.X)*W/Canvas->SizeX,sy=float(Point.Y)*H/Canvas->SizeY;
            if(sx>16&&sx<W-16&&sy>53&&sy<H-40){
                for(float Side:{-1.f,1.f})for(float Vertical:{-1.f,1.f})
                    D.line(sx+Side*6,sy,sx,sy+Vertical*6,C->Swinging()?White:Aqua,1.5);
                if(C->Swinging())D.disk(sx,sy,2.4f,Aqua);
                else D.label(TEXT("Q"),sx,sy+16,11,White,.5);
            }
        }
    }
    if(Menu.ShowHeading){
    // Bearing strip follows the camera, while the radar follows travel orientation.
    FVector viewPosition=P->GetActorLocation();
    FRotator viewRotation=P->GetActorRotation();
    if(PC)PC->GetPlayerViewPoint(viewPosition,viewRotation);
    const double heading=NRHUDMath::Heading(GM?GM->GeographicHeading(viewRotation.Yaw):viewRotation.Yaw);
    const TCHAR* names[]={TEXT("N"),TEXT("NE"),TEXT("E"),TEXT("SE"),TEXT("S"),TEXT("SW"),TEXT("W"),TEXT("NW")};
    const float center=W*.5f;
    D.card(center-160,16,320,30,15.f,Tone(.012f,.016f,.030f,.62f),Border,false);
    D.line(center-144,31,center+144,31,Tone(1.f,1.f,1.f,.22f),1.f);
    for(int mark=0;mark<72;mark++){
        const double delta=NRHUDMath::Heading(mark*5.-heading+180.)-180.;
        if(std::abs(delta)>58.)continue;
        float x=center+float(delta)*2.4f;
        if(mark%9==0){
            D.disk(x,31,11,Obsidian,20);
            D.label(names[mark/9],x,31,12,mark==0?Rose:White,.5f,0.f,false,true);
        }else D.line(x,27,x,mark%3==0?36:32,Tone(1.f,1.f,1.f,mark%3==0?.72f:.32f),1.f);
    }
    D.poly({{center-4.5f,47},{center+4.5f,47},{center,40}},Rose);
    }
    if(GM){
        const int32 minutes=FMath::FloorToInt(GM->GetHour()*60.f+0.001f)%1440;
        D.card(W-124,14,104,26,13.f,Obsidian,Border,false);
        D.label(FString::Printf(TEXT("[F4] %02d:%02d"),minutes/60,minutes%60),W-72,27,14,White,.5f,0.f,false,true);
        const auto& Ec=NREconomy::Get();
        D.card(W-212,44,192,24,10.f,Obsidian,Tone(Gold.R,Gold.G,Gold.B,.45f),false);
        D.label(FString::Printf(TEXT("手持ち %s / 銀行 %s"),*NREconomy::FormatYen(Ec.HandCash),*NREconomy::FormatYen(Ec.BankBalance)),W-116,56,10,Gold,.5f,184,false,true);
        if(NRAudio::RadioStation()>0){
            D.card(W-176,72,156,22,10.f,Obsidian,Tone(Aqua.R,Aqua.G,Aqua.B,.55f),false);
            D.label(FString::Printf(TEXT("♪ %s"),NRAudio::RadioStationName()),W-98,83,10,Aqua,.5f,144,false,true);
        }
        if(Ec.bTaxiActive){
            const float TDistM=float(FVector::Dist2D(P->GetActorLocation(),Ec.TaxiTarget)*0.01);
            D.card(W*.5f-135,54,270,30,15.f,Obsidian,Tone(Gold.R,Gold.G,Gold.B,.85f),true);
            D.label(FString::Printf(TEXT("タクシー目的地 %.0fm  /  報酬 %s"),TDistM,*NREconomy::FormatYen(Ec.TaxiReward)),W*.5f,69,13,Gold,.5f,252,false,true);
        }
        const double NowHud=FPlatformTime::Seconds();
        if(!Ec.Notice.IsEmpty()&&NowHud<Ec.NoticeUntil){
            const float NW=FMath::Min(560.f,W*.62f);
            D.card((W-NW)*.5f,H*.14f,NW,38.f,19.f,Obsidian,Tone(Aqua.R,Aqua.G,Aqua.B,.8f),true);
            D.label(Ec.Notice,W*.5f,H*.14f+19.f,14,White,.5f,NW-24.f,false,true);
        }
        if(Ec.OverlayKind==1||Ec.OverlayKind==2){
            const bool Busted=(Ec.OverlayKind==2);
            const Tone Tint=Busted?Tone(.03f,.12f,.28f,.78f):Tone(.30f,.02f,.03f,.78f);
            D.box(0,0,W,H,Tint);
            D.card(0,H*.40f,W,H*.20f,0.f,Tone(.01f,.01f,.02f,.72f),Tone(0,0,0,0),false);
            D.label(Busted?TEXT("busted"):TEXT("wasted"),W*.5f,H*.48f,68,White,.5f,W*.9f,true,true);
            D.label(FString::Printf(TEXT("手持ち現金 %s を失いました（銀行・自宅金庫・不動産は保護）"),*NREconomy::FormatYen(Ec.LastLostCash)),W*.5f,H*.56f,16,Gold,.5f,W*.85f,false,true);
        }
        DrawSourceNotes(GM,P);
    }
    if(!C){
        if(Menu.ShowRadar&&!racing&&BayGuide.Shown)DrawBayGuide();
        const float Kmh=float(P->GetVelocity().Size()*.036);
        const float SpeedRatio=FMath::Clamp(Kmh/220.f,0.f,1.f);
        float speedY=H-(racing?192.f:84.f);
        D.card(W-212,speedY-28,192,84,10.f,Obsidian,Border,true);
        D.rrect(W-198,speedY+24,164,5,2.5f,Tone(1.f,1.f,1.f,.12f),3);
        if(SpeedRatio>.01f)D.hgrad(W-198,speedY+24,164*SpeedRatio,5,Aqua,SpeedRatio>.72f?Rose:Gold);
        D.label(FString::Printf(TEXT("%03.0f"),Kmh),W-78,speedY-2,36,White,1.f,112,true,true);
        D.label(TEXT("KM/H"),W-30,speedY+4,12,Aqua,1.f,0.f,false,true);
        auto* RoadCar=Cast<ANRPlayerRoadPawn>(P);
        if(RoadCar&&PC&&PC->DriverEyes()&&!racing){
            // First-person linked analog/digital instrument cluster (Slate vector + SDF).
            const float CX=W*.5f,CY=H-92.f,R=62.f;
            const float RPM=RoadCar->EstimatedRpm();
            const float SpeedFrac=FMath::Clamp(Kmh/220.f,0.f,1.f);
            const float RpmFrac=FMath::Clamp(RPM/7000.f,0.f,1.f);
            D.card(CX-172.f,CY-72.f,344.f,138.f,14.f,Obsidian,BorderBright,true);
            // Left dial: Speedometer
            const float SX=CX-82.f,RX=CX+82.f;
            D.disk(SX,CY,R,Tone(.012f,.016f,.028f,.95f),48);
            D.ring(SX,CY,R,BorderBright,1.5f,64);
            D.arcRing(SX,CY,R-6.f,R-2.f,-2.35f,-2.35f+4.70f*SpeedFrac,SpeedFrac>.75f?Danger:Aqua,32);
            const float SAng=-2.35f+4.70f*SpeedFrac;
            D.line(SX,CY,SX+FMath::Sin(SAng)*(R-12.f),CY-FMath::Cos(SAng)*(R-12.f),Danger,2.4f);
            D.disk(SX,CY,4.5f,White,16);
            D.label(FString::Printf(TEXT("%.0f"),Kmh),SX,CY+22.f,22,White,.5f,70,true,true);
            D.label(TEXT("KM/H"),SX,CY+40.f,10,Aqua,.5f,50,false,true);
            // Right dial: Tachometer
            D.disk(RX,CY,R,Tone(.012f,.016f,.028f,.95f),48);
            D.ring(RX,CY,R,BorderBright,1.5f,64);
            D.arcRing(RX,CY,R-6.f,R-2.f,-2.35f,-2.35f+4.70f*RpmFrac,RpmFrac>.80f?Danger:Gold,32);
            const float RAng=-2.35f+4.70f*RpmFrac;
            D.line(RX,CY,RX+FMath::Sin(RAng)*(R-12.f),CY-FMath::Cos(RAng)*(R-12.f),Gold,2.2f);
            D.disk(RX,CY,4.5f,White,16);
            D.label(FString::Printf(TEXT("%.1f"),RPM*0.001f),RX,CY+22.f,20,White,.5f,60,true,true);
            D.label(TEXT("×1000 RPM"),RX,CY+40.f,9,Gold,.5f,64,false,true);
            // Center status pills: Gear / Lights / Wipers / Door
            const TCHAR* Gear=RoadCar->IsReversing()?TEXT("R"):Kmh<1.f?TEXT("P"):TEXT("D");
            D.pill(Gear,CX,CY-28.f,24.f,RoadCar->IsReversing()?Tone(Danger.R,Danger.G,Danger.B,.28f):Tone(Aqua.R,Aqua.G,Aqua.B,.22f),White,.5f,12.f,true);
            const int32 LM=RoadCar->LightingMode();
            const TCHAR* LStr=LM==0?TEXT("L:OFF"):LM==1?TEXT("L:LOW"):LM==2?TEXT("L:HIGH"):TEXT("L:AUTO");
            D.pill(LStr,CX,CY+2.f,18.f,Tone(Gold.R,Gold.G,Gold.B,.18f),Gold,.5f,8.f,true);
            const int32 WM=RoadCar->WiperSetting();
            const TCHAR* WStr=WM==0?TEXT("U:WIPER OFF"):WM==1?TEXT("U:LOW"):TEXT("U:HIGH");
            D.pill(WStr,CX,CY+26.f,18.f,WM>0?Tone(Aqua.R,Aqua.G,Aqua.B,.22f):Tone(1.f,1.f,1.f,.08f),WM>0?Aqua:Muted,.5f,8.f,true);
            if(RoadCar->IsDoorOpen())D.pill(TEXT("DOOR OPEN"),CX,CY+50.f,17.f,Tone(Danger.R,Danger.G,Danger.B,.26f),Danger,.5f,8.f,true);
        }
        auto* Craft=Cast<ANRTransportPawn>(P);
        const FString RoadState=PC?PC->RoadDrivingStatus():FString();
        D.label(Craft?Craft->Status():Race.running?TEXT("F10  中止"):Race.finished?TEXT("F10  再挑戦"):
            !RoadState.IsEmpty()?RoadState:RoutePoints.Num()>1&&ActiveParkingVisit.Path.IsEmpty()?TEXT("F10  タイムトライアル"):TEXT("E  降車"),W-30,speedY+42,12,Muted,1.f,172,false,true);
    }
    if(racing){
        const bool rival=GM&&GM->RoadActions().HasRacer();
        const double finish=rival?GM->RoadActions().RaceFinish():-1;
        const double progress=NRDash::progress(Race.next,Race.total,Race.finished);
        const bool ahead=(!rival||Race.finished)?(finish<0||Race.seconds<=finish):(finish<0&&Race.next>=GM->RoadActions().RaceProgress());
        D.card(W-238,H-125,218,102,10.f,Obsidian,Tone(Rose.R,Rose.G,Rose.B,.45f),true);
        D.rrect(W-226,H-119,194,4,2.f,Tone(1.f,1.f,1.f,.12f),3);
        if(progress>.005)D.hgrad(W-226,H-119,float(progress*194),4,Rose,Gold);
        D.label(Race.finished?TEXT("ゴール"):TEXT("進行度"),W-225,H-103,12,Muted,0.f,0.f,false,true);
        D.label(FString::Printf(TEXT("%d%%"),int(progress*100)),W-34,H-103,15,White,1.f,0.f,false,true);
        D.label(rival?(ahead?TEXT("1 / 2"):TEXT("2 / 2")):TEXT("単独"),W-225,H-74,23,White,0.f,0.f,true,true);
        const int ms=FMath::FloorToInt(Race.seconds*1000);
        D.label(FString::Printf(TEXT("%02d:%02d.%03d"),ms/60000,(ms/1000)%60,ms%1000),W-34,H-74,23,White,1.f,128,true,true);
        FString detail=FString::Printf(TEXT("GATE  %d / %d"),Race.next,Race.total);
        if(rival)detail=finish<0?FString::Printf(TEXT("RIVAL  %d / %d"),GM->RoadActions().RaceProgress(),Race.total):FString::Printf(TEXT("RIVAL  %.2fs"),finish);
        D.label(detail,W-225,H-43,12,Muted,0.f,141,false,true);
        D.label(Race.finished?(rival?(ahead?TEXT("勝利"):TEXT("敗北")):TEXT("DONE")):TEXT("走行中"),W-34,H-43,12,Rose,1.f,0.f,false,true);
    }
    if(bPhoneOpen&&!bEquipmentOpen){
        const float PW=252.f,PH=408.f;
        const float PX=W-PW-22.f,PY=H-PH-(C?22.f:122.f);
        const int32 MinNow=GM?(FMath::FloorToInt(GM->GetHour()*60.f+0.001f)%1440):0;
        const int32 Stars=Driver?Driver->Heat().Stars():0;
        const float Spd=float(P->GetVelocity().Size()*.036);
        D.card(PX-4,PY-4,PW+8,PH+8,22.f,Tone(.02f,.028f,.046f,.96f),Tone(.28f,.38f,.54f,.85f),true);
        D.card(PX,PY,PW,PH,18.f,Tone(.035f,.052f,.09f,.95f),Border,false);
        D.rrect(PX+PW*.5f-32.f,PY+6.f,64.f,5.f,2.5f,Tone(.14f,.19f,.28f,1.f),3);
        D.label(FString::Printf(TEXT("%02d:%02d"),MinNow/60,MinNow%60),PX+16.f,PY+25.f,13,White,0.f,60,false,true);
        D.label(TEXT("5G  92%"),PX+PW-16.f,PY+25.f,11,Aqua,1.f,70,false,true);
        D.hgrad(PX+12.f,PY+38.f,PW-24.f,2.f,Aqua,Rose);
        D.label(TEXT("NIGHT RELAY OS"),PX+16.f,PY+54.f,14,White,0.f,180,false,true);
        if(Stars>0){
            D.pill(FString::Printf(TEXT("手配 ★%d"),Stars),PX+PW-56.f,PY+54.f,18.f,Tone(Danger.R,Danger.G,Danger.B,.28f),Danger,.5f,8.f,true);
        }
        // Radio card
        D.card(PX+12.f,PY+72.f,PW-24.f,58.f,10.f,Tone(.06f,.09f,.15f,.95f),Tone(Aqua.R,Aqua.G,Aqua.B,.45f),false);
        D.label(TEXT("ラジオ  [O] 局切替"),PX+22.f,PY+88.f,10,Muted,0.f,180,false,true);
        D.label(NRAudio::RadioStationName(),PX+22.f,PY+111.f,15,NRAudio::RadioStation()>0?Aqua:White,0.f,205,false,true);
        // Dispatch & apps grid
        D.label(TEXT("クイック操作"),PX+16.f,PY+148.f,11,Muted,0.f,140,false,true);
        struct FPhoneApp { const TCHAR* Key; const TCHAR* Name; FLinearColor Accent; };
        const FPhoneApp Apps[]={
            {TEXT("F2"),TEXT("銀行・経営・仕事"),Gold},
            {TEXT("F4"),TEXT("時間・天気"),Aqua},
            {TEXT("V"),TEXT("愛車 配車"),Aqua},
            {TEXT("N"),TEXT("車両切替(11種)"),Gold},
            {TEXT("G"),TEXT("通行人 取り立て"),Rose},
            {TEXT("M"),TEXT("ワールド地図"),Aqua},
            {TEXT("L"),TEXT("ライト切替"),Gold},
            {TEXT("F5"),TEXT("セーブ保存"),Safe},
        };
        for(int32 I=0;I<8;++I){
            const int32 Col=I%2,Row=I/2;
            const float AX=PX+12.f+Col*116.f,AY=PY+160.f+Row*42.f;
            D.card(AX,AY,110.f,36.f,8.f,Tone(.07f,.10f,.16f,.95f),Tone(Apps[I].Accent.R,Apps[I].Accent.G,Apps[I].Accent.B,.40f),false);
            D.pill(Apps[I].Key,AX+22.f,AY+18.f,17.f,Tone(Apps[I].Accent.R,Apps[I].Accent.G,Apps[I].Accent.B,.22f),Apps[I].Accent,.5f,6.f,true);
            D.label(Apps[I].Name,AX+42.f,AY+18.f,11,White,0.f,64,false,true);
        }
        // Live street news ticker
        const FString News=Stars>0?TEXT("速報：警察が周辺で追跡中！"):
            Spd>120.f?TEXT("話題：超高速走行を目撃情報あり"):
            (MinNow>=18*60||MinNow<6*60)?TEXT("街：ネオン点灯・夜間交通稼働中"):
            TEXT("街：公共交通・各路線は平常運行");
        D.card(PX+12.f,PY+336.f,PW-24.f,44.f,8.f,Tone(.06f,.085f,.14f,.95f),Tone(Rose.R,Rose.G,Rose.B,.40f),false);
        D.label(TEXT("LIVE 街フィード"),PX+22.f,PY+349.f,9,Rose,0.f,160,false,true);
        D.label(News,PX+22.f,PY+367.f,11,White,0.f,205,false,false);
        D.label(TEXT("[Z] スマホを閉じる"),PX+PW*.5f,PY+PH-13.f,10,Muted,.5f,180,false,true);
    }
    if(bEquipmentOpen&&C)DrawLoadout(C);
}

void ANRHUD::SessionSources(ANRGameMode* GM,APawn* Pawn){
    TArray<FString> credits;
    auto add=[&](const FString& note){
        if(note.IsEmpty())return;
        for(const auto& existing:credits)if(existing.Contains(note))return;
        credits.RemoveAll([&](const FString& old){return note.Contains(old);});
        credits.Add(note);
    };
    for(const auto& Row:GM->SurveyRecords(Pawn->GetActorLocation()))add(Row);
    add(GM->VectorAttribution()); add(GM->TerrainAttribution());
    add(GM->GetDetailAttribution()); add(GM->NearPhotoAttribution()); add(GM->Observed3DAttribution()); add(GM->CompositeAttribution()); if(GM->HasWaterVisual())add(TEXT("Overture water polygons (ODbL) | approximate visual level"));
    if(GM->HasGsiPhotos()&&!GM->GetDetailAttribution().Contains(TEXT("Axelspace")))add(TEXT("GSI Japan | GRUS (c) Axelspace"));
    // Actual terrain and raster source are reported through the world attribution.
    add(GM->Transit().Credit); add(GM->FacilityAttribution());
    const FVector2D geo=GM->GeographicPosition(Pawn->GetActorLocation());
    double bed=0,lakeZ=0,lakeDepth=0;
    bool ocean=false;
    if(GM->WaterBed(geo,bed,&ocean)){
        add(FString::Printf(TEXT("ETOPO 2022 relief %.0f m (EGM2008)"),bed));
        if(ocean)add(FString::Printf(TEXT("Mean ocean reference 0m | depth ~%.0fm (not local sounding)"),-bed));
    }
    if(!ocean&&GM->LakeReference(geo,lakeZ,lakeDepth))add(FString::Printf(TEXT("HydroLAKES CC BY 4.0 | surface %.0fm | lake mean depth %.1fm"),lakeZ,lakeDepth));
    add(GM->MappedRoadFixtureStatus());add(GM->MappedRoadAccessStatus());
    add(GM->MapPlaceAttribution());add(GM->DisplayEvidence(Pawn->GetActorLocation()));
    add(GM->GroundPhotoStatus(Pawn->GetActorLocation()));
    Menu.Credits.Reset();
    for(FString Note:credits){
        while(Note.Len()>72){
            int32 Split=72;
            while(Split>39&&Note[Split]!=TCHAR(32)&&Note[Split]!=TCHAR(124))--Split;
            if(Split<=39)Split=72;
            Menu.Credits.Add(Note.Left(Split));Note.RightChopInline(Split);Note.TrimStartInline();
        }
        if(!Note.IsEmpty())Menu.Credits.Add(Note);
    }
}
void ANRHUD::DrawSourceNotes(ANRGameMode* GM,APawn* Pawn){
    using namespace NRDash;
    const Paint D(*this,Canvas);const float width=D.w-538;
    float y=D.h-12;
    if(Menu.Detail<2){
        FString By=TEXT("© OpenStreetMap contributors   /   Overture Maps   /   Terrain Tiles");
        if(GM->HasGsiPhotos())By+=TEXT("   /   GSI Japan · GRUS © Axelspace");
        if(GM->GetDetailAttribution().Contains(TEXT("PLATEAU"))||GM->VectorAttribution().Contains(TEXT("PLATEAU")))By+=TEXT("   /   PLATEAU");
        if(GM->HasWaterVisual())By+=TEXT("   /   Overture Water");
        if(!GM->Transit().Credit.IsEmpty())By+=TEXT("   /   GTFS");
        D.label(By,D.w*.5f,y,11,Muted,.5f,width);y-=15;
        D.label(TEXT("ESC    メニュー・出典"),D.w*.5f,y,12,White,.5f,width);y-=21;
    }else{
    SessionSources(GM,Pawn);const auto& credits=Menu.Credits;
    FString row;
    auto flush=[&](){if(row.IsEmpty())return;D.label(row,D.w*.5f,y,11,Muted,.5f,width);y-=13;row.Reset();};
    for(const FString& note:credits){
        if(!row.IsEmpty()&&row.Len()+note.Len()>102)flush();
        if(!row.IsEmpty())row+=TEXT("   /   ");
        row+=note;
    }
    flush();
    const FString GroundQuality=GM->GroundPhotoStatus(Pawn->GetActorLocation());
    if(!GroundQuality.IsEmpty()){D.label(GroundQuality,D.w*.5f,y,12,White,.5f,width);y-=15;}
    const FString FrameEvidence=GM->DisplayEvidence(Pawn->GetActorLocation());
    if(!FrameEvidence.IsEmpty()){D.label(FrameEvidence,D.w*.5f,y,12,White,.5f,width);y-=15;}
    const auto& RoadFixtures=GM->MappedRoadFixtureStatus();
    if(!RoadFixtures.IsEmpty()){D.label(RoadFixtures,D.w*.5f,y,11,Muted,.5f,width);y-=13;}
    const auto& RoadAccess=GM->MappedRoadAccessStatus();
    if(!RoadAccess.IsEmpty()){
        D.tag(D.w*.5f-304,y-13,608,21,Glass);
        D.label(RoadAccess,D.w*.5f,y-6,13,White,.5f,590);y-=25;
    }
    }
    if(!GM->FacilityStatus().IsEmpty()){D.label(GM->FacilityStatus(),D.w*.5f,y,12,White,.5f,width);y-=15;}
    if(GM->IsMapBusy()||GM->MapStatus()!=PreviousStatus){PreviousStatus=GM->MapStatus();StatusUntil=FPlatformTime::Seconds()+6.;}
    if(Menu.Detail>0&&FPlatformTime::Seconds()<StatusUntil&&!PreviousStatus.IsEmpty()&&(GM->IsMapBusy()||Menu.Detail==2||PreviousStatus.Contains(TEXT("failed")))){
        D.tag(D.w*.5f-240,y-20,480,23,Glass);
        D.label(PreviousStatus,D.w*.5f,y-8,14,White,.5f,462);
    }
}


// Local tile uses the existing approximate tangent plane: north=X, east=Y, metres -> cm.
double ANRGameMode::GroundHeight(double North,double East,bool bVisual) const {
    if(GridN<2)return 0;
    const double U=FMath::Clamp(East/(RegionSize*100)+.5,0.0,1.0)*(GridN-1);
    const double V=FMath::Clamp(.5-North/(RegionSize*100),0.0,1.0)*(GridN-1);
    int32 X=FMath::Min(int32(U),GridN-2),Y=FMath::Min(int32(V),GridN-2);
    double A=U-X,B=V-Y;
    if (const auto* Patch=TransportGrade.Find(FIntPoint(X,Y))) return Patch->At(A,B);
    return BaseGroundHeight(North,East);
}
double ANRGameMode::BaseGroundHeight(double North,double East) const {
    if(GridN<2)return 0;
    const double U=FMath::Clamp(East/(RegionSize*100)+.5,0.0,1.0)*(GridN-1);
    const double V=FMath::Clamp(.5-North/(RegionSize*100),0.0,1.0)*(GridN-1);
    int32 X=FMath::Min(int32(U),GridN-2),Y=FMath::Min(int32(V),GridN-2);
    double A=U-X,B=V-Y;
    if(const auto* Detail=LocalRoadGrade.Find(FIntPoint(X,Y)))return Detail->At(A,B);
    if(!OpenHeights.IsEmpty()&&TileGrid>1){
        const int32 Id=(Y/(TileGrid-1))*TileWidth+X/(TileGrid-1);
        if(const auto* Fine=OpenHeights.Find(Id))if(*Fine)if(const auto* Patch=(*Fine)->Find({X,Y}))return Patch->At(A,B);
    }
    const TArray<double>& Ground=CollisionHeights.Num()==Heights.Num()?CollisionHeights:Heights;
    double H00=Ground[Y*GridN+X],H10=Ground[Y*GridN+X+1],H01=Ground[(Y+1)*GridN+X],H11=Ground[(Y+1)*GridN+X+1];
    double H=A+B<=1?H00+(H10-H00)*A+(H01-H00)*B:H11+(H01-H11)*(1-A)+(H10-H11)*(1-B);
    return (H-ReferenceHeight)*100;
}
#include "NRTunnelRuntime.inl"
bool ANRGameMode::LoadTerrain(const TSharedPtr<FJsonObject>& Root){
    const TSharedPtr<FJsonObject>* T=nullptr;const TArray<TSharedPtr<FJsonValue>>* A=nullptr;double N=0,S=0;
    if(!Root->TryGetObjectField(TEXT("terrain"),T)||!T||!T->IsValid()||!(*T)->TryGetNumberField(TEXT("n"),N)||!FMath::IsFinite(N)||N<2||N>321||N!=int32(N)||!Root->TryGetNumberField(TEXT("size"),S)||!FMath::IsFinite(S)||S<10||S>15000||!(*T)->TryGetArrayField(TEXT("heights"),A)||A->Num()!=int32(N*N))return false;
    TArray<double> Valid;for(const auto& V:*A){double H;if(!V->TryGetNumber(H)||!FMath::IsFinite(H)||H< -12000||H>10000)return false;Valid.Add(H);}
    // Old v1 active windows overwrote the source DEM. Force automatic rebuilding from raw tile caches.
    const TSharedPtr<FJsonObject>* Rules=nullptr;double RuleVersion=0;
    if((*T)->TryGetObjectField(TEXT("conditioning"),Rules)&&Rules&&Rules->IsValid()&&(*Rules)->TryGetNumberField(TEXT("version"),RuleVersion)&&RuleVersion==1)return false;
    ClearTerrainBakes();CancelRoadPublication();LocalRoadGrade.Reset();TransportGrade.Reset();TransportSections.Reset();GradedSections.Reset();RoadFormation.Reset();
    CollisionHeights.Empty();const TArray<TSharedPtr<FJsonValue>>* Repair=nullptr;
    if((RuleVersion==2||RuleVersion==3)&&(*T)->TryGetArrayField(TEXT("collisionHeights"),Repair)&&Repair&&Repair->Num()==Valid.Num()){
        TArray<double> Checked;bool Safe=true;int32 Side=int32(N);
        for(int32 I=0;I<Repair->Num();++I){double H;bool Edge=I%Side==0||I%Side==Side-1||I<Side||I>=Side*(Side-1);if(!(*Repair)[I]->TryGetNumber(H)||!FMath::IsFinite(H)||FMath::Abs(H-Valid[I])>(Edge?0.000001:RuleVersion==3?.600001:.350001)){Safe=false;break;}Checked.Add(H);}if(Safe)CollisionHeights=MoveTemp(Checked);
    }
    #include "NRRiverRoadSupportRead.inl"
    // Preserve the existing bridge and terrain datum; bounded fine grade is applied below.
    SurfaceMaterial=Surface();InitCityMaterials();if(!SurfaceMaterial)UE_LOG(LogTemp,Error,TEXT("NightRelay: M_Surface missing from cooked content; terrain imagery cannot bind"));
    (*T)->TryGetStringField(TEXT("datum"),TerrainDatum);GridN=int32(N);RegionSize=S;Heights=MoveTemp(Valid);ReferenceHeight=Heights[(GridN/2)*GridN+GridN/2];
    TileWidth=1;TileGrid=GridN;const TSharedPtr<FJsonObject>* Window=nullptr;const TArray<TSharedPtr<FJsonValue>>* TileList=nullptr;
    if(Root->TryGetObjectField(TEXT("window"),Window)&&Window&&Window->IsValid()){
        double W=0,G=0;if((*Window)->TryGetNumberField(TEXT("width"),W)&&(*Window)->TryGetNumberField(TEXT("tileGrid"),G)&&(W==1||W==3||W==5)&&(G==65||G==97)&&int32(W)*(int32(G)-1)+1==GridN&&(*Window)->TryGetArrayField(TEXT("tiles"),TileList)&&TileList->Num()==int32(W*W)){TileWidth=int32(W);TileGrid=int32(G);}else TileList=nullptr;
    }
    if(TileList)for(const auto& V:*TileList){const TSharedPtr<FJsonObject>* O=nullptr;double X=0,Y=0,Z=0,IX=0,IY=0;bool Photo=false,Detail=false,Global=false,Sentinel=false,TemporalGround=false;if(!V->TryGetObject(O)||!O||!O->IsValid()||!(*O)->TryGetNumberField(TEXT("ix"),IX)||!(*O)->TryGetNumberField(TEXT("iy"),IY)||IX<0||IY<0||IX>=TileWidth||IY>=TileWidth||IX!=int32(IX)||IY!=int32(IY)||!(*O)->TryGetBoolField(TEXT("photo"),Photo)||!(*O)->TryGetNumberField(TEXT("z"),Z)||Z!=14||!(*O)->TryGetNumberField(TEXT("x"),X)||!(*O)->TryGetNumberField(TEXT("y"),Y)||!FMath::IsFinite(X)||!FMath::IsFinite(Y)||X<0||X>=16384||Y<0||Y>=16384||X!=int32(X)||Y!=int32(Y))continue;
        ReceiveOpenGrid(**O,int32(IY)*TileWidth+int32(IX),int32(X),int32(Y));
        (*O)->TryGetBoolField(TEXT("photoDetail"),Detail);(*O)->TryGetBoolField(TEXT("photoGlobal"),Global);(*O)->TryGetBoolField(TEXT("photoSentinel"),Sentinel);bool EOX=false,Swiss=false;(*O)->TryGetBoolField(TEXT("photoSwiss"),Swiss);(*O)->TryGetBoolField(TEXT("photoEOX"),EOX);FPhotoTile P;(*O)->TryGetBoolField(TEXT("photoTemporal"),TemporalGround);if(TemporalGround&&(!(*O)->TryGetStringField(TEXT("photoTemporalHash"),P.TemporalGroundHash)||P.TemporalGroundHash.Len()!=64))continue;P.Available=Photo;P.File=FPaths::Combine(WorldDir(),TEXT("regions"),FString::Printf(TEXT("14-%d-%d"),int32(X),int32(Y)),Swiss?TEXT("swiss-photo.jpg"):TemporalGround?TEXT("temporal-photo.jpg"):EOX?TEXT("eox-photo.jpg"):Sentinel?TEXT("sentinel-photo.jpg"):Global?TEXT("global-photo.jpg"):TEXT("photo.jpg"));P.Section=int32(IY)*TileWidth+int32(IX);P.Frame.Key=FIntPoint(int32(X),int32(Y));P.Center=TileCenter(P.Section);P.Radius=RegionSize*100/TileWidth*1.1;P.Detail=Detail;double DetailGrid=4;(*O)->TryGetNumberField(TEXT("photoDetailGrid"),DetailGrid);P.DetailGrid=DetailGrid==16?16:DetailGrid==8?8:4;(*O)->TryGetStringField(TEXT("photoAttribution"),P.Attribution);P.BaseAttribution=P.Attribution;(*O)->TryGetStringField(TEXT("photoBaseAttribution"),P.BaseAttribution);PhotoTiles.Add(P);
    }
    if(!PhotoTiles.ContainsByPredicate([](const FPhotoTile& P){return P.Available;}))UE_LOG(LogTemp,Warning,TEXT("NightRelay: terrain loaded but no verified aerial imagery tiles"));
    bTunnelLocalGeo=false;const TSharedPtr<FJsonObject>* Geo=nullptr;
    if(RegionSize==288.&&TerrainDatum==TEXT("NN2000")&&Root->TryGetObjectField(TEXT("measuredLocalGeo"),Geo)&&Geo&&Geo->IsValid()){
        const auto *O=(*Geo)->Values.Find(TEXT("origin")),*E=(*Geo)->Values.Find(TEXT("east")),*GeoNorth=(*Geo)->Values.Find(TEXT("north"));
        if(O&&E&&GeoNorth&&GeoPair(*O,TunnelGeoOrigin)&&GeoPair(*E,TunnelGeoEast)&&GeoPair(*GeoNorth,TunnelGeoNorth)&&
           FMath::Abs(TunnelGeoOrigin.X-CenterLon)<.0001&&FMath::Abs(TunnelGeoOrigin.Y-CenterLat)<.0001){
            const double D=TunnelGeoEast.X*TunnelGeoNorth.Y-TunnelGeoNorth.X*TunnelGeoEast.Y;
            bTunnelLocalGeo=D>1.e-11&&D<8.e-10;
        }
    }
    LoadVerifiedTunnelMouths(Root);
    return true;
}
#include "NRViaduct.inl"
#include "NRDeckBuildingClearance.inl"
#include "NRTerrainSkin.inl"
#include "NRTerrainBake.inl"
#include "NRRoadGradeSource.inl"
FVector ANRGameMode::TerrainVertex(int32 X,int32 Y) const {
    const double North=(.5-double(Y)/(GridN-1))*RegionSize*100.,East=(double(X)/(GridN-1)-.5)*RegionSize*100.;
    return FVector(North,East,GroundHeight(North,East));
}
FVector2D ANRGameMode::TileCenter(int32 Section) const {return FVector2D((.5-(Section/TileWidth+.5)/TileWidth)*RegionSize*100,((Section%TileWidth+.5)/TileWidth-.5)*RegionSize*100);}
bool ANRGameMode::AddTerrainTile(int32 Section,bool bNear,bool bRebuild,bool bAsyncCook){
    auto* Previous=TerrainTiles.Find(Section);if(!bRebuild&&Previous&&(!bNear||!FarTerrain.Contains(Section)))return true;
    if(!ValidTerrainRequest(Section))return false;
    if(bAsyncCook){
        RequestTerrainBake(Section,bNear,bRebuild);
        return true;
    }
    // The first supporting tile and open tunnel cuts must be collidable immediately.
    TerrainRequests.Remove(Section);
    if(TerrainWork&&TerrainWork->Section==Section)TerrainWork->bDiscard=true;
    FTerrainBake Bake(*this,Section,bNear,nullptr);
    auto Packed=Bake.Build();
    auto* Mesh=AttachTerrain(Packed,Section,bNear,false);
    if(!Mesh)return false;
    InstallTerrain(Section,bNear,Mesh,Packed.bCarved);
    return true;
}
void ANRGameMode::InstallTerrain(int32 Section,bool bNear,UProceduralMeshComponent* Mesh,bool bCarved){
    CommitOpenHeights(Section,Mesh);
    auto* Previous=TerrainTiles.Find(Section);
    if(bCarved)RiverBedsApplied.Add(Section);else RiverBedsApplied.Remove(Section);
    Mesh->SetVisibility(true);
    if(bNear)Mesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
    if(!bNear){Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);FarTerrain.Add(Section);}else FarTerrain.Remove(Section);
    // Source photography is optional. Natural pigments still need metric detail on DEM-only tiles.
    if(SurfaceMaterial&&!CityGroundMaterials.Contains(Section)){
        auto* Base=UMaterialInstanceDynamic::Create(SurfaceMaterial,this);
        if(Base){TerrainParameters(Base);CityGroundMaterials.Add(Section,Base);}
    }
    // Preserve the existing GPU texture across far -> near mesh replacement.
    if(auto* Resident=CityGroundMaterials.Find(Section)){if(IsValid(Resident->Get()))Mesh->SetMaterial(0,Resident->Get());}
    const bool bPendingPromotion=Previous&&IsValid(Previous->Get())&&PendingPhotoMesh.Get()==Previous->Get()&&PendingPhoto.Section==Section;
    if(bPendingPromotion)PendingPhotoMesh=Mesh;
    if(Previous&&IsValid(Previous->Get())){Previous->Get()->GetOwner()->Destroy();}
    TerrainTiles.Add(Section,Mesh);if(bNear)++GroundMeshRevision;
}
void ANRGameMode::StreamTerrain(const FVector2D& Position,bool Initial,bool bAllowFar){
    const double Span=RegionSize*100/TileWidth;TArray<int32> Candidates;for(int32 I=0;I<TileWidth*TileWidth;++I)Candidates.Add(I);
    const FVector2D Drive=Initial?FVector2D::ZeroVector:DriveStreamVelocity();
    const auto Arrival=[&](int32 Index){const FVector2D C=TileCenter(Index);return NRDriveStream::Arrival(Position.X,Position.Y,Drive.X,Drive.Y,C.X,C.Y,Span*.5);};
    Candidates.Sort([&](int32 A,int32 B){return NRDriveStream::Prefer(Arrival(A),Arrival(B),(TileCenter(A)-Position).SizeSquared(),(TileCenter(B)-Position).SizeSquared());});
    int32 Added=0;for(int32 I:Candidates){const bool Near=I==Candidates[0]||std::isfinite(Arrival(I))||(TileCenter(I)-Position).Size()<=Span*1.1;if(!Near&&(!bAllowFar||(Initial&&TileWidth>3)))continue; // sorted near first; normal 3×3 begins without a far-ground void
        if(!TerrainTiles.Contains(I)||(Near&&FarTerrain.Contains(I))){if((!Initial||I!=Candidates[0])&&TerrainBakePending(I,Near))continue;if(AddTerrainTile(I,Near,false,!Initial||I!=Candidates[0])&&++Added>=1&&!Initial)break;}}
    // Never unload a support collider within the active window. Region replacement owns cleanup.
}
#include "NRMappedLandscapeRuntime.inl"
void ANRGameMode::AddVegetation(int32 Section){
    if(Plants.IsEmpty())return;auto* VegetationOwner=GetWorld()->SpawnActor<AActor>();if(!VegetationOwner)return;VegetationActors.Add(Section,VegetationOwner);
    FNRPlanting Green;const FVector2D Center=TileCenter(Section);const double Half=RegionSize*50./TileWidth;
    for(const auto& Site:Plants){
        const FVector2D Off=Site.Position-Center;
        if(Off.X< -Half||Off.X>=Half||Off.Y< -Half||Off.Y>=Half)continue;
        const uint32 Key=GetTypeHash(Site.Position);
        const FVector At(Site.Position,GroundHeight(Site.Position.X,Site.Position.Y));
        if(Site.Tree)Green.Tree(At,450.+Key%570u,324.+(Key>>8)%230u,Key);
        else Green.Add(ENRPlant::Zoysia,At,68.,66.,18.+Key%17u,Key%360u,Key);
        if(Green.Items.Num()>5000)break;
    }
    Grove.Submit(VegetationOwner,MoveTemp(Green));
}
namespace {
// Decode complete 16/17/18 image sets on a worker; upload only on the game thread.
TArray64<uint8> DecodeDetailAtlas(const FString& Photo,int32 Grid,IImageWrapperModule& Mod,const std::atomic_bool& Cancel,bool bParallel){
    if(Cancel.load())return {};
    Grid=Grid==16?16:Grid==8?8:4;
    const int32 Side=Grid*256;
    const FString Folder=FPaths::GetPath(Photo);
    TArray64<uint8> Pixels;Pixels.SetNumUninitialized(int64(Side)*Side*4);
    uint8* const Target=Pixels.GetData();
    std::atomic_bool Failed{false};
    auto DecodeRows=[&](int32 First,int32 End){
        for(int32 Y=First;Y<End;++Y)for(int32 X=0;X<Grid;++X){
            if(Cancel.load()||Failed.load(std::memory_order_relaxed))return;
            const FString File=FPaths::Combine(Folder,(Grid>=8?FString::Printf(TEXT("photo-hd%d-%d-%d.jpg"),Grid==16?18:17,X,Y):FString::Printf(TEXT("photo-hd-%d-%d.jpg"),X,Y)));
            const int64 Size=IFileManager::Get().FileSize(*File);
            if(Size<1||Size>4*1024*1024){Failed.store(true,std::memory_order_relaxed);return;}
            TArray<uint8> Bytes;
            if(!FFileHelper::LoadFileToArray(Bytes,*File)||Bytes.Num()!=Size){Failed.store(true,std::memory_order_relaxed);return;}
            auto Wrapper=Mod.CreateImageWrapper(EImageFormat::JPEG);
            TArray64<uint8> Raw;
            if(!Wrapper.IsValid()||!Wrapper->SetCompressed(Bytes.GetData(),Bytes.Num())||Wrapper->GetWidth()!=256||Wrapper->GetHeight()!=256||
                !Wrapper->GetRaw(ERGBFormat::BGRA,8,Raw)||Raw.Num()!=256*256*4){Failed.store(true,std::memory_order_relaxed);return;}
            for(int32 Row=0;Row<256;++Row)
                FMemory::Memcpy(Target+(int64(Y*256+Row)*Side+X*256)*4,Raw.GetData()+Row*256*4,256*4);
        }
    };
    // At most one extra low-priority task. It owns separate JPEG wrappers
    // and a disjoint half of the same atlas; keep format, layout and size.
    if(bParallel&&Grid==16)ParallelFor(TEXT("NRGroundPhoto_Atlas"),2,1,
        [&](int32 Group){DecodeRows(8*Group,8*(Group+1));},EParallelForFlags::BackgroundPriority);
    else DecodeRows(0,Grid);
    if(Failed.load(std::memory_order_relaxed)||Cancel.load())return {};
    return Pixels;
}
UTexture2D* UploadPhotoPixels(TArray64<uint8>& Pixels,int32 Width,int32 Height){if(Width<1||Height<1||Width>4096||Height>4096||Pixels.Num()!=int64(Width)*Height*4)return nullptr;auto* T=UTexture2D::CreateTransient(Width,Height,PF_B8G8R8A8);if(!T||!T->GetPlatformData()||T->GetPlatformData()->Mips.Num()==0)return nullptr;auto& Bulk=T->GetPlatformData()->Mips[0].BulkData;void* Dest=Bulk.Lock(LOCK_READ_WRITE);FMemory::Memcpy(Dest,Pixels.GetData(),Pixels.Num());Bulk.Unlock();T->SRGB=true;return T;}
// No UObject operations on this worker. JPEG I/O and CPU decode are separated from texture upload.
FNRDecodedGroundPhoto DecodeGroundPhoto(const FString& File,bool bDetail,int32 Grid,IImageWrapperModule& Mod,const std::atomic_bool& Cancel,EImageFormat Format=EImageFormat::JPEG,const FString& ExpectedTemporalHash=FString(),bool bParallel=false){
    if(Cancel.load())return {};
    FNRDecodedGroundPhoto Result;
    if(bDetail){Grid=Grid==16?16:Grid==8?8:4;Result.Pixels=DecodeDetailAtlas(File,Grid,Mod,Cancel,bParallel);Result.Width=Result.Height=Grid*256;return Result;}
    const int64 Size=IFileManager::Get().FileSize(*File);if(Size<1||Size>4*1024*1024)return {};
    TArray<uint8> Bytes;if(!FFileHelper::LoadFileToArray(Bytes,*File))return {};
    if(!ExpectedTemporalHash.IsEmpty()&&!NRSHA256::Matches(NRSHA256::Hash(Bytes.GetData(),std::size_t(Bytes.Num())),*ExpectedTemporalHash,ExpectedTemporalHash.Len()))return {};
    auto Wrapper=Mod.CreateImageWrapper(Format);
    if(!Wrapper.IsValid()||!Wrapper->SetCompressed(Bytes.GetData(),Bytes.Num())||Wrapper->GetWidth()<1||Wrapper->GetHeight()<1||Wrapper->GetWidth()>2048||Wrapper->GetHeight()>2048)return {};
    Result.Width=int32(Wrapper->GetWidth());Result.Height=int32(Wrapper->GetHeight());
    if(Cancel.load()||!Wrapper->GetRaw(ERGBFormat::BGRA,8,Result.Pixels)||Result.Pixels.Num()!=int64(Result.Width)*Result.Height*4)return {};
    return Result;
}
}
namespace {
FNRDecodedGroundPhoto DecodePhotogrammetryAtlas(const FString& Dir,int32 Slot,
    const TSharedPtr<FJsonValue>& Spec,IImageWrapperModule& Mod,TArray<uint8>& Opaque){
    const TSharedPtr<FJsonObject>* O=nullptr;FString Hash,Format;double W=0,H=0;
    if(!Spec.IsValid()||!Spec->TryGetObject(O)||!O||!O->IsValid()||
       !(*O)->TryGetStringField(TEXT("sha256"),Hash)||Hash.Len()!=64||
       !(*O)->TryGetStringField(TEXT("format"),Format)||Format!=TEXT("png")||
       !(*O)->TryGetNumberField(TEXT("width"),W)||!(*O)->TryGetNumberField(TEXT("height"),H)||
       !FMath::IsFinite(W)||!FMath::IsFinite(H)||W<16||H<16||
       W>NRPhotogrammetry::AtlasMaxSide||H>NRPhotogrammetry::AtlasMaxSide||
       W!=std::floor(W)||H!=std::floor(H)||!NRPhotogrammetry::AtlasShape(int32(W),int32(H)))return {};
    const FString File=FPaths::Combine(Dir,FString::Printf(TEXT("photogrammetry-%d.png"),Slot));
    TUniquePtr<IFileHandle> Handle(FPlatformFileManager::Get().GetPlatformFile().OpenRead(*File,false));
    if(!Handle)return {};
    const int64 Size=Handle->Size();if(Size<32||Size>NRPhotogrammetry::AtlasMaxBytes)return {};
    TArray<uint8> Bytes;Bytes.SetNumUninitialized(int32(Size));
    if(!Handle->Read(Bytes.GetData(),Size)||Handle->Tell()!=Size||!NRSHA256::Matches(NRSHA256::Hash(Bytes.GetData(),std::size_t(Size)),*Hash,Hash.Len()))return {};
    auto Wrapper=Mod.CreateImageWrapper(EImageFormat::PNG);
    if(!Wrapper.IsValid()||!Wrapper->SetCompressed(Bytes.GetData(),Size)||Wrapper->GetWidth()!=int32(W)||Wrapper->GetHeight()!=int32(H))return {};
    FNRDecodedGroundPhoto Result;Result.Width=int32(W);Result.Height=int32(H);
    if(!Wrapper->GetRaw(ERGBFormat::BGRA,8,Result.Pixels)||Result.Pixels.Num()!=int64(Result.Width)*Result.Height*4)return {};
    const int32 Count=Result.Width*Result.Height;
    Opaque.SetNumZeroed((Count+7)/8);
    for(int32 I=0;I<Count;++I)if(Result.Pixels[I*4+3]==255)Opaque[I/8]|=uint8(1u<<(I%8));
    return Result;
}
}
void ANRGameMode::UpdatePhotoColorSupport(){
    const double Level=NRComposite::PhotoColorSupport(Hour);
    if(Level==LastPhotoColorSupport)return;
    LastPhotoColorSupport=Level;
    auto Set=[Level](UMaterialInstanceDynamic* MID,double Scale=1.){if(IsValid(MID))MID->SetScalarParameterValue(TEXT("PhotoColorSupport"),float(Level*Scale));};
    for(auto& M:ResidentPhotoMaterials)Set(M.Value.Get());

    if(NearPhotoMesh.IsValid())Set(Cast<UMaterialInstanceDynamic>(NearPhotoMesh->GetMaterial(0)));
    for(auto& P:CompositePatches){
        Set(P.Value.Photo.Get());Set(P.Value.FacadeAtlas.Get(),.8);
        for(int32 Band=0;Band<4;++Band)Set(P.Value.RPCAtlas[Band].Get(),.8);
        for(int32 Slot=0;Slot<NRPhotogrammetry::AtlasSlots;++Slot)Set(P.Value.PhotogrammetryMaterials[Slot].Get(),.8);
    }
}
void ANRGameMode::ApplyPhoto(UProceduralMeshComponent* Mesh,FPhotoTile& Photo,UTexture2D* Texture){
    if(!Texture||!IsValid(Mesh)||!SurfaceMaterial)return;
    auto& Resident=ResidentPhotoMaterials.FindOrAdd(Photo.Section);const bool bNew=!IsValid(Resident.Get());
    if(bNew)Resident=UMaterialInstanceDynamic::Create(SurfaceMaterial,this);auto* MID=Resident.Get();if(!MID)return;
    Texture->AddressX=TA_Clamp;Texture->AddressY=TA_Clamp;Texture->UpdateResource();MID->SetTextureParameterValue(TEXT("Photo"),Texture);MID->SetScalarParameterValue(TEXT("PhotoWeight"),1);MID->SetScalarParameterValue(TEXT("PhotoColorSupport"),float(NRComposite::PhotoColorSupport(Hour)));
    Photo.Frame.Texture=Texture;
    Photo.Frame.Credit=Photo.Attribution.IsEmpty()?Photo.BaseAttribution:Photo.Attribution;
    const int32 Pixels=FMath::Min(Texture->GetSizeX(),Texture->GetSizeY());
    Photo.Frame.EffectiveZoom=Pixels>=4096?18:Pixels>=2048?17:Pixels>=1024?16:Pixels>=512?15:14;
    // The photo atlas remains available to registered roofs and the map only.
    if(auto* Ground=CityGroundMaterials.Find(Photo.Section);Ground&&IsValid(Ground->Get()))
        Mesh->SetMaterial(0,Ground->Get());
    if(auto* Bindings=RoofBindings.Find(Photo.Section)){
        const bool Show=Texture->GetSizeX()>=512&&!Photo.Attribution.IsEmpty();
        Bindings->RemoveAll([](const FPhotoRoofBinding& B){return !B.Mesh.IsValid();});
        int32 Enabled=0;
        for(auto& B:*Bindings)if(auto* Roof=B.Mesh.Get()){
            if(Show)Roof->SetMaterial(B.Section,MID);else if(Roof->ComponentHasTag(TEXT("NRVisibleMappedBase")))Roof->SetMaterial(B.Section,SurfaceMaterial);
            const bool Visible=(Show||Roof->ComponentHasTag(TEXT("NRVisibleMappedBase")))&&!SuppressedRegionalRoofs.Contains(B.Mesh)&&!Roof->ComponentHasTag(TEXT("NROpenSurvey"));
            if(Visible&&!Roof->IsMeshSectionVisible(B.Section))++Enabled;
            Roof->SetMeshSectionVisible(B.Section,Visible);
        }
        RegionalPhotoRoofs+=Enabled;
        if(Enabled)UE_LOG(LogTemp,Display,TEXT("NightRelay city orthophoto enabled %d mapped roofs in section %d (no facade claim)"),Enabled,Photo.Section);
    }if(!Photo.Attribution.IsEmpty()&&!DetailAttribution.Contains(Photo.Attribution)){if(!DetailAttribution.IsEmpty())DetailAttribution+=TEXT(" | ");DetailAttribution+=Photo.Attribution.Left(490);}Photo.DisplayedGrid=Photo.Detail?Photo.DetailGrid:1;Photo.DisplayedPixels=Texture->GetSizeX();bPhotoDisplayed=true;UE_LOG(LogTemp,Display,TEXT("NightRelay roof/map atlas section %d: %d x %d | %s"),Photo.Section,Texture->GetSizeX(),Texture->GetSizeY(),*Photo.Attribution);
}
void ANRGameMode::StopPrefetch(){
    if(!PrefetchWorker.IsValid())return;
    if(FPlatformProcess::IsProcRunning(PrefetchWorker))FPlatformProcess::TerminateProc(PrefetchWorker,true);
    FPlatformProcess::CloseProc(PrefetchWorker);PrefetchWorker=FProcHandle();
}
void ANRGameMode::PollPrefetch(){
#if PLATFORM_DESKTOP
    const double Now=FPlatformTime::Seconds();
    if(PrefetchWorker.IsValid()){
        if(IsMapBusy()||bEarthPreview||Now-PrefetchStarted>100.){StopPrefetch();return;}
        if(FPlatformProcess::IsProcRunning(PrefetchWorker))return;
        int32 Code=-1;FPlatformProcess::GetProcReturnCode(PrefetchWorker,&Code);FPlatformProcess::CloseProc(PrefetchWorker);PrefetchWorker=FProcHandle();bPrefetchReady=Code==0;bPrefetchReadyDriving=bPrefetchDriving;
        UE_LOG(LogTemp,Display,TEXT("NightRelay prefetch %d/%d finished: %d"),PrefetchX,PrefetchY,Code);NextPrefetch=Now+30.;return;
    }
    const FVector2D Drive=DriveStreamVelocity();const bool bDrive=!Drive.IsNearlyZero();
    if(bEarthPreview||IsMapBusy()||!HasTerrain()||TileWidth!=3||CenterX<0||CenterY<0||(!bDrive&&(LivePhotoWorker.IsValid()||NearPhotoWorker.IsValid()))||Now<NextPrefetch||TransitScene.InDoorway())return;
    auto* PC=GetWorld()->GetFirstPlayerController();if(!PC)return;APawn* PlayerPawn=PC->GetPawn();
    if(!PlayerPawn||Cast<ANRTransportPawn>(PlayerPawn))return;
    const FVector Velocity=TransitScene.IsRiding()?FVector(Drive,0.):PlayerPawn->GetVelocity();if(Velocity.SizeSquared2D()<40000.)return;
    const double Span=RegionSize*100./TileWidth;if(Span<=0)return;
    const auto LL=GeographicPosition(PlayerPawn->GetActorLocation());const auto M=Mercator(LL.X,LL.Y);
    if(int32(M.X)!=CenterX||int32(M.Y)!=CenterY)return;
    const auto Step=NRPrefetch::Predict(M.X-CenterX,M.Y-CenterY,Velocity.Y/Span,-Velocity.X/Span,bDrive?NRDriveStream::HorizonSeconds:25.);if(!Step.Valid())return;
    const int32 TargetX=(CenterX+Step.dx+16384)%16384,TargetY=CenterY+Step.dy;if(TargetY<1||TargetY>=16383)return;
    if(bPrefetchReady&&(!bPrefetchReadyDriving||bDrive)&&PrefetchX==TargetX&&PrefetchY==TargetY)return;
    const FString Node=FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_NODE")),Script=FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_MAP_WORKER"));
    if(!FPaths::FileExists(Node)||!FPaths::FileExists(Script))return;
    const auto Center=LatLon(CenterX+.5,CenterY+.5);const FString Args=FString::Printf(TEXT("\"%s\" %.9f %.9f prefetch %s %d %d"),*Script,Center.X,Center.Y,bDrive?TEXT("prefetch-drive"):TEXT("prefetch"),Step.dx,Step.dy);
    PrefetchWorker=FPlatformProcess::CreateProc(*Node,*Args,false,true,true,nullptr,0,nullptr,nullptr);PrefetchStarted=Now;NextPrefetch=Now+30.;PrefetchX=TargetX;PrefetchY=TargetY;bPrefetchReady=false;bPrefetchDriving=bDrive;
#endif
}
void ANRGameMode::PollLivePhoto(){
#if PLATFORM_DESKTOP
    const double Now=FPlatformTime::Seconds();auto* PC=GetWorld()->GetFirstPlayerController();if(!PC||!PC->GetPawn())return;
    const auto LL=GeographicPosition(PC->GetPawn()->GetActorLocation());const auto M=Mercator(LL.X,LL.Y);const int32 X=int32(M.X),Y=int32(M.Y);
    if(LivePhotoWorker.IsValid()){
        const bool Current=!bEarthPreview&&CenterX==LivePhotoCenterX&&CenterY==LivePhotoCenterY&&X==LivePhotoX&&Y==LivePhotoY;
        if(FPlatformProcess::IsProcRunning(LivePhotoWorker)&&Current&&Now-LivePhotoStarted<120)return;
        if(FPlatformProcess::IsProcRunning(LivePhotoWorker))FPlatformProcess::TerminateProc(LivePhotoWorker,true);
        int32 Code=-1;FPlatformProcess::GetProcReturnCode(LivePhotoWorker,&Code);FPlatformProcess::CloseProc(LivePhotoWorker);LivePhotoWorker=FProcHandle();
        NextLivePhoto=Now+15.;FString Text;TSharedPtr<FJsonObject> R;bool Ready=false;FString Credit;const TSharedPtr<FJsonObject>* RT=nullptr;double RX=-1,RY=-1,RG=0;
        if(Current&&Code==0&&IFileManager::Get().FileSize(*LivePhotoFile)<=4096&&FFileHelper::LoadFileToString(Text,*LivePhotoFile)&&FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),R)&&R.IsValid()&&R->TryGetBoolField(TEXT("ready"),Ready)&&Ready&&R->TryGetStringField(TEXT("attribution"),Credit)&&R->TryGetObjectField(TEXT("tile"),RT)&&RT&&(*RT)->TryGetNumberField(TEXT("x"),RX)&&(*RT)->TryGetNumberField(TEXT("y"),RY)&&RX==X&&RY==Y&&R->TryGetNumberField(TEXT("grid"),RG)&&RG>=LivePhotoGrid&&(RG==0||RG==4||RG==8||RG==16)){
            const FString Folder=FPaths::Combine(WorldDir(),TEXT("regions"),FString::Printf(TEXT("14-%d-%d"),X,Y));
            for(auto& P:PhotoTiles)if(FPaths::GetPath(P.File)==Folder){
                if(RG==0){FString File;if(!R->TryGetStringField(TEXT("file"),File)||(File!=TEXT("photo.jpg")&&File!=TEXT("swiss-photo.jpg")&&
                   File!=TEXT("eox-photo.jpg")&&File!=TEXT("global-photo.jpg")&&File!=TEXT("sentinel-photo.jpg")&&File!=TEXT("temporal-photo.jpg")))break;
                   FString TileTemporalHash;if(File==TEXT("temporal-photo.jpg")&&(!R->TryGetStringField(TEXT("temporalHash"),TileTemporalHash)||TileTemporalHash.Len()!=64))break;
                   P.TemporalGroundHash=TileTemporalHash;P.File=FPaths::Combine(Folder,File);P.BaseAttribution=Credit;P.Detail=false;}
                else {P.Detail=true;P.DetailGrid=int32(RG);}P.Available=true;NextLivePhoto=Now+1.;P.Attribution=Credit;P.Attempted=false;++P.Revision;if(PhotoCancel&&PendingPhotoMesh.IsValid()&&PendingPhoto.Section==P.Section)PhotoCancel->store(true);break;}
        }IFileManager::Get().Delete(*LivePhotoFile);return;
    }
    if(bEarthPreview||!HasTerrain()||IsMapBusy()||(PrefetchWorker.IsValid()&&!bPrefetchDriving)||Now<NextLivePhoto||NearPhotoWorker.IsValid())return;
    const bool RegionalDetail=(LL.X>=24&&LL.X<=46&&LL.Y>=123&&LL.Y<=146)||(LL.X>=45.82&&LL.X<=47.81&&LL.Y>=5.95&&LL.Y<=10.5);
    const bool ExternalDetail=FPaths::FileExists(FPaths::Combine(WorldDir(),TEXT("msfs-source.json")))||IFileManager::Get().DirectoryExists(*FPaths::Combine(WorldDir(),TEXT("external-xyz")));
    const FString Folder=FPaths::Combine(WorldDir(),TEXT("regions"),FString::Printf(TEXT("14-%d-%d"),X,Y));bool Needed=false;int32 Grid=4;
    for(const auto& P:PhotoTiles)if(FPaths::GetPath(P.File)==Folder&&TerrainTiles.Contains(P.Section)){if(!P.Available){Needed=true;Grid=0;break;}if((RegionalDetail||ExternalDetail)&&P.DetailGrid<16){Needed=true;Grid=P.Detail?(P.DetailGrid==4?8:16):4;break;}
        const bool Coarse=P.File.EndsWith(TEXT("eox-photo.jpg"))||P.File.EndsWith(TEXT("sentinel-photo.jpg"))||P.File.EndsWith(TEXT("global-photo.jpg"));
        if(!P.Detail&&Coarse&&FPaths::FileExists(FPaths::Combine(Folder,TEXT("temporal-photo.commit.json")))){Needed=true;Grid=0;break;}}
    if(!Needed)return;
    const FString Node=FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_NODE")),Script=FPaths::Combine(FPaths::GetPath(FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_MAP_WORKER"))),TEXT("live-photo.mjs"));
    if(!FPaths::FileExists(Node)||!FPaths::FileExists(Script))return;
    const FString Id=FGuid::NewGuid().ToString(EGuidFormats::Digits);LivePhotoFile=FPaths::Combine(WorldDir(),TEXT("runtime"),Id+TEXT(".photo.json"));LivePhotoX=X;LivePhotoY=Y;LivePhotoCenterX=CenterX;LivePhotoCenterY=CenterY;LivePhotoStarted=Now;LivePhotoGrid=Grid;NextLivePhoto=Now+(Grid<=4?4.:15.);
    FString Args=FString::Printf(TEXT("\"%s\" %.9f %.9f %s %d"),*Script,LL.X,LL.Y,*Id,Grid);LivePhotoWorker=FPlatformProcess::CreateProc(*Node,*Args,false,true,true,nullptr,0,nullptr,nullptr);
#endif
}
#include "NRNaturalSurface.inl"
void ANRGameMode::UpdatePhotos(){
    if(PhotoRead.IsValid()){
        if(!PhotoRead.IsReady())return;
        auto Decoded=PhotoRead.Get();PhotoRead=TFuture<FNRDecodedGroundPhoto>();PhotoCancel.reset();
        auto* Current=TerrainTiles.Find(PendingPhoto.Section);
        auto* Tile=PhotoTiles.FindByPredicate([this](const FPhotoTile& P){return P.Section==PendingPhoto.Section&&P.Revision==PendingPhoto.Revision&&P.File==PendingPhoto.File&&P.Detail==PendingPhoto.Detail&&P.DetailGrid==PendingPhoto.DetailGrid;});
        // An older result must never replace a new tile or an upgraded photo.
        if(Current&&Current->Get()==PendingPhotoMesh.Get()&&PendingPhotoMesh.IsValid()&&Tile){
            const bool bMetrics=Decoded.Width==4096&&FParse::Param(FCommandLine::Get(),TEXT("NRPhotoStageAudit"));
            const double UploadStart=bMetrics?FPlatformTime::Seconds():0.;
            if(!Decoded.Habitat.IsEmpty())UpdateHabitat(Tile->Section,MoveTemp(Decoded.Habitat),false);
            if(auto* Texture=UploadPhotoPixels(Decoded.Pixels,Decoded.Width,Decoded.Height)){
                const double CreatedAt=bMetrics?FPlatformTime::Seconds():0.;
                if(!Tile->Detail&&!Tile->File.EndsWith(TEXT("global-photo.jpg"))&&!Tile->File.EndsWith(TEXT("sentinel-photo.jpg"))&&!Tile->File.EndsWith(TEXT("eox-photo.jpg"))&&!Tile->File.EndsWith(TEXT("swiss-photo.jpg"))&&!Tile->File.EndsWith(TEXT("temporal-photo.jpg")))bGsiPhotoDisplayed=true;
                if(Tile->GreenBits.IsValid()||Decoded.GreenBits.Num()){
                    Tile->GreenBits.Reset();Tile->GreenSide=0;
                    if(!Decoded.GreenBits.IsEmpty()){
                        Tile->GreenSide=Decoded.Width;
                        Tile->GreenBits=MakeShared<TArray<uint8>>(MoveTemp(Decoded.GreenBits));
                    }
                    ++StreetPhotoRevision;
                }
                ApplyPhoto(Current->Get(),*Tile,Texture);
                if(bMetrics)UE_LOG(LogTemp,Display,TEXT("NightRelay photo atlas submit | section %d | texture creation/copy %.3f ms | material setup/submit %.3f ms | after ground %.3f ms"),
                    Tile->Section,(CreatedAt-UploadStart)*1000.,(FPlatformTime::Seconds()-CreatedAt)*1000.,
                    SceneGroundReady>0.?(FPlatformTime::Seconds()-SceneGroundReady)*1000.:-1.);
                if(bMetrics&&GroundPhotoQueueAudit>0.&&Decoded.ReadyAt>=GroundPhotoQueueAudit)
                    UE_LOG(LogTemp,Display,TEXT("NightRelay photo atlas queue | section %d | queued relative to ground %.3f ms | worker %.3f ms | game-thread pickup %.3f ms"),
                        Tile->Section,SceneGroundReady>0.?(GroundPhotoQueueAudit-SceneGroundReady)*1000.:-1.,
                        (Decoded.ReadyAt-GroundPhotoQueueAudit)*1000.,(UploadStart-Decoded.ReadyAt)*1000.);
            }else if(Tile->Detail){Tile->Detail=false;Tile->DetailGrid=4;Tile->Attribution=Tile->BaseAttribution;Tile->Attempted=false;++Tile->Revision;}
            else{Tile->Available=false;UE_LOG(LogTemp,Warning,TEXT("NightRelay: imagery decode/upload failed: %s"),*Tile->File);}
        }
        PendingPhotoMesh.Reset();return;
    }
    if(!SurfaceMaterial)return;auto* PC=GetWorld()->GetFirstPlayerController();APawn* Pawn=PC ? static_cast<APawn*>(PC->GetPawn()) : nullptr;if(!Pawn)return;
    FVector2D Pos(Pawn->GetActorLocation().X,Pawn->GetActorLocation().Y);FPhotoTile* Nearest=nullptr;double Best=TNumericLimits<double>::Max();int32 BestPriority=3;
    for(auto& P:PhotoTiles){const double Distance=(P.Center-Pos).SizeSquared();const int32 Priority=NRStreamBudget::PhotoPriority(P.Detail,ResidentPhotoMaterials.Contains(P.Section));if(TerrainTiles.Contains(P.Section)&&P.Available&&!P.Attempted&&(Priority<BestPriority||(Priority==BestPriority&&Distance<Best))){Nearest=&P;Best=Distance;BestPriority=Priority;}}if(!Nearest)return;
    QueueGroundPhoto(*Nearest);
}
void ANRGameMode::PrimeWarpPhotoFromTerrain(){
    if(!PLATFORM_DESKTOP||!WarpPhotoPrimeDest.IsSet()||!SurfaceMaterial||CenterX<0||CenterY<0||TileWidth<1)return;
    if(PhotoRead.IsValid()){
        // A previous tile was cancelled at ClearRegion. Never run two
        // full-sized ground atlases, and never wait on the game thread.
        if(PendingPhotoMesh.IsValid()||!PhotoRead.IsReady())return;
        PhotoRead.Get();PhotoRead=TFuture<FNRDecodedGroundPhoto>();PhotoCancel.reset();
    }
    const auto M=Mercator(WarpPhotoPrimeDest->X,WarpPhotoPrimeDest->Y);
    const double U=NRBuildingWindowHandoff::WrappedTiles(M.X-(CenterX+.5))+TileWidth*.5;
    const double V=M.Y-(CenterY+.5)+TileWidth*.5;
    if(!FMath::IsFinite(U)||!FMath::IsFinite(V)||U<0||V<0||U>=TileWidth||V>=TileWidth)return;
    const int32 Section=FMath::FloorToInt(V)*TileWidth+FMath::FloorToInt(U);
    auto* Tile=PhotoTiles.FindByPredicate([Section](const FPhotoTile& P){
        return P.Section==Section&&P.Available&&P.Detail&&P.DetailGrid==16&&!P.Attempted;
    });
    if(!Tile)return;
    QueueGroundPhoto(*Tile);bWarpPhotoPrimed=true;
    if(FParse::Param(FCommandLine::Get(),TEXT("NRPhotoStageAudit")))
        UE_LOG(LogTemp,Display,TEXT("NightRelay warp 4K photo primed | section %d"),Section);
}
void ANRGameMode::FinishPrimedWarpPhoto(){
    if(!bWarpPhotoPrimed)return;
    bWarpPhotoPrimed=false;
    auto* Tile=PhotoTiles.FindByPredicate([this](const FPhotoTile& P){
        return P.Section==PendingPhoto.Section&&P.Revision==PendingPhoto.Revision&&P.File==PendingPhoto.File&&
            P.Detail==PendingPhoto.Detail&&P.DetailGrid==PendingPhoto.DetailGrid;
    });
    if(Tile)if(auto* Mesh=TerrainTiles.Find(Tile->Section);Mesh&&IsValid(Mesh->Get())){
        PendingPhotoMesh=Mesh->Get();return;
    }
    if(Tile)Tile->Attempted=false;
    if(PhotoCancel)PhotoCancel->store(true);
    PendingPhotoMesh.Reset();
}
void ANRGameMode::QueueGroundPhoto(FPhotoTile& Picked){
    auto* Nearest=&Picked;Nearest->Attempted=true;
    PendingPhoto=*Nearest;PendingPhotoMesh.Reset();
    if(auto* Mesh=TerrainTiles.Find(Nearest->Section))PendingPhotoMesh=Mesh->Get();
    auto* Mod=&FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper"));const FString File=Nearest->File,TileTemporalDigest=Nearest->TemporalGroundHash;const int32 Grid=Nearest->DetailGrid;const bool bDetail=Nearest->Detail;
    PhotoCancel=std::make_shared<std::atomic_bool>(false);const auto Cancel=PhotoCancel;
    const bool bMetrics=bDetail&&Grid==16&&FParse::Param(FCommandLine::Get(),TEXT("NRPhotoStageAudit"));
    const bool bDigest=bMetrics&&FParse::Param(FCommandLine::Get(),TEXT("NRPhotoDigestAudit"));
    GroundPhotoQueueAudit=bMetrics?FPlatformTime::Seconds():0.;
    const bool bParallel=PLATFORM_DESKTOP&&bDetail&&Grid==16&&FPlatformMisc::NumberOfCores()>=6&&
        !FParse::Param(FCommandLine::Get(),TEXT("NRPhotoDecodeReference"));
    const int32 Section=PendingPhoto.Section;
    PhotoRead=Async(EAsyncExecution::ThreadPool,[File,Grid,bDetail,Mod,Cancel,TileTemporalDigest,bParallel,bMetrics,bDigest,Section](){
        const double Start=bMetrics?FPlatformTime::Seconds():0.;
        auto Image=DecodeGroundPhoto(File,bDetail,Grid,*Mod,*Cancel,EImageFormat::JPEG,TileTemporalDigest,bParallel);
        const double DecodedAt=bMetrics?FPlatformTime::Seconds():0.;
        // One bit per source pixel, built off-thread while the aerial photo
        // is resident. Do not classify low-resolution imagery or masked pixels.
        const int32 N=Image.Width;
        if(bDetail&&N>=1024&&N<=4096&&N==Image.Height&&Image.Pixels.Num()==int64(N)*N*4){
            Image.GreenBits.SetNumZeroed((N*N+7)/8);
            for(int32 Y=0;Y<N;++Y){
                if(Cancel->load())return FNRDecodedGroundPhoto{};
                for(int32 X=0;X<N;++X){
                    const int32 I=Y*N+X;const auto* P=Image.Pixels.GetData()+I*4;
                    if(P[3]>245&&P[1]>39&&int(P[1])-P[2]>7&&int(P[1])-P[0]>8&&2*P[1]-P[2]-P[0]>24)
                        Image.GreenBits[I>>3]|=uint8(1u<<(I&7));
                }
            }
        }
        NRBiome::Classify(Image,Cancel);
        if(bMetrics&&!Image.Pixels.IsEmpty()&&!Cancel->load()){
            const double MaskAt=FPlatformTime::Seconds();
            FString PixelDigest=TEXT("-"),MaskDigest=TEXT("-");
            if(bDigest){
                const auto A=NRSHA256::Hash(Image.Pixels.GetData(),std::size_t(Image.Pixels.Num()));
                const auto B=NRSHA256::Hash(Image.GreenBits.GetData(),std::size_t(Image.GreenBits.Num()));
                PixelDigest=BytesToHex(A.data(),int32(A.size()));
                MaskDigest=BytesToHex(B.data(),int32(B.size()));
            }
            UE_LOG(LogTemp,Display,TEXT("NightRelay photo atlas worker | section %d width %d parallel %d | decode %.3f ms | vegetation %.3f ms | pixels %s mask %s"),
                Section,Image.Width,int32(bParallel),(DecodedAt-Start)*1000.,(MaskAt-DecodedAt)*1000.,*PixelDigest,*MaskDigest);
        }
        if(bMetrics)Image.ReadyAt=FPlatformTime::Seconds();
        return Image;});
}

namespace {
bool PhotoHex(const FString& Id){
    if(Id.Len()!=64)return false;
    for(TCHAR C:Id)if(!((C>=TEXT('0')&&C<=TEXT('9'))||(C>=TEXT('a')&&C<=TEXT('f'))))return false;
    return true;
}
struct FSharedPhotoFrame{FString Id,Credit;FString Hashes[4];};
FString SharedPhotoPath(FIntPoint Cell){
    return FPaths::Combine(WorldDir(),TEXT("map-atlas"),FString::Printf(TEXT("shared-17-%d-%d.json"),Cell.X,Cell.Y));
}
FSharedPhotoFrame ReadSharedPhoto(FIntPoint Cell){
    FSharedPhotoFrame Frame;const FString File=SharedPhotoPath(Cell);
    const int64 Size=IFileManager::Get().FileSize(*File);FString Text,Id,Credit;
    if(Size<1||Size>4096||!FFileHelper::LoadFileToString(Text,*File))return Frame;
    TSharedPtr<FJsonObject> Root;const TSharedPtr<FJsonObject>* Parent=nullptr;
    const TArray<TSharedPtr<FJsonValue>>* Values=nullptr;bool NC=false;double Z=-1.,X=-1.,Y=-1.,Schema=-1.;
    if(!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),Root)||!Root.IsValid()||
       !Root->TryGetNumberField(TEXT("schema"),Schema)||Schema!=1.||
       !Root->TryGetObjectField(TEXT("parent"),Parent)||!Parent||!Parent->IsValid()||
       !(*Parent)->TryGetNumberField(TEXT("z"),Z)||Z!=17.||!(*Parent)->TryGetNumberField(TEXT("x"),X)||X!=Cell.X||
       !(*Parent)->TryGetNumberField(TEXT("y"),Y)||Y!=Cell.Y||
       !Root->TryGetBoolField(TEXT("noncommercialMode"),NC)||NC!=(FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_NONCOMMERCIAL"))!=TEXT("0"))||
       !Root->TryGetStringField(TEXT("attribution"),Credit)||Credit.IsEmpty()||Credit.Len()>500||Credit.Contains(TEXT("\n"))||Credit.Contains(TEXT("\r"))||
       !Root->TryGetStringField(TEXT("id"),Id)||!PhotoHex(Id)||
       !Root->TryGetArrayField(TEXT("sha256"),Values)||!Values||Values->Num()!=4)return Frame;
    for(int32 I=0;I<4;++I)if(!(*Values)[I].IsValid()||!(*Values)[I]->TryGetString(Frame.Hashes[I])||!PhotoHex(Frame.Hashes[I]))return FSharedPhotoFrame{};
    Frame.Id=Id;Frame.Credit=Credit;return Frame;
}
}
TArray<FString> ANRGameMode::SurveyRecords(const FVector& Position) const{
    TArray<FString> Rows;
    if(!OpenVolumes||bEarthPreview||TileWidth<1||RegionSize<=0.)return Rows;
    const double Width=RegionSize*100./TileWidth;
    const int32 IX=FMath::Clamp(FMath::FloorToInt32(Position.Y/Width+TileWidth*.5),0,TileWidth-1);
    const int32 IY=FMath::Clamp(FMath::FloorToInt32(-Position.X/Width+TileWidth*.5),0,TileWidth-1);
    if(auto* List=OpenVolumes->Layers.Find(IY*TileWidth+IX);List&&!List->IsEmpty()){
        Rows.Add(TEXT("現在地の区画に採用した資料　/　元データの詳細度"));
        Rows.Append(*List);
    }
    Rows.Append(OpenVolumes->Credits);
    return Rows;
}
FString ANRGameMode::GroundPhotoStatus(const FVector& Position) const{
    int32 PhotoTriangles=0,LidarTriangles=0,TexturedTriangles=0,PhotographicFacadeTriangles=0,FusedPhotos=0,FusedWalls=0,RPCReliefHouses=0;
    for(const auto& Pair:CompositePatches){
        const auto& P=Pair.Value;
        if(P.bLidarGeometry)LidarTriangles+=P.PhotogrammetryDrawn;
        else PhotoTriangles+=P.PhotogrammetryDrawn;
        TexturedTriangles+=P.PhotogrammetryTextured;PhotographicFacadeTriangles+=P.PhotogrammetryFacade;
        FusedPhotos+=P.PhotoFusedFaces;FusedWalls+=P.PhotoFusedWalls;RPCReliefHouses+=P.RPCHouseHeightDrawn;
    }
    const FString PhotoMesh=FString::Printf(TEXT(" | photo tri %d / surveyed laser tri %d / textured %d / exact wall %d | 3+ verified input %d / steep %d | RPC height %d"),
        PhotoTriangles,LidarTriangles,TexturedTriangles,PhotographicFacadeTriangles,FusedPhotos,FusedWalls,RPCReliefHouses)+SatelliteViewStatus;
    if(bEarthPreview){const TCHAR* Mode=bEarthLanding?TEXT("WORLD | streaming / verifying ground"):bGroundHeld?TEXT("WORLD | ground held / collision unavailable"):bObservedFullScene&&bObservedGroundReady?TEXT("WORLD | photomesh / ground verified"):bObservedFallback?TEXT("WORLD | reference terrain / photomesh ground rejected"):EarthBuildings?TEXT("WORLD | reference ground / feature coverage unverified"):TEXT("WORLD | reference terrain only / no photomesh source");int32 Count=0,High=0,Coarse=0,Tagged=0,Shaped=0,PhotoFaces=0,SurveyFaces=0;for(const auto& Pair:CompositePatches){Count+=Pair.Value.Drawn;if(Pair.Value.Grid==2)High+=Pair.Value.Textured;else Coarse+=Pair.Value.Textured;Tagged+=Pair.Value.FacadeTagged;Shaped+=Pair.Value.Shaped;PhotoFaces+=Pair.Value.FacadePhotoCount;SurveyFaces+=Pair.Value.SurfaceDrawn;}return FString::Printf(TEXT("%s | composite %d / roof Z18 %d Z14 %d / shaped %d / facade tag %d image %d / survey tri %d | %.1f ms"),Mode,Count,High,Coarse,Shaped,Tagged,PhotoFaces,SurveyFaces,ContextFrameMs)+PhotoMesh;}
    if(!HasTerrain())return WorldModeNote+TEXT(" | waiting for terrain");
    int32 Composed=0,Textured=0,Shaped=0,FacadeImages=0,Survey=0,Finishes=0,Crowns=0,Props=0,Optical=0,RPCWalls=0,RPCRoofs=0,RectWalls=0,RectRoofs=0;for(const auto& Pair:CompositePatches){Optical+=Pair.Value.OpticalDrawn;RPCWalls+=Pair.Value.RPCWallDrawn;RPCRoofs+=Pair.Value.RPCRoofDrawn;RectWalls+=Pair.Value.RectWallDrawn;RectRoofs+=Pair.Value.RectRoofDrawn;Composed+=Pair.Value.Drawn;Textured+=Pair.Value.Textured;Shaped+=Pair.Value.Shaped;FacadeImages+=Pair.Value.FacadePhotoCount;Survey+=Pair.Value.SurfaceDrawn;Finishes+=Pair.Value.FinishDrawn;Crowns+=Pair.Value.CanopyDrawn;Props+=Pair.Value.RoofProps;}
    FString Composition=FString::Printf(TEXT(" | rebuilt %d / photo roof %d / shaped %d / facade image %d / survey %d / est wall %d / crown %d / roof object %d / est volume %d / RPC wall %d roof %d / rectified wall %d roof %d"),Composed,Textured,Shaped,FacadeImages,Survey,Finishes,Crowns,Props,Optical,RPCWalls,RPCRoofs,RectWalls,RectRoofs)+PhotoMesh;
    const auto CheckGeo=GeographicPosition(Position);const auto CheckMercator=Mercator(CheckGeo.X,CheckGeo.Y);
    const auto CheckPatch=NRComposite::At(CheckMercator.X,CheckMercator.Y);
    if(const auto* State=CompositeInputState.Find(FIntPoint(CheckPatch.x,CheckPatch.y)))Composition+=TEXT(" | RPC: ")+*State;
    const auto LL=GeographicPosition(Position);const auto M=Mercator(LL.X,LL.Y);const auto Patch=NRNearPhoto::Locate(M.X,M.Y,CenterX,CenterY,TileWidth);
    if(NearPhotoMesh.IsValid()&&NearPhotoVisible==FIntPoint(Patch.x,Patch.y)){
        const auto* R=CompositePatches.Find(NearPhotoVisible);
        const FString Identity=R&&!R->PhotoId.IsEmpty()?
            (R->PhotoId==NearPhotoId?TEXT(" | shared roof/ground ")+NearPhotoId.Left(8):FString(TEXT(" | roof/ground sources differ"))):FString(TEXT(" | roof photo not active"));
        return WorldModeNote+TEXT(" | GROUND Z18 LOCAL 512 px / 4 tiles")+Identity+Composition;
    }
    const auto* Tile=PhotoTiles.FindByPredicate([&](const FPhotoTile& P){return P.Section==Patch.section;});
    const TCHAR* Canonical=NearPhotoRead.IsValid()||NearPhotoWorker.IsValid()?TEXT(" | Z18 pending"):
        NearPhotoManifestCell==FIntPoint(Patch.x,Patch.y)&&!ExpectedNearPhotoId.IsEmpty()?TEXT(" | Z18 cached, not active"):TEXT(" | no active local Z18 frame");
    if(!Tile||Tile->DisplayedGrid==0)return WorldModeNote+TEXT(" | source image pending")+Canonical+Composition;
    const int32 Zoom=Tile->DisplayedGrid==16?18:Tile->DisplayedGrid==8?17:Tile->DisplayedGrid==4?16:14;
    return FString::Printf(TEXT("%s | GROUND FALLBACK %s%d / %d px%s"),*WorldModeNote,Tile->DisplayedGrid==1?TEXT("BASE Z"):TEXT("Z"),Zoom,Tile->DisplayedPixels,Canonical)+Composition;
}
bool ANRGameMode::HasLocalBuildingGeometry(const FVector& Position) const{
    if(!HasTerrain()||bGroundHeld||IsMapBusy())return false;
    const auto LL=GeographicPosition(Position);const auto M=Mercator(LL.X,LL.Y);
    const auto Cell=NRComposite::At(M.X,M.Y);const FIntPoint K(Cell.x,Cell.y);
    const auto* Visible=CompositeBackdrop.Find(K);if(!Visible)Visible=CompositePatches.Find(K);
    return Visible&&Visible->Drawn>0&&Visible->Mesh.IsValid()&&Visible->Cursor>=Visible->Rows.Num();
}
FString ANRGameMode::DisplayEvidence(const FVector& Position) const{
    // Separate the build number and camera-local evidence from global HUD sums.
    static const FString Build=[](){
        FString Version;
        auto Valid=[](const FString& Value){
            if(Value.IsEmpty()||Value.Len()>24)return false;
            TArray<FString> Tags;Value.ParseIntoArray(Tags,TEXT("-"),false);
            if(Tags.IsEmpty())return false;
            TArray<FString> Digits;Tags[0].ParseIntoArray(Digits,TEXT("."),false);
            if(Digits.Num()!=3)return false;
            for(const auto& Part:Digits)if(Part.IsEmpty()||!Part.IsNumeric())return false;
            for(int32 I=1;I<Tags.Num();++I){if(Tags[I].IsEmpty())return false;for(TCHAR Ch:Tags[I])if(!FChar::IsAlnum(Ch))return false;}
            return true;
        };
        if(FParse::Value(FCommandLine::Get(),TEXT("NRActiveRelease="),Version)&&Valid(Version))return Version;
        GConfig->GetString(TEXT("/Script/EngineSettings.GeneralProjectSettings"),TEXT("ProjectVersion"),Version,GGameIni);
        return Valid(Version)?Version:FString(TEXT("development"));
    }();

    if(!HasTerrain()&&!bEarthPreview)return TEXT("NIGHT RELAY ")+Build;
    const auto LL=GeographicPosition(Position);const auto M=Mercator(LL.X,LL.Y);const auto Cell=NRComposite::At(M.X,M.Y);
    const FIntPoint ObservationKey(Cell.x,Cell.y);
    const auto* Patch=CompositeBackdrop.Find(ObservationKey);if(!Patch)Patch=CompositePatches.Find(ObservationKey);
    const auto* ObservationState=CompositeObservationState.Find(ObservationKey);
    const FString Observations=ObservationState?TEXT(" | ")+*ObservationState:FString();
    if(!Patch)return TEXT("NIGHT RELAY ")+Build+TEXT(" | local 3D not ready")+Observations;
    const auto Datum=Patch->PhotogrammetryDatum;
    FString SurfaceState=!Patch->LidarStatus.IsEmpty()?Patch->LidarStatus:Patch->PhotogrammetryStatus;
    if(Patch->PhotogrammetryDrawn>0)SurfaceState=Patch->bLidarGeometry?TEXT("survey mesh committed"):Patch->bPhotoVisualReview?TEXT("PHOTO REVIEW: unverified height, no collision"):TEXT("calibrated original-photo mesh committed");
    else if(Patch->PhotoAppearanceRejected>0&&Patch->PhotogrammetryCursor>=Patch->PhotogrammetryRows.Num())
        SurfaceState=TEXT("photo faces withheld: no verified original RGB or atlas");
    else if(!Patch->PhotogrammetryRows.IsEmpty())switch(Datum.state){
        case NRPhotogrammetry::DatumState::AwaitingTerrain: SurfaceState=FString::Printf(TEXT("waiting for ground controls %d/4, attempt %d/%d"),Datum.seen,Datum.attempts,NRPhotogrammetry::DatumMaxProbes);break;
        case NRPhotogrammetry::DatumState::NoControls: SurfaceState=TEXT("registration lacks independent ground controls");break;
        case NRPhotogrammetry::DatumState::Disagrees: SurfaceState=TEXT("ground controls disagree or too clustered");break;
        case NRPhotogrammetry::DatumState::TerrainTimeout: SurfaceState=FString::Printf(TEXT("ground controls unavailable %d/4 after retries"),Datum.seen);break;
        case NRPhotogrammetry::DatumState::Ready: SurfaceState=Patch->PhotogrammetryCursor>=Patch->PhotogrammetryRows.Num()&&Patch->PhotogrammetryPrepared.IsEmpty()?TEXT("terrain verified, no admitted faces"):TEXT("terrain verified, checking faces");break;
        default:break;
    }
    const FString Coverage=Patch->PhotogrammetryDrawn>0&&Patch->PhotoInputViews>0?
        FString::Printf(TEXT(" | patch view proof %d/%d / small-angle pairs %d / areas %d of 64"),
            Patch->PhotoInputViews,Patch->PhotoAvailableViews,Patch->PhotoSmallAnglePairs,Patch->PhotoCoverageSectors):FString();
    const FString Epochs=Patch->PhotogrammetryDrawn>0&&Patch->PhotoEpochDates>0?
        FString::Printf(TEXT(" | epoch coordinate proof %d faces / %d dates"),Patch->PhotoEpochFaces,Patch->PhotoEpochDates):FString();
    return FString::Printf(TEXT("NIGHT RELAY %s | photo mesh %d (atlas %d, source RGB %d), laser %d | %s"),
       *Build,Patch->bLidarGeometry?0:Patch->PhotogrammetryDrawn,
       Patch->bLidarGeometry?0:Patch->PhotogrammetryTextured,Patch->PhotoObservedRgbFaces,
       Patch->bLidarGeometry?Patch->PhotogrammetryDrawn:0,*SurfaceState)+Observations+Coverage+Epochs+
        (Patch->PhotoLocalSidePairs>0?FString::Printf(TEXT(" | side-oriented photo pairs %d; steep faces proposed %d"),
            Patch->PhotoLocalSidePairs,Patch->PhotoWorkerSteepFaces):FString())+
        (Patch->PhotoAppearanceRejected>0?FString::Printf(TEXT(" | no-colour faces withheld %d"),Patch->PhotoAppearanceRejected):FString())+
        (Patch->bLidarGeometry&&!Patch->LaserColourEvidence.IsEmpty()?TEXT(" | laser appearance: ")+Patch->LaserColourEvidence:FString())+
        FString::Printf(TEXT(" | registered roof/wall %d/%d | inferred roofs %d, grounded inferred sides %d (%d buildings), unobserved walls omitted %d | source triangles %d/%d | pending %d, unresolved %d"),
        Patch->SurveyedRoofs+Patch->RPCRoofDrawn+Patch->RectRoofDrawn,
        Patch->FacadePhotoCount+Patch->RPCWallDrawn+Patch->RectWallDrawn,
        Patch->RecoveryRoofs,Patch->RecoveryGroundedWallEdges,Patch->RecoveryGroundedBuildings,Patch->RecoveryOmittedWalls,Patch->SourceRoofTriangles,Patch->SourceWallTriangles,
        FMath::Max(0,Patch->RecoverySupplied-Patch->RecoveryVisited.Num()),
        Patch->RecoveryUnresolved+FMath::Max(0,Patch->RecoveryVisited.Num()-Patch->RecoveryDrawn-Patch->RecoveryProtected))+
        FString::Printf(TEXT(" | object surfaces: canopy %d/%d, stereo street %d/%d"),
            Patch->CanopyDrawn,Patch->CanopyRows.Num(),Patch->StreetDrawn,Patch->StreetRows.Num())+
        (Patch->RoofTintParts>0?FString::Printf(TEXT(" | roof: %d/4 image areas, colour only"),Patch->RoofTintParts):
            Patch->bVerifiedRoofTint?FString(TEXT(" | roof: aerial colour only")):FString())+
        (Patch->RecoveryReason.IsEmpty()?FString():TEXT(" | roof: ")+Patch->RecoveryReason);
}
void ANRGameMode::ClearNearPhoto(bool bWait){
    if(NearPhotoMesh.IsValid())NearPhotoMesh->GetOwner()->Destroy();
    NearPhotoMesh.Reset();NearPhotoVisible=FIntPoint(-1,-1);NearPhotoVisibleSection=INDEX_NONE;
    NearPhotoPendingSection=INDEX_NONE;NextNearPhoto=0;NearPhotoCheckAt=0.;
    NearPhotoId.Reset();NearPhotoCredit.Reset();PendingNearPhotoId.Reset();PendingNearPhotoCredit.Reset();ExpectedNearPhotoId.Reset();NearPhotoRejectedId.Reset();NearPhotoAttemptId.Reset();NearPhotoManifestCell=FIntPoint(-1,-1);bNearPhotoCacheJob=false;
    if(NearPhotoWorker.IsValid()){if(FPlatformProcess::IsProcRunning(NearPhotoWorker))FPlatformProcess::TerminateProc(NearPhotoWorker,true);FPlatformProcess::CloseProc(NearPhotoWorker);NearPhotoWorker=FProcHandle();}
    if(NearPhotoCancel)NearPhotoCancel->store(true);
    if(NearPhotoRead.IsValid()&&bWait)NearPhotoRead.Wait();
    if(!NearPhotoRead.IsValid()||bWait){NearPhotoRead=TFuture<FNRDecodedGroundPhoto>();NearPhotoCancel.reset();if(!NearPhotoDir.IsEmpty()){IFileManager::Get().Delete(*(NearPhotoDir+TEXT(".json")));IFileManager::Get().DeleteDirectory(*NearPhotoDir,false,true);NearPhotoDir.Empty();}}
}
bool ANRGameMode::PollNearPhoto(bool bAllowUpload){
#if PLATFORM_DESKTOP
    const double Now=FPlatformTime::Seconds();auto* PC=GetWorld()->GetFirstPlayerController();
    NRNearPhoto::Patch Patch;
    if(!bEarthPreview&&HasTerrain()&&PC&&PC->GetPawn()) {const auto LL=GeographicPosition(PC->GetPawn()->GetActorLocation());const auto M=Mercator(LL.X,LL.Y);Patch=NRNearPhoto::Locate(M.X,M.Y,CenterX,CenterY,TileWidth);}
    const FIntPoint Target(Patch.x,Patch.y);const int32 Cells=NRNearPhoto::Cells(TileGrid);
    const bool bNearReady=Patch.valid()&&Cells>0&&TerrainTiles.Contains(Patch.section)&&!FarTerrain.Contains(Patch.section)&&SurfaceMaterial;
    // A region-wide Z18 texture is not necessarily this same source/date.
    // Keep it as the fallback; one validated camera-local frame wins here.
    if(Patch.valid()&&(Target!=NearPhotoManifestCell||Now>=NearPhotoCheckAt)){
        const FString Latest=ReadSharedPhoto(Target).Id;
        if(Target!=NearPhotoManifestCell||Latest!=ExpectedNearPhotoId){
            NearPhotoRejectedId.Reset();
            if(!Latest.IsEmpty())NextNearPhoto=0.;
        }
        NearPhotoManifestCell=Target;NearPhotoCheckAt=Now+3.;ExpectedNearPhotoId=Latest;
    }
    if(NearPhotoMesh.IsValid()&&!Patch.valid()){NearPhotoMesh->GetOwner()->Destroy();NearPhotoMesh.Reset();NearPhotoVisible=FIntPoint(-1,-1);NearPhotoVisibleSection=INDEX_NONE;NearPhotoId.Reset();}
    auto Cleanup=[this](){if(!NearPhotoDir.IsEmpty()){IFileManager::Get().Delete(*(NearPhotoDir+TEXT(".json")));IFileManager::Get().DeleteDirectory(*NearPhotoDir,false,true);NearPhotoDir.Empty();}};
    const bool bCurrent=bNearReady&&Target==NearPhotoRequested&&Patch.section==NearPhotoPendingSection;
    if(NearPhotoRead.IsValid()){
        if(!bCurrent&&NearPhotoCancel)NearPhotoCancel->store(true);
        if(!NearPhotoRead.IsReady()||(!bAllowUpload&&bCurrent))return false;
        auto Decoded=NearPhotoRead.Get();NearPhotoRead=TFuture<FNRDecodedGroundPhoto>();NearPhotoCancel.reset();Cleanup();
        if(!bCurrent)return false;
        if(!PhotoHex(PendingNearPhotoId)||ReadSharedPhoto(Target).Id!=PendingNearPhotoId){NextNearPhoto=Now+1.;return false;}
        auto* Texture=UploadPhotoPixels(Decoded.Pixels,Decoded.Width,Decoded.Height);if(!Texture){if(bNearPhotoCacheJob)NearPhotoRejectedId=PendingNearPhotoId;NextNearPhoto=Now+3.;return false;}
        FNRMeshData Data;
        const auto Base=TerrainTiles.FindRef(Patch.section);
        if(!IsValid(Base.Get())||!NRContour::Photo(Data,Base->GetProcMeshSection(0),double(Patch.x%8)/8.,double(Patch.y%8)/8.,.125)){
            NextNearPhoto=Now+1.;return false;
        }
        auto* Overlay=MakeMesh(GetWorld());if(!Overlay){NextNearPhoto=Now+15.;return false;}
        auto* Material=UMaterialInstanceDynamic::Create(SurfaceMaterial,Overlay);if(!Material){Overlay->GetOwner()->Destroy();NextNearPhoto=Now+15.;return false;}
        Texture->AddressX=Texture->AddressY=TA_Clamp;Texture->Filter=TF_Bilinear;Texture->UpdateResource();Material->SetTextureParameterValue(TEXT("Photo"),Texture);Material->SetScalarParameterValue(TEXT("PhotoWeight"),1.f);Material->SetScalarParameterValue(TEXT("PhotoColorSupport"),float(NRComposite::PhotoColorSupport(Hour)));
        TerrainParameters(Material);
        Material->SetScalarParameterValue(TEXT("NRGround"),float(RegionSize/(8.*FMath::Max(1,TileWidth))));
        Overlay->SetCollisionEnabled(ECollisionEnabled::NoCollision);Overlay->SetCastShadow(false);Data.Section(Overlay,0,false);Overlay->SetMaterial(0,Material);
        if(NearPhotoMesh.IsValid())NearPhotoMesh->GetOwner()->Destroy();NearPhotoMesh=Overlay;NearPhotoVisible=Target;NearPhotoVisibleSection=Patch.section;
        NearPhotoId=PendingNearPhotoId;NearPhotoCredit=PendingNearPhotoCredit;ExpectedNearPhotoId=NearPhotoId;
        // Per-patch provider credit is shown while its overlay is visible.
        bPhotoDisplayed=true;UE_LOG(LogTemp,Display,TEXT("NightRelay near ground z18: parent %d/%d, 4 children, 512x512 | %s | photo %s"),Patch.x,Patch.y,*NearPhotoCredit,*NearPhotoId);NextNearPhoto=Now+1.;return true;
    }
    if(NearPhotoWorker.IsValid()){
        if(FPlatformProcess::IsProcRunning(NearPhotoWorker)&&bCurrent&&Now-NearPhotoStarted<25.)return false;
        if(FPlatformProcess::IsProcRunning(NearPhotoWorker))FPlatformProcess::TerminateProc(NearPhotoWorker,true);
        int32 Code=-1;FPlatformProcess::GetProcReturnCode(NearPhotoWorker,&Code);FPlatformProcess::CloseProc(NearPhotoWorker);NearPhotoWorker=FProcHandle();
        FString Text,Credit,Identity;TSharedPtr<FJsonObject> R;const TSharedPtr<FJsonObject>* Parent=nullptr;bool Ready=false;double PX=-1,PY=-1,PZ=-1;
        const FString Meta=NearPhotoDir+TEXT(".json");const int64 Bytes=IFileManager::Get().FileSize(*Meta);
        if(bCurrent&&Code==0&&Bytes>0&&Bytes<=4096&&FFileHelper::LoadFileToString(Text,*Meta)&&FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),R)&&R.IsValid()&&R->TryGetBoolField(TEXT("ready"),Ready)&&Ready&&R->TryGetStringField(TEXT("photoId"),Identity)&&PhotoHex(Identity)&&R->TryGetStringField(TEXT("attribution"),Credit)&&!Credit.IsEmpty()&&Credit.Len()<=500&&R->TryGetObjectField(TEXT("parent"),Parent)&&Parent&&Parent->IsValid()&&(*Parent)->TryGetNumberField(TEXT("x"),PX)&&(*Parent)->TryGetNumberField(TEXT("y"),PY)&&(*Parent)->TryGetNumberField(TEXT("z"),PZ)&&PX==Target.X&&PY==Target.Y&&PZ==17){
            PendingNearPhotoId=Identity;PendingNearPhotoCredit=Credit;auto* Mod=&FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper"));NearPhotoCancel=std::make_shared<std::atomic_bool>(false);const auto Cancel=NearPhotoCancel;const FString Folder=NearPhotoDir;
            NearPhotoRead=Async(EAsyncExecution::ThreadPool,[Folder,Mod,Cancel](){FNRDecodedGroundPhoto Result;Result.Width=Result.Height=512;Result.Pixels.SetNumUninitialized(512*512*4);for(int32 Child=0;Child<4;++Child){if(Cancel->load())return FNRDecodedGroundPhoto();auto Image=DecodeGroundPhoto(FPaths::Combine(Folder,FString::Printf(TEXT("%d.jpg"),Child)),false,4,*Mod,*Cancel);if(Image.Width!=256||Image.Height!=256||Image.Pixels.Num()!=256*256*4)return FNRDecodedGroundPhoto();for(int32 Row=0;Row<256;++Row)FMemory::Memcpy(Result.Pixels.GetData()+NRNearPhoto::MosaicOffset(Child,Row),Image.Pixels.GetData()+Row*256*4,256*4);}return Result;});return false;
        }
        if(bCurrent&&bNearPhotoCacheJob)NearPhotoRejectedId=NearPhotoAttemptId;
        Cleanup();NextNearPhoto=Now+(bCurrent&&!bNearPhotoCacheJob?15.:1.);return false;
    }
    const auto Start=NRNearPhoto::Choose(bNearReady,NearPhotoVisible==Target&&(ExpectedNearPhotoId.IsEmpty()||ExpectedNearPhotoId==NearPhotoId),
        Now<NextNearPhoto,!ExpectedNearPhotoId.IsEmpty()&&ExpectedNearPhotoId!=NearPhotoRejectedId,
        IsMapBusy()||LivePhotoWorker.IsValid()||(PrefetchWorker.IsValid()&&!bPrefetchDriving));
    if(Start==NRNearPhoto::Start::Wait)return false;
    const bool Cached=Start==NRNearPhoto::Start::Cached;
    const auto LL=GeographicPosition(PC->GetPawn()->GetActorLocation());const bool Regional=(LL.X>=24&&LL.X<=46&&LL.Y>=123&&LL.Y<=146)||(LL.X>=45.82&&LL.X<=47.81&&LL.Y>=5.95&&LL.Y<=10.5);
    const bool OpenAerialEnabled=FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_OPEN_AERIAL"))!=TEXT("0");
    const bool NAIP=FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_NAIP"))!=TEXT("0")&&LL.X>=24.&&LL.X<=50.&&LL.Y>=-125.&&LL.Y<=-66.;
    if(!Cached&&!Regional&&!NAIP&&!OpenAerialEnabled&&!FPaths::FileExists(FPaths::Combine(WorldDir(),TEXT("msfs-source.json")))&&!IFileManager::Get().DirectoryExists(*FPaths::Combine(WorldDir(),TEXT("external-xyz")))){NextNearPhoto=Now+30.;return false;}
    const FString Node=FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_NODE")),Script=FPaths::Combine(FPaths::GetPath(FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_MAP_WORKER"))),TEXT("near-photo.mjs"));
    if(!FPaths::FileExists(Node)||!FPaths::FileExists(Script)){NextNearPhoto=Now+30.;return false;}
    const FString Id=FGuid::NewGuid().ToString(EGuidFormats::Digits);NearPhotoDir=FPaths::Combine(WorldDir(),TEXT("runtime"),Id+TEXT(".near"));NearPhotoRequested=Target;NearPhotoPendingSection=Patch.section;NearPhotoStarted=Now;NextNearPhoto=Now+15.;bNearPhotoCacheJob=Cached;NearPhotoAttemptId=ExpectedNearPhotoId;
    const FString Args=FString::Printf(TEXT("\"%s\" %d %d %s%s"),*Script,Target.X,Target.Y,*Id,Cached?TEXT(" --cache-only"):TEXT(""));NearPhotoWorker=FPlatformProcess::CreateProc(*Node,*Args,false,true,true,nullptr,0,nullptr,nullptr);if(!NearPhotoWorker.IsValid())Cleanup();
#endif
    return false;
}

// Default to measured sources on startup, unless the user explicitly chose local mode.
bool ANRGameMode::StartPreferredWorld(){
    WorldModeNote=TEXT("REALTIME COMPOSITE | regional ground");
#if NR_WITH_CESIUM
    ReadObservedOverride();
    if(!LocalTerrainCells.IsEmpty()){
        bAllowObservedPreview=true;
        if(StartEarthPreview(true,LocalTerrainStart.X,LocalTerrainStart.Y)){
            WorldModeNote=TEXT("LOCAL 3D TILES");return true;
        }
        WorldModeNote=TEXT("REGIONAL | local 3D start unavailable");return false;
    }
    const FString Setting=FPaths::Combine(WorldDir(),TEXT("earth-preview.json"));
    if(FPaths::FileExists(Setting)){
        FString Text;TSharedPtr<FJsonObject> Config;bool Enabled=false;
        if(IFileManager::Get().FileSize(*Setting)<=4096&&FFileHelper::LoadFileToString(Text,*Setting)&&FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),Config)&&Config.IsValid()&&Config->TryGetBoolField(TEXT("enabled"),Enabled)){
            if(!Enabled){WorldModeNote=TEXT("REALTIME COMPOSITE | regional ground");return false;}
            bAllowObservedPreview=true;
            if(StartEarthPreview()){WorldModeNote.Empty();return true;}
            WorldModeNote=TEXT("REGIONAL | configured 3D start failed");return false;
        }
        WorldModeNote=TEXT("REGIONAL | invalid world settings");return false;
    }
    WorldModeNote=TEXT("REALTIME COMPOSITE | regional ground");
    return false; // ordinary start: no remote Cesium tiles, no 60s landing gate
#else
    WorldModeNote=TEXT("REALTIME COMPOSITE | regional ground (no Cesium required)");
#endif
    return false;
}
bool ANRGameMode::ReadLocalTerrainSession(){
    LocalTerrainCells.Reset();
    const FString Text=FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_LOCAL_VIEW"));
    if(Text.IsEmpty()||Text.Len()>8192)return false;
    TSharedPtr<FJsonObject> Doc;double Lat=0,Lon=0,Version=0;bool City=false;
    const TArray<TSharedPtr<FJsonValue>>* Cells=nullptr;
    if(!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),Doc)||!Doc.IsValid()||
       !Doc->TryGetNumberField(TEXT("version"),Version)||Version!=1.||
       !Doc->TryGetNumberField(TEXT("lat"),Lat)||!Doc->TryGetNumberField(TEXT("lon"),Lon)||
       !NRReality::ValidLocation(Lat,Lon)||!Doc->TryGetBoolField(TEXT("city"),City)||
       !Doc->TryGetArrayField(TEXT("cells"),Cells)||!Cells||Cells->IsEmpty()||Cells->Num()>25)return false;
    TSet<FIntPoint> Accepted;
    for(const auto& Entry:*Cells){
        const TArray<TSharedPtr<FJsonValue>>* XY=nullptr;double X=0,Y=0;
        if(!Entry.IsValid()||!Entry->TryGetArray(XY)||!XY||XY->Num()!=2||
           !(*XY)[0].IsValid()||!(*XY)[1].IsValid()||!(*XY)[0]->TryGetNumber(X)||!(*XY)[1]->TryGetNumber(Y)||
           !FMath::IsFinite(X)||!FMath::IsFinite(Y)||X<0.||X>=16384.||Y<0.||Y>=16384.||
           X!=int32(X)||Y!=int32(Y))return false;
        Accepted.Add(FIntPoint(int32(X),int32(Y)));
    }
    LocalTerrainCells=MoveTemp(Accepted);
    if(!OverrideCovers(Lat,Lon)){LocalTerrainCells.Reset();return false;}
    LocalTerrainStart=FVector2D(Lat,Lon);
    // The session supplies coordinates and attribution, never a host or URI.
    if(City)ObservedOverrideUrl=TEXT("http://127.0.0.1:47839/tiles/city.json");
    Doc->TryGetStringField(TEXT("credits"),ObservedOverrideAttribution);
    ObservedOverrideAttribution=TEXT("Night Relay / Local 3D Tiles | ")+ObservedOverrideAttribution.Left(1536);
    return true;
}
void ANRGameMode::ReadObservedOverride(){
    ObservedOverrideUrl.Empty();ObservedOverrideAttribution.Empty();bOverrideFullScene=false;OverrideBounds=FVector4(0,0,0,0);
    if(ReadLocalTerrainSession())return;
    const FString File=FPaths::Combine(WorldDir(),TEXT("observed-3d.json"));FString Text;const int64 Bytes=IFileManager::Get().FileSize(*File);
    if(Bytes<=0||Bytes>8192||!FFileHelper::LoadFileToString(Text,*File))return;
    TSharedPtr<FJsonObject> Doc;FString Url,Attribution,License,Scope;bool Approved=false;
    if(!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),Doc)||!Doc.IsValid()||!Doc->TryGetBoolField(TEXT("approved"),Approved)||!Approved||!Doc->TryGetStringField(TEXT("scope"),Scope)||(Scope!=TEXT("buildings-only")&&Scope!=TEXT("full-scene"))||!Doc->TryGetStringField(TEXT("url"),Url)||(!Url.StartsWith(TEXT("https://"))&&!Url.StartsWith(TEXT("http://127.0.0.1:47839/tiles/")))||Url.Contains(TEXT("@"))||Url.Contains(TEXT("?"))||Url.Contains(TEXT("#"))||Url.Contains(TEXT(" "))||Url.Contains(TEXT("\\"))||Url.Len()>=2048||!Doc->TryGetStringField(TEXT("attribution"),Attribution)||Attribution.IsEmpty()||Attribution.Len()>180||!Doc->TryGetStringField(TEXT("license"),License)||License.IsEmpty()||License.Len()>180)return;
    // The optional native client accepts local or explicitly open URLs only.
    if(Url.Contains(TEXT("google"),ESearchCase::IgnoreCase)||Url.Contains(TEXT("cesium.com"),ESearchCase::IgnoreCase)||Url.Contains(TEXT("ion.cesium"),ESearchCase::IgnoreCase)||Url.Contains(TEXT("..")))return;
    const TSharedPtr<FJsonObject>* Bounds=nullptr;double South=0,West=0,North=0,East=0;
    if(!Doc->TryGetObjectField(TEXT("bounds"),Bounds)||!Bounds||!Bounds->IsValid()||!(*Bounds)->TryGetNumberField(TEXT("south"),South)||!(*Bounds)->TryGetNumberField(TEXT("west"),West)||!(*Bounds)->TryGetNumberField(TEXT("north"),North)||!(*Bounds)->TryGetNumberField(TEXT("east"),East)||!NRReality::InBounds(South,West,South,West,North,East))return;
    OverrideBounds=FVector4(South,West,North,East);ObservedOverrideUrl=Url;ObservedOverrideAttribution=Attribution+TEXT(" | ")+License;bOverrideFullScene=Scope==TEXT("full-scene");
}
bool ANRGameMode::OverrideCovers(double Lat,double Lon) const {
    if(!LocalTerrainCells.IsEmpty()){
        if(!NRReality::ValidLocation(Lat,Lon))return false;
        const int32 X=FMath::FloorToInt((Lon+180.)*16384./360.);
        const int32 Y=FMath::FloorToInt((1.-std::asinh(std::tan(FMath::DegreesToRadians(Lat)))/PI)*8192.);
        return LocalTerrainCells.Contains(FIntPoint(X,Y));
    }
    return !ObservedOverrideUrl.IsEmpty()&&NRReality::InBounds(Lat,Lon,OverrideBounds.X,OverrideBounds.Y,OverrideBounds.Z,OverrideBounds.W);}
void ANRGameMode::ClearObservedLayers(){for(auto& Layer:ObservedLayers)if(IsValid(Layer.Get()))Layer->Destroy();ObservedLayers.Empty();NextObservedFeature=-1;NextFeatureAt=0;MeasuredPressure={};}
void ANRGameMode::ConfigureEarthRaster(bool bJapan){
    if(IsValid(EarthRaster.Get()))EarthRaster->DestroyComponent();
    EarthRaster=nullptr;EarthRasterCredit.Empty();bEarthRasterJapan=bJapan;
}
bool ANRGameMode::StartEarthPreview(bool bExplicit,double Lat,double Lon){
#if NR_WITH_CESIUM
    FString Dir=FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_WORLD_DIR"));if(Dir.IsEmpty())return false;
    if(!bExplicit){FString Text;FString File=FPaths::Combine(Dir,TEXT("earth-preview.json"));if(IFileManager::Get().FileSize(*File)>4096||!FFileHelper::LoadFileToString(Text,*File))return false;
    TSharedPtr<FJsonObject> J;if(!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),J)||!J.IsValid())return false;
    bool Enabled=false;if(!J->TryGetBoolField(TEXT("enabled"),Enabled)||!Enabled||!J->TryGetNumberField(TEXT("lat"),Lat)||!J->TryGetNumberField(TEXT("lon"),Lon)||!FMath::IsFinite(Lat)||!FMath::IsFinite(Lon)||FMath::Abs(Lat)>85||Lon< -180||Lon>=180)return false;}
    if(!FMath::IsFinite(Lat)||!FMath::IsFinite(Lon)||FMath::Abs(Lat)>85||Lon< -180||Lon>=180)return false;
    auto* Geo=GetWorld()->SpawnActor<ACesiumGeoreference>();if(!Geo)return false;Geo->SetOriginLongitudeLatitudeHeight(FVector(Lon,Lat,0));
    auto AddTiles=[&](const TCHAR* Url)->ACesium3DTileset*{auto* TerrainTiles=BeginMeasuredTiles(GetWorld(),Geo);if(!TerrainTiles)return nullptr;TerrainTiles->SetUrl(Url);TerrainTiles->SetTilesetSource(ETilesetSource::FromUrl);TerrainTiles->SetCreatePhysicsMeshes(true);ApplyMeasuredBudget(TerrainTiles,NRMeasuredStream::Role::Terrain);return FinishMeasuredTiles(TerrainTiles)?TerrainTiles:nullptr;};
    const char* TerrainURL=NRReality::Select(Lat,Lon)==NRReality::Source::Plateau?NRReality::PlateauTerrainURL:NRReality::ReferenceTerrainURL;
    auto* Terrain=LocalTerrainCells.IsEmpty()?AddTiles(UTF8_TO_TCHAR(TerrainURL)):
        AddTiles(TEXT("http://127.0.0.1:47839/tiles/terrain/tileset.json"));
    // Re:Earth extrusions are not surveyed facades. No synthetic default building source.
    if(!Terrain){Geo->Destroy();return false;}
    ReadObservedOverride();Observed3DSource.Empty();
    EarthGeo=Geo;EarthTerrain=Terrain;EarthBuildings=nullptr;
    ConfigureEarthRaster(NRReality::Select(Lat,Lon)==NRReality::Source::Plateau);
    DefaultPawnClass=ANRCharacter::StaticClass();StartPosition=Geo->TransformLongitudeLatitudeHeightPositionToUnreal(FVector(Lon,Lat,1500));CenterLat=Lat;CenterLon=Lon;RuntimeStatus=TEXT("Cesium ground mode: awaiting initial player");return true;
#else
    return false;
#endif
}

void ANRGameMode::ClearCookingGround(){if(IsValid(CookingGround))if(auto* O=CookingGround->GetOwner())O->Destroy();CookingGround=nullptr;CookingPawn.Reset();CookingContacts.Reset();CookingAt=0;}
void ANRGameMode::QueuePreparedGround(APawn* Pawn,const TArray<FVector>& Triangles,const TArray<FVector>& Contacts,bool Vehicle){
    if(!Pawn||IsValid(CookingGround)||Triangles.Num()<3||Triangles.Num()%3||Contacts.IsEmpty())return;
    auto* Mesh=MakeMesh(GetWorld());if(!Mesh)return;Mesh->SetVisibility(false);Mesh->bUseAsyncCooking=true;
    // Query shapes only while cooking; ignore all world channels so candidate never supports a pawn early.
    Mesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);Mesh->SetCollisionResponseToAllChannels(ECR_Ignore);
    FNRMeshData Data;for(const auto& V:Triangles)Data.Vertex(V,FVector::UpVector,FVector2D::ZeroVector,FLinearColor::White,FVector::ForwardVector);for(int32 I=0;I<Triangles.Num();++I)Data.I.Add(I);
    CookingGround=Mesh;CookingPawn=Pawn;CookingContacts=Contacts;CookingPosition=Pawn->GetActorLocation();CookingAt=FPlatformTime::Seconds();CookingSerial=EarthLandingSerial;bCookingVehicle=Vehicle;Data.Section(Mesh,0,true);
}
void ANRGameMode::PollPreparedGround(){
    if(!IsValid(CookingGround))return;auto* PC=GetWorld()->GetFirstPlayerController();auto* Pawn=CookingPawn.Get();const double Now=FPlatformTime::Seconds();
    if(!Pawn||!PC||!NRLODPolicy::Relevant(PC->GetPawn()==Pawn,CookingSerial==EarthLandingSerial,Now-CookingAt,FVector::DistSquared(Pawn->GetActorLocation(),CookingPosition))){ClearCookingGround();return;}
    // Component-local collision query checks the newly cooked body, not just mesh-section existence.
    FCollisionQueryParams Test(SCENE_QUERY_STAT(NRAsyncCookProbe),true,Pawn);for(const auto& P:CookingContacts){FHitResult H;if(!CookingGround->LineTraceComponent(H,P+FVector(0,0,40),P-FVector(0,0,40),Test)||FMath::Abs(H.ImpactPoint.Z-P.Z)>5||H.ImpactNormal.Z<.82)return;}
    // Do not replace an enabled backup while it is supporting a pawn. The current LOD must recover first.
    if(!NRLODPolicy::Promote(true,bUsingPrepared))return;
    auto* Ready=CookingGround.Get();auto Contacts=MoveTemp(CookingContacts);const FVector Position=CookingPosition;const bool Vehicle=bCookingVehicle;
    CookingGround=nullptr;CookingPawn.Reset();CookingAt=0;Ready->SetCollisionEnabled(ECollisionEnabled::NoCollision);Ready->SetCollisionResponseToAllChannels(ECR_Block);
    ClearPreparedGround();PreparedGround=Ready;PreparedAt=Now;if(Vehicle){PreparedVehicle=Pawn;VehicleContacts=MoveTemp(Contacts);VehicleSnapshotPosition=Position;}
}
void ANRGameMode::ClearPreparedGround(){if(IsValid(PreparedGround)){if(auto* PreparedActor=PreparedGround->GetOwner())PreparedActor->Destroy();}PreparedGround=nullptr;PreparedAt=0;bUsingPrepared=false;PreparedVehicle.Reset();VehicleContacts.Reset();}
void ANRGameMode::ClearRetainedGround(){ClearCookingGround();ClearPreparedGround();bRepairRequested=false;if(IsValid(RetainedGround)){if(auto* RetainedActor=RetainedGround->GetOwner())RetainedActor->Destroy();}RetainedGround=nullptr;StableTriangle.Reset();SnapshotAt=0;}
void ANRGameMode::RestoreReferenceTerrain(){
    ClearRetainedGround();
#if NR_WITH_CESIUM
    if(bObservedFullScene&&EarthBuildings){EarthBuildings->Destroy();EarthBuildings=nullptr;Observed3DSource.Empty();}
    bObservedFullScene=false;
    if(EarthTerrain){EarthTerrain->SetActorHiddenInGame(false);EarthTerrain->SetActorEnableCollision(true);}
#endif
}
void ANRGameMode::SelectObservedSource(double Lat,double Lon,bool bAllowFullScene){
#if NR_WITH_CESIUM
    RestoreReferenceTerrain();ClearObservedLayers();
    if(EarthBuildings){EarthBuildings->Destroy();EarthBuildings=nullptr;}
    Observed3DSource.Empty();
    auto* Geo=Cast<ACesiumGeoreference>(EarthGeo.Get());if(!Geo)return;
    FString Url,Attribution;bool FullScene=false;
    auto Choice=NRReality::Select(Lat,Lon);ObservedChoice=static_cast<int32>(Choice);bOverrideActive=OverrideCovers(Lat,Lon);
    if(!LocalTerrainCells.IsEmpty()&&!bOverrideActive)return;
    if(OverrideCovers(Lat,Lon)){Url=ObservedOverrideUrl;Attribution=ObservedOverrideAttribution;FullScene=bOverrideFullScene&&bAllowFullScene;}
    else if(Choice==NRReality::Source::Luxembourg&&bAllowFullScene){Url=UTF8_TO_TCHAR(NRReality::LuxembourgURL);Attribution=TEXT("Luxembourg ACT aerial photomesh 2020 | CC0");FullScene=true;}
    else if(Choice==NRReality::Source::Aurillac&&bAllowFullScene){Url=UTF8_TO_TCHAR(NRReality::AurillacURL);Attribution=TEXT("CRAIG / Aurillac 2021 photomesh | Licence Ouverte Etalab | FEDER");FullScene=true;}
    else if(Choice==NRReality::Source::Issoire&&bAllowFullScene){Url=UTF8_TO_TCHAR(NRReality::IssoireURL);Attribution=TEXT("CRAIG / Issoire 2021 photomesh | Licence Ouverte Etalab | FEDER");FullScene=true;}
    else if(Choice==NRReality::Source::Clermont&&bAllowFullScene){Url=UTF8_TO_TCHAR(NRReality::ClermontURL);Attribution=TEXT("CRAIG / Clermont-Ferrand photomesh | Licence Ouverte Etalab");FullScene=true;}
    else if(Choice==NRReality::Source::Helsinki&&bAllowFullScene){Url=UTF8_TO_TCHAR(NRReality::HelsinkiURL);Attribution=TEXT("City of Helsinki / Helsinki 3D Mesh 2024 | CC BY 4.0");FullScene=true;}
    else if(Choice==NRReality::Source::Switzerland){Url=UTF8_TO_TCHAR(NRReality::SwissURL);Attribution=TEXT("swisstopo swissBUILDINGS3D | measured building geometry");}
    else if(Choice==NRReality::Source::Netherlands){Url=UTF8_TO_TCHAR(NRReality::NetherlandsURL);Attribution=TEXT("3DBAG by TU Delft 3D geoinformation and 3DGI | CC BY 4.0 | https://3dbag.nl");}
    else if(Choice==NRReality::Source::Plateau){Url=UTF8_TO_TCHAR(NRReality::PlateauURL);Attribution=TEXT("Project PLATEAU / MLIT Japan | highest published local building LOD");}
    if(Url.IsEmpty())return;
    auto* PrimaryTiles=BeginMeasuredTiles(GetWorld(),Geo);if(!PrimaryTiles)return;
    PrimaryTiles->SetTilesetSource(ETilesetSource::FromUrl);PrimaryTiles->SetUrl(Url);ApplyMeasuredBudget(PrimaryTiles,NRMeasuredStream::Role::Primary);PrimaryTiles->SetCreatePhysicsMeshes(true);
    if(!FinishMeasuredTiles(PrimaryTiles))return;
    EarthBuildings=PrimaryTiles;Observed3DSource=Attribution;bObservedFullScene=FullScene;
    UE_LOG(LogTemp,Display,TEXT("NightRelay measured source requested: %s | full scene: %d | %s"),*Attribution,FullScene?1:0,*Url);
    // Defer optional feature requests until verified ground exists. Start one
    // per polling interval; the provider keeps the original materials/UVs.
    if(Choice==NRReality::Source::Plateau&&!bOverrideActive){NextObservedFeature=0;NextFeatureAt=FPlatformTime::Seconds()+1.75;}
    // Keep the reference terrain visible and collidable until the observed ground passes checks.
    // The candidate is visible while loading; never enable a separate generated city.
#endif
}
void ANRGameMode::PollObservedFeatures(){
#if NR_WITH_CESIUM
    if(MeasuredPressure.Update(ContextFrameMs)){const auto B=NRMeasuredStream::FeatureBudget(MeasuredPressure.limited);for(auto& L:ObservedLayers)if(auto* T=Cast<ACesium3DTileset>(L.Get())){T->MaximumSimultaneousTileLoads=B.loads;T->MaximumScreenSpaceError=B.sse;}}
    constexpr int Count=sizeof(NRReality::PlateauLayerURLs)/sizeof(NRReality::PlateauLayerURLs[0]);
    static_assert(Count<=NRMeasuredStream::MaxFeatures,"Update feature budget when adding layers");
    if(!NRMeasuredStream::CanStartFeature(bObservedGroundReady,bEarthLanding,bGroundHeld,NextObservedFeature,Count)||FPlatformTime::Seconds()<NextFeatureAt)return;
    auto* Geo=Cast<ACesiumGeoreference>(EarthGeo.Get());if(!Geo||!EarthBuildings)return;
    const char* FeatureURL=NRReality::PlateauLayerURLs[NextObservedFeature];
    auto* FeatureTiles=BeginMeasuredTiles(GetWorld(),Geo);if(!FeatureTiles)return;
    FeatureTiles->SetTilesetSource(ETilesetSource::FromUrl);FeatureTiles->SetUrl(UTF8_TO_TCHAR(FeatureURL));ApplyMeasuredBudget(FeatureTiles,NRMeasuredStream::Role::Feature);FeatureTiles->SetCreatePhysicsMeshes(false);FeatureTiles->SetActorEnableCollision(false);const auto B=NRMeasuredStream::FeatureBudget(MeasuredPressure.limited);FeatureTiles->MaximumSimultaneousTileLoads=B.loads;FeatureTiles->MaximumScreenSpaceError=B.sse;if(!FinishMeasuredTiles(FeatureTiles))return;ObservedLayers.Add(FeatureTiles);++NextObservedFeature;NextFeatureAt=FPlatformTime::Seconds()+(MeasuredPressure.limited?2.:.25);
    UE_LOG(LogTemp,Display,TEXT("NightRelay measured feature %d/%d requested (coverage not confirmed)"),NextObservedFeature,Count);
#endif
}
void ANRGameMode::BeginEarthLanding(double Lat,double Lon){
#if NR_WITH_CESIUM
    auto* Geo=Cast<ACesiumGeoreference>(EarthGeo.Get());auto* Terrain=Cast<ACesium3DTileset>(EarthTerrain.Get());auto* PC=GetWorld()->GetFirstPlayerController();auto* C=Cast<ACharacter>(PC ? static_cast<APawn*>(PC->GetPawn()) : nullptr);if(!Geo||!Terrain||!C)return;
    const bool LocalTiles=!LocalTerrainCells.IsEmpty();
    if(LocalTiles&&!OverrideCovers(Lat,Lon)){
        if(!IsMapBusy())RequestRegion(Lat,Lon,true,false,false);
        return;
    }
    ClearWorldContext();
    const bool Japan=NRReality::Select(Lat,Lon)==NRReality::Source::Plateau;
    const char* TerrainURL=Japan?NRReality::PlateauTerrainURL:NRReality::ReferenceTerrainURL;
    const FString DesiredTerrain=LocalTiles?FString(TEXT("http://127.0.0.1:47839/tiles/terrain/tileset.json")):FString(UTF8_TO_TCHAR(TerrainURL));
    if(Terrain->GetUrl()!=DesiredTerrain)Terrain->SetUrl(DesiredTerrain);
    ConfigureEarthRaster(Japan);
    TerrainSource=LocalTiles?ObservedOverrideAttribution:
        (Japan?FString(TEXT("Project PLATEAU / GSI ellipsoidal terrain")):FString(TEXT("Re:Earth / Mapterhorn ellipsoidal terrain")));
    if(auto* VC=Cast<ANRVehicleController>(PC))VC->OnLocalRegionChange();ActionRoad.Clear();TrafficRuntime.Clear();PedestrianRuntime.Clear();TransitScene.Clear();MapRoadIndex.Reset();bObservedGroundReady=false;bStableGround=false;bGroundHeld=false;int32 Serial=++EarthLandingSerial;bEarthLanding=true;bEarthSamplePending=true;bEarthSampleReady=false;bObservedFallback=false;EarthLandingStarted=FPlatformTime::Seconds();EarthDestination=FVector(Lon,Lat,1500);Geo->SetOriginLongitudeLatitudeHeight(FVector(Lon,Lat,0));C->GetCharacterMovement()->StopMovementImmediately();C->GetCharacterMovement()->SetMovementMode(MOVE_None);C->SetActorLocation(Geo->TransformLongitudeLatitudeHeightPositionToUnreal(EarthDestination),false,nullptr,ETeleportType::TeleportPhysics);SelectObservedSource(Lat,Lon,true);RuntimeStatus=TEXT("Sampling reference terrain height / selecting observed 3D");
    TArray<FVector> Queries;Queries.Add(FVector(Lon,Lat,0));TWeakObjectPtr<ANRGameMode> Weak(this);
    Terrain->SampleHeightMostDetailed(Queries,FCesiumSampleHeightMostDetailedCallback::CreateLambda([Weak,Serial](ACesium3DTileset*,const TArray<FCesiumSampleHeightResult>& Results,const TArray<FString>&){auto* Self=Weak.Get();if(!Self||!Self->bEarthLanding||Serial!=Self->EarthLandingSerial)return;Self->bEarthSamplePending=false;if(Results.Num()==1&&Results[0].SampleSuccess&&FMath::IsFinite(Results[0].LongitudeLatitudeHeight.Z)){Self->EarthDestination=Results[0].LongitudeLatitudeHeight;Self->bEarthSampleReady=true;}}));
#endif
}
void ANRGameMode::PollEarthLanding(){
#if NR_WITH_CESIUM
    auto* Geo=Cast<ACesiumGeoreference>(EarthGeo.Get());auto* PC=GetWorld()->GetFirstPlayerController();auto* C=Cast<ACharacter>(PC ? static_cast<APawn*>(PC->GetPawn()) : nullptr);if(!Geo||!C)return;
    if(!bInitialRequest){bInitialRequest=true;BeginEarthLanding(CenterLat,CenterLon);return;}
    if(!bEarthLanding){
        // Only switch sources when crossing a catalog selection boundary. The failed
        // candidate is not retried every tick. Cesium handles tile LOD within a source.
        if(bObservedGroundReady&&!bGroundHeld&&C->GetCharacterMovement()->IsMovingOnGround()){
            const FVector2D LL=GeographicPosition(C->GetActorLocation());
            if(static_cast<int32>(NRReality::Select(LL.X,LL.Y))!=ObservedChoice||OverrideCovers(LL.X,LL.Y)!=bOverrideActive||C->GetActorLocation().Size2D()>800000.)BeginEarthLanding(LL.X,LL.Y);
        }
        return;
    }
    const double Elapsed=FPlatformTime::Seconds()-EarthLandingStarted;
    if(bEarthSampleReady){
        FVector LL=EarthDestination;LL.Z+=40;const FVector Above=Geo->TransformLongitudeLatitudeHeightPositionToUnreal(LL);C->SetActorLocation(Above,false,nullptr,ETeleportType::TeleportPhysics);LL.Z=EarthDestination.Z-100;const FVector Below=Geo->TransformLongitudeLatitudeHeightPositionToUnreal(LL);
        const double Half=C->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();const double Radius=C->GetCapsuleComponent()->GetScaledCapsuleRadius();
        auto Land=[&](const FVector& Ground){const FVector Pos=Ground+FVector(0,0,Half+10);FCollisionQueryParams Overlap(SCENE_QUERY_STAT(NRLandingClearance),false,C);if(GetWorld()->OverlapBlockingTestByChannel(Pos,FQuat::Identity,ECC_Pawn,FCollisionShape::MakeCapsule(Radius,Half),Overlap))return false;C->SetActorLocation(Pos,false,nullptr,ETeleportType::TeleportPhysics);C->GetCharacterMovement()->SetMovementMode(MOVE_Walking);bEarthLanding=false;bObservedGroundReady=true;return true;};
        if(bObservedFullScene&&EarthBuildings){
            // The requested coordinate may be inside a building or on a hole. Try
            // nearby positions before dropping the original-color photomesh.
            const int32 CandidateIndex=Elapsed<6.?0:FMath::FloorToInt((Elapsed-6.)*4.);
            const auto Nearby=NRReality::NearbyLanding(CandidateIndex);
            const FVector Delta(Nearby.north*100.,Nearby.east*100.,0.);
            RuntimeStatus=FString::Printf(TEXT("Observed mesh / testing nearby ground %.0f m"),Delta.Size2D()/100.);
            FCollisionQueryParams ReferenceParams(SCENE_QUERY_STAT(NRNearbyReference),true,C);ReferenceParams.AddIgnoredActor(EarthBuildings.Get());
            FHitResult RefHit;
            const bool bRefReady=GetWorld()->LineTraceSingleByChannel(RefHit,Above+Delta,Below+Delta,ECC_Visibility,ReferenceParams)&&RefHit.GetActor()==EarthTerrain.Get()&&RefHit.ImpactNormal.Z>=.82;
            FCollisionQueryParams Params(SCENE_QUERY_STAT(NRObservedGround),true,C);Params.AddIgnoredActor(EarthTerrain.Get());
            const FVector Offsets[]={FVector::ZeroVector,FVector(100,0,0),FVector(-100,0,0),FVector(0,100,0),FVector(0,-100,0)};FHitResult Hits[5];bool Valid=bRefReady;
            for(int32 I=0;Valid&&I<5;++I){const FVector P=RefHit.ImpactPoint+Offsets[I];if(!GetWorld()->LineTraceSingleByChannel(Hits[I],P+FVector(0,0,220),P-FVector(0,0,220),ECC_Visibility,Params)||Hits[I].GetActor()!=EarthBuildings.Get()||!NRReality::GroundCandidate((Hits[I].ImpactPoint.Z-P.Z)/100.,Hits[I].ImpactNormal.Z)||(I>0&&!NRReality::NeighborCandidate(Hits[0].ImpactPoint.Z/100.,Hits[I].ImpactPoint.Z/100.,1.))){Valid=false;break;}}
            if(Valid){EarthTerrain->SetActorHiddenInGame(true);EarthTerrain->SetActorEnableCollision(false);if(Land(Hits[0].ImpactPoint)){RuntimeStatus=FString::Printf(TEXT("Observed photomesh / source collision / landing offset %.0f m"),Delta.Size2D()/100.);UE_LOG(LogTemp,Display,TEXT("NightRelay: %s"),*RuntimeStatus);return;}EarthTerrain->SetActorHiddenInGame(false);EarthTerrain->SetActorEnableCollision(true);}
            if(Elapsed<40)return;
            UE_LOG(LogTemp,Warning,TEXT("NightRelay: observed photomesh ground not verified after nearby search; retaining reference terrain"));
            RestoreReferenceTerrain();bObservedFallback=true;
        }
        FCollisionQueryParams Params(SCENE_QUERY_STAT(NRCesiumGround),true,C);if(EarthBuildings)Params.AddIgnoredActor(EarthBuildings.Get());FHitResult Hit;RuntimeStatus=TEXT("Waiting for reference terrain collision");
        if(GetWorld()->LineTraceSingleByChannel(Hit,Above,Below,ECC_Visibility,Params)&&Hit.GetActor()==EarthTerrain.Get()&&Hit.ImpactNormal.Z>=.82&&Land(Hit.ImpactPoint)){RuntimeStatus=bObservedFallback?TEXT("Reference terrain / photomesh ground not confirmed"):TEXT("Ground gameplay / streamed terrain");return;}
    }
    if(Elapsed>(bObservedFullScene?42.:12.)||(!bEarthSamplePending&&!bEarthSampleReady)){RestoreReferenceTerrain();bEarthLanding=false;++EarthLandingSerial;C->GetCharacterMovement()->SetMovementMode(MOVE_Flying);RuntimeStatus=TEXT("Ground unavailable; requesting regional terrain fallback");bObservedGroundReady=false;RequestRegion(EarthDestination.Y,EarthDestination.X,true,false,false);}
#endif
}

bool ANRGameMode::GuardChaosGround(APawn* Pawn){
#if NR_WITH_CESIUM && NR_HAS_LOADED_MESH && NR_WITH_CHAOS
    auto* V=Cast<AWheeledVehiclePawn>(Pawn);if(!V)return false;auto* Move=Cast<UChaosWheeledVehicleMovementComponent>(V->GetVehicleMovement());if(!Move)return true;
    const double Now=FPlatformTime::Seconds();FCollisionQueryParams Params(SCENE_QUERY_STAT(NRVehicleGround),true,V);Params.bReturnFaceIndex=true;if(bObservedFullScene)Params.AddIgnoredActor(EarthTerrain.Get());if(IsValid(PreparedGround))Params.AddIgnoredActor(PreparedGround->GetOwner());
    auto Source=[&](const FVector& P,FHitResult& H){return GetWorld()->LineTraceSingleByChannel(H,P+FVector(0,0,45),P-FVector(0,0,45),ECC_Visibility,Params)&&H.GetActor()==(bObservedFullScene?EarthBuildings.Get():EarthTerrain.Get())&&H.ImpactNormal.Z>=.82;};
    if(PreparedVehicle.Get()!=V)ClearPreparedGround();
    if(IsValid(PreparedGround)&&Now-PreparedAt<5.&&FVector::DistSquared(V->GetActorLocation(),VehicleSnapshotPosition)<300.*300.){int32 Lost=0;for(int32 I=0;I<Move->GetNumWheels()&&I<16;++I){const auto& W=Move->GetWheelState(I);if(W.HitLocation.ContainsNaN())continue;if(!W.bInContact)continue;FHitResult H;if(!Source(W.HitLocation,H))++Lost;} if(!Lost){for(const auto& P:VehicleContacts){if(FVector::DistSquared2D(P,V->GetActorLocation())>250.*250.)continue;FHitResult H;if(!Source(P,H))++Lost;}}if(Lost){PreparedGround->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);bUsingPrepared=true;RuntimeStatus=TEXT("Chaos wheel contact: previous observed LOD collision available");return true;}if(bUsingPrepared)ClearPreparedGround();}
    else if(IsValid(PreparedGround))ClearPreparedGround();
    if(IsValid(CookingGround)||Now-PreparedAt<.75)return true;
    TArray<FVector> Triangles,Contacts;int32 Wheels=FMath::Clamp(Move->GetNumWheels(),0,16);for(int32 I=0;I<Wheels;++I){const auto& Wheel=Move->GetWheelState(I);if(!Wheel.bInContact||Wheel.HitLocation.ContainsNaN())continue;FHitResult H;if(!Source(Wheel.HitLocation,H))continue;TArray<FVector> Part;if(NRLoadedMesh::ContactTriangle(H,Part,false)){Triangles.Append(Part);Contacts.Add(H.ImpactPoint);}}
    if(Contacts.Num()<2)return true;
    // Probe real loaded geometry in the direction of travel, including reverse.
    FVector Velocity=V->GetVelocity();Velocity.Z=0;const double Ahead=NRVehicleLookahead::Distance(Velocity.Size());const FVector Direction=Velocity.GetSafeNormal();
    const TArray<FVector> Current=Contacts;
    if(Ahead>=100)for(const auto& P:Current){
        FVector Previous=P;double PreviousDistance=0;
        const int32 Count=NRVehicleLookahead::ProbeCount(Ahead);
        for(int32 Step=1;Step<=Count;++Step){
            const double Dist=Ahead*Step/Count,Span=Dist-PreviousDistance;
            FVector Probe=P+Direction*Dist;Probe.Z=Previous.Z;
            FHitResult H;
            // Never jump across a gap or an abrupt slope to a remote unrelated surface.
            if(!GetWorld()->LineTraceSingleByChannel(H,Probe+FVector(0,0,Span*.35+45),Probe-FVector(0,0,Span*.35+45),ECC_Visibility,Params)||H.GetActor()!=(bObservedFullScene?EarthBuildings.Get():EarthTerrain.Get())||!NRVehicleLookahead::Compatible(H.ImpactPoint.Z-Previous.Z,Span,H.ImpactNormal.Z))break;
            TArray<FVector> Part;if(!NRLoadedMesh::ContactTriangle(H,Part,false))break;
            Triangles.Append(Part);Contacts.Add(H.ImpactPoint);Previous=H.ImpactPoint;PreviousDistance=Dist;
        }
    }
    QueuePreparedGround(V,Triangles,Contacts,true);return true;
#else
    return false;
#endif
}
void ANRGameMode::GuardObservedGround(){
#if NR_WITH_CESIUM
    // A missing collider at a previously supported point is different from walking off a ledge.
    // Never create an unobserved bridge. Pause only when previously confirmed support disappears.
    if(bEarthLanding||!EarthTerrain||(bObservedFullScene&&!EarthBuildings)){ClearRetainedGround();bStableGround=false;bGroundHeld=false;return;}
    auto* PC=GetWorld()->GetFirstPlayerController();auto* Pawn=PC ? static_cast<APawn*>(PC->GetPawn()) : nullptr;if(GuardChaosGround(Pawn))return;if(PreparedVehicle.IsValid())ClearPreparedGround();auto* C=Cast<ACharacter>(Pawn);if(!C)return;
    auto* Move=C->GetCharacterMovement();if(!Move)return;
    FCollisionQueryParams Params(SCENE_QUERY_STAT(NRLODGround),true,C);Params.bReturnFaceIndex=true;if(bObservedFullScene)Params.AddIgnoredActor(EarthTerrain.Get());if(IsValid(RetainedGround))Params.AddIgnoredActor(RetainedGround->GetOwner());if(IsValid(PreparedGround))Params.AddIgnoredActor(PreparedGround->GetOwner());
    auto Support=[&](const FVector& P,FHitResult& Hit){return GetWorld()->LineTraceSingleByChannel(Hit,P+FVector(0,0,45),P-FVector(0,0,45),ECC_Visibility,Params)&&Hit.GetActor()==(bObservedFullScene?EarthBuildings.Get():EarthTerrain.Get())&&Hit.ImpactNormal.Z>=.82&&FMath::Abs(Hit.ImpactPoint.Z-P.Z)<=35;};
    if(bGroundHeld){if(bObservedFullScene&&!bRepairRequested&&!IsValid(RetainedGround))TryObservedRoadRepair();if(IsValid(RetainedGround)&&FPlatformTime::Seconds()-SnapshotAt>5.)ClearRetainedGround();FHitResult Hit;if(Support(StableContact,Hit)){ClearRetainedGround();const FVector Pos=Hit.ImpactPoint+FVector(0,0,C->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()+10);FCollisionQueryParams Check(SCENE_QUERY_STAT(NRLODResume),false,C);if(!GetWorld()->OverlapBlockingTestByChannel(Pos,FQuat::Identity,ECC_Pawn,FCollisionShape::MakeCapsule(C->GetCapsuleComponent()->GetScaledCapsuleRadius(),C->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()),Check)){C->SetActorLocation(Pos,false,nullptr,ETeleportType::TeleportPhysics);Move->SetMovementMode(MOVE_Walking);bGroundHeld=false;RuntimeStatus=TEXT("Observed surface collision restored");}}return;}
    const FVector P=C->GetActorLocation(),Foot=P-FVector(0,0,C->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());FHitResult Hit;
    if(Support(Foot,Hit)&&(Move->IsMovingOnGround()||bUsingPrepared)){if(bUsingPrepared)ClearPreparedGround();StablePawn=P;StableContact=Hit.ImpactPoint;bStableGround=true;
#if NR_HAS_LOADED_MESH
        if(!IsValid(CookingGround)&&FPlatformTime::Seconds()-SnapshotAt>.75){StableTriangle.Reset();SnapshotAt=FPlatformTime::Seconds();if(NRLoadedMesh::ContactTriangle(Hit,StableTriangle)&&StableTriangle.Num()>=3){QueuePreparedGround(C,StableTriangle,{Hit.ImpactPoint},false);}}
#endif
        return;}
    if(IsValid(PreparedGround)&&FPlatformTime::Seconds()-PreparedAt<5.&&bStableGround&&Move->Velocity.Z<=0){
        FHitResult Existing;if(!Support(StableContact,Existing)&&FVector::DistSquared(P,StablePawn)<=150.*150.){
            PreparedGround->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);FHitResult Backup;FCollisionQueryParams Test(SCENE_QUERY_STAT(NRPreparedGround),true,C);
            if(GetWorld()->LineTraceSingleByChannel(Backup,Foot+FVector(0,0,45),Foot-FVector(0,0,45),ECC_Visibility,Test)&&Backup.GetComponent()==PreparedGround.Get()&&Backup.ImpactNormal.Z>=.82){bUsingPrepared=true;RuntimeStatus=TEXT("Verified previous LOD collision active");return;}PreparedGround->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        }
    }
    if(bUsingPrepared||FPlatformTime::Seconds()-PreparedAt>5.)ClearPreparedGround();
    if(!bStableGround||Move->Velocity.Z>0||FVector::DistSquared(P,StablePawn)>150.*150.){bStableGround=false;return;}
    FHitResult Prior;if(Support(StableContact,Prior)){bStableGround=false;return;} // natural ledge: normal physics
    ClearPreparedGround();Move->StopMovementImmediately();Move->SetMovementMode(MOVE_None);C->SetActorLocation(StablePawn,false,nullptr,ETeleportType::TeleportPhysics);bGroundHeld=true;RuntimeStatus=TEXT("Observed collision unavailable (LOD/data); waiting, map warp remains available");
    if(StableTriangle.Num()>=3&&StableTriangle.Num()%3==0&&FPlatformTime::Seconds()-SnapshotAt<2.&&FVector::DistSquared(FMath::ClosestPointOnTriangleToPoint(StableContact,StableTriangle[0],StableTriangle[1],StableTriangle[2]),StableContact)<=4){auto* Mesh=MakeMesh(GetWorld());if(Mesh){RetainedGround=Mesh;FNRMeshData Data;for(const auto& V:StableTriangle)Data.Vertex(V,FVector::UpVector,FVector2D::ZeroVector,FLinearColor::White,FVector::ForwardVector);for(int32 I=0;I<StableTriangle.Num();++I)Data.I.Add(I);Data.Section(Mesh,0,true);Mesh->SetVisibility(false);Mesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);RuntimeStatus=TEXT("Previous observed ground neighborhood retained; waiting for current LOD");}}
#endif
}

namespace {
// Overture cache uses local metres east/south. Only an interior ground-road point
// clear of every nearby building and grade-separated segment can be certified.
bool CertifiedCachedRoad(const FString& File,const FVector2D& Q,double Half,TMap<FString,TSharedPtr<FJsonObject>>& BatchCache){
    if(FMath::Max(FMath::Abs(Q.X),FMath::Abs(Q.Y))>Half-10)return false;
    if(!BatchCache.Contains(File)){TSharedPtr<FJsonObject> Parsed;FString Text;const int64 Bytes=IFileManager::Get().FileSize(*File);if(Bytes>0&&Bytes<=24*1024*1024&&FFileHelper::LoadFileToString(Text,*File))FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),Parsed);BatchCache.Add(File,Parsed);}const auto Root=BatchCache.FindChecked(File);if(!Root.IsValid())return false;
    double Schema=0;if(!Root->TryGetNumberField(TEXT("schema"),Schema)||Schema!=1)return false;
    const TArray<TSharedPtr<FJsonValue>> *Roads=nullptr,*Buildings=nullptr;if(!Root->TryGetArrayField(TEXT("roads"),Roads)||!Root->TryGetArrayField(TEXT("buildings"),Buildings)||Roads->Num()>20000||Buildings->Num()>10000)return false;
    auto ReadPoint=[](const TSharedPtr<FJsonValue>& V,FVector2D& Out){const TArray<TSharedPtr<FJsonValue>>* A=nullptr;double X,Y;if(!V.IsValid()||!V->TryGetArray(A)||A->Num()!=2||!(*A)[0]->TryGetNumber(X)||!(*A)[1]->TryGetNumber(Y)||!FMath::IsFinite(X)||!FMath::IsFinite(Y))return false;Out=FVector2D(X,Y);return true;};
    auto Dist=[](const FVector2D& P,const FVector2D& A,const FVector2D& B){const FVector2D D=B-A;return FVector2D::Distance(P,A+D*FMath::Clamp(FVector2D::DotProduct(P-A,D)/FMath::Max(D.SizeSquared(),1.e-9),0.,1.));};
    bool Road=false;
    for(const auto& R:*Roads){const TSharedPtr<FJsonObject>* O=nullptr;FVector2D A,B;double Width=0,Level=0;bool Bridge=false,Tunnel=false;
        if(!R->TryGetObject(O)||!O||!O->IsValid()||!(*O)->HasField(TEXT("a"))||!(*O)->HasField(TEXT("b"))||!ReadPoint((*O)->TryGetField(TEXT("a")),A)||!ReadPoint((*O)->TryGetField(TEXT("b")),B)||!(*O)->TryGetNumberField(TEXT("width"),Width)||Width<=0||Width>50)return false;
        (*O)->TryGetNumberField(TEXT("level"),Level);(*O)->TryGetBoolField(TEXT("bridge"),Bridge);(*O)->TryGetBoolField(TEXT("tunnel"),Tunnel);double D=Dist(Q,A,B);if(Bridge||Tunnel||Level!=0){if(D<Width*.5+3)return false;}else if(D<Width*.5-1.5&&FVector2D::Distance(Q,A)>1.5&&FVector2D::Distance(Q,B)>1.5)Road=true;
    }
    if(!Road)return false;
    for(const auto& R:*Buildings){const TSharedPtr<FJsonObject>* O=nullptr;const TArray<TSharedPtr<FJsonValue>>* Ring=nullptr;if(!R->TryGetObject(O)||!O||!O->IsValid()||!(*O)->TryGetArrayField(TEXT("ring"),Ring)||Ring->Num()<3||Ring->Num()>256)return false;
        // Conservative bounding-box exclusion, including the interior of each building.
        FVector2D Lo(1.e10,1.e10),Hi(-1.e10,-1.e10);for(const auto& V:*Ring){FVector2D P;if(!ReadPoint(V,P))return false;Lo.X=FMath::Min(Lo.X,P.X);Lo.Y=FMath::Min(Lo.Y,P.Y);Hi.X=FMath::Max(Hi.X,P.X);Hi.Y=FMath::Max(Hi.Y,P.Y);}if(Q.X>=Lo.X-2&&Q.X<=Hi.X+2&&Q.Y>=Lo.Y-2&&Q.Y<=Hi.Y+2)return false;
    }return true;
}
}
void ANRGameMode::TryObservedRoadRepair(){
#if NR_WITH_CESIUM && NR_HAS_LOADED_MESH
    bRepairRequested=true;auto* Geo=Cast<ACesiumGeoreference>(EarthGeo.Get());auto* Terrain=Cast<ACesium3DTileset>(EarthTerrain.Get());auto* PC=GetWorld()->GetFirstPlayerController();if(!Geo||!Terrain||!PC||!PC->GetPawn()||!bGroundHeld)return;
    struct FCandidate {FVector Center,LL; NRRoadPatch::Sample CenterHit;std::array<NRRoadPatch::Sample,4> Edges;TArray<FVector> Points,Triangles;TWeakObjectPtr<UPrimitiveComponent> Surface,CenterSurface;FString File;FVector2D Q;double Span=0;};
    const FVector Contact=StableContact;const int32 Serial=EarthLandingSerial;
    FCollisionQueryParams Params(SCENE_QUERY_STAT(NRRepairSamples),true,PC->GetPawn());Params.bReturnFaceIndex=true;Params.AddIgnoredActor(EarthTerrain.Get());
    const FVector Offsets[]={FVector(50,0,0),FVector(0,50,0),FVector(-50,0,0),FVector(0,-50,0)};
    TArray<FCandidate> Candidates;
    int32 VerifiedUVContacts=0;
    // 5x5 non-overlapping half-metre diamonds near the last verified ground. Bounded game-thread snapshot work.
    // Only holes and independently verified shallow depressions qualify; no source removal.
    for(int32 Y=-2;Y<=2;++Y)for(int32 X=-2;X<=2;++X){FCandidate C;C.Center=Contact+FVector(X*100,Y*100,0);FHitResult Hit;
        if(GetWorld()->LineTraceSingleByChannel(Hit,C.Center+FVector(0,0,100),C.Center-FVector(0,0,100),ECC_Visibility,Params)){if(Hit.GetActor()!=EarthBuildings.Get())continue;C.CenterSurface=Hit.GetComponent();C.CenterHit={true,(Hit.ImpactPoint.Z-C.Center.Z)/100.,Hit.ImpactNormal.Z};}
        bool Valid=true;for(int32 I=0;I<4;++I){const FVector P=C.Center+Offsets[I];if(!GetWorld()->LineTraceSingleByChannel(Hit,P+FVector(0,0,50),P-FVector(0,0,50),ECC_Visibility,Params)||Hit.GetActor()!=EarthBuildings.Get()||(I>0&&Hit.GetComponent()!=C.Surface.Get())){Valid=false;break;}C.Surface=Hit.GetComponent();TArray<FVector> Snapshot;NRLoadedMesh::FContactUV UVSnapshot;if(!NRLoadedMesh::ContactTriangle(Hit,Snapshot,false,&UVSnapshot,FPlatformTime::Seconds()>NextSemanticSnapshot)){Valid=false;break;}auto Local=[&](const FVector& V){const FVector P=(V-C.Center)/100.;return NRTriangleSample::Point{P.X,P.Y,P.Z};};if(Snapshot.Num()!=3||!NRTriangleSample::Verify(Local(Snapshot[0]),Local(Snapshot[1]),Local(Snapshot[2]),Local(Hit.ImpactPoint),(Hit.ImpactPoint.Z-C.Center.Z)/100.)){Valid=false;break;}C.Edges[I]={true,(Hit.ImpactPoint.Z-C.Center.Z)/100.,Hit.ImpactNormal.Z};C.Points.Add(Hit.ImpactPoint);C.Triangles.Append(Snapshot);if(UVSnapshot.Coordinates.Num()==3){++VerifiedUVContacts;
            if(UVSnapshot.RGB.Num()&&FPlatformTime::Seconds()>NextSemanticSnapshot){NextSemanticSnapshot=FPlatformTime::Seconds()+30.;const FString Dir=FPaths::Combine(WorldDir(),TEXT("semantic-snapshot"));IFileManager::Get().MakeDirectory(*Dir,true);
                // Latest-only local snapshot, published with metadata last; no automatic inference of atlas imagery.
                const FString Id=FGuid::NewGuid().ToString(EGuidFormats::Digits),Image=FPaths::Combine(Dir,Id+TEXT(".ppm"));FString Header=FString::Printf(TEXT("P6\n%d %d\n255\n"),UVSnapshot.Width,UVSnapshot.Height);FTCHARToUTF8 Bytes(*Header);TArray<uint8> File;File.Append(reinterpret_cast<const uint8*>(Bytes.Get()),Bytes.Length());File.Append(UVSnapshot.RGB);
                if(FFileHelper::SaveArrayToFile(File,*Image)){TSharedRef<FJsonObject> Doc=MakeShared<FJsonObject>();Doc->SetStringField(TEXT("image"),Id+TEXT(".ppm"));Doc->SetStringField(TEXT("imageDomain"),TEXT("unknown-atlas"));Doc->SetBoolField(TEXT("removalAuthorized"),false);Doc->SetNumberField(TEXT("material"),UVSnapshot.Material);TArray<TSharedPtr<FJsonValue>> UV,XYZ;for(const auto& U:UVSnapshot.Coordinates){TArray<TSharedPtr<FJsonValue>> Pair{MakeShared<FJsonValueNumber>(U.X),MakeShared<FJsonValueNumber>(U.Y)};UV.Add(MakeShared<FJsonValueArray>(Pair));}for(const auto& V:Snapshot){TArray<TSharedPtr<FJsonValue>> Triple{MakeShared<FJsonValueNumber>(V.X),MakeShared<FJsonValueNumber>(V.Y),MakeShared<FJsonValueNumber>(V.Z)};XYZ.Add(MakeShared<FJsonValueArray>(Triple));}Doc->SetArrayField(TEXT("uv"),UV);Doc->SetArrayField(TEXT("localUnrealXYZ"),XYZ);FString JSON;auto Writer=TJsonWriterFactory<>::Create(&JSON);if(FJsonSerializer::Serialize(Doc,Writer)){const FString Tmp=FPaths::Combine(Dir,TEXT("latest.tmp")),Latest=FPaths::Combine(Dir,TEXT("latest.json"));if(FFileHelper::SaveStringToFile(JSON,*Tmp,FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)&&IFileManager::Get().Move(*Latest,*Tmp,true,true)){if(!LastSemanticImage.IsEmpty())IFileManager::Get().Delete(*LastSemanticImage);LastSemanticImage=Image;}else IFileManager::Get().Delete(*Image);}}
            }}}
        if(!Valid||(C.CenterHit.hit&&C.CenterSurface!=C.Surface))continue;C.LL=Geo->TransformUnrealPositionToLongitudeLatitudeHeight(C.Center);const auto M=Mercator(C.LL.Y,C.LL.X);const int32 TX=int32(M.X),TY=int32(M.Y);const auto Center=LatLon(TX+.5,TY+.5);C.Span=40075016.68557849*FMath::Cos(FMath::DegreesToRadians(Center.X))/16384.;C.Q=FVector2D((M.X-TX-.5)*C.Span,(M.Y-TY-.5)*C.Span);C.File=FPaths::Combine(WorldDir(),TEXT("overture-vectors-v3"),FString::Printf(TEXT("14-%d-%d.json"),TX,TY));Candidates.Add(MoveTemp(C));}
    if(Candidates.IsEmpty())return;
    // UVs are verified against contact geometry but texture registration is not established.
    UE_LOG(LogTemp,Verbose,TEXT("Reality repair: %d contact UV triangles; semantic removal remains disabled"),VerifiedUVContacts);
    TWeakObjectPtr<ANRGameMode> Weak(this);
    Async(EAsyncExecution::ThreadPool,[Weak,Serial,Contact,Candidates=MoveTemp(Candidates)]() mutable {
        TMap<FString,TSharedPtr<FJsonObject>> BatchCache;Candidates.RemoveAll([&](const FCandidate& C){return !CertifiedCachedRoad(C.File,C.Q,C.Span*.5,BatchCache);});if(Candidates.IsEmpty())return;
        AsyncTask(ENamedThreads::GameThread,[Weak,Serial,Contact,Candidates=MoveTemp(Candidates)]() mutable {auto* S=Weak.Get();if(!S||!S->bGroundHeld||Serial!=S->EarthLandingSerial||!S->StableContact.Equals(Contact,1))return;auto* Reference=Cast<ACesium3DTileset>(S->EarthTerrain.Get());if(!Reference)return;
            TArray<FVector> Queries;for(const auto& C:Candidates)Queries.Add(FVector(C.LL.X,C.LL.Y,0));
            Reference->SampleHeightMostDetailed(Queries,FCesiumSampleHeightMostDetailedCallback::CreateLambda([Weak,Serial,Contact,Candidates=MoveTemp(Candidates)](ACesium3DTileset*,const TArray<FCesiumSampleHeightResult>& R,const TArray<FString>&) mutable {auto* T=Weak.Get();if(!T||!T->bGroundHeld||Serial!=T->EarthLandingSerial||!T->StableContact.Equals(Contact,1)||IsValid(T->RetainedGround)||R.Num()!=Candidates.Num())return;auto* G=Cast<ACesiumGeoreference>(T->EarthGeo.Get());if(!G)return;
                TArray<double> Refs;TArray<FVector4f> E,M,TriangleBuffer;for(int32 I=0;I<Candidates.Num();++I){const auto& C=Candidates[I];double Ref=R[I].SampleSuccess?(G->TransformLongitudeLatitudeHeightPositionToUnreal(R[I].LongitudeLatitudeHeight).Z-C.Center.Z)/100.:TNumericLimits<double>::Max();Refs.Add(Ref);for(int32 EdgeIndex=0;EdgeIndex<4;++EdgeIndex){for(int32 J=0;J<4;++J){const FVector P=((J==3?C.Points[EdgeIndex]:C.Triangles[EdgeIndex*3+J])-C.Center)/100.;TriangleBuffer.Add(FVector4f(P.X,P.Y,P.Z,0));}}bool Certified=R[I].SampleSuccess&&FMath::IsFinite(Ref);for(const auto& Edge:C.Edges)Certified=Certified&&Edge.hit&&Edge.up>=.9&&Edge.up<=1.001&&FMath::IsFinite(Edge.z);E.Add(FVector4f(C.Edges[0].z,C.Edges[1].z,C.Edges[2].z,C.Edges[3].z));const bool Rise=Certified&&C.CenterHit.hit&&C.CenterHit.up>=.9&&C.CenterHit.up<=1.001&&FMath::IsFinite(C.CenterHit.z);M.Add(FVector4f(Certified?Ref:0.,.5f,Certified&&!C.CenterHit.hit?1.f:Rise?2.f:0.f,Rise?C.CenterHit.z:0.f));}
                auto Install=[Weak,Serial,Contact,Candidates=MoveTemp(Candidates),Refs=MoveTemp(Refs)](TArray<FVector2f> Result){auto* Self=Weak.Get();if(!Self||!Self->bGroundHeld||Serial!=Self->EarthLandingSerial||!Self->StableContact.Equals(Contact,1)||IsValid(Self->RetainedGround))return;
                    const bool GPU=Result.Num()==Candidates.Num();FCollisionQueryParams Check(SCENE_QUERY_STAT(NRRepairRecheck),true);if(auto* P=Self->GetWorld()->GetFirstPlayerController())if(P->GetPawn())Check.AddIgnoredActor(P->GetPawn());Check.AddIgnoredActor(Self->EarthTerrain.Get());FNRMeshData D;int32 Count=0,ObstructionCandidates=0;
                    for(int32 I=0;I<Candidates.Num();++I){const auto& C=Candidates[I];if(!C.Surface.IsValid())continue;if(C.CenterHit.hit&&(!GPU||Result[I].X==2.f)&&NRObstruction::IsolatedRise(C.CenterHit,C.Edges,Refs[I]))++ObstructionCandidates;
                        auto Patch=NRRoadPatch::Fillable(C.CenterHit,C.Edges,Refs[I],.5,true,false);if(!Patch.valid||(GPU&&(Result[I].X!=(Patch.hole?1.f:3.f)||FMath::Abs(Result[I].Y-Patch.z)>.001)))continue;
                        FHitResult H;const bool CenterNow=Self->GetWorld()->LineTraceSingleByChannel(H,C.Center+FVector(0,0,100),C.Center-FVector(0,0,100),ECC_Visibility,Check);if(Patch.hole?CenterNow:(!CenterNow||H.GetComponent()!=C.Surface.Get()||FMath::Abs((H.ImpactPoint.Z-C.Center.Z)/100.-C.CenterHit.z)>.02||H.ImpactNormal.Z<.9))continue;bool Valid=true;for(const auto& P:C.Points){if(!Self->GetWorld()->LineTraceSingleByChannel(H,P+FVector(0,0,15),P-FVector(0,0,15),ECC_Visibility,Check)||H.GetComponent()!=C.Surface.Get()||FVector::DistSquared(H.ImpactPoint,P)>4){Valid=false;break;}}if(!Valid)continue;
                        int32 Base=D.V.Num();D.Vertex(C.Center+FVector(0,0,Patch.z*100),FVector::UpVector,FVector2D::ZeroVector,FLinearColor::White,FVector::ForwardVector);for(const auto& P:C.Points)D.Vertex(P,FVector::UpVector,FVector2D::ZeroVector,FLinearColor::White,FVector::ForwardVector);for(int32 K=0;K<4;++K)D.I.Append({Base,Base+K+1,Base+(K+1)%4+1});++Count;}
                    if(!Count){if(ObstructionCandidates)Self->RuntimeStatus=FString::Printf(TEXT("%d possible road protrusions; source geometry protected"),ObstructionCandidates);return;}auto* Mesh=MakeMesh(Self->GetWorld());if(!Mesh)return;D.Section(Mesh,0,true);Mesh->SetVisibility(false);Self->RetainedGround=Mesh;Self->SnapshotAt=FPlatformTime::Seconds();Self->RuntimeStatus=FString::Printf(TEXT("Observed road holes/depressions: %d verified physics patches (%s)"),Count,GPU?TEXT("RDG"):TEXT("CPU"));};
#if NR_WITH_RDG
                NRDispatchRoadHoles(MoveTemp(E),MoveTemp(M),MoveTemp(TriangleBuffer),MoveTemp(Install));
#else
                Install({});
#endif
            }));
        });
    });
#endif
}

namespace {
FVector GlobePoint(double Lat,double Lon,double CLat,double CLon){auto P=NRMapProjection::forward(Lat,Lon,CLat,CLon);return FVector(P.x,P.y,P.z);}
FVector2D GlobeInverse(double X,double Y,double CLat,double CLon){auto P=NRMapProjection::inverse(X,Y,CLat,CLon);return FVector2D(P.lat,P.lon);}

}
void ANRHUD::ToggleMap(){
    auto* PC=GetOwningPlayerController();if(!PC)return;
    if(bEquipmentOpen)ToggleEquipment();
    bMapOpen=!bMapOpen;bDragging=bDragged=bTouchDown=bPinch=bZoomAnchor=false;
    Places.Open=false;Places.Hits.Reset();Places.MessageUntil=0.;
    bMapWaitingForFix=bMapOpen;
    if(bMapOpen){
        LoadPlaces();AtlasNext=0.;GlobeRoadNext=0.;MapFixDeadline=FPlatformTime::Seconds()+2.;
        GlobeRoadCache.Reset();GlobeRoadRadius=0.;
    }
    if(bMapOpen){
        if(auto* Input=Cast<ANRVehicleController>(PC))Input->PrepareForPanel();
        if(!bMapRemember)Zoom=DesiredZoom=bHasMapTarget?12.:0.;
        GlobeRoadNext=0.;
        if(auto* GM=GetWorld()->GetAuthGameMode<ANRGameMode>()){
            FVector2D LL,Front;bool bFacing=false;
            if(GM->TryMapPlayerLocation(PC->GetPawn(),LL,Front,bFacing)){
                const bool LongJump=!bMapRemember||(LastMapOrigin-LL).SizeSquared()>.045*.045;
                ViewLat=LL.X;ViewLon=LL.Y;bMapWaitingForFix=false;
                if(LongJump)Zoom=DesiredZoom=12.;
                else Zoom=DesiredZoom=FMath::Clamp(DesiredZoom,0.,16.);
                if(!bMapUserPin){TargetLat=LL.X;TargetLon=LL.Y;bHasMapTarget=true;}
                LastMapOrigin=LL;bMapRemember=true;
            }
        }
        PC->SetIgnoreMoveInput(true);PC->SetIgnoreLookInput(true);PC->bShowMouseCursor=true;FInputModeGameAndUI Mode;Mode.SetHideCursorDuringCapture(false);Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);PC->SetInputMode(Mode);
    }
    else{PC->SetIgnoreMoveInput(false);PC->SetIgnoreLookInput(false);PC->bShowMouseCursor=false;PC->SetInputMode(FInputModeGameOnly());}
}
void ANRHUD::CenterOnMapPlayer(){
    if(!bMapOpen)return;
    auto* PC=GetOwningPlayerController();
    auto* GM=GetWorld()->GetAuthGameMode<ANRGameMode>();
    FVector2D LL,Front;bool bFacing=false;
    if(!PC||!GM||!GM->TryMapPlayerLocation(PC->GetPawn(),LL,Front,bFacing))return;
    // Only move the view, never silently move an explicit warp destination.
    ViewLat=LL.X;ViewLon=LL.Y;bZoomAnchor=bDragging=bMapWaitingForFix=false;
    LastMapOrigin=LL;bMapRemember=true;
}
void ANRHUD::RotateMap(float North,float East){if(!bMapOpen||Places.Open||FMath::IsNearlyZero(North)&&FMath::IsNearlyZero(East))return;bZoomAnchor=bMapWaitingForFix=false;double Scale=std::pow(2.,-Zoom);ViewLat=FMath::Clamp(ViewLat+North*Scale,-89.,89.);ViewLon=FMath::Fmod(FMath::Fmod(ViewLon+East*Scale/FMath::Max(.15,std::cos(FMath::DegreesToRadians(ViewLat)))+180.,360.)+360.,360.)-180.;}
void ANRHUD::TogglePointer(){if(bMapOpen||bEquipmentOpen)return;if(auto* PC=GetOwningPlayerController()){PC->bShowMouseCursor=!PC->bShowMouseCursor;if(PC->bShowMouseCursor){FInputModeGameAndUI Mode;Mode.SetHideCursorDuringCapture(false);PC->SetInputMode(Mode);}else PC->SetInputMode(FInputModeGameOnly());}}
bool ANRHUD::ScreenGeo(FVector2D Screen,FVector2D& Geo) const {
    auto* PC=GetOwningPlayerController();if(!PC)return false;int32 W=0,H=0;PC->GetViewportSize(W,H);if(W<=0||H<=0)return false;
    const double R=NRMapProjection::radius(FMath::Min(W*.36,H*.38),Zoom),X=(Screen.X-W*.5)/R,Y=(H*.48-Screen.Y)/R;if(X*X+Y*Y>=1.)return false;Geo=GlobeInverse(X,Y,ViewLat,ViewLon);return true;
}
void ANRHUD::AnchorScreen(FVector2D Screen,const FVector2D& Geo){
    auto* PC=GetOwningPlayerController();if(!PC)return;int32 W=0,H=0;PC->GetViewportSize(W,H);if(W<=0||H<=0)return;double R=NRMapProjection::radius(FMath::Min(W*.36,H*.38),Zoom);NRMapProjection::Geo Result;
    if(NRMapProjection::anchoredCenter({Geo.X,Geo.Y},(Screen.X-W*.5)/R,(H*.48-Screen.Y)/R,{ViewLat,ViewLon},Result)){ViewLat=Result.lat;ViewLon=Result.lon;}
}
void ANRHUD::MapPress(){auto* PC=GetOwningPlayerController();float X=0,Y=0;if(!PC||!PC->GetMousePosition(X,Y))return;if(!bMapOpen){MapClick();return;}int32 W=0,H=0;PC->GetViewportSize(W,H);
    const NRDash::Layout L(W,H);
    if(NRPlaces::FPanel::Hit(X/L.s,Y/L.s,Places.Open)>=0){bDragging=false;MapClick();return;}
    PressScreen=FVector2D(X,Y);bDragged=false;bZoomAnchor=false;bDragging=ScreenGeo(PressScreen,DragGeo);if(!bDragging)MapClick();}
void ANRHUD::MapRelease(){if(!bMapOpen)return;if(bDragging&&!bDragged)MapClick();bDragging=false;}
bool ANRHUD::MapBar(float mx,float my,int32 width,int32 height)
{
    const NRDash::Layout layout(width,height);
    if(my<NRMapProjection::MapHeader*layout.s){
        if(NRMapProjection::recenterHit(mx/layout.s,my/layout.s,layout.w))CenterOnMapPlayer();
        else if(bHasMapTarget&&mx/layout.s>=layout.w*.5-78&&mx/layout.s<=layout.w*.5+78&&my/layout.s>=9.&&my/layout.s<=46.)OpenRecord(true);
        return true;
    }
    const double X=mx/layout.s,Y=my/layout.s;
    if(X>=layout.w-76.&&X<=layout.w-20.&&Y>=74.&&Y<74.+7.*51.&&Y<layout.h-NRMapProjection::MapFooter){
        const int32 Control=FMath::FloorToInt((Y-74.)/51.);
        if(Control<2){
            bZoomAnchor=false;
            DesiredZoom=FMath::Clamp(DesiredZoom+(Control==0?1.:-1.),0.,16.);
        }else if(Control==2){bGlobeRoads=!bGlobeRoads;GlobeRoadNext=0.;}
        else if(Control==3)bGlobeTransit=!bGlobeTransit;
        else if(Control==4)bGlobeLabels=!bGlobeLabels;
        else if(Control==5)FrameJourney();
        else if(Control==6)EndGuidance();
        return true;
    }
    if(my<height-NRMapProjection::MapFooter*layout.s)return PlaceClick(X,Y);
    if(my>=height-(136-23)*layout.s&&my<height-(136-52)*layout.s&&mx>=width*.71){
        if(StartVisitSpot())ToggleMap();
        return true;
    }
    if(my>=height-41*layout.s){
        const double Fraction=double(mx)/FMath::Max(1,width);
        if(Fraction<.18)ToggleMap();
        else if(Fraction<.38)SetWaypoint();
        else if(Fraction<.59){if(SetExploreWaypoint(true))ToggleMap();}
        else if(Fraction<.81){if(ResumeExploreWaypoint())ToggleMap();}
        else MapWarp(false);
    }
    return true;
}
void ANRHUD::MapClick(){
    auto* PC=GetOwningPlayerController();if(!PC)return;float MX=0,MY=0;int32 W=0,H=0;PC->GetViewportSize(W,H);if(!PC->GetMousePosition(MX,MY)||W<=0||H<=0)return;
    if(!bMapOpen){
        const NRDash::Layout layout(W,H);
        if(bEquipmentOpen)ChooseSector(layout.equipmentHit(MX,MY,bInventoryPanel));
        else if(layout.radarHit(MX,MY))ToggleMap();
        return;
    }
    if(MapBar(MX,MY,W,H))return;
    FVector2D LL;if(ScreenGeo({MX,MY},LL)){TargetLat=LL.X;TargetLon=LL.Y;bHasMapTarget=true;bMapUserPin=true;Places.HasPicked=false;}
}
void ANRHUD::PointerInput(){
    auto* PC=GetOwningPlayerController();if(!PC)return;float X=0,Y=0,U=0,V=0;bool Down=false,Second=false;PC->GetInputTouchState(ETouchIndex::Touch1,X,Y,Down);PC->GetInputTouchState(ETouchIndex::Touch2,U,V,Second);
    FVector2D P(X,Y);int32 W=0,H=0;PC->GetViewportSize(W,H);
    if(!bMapOpen){
        const NRDash::Layout layout(W,H);
        if(Down&&!bTouchDown){
            if(bEquipmentOpen)ChooseSector(layout.equipmentHit(X,Y,bInventoryPanel));
            else if(layout.radarHit(X,Y)){ToggleMap();bDragged=true;TouchStart=P;}
        }
        bTouchDown=Down;return;
    }
    if(Down&&Second){FVector2D Q(U,V),Mid=(P+Q)*.5;double Distance=(P-Q).Size();if(Distance>8){if(!bPinch){bPinch=true;bDragged=true;bDragging=false;ScreenGeo(Mid,DragGeo);PinchDistance=Distance;}else{double Delta=std::log2(Distance/FMath::Max(8.,PinchDistance));if(FMath::IsFinite(Delta)){bZoomAnchor=ScreenGeo(Mid,ZoomGeo);ZoomScreen=Mid;DesiredZoom=FMath::Clamp(DesiredZoom+Delta,0.,16.);}PinchDistance=Distance;}}bTouchDown=true;return;}
    if(Down){if(bPinch){bPinch=false;TouchStart=P;bDragging=ScreenGeo(P,DragGeo);bDragged=true;bZoomAnchor=false;}else if(!bTouchDown){TouchStart=P;bDragged=false;bZoomAnchor=false;
        const NRDash::Layout L(W,H);
        bDragging=NRPlaces::FPanel::Hit(X/L.s,Y/L.s,Places.Open)<0&&ScreenGeo(P,DragGeo);}if((P-TouchStart).Size()>5)bDragged=true;if(bDragging&&bDragged)AnchorScreen(P,DragGeo);bTouchDown=true;return;}
    if(bTouchDown){if(!bDragged&&!bPinch){if(MapBar(TouchStart.X,TouchStart.Y,W,H)){bTouchDown=bPinch=bDragging=false;return;}FVector2D LL;if(ScreenGeo(TouchStart,LL)){TargetLat=LL.X;TargetLon=LL.Y;bHasMapTarget=true;bMapUserPin=true;Places.HasPicked=false;}}bTouchDown=bPinch=bDragging=false;}
    if(bDragging){float MX=0,MY=0;if(!PC->IsInputKeyDown(EKeys::LeftMouseButton)){bDragging=false;return;}if(PC->GetMousePosition(MX,MY)){FVector2D M(MX,MY);if((M-PressScreen).Size()>5)bDragged=true;if(bDragged)AnchorScreen(M,DragGeo);}}
}
void ANRHUD::SelectMapCenter(){if(bMapOpen){TargetLat=ViewLat;TargetLon=ViewLon;bHasMapTarget=bMapUserPin=true;Places.HasPicked=false;}}
void ANRHUD::MapWarp(bool Detail){if(!bMapOpen||!bHasMapTarget)return;if(auto* GM=GetWorld()->GetAuthGameMode<ANRGameMode>())if(GM->RequestRegion(TargetLat,TargetLon,true,Detail,true))ToggleMap();}
bool ANRGameMode::FindCraftSite(bool Boat,const FVector& Near,FVector& Location,FRotator& Rotation,double& WaterZ,TArray<FVector2D>& WaterArea) const {
    if(bEarthPreview||!HasTerrain()||IsMapBusy())return false;WaterZ=0;
    // Optional local, licensed surveyed water surface cache. No implicit sea plane.
    WaterArea.Reset();if(Boat){const FString File=FPaths::Combine(WorldDir(),TEXT("water-surfaces.json"));if(IFileManager::Get().FileSize(*File)<=0||IFileManager::Get().FileSize(*File)>1024*1024)return false;FString Text;TSharedPtr<FJsonObject> Doc;if(!FFileHelper::LoadFileToString(Text,*File)||!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),Doc)||!Doc.IsValid())return false;const TArray<TSharedPtr<FJsonValue>>* Areas=nullptr;if(!Doc->TryGetArrayField(TEXT("surfaces"),Areas)||Areas->Num()>256)return false;
        for(const auto& Item:*Areas){const TSharedPtr<FJsonObject>* O=nullptr;const TArray<TSharedPtr<FJsonValue>>* Poly=nullptr;FString Source,License,DatumSource;double Height=0;if(!Item.IsValid()||!Item->TryGetObject(O)||!O||!O->IsValid()||!(*O)->TryGetStringField(TEXT("source"),Source)||Source.IsEmpty()||!(*O)->TryGetStringField(TEXT("license"),License)||License.IsEmpty()||!(*O)->TryGetStringField(TEXT("terrainSource"),DatumSource)||DatumSource!=TerrainSource||!(*O)->TryGetNumberField(TEXT("surfaceHeightMeters"),Height)||!FMath::IsFinite(Height)||FMath::Abs(Height)>10000||!(*O)->TryGetArrayField(TEXT("polygon"),Poly)||Poly->Num()<3||Poly->Num()>4096)continue;
            TArray<NRCraftSite::Point> Ring;TArray<FVector2D> LocalRing;bool Valid=true;for(const auto& V:*Poly){const TArray<TSharedPtr<FJsonValue>>* P=nullptr;double Lat,Lon;FVector L;if(!V.IsValid()||!V->TryGetArray(P)||P->Num()!=2||!(*P)[0]->TryGetNumber(Lon)||!(*P)[1]->TryGetNumber(Lat)||!LocalPosition(FVector2D(Lat,Lon),L)){Valid=false;break;}Ring.Add({L.X,L.Y});LocalRing.Add(FVector2D(L.X,L.Y));}if(!Valid)continue;double Offset=0;const TArray<TSharedPtr<FJsonValue>>* TideValues=nullptr;FString TideDatum,TideSource;
            if((*O)->TryGetArrayField(TEXT("tideOffsetsUtc"),TideValues)&&TideValues->Num()>=2&&TideValues->Num()<=4096&&(*O)->TryGetStringField(TEXT("tideTerrainSource"),TideDatum)&&TideDatum==DatumSource&&(*O)->TryGetStringField(TEXT("tideSource"),TideSource)&&!TideSource.IsEmpty()){
                TArray<NRWaterMotion::Sample> Tide;for(const auto& V:*TideValues){const TArray<TSharedPtr<FJsonValue>>* Pair=nullptr;double Seconds=0,Meters=0;if(!V.IsValid()||!V->TryGetArray(Pair)||Pair->Num()!=2||!(*Pair)[0]->TryGetNumber(Seconds)||!(*Pair)[1]->TryGetNumber(Meters)){Tide.Reset();break;}Tide.Add({Seconds,Meters});}double Sample=0;if(NRWaterMotion::Tide(Tide.GetData(),Tide.Num(),double(FDateTime::UtcNow().ToUnixTimestamp()),Sample))Offset=Sample;
            }
            const double Z=(Height+Offset-ReferenceHeight)*100.;if(FMath::Abs(Z-Near.Z)>220)continue;
            for(int32 I=0;I<16;++I){const double A=2*PI*I/16.;const FVector Dir(FMath::Cos(A),FMath::Sin(A),0);FVector P=Near+Dir*500.;bool Clear=true;for(double X:{-330.,0.,330.})for(double Y:{-110.,110.}){const FVector Q=P+FVector(X,Y,0);if(!NRCraftSite::Contains(Ring.GetData(),Ring.Num(),{Q.X,Q.Y})||GroundHeight(Q.X,Q.Y,true)>Z-90)Clear=false;}if(!Clear)continue;Location=FVector(P.X,P.Y,Z-25);Rotation=FRotator::ZeroRotator;WaterZ=Z;WaterArea=MoveTemp(LocalRing);return true;}}
        return false;}

    if(!TransitRuntime.Snapshot.IsValid())return false;const TArray<TSharedPtr<FJsonValue>>* List=nullptr;if(!TransitRuntime.Snapshot->TryGetArrayField(TEXT("runways"),List))return false;
    for(const auto& Item:*List){const TSharedPtr<FJsonObject>* O=nullptr;const TArray<TSharedPtr<FJsonValue>>* Ends=nullptr;double Length=0,Width=0;if(!Item.IsValid()||!Item->TryGetObject(O)||!O||!O->IsValid()||!(*O)->TryGetArrayField(TEXT("ends"),Ends)||Ends->Num()!=2||!(*O)->TryGetNumberField(TEXT("lengthMeters"),Length)||!FMath::IsFinite(Length)||Length<450||!(*O)->TryGetNumberField(TEXT("widthMeters"),Width)||!FMath::IsFinite(Width)||Width<15)continue;
        FVector A,B;auto Read=[&](const TSharedPtr<FJsonValue>& V,FVector& Out){const TArray<TSharedPtr<FJsonValue>>* P=nullptr;double Lat,Lon;return V.IsValid()&&V->TryGetArray(P)&&P->Num()==2&&(*P)[0]->TryGetNumber(Lon)&&(*P)[1]->TryGetNumber(Lat)&&LocalPosition(FVector2D(Lat,Lon),Out);};if(!Read((*Ends)[0],A)||!Read((*Ends)[1],B))continue;const FVector Dir=(B-A).GetSafeNormal();const double Run=(B-A).Size();if(Run<45000)continue;
        double Along=FVector::DotProduct(FVector(Near.X,Near.Y,0)-A,Dir);if(Along>Run*.5){Swap(A,B);}const FVector Axis=(B-A).GetSafeNormal();Along=FMath::Clamp(FVector::DotProduct(FVector(Near.X,Near.Y,0)-A,Axis),1500.,Run-30000.);FVector P=A+Axis*Along;if(FVector::Dist2D(Near,P)>5000)continue;
        double Z=0;bool Clear=true;for(double D:{0.,500.,1500.,3000.}){const FVector T=P+Axis*D;FHitResult Hit;FCollisionQueryParams Q(SCENE_QUERY_STAT(NRRunway),true);if(!GetWorld()->LineTraceSingleByChannel(Hit,FVector(T.X,T.Y,Near.Z+300),FVector(T.X,T.Y,Near.Z-500),ECC_Visibility,Q)||Hit.ImpactNormal.Z<.97||(D>0&&FMath::Abs(Hit.ImpactPoint.Z-Z)>50)){Clear=false;break;}Z=Hit.ImpactPoint.Z;if(D==0)Location=Hit.ImpactPoint+FVector(0,0,65);}
        if(Clear){Rotation=Axis.Rotation();return true;}}
    return false;
}
// Long source lanes can end beyond the active terrain. Keep these vertices
// as path data, never as a claim that the corresponding pavement is loaded.
// Spawn, braking and physics still require live support beneath each car.
bool ANRGameMode::TrafficProjection(const FVector2D& Geo,FVector& Out) const {
    if(LocalPosition(Geo,Out))return true;
    if(bEarthPreview||bTunnelLocalGeo||CenterX<0||!HasTerrain()||TileWidth<=0||
       !FMath::IsFinite(Geo.X)||!FMath::IsFinite(Geo.Y)||FMath::Abs(Geo.X)>85.||FMath::Abs(Geo.Y)>180.)return false;
    const auto M=Mercator(Geo.X,Geo.Y);
    double DX=M.X-CenterX-.5;DX-=std::round(DX/Tiles)*Tiles;
    const double Span=RegionSize*100./TileWidth;
    Out={double(CenterY+.5-M.Y)*Span,DX*Span,0.};
    return !Out.ContainsNaN()&&FMath::Max(FMath::Abs(Out.X),FMath::Abs(Out.Y))<RegionSize*50.+228000.;
}
bool ANRGameMode::LocalPosition(const FVector2D& Geo,FVector& Out) const {
    if(!FMath::IsFinite(Geo.X)||!FMath::IsFinite(Geo.Y)||FMath::Abs(Geo.X)>85||FMath::Abs(Geo.Y)>180)return false;
#if NR_WITH_CESIUM
    if(bEarthPreview){if(!GroundGameplayReady())return false;auto* Ref=Cast<ACesiumGeoreference>(EarthGeo.Get());auto* PC=GetWorld()->GetFirstPlayerController();if(!Ref||!PC||!PC->GetPawn())return false;const FVector Here=PC->GetPawn()->GetActorLocation();const auto LL=Ref->TransformUnrealPositionToLongitudeLatitudeHeight(Here);Out=Ref->TransformLongitudeLatitudeHeightPositionToUnreal(FVector(Geo.Y,Geo.X,LL.Z));return !Out.ContainsNaN()&&FVector::Dist2D(Here,Out)<200000.;}
#endif
    if(!HasTerrain()||CenterX<0||TileWidth<=0)return false;
    if(bTunnelLocalGeo){const double D=TunnelGeoEast.X*TunnelGeoNorth.Y-TunnelGeoNorth.X*TunnelGeoEast.Y;
        const FVector2D P=FVector2D(Geo.Y,Geo.X)-TunnelGeoOrigin;
        Out=100.*FVector((-TunnelGeoEast.Y*P.X+TunnelGeoEast.X*P.Y)/D,(TunnelGeoNorth.Y*P.X-TunnelGeoNorth.X*P.Y)/D,0.);
        return !Out.ContainsNaN()&&FMath::Max(FMath::Abs(Out.X),FMath::Abs(Out.Y))<RegionSize*50.-200.;}
    auto M=Mercator(Geo.X,Geo.Y);double DX=M.X-CenterX-.5;DX-=std::round(DX/Tiles)*Tiles;const double Span=RegionSize*100./TileWidth;
    Out=FVector((CenterY+.5-M.Y)*Span,DX*Span,0);return FMath::Max(FMath::Abs(Out.X),FMath::Abs(Out.Y))<RegionSize*50.-200.;
}
void ANRGameMode::MapFrames(TArray<FMapPhotoFrame>& Out)const{
    Out.Reset();
    if(bEarthPreview||!HasTerrain())return;
    for(const auto& Photo:PhotoTiles){
        auto* Texture=Photo.Frame.Texture.Get();
        if(!Texture||!Photo.Available||!Texture->GetResource()||!ResidentPhotoMaterials.Contains(Photo.Section))continue;
        if(Photo.Frame.Credit.IsEmpty()&&Photo.Detail)continue;
        Out.Add(Photo.Frame);
    }
}
#include "NRMapRoadIndex.inl"
namespace {
// Use the same Slate line path as the map roads. Custom verts can disappear
// on the Slate HUD while the underlying disk still renders.
void NRMapDirection(const NRDash::Paint& D,FVector2D At,FVector2D Dir,bool Edge=false){
    const FVector2D Side(-Dir.Y,Dir.X), Tip=At+Dir*7.,Tail=At-Dir*5.;
    const FVector2D Left=At-Dir*1.+Side*4.5,Right=At-Dir*1.-Side*4.5;
    const auto Stroke=[&](FVector2D A,FVector2D B,FLinearColor C,float W){D.line(A.X,A.Y,B.X,B.Y,C,W);};
    if(Edge){Stroke(Left,Tip,NRDash::Black,5.f);Stroke(Right,Tip,NRDash::Black,5.f);Stroke(Tail,Tip,NRDash::Black,5.f);}
    Stroke(Left,Tip,NRDash::White,2.5f);Stroke(Right,Tip,NRDash::White,2.5f);Stroke(Tail,Tip,NRDash::White,2.5f);
}
}

void ANRGameMode::MiniBuildingShapes(const FVector& Origin,double Reach,TArray<TArray<FVector2D>>& Out) const
{
    Out.Reset();
    struct FCandidate {const TArray<TSharedPtr<FJsonValue>>* Ring; double D2;};
    TArray<FCandidate,TInlineAllocator<256>> Local;
    const double Limit=FMath::Square(Reach+1800.);
    for(const auto& Section:ObjectTiles)for(const auto& R:Section.Value.Buildings){
        const TSharedPtr<FJsonObject>* O=nullptr;const TArray<TSharedPtr<FJsonValue>>* Ring=nullptr;FVector2D Anchor;
        if(!R.IsValid()||!R->TryGetObject(O)||!O||!O->IsValid()||
           !(*O)->TryGetArrayField(TEXT("ring"),Ring)||!Ring||Ring->Num()<3||Ring->Num()>24||!Point((*Ring)[0],Anchor))continue;
        const double D2=FVector2D::DistSquared(Anchor,FVector2D(Origin));
        if(D2<=Limit)Local.Add({Ring,D2});
    }
    Local.Sort([](const FCandidate& A,const FCandidate& B){return A.D2<B.D2;});
    for(const auto& ShapeRow:Local){
        TArray<FVector2D> Shape;
        for(const auto& V:*ShapeRow.Ring){FVector2D At;if(!Point(V,At)){Shape.Reset();break;}Shape.Add(At);}
        if(Shape.Num()>=3)Out.Add(MoveTemp(Shape));
        if(Out.Num()>=144)break;
    }
}
void ANRHUD::DrawMiniMap()
{
    if(!Canvas)return;
    auto* GM=GetWorld()->GetAuthGameMode<ANRGameMode>();
    auto* Pawn=GetOwningPawn();
    if(!GM||!Pawn)return;
    using namespace NRDash;
    const Paint D(*this,Canvas);
    const float x=Layout::left,y=float(D.layout.top()),w=Layout::radarWidth,h=Layout::radarHeight;
    const float cx=x+w*.5f,cy=y+h*.5f,py0=y+h*Layout::radarPlayerY;
    const double Bias=py0-cy;
    const bool race=Race.running||Race.finished;
    const bool FootLeg=!race&&Arrival.Pedestrian()&&Cast<ANRCharacter>(Pawn);
    const Tone route=race?Rose:FootLeg&&Arrival.Returning()?Lilac:Tone(.06f,.98f,.83f,1.f);
    const FVector pos=Pawn->GetActorLocation();
    const double heading=Pawn->GetActorRotation().Yaw;
    const double span=FootLeg?6200.:Cast<ANRCharacter>(Pawn)?13500.:24500.;
    NRDash::Projection proj(heading,span);proj.halfX=w*.5-7.;proj.halfY=h*.5-7.;
    const auto projected=[&](P EastSouth){P V=proj.project(EastSouth);V.y+=Bias;return V;};
    const bool alert=GM->RoadActions().HasPolice();
    const double now=FPlatformTime::Seconds();
    constexpr int WaterCols=28,WaterRows=16;
    if(now>=MiniWaterNext||FVector::DistSquared2D(pos,MiniWaterOrigin)>FMath::Square(1000.)||
       FMath::Abs(FMath::FindDeltaAngleDegrees(MiniWaterHeading,heading))>7.||MiniWaterSpan!=span){
        MiniWater.Init(0,WaterCols*WaterRows);MiniWaterNext=now+1.15;MiniWaterOrigin=pos;MiniWaterHeading=heading;MiniWaterSpan=span;
        if(GM->HasWaterVisual())for(int I=0;I<WaterRows;++I)for(int J=0;J<WaterCols;++J){
            const double A=((J+.5)/WaterCols-.5)*w*span/proj.halfX;
            const double B=(((I+.5)/WaterRows-.5)*h-Bias)*span/proj.halfX;
            double Z=0.;bool Inside=false;
            if(GM->SwimSurface(pos+FVector(-(proj.sn*A+proj.cs*B),proj.cs*A-proj.sn*B,0.),Z,Inside))MiniWater[I*WaterCols+J]=1;
        }
    }
    int WaterCount=0;for(uint8 V:MiniWater)WaterCount+=V;
    const bool Sea=WaterCount>=WaterCols*WaterRows-4;
    D.rrect(x,y,w,h,13.f,Sea?Tone(.115f,.34f,.62f,.66f):Tone(.57f,.58f,.56f,.65f),14);
    if(!Sea)for(int I=0;I<WaterRows;++I){
        const int Pad=I==0||I==WaterRows-1?2:(I==1||I==WaterRows-2?1:0);
        for(int J=Pad;J<WaterCols-Pad;){
            if(!MiniWater[I*WaterCols+J]){++J;continue;}
            const int A=J++;while(J<WaterCols-Pad&&MiniWater[I*WaterCols+J])++J;
            D.box(x+A*w/WaterCols,y+I*h/WaterRows,(J-A)*w/WaterCols,h/WaterRows,Tone(.095f,.46f,.64f,.64f));
        }
    }
    if(alert)D.rrect(x,y,w,h,13.f,Tone(.57f,.19f,.22f,.16f),14);
    D.rframe(x,y,w,h,13.f,Tone(.83f,.89f,.91f,.46f),1.1f,14);
    if(!Sea&&(now>=MiniFootprintNext||FVector::DistSquared2D(pos,MiniFootprintOrigin)>FMath::Square(3200.)||MiniFootprintSpan!=span)){
        MiniFootprintOrigin=pos;MiniFootprintSpan=span;GM->MiniBuildingShapes(pos,span*1.72,MiniFootprints);
        MiniFootprintNext=now+(MiniFootprints.IsEmpty()?.65:1.85);
    }
    if(!Sea)for(const auto& Shape:MiniFootprints){
        P V[24]; double Y0=proj.halfY,Y1=-proj.halfY;
        const int Count=Shape.Num();
        for(int I=0;I<Count;++I){V[I]=projected({Shape[I].Y-pos.Y,pos.X-Shape[I].X});Y0=FMath::Min(Y0,V[I].y);Y1=FMath::Max(Y1,V[I].y);}
        const double First=FMath::Max(Y0,-proj.halfY),Last=FMath::Min(Y1,proj.halfY);
        if(Last-First<1.)continue;
        const int Rows=FMath::Clamp(FMath::CeilToInt((Last-First)/3.),1,9);
        for(int Row=0;Row<Rows;++Row){
            const double DY=(Last-First)/Rows,Y=First+(Row+.5)*DY;
            TArray<double,TInlineAllocator<24>> Cross;
            for(int I=0;I<Count;++I){const P A=V[I],B=V[(I+1)%Count];if((A.y>Y)!=(B.y>Y))Cross.Add(A.x+(B.x-A.x)*(Y-A.y)/(B.y-A.y));}
            Cross.Sort();
            for(int J=1;J<Cross.Num();J+=2){
                const double L=FMath::Max(-proj.halfX,Cross[J-1]),R=FMath::Min(proj.halfX,Cross[J]);
                if(R>L+.4)D.line(cx+L,cy+Y,cx+R,cy+Y,Tone(.34f,.42f,.51f,.57f),DY+.24);
            }
        }
    }
    if(now>=MiniNext||FVector::Dist2D(pos,MiniOrigin)>1500||MiniSpan!=span){
        MiniSpan=span;MiniOrigin=pos;GM->MiniRoads(pos,span*1.74+2000,MiniRoadCache);MiniNext=now+(MiniRoadCache.IsEmpty()?.055:.25);
    }
    auto local=[&](const FVector& v){return projected({v.Y-pos.Y,pos.X-v.X});};
    const FVector shift=pos-MiniOrigin;
    auto segment=[&](const P& a,const P& b,Tone c,float width){
        D.line(cx+a.x,cy+a.y,cx+b.x,cy+b.y,c,width);
    };
    for(const auto& Stroke:MiniRoadCache){
        const auto& r=Stroke.Line;
        P a=projected({r.X-shift.Y,r.Y+shift.X}), b=projected({r.Z-shift.Y,r.W+shift.X});
        if(!proj.clip(a,b))continue;
        const float Size=Stroke.Pedestrian?1.15f:FMath::Clamp(float(15200.*Stroke.Width/span),1.65f,FootLeg?15.f:12.f);
        if(Stroke.Dam){
            segment(a,b,Tone(.11f,.20f,.29f,.95f),Size+2.2f);
            segment(a,b,Tone(.79f,.9f,.93f,.98f),Size+.25f);
            continue;
        }
        if(Stroke.Rail){
            segment(a,b,Tone(.09f,.12f,.16f,.88f),2.85f);
            segment(a,b,Tone(.93f,.46f,.29f,.98f),1.24f);
            continue;
        }
        if(Stroke.Bridge())segment(a,b,Tone(.30f,.34f,.38f,.66f),Size+1.8f);
        const Tone Tint=Stroke.Pedestrian?Tone(.76f,.76f,.71f,.54f):Stroke.Tunnel()?Tone(.095f,.075f,.18f,.93f):
            Stroke.Express||Stroke.Lanes>=4?Tone(.79f,.74f,.54f,.88f):Tone(.78f,.77f,.72f,.90f);
        segment(a,b,Tint,Size);
        if(Stroke.Tunnel()){
            const double DX=b.x-a.x,DY=b.y-a.y,L=FMath::Sqrt(DX*DX+DY*DY);
            if(L>1.)for(double D0=0.;D0<L;D0+=6.5){
                const auto At=[&](double T){return P{a.x+DX*T/L,a.y+DY*T/L};};
                segment(At(D0),At(FMath::Min(D0+3.7,L)),Tone(.82f,.74f,1.f,.98f),FMath::Clamp(Size*.53f,1.15f,4.4f));
            }
        }
    }
    auto point=[&](P v,Tone color,int shape){
        const float px=cx+float(v.x),py=cy+float(v.y);
        D.disk(px,py,5,Black);
        if(shape==1)D.poly({{px,py-4},{px+4,py},{px,py+4},{px-4,py}},color);
        else if(shape==2)D.box(px-2.6f,py-2.6f,5.2f,5.2f,color);
        else D.disk(px,py,3,color);
    };
    const bool Guided=!race&&DriveBook.HasPath(ApproachCut)&&ApproachCut<=RoutePoints.Num()&&DriveBook.Edge>0&&DriveBook.Gap<=65.;
    for(int32 i=1;i<RoutePoints.Num();++i){
        FVector from,to;
        if(!GM->LocalPosition(RoutePoints[i-1],from)||!GM->LocalPosition(RoutePoints[i],to))continue;
        P a=local(from),b=local(to);
        if(proj.clip(a,b)){
            if((Guided&&i<DriveBook.Edge)||(FootLeg&&i<Arrival.Edge))segment(a,b,Tone(.29f,.52f,.55f,.78f),2.f);
            else if(FootLeg){
                segment(a,b,Black,4.4f);
                segment(a,b,route,2.35f);
            }else segment(a,b,route,4.2f);
        }
    }
    int count=0;
    for(const auto& m:GM->Transit().Markers){
        if(count>=36)break;
        FVector loc;
        if(!GM->LocalPosition(m.Geo,loc))continue;
        P v=local(loc);
        if(std::abs(v.x)>proj.halfX-5.||std::abs(v.y)>proj.halfY-5.)continue;
        const bool airport=m.Mode==TEXT("airport"),rail=m.Mode==TEXT("rail");
        point(v,airport?Lilac:rail?Gold:Aqua,airport?1:rail?2:0);
        count++;
    }
    FVector2D HomeGeo,SignalGeo;FString SignalName;
    auto Marker=[&](const FVector2D& At,bool Home){
        FVector Loc;if(!GM->LocalPosition(At,Loc)||FVector::Dist2D(Loc,pos)>250000.)return;
        const auto V=proj.edge(local(Loc),10.);
        const float px=cx+V.x,py=cy+V.y;
        D.disk(px,py,7,Black);
        if(Home){
            D.box(px-3,py-1,6,5,Lilac);D.poly({{px-5,py-1},{px,py-5},{px+5,py-1}},Lilac);
            D.box(px-1,py+1,2,3,Black);
        }else{
            D.disk(px,py,10,Tone(.04f,.11f,.15f,1.f));D.disk(px,py,8.8f,route);
            for(int I=0;I<5;++I){
                const double R=(-90.+144.*I)*UE_PI/180.,T=(-90.+144.*(I+1))*UE_PI/180.;
                D.line(px+5.6*FMath::Cos(R),py+5.6*FMath::Sin(R),px+5.6*FMath::Cos(T),py+5.6*FMath::Sin(T),Black,1.7f);
            }
        }
    };
    if(GM->HomeLocation(HomeGeo))Marker(HomeGeo,true);
    if(GM->MissionTarget(SignalGeo,SignalName))Marker(SignalGeo,false);
    auto& actions=GM->RoadActions();
    if(const APawn* police=actions.PoliceCar())point(proj.edge(local(police->GetActorLocation())),Rose,2);
    if(race)if(const APawn* rival=actions.RivalCar())point(proj.edge(local(rival->GetActorLocation())),Gold,1);
    P north=proj.edge(proj.project(GM->IsEarthPreview()?P{-span*3,0}:P{0,-span*3}),9);
    const float NX=cx+north.x*(w*.5/(proj.halfX-9.)),NY=cy+north.y*(h*.5/(proj.halfY-9.));
    D.disk(NX,NY,6.5f,Black);D.label(TEXT("N"),NX,NY,10,White,.5);
    if(bHasWaypoint){
        const auto ll=GM->GeographicPosition(pos);
        auto meters=[&](FVector2D geo){
            double lon=geo.Y-ll.Y;lon-=std::round(lon/360.)*360.;
            return P{(geo.X-ll.X)*111195.,lon*111195.*FMath::Cos(FMath::DegreesToRadians(ll.X))};
        };
        const bool Returning=Arrival.HasStore()?Arrival.Returning():
            bParkingArrived&&!bParkingExit&&Cast<ANRCharacter>(GetOwningPawn())&&MappedParkedVehicle.IsValid();
        auto OtherEnd=[&](FVector2D Site,const TCHAR* Text,Tone Colour){
            const auto Delta=meters(Site);
            const auto V=proj.edge(projected({Delta.y*100,-Delta.x*100}),10.);
            const float X=cx+V.x,Y=cy+V.y;
            D.disk(X,Y,8,Black);D.label(Text,X,Y,12,Colour,.5);
        };
        if(Arrival.HasStore()&&(Arrival.ViaLot||MappedParkedVehicle.IsValid())){
            if(Returning||Arrival.Leg==FNRShopJourney::ELeg::Approach)OtherEnd(Arrival.Door,TEXT("店"),Aqua);
            else if(MappedParkedVehicle.IsValid())OtherEnd(GM->GeographicPosition(MappedParkedVehicle->GetActorLocation()),TEXT("P"),Lilac);
        }
        const FVector2D Goal=Returning?GM->GeographicPosition(MappedParkedVehicle->GetActorLocation()):
            bDriveToEntry&&!ActiveParkingVisit.Path.IsEmpty()?ActiveParkingVisit.Path[0]:Waypoint;
        const P dest=meters(Goal);
        NRHUDMath::Guidance guide;
        const auto* Cue=Guided?DriveBook.Upcoming():nullptr;
        if(Guided){
            guide.valid=true;guide.remaining=DriveBook.Remaining();
            if(Cue){guide.turn=Cue->Side;guide.turnDistance=FMath::Max(0.,Cue->At-DriveBook.Travelled);}
        }else if(RoutePoints.Num()>1){
            TArray<P,TInlineAllocator<192>> path;
            path.Reserve(RoutePoints.Num());
            for(const auto& geo:RoutePoints)path.Add(meters(geo));
            guide=NRHUDMath::Guide(path.GetData(),path.Num(),{0,0});
        }
        const bool Stale=AwayFromRouteSince>0.&&now-AwayFromRouteSince>1.6;
        if(Stale){guide.valid=false;Cue=nullptr;}
        if(FootLeg)guide.turn=0;
        const bool Maneuver=guide.valid&&(guide.turn||Cue);
        const double gap=NRHUDMath::Range(dest);
        const double distance=guide.valid?(Maneuver?guide.turnDistance:guide.remaining):gap;
        const auto units=[](double m){return m<999.5?FString::Printf(TEXT("%.0f m"),m):FString::Printf(TEXT("%.1f km"),m*.001);};
        FString instruction=guide.valid?(guide.turn>0?TEXT("右折"):guide.turn<0?TEXT("左折"):TEXT("直進")):
            RouteProc.IsValid()?TEXT("経路を検索中"):TEXT("目的地方向");
        if(Cue)instruction=Cue->Text();
        else if(Guided&&guide.valid)instruction=TEXT("道なりに進む");
        if(gap<10.&&(!guide.valid||guide.remaining<15.))instruction=TEXT("目的地付近");
        if(!ActiveParkingVisit.Path.IsEmpty()){
            if(bParkingExit)instruction=TEXT("出口へ");
            else if(bParkingArrived)instruction=Returning?TEXT("駐車した車へ"):TEXT("駐車中    E で降車");
            else if(bDriveToEntry&&!Maneuver)instruction=TEXT("駐車場入口へ");
            else if(!bDriveToEntry&&(!guide.valid||!guide.turn))instruction=TEXT("駐車区画へ");
        }
        const bool InsideTarget=Arrival.Leg==FNRShopJourney::ELeg::Inside;
        if(FootLeg){
            if(Returning)instruction=gap<3.4?TEXT("E    車に乗る"):TEXT("駐車した車へ");
            else instruction=gap<2.8?TEXT("入口から店内へ"):TEXT("歩いて店舗入口へ");
        }else if(InsideTarget)instruction=TEXT("店内    レジで買い物");
        const Tone Accent=Returning?Lilac:bParkingExit||bDetour?Gold:route;
        const FString Where=Returning?FString(TEXT("駐車位置")):WaypointLabel.IsEmpty()?
            FString(bDetour?TEXT("寄り道"):TEXT("目的地")):WaypointLabel;
        const FString RangeLabel=InsideTarget?(MappedParkedVehicle.IsValid()?FString(TEXT("退店後に車へ案内")):FString(TEXT("店舗に到着"))):
            guide.valid?FString(TEXT("残り "))+units(guide.remaining):FString(TEXT("直線 "))+units(gap);
        D.card(x-4,y-80,w+8,72,9.f,Obsidian,Tone(Accent.R,Accent.G,Accent.B,.45f),true);
        D.accentBar(x-3,y-72,56,Accent,Rose,3.f);
        D.label(instruction,x+9,y-60,16,White,0,w-66,false,true);
        D.label(Maneuver?units(distance):RangeLabel,x+9,y-38,15,Accent,0,w-69,false,true);
        if(Maneuver)D.label(RangeLabel,x+w-54,y-38,11,Muted,1,w-138,false,false);
        D.label(Cue&&!Cue->Label.IsEmpty()?Cue->Label:Where,x+9,y-19,12,Muted,0,w-22,false,false);
        D.rrect(x+w-46,y-73,42,42,8.f,Accent,5);
        const float mx=x+w-26,my=y-50;
        if(InsideTarget){
            D.line(mx-10,my,mx-3,my+7,Black,3.f);D.line(mx-3,my+7,mx+10,my-8,Black,3.f);
        }else if(Cue&&Cue->Kind==TEXT("circle")){
            D.disk(mx,my-2,10.4f,Black);D.disk(mx,my-2,7.1f,Accent);
            D.line(mx,my+8,mx,my+15,Black,3.);
            D.label(Cue->Number?FString::FromInt(Cue->Number):FString(),mx,my-2,12,Black,.5f);
        }else if(Cue&&Cue->Side&&(Cue->Kind==TEXT("keep")||Cue->Kind==TEXT("exit")||Cue->Kind==TEXT("ramp")||Cue->Kind==TEXT("merge"))){
            const float Side=Cue->Side;
            D.line(mx-Side*6,my+12,mx-Side*6,my+3,Black,3.f);
            D.line(mx-Side*6,my+3,mx+Side*9,my-12,Black,3.f);
            D.line(mx-Side,my-12,mx+Side*9,my-12,Black,3.f);
            D.line(mx+Side*9,my-12,mx+Side*9,my-2,Black,3.f);
        }else if(guide.valid&&guide.turn){
            float side=float(guide.turn);
            D.line(mx-6*side,my+12,mx-6*side,my-1,Black,3);
            D.line(mx-6*side,my-1,mx-2*side,my-5,Black,3);
            D.line(mx-2*side,my-5,mx+9*side,my-5,Black,3);
            D.line(mx+4*side,my-11,mx+11*side,my-5,Black,3);
            D.line(mx+4*side,my+1,mx+11*side,my-5,Black,3);
        }else{
            P Toward=dest;
            if(FootLeg&&guide.valid){
                for(int32 I=Arrival.Edge;I<RoutePoints.Num();++I){
                    const auto Next=meters(RoutePoints[I]);
                    if(NRHUDMath::Range(Next)>3.6){Toward=Next;break;}
                }
            }
            const double angle=guide.valid&&!FootLeg?0.:FMath::DegreesToRadians(NRHUDMath::Bearing(Toward)-heading);
            const float a=FMath::Sin(angle),b=-FMath::Cos(angle);
            D.line(mx-a*10,my-b*10,mx+a*10,my+b*10,Black,3);
            for(float side:{-1.f,1.f})D.line(mx+a*12,my+b*12,mx+a*3-side*b*8,my+b*3+side*a*8,Black,3);
        }
        const P Pin=proj.edge(projected({dest.y*100,-dest.x*100}),1.);
        const float PX=cx+Pin.x,PY=cy+Pin.y-1.f;
        D.line(PX-4,PY+3,PX,PY+10,Black,3.f);D.line(PX+4,PY+3,PX,PY+10,Black,3.f);
        D.line(PX-4,PY+2,PX,PY+8,route,2.f);D.line(PX+4,PY+2,PX,PY+8,route,2.f);
        D.disk(PX,PY,7.5f,Black);D.disk(PX,PY,6.4f,route);D.disk(PX,PY,2.4f,Black);
    }
    const Tone RadarInk(.045f,.055f,.065f,.99f);
    D.disk(cx,py0,7.65f,RadarInk);
    for(int I=0;I<7;++I){
        const float W=.55f+I*.62f;
        D.line(cx-W,py0-4.6f+I,cx+W,py0-4.6f+I,White,1.08f);
    }
    D.line(cx-2.45f,py0+2.0f,cx,py0+.9f,RadarInk,.92f);
    D.line(cx,py0+.9f,cx+2.45f,py0+2.0f,RadarInk,.92f);
    const float BF=x+14.f,BS=y+15.f;
    D.disk(BF,BS,7.f,Tone(.85f,.9f,.96f,.30f));
    D.line(BF-5.f,BS+.5f,BF+5.f,BS+.5f,Tone(.28f,.38f,.45f,.45f),1.f);
    D.line(BF,BS-.5f,BF+3.f,BS-4.f,Tone(.94f,.98f,1.f,.43f),1.4f);
    const bool Driving=Cast<ANRPlayerRoadPawn>(Pawn)!=nullptr;
    if(alert||Driving||bHasWaypoint){
        for(int I=0;I<3;++I){
            const float SX=x+75.f+25.f*I,SY=y-19.f;
            const bool On=I==0?alert:I==1?Driving:bHasWaypoint;
            const Tone C=I==0?Rose:I==1?Gold:route;
            D.disk(SX,SY,11.f,Tone(.10f,.12f,.13f,On?.82f:.29f));
            D.disk(SX,SY,8.5f,Tone(C.R,C.G,C.B,On?.27f:.11f));
            if(On)D.label(I==0?TEXT("!"):I==1?TEXT("D"):TEXT("+"),SX,SY,11,C,.5f,16,false,true);
        }
    }
}

void ANRHUD::ToggleEquipment()
{
    if(bMapOpen||(!bEquipmentOpen&&!Cast<ANRCharacter>(GetOwningPawn())))return;
    bEquipmentOpen=!bEquipmentOpen;bInventoryPanel=false;
    if(auto* PC=GetOwningPlayerController()){
        PC->SetIgnoreMoveInput(bEquipmentOpen);
        PC->SetIgnoreLookInput(bEquipmentOpen);
        if(bEquipmentOpen){
            if(auto* Controller=Cast<ANRVehicleController>(PC))Controller->PrepareForPanel();
            bGearPrevCursor=PC->bShowMouseCursor;GearNoticeUntil=0.;BagSheet=0;
            if(auto* Wearer=Cast<ANRCharacter>(GetOwningPawn())){
                LoadoutFocus=Wearer->ActiveGun();
            }
            float CX=0,CY=0;PC->GetMousePosition(CX,CY);LoadoutPointer={CX,CY};
        }
        PC->bShowMouseCursor=bEquipmentOpen||bGearPrevCursor;
        if(PC->bShowMouseCursor){
            FInputModeGameAndUI mode;mode.SetHideCursorDuringCapture(false);
            mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
            PC->SetInputMode(mode);
        }else PC->SetInputMode(FInputModeGameOnly());
    }
}

#include "NRLoadout.inl"

FString ANRHUD::NearestMapLabel(FVector2D Geo) const{
    const auto* GM=GetWorld()?GetWorld()->GetAuthGameMode<ANRGameMode>():nullptr;
    if(!GM)return {};
    const double Scale=111195.*FMath::Cos(FMath::DegreesToRadians(Geo.X));
    double Best=FMath::Square(72.);FString Out;
    for(const auto& Entry:GM->MapPlaceNames()){
        if(Entry.Name.IsEmpty()||Entry.bBuilding)continue;
        double Lon=Entry.Geo.Y-Geo.Y;Lon-=360.*std::round(Lon/360.);
        const double D=FMath::Square((Entry.Geo.X-Geo.X)*111195.)+FMath::Square(Lon*Scale);
        if(D<Best){Best=D;Out=Entry.Name.Left(52);}
    }
    Out.ReplaceInline(TEXT("\n"),TEXT(" "));Out.ReplaceInline(TEXT("\r"),TEXT(" "));return Out;
}
bool ANRHUD::SetExploreWaypoint(bool Detour){
    if(!bMapOpen||!bHasMapTarget||!FMath::IsFinite(TargetLat)||!FMath::IsFinite(TargetLon)||FMath::Abs(TargetLat)>85.||FMath::Abs(TargetLon)>180.)return false;
    const FVector2D Selected(TargetLat,TargetLon);
    if(Detour&&(!bHasWaypoint||Selected.Equals(Waypoint,.00003)||(Selected.Equals(OriginalWaypoint,.00003)&&bDetour)))return false;
    if(Detour&&!bDetour){
        bOriginalStore=Arrival.HasStore()&&Arrival.Leg!=FNRShopJourney::ELeg::Depart;
        OriginalWaypoint=bOriginalStore?Arrival.Door:Waypoint;
        OriginalWaypointLabel=bOriginalStore?Arrival.Store:WaypointLabel;
    }
    if(!Detour){OriginalWaypoint=FVector2D::ZeroVector;OriginalWaypointLabel.Empty();bOriginalStore=false;}
    auto Spot=CurrentSpot();
    CancelRoute();Waypoint=Selected;WaypointLabel=Spot.Name;bHasWaypoint=true;bDetour=Detour;
    if(Spot.Source==NRPlaces::ESource::Driveway&&!Spot.Access.IsEmpty()){
        if(const auto* GM=GetWorld()->GetAuthGameMode<ANRGameMode>()){
            for(const auto& V:GM->MappedParkingVisits())if(V.Id==Spot.Access&&V.Path.IsValidIndex(V.StopIndex)&&Spot.At(V.Path[V.StopIndex])){
                UseParkingPath(V);break;
            }
        }
    }
    if(Spot.Source==NRPlaces::ESource::Door)BeginShopGuide(Spot,true);
    Places.Remember(Spot);return true;
}
bool ANRHUD::ResumeExploreWaypoint(){
    if(bMapOpen&&ToggleWalkGoal())return true;
    if(!bMapOpen||(!bDetour&&!bParkingArrived))return false;
    if(Arrival.Leg==FNRShopJourney::ELeg::Inside)return false;
    if(bParkingArrived&&!bParkingExit&&!ActiveParkingVisit.Path.IsEmpty())return BeginParkingExit();
    FinishJourneyLeg();return true;
}
const ANRGameMode::FMapName* ANRHUD::FindVisitSpot() const{
    const auto* GM=GetWorld()?GetWorld()->GetAuthGameMode<ANRGameMode>():nullptr;
    if(!GM)return nullptr;
    const FVector2D Anchor=bHasMapTarget?FVector2D(TargetLat,TargetLon):FVector2D(ViewLat,ViewLon);
    if(!NRReality::ValidLocation(Anchor.X,Anchor.Y))return nullptr;
    const ANRGameMode::FMapName* Pick=nullptr;double Best=1200.;
    for(const auto& Place:GM->MapPlaceNames()){
        if(!Place.bVisit||(bHasWaypoint&&Place.Geo.Equals(Waypoint,.00003))||
            (bDetour&&Place.Geo.Equals(OriginalWaypoint,.00003)))continue;
        const double Dist=NRWorldContext::DistanceMeters(Anchor.X,Anchor.Y,Place.Geo.X,Place.Geo.Y);
        if(Dist<Best||(Pick&&Dist==Best&&Place.Id<Pick->Id)){Best=Dist;Pick=&Place;}
    }
    return Pick;
}
const ANRGameMode::FMappedParkingVisit* ANRHUD::FindParkingVisit() const{
    const auto* GM=GetWorld()?GetWorld()->GetAuthGameMode<ANRGameMode>():nullptr;
    const auto* Pawn=GetOwningPawn();
    if(!GM||!Pawn)return nullptr;
    const auto Here=GM->GeographicPosition(Pawn->GetActorLocation());
    const FVector2D Anchor=bHasMapTarget?FVector2D(TargetLat,TargetLon):Here;
    double Best=TNumericLimits<double>::Max();const ANRGameMode::FMappedParkingVisit* Selected=nullptr;
    const bool Explicit=bHasMapTarget&&Places.Owns(Anchor);
    if(Explicit&&Places.Picked.Source==NRPlaces::ESource::ParkingPin)return nullptr;
    if(Explicit&&Places.Picked.Source==NRPlaces::ESource::Door)return ShopParking(Places.Picked);
    for(const auto& Visit:GM->MappedParkingVisits()){
        if(Explicit&&!Places.Picked.Access.IsEmpty()&&Places.Picked.Access!=Visit.Id)continue;
        if(Visit.Path.Num()<2||!Visit.Path.IsValidIndex(Visit.StopIndex))continue;
        const auto Stop=Visit.Path[Visit.StopIndex];const auto Entry=Visit.Path[0];
        const double From=NRWorldContext::DistanceMeters(Here.X,Here.Y,Entry.X,Entry.Y);
        const double Site=NRWorldContext::DistanceMeters(Anchor.X,Anchor.Y,Stop.X,Stop.Y);
        if(Site>380.||From>1700.)continue;
        const FVector Speed=Pawn->GetVelocity();
        const auto Ahead=Visit.Path[1];
        const FVector2D Direction(Ahead.X-Entry.X,(Ahead.Y-Entry.Y)*FMath::Cos(FMath::DegreesToRadians(Here.X)));
        if(Speed.SizeSquared2D()>FMath::Square(600.)&&FVector2D::DotProduct(FVector2D(Speed).GetSafeNormal(),Direction.GetSafeNormal())<-.15)continue;
        const double Score=Site+From*.45;
        if(Score<Best||(Score==Best&&Selected&&Visit.Id<Selected->Id)){Selected=&Visit;Best=Score;}
    }
    return Selected;
}
bool ANRHUD::StartVisitSpot(){
    if(!bMapOpen)return false;
    if(bHasMapTarget&&Places.Owns(FVector2D(TargetLat,TargetLon))&&Places.Picked.Source==NRPlaces::ESource::Door)
        return SetExploreWaypoint(false);
    if(const auto* Access=FindParkingVisit()){
        const auto Selected=*Access;
        const auto Stop=Selected.Path[Selected.StopIndex];
        const auto Prior=FVector2D(TargetLat,TargetLon);const bool HadTarget=bHasMapTarget;
        TargetLat=Stop.X;TargetLon=Stop.Y;bHasMapTarget=true;
        if(!SetExploreWaypoint(bHasWaypoint)){
            TargetLat=Prior.X;TargetLon=Prior.Y;bHasMapTarget=HadTarget;return false;
        }
        if(ActiveParkingVisit.Path.IsEmpty())UseParkingPath(Selected);
        Places.Remember(NRPlaces::FSpot{Stop,Selected.Name,TEXT("駐車場"),Selected.Id,NRPlaces::ESource::Driveway,0.});
        return true;
    }
    if(const auto* Spot=FindVisitSpot()){
        TargetLat=Spot->Geo.X;TargetLon=Spot->Geo.Y;bHasMapTarget=true;bParkingPinOnly=true;
    }
    return false;
}
#if !UE_BUILD_SHIPPING
bool ANRHUD::BeginVisitChainQA(const ANRGameMode::FMappedParkingVisit& Visit,FVector2D Main){
    bMapOpen=true;bHasMapTarget=true;TargetLat=Main.X;TargetLon=Main.Y;
    if(!SetExploreWaypoint(false)){bMapOpen=false;return false;}
    const auto Stop=Visit.Path[Visit.StopIndex];TargetLat=Stop.X;TargetLon=Stop.Y;
    if(!SetExploreWaypoint(true)){bMapOpen=false;return false;}
    ActiveParkingVisit=Visit;WaypointLabel=Visit.Name;RoutePoints.Reset();
    for(int32 I=0;I<=Visit.StopIndex;++I)RoutePoints.Add(Visit.Path[I]);
    bMapOpen=false;return true;
}
bool ANRHUD::VisitChainResumeQA(){
    bMapOpen=true;const bool OK=ResumeExploreWaypoint();bMapOpen=false;
    return OK&&bParkingExit&&bDetour;
}
void ANRHUD::ParkingDriveQA(ANRGameMode* GM,APawn* Pawn){
    if(!GM||!Pawn||!FApp::IsUnattended()||!FParse::Param(FCommandLine::Get(),TEXT("NRDriveParkQA"))||
       FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_SAVE_DIR")).IsEmpty()||bParkingQAFinal)return;
    if(ActiveParkingVisit.Path.IsEmpty()&&!GM->MappedParkingVisits().IsEmpty()){
        const auto Here=GM->GeographicPosition(Pawn->GetActorLocation());
        const auto& TestSite=GM->MappedParkingVisits()[0];const auto Goal=TestSite.Path[TestSite.StopIndex];
        bMapOpen=true;bHasMapTarget=true;TargetLat=Here.X;TargetLon=Here.Y-.003;SetExploreWaypoint(false);
        TargetLat=Goal.X;TargetLon=Goal.Y;
        const bool Selected=StartVisitSpot();bMapOpen=false;
        UE_LOG(LogTemp,Display,TEXT("NightRelay parking QA visit selected %d target %.8f %.8f"),Selected,Goal.X,Goal.Y);
    }
    if(bParkingArrived){
        bParkingQAFinal=true;const auto Prior=OriginalWaypoint;const FVector Before=Pawn->GetActorLocation();
        bMapOpen=true;const bool Exit=ResumeExploreWaypoint();bMapOpen=false;
        UE_LOG(LogTemp,Display,TEXT("NightRelay parking QA stop and exit | exit %d original held %d no warp %d exit points %d"),
            Exit&&bParkingExit,bDetour&&Prior.Equals(OriginalWaypoint),FVector::DistSquared(Before,Pawn->GetActorLocation())<1.,RoutePoints.Num());
        FScreenshotRequest::RequestScreenshot(FPaths::Combine(FPaths::ProjectSavedDir(),TEXT("NightRelay-Parking-Exit.png")),false,false,false);
    }
}
#endif
bool ANRHUD::BeginParkingExit(){
    if(!bParkingArrived||bParkingExit||ActiveParkingVisit.StopIndex<1||
       ActiveParkingVisit.Path.Num()<ActiveParkingVisit.StopIndex+2||ActiveParkingVisit.Grades.Num()!=ActiveParkingVisit.Path.Num())return false;
    if(Arrival.HasStore())Arrival.Change(FNRShopJourney::ELeg::Depart);
    bParkingExit=true;bDriveToEntry=false;AwayFromRouteSince=0.;ClearRouteJob();RoutePoints.Reset();DriveBook.Reset();ApproachCut=0;
    for(int32 I=ActiveParkingVisit.StopIndex;I<ActiveParkingVisit.Path.Num();++I)RoutePoints.Add(ActiveParkingVisit.Path[I]);
    Waypoint=RoutePoints.Last();WaypointLabel=ActiveParkingVisit.Name;
    return true;
}
void ANRHUD::TickParkingVisit(ANRGameMode* GM,APawn* Pawn){
    if(ActiveParkingVisit.Path.IsEmpty()||!GM||!Pawn)return;
    const auto Here=GM->GeographicPosition(Pawn->GetActorLocation());
    if(bParkingArrived&&!bParkingExit){
        if(Cast<ANRCharacter>(Pawn)&&MappedParkedVehicle.IsValid()&&
           FVector::DistSquared2D(Pawn->GetActorLocation(),MappedParkedVehicle->GetActorLocation())<FMath::Square(4200.)){
            if(!bParkingFootOrigin){ParkingFootOrigin=Pawn->GetActorLocation();bParkingFootOrigin=true;}
            if(FVector::DistSquared2D(ParkingFootOrigin,Pawn->GetActorLocation())>FMath::Square(85.))bParkingWalkConfirmed=true;
        }else if(Pawn==MappedParkedVehicle.Get()&&bParkingWalkConfirmed&&BeginParkingExit()){
            UE_LOG(LogTemp,Display,TEXT("NightRelay parking auto exit | same parked car after walking"));
        }
    }
    if(bParkingExit){
        const auto Goal=ActiveParkingVisit.Path.Last();
        if(NRWorldContext::DistanceMeters(Here.X,Here.Y,Goal.X,Goal.Y)<17.){
            const auto Ahead=Goal-ActiveParkingVisit.Path[ActiveParkingVisit.Path.Num()-2];
            const FVector2D Dir(Ahead.X,Ahead.Y*FMath::Cos(FMath::DegreesToRadians(Here.X)));
            if(FVector2D::DotProduct(FVector2D(Pawn->GetVelocity()).GetSafeNormal(),Dir.GetSafeNormal())>.6&&
               GM->ParkingRejoinOnLayer(Pawn->GetActorLocation(),Dir.GetSafeNormal(),ActiveParkingVisit.Grades.Last())){
                FinishJourneyLeg();
            }
        }
        return;
    }
    if(!bParkingArrived&&Cast<ANRPlayerRoadPawn>(Pawn)&&Pawn->GetVelocity().SizeSquared2D()<FMath::Square(100.)){
        const auto Stop=ActiveParkingVisit.Path[ActiveParkingVisit.StopIndex];FVector Ground;
        const bool AtPaintedSpace=BayGuide.AtStop&&BayGuide.Settled(FPlatformTime::Seconds());
        const bool AtMappedStop=!BayGuide.NearMarkedStop&&NRWorldContext::DistanceMeters(Here.X,Here.Y,Stop.X,Stop.Y)<9.;
        if((AtPaintedSpace||AtMappedStop)&&GM->ParkingVisitGround(Stop,Ground)&&
            FMath::Abs(Pawn->GetActorLocation().Z-Ground.Z)<245.){
            bParkingArrived=true;bDriveToEntry=false;ApproachVehicle=Pawn;AwayFromRouteSince=0.;ClearRouteJob();MappedParkedVehicle=Pawn;RoutePoints.Reset();DriveBook.Reset();ApproachCut=0;
            UE_LOG(LogTemp,Display,TEXT("NightRelay mapped parking arrived | %s | %.8f %.8f"),*ActiveParkingVisit.Id,Here.X,Here.Y);
        }
    }
}
void ANRHUD::SetWaypoint(){if(SetExploreWaypoint(false))ToggleMap();}
void ANRHUD::ToggleScenicView(){
    if(bScenicView){bScenicView=false;return;}
    auto* P=GetOwningPawn();
    if(!bMapOpen&&!bEquipmentOpen&&!Race.running&&P&&P->GetVelocity().SizeSquared2D()<FMath::Square(120.)){
        bScenicView=true;
        if(auto* PC=GetOwningPlayerController())PC->ClientMessage(TEXT("景観モード: P で表示を戻します"));
    }
}
void ANRHUD::CheckDiscoveryQA(ANRGameMode* GM,APawn* Pawn){
#if !UE_BUILD_SHIPPING
    if(bDiscoveryQADone||!GM||!Pawn||!GM->HasTerrain()||!FApp::IsUnattended()||
       !FParse::Param(FCommandLine::Get(),TEXT("NRDiscoveryQA"))||
       FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_WORLD_DIR")).IsEmpty()||
       FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_SAVE_DIR")).IsEmpty())return;
    const bool NamedTest=FParse::Param(FCommandLine::Get(),TEXT("NRNamedVisitQA"));
    if(NamedTest&&GM->MapPlaceNames().IsEmpty())return;
    bDiscoveryQADone=true;
    const FVector Before=Pawn->GetActorLocation();
    const FVector2D Geo=GM->GeographicPosition(Before);
    const double Far=Geo.Y>.0?Geo.Y-.006:Geo.Y+.006,Visit=Geo.Y>.0?Geo.Y-.003:Geo.Y+.003;
    bMapOpen=true;bHasMapTarget=true;TargetLat=Geo.X;TargetLon=Far;
    int32 FW=0,FH=0;
    if(auto* PC=GetOwningPlayerController())PC->GetViewportSize(FW,FH);
    if(FW<1||FH<1){bMapOpen=false;bDiscoveryQADone=false;return;}
    const bool Main=MapBar(FW*.28f,FH-7,FW,FH)&&!bMapOpen&&bHasWaypoint&&Waypoint.Y==Far;
    bMapOpen=true;TargetLon=Visit;
    const bool VisitOK=MapBar(FW*.48f,FH-7,FW,FH)&&!bMapOpen&&bDetour&&Waypoint.Y==Visit&&OriginalWaypoint.Y==Far;
    bMapOpen=true;
    const bool ReturnOK=MapBar(FW*.69f,FH-7,FW,FH)&&!bMapOpen&&!bDetour&&Waypoint.Y==Far;
    bool NamedOK=false,NamedReturn=false;FString Name;
    if(NamedTest){
        bMapOpen=true;TargetLat=Geo.X;TargetLon=Geo.Y;const auto* Spot=FindParkingVisit();
        if(Spot){Name=Spot->Name;const auto Actual=Spot->Path[Spot->StopIndex];
            NamedOK=MapBar(FW*.85f,FH-(136-39)*NRDash::Layout(FW,FH).s,FW,FH)&&!bMapOpen&&bDetour&&Waypoint.Equals(Actual,1.e-8)&&WaypointLabel==Name.Left(52);
            bMapOpen=true;
            NamedReturn=MapBar(FW*.69f,FH-7,FW,FH)&&!bDetour&&Waypoint.Y==Far;
        }
        UE_LOG(LogTemp,Display,TEXT("NightRelay named visit QA | mapped %d detour %d resume %d unchanged pawn %d | %s"),
            !Name.IsEmpty(),NamedOK,NamedReturn,FVector::DistSquared(Before,Pawn->GetActorLocation())<1.,*Name);
    }
    bMapOpen=false;
    ToggleScenicView();const bool Scenic=bScenicView;
    ToggleScenicView();const bool NoWarp=FVector::DistSquared(Before,Pawn->GetActorLocation())<1.;
    UE_LOG(LogTemp,Display,TEXT("NightRelay discovery QA | main %d detour %d resume %d scenic %d no-warp %d | %.7f %.7f"),Main,VisitOK,ReturnOK,Scenic,NoWarp,Geo.X,Geo.Y);
    if(FParse::Param(FCommandLine::Get(),TEXT("NRDiscoveryMapShot"))){
        bMapOpen=true;TargetLon=Visit;
        SetExploreWaypoint(true);
    }else if(FParse::Param(FCommandLine::Get(),TEXT("NRDiscoveryScenicShot"))){
        ToggleScenicView();
        FScreenshotRequest::RequestScreenshot(FPaths::Combine(FPaths::ProjectSavedDir(),TEXT("NightRelay-Discovery-Scenic.png")),false,false,false);
    }
#endif
}
void ANRHUD::ZoomMap(float Amount){if(!bMapOpen||FMath::IsNearlyZero(Amount))return;auto* PC=GetOwningPlayerController();float X=0,Y=0;if(PC&&PC->GetMousePosition(X,Y)){ZoomScreen=FVector2D(X,Y);bZoomAnchor=ScreenGeo(ZoomScreen,ZoomGeo);}DesiredZoom=FMath::Clamp(DesiredZoom+Amount,0.,16.);}
void ANRHUD::EndPlay(const EEndPlayReason::Type Reason){NRSlateHUD::Detach(this);CloseSession();CancelRoute();StopAtlas();Super::EndPlay(Reason);}
namespace {
bool ReadTemporalGroundAtlas(const FString& Folder,const FString& Tile,FString& Digest,FString& Credit){
    const FString Receipt=FPaths::Combine(Folder,TEXT("temporal-photo.commit.json"));
    const int64 Size=IFileManager::Get().FileSize(*Receipt);
    FString Text,Key,Meaning;TSharedPtr<FJsonObject> O;double Schema=0.;
    return Size>0&&Size<=4096&&FFileHelper::LoadFileToString(Text,*Receipt)&&
      FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),O)&&O.IsValid()&&
      O->TryGetNumberField(TEXT("schema"),Schema)&&Schema==1.&&O->TryGetStringField(TEXT("tile"),Key)&&Key==Tile&&
      O->TryGetStringField(TEXT("operation"),Meaning)&&Meaning==TEXT("temporal-georeferenced-ground-only-v1")&&
      O->TryGetStringField(TEXT("sha256"),Digest)&&PhotoHex(Digest)&&O->TryGetStringField(TEXT("credit"),Credit)&&
      !Credit.IsEmpty()&&Credit.Len()<=490&&!Credit.Contains(TEXT("\n"))&&!Credit.Contains(TEXT("\r"));
}
void AtlasTri(TArray<FCanvasUVTri>& A,const FVector2D& P,const FVector2D& Q,const FVector2D& R,const FVector2D& U,const FVector2D& V,const FVector2D& W){FCanvasUVTri T;T.V0_Pos=P;T.V1_Pos=Q;T.V2_Pos=R;T.V0_UV=U;T.V1_UV=V;T.V2_UV=W;T.V0_Color=T.V1_Color=T.V2_Color=FLinearColor::White;A.Add(T);}
void DrawAtlasTriangles(UCanvas* C,UTexture2D* Tex,TArray<FCanvasUVTri>& Tris){if(Tex&&Tris.Num()&&Tex->GetResource()){FCanvasTriangleItem Item(Tris,Tex->GetResource());Item.BlendMode=SE_BLEND_Translucent;C->DrawItem(Item);}}
int32 AtlasZ(double Zoom){return FMath::Clamp(FMath::RoundToInt(Zoom)+2,0,18);}
}
#include "NRMapStream.inl"
#include "NRMapDirectory.inl"
#include "NRParkingGuide.inl"
void ANRHUD::DrawGlobe(){
    Places.Hits.Reset();
    if(!Canvas)return;
    const double MapTime=FPlatformTime::Seconds();
    if(bMapWaitingForFix){
        if(bDragging||bPinch||bZoomAnchor||MapTime>MapFixDeadline)bMapWaitingForFix=false;
        else{
            const bool First=!bMapRemember;
            CenterOnMapPlayer();
            if(!bMapWaitingForFix){
                if(First)Zoom=DesiredZoom=12.;
                if(!bMapUserPin){TargetLat=ViewLat;TargetLon=ViewLon;bHasMapTarget=true;}
            }
        }
    }
    const double MapDelta=AtlasStream?FMath::Clamp(MapTime-AtlasStream->LastFrame,.001,.080):1./60.;
    Zoom=FMath::Lerp(Zoom,DesiredZoom,1.-FMath::Exp(-(bPinch?36.:25.)*MapDelta));
    if(FMath::Abs(Zoom-DesiredZoom)<.002)Zoom=DesiredZoom;
    if(bZoomAnchor){AnchorScreen(ZoomScreen,ZoomGeo);if(FMath::Abs(Zoom-DesiredZoom)<.0001)bZoomAnchor=false;}UpdateAtlas();AtlasStream->LastFrame=MapTime;
    const float W=Canvas->ClipX,H=Canvas->ClipY,CX=W*.5f,CY=H*.48f;const double R=NRMapProjection::radius(FMath::Min(W*.36,H*.38),Zoom);
    DrawRect(FLinearColor(.90f,.94f,.98f,1.f),0,0,W,H);
    DrawAtlasLayers(W,H,CX,CY,R);
#if !UE_BUILD_SHIPPING
    if(bDiscoveryQADone&&FParse::Param(FCommandLine::Get(),TEXT("NRDiscoveryMapShot"))){
        static int32 CaptureFrames=0;static double ReadyAt=0.;
        if(ReadyAt==0.)ReadyAt=MapTime+2.5;
        if(++CaptureFrames>=4&&ReadyAt>0.&&MapTime>=ReadyAt){
            ReadyAt=-1.;
            FScreenshotRequest::RequestScreenshot(FPaths::Combine(FPaths::ProjectSavedDir(),TEXT("NightRelay-Discovery-Map.png")),true,false);
        }
    }
#endif
    const NRDash::Paint atlas(*this,Canvas);
    auto& Stream=*AtlasStream;
    const NRAtlas::FView Frame(ViewLat,ViewLon,FMath::Sqrt(FMath::Square(W*.51)+FMath::Square(H*.53))/R);
    const bool Moving=bDragging||bPinch||FMath::Abs(Zoom-DesiredZoom)>.055;
    // Project the same road geometry as the radar. It remains usable during tile loads.
    if((bGlobeRoads||bGlobeTransit)&&Zoom>=10.5)if(auto* game=GetWorld()->GetAuthGameMode<ANRGameMode>()){
        const double Scale=R/6371000.;
        const double Extent=FMath::Clamp(W*.73*100./Scale,18000.,185000.);
        FVector LocalCentre;
        const bool Ground=game->LocalPosition({ViewLat,ViewLon},LocalCentre);
        const bool Shifted=Ground&&FVector::DistSquared2D(LocalCentre,GlobeRoadOrigin)>FMath::Square(Extent*.21);
        if((MapTime>=GlobeRoadNext||Shifted||Extent>GlobeRoadRadius*1.26||Extent<GlobeRoadRadius*.57)&&
           MapTime>=Stream.EarliestRoadProbe){
            Stream.EarliestRoadProbe=MapTime+.054;
            GlobeRoadRadius=Extent;
            GlobeRoadCache.Reset();Stream.RoadUnit.Reset();
            if(Ground){
                GlobeRoadOrigin=LocalCentre;
                game->MiniRoads(GlobeRoadOrigin,Extent,GlobeRoadCache);
                Stream.RoadUnit.Reserve(GlobeRoadCache.Num()*2);
                auto End=[&](double East,double South){
                    const auto LL=game->GeographicPosition(GlobeRoadOrigin+FVector(-South,East,0.));
                    Stream.RoadUnit.Add(NRAtlas::FView::Unit(LL.X,LL.Y));
                };
                for(const auto& Stroke:GlobeRoadCache){
                    const auto& L=Stroke.Line;End(L.X,L.Y);End(L.Z,L.W);
                }
            }
            GlobeRoadNext=MapTime+(GlobeRoadCache.IsEmpty()?.09:Moving?.22:.59);
        }
        for(int32 I=0;I+1<Stream.RoadUnit.Num()&&GlobeRoadCache.IsValidIndex(I/2);I+=2){
            const auto& Road=GlobeRoadCache[I/2];
            if(!bGlobeRoads||Road.Rail||(Road.Pedestrian&&Zoom<14.1))continue;
            const auto A=Frame.Project(Stream.RoadUnit[I]),B=Frame.Project(Stream.RoadUnit[I+1]);
            const double X=CX+R*A.X,Y=CY-R*A.Y,U=CX+R*B.X,V=CY-R*B.Y;
            if(A.Z<=0||B.Z<=0||FMath::Max(X,U)<0.||FMath::Min(X,U)>W||FMath::Max(Y,V)<0.||FMath::Min(Y,V)>H)continue;
            const float Size=FMath::Clamp(float(Scale*Road.Width*.61),float(atlas.s)*(Road.Express?1.83f:1.03f),7.8f*atlas.s);
            const auto Tint=Road.Pedestrian?FLinearColor(.6f,.77f,.7f,.65f):
                Road.Bridge()?FLinearColor(.89f,.92f,.94f,.91f):
                Road.Express?FLinearColor(.90f,.70f,.37f,.83f):FLinearColor(.58f,.66f,.7f,.76f);
            if(Road.Dam){
                DrawLine(X,Y,U,V,FLinearColor(.06f,.15f,.24f,.97f),Size+3.5f*atlas.s);
                DrawLine(X,Y,U,V,FLinearColor(.76f,.88f,.95f,.97f),Size+1.4f*atlas.s);
            }else if(Road.Tunnel()){
                const double DX=U-X,DY=V-Y,Len=FMath::Sqrt(DX*DX+DY*DY);
                if(Len<.01)continue;
                DrawLine(X,Y,U,V,FLinearColor(.025f,.012f,.06f,.90f),Size+1.3f*atlas.s);
                const double Step=FMath::Max(8.*atlas.s,Len/52.);
                for(double D0=0.;D0<Len;D0+=Step){
                    const auto D1=FMath::Min(D0+.56*Step,Len);
                    DrawLine(X+DX*D0/Len,Y+DY*D0/Len,X+DX*D1/Len,Y+DY*D1/Len,
                        FLinearColor(.70f,.66f,.82f,.84f),Size);
                }
            }else{
                if(Road.Bridge()||Road.Express||(!Moving&&Zoom>=13.))
                    DrawLine(X,Y,U,V,FLinearColor(.018f,.033f,.054f,.73f),Size+(Road.Bridge()?3.15f:1.38f)*atlas.s);
                DrawLine(X,Y,U,V,Tint,Size);
            }
        }
    }
    if(bGlobeTransit&&Zoom>=10.5){
        for(int32 I=0;I+1<Stream.RoadUnit.Num()&&GlobeRoadCache.IsValidIndex(I/2);I+=2){
            if(!GlobeRoadCache[I/2].Rail)continue;
            const auto A=Frame.Project(Stream.RoadUnit[I]),B=Frame.Project(Stream.RoadUnit[I+1]);
            const double X=CX+R*A.X,Y=CY-R*A.Y,U=CX+R*B.X,V=CY-R*B.Y;
            if(A.Z<=0||B.Z<=0||FMath::Max(X,U)<0.||FMath::Min(X,U)>W||FMath::Max(Y,V)<0.||FMath::Min(Y,V)>H)continue;
            DrawLine(X,Y,U,V,NRDash::Ink,3.65f*atlas.s);
            DrawLine(X,Y,U,V,FLinearColor(.97f,.48f,.31f,.96f),1.68f*atlas.s);
        }
    }
    TArray<NRMapProjection::LabelRect> TransitRects;
    #include "NRMapFeatures.inl"
    const FLinearColor routeColor=Race.running||Race.finished?NRDash::Rose:Arrival.Returning()?NRDash::Lilac:NRDash::Aqua;
    if(RoutePoints.Num()>1){
        auto A=Frame.Project(RoutePoints[0]);
        for(int32 I=1;I<RoutePoints.Num();++I){
            const auto B=Frame.Project(RoutePoints[I]);
            const double X=CX+R*A.X,Y=CY-R*A.Y,U=CX+R*B.X,V=CY-R*B.Y;
            const bool Draw=A.Z>0&&B.Z>0&&FMath::Max(X,U)>=0.&&FMath::Min(X,U)<=W&&FMath::Max(Y,V)>=0.&&FMath::Min(Y,V)<=H;
            if(Draw){
                const bool Past=!Race.running&&!Race.finished&&((DriveBook.HasPath(ApproachCut)&&
                    ApproachCut<=RoutePoints.Num()&&I<DriveBook.Edge)||(Arrival.Pedestrian()&&I<Arrival.Edge));
                DrawLine(X,Y,U,V,NRDash::Black,(Past?4.f:6.f)*atlas.s);
                DrawLine(X,Y,U,V,Past?FLinearColor(.29f,.52f,.55f,.83f):routeColor,(Past?2.f:3.5f)*atlas.s);
            }
            A=B;
        }
    }
    auto Mark=[&](double lat,double lon,FLinearColor color){
        const FVector p=GlobePoint(lat,lon,ViewLat,ViewLon);
        const float x=float((CX+R*p.X)/atlas.s),y=float((CY-R*p.Y)/atlas.s);
        if(p.Z<0||x<0||x>atlas.w||y<0||y>atlas.h)return;
        if(color==NRDash::Gold){
            for(float side:{-1.f,1.f}){
                atlas.line(x+side*7,y,x+side*14,y,NRDash::Black,4);
                atlas.line(x,y+side*7,x,y+side*14,NRDash::Black,4);
                atlas.line(x+side*7,y,x+side*14,y,color,2);
                atlas.line(x,y+side*7,x,y+side*14,color,2);
            }
        }else{
            atlas.disk(x,y,7,NRDash::Black);
            atlas.disk(x,y,5,color);
        }
    };
    if(Arrival.HasStore()&&bHasWaypoint){
        Mark(Arrival.Door.X,Arrival.Door.Y,NRDash::Aqua);
        if(MappedParkedVehicle.IsValid())if(const auto* GM=GetWorld()->GetAuthGameMode<ANRGameMode>()){
            const auto CarAt=GM->GeographicPosition(MappedParkedVehicle->GetActorLocation());
            Mark(CarAt.X,CarAt.Y,NRDash::Lilac);
        }
    }
    if(bHasWaypoint)Mark(Waypoint.X,Waypoint.Y,routeColor);
    if(bDetour)Mark(OriginalWaypoint.X,OriginalWaypoint.Y,NRDash::Gold);
    const float uiScale=float(NRDash::Layout(W,H).s);
    if(bGlobeTransit&&Zoom>=8.)if(auto* TransitGM=GetWorld()->GetAuthGameMode<ANRGameMode>()){
        const auto& T=TransitGM->Transit();
        int32 Shown=0,Names=0;
        for(const auto& M:T.Markers){
            if(Shown>=128)break;
            if(!Frame.MaySee(M.Geo))continue;
            const FVector P=Frame.Project(M.Geo);
            const double X=(CX+R*P.X)/uiScale,Y=(CY-R*P.Y)/uiScale;
            if(P.Z<0||X<6||X>atlas.w-6||Y<83||Y>atlas.h-142||(X>atlas.w-82&&Y<437))continue;
            const NRMapProjection::LabelRect Dot{X-6,Y-6,X+6,Y+6};
            if(TransitRects.ContainsByPredicate([&](const auto& Prior){return NRMapProjection::overlaps(Dot,Prior);}))continue;
            const auto Color=M.Mode==TEXT("airport")?NRDash::Lilac:M.Mode==TEXT("rail")?NRDash::Gold:M.Mode==TEXT("stop")?NRDash::White:NRDash::Aqua;
            atlas.disk(X,Y,5,NRDash::Ink);atlas.box(X-2.5,Y-2.5,5,5,Color);++Shown;
            TransitRects.Add(Dot);
            Places.Touch(X-8.,Y-8.,X+8.,Y+8.,M.Geo,M.Name,NRPlaces::ESource::Transit);
            if(bGlobeLabels&&Zoom>=13.&&Names<(Moving?6:16)&&!M.Name.IsEmpty()){
                const double Span=FMath::Clamp(12.*M.Name.Len()+12.,54.,150.);
                const NRMapProjection::LabelRect Box{X+7.,Y-10.,X+7.+Span,Y+10.};
                if(Box.x1<atlas.w-(Y<437.?85.:6.)&&!TransitRects.ContainsByPredicate([&](const auto& Prior){return NRMapProjection::overlaps(Box,Prior);})){
                    atlas.tag(Box.x0,Box.y0,Span,20,NRDash::Ink);
                    atlas.label(M.Name,Box.x0+5.,Y,12.,Color,0.,Span-10.,false);
                    TransitRects.Add(Box);++Names;
                    Places.Touch(Box.x0,Box.y0,Box.x1,Box.y1,M.Geo,M.Name,NRPlaces::ESource::Transit);
                }
            }
        }
        if(Shown){
            atlas.tag(22,62,420,22,NRDash::Ink);
            atlas.label(TEXT("公共交通  /  時刻表と停留所に基づく推定位置"),32,73,12,NRDash::White);
        }
    }
// Keep credits and input hints separate from the destination readout.
    using namespace NRDash;
    const Paint D(*this,Canvas);
    const float width=D.w;
    const float footer=D.h-float(NRMapProjection::MapFooter);
    const bool walking=Cast<ANRCharacter>(GetOwningPawn())!=nullptr;
    FString status,positionText=TEXT("現在地を取得中");
    bool bFixed=false,bFacing=false;
    FVector2D Geographic(0.,0.),Front(0.,0.);
    if(auto* GM=GetWorld()->GetAuthGameMode<ANRGameMode>()){
        auto* PC=GetOwningPlayerController();
        bFixed=PC&&GM->TryMapPlayerLocation(PC->GetPawn(),Geographic,Front,bFacing);
        status=GM->MapStatus();
    }
    if(bHasMapTarget)Mark(TargetLat,TargetLon,Gold);
    if(bFixed){
        using namespace NRMapProjection;
        const auto Marker=playerMarker({Geographic.X,Geographic.Y},{Front.X,Front.Y},bFacing,{ViewLat,ViewLon},R/D.s,D.w,D.h);
        const TCHAR* Visibility=Marker.kind==PlayerMarkerKind::Behind?TEXT("   /   地球の反対側"):
           Marker.kind==PlayerMarkerKind::Offscreen?TEXT("   /   画面外"):TEXT("");
        positionText=FString::Printf(TEXT("現在地    %.5f, %.5f%s"),Geographic.X,Geographic.Y,Visibility);
        if(Marker.kind==PlayerMarkerKind::Position){
            D.disk(float(Marker.x),float(Marker.y),12,Tone(.04f,.10f,.18f,1.f));
            D.disk(float(Marker.x),float(Marker.y),9,Tone(.14f,.46f,.80f,1.f));
            if(!Marker.hasDirection)D.disk(float(Marker.x),float(Marker.y),3,White);
        }
        if(Marker.hasDirection){
            NRMapDirection(D,{Marker.x,Marker.y},{Marker.dx,Marker.dy},Marker.kind==PlayerMarkerKind::Offscreen);
        }
    }
    bool MapPlaceCredit=Places.Open&&(Places.Tab==NRPlaces::ETab::Places||Places.Tab==NRPlaces::ETab::Parking||Places.Tab==NRPlaces::ETab::Shops),MapBuildingCredit=false;
    TransitRects.Add({19.,89.,413.,Places.Open?553.:139.});
    TransitRects.Add({width-84.,70.,width-15.,437.});
    if(bGlobeLabels&&Zoom>=11.)if(auto* GM=GetWorld()->GetAuthGameMode<ANRGameMode>()){
        using namespace NRMapProjection;
        struct FProjectedName{const ANRGameMode::FMapName* Item=nullptr;double X=0.,Y=0.,Distance=0.;};
        TArray<FProjectedName,TInlineAllocator<144>> Candidates;
        // Shortlist locally before text shaping. Dense shops at one station
        // cannot monopolise the frame or hide labels on the opposite side.
        const int32 Across=Moving?9:14,Down=Moving?6:10;
        const double RowTop=MapHeader+25.,RowSpan=FMath::Max(1.,footer-RowTop);
        TArray<FIntPoint,TInlineAllocator<144>> LabelBins;
        LabelBins.Init(FIntPoint(INDEX_NONE,INDEX_NONE),Across*Down);
        auto Project=[&](const FVector2D& Geo,FVector2D& Out){
            if(!Frame.MaySee(Geo))return false;
            const auto P=Frame.Project(Geo);
            Out={(CX+R*P.X)/D.s,(CY-R*P.Y)/D.s};
            return P.Z>1.e-9&&Out.X>=5.&&Out.X<=width-5.&&Out.Y>=MapHeader+25.&&Out.Y<=footer-6.;
        };
        const bool Buildings=Zoom>=13.;
        Stream.Names.Sync(GM,Buildings);
        Stream.Names.Select(Frame,Buildings,[&](const ANRGameMode::FMapName& Item,const FVector& Projected){
            const double X=(CX+R*Projected.X)/D.s,Y=(CY-R*Projected.Y)/D.s;
            if(Projected.Z<=1.e-9||X<5.||X>width-5.||Y<MapHeader+25.||Y>footer-6.)return;
            if(NRPlaces::FPanel::Hit(X,Y,Places.Open)>=0)return;
            const int32 Col=FMath::Clamp(int32(X*Across/FMath::Max(1.,double(width))),0,Across-1);
            const int32 Row=FMath::Clamp(int32((Y-RowTop)*Down/RowSpan),0,Down-1);
            auto& Bin=LabelBins[Row*Across+Col];
            const double Dist=FMath::Square(X-width*.5)+FMath::Square(Y-D.h*.48);
            int32& Slot=Item.bBuilding?Bin.Y:Bin.X;
            if(Slot==INDEX_NONE)Slot=Candidates.Add({&Item,X,Y,Dist});
            else{
                auto& Existing=Candidates[Slot];
                if(Dist<Existing.Distance||(Dist==Existing.Distance&&Item.Id.Compare(Existing.Item->Id)<0))
                    Existing=FProjectedName{&Item,X,Y,Dist};
            }
        });
        Candidates.Sort([](const auto& A,const auto& B){
            if(A.Item->bBuilding!=B.Item->bBuilding)return !A.Item->bBuilding;
            if(A.Distance!=B.Distance)return A.Distance<B.Distance;
            return A.Item->Id.Compare(B.Item->Id)<0;
        });
        TArray<LabelRect> Taken=MoveTemp(TransitRects);
        Taken.Add({width-83.,67.,width,337.});
        auto Reserve=[&](const FVector2D& Geo,double Size){
            FVector2D At;if(Project(Geo,At))Taken.Add({At.X-Size,At.Y-Size,At.X+Size,At.Y+Size});
        };
        if(bFixed)Reserve(Geographic,21.);
        if(bHasMapTarget)Reserve({TargetLat,TargetLon},16.);
        if(bHasWaypoint)Reserve(Waypoint,12.);
        if(Stream.TextWidth.Num()>720)Stream.TextWidth.Reset();
        TSet<FString> Ids;
        struct FDrawnName {FString Caption;double X,Y;};
        TArray<FDrawnName> Drawn;
        int32 NewWidths=0;
        for(const auto& P:Candidates){
            if(Drawn.Num()>=(Moving?10:24))break;const auto& Item=*P.Item;
            if(Ids.Contains(Item.Id))continue;
            const FString& Caption=Item.Name;bool NearbyDuplicate=false;
            for(const auto& Prior:Drawn)if(Prior.Caption==Caption&&FMath::Square(P.X-Prior.X)+FMath::Square(P.Y-Prior.Y)<FMath::Square(64.)){NearbyDuplicate=true;break;}
            if(NearbyDuplicate)continue;
            double TextWidth=Stream.TextWidth.FindRef(Caption);
            if(TextWidth<=0.){
                if(NewWidths>=(Moving?12:45))continue;
                ++NewWidths;
                const float Measured=D.measureWidth(Caption,13.f,false);
                if(Measured<=0.f)continue;
                TextWidth=FMath::Clamp(double(Measured),8.,220.);
                Stream.TextWidth.Add(Caption,TextWidth);
            }
            // Try both sides of the same source location; do not move markers.
            LabelRect Box;bool Placed=false;
            for(bool Left:{false,true})if(mapLabelBox(P.X,P.Y,TextWidth,width,D.h,Left,Box)&&
                !Taken.ContainsByPredicate([&](const auto& Existing){return overlaps(Box,Existing);})){
                Placed=true;break;}
            const LabelRect Dot{P.X-4.,P.Y-4.,P.X+4.,P.Y+4.};
            if(!Placed||Taken.ContainsByPredicate([&](const auto& Existing){return overlaps(Dot,Existing);}))continue;
            Taken.Add(Box);Taken.Add(Dot);Ids.Add(Item.Id);Drawn.Add({Caption,P.X,P.Y});
            const auto Color=Item.bBuilding?White:Aqua;
            D.tag(float(Box.x0),float(Box.y0),float(Box.x1-Box.x0),float(Box.y1-Box.y0),Ink);
            D.disk(float(P.X),float(P.Y),3.5f,Black);D.disk(float(P.X),float(P.Y),2.f,Color);
            D.label(Caption,float(Box.x0+3.),float(P.Y),13.f,Color,0,float(TextWidth),false);
            const auto Kind=Item.bBuilding?NRPlaces::ESource::Building:Item.bParking?NRPlaces::ESource::ParkingPin:NRPlaces::ESource::Place;
            Places.Touch(Box.x0,Box.y0,Box.x1,Box.y1,Item.Geo,Caption,Kind);
            Places.Touch(P.X-6.,P.Y-6.,P.X+6.,P.Y+6.,Item.Geo,Caption,Kind);
            if(Item.bBuilding)MapBuildingCredit=true;else MapPlaceCredit=true;
        }
    }
    if(auto* WorldMode=GetWorld()->GetAuthGameMode<ANRGameMode>()){
        FVector2D Door,SignalGeo;FString SignalName;
        auto PersonalPin=[&](const FVector2D& Geo,bool Home){
            const auto P=GlobePoint(Geo.X,Geo.Y,ViewLat,ViewLon);
            const float X=(CX+R*P.X)/D.s,Y=(CY-R*P.Y)/D.s;
            if(P.Z<=0.||X<16||X>width-16||Y<85||Y>footer-8)return;
            const auto Color=Home?Lilac:Gold;
            const FString What=Home?FString(TEXT("マイホーム")):SignalName;
            Places.Touch(X-14.,Y-28.,X+14.,Y+2.,Geo,What,NRPlaces::ESource::Local);
            D.disk(X,Y-14,12,Ink);
            D.poly({{X-6,Y-9},{X+6,Y-9},{X,Y+1}},Color);
            D.disk(X,Y-14,8,Color);
            if(Home){
                D.poly({{X-5,Y-15},{X,Y-20},{X+5,Y-15}},Ink);D.box(X-3,Y-15,6,5,Ink);
            }else D.disk(X,Y-14,3,Ink);
            if(Zoom>=10.&&X>67&&X<width-67&&Y>107){
                Places.Touch(X-58.,Y-50.,X+58.,Y-27.,Geo,What,NRPlaces::ESource::Local);
                D.tag(X-58,Y-50,116,23,Ink);
                D.label(Home?FString(TEXT("マイホーム")):FString(TEXT("受信地点")),X,Y-39,13,Color,.5,109);
            }
        };
        if(WorldMode->HomeLocation(Door))PersonalPin(Door,true);
        if(WorldMode->MissionTarget(SignalGeo,SignalName))PersonalPin(SignalGeo,false);
    }
    DrawSavedPins(CX,CY,R);
    const Tone LightMap(.94f,.96f,.99f,1.f),MapInk(.08f,.15f,.23f,1.f);
    D.box(0,0,width,56,LightMap);
    D.hgrad(0,54.5f,width,1.5f,Rose,Aqua);
    D.accentBar(26,15,26,Rose,Aqua,4.f);
    D.label(TEXT("ワールドマップ"),42,28,20,MapInk,0.f,0.f,true,true);
    if(width>=1020)D.label(TEXT("N I G H T    R E L A Y"),212,29,11,Rose,0.f,0.f,false,true);
    const TCHAR* Tools[]={TEXT("+"),TEXT("−"),TEXT("道路"),TEXT("交通"),TEXT("地名"),TEXT("全体"),TEXT("解除")};
    const bool Selected[]={DesiredZoom<16.,DesiredZoom>0.,bGlobeRoads,bGlobeTransit,bGlobeLabels,bHasMapTarget||bHasWaypoint,bHasWaypoint};
    for(int32 I=0;I<7;++I){
        const float Y=74.f+51.f*I;
        if(Y+46.f>footer)break;
        D.card(width-76.f,Y,56,46,9.f,LightMap,Selected[I]&&I>1&&I<5?Tone(Aqua.R,Aqua.G,Aqua.B,.55f):Selected[I]&&I==6?Tone(Rose.R,Rose.G,Rose.B,.55f):Border,true);
        if(I>1&&I<5&&Selected[I])D.accentBar(width-75.f,Y+9,28,Aqua,Rose,3.f);
        D.label(Tools[I],width-48.f,Y+23,I<2?26:13,Selected[I]?(I==6?Rose:MapInk):Tone(.26f,.34f,.43f,1.f),.5f,52,false,true);
    }
    if(Zoom>=1.&&(!Places.Open||footer>605.f)){
        const double Meters=6371008.8*D.s/R;
        const double Decade=std::pow(10.,std::floor(std::log10(155.*Meters)));
        const double Length=Decade*(155.*Meters/Decade>=5.?5.:155.*Meters/Decade>=2.?2.:1.);
        const float Span=float(Length/Meters);
        D.tag(22,footer-45,Span+28.,36,Ink);
        D.label(Length<1000.?FString::Printf(TEXT("%.0f m"),Length):FString::Printf(TEXT("%.0f km"),Length*.001),36.+Span*.5,footer-32,12,White,.5,Span+20.);
        D.box(36,footer-18,Span,2,White);D.box(36,footer-22,2,6,White);D.box(34+Span,footer-22,2,6,White);
    }
    D.tag(width*.5f-78.f,9.f,156.f,37.f,Glass);
    D.label(TEXT("H    自宅を指定"),width*.5f,28.f,15,bHasMapTarget?Lilac:Muted,.5f,147.f);
    FString AtlasLabel=Stream.SharedOnScreen?TEXT("広域地図の航空・衛星写真"):!Stream.Visible.IsEmpty()?TEXT("航空・衛星写真"):EarthTexture?TEXT("広域衛星写真  NASA"):TEXT("画像を取得中");
    if(bHasMapTarget&&AtlasZ(Zoom)==18){
        const auto Selection=Mercator(TargetLat,TargetLon)*(double(1<<18)/Tiles);
        const auto Key=FString::Printf(TEXT("18-%d-%d"),FMath::Clamp(int32(Selection.X),0,(1<<18)-1),FMath::Clamp(int32(Selection.Y),0,(1<<18)-1));
        if(AtlasSharedVersions.Contains(Key))AtlasLabel=TEXT("詳細航空写真");
    }
    const float recenterX=width-float(NRMapProjection::RecenterRight+NRMapProjection::RecenterWidth);
    if(Stream.Footprint>0&&Stream.Filled<Stream.Footprint){
        const float Total=FMath::Min(184.f,width*.16f);
        const float Progress=float(Stream.Filled)/Stream.Footprint;
        const bool Fetching=Stream.Receiving||!Stream.Jobs.IsEmpty();
        if(width>1020.f){
            D.box(recenterX-12-Total,45,Total,1.5f,Glass);
            D.box(recenterX-12-Total,45,Progress*Total,1.5f,Aqua);
        }
        if(Fetching&&!Stream.Visible.IsEmpty())AtlasLabel=FString::Printf(TEXT("写真 %d / %d"),Stream.Filled,Stream.Footprint);
        else if(!Fetching&&!Stream.Visible.IsEmpty())AtlasLabel=TEXT("周辺の航空・衛星写真");
    }
    if(width>895)D.label(FString::Printf(TEXT("Z %.1f    /    %s"),Zoom,*AtlasLabel),recenterX-12,28,15,Muted,1,FMath::Max(70.f,recenterX-width*.5f-105.f));
    D.tag(recenterX,float(NRMapProjection::RecenterTop),float(NRMapProjection::RecenterWidth),float(NRMapProjection::RecenterHeight),Glass);
    D.label(TEXT("現在地に戻る"),recenterX+float(NRMapProjection::RecenterWidth)*.5f,28,14,bFixed?Aqua:Muted,.5f);
    DrawPlaces();
    D.box(0,footer,width,136,LightMap);
    D.hgrad(0,footer,width,1.5f,Aqua,Rose);
    D.disk(31,footer+19,4,Gold);
    const bool Named=bHasMapTarget&&Places.Owns(FVector2D(TargetLat,TargetLon))&&!Places.Picked.Name.IsEmpty();
    const FString Destination=Named?TEXT("目的地    ")+Places.Picked.Name:
        bHasMapTarget?FString::Printf(TEXT("目的地    %.5f, %.5f"),TargetLat,TargetLon):FString(TEXT("地図上で目的地を選択"));
    D.label(Destination,43,footer+19,16,MapInk,0,355);
    D.label(status,width-26,footer+19,14,Aqua,1,width-450);
    D.label(bDetour?(OriginalWaypointLabel.IsEmpty()?FString(TEXT("寄り道中  /  元の目的地を保持")):FString(TEXT("元の目的地    "))+OriginalWaypointLabel):positionText,26,footer+42,14,bDetour?Gold:bFixed?Aqua:Muted,0,460);
    if(width>970.)D.label(Places.Open?TEXT("← → 分類    ↑ ↓ 選択    Enter 決定"):TEXT("ドラッグで移動　ホイールで拡縮"),width*.69f,footer+42,13,White,1,width*.19f);
    const FVector2D FocusSpot=bHasMapTarget?FVector2D(TargetLat,TargetLon):FVector2D(ViewLat,ViewLon);
    if(MapTime>=Stream.NextStop||(!Moving&&!FocusSpot.Equals(Stream.StopAnchor,1.e-7))){
        Stream.StopAnchor=FocusSpot;Stream.NextStop=MapTime+.35;
        const auto* Parking=FindParkingVisit();
        const bool IsShop=bHasMapTarget&&Places.Owns(FocusSpot)&&Places.Picked.Source==NRPlaces::ESource::Door;
        const auto* VisitSpot=Parking||IsShop?nullptr:FindVisitSpot();
        Stream.HasParking=Parking!=nullptr;Stream.HasSpot=VisitSpot!=nullptr;
        Stream.StopName=Parking?Parking->Name:VisitSpot?VisitSpot->Name:FString();
        if(Parking&&IsShop){
            const auto P=Parking->Path[Parking->StopIndex];
            const auto M=NRWorldContext::DistanceMeters(FocusSpot.X,FocusSpot.Y,P.X,P.Y);
            Stream.StopName=FString::Printf(TEXT("店まで直線 %.0f m    "),M)+Stream.StopName;
        }
    }
    D.tag(width*.71f,footer+24,width*.29f-10.f,29.f,Stream.HasSpot||Stream.HasParking?Glass:Ink);
    const bool DoorSelected=bHasMapTarget&&Places.Owns(FocusSpot)&&Places.Picked.Source==NRPlaces::ESource::Door;
    const FString VisitText=Stream.HasParking&&DoorSelected?FString(TEXT("P   "))+Stream.StopName:
        Stream.HasParking?FString(TEXT("駐車場へ    "))+Stream.StopName:
        Stream.HasSpot?(bParkingPinOnly?FString(TEXT("進入経路不明  /  ピンのみ")):FString(TEXT("立ち寄る    "))+Stream.StopName):
        FString(TEXT("近くに立ち寄り先なし"));
    D.label(VisitText,width*.855f,footer+39,14,Stream.HasParking?Aqua:Stream.HasSpot?White:Muted,.5f,width*.29f-22.f);
    TArray<FString> sources;
    for(const auto& pair:AtlasCredits)if(Stream.Visible.Contains(pair.Key)&&!pair.Value.IsEmpty())sources.AddUnique(pair.Value);
    for(const auto& Credit:Stream.GroundCredits)if(!Credit.IsEmpty())sources.AddUnique(Credit);
    if(Stream.Geography.Visible)sources.AddUnique(TEXT("OpenFreeMap / OpenMapTiles / © OpenStreetMap contributors (ODbL)"));
    if(Places.Open&&Places.Tab==NRPlaces::ETab::Parking)sources.AddUnique(TEXT("© OpenStreetMap contributors (ODbL) | openstreetmap.org/copyright"));
    if((bGlobeTransit&&Zoom>=8.)||(Places.Open&&Places.Tab==NRPlaces::ETab::Transit))if(auto* Mode=GetWorld()->GetAuthGameMode<ANRGameMode>())if(!Mode->Transit().Credit.IsEmpty())sources.AddUnique(Mode->Transit().Credit);
    if(Stream.AllowNC)
        sources.AddUnique(TEXT("EOxCloudless https://cloudless.eox.at by EOX IT Services GmbH (Contains modified Copernicus Sentinel data 2024)"));
    sources.AddUnique(TEXT("NASA GIBS | GSI / GRUS (c) Axelspace | swisstopo SWISSIMAGE | Sentinel-2"));
    if(MapPlaceCredit)if(const auto* GM=GetWorld()->GetAuthGameMode<ANRGameMode>())if(!GM->MapPlaceAttribution().IsEmpty())sources.AddUnique(GM->MapPlaceAttribution());
    if(MapBuildingCredit)sources.AddUnique(TEXT("Building names: Overture Maps Foundation / OpenStreetMap contributors (ODbL) | docs.overturemaps.org/attribution/"));

    const float pitch=FMath::Min(13.f,36.f/sources.Num());
    for(int i=0;i<sources.Num();i++)D.label(sources[i],26,footer+58+i*pitch,pitch-1,Muted,0,width-52);
    const float bottom=D.h-41;
    const float Ends[]={0.f,.18f,.38f,.59f,.81f,1.f};
    const bool FootChoice=MapFootChoice();
    const bool ShopPin=DoorSelected;
    const TCHAR* MainAction=ShopPin?(Stream.HasParking&&Cast<ANRPlayerRoadPawn>(GetOwningPawn())?TEXT("G    駐車場から店へ"):TEXT("G    店舗入口へ")):TEXT("G    ルートを設定");
    const TCHAR* Secondary=FootChoice?(Arrival.Returning()?TEXT("店に戻る"):TEXT("車に戻る")):
        bParkingArrived&&!bParkingExit?TEXT("出庫する"):TEXT("元のルートへ");
    const FString Actions[]={TEXT("M    閉じる"),MainAction,TEXT("寄り道に追加"),Secondary,TEXT("地点へ移動")};
    const bool Enabled[]={true,bHasMapTarget,bHasMapTarget&&bHasWaypoint,
        FootChoice||((bDetour||bParkingArrived)&&Arrival.Leg!=FNRShopJourney::ELeg::Inside),bHasMapTarget};
    for(int I=0;I<5;++I){
        const float X=Ends[I]*width,ButtonWidth=(Ends[I+1]-Ends[I])*width;
        const bool PrimaryBtn=(I==1&&Enabled[I]);
        D.rrect(X+4,bottom+2,ButtonWidth-8,34,7.f,PrimaryBtn?Aqua:Card,5);
        D.rframe(X+4,bottom+2,ButtonWidth-8,34,7.f,PrimaryBtn?Aqua:Border,1.f,5);
        D.label(Actions[I],X+ButtonWidth*.5f,bottom+19,14,Enabled[I]?(PrimaryBtn?Black:I==3?Gold:White):Muted,.5f,ButtonWidth-14,false,PrimaryBtn||Enabled[I]);
    }
}


#include "NRRoadGuidance.inl"
void ANRHUD::ToggleTimeTrial(){if(Race.running){Race.Cancel();RacePawn.Reset();if(auto* GM=GetWorld()->GetAuthGameMode<ANRGameMode>())GM->RoadActions().CancelRace();return;}auto* P=GetOwningPawn();if(bMapOpen||bEquipmentOpen||!P||!ActiveParkingVisit.Path.IsEmpty()||Cast<ANRCharacter>(P)||Cast<ANRTransportPawn>(P)||RoutePoints.Num()<2)return;if(auto* GM=GetWorld()->GetAuthGameMode<ANRGameMode>()){if(!GM->RoadActions().StartRace(GM,RoutePoints,P))if(auto* PC=GetOwningPlayerController())PC->ClientMessage(TEXT("ライバル不在のためソロタイムトライアルで開始します"));}Race.Start(RoutePoints.Num());RacePawn=P;RaceLast=FPlatformTime::Seconds();}

#include "NRSurfaceQuery.inl"
void ANRGameMode::UpdateWaterVisual(){
    if(bEarthPreview||!HasTerrain()||CenterX<0||TileWidth<1||FPlatformTime::Seconds()<WaterVisualNext)return;
    const double Now=FPlatformTime::Seconds(),Half=RegionSize*50./TileWidth;
    const auto* PC=GetWorld()->GetFirstPlayerController();
    const FVector Pos=PC&&PC->GetPawn()?PC->GetPawn()->GetActorLocation():StartPosition;
    const FVector2D Velocity=DriveStreamVelocity();
    TArray<NRWaterStream::Rank,TInlineAllocator<25>> Queue;
    for (int32 Section=0;Section<TileWidth*TileWidth;++Section) {
        if (WaterVisualDone.Contains(Section)||!TerrainTiles.Contains(Section)) continue;
        const auto Center=TileCenter(Section);
        Queue.Add(NRWaterStream::rank(Pos.X,Pos.Y,Velocity.X,Velocity.Y,Center.X,Center.Y,Half,Section));
    }
    Queue.Sort(NRWaterStream::first);
    WaterVisualNext=Now+1.;
    // The worker publishes per-tile outputs atomically. An unrelated download
    // must not stall already validated cached tiles at the driver's shoreline.
    for(const auto& Entry:Queue){const int32 Section=Entry.section;
        const int32 TX=(CenterX+Section%TileWidth-TileWidth/2+16384)%16384,TY=CenterY+Section/TileWidth-TileWidth/2;
        const FString File=FPaths::Combine(WorldDir(),TEXT("water-visual-v1"),FString::Printf(TEXT("14-%d-%d.json"),TX,TY));
        const int64 Size=IFileManager::Get().FileSize(*File);if(Size<=0||Size>4*1024*1024)continue;
        FString Text,Quality;TSharedPtr<FJsonObject> Root;const TArray<TSharedPtr<FJsonValue>>* Strips=nullptr;const TSharedPtr<FJsonObject>* T=nullptr;double Schema=0,TileJsonX=0,TileJsonY=0;
        if(!FFileHelper::LoadFileToString(Text,*File)||!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),Root)||!Root.IsValid()||!Root->TryGetNumberField(TEXT("schema"),Schema)||Schema!=1||!Root->TryGetStringField(TEXT("quality"),Quality)||Quality!=TEXT("polygon-mask-visual-only")||!Root->TryGetObjectField(TEXT("tile"),T)||!T||!(*T)->TryGetNumberField(TEXT("x"),TileJsonX)||!(*T)->TryGetNumberField(TEXT("y"),TileJsonY)||TileJsonX!=TX||TileJsonY!=TY||!Root->TryGetArrayField(TEXT("strips"),Strips)||Strips->Num()>16000)continue;
        FNRMeshData Water;const FVector2D Center=TileCenter(Section);const double Span=RegionSize*100./TileWidth;
        if(!RiverBedsApplied.Contains(Section)&&Root->HasField(TEXT("riverSections"))){
            // Defer water publication until RoadFormation finishes collecting so river bed and water share one datum.
            if(RoadFormation&&RoadFormation->bCollect)continue;
            if(!TerrainBakePending(Section,!FarTerrain.Contains(Section)))RequestTerrainBake(Section,!FarTerrain.Contains(Section),true);
        }
        #include "NRRiverSections.inl"
        for(const auto& Item:*Strips){const TArray<TSharedPtr<FJsonValue>>* A=nullptr;if(!Item.IsValid()||!Item->TryGetArray(A)||A->Num()!=5)continue;double V[5];bool Valid=true;for(int32 I=0;I<5;++I)if(!(*A)[I]->TryGetNumber(V[I])||!FMath::IsFinite(V[I])){Valid=false;break;}if(!Valid||V[0]<0||V[1]<0||V[2]>1||V[3]>1||V[2]<=V[0]||V[3]<=V[1]||V[4]<0||V[4]>3)continue;
            if(HasRiverSections&&V[4]==3.)continue;
            const int32 Steps=FMath::Clamp(FMath::CeilToInt((V[2]-V[0])*Span/(V[4]==3.?750.:2400.)),1,128);
            for(int32 J=0;J<Steps&&Water.V.Num()<64000;++J){double L=FMath::Lerp(V[0],V[2],double(J)/Steps),R=FMath::Lerp(V[0],V[2],double(J+1)/Steps);FVector P[4];int32 I=0;for(double YY:{V[1],V[3]})for(double XX:{L,R}){P[I]=FVector(Center.X+(.5-YY)*Span,Center.Y+(XX-.5)*Span,0);P[I].Z=GroundHeight(P[I].X,P[I].Y,true)+(V[4]==3.?3.2:12.);++I;}
                // Ocean uses approximate mean sea level only with a compatible orthometric DEM. Other water is visual DEM drape, not a measured water height.
                const bool Ocean=V[4]==1&&(TerrainDatum==TEXT("EGM2008")||TerrainDatum==TEXT("mean-sea-level")||(TerrainDatum==TEXT("JGD-orthometric")||TerrainDatum==TEXT("regional-orthometric-transition")));if(Ocean){const double Z=LocalElevation(0.);bool Clear=true;for(const auto& Q:P)if(Q.Z>Z+200.)Clear=false;if(!Clear)continue;for(auto& Q:P)Q.Z=FMath::Max(Q.Z,Z+12.);}
                if(V[4]==2){const FVector Mid=(P[0]+P[3])*.5;double LakeZ=0,Depth=0;if(LakeReference(GeographicPosition(Mid),LakeZ,Depth)){const double Z=LocalElevation(LakeZ);bool Close=true;for(const auto& Q:P)if(FMath::Abs(Q.Z-Z)>300.)Close=false;if(Close)for(auto& Q:P)Q.Z=FMath::Max(Q.Z,Z+12.);}}
                const int32 K=Water.V.Num();for(const auto& Q:P)Water.Vertex(Q,FVector::UpVector,FVector2D(Q.Y/1000.,Q.X/1000.),Ocean?FLinearColor(.009f,.052f,.146f,1):V[4]==3.?FLinearColor(.026f,.105f,.073f,1):FLinearColor(.012f,.088f,.114f,1),FVector::RightVector);Water.I.Append({K,K+2,K+1,K+1,K+2,K+3});}
        }
        FNRMeshData BedMesh;
        // A coarse bathymetric preview only where the water polygon AND ETOPO ocean mask agree,
        // with an identical vertical datum. Never use it to authorize boat navigation.
        if(TerrainDatum==TEXT("EGM2008")){
            TArray<FVector4> OceanRects;for(const auto& Item:*Strips){const TArray<TSharedPtr<FJsonValue>>* A=nullptr;double B[5];if(!Item.IsValid()||!Item->TryGetArray(A)||A->Num()!=5)continue;bool Good=true;for(int I=0;I<5;++I)if(!(*A)[I]->TryGetNumber(B[I])||!FMath::IsFinite(B[I])){Good=false;break;}if(Good&&B[4]==1)OceanRects.Add(FVector4(B[0],B[1],B[2],B[3]));}auto InOcean=[&](double U,double V){for(const auto& R:OceanRects)if(U>=R.X&&U<=R.Z&&V>=R.Y&&V<=R.W)return true;return false;};
            // Cell perimeter + centre checks avoid sparse coastal extrapolation. Small coarse grid only.
            constexpr int32 N=6;for(int32 BedRow=0;BedRow<N;++BedRow)for(int32 BedCol=0;BedCol<N;++BedCol){FVector Corners[4];double Levels[4];bool Valid=true;int32 J=0;
                for(double DY:{0.,.5,1.})for(double DX:{0.,.5,1.})if(!InOcean((BedCol+DX)/N,(BedRow+DY)/N))Valid=false;
                if(!Valid)continue;for(double DY:{0.,1.})for(double DX:{0.,1.}){const double U=(BedCol+DX)/N,V=(BedRow+DY)/N;FVector P(Center.X+(.5-V)*Span,Center.Y+(U-.5)*Span,0);bool Ocean=false;double B=0;if(!WaterBed(GeographicPosition(P),B,&Ocean)||!Ocean){Valid=false;continue;}Levels[J]=B;P.Z=LocalElevation(B);Corners[J++]=P;}
                if(!Valid||J!=4||!NRWaterMotion::BedCell(Levels[0],Levels[1],Levels[2],Levels[3],true,true))continue;int32 K=BedMesh.V.Num();for(const auto& P:Corners)BedMesh.Vertex(P,FVector::UpVector,FVector2D(P.Y/1000.,P.X/1000.),FLinearColor(.14f,.17f,.12f,1),FVector::RightVector);BedMesh.I.Append({K,K+2,K+1,K+1,K+2,K+3});
            }
        }
        WaterVisualDone.Add(Section);WaterVisualNext=Now+.30;if(!Water.I.IsEmpty())if(auto* SurfaceMesh=MakeMesh(GetWorld())){SurfaceMesh->ComponentTags.Add(TEXT("NRWaterVisual"));SurfaceMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);Water.Section(SurfaceMesh,0,false);SurfaceMesh->SetCastShadow(false);PublishWater(SurfaceMesh,0);if(!BedMesh.I.IsEmpty()){BedMesh.Section(SurfaceMesh,1,false);if(SurfaceMaterial)SurfaceMesh->SetMaterial(1,SurfaceMaterial);}static TWeakObjectPtr<UMaterialInterface> CachedWaterMat;static bool bWaterMatTried=false;if(!bWaterMatTried){bWaterMatTried=true;CachedWaterMat=NamedMaterial(TEXT("M_Water"));}if(UMaterialInterface* Mat=CachedWaterMat.Get())SurfaceMesh->SetMaterial(0,Mat);else if(SurfaceMaterial)SurfaceMesh->SetMaterial(0,SurfaceMaterial);WaterVisualActors.Add(Section,SurfaceMesh->GetOwner());UE_LOG(LogTemp,Display,TEXT("NightRelay water visuals: section %d / %d triangles | tile %d %d / priority %d / metric %.2f / driver %.1f %.1f"),Section,Water.I.Num()/3,TX,TY,Entry.tier,Entry.metric,Pos.X,Pos.Y);}return;
    }
}
void ANRGameMode::PollWater(){
#if PLATFORM_DESKTOP
    const double Now=FPlatformTime::Seconds();if(WaterWorker.IsValid()){if(FPlatformProcess::IsProcRunning(WaterWorker)&&Now-WaterStarted<65.)return;if(FPlatformProcess::IsProcRunning(WaterWorker))FPlatformProcess::TerminateProc(WaterWorker,true);FPlatformProcess::CloseProc(WaterWorker);WaterWorker=FProcHandle();}if(Now<WaterNext||IsMapBusy()||bEarthLanding||bEarthPreview)return;auto* PC=GetWorld()->GetFirstPlayerController();if(!PC||!PC->GetPawn())return;auto Geo=GeographicPosition(PC->GetPawn()->GetActorLocation());if(!FMath::IsFinite(Geo.X)||!FMath::IsFinite(Geo.Y)||FMath::Abs(Geo.X)>85||Geo.Y< -180||Geo.Y>=180)return;
    const FString Node=FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_NODE")),Script=FPaths::Combine(FPaths::GetPath(FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_MAP_WORKER"))),TEXT("water-regional.mjs"));WaterNext=Now+60.;if(FPaths::FileExists(Node)&&FPaths::FileExists(Script)){const FString Args=FString::Printf(TEXT("\"%s\" %.8f %.8f"),*Script,Geo.X,Geo.Y);WaterWorker=FPlatformProcess::CreateProc(*Node,*Args,false,true,true,nullptr,0,nullptr,nullptr);WaterStarted=Now;}
#endif
}

bool ANRGameMode::WaterBed(const FVector2D& Geo,double& Bed,bool* Ocean)const{if(Ocean)*Ocean=false;if(!FMath::IsFinite(Geo.X)||!FMath::IsFinite(Geo.Y)||FMath::Abs(Geo.X)>90||FMath::Abs(Geo.Y)>180)return false;const double L=FMath::Fmod(Geo.Y+360.,360.);const int32 Y=FMath::Clamp(FMath::FloorToInt((Geo.X+90.)*8.),0,1439),X=FMath::Clamp(FMath::FloorToInt(L*8.),0,2879);const FString Key=FString::Printf(TEXT("%d-%d"),Y,X);const double Now=FPlatformTime::Seconds();if(Key!=WaterGridKey||(WaterGrid.IsEmpty()&&Now>=WaterGridRetry)){WaterGridKey=Key;WaterGrid.Reset();WaterGridRetry=Now+5;const FString Path=FPaths::Combine(WorldDir(),TEXT("etopo-2022"),Key+TEXT(".json"));FString Text;TSharedPtr<FJsonObject> O;double Schema=0,GX=0,GY=0,N=0;FString Datum,Source;const TArray<TSharedPtr<FJsonValue>>* Values=nullptr;if(IFileManager::Get().FileSize(*Path)>0&&IFileManager::Get().FileSize(*Path)<65536&&FFileHelper::LoadFileToString(Text,*Path)&&FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),O)&&O.IsValid()&&O->TryGetNumberField(TEXT("schema"),Schema)&&Schema==1&&O->TryGetNumberField(TEXT("x"),GX)&&GX==X&&O->TryGetNumberField(TEXT("y"),GY)&&GY==Y&&O->TryGetNumberField(TEXT("n"),N)&&N==30&&O->TryGetStringField(TEXT("datum"),Datum)&&Datum==TEXT("EGM2008")&&O->TryGetStringField(TEXT("source"),Source)&&Source==TEXT("NOAA NCEI ETOPO 2022 (DOI:10.25921/fd45-gt74)")&&O->TryGetArrayField(TEXT("bed"),Values)&&Values->Num()==900){for(const auto& V:*Values){double Z=0;if(!V.IsValid()||!V->TryGetNumber(Z)||!FMath::IsFinite(Z)||Z< -12000||Z>10000){WaterGrid.Reset();break;}WaterGrid.Add(Z);}}}if(WaterGrid.Num()!=900)return false;const int32 I=FMath::Clamp(FMath::FloorToInt((Geo.X+90.)*240.)-Y*30,0,29),J=FMath::Clamp(FMath::FloorToInt(L*240.)-X*30,0,29);Bed=WaterGrid[I*30+J];if(Ocean&&FMath::Abs(Geo.X)<=85){const auto M=Mercator(Geo.X,Geo.Y);const FString Mask=FString::Printf(TEXT("ocean-14-%d-%d"),FMath::Clamp(int32(M.X),0,16383),FMath::Clamp(int32(M.Y),0,16383));const FString MaskKey=Key+Mask;if(MaskKey!=OceanMaskKey||Now>=OceanMaskRetry){OceanMaskKey=MaskKey;OceanMaskRetry=Now+5.;OceanIndices.Reset();const FString Path=FPaths::Combine(WorldDir(),TEXT("etopo-2022"),Mask+TEXT(".json"));FString Text,Quality,Datum;TSharedPtr<FJsonObject> O;const TArray<TSharedPtr<FJsonValue>>* A=nullptr;double GX=0,GY=0,S=0,V=0;if(IFileManager::Get().FileSize(*Path)>0&&IFileManager::Get().FileSize(*Path)<16384&&FFileHelper::LoadFileToString(Text,*Path)&&FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),O)&&O.IsValid()&&O->TryGetNumberField(TEXT("schema"),V)&&V==1&&O->TryGetNumberField(TEXT("x"),GX)&&GX==X&&O->TryGetNumberField(TEXT("y"),GY)&&GY==Y&&O->TryGetStringField(TEXT("quality"),Quality)&&Quality==TEXT("approximate-mean-ocean-reference")&&O->TryGetStringField(TEXT("datum"),Datum)&&Datum==TEXT("EGM2008")&&O->TryGetNumberField(TEXT("surfaceMeters"),S)&&S==0&&O->TryGetArrayField(TEXT("indices"),A)&&A->Num()<=900){for(const auto& P:*A){double N=0;if(!P.IsValid()||!P->TryGetNumber(N)||!FMath::IsFinite(N)||N<0||N>=900||N!=std::floor(N)){OceanIndices.Reset();break;}OceanIndices.Add(int32(N));}}}*Ocean=Bed<0&&OceanIndices.Contains(I*30+J);}return true;}

void ANRHUD::UpdateRace(ANRGameMode* GM,APawn* Pawn,float D){if(!Race.running)return;if(!GM||!Pawn||RacePawn.Get()!=Pawn||GM->IsMapBusy()||!GM->GroundGameplayReady()){Race.Cancel();if(GM)GM->RoadActions().CancelRace();return;}Race.Tick(FMath::Clamp(double(D),0.,.25));for(int32 N=0;N<16&&Race.running;++N){FVector Q;if(!RoutePoints.IsValidIndex(Race.next)||!GM->LocalPosition(RoutePoints[Race.next],Q)||!Race.Check(Race.next,FVector::Dist2D(Q,Pawn->GetActorLocation())/100.))break;}if(Race.finished)GM->AwardTrial();}

bool ANRGameMode::LakeReference(const FVector2D& Geo,double& Surface,double& MeanDepth)const{if(!FMath::IsFinite(Geo.X)||!FMath::IsFinite(Geo.Y)||FMath::Abs(Geo.X)>85||FMath::Abs(Geo.Y)>180)return false;const double L=FMath::Fmod(Geo.Y+360.,360.);const int32 Y=FMath::Clamp(FMath::FloorToInt((Geo.X+90.)*8.),0,1439),X=FMath::Clamp(FMath::FloorToInt(L*8.),0,2879);const auto M=Mercator(Geo.X,Geo.Y);const FString Key=FString::Printf(TEXT("14-%d-%d-%d-%d"),FMath::Clamp(int32(M.X),0,16383),FMath::Clamp(int32(M.Y),0,16383),Y,X);const double Now=FPlatformTime::Seconds();if(Key!=LakeGridKey||Now>=LakeGridRetry){LakeGridKey=Key;LakeGridRetry=Now+10;LakeGrid.Reset();const FString Path=FPaths::Combine(WorldDir(),TEXT("hydrolakes-v1"),Key+TEXT(".json"));FString Text,Source,Quality;TSharedPtr<FJsonObject> O;const TArray<TSharedPtr<FJsonValue>>* Values=nullptr;double V=0,GX=0,GY=0;if(IFileManager::Get().FileSize(*Path)>0&&IFileManager::Get().FileSize(*Path)<65536&&FFileHelper::LoadFileToString(Text,*Path)&&FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),O)&&O.IsValid()&&O->TryGetNumberField(TEXT("schema"),V)&&V==1&&O->TryGetNumberField(TEXT("x"),GX)&&GX==X&&O->TryGetNumberField(TEXT("y"),GY)&&GY==Y&&O->TryGetStringField(TEXT("source"),Source)&&Source==TEXT("HydroLAKES v1.0 / Messager et al. 2016 / CC BY 4.0")&&O->TryGetStringField(TEXT("quality"),Quality)&&Quality==TEXT("lake-wide-reference-not-local-sounding")&&O->TryGetArrayField(TEXT("values"),Values)&&Values->Num()<=900){for(const auto& Val:*Values){const TArray<TSharedPtr<FJsonValue>>* A=nullptr;double I=0,S=0,D=0,Id=0;if(!Val.IsValid()||!Val->TryGetArray(A)||A->Num()!=4||!(*A)[0].IsValid()||!(*A)[1].IsValid()||!(*A)[2].IsValid()||!(*A)[3].IsValid()||!(*A)[0]->TryGetNumber(I)||!(*A)[1]->TryGetNumber(S)||!(*A)[2]->TryGetNumber(D)||!(*A)[3]->TryGetNumber(Id)||!FMath::IsFinite(I)||I<0||I>=900||I!=std::floor(I)||!FMath::IsFinite(S)||S< -600||S>6000||!FMath::IsFinite(D)||D<=0||D>2000||!FMath::IsFinite(Id)||Id<1||LakeGrid.Contains(int32(I))){LakeGrid.Reset();break;}LakeGrid.Add(int32(I),FVector2D(S,D));}}}const int32 I=FMath::Clamp(FMath::FloorToInt((Geo.X+90.)*240.)-Y*30,0,29),J=FMath::Clamp(FMath::FloorToInt(L*240.)-X*30,0,29);if(const auto* Value=LakeGrid.Find(I*30+J)){Surface=Value->X;MeanDepth=Value->Y;return true;}return false;}

// Runtime geographic synthesis. This pass never modifies the provider's mesh,
// never extracts Google data and never installs visual-only meshes as collision.
FString ANRGameMode::CompositeAttribution() const{
    TArray<FString> Credits;for(const auto& P:CompositePatches)if(P.Value.Drawn>0||P.Value.SurfaceDrawn>0||P.Value.CanopyDrawn>0||P.Value.StreetDrawn>0||P.Value.PhotogrammetryDrawn>0){
        if(P.Value.PhotogrammetryDrawn&&!P.Value.PhotogrammetryCredit.IsEmpty())Credits.AddUnique(P.Value.PhotogrammetryCredit);
        if(!P.Value.Source.IsEmpty()&&(P.Value.Drawn>0||P.Value.SurfaceDrawn>0||P.Value.StreetDrawn>0||P.Value.CanopyDrawn>0))Credits.AddUnique(P.Value.Source);if((P.Value.Textured>0||P.Value.SurfaceDrawn>0||P.Value.CanopyDrawn>0||P.Value.FinishDrawn>0)&&!P.Value.Credit.IsEmpty())Credits.AddUnique(P.Value.Credit);if((P.Value.SurfaceDrawn>0||P.Value.FacadePhotoCount>0)&&!P.Value.SurveyCredit.IsEmpty())Credits.AddUnique(P.Value.SurveyCredit);
        if((P.Value.RPCWallDrawn>0||P.Value.RPCRoofDrawn>0||P.Value.RectWallDrawn>0||P.Value.RectRoofDrawn>0||P.Value.StreetDrawn>0)&&!P.Value.RPCCredit.IsEmpty())Credits.AddUnique(P.Value.RPCCredit);}
    if(Credits.IsEmpty())return FString();
    int32 RPCWalls=0,RPCRoofs=0,RPCDepthWalls=0,RPCStreet=0,RectWalls=0,RectRoofs=0;
    int32 Crowns=0,Props=0;
    for(const auto& Pair:CompositePatches){RPCWalls+=Pair.Value.RPCWallDrawn;RPCRoofs+=Pair.Value.RPCRoofDrawn;RPCDepthWalls+=Pair.Value.RPCDepthDrawn;RectWalls+=Pair.Value.RectWallDrawn;RectRoofs+=Pair.Value.RectRoofDrawn;RPCStreet+=Pair.Value.StreetDrawn;Crowns+=Pair.Value.CanopyDrawn;Props+=Pair.Value.RoofProps;}
    const FString Standard=FString::Join(Credits,TEXT(" | "))+FString::Printf(TEXT(" | crowns %d / roof protrusions %d | observed photos first"),Crowns,Props);
    return (RPCWalls||RPCRoofs||RPCStreet||RectWalls||RectRoofs)?Standard+FString::Printf(TEXT(" / RPC %d walls %d roofs / rectified partial %d walls %d roofs / local wall relief %d / raised silhouettes %d"),RPCWalls,RPCRoofs,RectWalls,RectRoofs,RPCDepthWalls,RPCStreet):Standard;
}
void ANRGameMode::SetRegionalRoofSuppression(UProceduralMeshComponent* Mesh,int32 Delta){
    if(!IsValid(Mesh)||(!Mesh->ComponentHasTag(TEXT("NRRegionalPhotoRoof"))&&!Mesh->ComponentHasTag(TEXT("NRVisibleMappedBase"))))return;
    const TWeakObjectPtr<UProceduralMeshComponent> Key(Mesh);
    const int32 N=SuppressedRegionalRoofs.FindRef(Key)+Delta;
    if(N>0){SuppressedRegionalRoofs.Add(Key,N);Mesh->SetMeshSectionVisible(0,false);if(Mesh->GetNumSections()>2)Mesh->SetMeshSectionVisible(2,false);return;}
    SuppressedRegionalRoofs.Remove(Key);
    if(Mesh->ComponentHasTag(TEXT("NROpenSurvey")))return;
    if(Mesh->GetNumSections()>2&&!SuppressedRegionalWalls.Contains(Key))Mesh->SetMeshSectionVisible(2,true);
    if(Mesh->ComponentHasTag(TEXT("NRVisibleMappedBase")))Mesh->SetMeshSectionVisible(0,true);
    for(const auto& P:PhotoTiles){
        if(P.DisplayedPixels<512||P.Attribution.IsEmpty())continue;
        const auto* Bindings=RoofBindings.Find(P.Section);
        if(Bindings&&Bindings->ContainsByPredicate([&](const FPhotoRoofBinding& B){return B.Mesh==Key;})){
            Mesh->SetMeshSectionVisible(0,true);break;
        }
    }
}
namespace {
void SetRoofContact(UProceduralMeshComponent* Mesh,bool Enabled){
    if(auto* Current=Mesh->GetProcMeshSection(0);Current&&Current->bEnableCollision!=Enabled){
        auto Section=*Current;Section.bEnableCollision=Enabled;Mesh->SetProcMeshSection(0,Section);
    }
}
}
void ANRGameMode::ApplyCompositeRoofCollision(FCompositePatch& Patch){
    if(Patch.ContactRoofOwners.IsEmpty()||!Patch.Mesh.IsValid()||!Patch.Mesh->GetOwner()->GetActorEnableCollision())return;
    for(const auto& ContactOwner:Patch.ContactRoofOwners)if(auto* Mesh=ContactOwner.Get()){
        int32& Claims=ReplacedRoofCollision.FindOrAdd(ContactOwner);
        if(Claims++==0)SetRoofContact(Mesh,false);
    }
    Patch.bRoofCollisionActive=true;
}
void ANRGameMode::SetFacadeClaims(FCompositePatch& Patch,bool Visible){
    // Claim only a complete perimeter. Keep physics on the original and
    // apply every door to both meshes. Backdrop swaps transfer the claim.
    for(auto& Face:Patch.Replaced){
        if(Face.bWhole==Visible)continue;
        Face.bWhole=Visible;
        auto* C=Face.Mesh.Get();if(!C){SuppressedRegionalWalls.Remove(Face.Mesh);continue;}
        int32 Count=SuppressedRegionalWalls.FindRef(Face.Mesh)+(Visible?1:-1);
        if(Count>0)SuppressedRegionalWalls.Add(Face.Mesh,Count);else SuppressedRegionalWalls.Remove(Face.Mesh);
        const bool Show=Count<=0&&!C->ComponentHasTag(TEXT("NROpenSurvey"))&&C->ComponentHasTag(TEXT("NRVisibleMappedBase"));
        C->SetMeshSectionVisible(1,Show);
        if(C->GetNumSections()>2)C->SetMeshSectionVisible(2,Show&&!SuppressedRegionalRoofs.Contains(Face.Mesh));
    }
}
void ANRGameMode::ReleaseCompositePatch(FCompositePatch& Patch){
    SetFacadeClaims(Patch,false);Patch.Replaced.Reset();
    if(Patch.bRoofCollisionActive)for(const auto& ContactOwner:Patch.ContactRoofOwners){
        if(auto* N=ReplacedRoofCollision.Find(ContactOwner);N&&--*N<=0){
            ReplacedRoofCollision.Remove(ContactOwner);
            if(auto* Mesh=ContactOwner.Get())SetRoofContact(Mesh,true);
        }
    }
    Patch.ContactRoofOwners.Reset();Patch.bRoofCollisionActive=false;
    for(auto& Key:Patch.SuppressedRoofs)SetRegionalRoofSuppression(Key.Get(),-1);
    Patch.SuppressedRoofs.Reset();
    if(Patch.Mesh.IsValid())Patch.Mesh->GetOwner()->Destroy();
    if(Patch.PhotogrammetryMesh.IsValid())Patch.PhotogrammetryMesh->GetOwner()->Destroy();
}
void ANRGameMode::InvalidateCompositeSection(int32 Section,bool bKeepVisible){
    if(TileWidth<=0||Section<0||Section>=TileWidth*TileWidth||CenterX<0||CenterY<0)return;
    constexpr int32 ParentExtent=NRComposite::Extent/8;
    const int32 X=(CenterX+Section%TileWidth-TileWidth/2+ParentExtent)%ParentExtent,Y=CenterY+Section/TileWidth-TileWidth/2;
    auto InSection=[&](FIntPoint K){return K.X>=0&&K.Y>=0&&K.X/8==X&&K.Y/8==Y;};
    for(auto It=CompositePatches.CreateIterator();It;++It)if(InSection(It.Key())){
        if(bKeepVisible){
            const auto* Back=CompositeBackdrop.Find(It.Key());
            if(It.Value().Drawn>0||It.Value().PhotogrammetryDrawn>0||Back){CompositeRefresh.Add(It.Key());continue;}
        }
        ReleaseCompositePatch(It.Value());It.RemoveCurrent();
    }
    if(!bKeepVisible){
        for(auto It=CompositeBackdrop.CreateIterator();It;++It)if(InSection(It.Key())){ReleaseCompositePatch(It.Value());It.RemoveCurrent();}
        for(auto It=CompositeRefresh.CreateIterator();It;++It)if(InSection(*It))It.RemoveCurrent();
    }
    for(auto It=CompositeRetry.CreateIterator();It;++It)if(InSection(It.Key()))It.RemoveCurrent();
    if(InSection(CompositeJob)){
        ++CompositeEpoch;
        if(CompositeWorker.IsValid()){
            if(FPlatformProcess::IsProcRunning(CompositeWorker))FPlatformProcess::TerminateProc(CompositeWorker,true);
            FPlatformProcess::CloseProc(CompositeWorker);CompositeWorker=FProcHandle();
            IFileManager::Get().Delete(*(CompositeDir+TEXT(".json")));IFileManager::Get().DeleteDirectory(*CompositeDir,false,true);CompositeDir.Empty();
        }
    }
    for(auto It=CompositeInputState.CreateIterator();It;++It)if(InSection(It.Key()))It.RemoveCurrent();
    for(auto It=CompositeObservationState.CreateIterator();It;++It)if(InSection(It.Key()))It.RemoveCurrent();
    for(auto It=CompositeInputStamps.CreateIterator();It;++It)if(InSection(It.Key()))It.RemoveCurrent();
    for(auto It=CompositePhotoIds.CreateIterator();It;++It)if(InSection(It.Key()))It.RemoveCurrent();
    CompositeNext=0.;CompositeInputNext=0.;
}
void ANRGameMode::ClearCompositeWorld(bool bWait){
    ++CompositeEpoch;for(auto& Pair:CompositeBackdrop)ReleaseCompositePatch(Pair.Value);CompositeBackdrop.Empty();CompositeRefresh.Empty();for(auto& Pair:CompositePatches)ReleaseCompositePatch(Pair.Value);CompositePatches.Empty();CompositeRetry.Empty();CompositeInputState.Empty();CompositeObservationState.Empty();CompositeInputStamps.Empty();CompositePhotoIds.Empty();SatelliteViewStatus.Empty();SatelliteStatusFile.Empty();SatelliteViewExpiresMs=0.;CompositeInputNext=0.;CompositeNext=0;CompositeBuildAt=0;
    if(CompositeWorker.IsValid()){if(FPlatformProcess::IsProcRunning(CompositeWorker))FPlatformProcess::TerminateProc(CompositeWorker,true);FPlatformProcess::CloseProc(CompositeWorker);CompositeWorker=FProcHandle();}
    if(!CompositeRead.IsValid()&&!CompositeDir.IsEmpty()){IFileManager::Get().Delete(*(CompositeDir+TEXT(".json")));IFileManager::Get().DeleteDirectory(*CompositeDir,false,true);CompositeDir.Empty();}
    if(bWait&&CompositeRead.IsValid()){CompositeRead.Wait();CompositeRead=TFuture<FCompositeResult>();CompositeDir.Empty();}
}
uint64 ANRGameMode::PhotogrammetryGroundRevision() const{
    // Regional mesh promotion and the observed ground readiness transition
    // may bring live samples into range before the next timed probe.
    return bEarthPreview?(uint64(uint32(EarthLandingSerial))<<2)|(bStableGround?2ull:0ull)|(bObservedGroundReady?1ull:0ull):GroundMeshRevision;
}
void ANRGameMode::BuildPhotogrammetryBatch(FIntPoint Key,FCompositePatch& Patch,APawn* Pawn){
    const int32 Num=Patch.PhotogrammetryRows.Num();
    if(!Pawn||(Patch.PhotogrammetryCursor>=Num&&Patch.PhotogrammetryPrepared.IsEmpty())||!SurfaceMaterial)return;
    const bool Regional=!bEarthPreview;
#if NR_WITH_CESIUM
    auto* Geo=Cast<ACesiumGeoreference>(EarthGeo.Get());
    if(!Regional&&(!Geo||!EarthTerrain))return;
#else
    if(!Regional)return;
#endif
    if(Regional&&!HasTerrain())return;
    const double Deadline=FPlatformTime::Seconds()+Pacing.Slice(.001,.00035);
    const NRComposite::Patch Cell{Key.X,Key.Y};
    auto Number=[](const TSharedPtr<FJsonValue>& Item,double& N){return Item.IsValid()&&Item->Type==EJson::Number&&Item->TryGetNumber(N)&&FMath::IsFinite(N);};
    auto Parse=[&](const TSharedPtr<FJsonValue>& Item,NRPhotogrammetry::Coord& Q,FLinearColor* RGB,NRPhotogrammetry::UV* UV=nullptr){
        const TArray<TSharedPtr<FJsonValue>>* Values=nullptr;
        if(!Item.IsValid()||!Item->TryGetArray(Values)||!Values||(RGB?(Values->Num()!=6&&Values->Num()!=8):Values->Num()!=3)||
            !Number((*Values)[0],Q.u)||!Number((*Values)[1],Q.v)||!Number((*Values)[2],Q.h)||!NRPhotogrammetry::Vertex(Q))return false;
        if(RGB){
            double R=0,G=0,B=0;
            if(!Number((*Values)[3],R)||!Number((*Values)[4],G)||!Number((*Values)[5],B)||
                !NRPhotogrammetry::Byte(R)||!NRPhotogrammetry::Byte(G)||!NRPhotogrammetry::Byte(B))return false;
            *RGB=FLinearColor::FromSRGBColor(FColor(uint8(R),uint8(G),uint8(B)));
            if(UV&&(Values->Num()!=8||!Number((*Values)[6],UV->u)||!Number((*Values)[7],UV->v))) *UV={-1.,-1.};
        }
        return true;
    };
    auto Project=[&](const NRPhotogrammetry::Coord& Q,FVector& V){
        if(Regional){
            const auto P=NRComposite::RegionalXY(Cell,Q.u,Q.v,CenterX,CenterY,RegionSize*100./TileWidth,RegionSize*50.-200.);
            V=FVector(P.north,P.east,(Q.h-ReferenceHeight)*100.);
            return P.valid&&!V.ContainsNaN();
        }
#if NR_WITH_CESIUM
        const auto LL=LatLon((Key.X+Q.u)/8.,(Key.Y+Q.v)/8.);
        V=Geo->TransformLongitudeLatitudeHeightPositionToUnreal(FVector(LL.Y,LL.X,Q.h));
        return !V.ContainsNaN();
#else
        return false;
#endif
    };
    auto Ground=[&](const FVector& P,double& GroundZ,bool bDatumProbe=false){
        if(Regional){GroundZ=GroundHeight(P.X,P.Y,true);return FMath::IsFinite(GroundZ);}
        FHitResult Hit;FCollisionQueryParams Query(SCENE_QUERY_STAT(NRPhotogrammetryGround),true,Pawn);
        // Reference-only for a registered bare-ground control. An auxiliary
        // non-photo tileset can be in front of it without supplying the datum.
        // Triangles retain the original placement/occlusion search.
        if(bDatumProbe&&!bObservedFullScene&&EarthBuildings)Query.AddIgnoredActor(EarthBuildings.Get());
        const double Search=bDatumProbe?(NRPhotogrammetry::MaxLaserDatumShiftM+.5)*100.:0.;
        if(!GetWorld()->LineTraceSingleByChannel(Hit,P+FVector(0,0,bDatumProbe?Search:500.),
            P-FVector(0,0,bDatumProbe?Search:4300.),ECC_Visibility,Query)||
            Hit.GetActor()!=EarthTerrain.Get()||!FMath::IsFinite(Hit.ImpactPoint.Z))return false;
        GroundZ=Hit.ImpactPoint.Z;return true;
    };
    // Snapshot mapped, measured footprints first and conservatively reserve
    // their extents. No scan over all live meshes or duplicate collision.
    for(int32 Step=0;Patch.PhotogrammetryProtectCursor<Patch.PhotogrammetryProtectRows.Num()&&Step<24&&(Step==0||FPlatformTime::Seconds()<Deadline);++Step){
        const auto Row=Patch.PhotogrammetryProtectRows[Patch.PhotogrammetryProtectCursor++];const TSharedPtr<FJsonObject>* Building=nullptr;
        const TArray<TSharedPtr<FJsonValue>>* Ring=nullptr;FString Provenance;
        if(!Row.IsValid()||!Row->TryGetObject(Building)||!Building||!Building->IsValid()||
           !(*Building)->TryGetStringField(TEXT("provenance"),Provenance)||
           (Provenance!=TEXT("plateau:measuredHeight")&&Provenance!=TEXT("overture:height")&&Provenance!=TEXT("gba:height"))||
           !(*Building)->TryGetArrayField(TEXT("ring"),Ring)||!Ring||Ring->Num()<3||Ring->Num()>NRComposite::MaxRing)continue;
        FPhotogrammetryProtection Structure;auto& B=Structure.Bounds;
        B={2.,2.,-1.,-1.};bool Valid=true;
        TArray<FVector2D> SourceRing;FVector2D Center(0,0);double LoZ=1.e9,HiZ=-1.e9;
        for(const auto& E:*Ring){const TArray<TSharedPtr<FJsonValue>>* Values=nullptr;double U=0,W=0;
            if(!E.IsValid()||!E->TryGetArray(Values)||!Values||Values->Num()!=2||
              !Number((*Values)[0],U)||!Number((*Values)[1],W)||U< -1.||U>2.||W< -1.||W>2.){Valid=false;break;}
            B.west=FMath::Min(B.west,U);B.south=FMath::Min(B.south,W);B.east=FMath::Max(B.east,U);B.north=FMath::Max(B.north,W);
            if(Regional){FVector Vertex;
                if(Project({U,W,ReferenceHeight},Vertex)){
                    Vertex.Z=GroundHeight(Vertex.X,Vertex.Y,true);
                    Structure.Ring.Add(Vertex);SourceRing.Add(FVector2D(Vertex.X,Vertex.Y));Center+=FVector2D(Vertex.X,Vertex.Y);
                    LoZ=FMath::Min(LoZ,Vertex.Z);HiZ=FMath::Max(HiZ,Vertex.Z);
                }
            }
        }
        if(Valid){
            constexpr double Pad=.002;
            B.west-=Pad;B.south-=Pad;B.east+=Pad;B.north+=Pad;
            double Height=0,Rise=0.;
            if(Regional&&Structure.Ring.Num()==Ring->Num()&&(*Building)->TryGetNumberField(TEXT("height"),Height)&&
               FMath::IsFinite(Height)&&Height>1.&&Height<1000.&&HiZ-LoZ<=FMath::Min(Height*50.,1000.)){
                const FString StructureKey=RegionalBuildingKey(SourceRing,Height,Provenance);
                if(auto* Registered=RegionalBuildings.Find(StructureKey);Registered&&Registered->Mesh.IsValid()&&!Registered->Mesh->ComponentHasTag(TEXT("NROpenShape"))&&!AmbiguousRegionalBuildings.Contains(StructureKey)){
                    (*Building)->TryGetNumberField(TEXT("pyramid"),Rise);const TSharedPtr<FJsonObject>* Shape=nullptr;
                    if((*Building)->TryGetObjectField(TEXT("roofMesh"),Shape)&&Shape&&Shape->IsValid())(*Shape)->TryGetNumberField(TEXT("rise"),Rise);
                    Rise=FMath::IsFinite(Rise)?FMath::Clamp(Rise,0.,Height-.5):Height-.5;
                    const FVector2D Mid=Center/SourceRing.Num();
                    Structure.Top=FMath::Min(GroundHeight(Mid.X,Mid.Y,true),(LoZ+HiZ)*.5-Rise*100.)+Height*100.;
                    FString SourceId;const FProcMeshSection* Wall=Registered->Mesh->GetProcMeshSection(1);
                    if((*Building)->TryGetStringField(TEXT("id"),SourceId)&&!SourceId.IsEmpty()&&SourceId.Len()<=160&&
                       SourceId==Registered->SourceId&&!SourceId.Contains(TEXT("\n"))&&!SourceId.Contains(TEXT("\r"))&&Wall&&
                       Wall->SectionLocalBox.IsValid&&Wall->bEnableCollision&&Rise==0.&&
                       FMath::Abs(Wall->SectionLocalBox.Max.Z-Structure.Top)<=25.){
                        Structure.VerifiedBuildingId=SourceId;
                        Structure.BuildingSource=Provenance;
                        Structure.Top=Wall->SectionLocalBox.Max.Z;
                    }
                    Structure.RoofBottom=(LoZ+HiZ)*.5+(Height-Rise)*100.;
                    Structure.RoofTop=(LoZ+HiZ)*.5+Height*100.;
                    FString RoofEvidence;(*Building)->TryGetStringField(TEXT("roofEvidence"),RoofEvidence);
                    const bool HasRPC=Patch.RPCAtlas[0].IsValid()||Patch.RPCAtlas[1].IsValid()||Patch.RPCAtlas[2].IsValid()||Patch.RPCAtlas[3].IsValid();
                    Structure.ObservedRoof=RoofEvidence==TEXT("lidar-fit")||(HasRPC&&(*Building)->HasField(TEXT("rpcRoof")));
                    const TArray<TSharedPtr<FJsonValue>> *Facade=nullptr,*RPC=nullptr;
                    (*Building)->TryGetArrayField(TEXT("facades"),Facade);(*Building)->TryGetArrayField(TEXT("rpcWalls"),RPC);
                    double Area=0.;
                    for(int32 I=0;I<SourceRing.Num();++I){
                        const auto& A=SourceRing[I];const auto& C=SourceRing[(I+1)%SourceRing.Num()];Area+=A.X*C.Y-A.Y*C.X;
                        // Existing official/registered imagery takes precedence
                        // regardless of the visibility of the old render section.
                        if(I<32&&((Patch.FacadeAtlas.IsValid()&&Facade&&Facade->IsValidIndex(I)&&(*Facade)[I].IsValid()&&(*Facade)[I]->Type==EJson::Object)||
                           (HasRPC&&RPC&&RPC->IsValidIndex(I)&&(*RPC)[I].IsValid()&&(*RPC)[I]->Type==EJson::Object)))Structure.CoveredEdges|=1u<<I;
                    }
                    if(FMath::Abs(Area)>1.)Structure.Side=Area>0?1.:-1.;
                }
            }
            Patch.PhotogrammetryExclusions.Add(MoveTemp(Structure));
        }
    }
    if(Patch.PhotogrammetryProtectCursor<Patch.PhotogrammetryProtectRows.Num())return;
    Patch.PhotogrammetryProtectRows.Reset();Patch.PhotogrammetryProtectCursor=0;
    if(Patch.PhotogrammetryDatum.state!=NRPhotogrammetry::DatumState::Ready){
        auto& Retry=Patch.PhotogrammetryDatum;
        const double Now=FPlatformTime::Seconds();const uint64 Revision=PhotogrammetryGroundRevision();
        if(!Retry.Due(Now,Revision))return;
        NRPhotogrammetry::Anchor A[NRPhotogrammetry::MaxAnchors]{};
        int32 N=0,Eligible=0;
        if(Patch.bLidarGeometry||(Regional&&TerrainDatum!=TEXT("WGS84-ellipsoid")))for(const auto& Row:Patch.PhotogrammetryAnchors){
            NRPhotogrammetry::Coord Q{};FVector P;double Z=0.;
            if(N>=NRPhotogrammetry::MaxAnchors||!Parse(Row,Q,nullptr)||!Project(Q,P))continue;
            const NRPhotogrammetry::Bounds Bounds{Q.u,Q.v,Q.u,Q.v};
            if(Patch.PhotogrammetryExclusions.ContainsByPredicate([&](const auto& B){return NRPhotogrammetry::Intersects(B.Bounds,Bounds);}))continue;
            ++Eligible;
            if(Ground(P,Z,true))A[N++]={P.X/100.,P.Y/100.,(Z-P.Z)/100.};
        }
        const bool MixedOfficial=Patch.bOfficialArchiveLidar&&Regional&&TerrainDatum==TEXT("regional-orthometric-transition");
        const auto Shift=MixedOfficial?NRPhotogrammetry::AlignOfficialArchive(A,N):
            Patch.bLidarGeometry?NRPhotogrammetry::AlignLaser(A,N):
            Patch.bPhotoVisualReview?(Regional&&TerrainDatum==TEXT("regional-orthometric-transition")?
                NRPhotogrammetry::AlignMixedRegionalVisual(A,N):NRPhotogrammetry::AlignLocalVisual(Regional&&TerrainDatum==TEXT("JGD-orthometric"),A,N)):
            Patch.bLocalOrthometricPhotos?NRPhotogrammetry::AlignLocalOrthometric(Regional&&TerrainDatum==TEXT("JGD-orthometric"),A,N):
            NRPhotogrammetry::Align(!Regional||TerrainDatum==TEXT("WGS84-ellipsoid"),A,N);
        if(Patch.bLidarGeometry&&N>=NRPhotogrammetry::MinAnchors)
            UE_LOG(LogTemp,Display,TEXT("NightRelay survey controls %d/%d live=%d eligible=%d agreeing=%d median=%.3fm span=%.1fm area=%.1fm2 accepted=%d terrain=%s"),
                Key.X,Key.Y,N,Eligible,Shift.inliers,Shift.median,Shift.span,Shift.area,Shift.verified?1:0,*TerrainDatum);
        Retry.Observe(Shift.verified,N,Eligible,Now,Revision);
        if(Retry.state==NRPhotogrammetry::DatumState::AwaitingTerrain){
            UE_LOG(LogTemp,Display,TEXT("NightRelay %s %d/%d waiting for live ground controls: %d/4 (%d eligible), attempt %d/%d"),
                Patch.bLidarGeometry?TEXT("surveyed laser"):TEXT("photogrammetry"),Key.X,Key.Y,N,Eligible,Retry.attempts,NRPhotogrammetry::DatumMaxProbes);
            return; // keep verified face/atlas bytes and anchors but yield the scheduler
        }
        Patch.PhotogrammetryAnchors.Reset();
        if(Retry.Terminal()){
            for(int32 I=0;I<NRPhotogrammetry::AtlasSlots;++I){Patch.PhotogrammetryDecoded[I]=FNRDecodedGroundPhoto();Patch.PhotogrammetryOpaque[I].Reset();}
            Patch.PhotogrammetryCursor=Num;
            const TCHAR* Why=Retry.state==NRPhotogrammetry::DatumState::NoControls?TEXT("missing independent controls"):
                Retry.state==NRPhotogrammetry::DatumState::Disagrees?TEXT("ground controls disagree or are too clustered"):TEXT("live ground controls unavailable after bounded retries");
            UE_LOG(LogTemp,Warning,TEXT("NightRelay %s %d/%d not drawn: %s (%d/%d)"),
                Patch.bLidarGeometry?TEXT("surveyed laser"):TEXT("photogrammetry"),Key.X,Key.Y,Why,N,Eligible);
            return;
        }
        Patch.PhotogrammetryDatumCm=Shift.shift*100.;
        if(MixedOfficial&&Shift.verified)Patch.OfficialArchiveLiveControls.Append(A,N);
    }
    // Airborne returns are useful observations, not complete solids. Regional
    // reconstruction owns this geometry per building, after the live ground
    // check. Submitting raw, unrelated roof/wall triangles floats fragments.
    if(Regional&&Patch.bLidarGeometry){
        Patch.PhotogrammetryCursor=Num;
        UE_LOG(LogTemp,Display,TEXT("NightRelay surveyed surface input %d/%d: %d triangles available for grounded assemblies"),Key.X,Key.Y,Num);
        return;
    }
    const int32 Budget=NRPhotogrammetry::Quota(ContextFrameMs);
    for(int32 Work=0;Patch.PhotogrammetryCursor<Num&&Work<Budget&&(Work==0||FPlatformTime::Seconds()<Deadline)&&Patch.PhotogrammetryPrepared.Num()<NRPhotogrammetry::UploadFaces;++Work){
        const int32 RowIndex=Patch.PhotogrammetryCursor++;
        if(Patch.bLidarGeometry&&!NRPhotogrammetry::SurveyPhotoColour(
            Patch.LaserColourEvidence==TEXT("provider RGB"),Patch.LaserColourEvidence==TEXT("orthophoto roof color only"),
            RowIndex,Patch.LaserRoofColourFaces)){++Patch.PhotoAppearanceRejected;continue;}
        const auto Row=Patch.PhotogrammetryRows[RowIndex];const TArray<TSharedPtr<FJsonValue>>* Face=nullptr;
        if(!Row.IsValid()||!Row->TryGetArray(Face)||!Face||(Face->Num()!=3&&Face->Num()!=4))continue;
        FPhotogrammetryTriangle T;NRPhotogrammetry::Coord Q[3];NRPhotogrammetry::UV UV[3];double Clearance[3]{};bool Valid=true;
        for(int32 I=0;I<3;++I){if(!Parse((*Face)[I],Q[I],&T.C[I],&UV[I])||!Project(Q[I],T.P[I])){Valid=false;break;}T.P[I].Z+=Patch.PhotogrammetryDatumCm;}
        if(!Valid)continue;
        for(int32 I=0;I<3;++I)T.SourceTriangle[I]={Q[I].u,Q[I].v};
        if(Patch.bPhotoVisualReview){
            if(!Patch.PhotoRoofSemanticRoles.IsValidIndex(RowIndex)){++Patch.PhotoAppearanceRejected;continue;}
            T.RoofReviewRole=Patch.PhotoRoofSemanticRoles[RowIndex];
        }
        const uint8 GroundBits=T.RoofReviewRole>=10?uint8(T.RoofReviewRole-10):uint8(0);
        for(int32 I=0;I<3;++I){
            double Z=0.;if(!Ground(T.P[I],Z)){Valid=false;break;}
            Clearance[I]=(T.P[I].Z-Z)/100.;
            if(GroundBits&(1u<<I)){
                if(FMath::Abs(Clearance[I])>1.8){Valid=false;break;}
                T.P[I].Z=Z+2.;Clearance[I]=.02;
            }
        }
        if(!Valid){++Patch.PhotoAppearanceRejected;continue;}
        T.AboveTerrain=FMath::Max3(Clearance[0],Clearance[1],Clearance[2])>=1.6;
        T.ElevatedRoof=FMath::Min3(Clearance[0],Clearance[1],Clearance[2])>=1.6;
        auto Metric=[](const FVector& V){return NRPhotogrammetry::Point{V.X/100.,V.Y/100.,V.Z/100.};};
        if(Patch.bPhotoVisualReview){
            // A local datum fit elsewhere in the patch is not proof that this
            // photo triangle is a roof. Require classified and connected geometry.
            const double Low=FMath::Min3(Clearance[0],Clearance[1],Clearance[2]);
            const double ReviewFacadeHigh=FMath::Max3(Clearance[0],Clearance[1],Clearance[2]);
            if((T.RoofReviewRole==1&&Low<1.15)||(T.RoofReviewRole==2&&(ReviewFacadeHigh<.25||Low<-.36))||
               (GroundBits!=0&&!NRPhotogrammetry::FacadeReviewGroundMask(T.RoofReviewRole))){++Patch.PhotoAppearanceRejected;continue;}
        }
        if(!NRPhotogrammetry::Accept(Metric(T.P[0]),Metric(T.P[1]),Metric(T.P[2]),Clearance)){++Patch.PhotoAppearanceRejected;continue;}
        // Small uniform depth bias for near-coplanar triangles only.
        // Do not flatten slopes or flip calibrated wall normals upward.
        T.N=FVector::CrossProduct(T.P[1]-T.P[0],T.P[2]-T.P[0]).GetSafeNormal();
        if(T.N.IsNearlyZero())continue;
        if(Patch.bPhotoVisualReview&&((T.RoofReviewRole==1&&FMath::Abs(T.N.Z)<.34)||(T.RoofReviewRole>=2&&FMath::Abs(T.N.Z)>.52))){
            ++Patch.PhotoAppearanceRejected;continue;
        }
        if((Patch.bLidarGeometry&&T.N.Z<-.44)||(T.RoofReviewRole==1&&T.N.Z<0.)){
            Swap(T.P[1],T.P[2]);Swap(T.C[1],T.C[2]);Swap(UV[1],UV[2]);T.N=-T.N;
        }
        if(T.N.Z>.8&&FMath::Abs(Clearance[0])<.18&&FMath::Abs(Clearance[1])<.18&&FMath::Abs(Clearance[2])<.18)
            for(auto& P:T.P)P.Z+=6.; // above near aerial overlay depth bias only
        if(Face->Num()==4&&NRPhotogrammetry::TextureFace(UV)){
            double SlotValue=-1.;const int32 Slot=Number((*Face)[3],SlotValue)?NRPhotogrammetry::AtlasSlot(SlotValue):INDEX_NONE;
            if(Slot>=0){
                T.Slot=Slot;for(int32 I=0;I<3;++I)T.UV[I]=FVector2D(UV[I].u,UV[I].v);
            }
        }
        // A known outline is an alignment aid, not a visibility exclusion.
        // Reserve only an actually registered edge or matching evidenced roof.
        NRPhotogrammetry::Facade AlignedFacade;const FPhotogrammetryProtection* MatchedBuilding=nullptr;int32 Count=0,MatchedWall=INDEX_NONE;bool Covered=false;
        const NRPhotogrammetry::Point Points[]={Metric(T.P[0]),Metric(T.P[1]),Metric(T.P[2])};
        const FVector Mid=(T.P[0]+T.P[1]+T.P[2])/3.;
        const auto FaceBounds=NRPhotogrammetry::Box(Q);
        for(const auto& B:Patch.PhotogrammetryExclusions){
            if(!NRPhotogrammetry::Intersects(B.Bounds,FaceBounds)||B.Side==0.)continue;
            if(B.ObservedRoof&&FMath::Abs(T.N.Z)>.60&&Mid.Z>=B.RoofBottom-35.&&Mid.Z<=B.RoofTop+35.){
                bool Inside=false;
                for(int32 I=0,J=B.Ring.Num()-1;I<B.Ring.Num();J=I++){
                    const auto& U=B.Ring[I];const auto& V=B.Ring[J];
                    if((U.Y>Mid.Y)!=(V.Y>Mid.Y)&&Mid.X<(V.X-U.X)*(Mid.Y-U.Y)/(V.Y-U.Y)+U.X)Inside=!Inside;
                }
                if(Inside){Covered=true;break;}
            }
            for(int32 Side=0;Side<B.Ring.Num();++Side){
                const auto Test=NRPhotogrammetry::AlignFacade(Points,Metric(B.Ring[Side]),
                    Metric(B.Ring[(Side+1)%B.Ring.Num()]),B.Top/100.,B.Side);
                if(!Test.aligned)continue;
                if(Side<32&&(B.CoveredEdges&(1u<<Side))){Covered=true;break;}
                AlignedFacade=Test;MatchedBuilding=&B;MatchedWall=Side;++Count;
            }
            if(Covered)break;
        }
        if(Covered){++Patch.FusionWithheld;continue;}
        if(T.Slot>=0&&T.RoofReviewRole==2){
            const auto& ExactFacadeBits=Patch.PhotogrammetryOpaque[T.Slot];const auto& ExactFacadeAtlas=Patch.PhotogrammetrySize[T.Slot];
            T.bOpaqueOriginalAtlas=NRPhotogrammetry::OpaqueFace(UV,ExactFacadeAtlas.X,ExactFacadeAtlas.Y,ExactFacadeBits.GetData(),ExactFacadeBits.Num());
            const bool SameWallSample=T.bOpaqueOriginalAtlas||(Patch.bOriginalRgbProof&&
                NRPhotogrammetry::SparseFacadeTexels(UV,ExactFacadeAtlas.X,ExactFacadeAtlas.Y,ExactFacadeBits.GetData(),ExactFacadeBits.Num()));
            if(!SameWallSample)T.Slot=INDEX_NONE; // solid original same-face RGB; never transparent
        }
        if(T.Slot>=0&&T.RoofReviewRole!=2&&(Count==1||(!Patch.bOriginalRgbProof&&!Patch.bLidarGeometry))){
            const auto& Mask=Patch.PhotogrammetryOpaque[T.Slot];const auto& Size=Patch.PhotogrammetrySize[T.Slot];
            T.bOpaqueOriginalAtlas=NRPhotogrammetry::OpaqueFace(UV,Size.X,Size.Y,Mask.GetData(),Mask.Num());
        }
        if(NRPhotogrammetry::AppearanceFor(Patch.bLidarGeometry,Patch.bOriginalRgbProof,T.Slot>=0,T.bOpaqueOriginalAtlas)==NRPhotogrammetry::Appearance::Reject){
            ++Patch.PhotoAppearanceRejected;continue;
        }
                const bool Association=!Patch.bLidarGeometry&&!Patch.bPhotoVisualReview&&Count>0;
        const auto Fusion=Association?NRPhotogrammetry::WallFusionFor(Count,MatchedBuilding&&!MatchedBuilding->VerifiedBuildingId.IsEmpty(),
            Patch.PhotogrammetryDatum.state==NRPhotogrammetry::DatumState::Ready&&Patch.PhotoInputViews>=2,
            Patch.bOriginalRgbProof,T.bOpaqueOriginalAtlas,AlignedFacade.maxOff):NRPhotogrammetry::WallFusion::Independent;
        if(Fusion==NRPhotogrammetry::WallFusion::Withhold){++Patch.FusionWithheld;continue;}
        if(Fusion==NRPhotogrammetry::WallFusion::Rgb||Fusion==NRPhotogrammetry::WallFusion::Atlas){
                T.FusedBuildingId=MatchedBuilding->VerifiedBuildingId;T.FusedBuildingSource=MatchedBuilding->BuildingSource;T.FusedWall=MatchedWall;
                T.bFusionRgb=Fusion==NRPhotogrammetry::WallFusion::Rgb;if(T.bFusionRgb)T.Slot=INDEX_NONE;
                for(int32 I=0;I<3;++I)T.P[I]=FVector(AlignedFacade.vertices[I].x*100.,AlignedFacade.vertices[I].y*100.,AlignedFacade.vertices[I].z*100.);
                T.N=FVector(AlignedFacade.outward.x,AlignedFacade.outward.y,0.);
                if(FVector::DotProduct(FVector::CrossProduct(T.P[1]-T.P[0],T.P[2]-T.P[0]),T.N)<0.)
                    {Swap(T.P[1],T.P[2]);Swap(T.C[1],T.C[2]);Swap(T.UV[1],T.UV[2]);}
                T.FacadeOverlay=true;
        }
        Patch.PhotogrammetryPrepared.Add(T);
    }
    auto ClearAtlases=[&](){for(int32 I=0;I<NRPhotogrammetry::AtlasSlots;++I){Patch.PhotogrammetryDecoded[I]=FNRDecodedGroundPhoto();Patch.PhotogrammetryOpaque[I].Reset();}};
    auto FinalAppearance=[&](){
        if(Patch.bLidarGeometry||Patch.bAppearanceLogged)return;
        Patch.bAppearanceLogged=true;
        UE_LOG(LogTemp,Display,TEXT("NightRelay photo appearance z17/%d/%d: registered atlas %d, observed RGB %d, withheld %d"),
            Key.X,Key.Y,Patch.PhotogrammetryTextured,Patch.PhotoObservedRgbFaces,Patch.PhotoAppearanceRejected);
        UE_LOG(LogTemp,Display,TEXT("NightRelay building fusion z17/%d/%d: %d dual-source IDs, atlas faces %d, original RGB faces %d, protected/withheld %d"),Key.X,Key.Y,Patch.FusedBuildingIds.Num(),Patch.FusedWallAtlasFaces,Patch.FusedWallRgbFaces,Patch.FusionWithheld);
        if(Patch.bPhotoVisualReview)UE_LOG(LogTemp,Display,TEXT("NightRelay grounded roof topology z17/%d/%d: %d roof, %d observed wall, %d inferred ground-wall triangles (no collision)"),
            Key.X,Key.Y,Patch.PhotoRecognizedRoofs,Patch.PhotoSeenWalls,Patch.PhotoInferredGroundWalls);
    };
    if(Patch.PhotogrammetryPrepared.IsEmpty()){if(Patch.PhotogrammetryCursor>=Num){ClearAtlases();FinalAppearance();}return;}
    if(Patch.PhotogrammetryPrepared.Num()<NRPhotogrammetry::UploadFaces&&Patch.PhotogrammetryCursor<Num)return;
    if(Patch.bPhotoVisualReview&&(!SurfaceMaterial||SurfaceMaterial->GetBlendMode()!=BLEND_Opaque)){
        UE_LOG(LogTemp,Warning,TEXT("NightRelay refused non-opaque material for photo facades z17/%d/%d"),Key.X,Key.Y);
        Patch.PhotogrammetryPrepared.Reset();Patch.PhotogrammetryCursor=Num;ClearAtlases();FinalAppearance();return;
    }
    if(!Patch.PhotogrammetryMesh.IsValid()){
        if(auto* Mesh=MakeMesh(GetWorld())){
            Mesh->SetCastShadow(false);Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);Patch.PhotogrammetryMesh=Mesh;
        }else{Patch.PhotogrammetryPrepared.Reset();Patch.PhotogrammetryCursor=Num;return;}
    }
    auto* Mesh=Patch.PhotogrammetryMesh.Get();
    if(!Mesh||Patch.PhotogrammetrySection>=NRPhotogrammetry::MaxSections){Patch.PhotogrammetryPrepared.Reset();Patch.PhotogrammetryCursor=Num;return;}
    // Install at most one new texture per selected game frame. Holding the
    // prepared faces for the second slot keeps the RGB fallback intact without
    // stealing two upload budgets or binding unverified bytes.
    int32 Uploads=0;
    for(int32 Slot=0;Slot<NRPhotogrammetry::AtlasSlots;++Slot){
        auto& Pixels=Patch.PhotogrammetryDecoded[Slot];
        if(Patch.PhotogrammetryMaterials[Slot].IsValid()||Pixels.Pixels.IsEmpty()||
           !Patch.PhotogrammetryPrepared.ContainsByPredicate([Slot](const auto& T){return T.Slot==Slot;}))continue;
        if(Uploads++>0)return;
        if(auto* Tex=UploadPhotoPixels(Pixels.Pixels,Pixels.Width,Pixels.Height))
            if(auto* MID=UMaterialInstanceDynamic::Create(SurfaceMaterial,Mesh)){
                Tex->AddressX=Tex->AddressY=TA_Clamp;Tex->Filter=TF_Bilinear;Tex->UpdateResource();
                MID->SetTextureParameterValue(TEXT("Photo"),Tex);MID->SetScalarParameterValue(TEXT("PhotoWeight"),1.);
                MID->SetScalarParameterValue(TEXT("PhotoMaskWeight"),1.);
                MID->SetScalarParameterValue(TEXT("PhotoColorSupport"),float(NRComposite::PhotoColorSupport(Hour)*.8));
                // Hold the material during a staged second-slot upload. These
                // reserved material slots have no corresponding mesh sections.
                Mesh->SetMaterial(NRPhotogrammetry::MaxSections+Slot,MID);Patch.PhotogrammetryMaterials[Slot]=MID;
            }
        Pixels=FNRDecodedGroundPhoto();
    }
    // Keep a dedicated, explicitly RGB-only opaque instance, separate from
    // the shared terrain/atlas settings. A failed upload still uses proven
    // per-vertex photo RGB, not the template texture.
    auto* RgbMaterial=Patch.PhotogrammetryRgbMaterial.Get();
    if(!RgbMaterial){
        RgbMaterial=UMaterialInstanceDynamic::Create(SurfaceMaterial,Mesh);
        if(!RgbMaterial)return;
        RgbMaterial->SetScalarParameterValue(TEXT("PhotoWeight"),0.);
        RgbMaterial->SetScalarParameterValue(TEXT("PhotoMaskWeight"),0.);
        RgbMaterial->SetScalarParameterValue(TEXT("PhotoColorSupport"),0.);
        Mesh->SetMaterial(NRPhotogrammetry::MaxSections+NRPhotogrammetry::AtlasSlots,RgbMaterial);
        Patch.PhotogrammetryRgbMaterial=RgbMaterial;
    }
    FNRMeshData Groups[NRPhotogrammetry::AtlasSlots+1];
    for(const auto& T:Patch.PhotogrammetryPrepared){
        const bool AtlasReady=T.Slot>=0&&T.Slot<NRPhotogrammetry::AtlasSlots&&Patch.PhotogrammetryMaterials[T.Slot].IsValid();
        const auto Appearance=NRPhotogrammetry::AppearanceFor(Patch.bLidarGeometry,Patch.bOriginalRgbProof,AtlasReady,T.bOpaqueOriginalAtlas);
        if(Appearance==NRPhotogrammetry::Appearance::Reject){++Patch.PhotoAppearanceRejected;continue;}
        const bool Mapped=Appearance==NRPhotogrammetry::Appearance::OriginalAtlas;
        if(T.FacadeOverlay&&!Mapped&&!T.bFusionRgb)continue; // keep registered wall on late upload failure
                if(T.FacadeOverlay){
            ++Patch.PhotogrammetryFacade;
            if(Mapped)++Patch.FusedWallAtlasFaces;else ++Patch.FusedWallRgbFaces;
            if(!Patch.FusedBuildingIds.Contains(T.FusedBuildingId)){
                Patch.FusedBuildingIds.Add(T.FusedBuildingId);
                if(Patch.FusedBuildingIds.Num()<=12)
                    UE_LOG(LogTemp,Display,TEXT("NightRelay dual-source building %s wall %d, geometry=%s, photo=%s (%s), source=%s"),
                        *T.FusedBuildingId,T.FusedWall,*T.FusedBuildingSource,*Patch.PhotogrammetryId.Left(12),
                        Mapped?TEXT("opaque original atlas"):TEXT("original RGB vertices"),*Patch.PhotogrammetryCredit);
            }
        }
        if(!Patch.bPhotoVisualReview&&T.AboveTerrain){
            if(T.ElevatedRoof&&FMath::Abs(T.N.Z)>=.62){Patch.ObservedRoofMask.MarkTriangle(T.SourceTriangle);++Patch.SourceRoofTriangles;}
            if(FMath::Abs(T.N.Z)<=.42){Patch.ObservedWallMask.MarkTriangle(T.SourceTriangle);++Patch.SourceWallTriangles;}
        }
        if(T.RoofReviewRole==1)++Patch.PhotoRecognizedRoofs;
        else if(T.RoofReviewRole==2)++Patch.PhotoSeenWalls;
        else if(T.RoofReviewRole>=10)++Patch.PhotoInferredGroundWalls;
        if(!Mapped&&!Patch.bLidarGeometry&&T.RoofReviewRole<10)++Patch.PhotoObservedRgbFaces;
        auto& Data=Groups[Mapped?T.Slot+1:0];
        const int32 K=Data.V.Num();const FVector Tangent=(T.P[1]-T.P[0]).GetSafeNormal();
        for(int32 I=0;I<3;++I)Data.Vertex(T.P[I],T.N,Mapped?T.UV[I]:FVector2D::ZeroVector,T.C[I],Tangent);
        Data.I.Append({K,K+2,K+1}); // UE clockwise; keep observed oriented normal
    }
    const int32 PreviousDrawn=Patch.PhotogrammetryDrawn;
    for(int32 Group=0;Group<=NRPhotogrammetry::AtlasSlots&&Patch.PhotogrammetrySection<NRPhotogrammetry::MaxSections;++Group){
        auto& Data=Groups[Group];if(Data.I.IsEmpty())continue;
        const int32 S=Patch.PhotogrammetrySection++;
        Data.Section(Mesh,S,false);
        Mesh->SetMaterial(S,Group?static_cast<UMaterialInterface*>(Patch.PhotogrammetryMaterials[Group-1].Get()):static_cast<UMaterialInterface*>(RgbMaterial));
        Patch.PhotogrammetryDrawn+=Data.I.Num()/3;
        if(Group)Patch.PhotogrammetryTextured+=Data.I.Num()/3;
        // Estimated wall color is never counted as an observed facade pixel.
    }
    if(PreviousDrawn==0&&Patch.PhotogrammetryDrawn>0)UE_LOG(LogTemp,Display,TEXT("NightRelay %s visual mesh %d/%d: %d committed triangles, datum shift %.3f m, id %s, source %s"),
        Patch.bLidarGeometry?TEXT("surveyed laser"):Patch.bPhotoVisualReview?TEXT("photo review (unverified height/no collision)"):TEXT("photogrammetry"),Key.X,Key.Y,Patch.PhotogrammetryDrawn,Patch.PhotogrammetryDatumCm/100.,*Patch.PhotogrammetryId.Left(12),*Patch.PhotogrammetryCredit);
    if(Patch.PhotogrammetryCursor>=Num){ClearAtlases();FinalAppearance();}
    Patch.PhotogrammetryPrepared.Reset();
}
void ANRGameMode::BuildCompositeBatch(FIntPoint Key,FCompositePatch& Patch,APawn* Pawn){
    const bool Regional=!bEarthPreview;
#if NR_WITH_CESIUM
    auto* Geo=Cast<ACesiumGeoreference>(EarthGeo.Get());if(!Regional&&(!Geo||!EarthTerrain))return;
#else
    if(!Regional)return;
#endif
    if(!Pawn||(Regional&&!HasTerrain())||(Patch.Cursor>=Patch.Rows.Num()&&Patch.SurfaceCursor>=Patch.SurfaceRows.Num()&&Patch.CanopyCursor>=Patch.CanopyRows.Num()&&Patch.StreetCursor>=Patch.StreetRows.Num()))return;
    const bool SurveyDatumOK=!Regional||TerrainDatum==TEXT("WGS84-ellipsoid");
    const NRComposite::Patch Cell{Key.X,Key.Y};FNRMeshData Roof,Plain,FacadePhoto,RPCData[4];
    TMap<UMaterialInterface*,FNRMeshData> Batches,ContactBatches;
    TArray<TWeakObjectPtr<UProceduralMeshComponent>> NewContactOwners;
    auto QueueBatch=[&](FNRMeshData& Data,UMaterialInterface* Mat,bool Contact=false){
        if(Data.I.IsEmpty()||!IsValid(Mat))return false;
        (Contact?ContactBatches:Batches).FindOrAdd(Mat).Append(MoveTemp(Data));return true;
    };
    const double Deadline=FPlatformTime::Seconds()+Pacing.Slice(.0015,.00043);
    FCollisionQueryParams Query(SCENE_QUERY_STAT(NRCompositeFoundation),true,Pawn);
    auto Project=[&](double X,double Y,double Z,FVector& Out){
        if(Regional){const auto P=NRComposite::RegionalXY(Cell,X,Y,CenterX,CenterY,RegionSize*100./TileWidth,RegionSize*50.-200.);Out=FVector(P.north,P.east,(Z-ReferenceHeight)*100.);return P.valid&&!Out.ContainsNaN();}
#if NR_WITH_CESIUM
        const FVector2D LL=LatLon((Key.X+X)/8.,(Key.Y+Y)/8.);
        Out=Geo->TransformLongitudeLatitudeHeightPositionToUnreal(FVector(LL.Y,LL.X,Z));return !Out.ContainsNaN();
#else
        return false;
#endif
    };
    auto IsGround=[&](const FHitResult& Hit){
        if(!Regional)return Hit.GetActor()==EarthTerrain.Get();
        for(const auto& Pair:TerrainTiles)if(Pair.Value.Get()==Hit.GetComponent())return true;
        return false;
    };
    FVector2D PlacementOrigin=FVector2D::ZeroVector,PlacementTarget=FVector2D::ZeroVector;
    double PlacementScale=1.;
    auto At=[&](double X,double Y,double Z){
        FVector P(0,0,0);if(!Project(X,Y,Z,P))return FVector(std::numeric_limits<double>::quiet_NaN());
        const FVector2D Shifted=PlacementTarget+(FVector2D(P)-PlacementOrigin)*PlacementScale;
        return FVector(Shifted,P.Z);
    };
    for(int32 Count=0;Patch.Cursor<Patch.Rows.Num()&&Count<NRComposite::FrameQuota(ContextFrameMs)&&(Count==0||FPlatformTime::Seconds()<Deadline);++Count){
        PlacementOrigin=PlacementTarget=FVector2D::ZeroVector;PlacementScale=1.;
        const int32 OldShaped=Patch.Shaped,OldPyramids=Patch.Pyramids,OldFacade=Patch.FacadePhotoCount;const auto Row=Patch.Rows[Patch.Cursor];const TSharedPtr<FJsonObject>* O=nullptr;const TArray<TSharedPtr<FJsonValue>> *Ring=nullptr,*Tri=nullptr,*Center=nullptr;double Height=0;FString Provenance,RoofHex;
        if(!Row.IsValid()||!Row->TryGetObject(O)||!O||!O->IsValid()||!(*O)->TryGetNumberField(TEXT("height"),Height)||!FMath::IsFinite(Height)||Height<1||Height>1000||!(*O)->TryGetStringField(TEXT("provenance"),Provenance)||(Provenance!=TEXT("nightrelay:building-recovery")&&Provenance!=TEXT("aerial:roof-estimate")&&Provenance!=TEXT("overture:roof-height-estimate")&&Provenance!=TEXT("gsi:roof-height-estimate")&&Provenance!=TEXT("overture:floor-estimate")&&Provenance!=TEXT("plateau:measuredHeight")&&Provenance!=TEXT("overture:height")&&(Provenance!=TEXT("gba:height")||FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_NONCOMMERCIAL"))==TEXT("0")))||!(*O)->TryGetArrayField(TEXT("ring"),Ring)||Ring->Num()<3||Ring->Num()>NRComposite::MaxRing||!(*O)->TryGetArrayField(TEXT("triangles"),Tri)||Tri->Num()!=3*(Ring->Num()-2)||!(*O)->TryGetArrayField(TEXT("center"),Center)||Center->Num()!=2){++Patch.Cursor;continue;}
        double U=0,V=0;if(!(*Center)[0]->TryGetNumber(U)||!(*Center)[1]->TryGetNumber(V)||!NRComposite::Owns(U,V)){++Patch.Cursor;continue;}
        NRCityArchitecture::FPlan PatchPlan;
        const bool HasPatchPlan=Regional&&Ring&&PatchPlan.Read(**O,Ring->Num());
        FString GeometryEvidence;(*O)->TryGetStringField(TEXT("roofEvidence"),GeometryEvidence);
        const bool ExplicitRoof=GeometryEvidence==TEXT("lidar-fit");
        const bool CalibratedRoof=GeometryEvidence==TEXT("calibrated-roof-fit");
        const bool Registered=Patch.FacadeAtlas.IsValid()&&(*O)->HasField(TEXT("facades"));
        const bool RPC=((*O)->HasField(TEXT("rpcWalls"))||(*O)->HasField(TEXT("rpcRoof")))&&
            (Patch.RPCAtlas[0].IsValid()||Patch.RPCAtlas[1].IsValid()||Patch.RPCAtlas[2].IsValid()||Patch.RPCAtlas[3].IsValid());
        const bool Recovery=Provenance==TEXT("nightrelay:building-recovery");
        const bool AuditedStreetRow=Recovery&&(*O)->HasField(TEXT("streetFacade"));
        if(AuditedStreetRow)UE_LOG(LogTemp,Display,TEXT("NightRelay registered facade candidate z17/%d/%d at %.5f,%.5f height %.2f"),Key.X,Key.Y,U,V,Height);
        bool Provisional=false, ProvisionalTone=false, MapOutlineFallback=false, MapOutlineAdmitted=false; bool RecoveryImage=false,RecoveryTexture=false,RecoveryCurrentRoofPhoto=false,RecoveredWallsOnly=false,RelativePhotoRoof=false;uint32 RecoveryCoveredEdges=0;
        NRComposite::RGB WallTint;
        double RoofDatumHeight=Height,MeasuredRise=0.;bool PhotoLaserFit=false,SurveyAssembly=false;
        FString GroundedBasis;
        NRRecovery::Height GroundedHeight=NRRecovery::Height::Invalid;
        if(Recovery){
            const bool PhotoWork=Patch.PhotogrammetryCursor<Patch.PhotogrammetryRows.Num()||!Patch.PhotogrammetryPrepared.IsEmpty();
            if(PhotoWork){Patch.RecoveryDeferred.Add(Row);++Patch.Cursor;continue;}
            Patch.RecoveryVisited.Add(Row.Get());
            bool Marked=false,Visual=false;FString Vol,HeightProof,Color;
            (*O)->TryGetBoolField(TEXT("recoveredBuilding"),Marked);(*O)->TryGetBoolField(TEXT("visualOnly"),Visual);
            (*O)->TryGetStringField(TEXT("volumeEvidence"),Vol);(*O)->TryGetStringField(TEXT("heightEvidence"),HeightProof);
            (*O)->TryGetStringField(TEXT("facadeColor"),Color);WallTint=NRComposite::Hex(*Color,Color.Len());
            (*O)->TryGetStringField(TEXT("roofColor"),RoofHex);const bool HasRoofColor=NRComposite::Hex(*RoofHex,RoofHex.Len()).valid;
            (*O)->TryGetBoolField(TEXT("roofImageEvidence"),RecoveryImage);
            (*O)->TryGetBoolField(TEXT("roofTextureEligible"),RecoveryTexture);
            const bool CurrentPhoto=Patch.Grid==2&&Patch.Photo.IsValid()&&PhotoHex(Patch.PhotoId);
            const auto Proof=NRRecovery::Evidence(Patch.bCurrentRoofPhotoProof,Patch.bVerifiedRoofTint,
                RecoveryImage,RecoveryTexture,CurrentPhoto);
            using RH=NRRecovery::Height;using RR=NRRecovery::Roof;
            const RH HeightSource=HeightProof==TEXT("cast-shadow-estimate")?RH::ShadowEstimate:
                HeightProof==TEXT("photo-footprint-estimate")?RH::PhotoEstimate:
                HeightProof==TEXT("mapped-floor-estimate")?RH::Floors:HeightProof==TEXT("mapped-height-attribute")?RH::MappedHeight:
                HeightProof==TEXT("relative-lidar-envelope")?RH::RelativeLaser:RH::Invalid;
            const RR RoofSource=(ExplicitRoof||CalibratedRoof)?RR::LaserFit:GeometryEvidence==TEXT("orthophoto-roof-color")?RR::PhotoColor:
                GeometryEvidence==TEXT("orthophoto-roof-ridge")?RR::PhotoRidge:RR::Invalid;
            const bool LidarRecovery=Vol==TEXT("mapped-footprint-relative-lidar");
            Provisional=Regional&&Marked&&Visual&&Vol==TEXT("mapped-footprint-provisional-envelope-v1")&&
                GeometryEvidence==TEXT("provisional-unobserved-roof-shape")&&HasRoofColor&&WallTint.valid&&
                ((HeightProof==TEXT("provisional-default-height")&&FMath::Abs(Height-3.1)<.001)||
                ((HeightSource==RH::MappedHeight||HeightSource==RH::Floors)&&Height>=2.2&&Height<=95.));
            // Only replace the explicitly unobserved envelope after admitting
            // the original receipt. Preserve every measured height datum.
            if(HasPatchPlan&&Provisional&&HeightProof==TEXT("provisional-default-height")&&
                !Registered&&!RPC&&!AuditedStreetRow&&!ExplicitRoof&&!CalibratedRoof){
                Height=PatchPlan.EstimatedHeight();
                RoofDatumHeight=Height;
            }
            ProvisionalTone=Provisional&&Proof.colour;
            // A photo-colour receipt must not decide whether an independently
            // mapped footprint and mapped/floor-derived height exist.
            const bool MappedBasis=Regional&&Marked&&Visual&&Vol==TEXT("mapped-footprint-optical-roof")&&!LidarRecovery&&
                (HeightSource==RH::MappedHeight||HeightSource==RH::Floors)&&Height>=2.4&&Height<=95.&&WallTint.valid;
            const bool PhotoShapeEligible=NRRecovery::Eligible(Marked,Visual,Vol==TEXT("mapped-footprint-optical-roof"),LidarRecovery,
                 Proof.colour,HeightSource,RoofSource,Height,HasRoofColor,WallTint.valid);
            MapOutlineFallback=MappedBasis&&GeometryEvidence==TEXT("orthophoto-roof-color")&&!ExplicitRoof&&!CalibratedRoof&&!Registered&&!RPC;
            const bool NoCurrentPhoto=MapOutlineFallback&&!PhotoShapeEligible;
            if(NoCurrentPhoto){Provisional=true;ProvisionalTone=false;MapOutlineAdmitted=true;
                UE_LOG(LogNightRelayWorld,Verbose,TEXT("NightRelay missing building audit z17/%d/%d row %d: independent mapped geometry retained without current roof image"),Key.X,Key.Y,Patch.Cursor);}
            if(!Provisional&&!PhotoShapeEligible){UE_LOG(LogNightRelayWorld,Verbose,TEXT("NightRelay missing building audit z17/%d/%d row %d: evidence rejected"),Key.X,Key.Y,Patch.Cursor);++Patch.Cursor;continue;}
            (*O)->TryGetBoolField(TEXT("observedRoofOnSite"),RecoveredWallsOnly);
            if(RecoveredWallsOnly&&!LidarRecovery){++Patch.Cursor;continue;}
            GroundedHeight=HeightSource;
            (*O)->TryGetStringField(TEXT("groundedWallEvidence"),GroundedBasis);
            if(NoCurrentPhoto)GroundedBasis=TEXT("terrain-outline-provisional-v1");
            const TArray<TSharedPtr<FJsonValue>>* SiteEdges=nullptr;
            if((*O)->TryGetArrayField(TEXT("observedWallEdges"),SiteEdges)&&SiteEdges&&SiteEdges->Num()<=Ring->Num()){
                bool ValidEdges=true;
                for(const auto& Item:*SiteEdges){
                    double Wall=0.;
                    if(!Item.IsValid()||!Item->TryGetNumber(Wall)||!FMath::IsFinite(Wall)||Wall<0.||Wall>=Ring->Num()||Wall!=int32(Wall)){ValidEdges=false;break;}
                    RecoveryCoveredEdges|=1u<<int32(Wall);
                }
                if(!ValidEdges){++Patch.Cursor;continue;}
            }
            RecoveryCurrentRoofPhoto=Proof.colour&&!NoCurrentPhoto;
            RecoveryTexture=Proof.texture&&!NoCurrentPhoto;
            if(ExplicitRoof&&LidarRecovery&&RecoveredWallsOnly&&(Proof.colour||Regional)){
                const TSharedPtr<FJsonObject>* Fit=nullptr;
                FString FitMethod;double Peak=0.,Samples=0.,Residual=0.;
                if((*O)->TryGetObjectField(TEXT("ridgeMeasured"),Fit)&&Fit&&Fit->IsValid()&&
                    (*Fit)->TryGetStringField(TEXT("method"),FitMethod)&&FitMethod==TEXT("measured-shape-photo-ridge-v1")&&Proof.colour&&
                    (*Fit)->TryGetNumberField(TEXT("peakM"),Peak)&&(*Fit)->TryGetNumberField(TEXT("rise"),MeasuredRise)&&
                    (*Fit)->TryGetNumberField(TEXT("samples"),Samples)&&(*Fit)->TryGetNumberField(TEXT("residualM"),Residual)&&
                    NRRecovery::MeasuredRidge(Height,Peak,MeasuredRise,Samples,Residual)){
                    RoofDatumHeight=Peak;PhotoLaserFit=true;
                }
            }
            if(Regional&&ExplicitRoof&&LidarRecovery&&RecoveredWallsOnly&&Patch.bLidarGeometry&&
                Patch.PhotogrammetryDatum.state==NRPhotogrammetry::DatumState::Ready){
                const TSharedPtr<FJsonObject>* Plane=nullptr;
                double Peak=0.,SlopeRise=0.,Samples=0.,Residual=0.,Coverage=0.;FString Method;
                if(!PhotoLaserFit&&(*O)->TryGetObjectField(TEXT("surveyPlane"),Plane)&&Plane&&Plane->IsValid()&&
                    (*Plane)->TryGetStringField(TEXT("method"),Method)&&Method==TEXT("locally-surveyed-roof-plane-v1")&&
                    (*Plane)->TryGetNumberField(TEXT("peakM"),Peak)&&(*Plane)->TryGetNumberField(TEXT("rise"),SlopeRise)&&
                    (*Plane)->TryGetNumberField(TEXT("samples"),Samples)&&(*Plane)->TryGetNumberField(TEXT("residualM"),Residual)&&
                    (*Plane)->TryGetNumberField(TEXT("coverage"),Coverage)&&
                    NRRecovery::MeasuredPlane(Height,Peak,SlopeRise,Samples,Residual,Coverage)){
                    RoofDatumHeight=Peak;MeasuredRise=SlopeRise;PhotoLaserFit=true;
                }
                SurveyAssembly=PhotoLaserFit;
            }
            RecoveryImage=RecoveryTexture&&((RoofSource!=RR::LaserFit&&!RecoveredWallsOnly)||PhotoLaserFit);
            const auto LL=LatLon((Key.X+U)/8.,(Key.Y+V)/8.);double Depth=0.,Lake=0.;bool Ocean=false;
            if((WaterBed(LL,Depth,&Ocean)&&Ocean)||LakeReference(LL,Lake,Depth)){UE_LOG(LogNightRelayWorld,Verbose,TEXT("NightRelay missing building audit z17/%d/%d row %d: mapped water"),Key.X,Key.Y,Patch.Cursor);++Patch.Cursor;continue;}
        }else if(NRObservation::AppearanceFor(Registered,RPC)==NRObservation::Appearance::Outline&&!ExplicitRoof){++Patch.Cursor;continue;}
        const bool PhotoOnly=Provenance==TEXT("aerial:roof-estimate");
        const bool Optical=PhotoOnly||Provenance==TEXT("overture:roof-height-estimate")||Provenance==TEXT("gsi:roof-height-estimate");
        if(Optical){
            bool Visual=false;FString Evidence,HeightEvidence;
            if(!(*O)->TryGetStringField(TEXT("volumeEvidence"),Evidence))(*O)->TryGetStringField(TEXT("roofEvidence"),Evidence);
            (*O)->TryGetStringField(TEXT("heightEvidence"),HeightEvidence);
            const bool Confirmed=(*O)->TryGetBoolField(TEXT("visualOnly"),Visual)&&Visual&&
                (PhotoOnly?Evidence==TEXT("optical-roof-candidate"):
                 Evidence==TEXT("mapped-footprint-optical-roof")||Evidence==TEXT("mapped-footprint-height-prior"));
            const auto Mode=PhotoOnly?NRComposite::HeightSource::PhotoOnly:
                HeightEvidence==TEXT("relative-lidar-envelope")?NRComposite::HeightSource::RelativeLaser:
                HeightEvidence==TEXT("single-rpc-outline-estimate")?NRComposite::HeightSource::SingleOutline:
                Evidence==TEXT("mapped-footprint-optical-roof")?NRComposite::HeightSource::MappedPhoto:NRComposite::HeightSource::MappedOutline;
            if(!NRComposite::BuildVisual(Height,Mode,Confirmed,Patch.Grid==2&&Patch.Photo.IsValid())){++Patch.Cursor;continue;}
            // Optical guesses never override independently mapped water.
            const auto LL=LatLon((Key.X+U)/8.,(Key.Y+V)/8.);double Depth=0.,Lake=0.;bool Ocean=false;
            if((WaterBed(LL,Depth,&Ocean)&&Ocean)||LakeReference(LL,Lake,Depth)){UE_LOG(LogNightRelayWorld,Verbose,TEXT("NightRelay missing building audit z17/%d/%d row %d: mapped water"),Key.X,Key.Y,Patch.Cursor);++Patch.Cursor;continue;}
        }
        (*O)->TryGetStringField(TEXT("roofColor"),RoofHex);
        if(Provisional&&!ProvisionalTone)RoofHex=TEXT("#74716a"); const auto RC=NRComposite::Hex(*RoofHex,RoofHex.Len());
        const auto RoofColor=RC.valid?FLinearColor::FromSRGBColor(FColor(uint8(RC.r),uint8(RC.g),uint8(RC.b))):FLinearColor(.32f,.32f,.30f,1);
        double Pyramid=0;(*O)->TryGetNumberField(TEXT("pyramid"),Pyramid);if(!FMath::IsFinite(Pyramid)||Pyramid<=0||Pyramid>=Height-.5)Pyramid=0;
        NRComposite::RoofRegistration Registration;
        const TArray<TSharedPtr<FJsonValue>>* RoofOffset=nullptr;FString RegistrationKind;
        double East=0.,South=0.,Shift=0.,Edges=0.;
        if(!PhotoOnly&&Patch.Grid==2&&PhotoHex(Patch.PhotoId)&&
           (*O)->TryGetStringField(TEXT("orthoRoofEvidence"),RegistrationKind)&&RegistrationKind==TEXT("orthophoto-roof-perimeter-v1")&&
           (*O)->TryGetArrayField(TEXT("orthoRoofOffset"),RoofOffset)&&RoofOffset&&RoofOffset->Num()==2&&
           (*RoofOffset)[0].IsValid()&&(*RoofOffset)[1].IsValid()&&(*RoofOffset)[0]->TryGetNumber(East)&&(*RoofOffset)[1]->TryGetNumber(South)&&
           (*O)->TryGetNumberField(TEXT("orthoRoofShiftM"),Shift)&&(*O)->TryGetNumberField(TEXT("orthoRoofEdgeCount"),Edges)){
            const auto MidLat=LatLon((Key.X+.5)/8.,(Key.Y+.5)/8.).X;
            const double PatchMetres=40075016.68557849*FMath::Cos(FMath::DegreesToRadians(MidLat))/NRComposite::Extent;
            Registration=NRComposite::CheckRoofRegistration(true,East,South,PatchMetres,Shift,Edges);
        }
        auto ImageUV=[&](int32 Grid,double X,double Y){return NRComposite::RoofImageUV(Cell,Grid,X,Y,Registration);};
        TArray<FVector2D> UVs,Coords;TArray<FVector> Bases,Tops;TArray<int32> Indices;bool Valid=true,Color=Patch.Photo.IsValid()&&(Patch.Grid==2||!RC.valid)&&(!Recovery||RecoveryImage);double MinH=1.e9,MaxH=-1.e9;
        // Reference terrain is the only authority for foundations. Use ellipsoid
        // altitude and transform each geographic vertex, not an approximate flat map scale.
        for(const auto& Value:*Ring){const TArray<TSharedPtr<FJsonValue>>* A=nullptr;double X=0,Y=0;if(!Value.IsValid()||!Value->TryGetArray(A)||A->Num()!=2||!(*A)[0]->TryGetNumber(X)||!(*A)[1]->TryGetNumber(Y)||!FMath::IsFinite(X)||!FMath::IsFinite(Y)||X< -1||X>2||Y< -1||Y>2){Valid=false;break;}
            FVector Base;double GroundZ=0;
            if(Regional){if(!Project(X,Y,ReferenceHeight,Base)){Valid=false;break;}Base.Z=GroundHeight(Base.X,Base.Y,true);GroundZ=ReferenceHeight+Base.Z/100.;}
#if NR_WITH_CESIUM
            else{const auto Above=At(X,Y,12000),Below=At(X,Y,-12000);FHitResult H;if(!GetWorld()->LineTraceSingleByChannel(H,Above,Below,ECC_Visibility,Query)||!IsGround(H)){Valid=false;break;}const auto Ground=Geo->TransformUnrealPositionToLongitudeLatitudeHeight(H.ImpactPoint);if(Ground.ContainsNaN()){Valid=false;break;}Base=H.ImpactPoint;GroundZ=Ground.Z;}
#endif
            MinH=FMath::Min(MinH,GroundZ);MaxH=FMath::Max(MaxH,GroundZ);Bases.Add(Base);Coords.Add(FVector2D(X,Y));const auto P=ImageUV(Patch.Grid,X,Y);Color=Color&&P.valid();UVs.Add(FVector2D(P.u,P.v));
        }
        if(!Valid){if(!Patch.bRetried)Patch.Deferred.Add(Row);++Patch.Cursor;continue;} // no guessed foundations; retry once after terrain settles
        FString OriginalRingKey;
        if(Regional&&Bases.Num()>=3){
            TArray<FVector2D> Outline;Outline.Reserve(Bases.Num());
            for(const auto& Base:Bases){Outline.Add(FVector2D(Base));PlacementOrigin+=Outline.Last();}
            PlacementOrigin/=Bases.Num();
            OriginalRingKey=RegionalBuildingKey(Outline,Height,Provenance);
            if(!ResolveBuildingGroundRoads(Outline,PlacementOrigin,Height*100.)){++Patch.Cursor;continue;}
            for(const auto& XY:Outline)PlacementTarget+=XY;
            PlacementTarget/=Outline.Num();
            double OldLength=0.,NewLength=0.;
            for(int32 I=0;I<Outline.Num();++I){
                OldLength+=(FVector2D(Bases[I])-PlacementOrigin).SizeSquared();
                NewLength+=(Outline[I]-PlacementTarget).SizeSquared();
            }
            PlacementScale=OldLength>1.?FMath::Sqrt(NewLength/OldLength):1.;
            if((PlacementTarget-PlacementOrigin).SizeSquared()>.01||PlacementScale<.99999){
                MinH=1.e12;MaxH=-1.e12;
                for(int32 I=0;I<Bases.Num();++I){
                    const auto& P=Outline[I];const double Z=GroundHeight(P.X,P.Y,true);
                    Bases[I]=FVector(P,Z);
                    MinH=FMath::Min(MinH,ReferenceHeight+Z*.01);MaxH=FMath::Max(MaxH,ReferenceHeight+Z*.01);
                }
            }
        }
        if(Regional&&ExplicitRoof&&Patch.bOfficialArchiveLidar&&Patch.OfficialArchiveLiveControls.Num()>0){
            FVector Mid=FVector::ZeroVector;for(const auto& Base:Bases)Mid+=Base;
            Mid/=Bases.Num()*100.;
            if(!NRPhotogrammetry::OfficialArchiveFootprint(Patch.OfficialArchiveLiveControls.GetData(),Patch.OfficialArchiveLiveControls.Num(),Mid.X,Mid.Y)){
                ++Patch.RecoveryProtected;++Patch.Cursor;continue;
            }
        }
        // Reject implausible foundation relief instead of burying roofs or stretching walls.
        if(MaxH-MinH>FMath::Min(Height*.5,10.)){
            // A wide provisional footprint can cross a small slope while its
            // separately observed facade still follows a flat local stretch.
            // Never waive the global foundation check for surveyed geometry,
            // for tall unknown buildings, or without evidence at this exact edge.
            bool LocalTerrainGround=false;
            if(Regional&&Provisional&&Height<=4.5&&MaxH-MinH<=FMath::Min(2.15,Height*.70)){
                int32 SupportedEdges=0;
                for(int32 K=0;K<Bases.Num();++K){
                    const FVector A=Bases[K],B=Bases[(K+1)%Bases.Num()];
                    if(FVector::Dist2D(A,B)<170.)continue;
                    double Low=FMath::Min(A.Z,B.Z),High=FMath::Max(A.Z,B.Z);bool ValidGround=true;
                    for(int32 S=1;S<4;++S){
                        const FVector P=FMath::Lerp(A,B,S*.25);
                        const double Z=GroundHeight(P.X,P.Y,true);
                        if(!FMath::IsFinite(Z)){ValidGround=false;break;}
                        Low=FMath::Min(Low,Z);High=FMath::Max(High,Z);
                    }
                    if(ValidGround&&High-Low<=75.)++SupportedEdges;
                }
                LocalTerrainGround=SupportedEdges>=2;
                if(LocalTerrainGround)UE_LOG(LogNightRelayWorld,Verbose,TEXT("NightRelay independent local foundation z17/%d/%d row %d: %d terrain-supported edges"),Key.X,Key.Y,Patch.Cursor,SupportedEdges);
            }
            if(!LocalTerrainGround){UE_LOG(LogNightRelayWorld,Verbose,TEXT("NightRelay missing building audit z17/%d/%d row %d: unsafe terrain relief %.2f m"),Key.X,Key.Y,Patch.Cursor,MaxH-MinH);++Patch.Cursor;continue;}
        }
        // Source-counted floors can support an approximate visual only. They
        // never register as measured geometry or replace collision components.
        const bool FloorEstimate=Provenance==TEXT("overture:floor-estimate");
        const bool EstimateOnly=Optical||FloorEstimate||Recovery;
        if(PhotoOnly&&(!Color||MaxH-MinH>FMath::Min(2.8,Height*.45))){++Patch.Cursor;continue;}
        if(Optical&&!PhotoOnly&&MaxH-MinH>FMath::Min(4.,Height*.5)){++Patch.Cursor;continue;}
        bool SupportedHouseHeight=false;
        if(FloorEstimate){
            const TSharedPtr<FJsonObject>* ReliefProof=nullptr;
            FString ReliefSource;double RelativeHeight=0.,RoofCells=0.,GroundCells=0.,HeightStep=0.;
            SupportedHouseHeight=RPC&&(*O)->TryGetObjectField(TEXT("rpcHouseHeight"),ReliefProof)&&ReliefProof&&ReliefProof->IsValid()&&
               (*ReliefProof)->TryGetStringField(TEXT("source"),ReliefSource)&&ReliefSource==TEXT("rpc-local-roof-ground-3plus-v1")&&
               (*ReliefProof)->TryGetNumberField(TEXT("relativeM"),RelativeHeight)&&(*ReliefProof)->TryGetNumberField(TEXT("roofCells"),RoofCells)&&
               (*ReliefProof)->TryGetNumberField(TEXT("groundCells"),GroundCells)&&(*ReliefProof)->TryGetNumberField(TEXT("heightStepM"),HeightStep)&&
               NRComposite::RelativeRPCHouse(Height,RelativeHeight,RoofCells,GroundCells,HeightStep)&&
               !(*O)->HasField(TEXT("facades"))&&!ExplicitRoof;
            double CountedFloors=0;
            if(!(*O)->TryGetNumberField(TEXT("floors"),CountedFloors)||!FMath::IsFinite(CountedFloors)||CountedFloors<1||CountedFloors>80||CountedFloors!=int32(CountedFloors)||(!SupportedHouseHeight&&FMath::Abs(Height-CountedFloors*3.15)>.01)){++Patch.Cursor;continue;}
        }
        UProceduralMeshComponent* Original=nullptr;UMaterialInterface* RoofMaterial=Patch.Photo.Get();int32 ImageGrid=Patch.Grid;bool ResidentImage=false;
        if(Regional){const FString& Match=OriginalRingKey;if(auto* Found=RegionalBuildings.Find(Match))Original=Found->Mesh.Get();
            if(IsValid(Original)&&Original->ComponentHasTag(TEXT("NROpenShape"))){++Patch.Cursor;continue;}
            if(!EstimateOnly&&(!IsValid(Original)||AmbiguousRegionalBuildings.Contains(Match))){if(!Patch.bRetried)Patch.Deferred.Add(Row);++Patch.Cursor;continue;}
            if(!Color&&!Recovery){const double Span=RegionSize*100./TileWidth;const auto Mid=LatLon((Key.X+.5)/8.,(Key.Y+.5)/8.);FVector LocalMid;
                if(LocalPosition(Mid,LocalMid)){const int32 Section=FMath::Clamp(int32(std::floor(-LocalMid.X/Span+TileWidth*.5)),0,TileWidth-1)*TileWidth+FMath::Clamp(int32(std::floor(LocalMid.Y/Span+TileWidth*.5)),0,TileWidth-1);
                    if(auto* Resident=ResidentPhotoMaterials.Find(Section))if(IsValid(Resident->Get())){bool Covered=true;TArray<FVector2D> ParentUV;for(const auto& Q:Coords){const auto UV=NRComposite::ImageUV(Cell,1,Q.X,Q.Y);Covered&=UV.valid();ParentUV.Add(FVector2D(UV.u,UV.v));}if(Covered){UVs=MoveTemp(ParentUV);Color=true;ImageGrid=1;RoofMaterial=Resident->Get();ResidentImage=true;}}
                }
            }
        }
        // Regional batches commit one source-matched building at a time, keeping its physics.
        FNRMeshData LocalRoof,LocalRoofPlain,LocalFacade,LocalGroundedWalls,LocalRPC[4];
        int32 InferredRoofTriangles=0;
        int32 NewRPCWalls=0,NewRPCDepthWalls=0,NewRectWalls=0;
        auto& RoofData=Regional?LocalRoof:Roof;auto& FacadeData=Regional?LocalFacade:FacadePhoto;
        // Prevalidated piecewise planar roof from the worker. Validate again before GPU upload.
        const TSharedPtr<FJsonObject>* Shape=nullptr;const TArray<TSharedPtr<FJsonValue>> *Faces=nullptr,*Profiles=nullptr;
        double Rise=0;TArray<FVector> RoofVertices;TArray<FVector2D> RoofUV,RoofXY;TArray<TArray<FVector2D>> WallProfiles;
        auto Num=[](const TSharedPtr<FJsonValue>& Item,double& N){return Item.IsValid()&&Item->TryGetNumber(N)&&FMath::IsFinite(N);};
        const double Datum=(MinH+MaxH)*.5;
        if((*O)->TryGetObjectField(TEXT("roofMesh"),Shape)&&Shape&&Shape->IsValid()&&(*Shape)->TryGetNumberField(TEXT("rise"),Rise)&&FMath::IsFinite(Rise)&&(Rise>0||(Rise==0&&Recovery&&EstimateOnly&&(*Shape)->HasTypedField<EJson::Boolean>(TEXT("boundaryPartitionOnly"))&&(*Shape)->GetBoolField(TEXT("boundaryPartitionOnly"))))&&Rise<RoofDatumHeight-.5&&(!PhotoLaserFit||FMath::Abs(MeasuredRise-Rise)<1e-6)&&(*Shape)->TryGetArrayField(TEXT("faces"),Faces)&&Faces&&Faces->Num()>0&&Faces->Num()<=256&&(*Shape)->TryGetArrayField(TEXT("profiles"),Profiles)&&Profiles&&Profiles->Num()==Coords.Num()){
            bool Good=true,ImageOK=Color;
            for(const auto& Face:*Faces){const TArray<TSharedPtr<FJsonValue>>* F=nullptr;if(!Face.IsValid()||!Face->TryGetArray(F)||F->Num()!=3){Good=false;break;}for(const auto& Value:*F){const TArray<TSharedPtr<FJsonValue>>* A=nullptr;double X=0,Y=0,Z=0;if(!Value.IsValid()||!Value->TryGetArray(A)||A->Num()!=3||!Num((*A)[0],X)||!Num((*A)[1],Y)||!Num((*A)[2],Z)||X< -1||X>2||Y< -1||Y>2||Z<0||Z>Rise+1e-6){Good=false;break;}const FVector P=At(X,Y,Datum+RoofDatumHeight-Rise+Z);if(P.ContainsNaN()){Good=false;break;}RoofVertices.Add(P);RoofXY.Add(FVector2D(X,Y));const auto Tex=ImageUV(ImageGrid,X,Y);ImageOK=ImageOK&&Tex.valid();RoofUV.Add(FVector2D(Tex.u,Tex.v));}if(!Good)break;}
            for(const auto& Profile:*Profiles){const TArray<TSharedPtr<FJsonValue>>* F=nullptr;TArray<FVector2D> Values;if(!Profile.IsValid()||!Profile->TryGetArray(F)||F->Num()<2||F->Num()>8){Good=false;break;}double Last=-1;for(const auto& Value:*F){const TArray<TSharedPtr<FJsonValue>>* A=nullptr;double T=0,Z=0;if(!Value.IsValid()||!Value->TryGetArray(A)||A->Num()!=2||!Num((*A)[0],T)||!Num((*A)[1],Z)||T<0||T>1||T<=Last||Z<0||Z>Rise+1e-6){Good=false;break;}Last=T;Values.Add(FVector2D(T,Z));}if(!Good||Values.Num()<2||Values[0].X!=0||Values.Last().X!=1){Good=false;break;}WallProfiles.Add(MoveTemp(Values));}
            if(!Good||RoofVertices.Num()%3||WallProfiles.Num()!=Coords.Num()){RoofVertices.Reset();RoofUV.Reset();RoofXY.Reset();WallProfiles.Reset();Rise=0;}else{Pyramid=0;Color=ImageOK;}
        }
        if(RoofVertices.IsEmpty()){Rise=Pyramid;PhotoLaserFit=false;RoofDatumHeight=Height;}
        for(const auto& XY:Coords){const FVector Top=At(XY.X,XY.Y,Datum+RoofDatumHeight-Rise);if(Top.ContainsNaN()){Valid=false;break;}Tops.Add(Top);}
        for(const auto& Item:*Tri){double I=0;if(!Item.IsValid()||!Item->TryGetNumber(I)||!FMath::IsFinite(I)||I<0||I>=Tops.Num()||I!=int32(I)){Valid=false;break;}Indices.Add(int32(I));}
        if(!Valid){++Patch.Cursor;continue;}
        if(Recovery){
            NRRecovery::Point RingPoints[NRComposite::MaxRing];
            for(int32 I=0;I<Coords.Num();++I)RingPoints[I]={Coords[I].X,Coords[I].Y};
            const auto Latitude=LatLon((Key.X+.5)/8.,(Key.Y+.5)/8.).X;
            const double Span=40075016.68557849*FMath::Cos(FMath::DegreesToRadians(Latitude))/NRComposite::Extent;
            if(MapOutlineFallback&&!Provisional&&RoofVertices.IsEmpty()&&!RecoveredWallsOnly){
                Provisional=true;ProvisionalTone=RecoveryCurrentRoofPhoto;MapOutlineAdmitted=true;
                GroundedBasis=TEXT("terrain-outline-provisional-v1");
                UE_LOG(LogNightRelayWorld,Verbose,TEXT("NightRelay missing building audit z17/%d/%d row %d: mapped geometry retained without roof shape"),Key.X,Key.Y,Patch.Cursor);
            }
            bool ShapeInBounds=true;
            for(const auto& A:RoofXY)if(!NRRecovery::Inside(RingPoints,Coords.Num(),{A.X,A.Y})){ShapeInBounds=false;break;}
            if((Provisional&&Patch.ObservedRoofMask.OverlapsShape(RingPoints,Coords.Num()))||
                !NRRecovery::Footprint(RingPoints,Coords.Num(),Indices.GetData(),Indices.Num(),Span)||!ShapeInBounds||
               (ExplicitRoof&&!RecoveredWallsOnly&&RoofVertices.IsEmpty())){UE_LOG(LogNightRelayWorld,Verbose,TEXT("NightRelay missing building audit z17/%d/%d row %d: outline invalid, roof overhang or surveyed overlap"),Key.X,Key.Y,Patch.Cursor);++Patch.Cursor;continue;}
            if(Regional&&ExplicitRoof&&Patch.bLidarGeometry&&RecoveredWallsOnly){
                // Do not fall from missing shape evidence into a uniform-height box.
                if(!SurveyAssembly||RoofVertices.IsEmpty()){++Patch.RecoveryProtected;++Patch.Cursor;continue;}
                RecoveredWallsOnly=false;RecoveryCoveredEdges=0;
            }else if(Regional&&!Provisional&&!ExplicitRoof&&!CalibratedRoof&&RoofVertices.IsEmpty()&&!Registered&&!RPC){
                UE_LOG(LogNightRelayWorld,Verbose,TEXT("NightRelay missing building audit z17/%d/%d row %d: insufficient verified roof shape"),Key.X,Key.Y,Patch.Cursor);++Patch.RecoveryProtected;++Patch.Cursor;continue;
            }
            if(RecoveredWallsOnly){
                const bool ObservedRoof=Patch.ObservedRoofMask.OverlapsShape(RingPoints,Coords.Num());
                const bool Committed=ObservedRoof&&((ExplicitRoof&&Patch.bLidarGeometry)||
                    (CalibratedRoof&&!Patch.bLidarGeometry&&Patch.bOriginalRgbProof));
                const auto Mode=NRRecovery::ResolveOnSite(Committed,ObservedRoof,
                    Patch.PhotogrammetryCursor<Patch.PhotogrammetryRows.Num()||!Patch.PhotogrammetryPrepared.IsEmpty(),RecoveryCurrentRoofPhoto);
                if(Mode==NRRecovery::OnSite::Protect){
                    if(ObservedRoof)++Patch.RecoveryProtected;
                    ++Patch.Cursor;continue;
                }
                if(Mode==NRRecovery::OnSite::RelativePhoto){
                    // World datum rejected or no valid measured faces. Keep only
                    // the relative height on local valid terrain, not the absolute
                    // measured roof mesh. Do not claim a scanned roof committed.
                    RecoveredWallsOnly=false;RelativePhotoRoof=true;RecoveryCoveredEdges=0;
                    if(!PhotoLaserFit){
                    RoofVertices.Reset();RoofUV.Reset();RoofXY.Reset();WallProfiles.Reset();
                    Rise=Pyramid=0.;Tops.Reset();Color=RecoveryTexture;bool ProjectRoof=true;
                    for(int32 I=0;I<Coords.Num();++I){
                        const auto Q=Coords[I];const auto UV=ImageUV(Patch.Grid,Q.X,Q.Y);
                        const FVector P=At(Q.X,Q.Y,Datum+Height);
                        Color=Color&&UV.valid();ProjectRoof=ProjectRoof&&!P.ContainsNaN();
                        Tops.Add(P);UVs[I]=FVector2D(UV.u,UV.v);
                    }
                    if(!ProjectRoof){++Patch.Cursor;continue;}
                    }
                }
            }
        }
        bool GroundedInfill=false;
        if(Recovery){
            const bool DirectTone=(RecoveredWallsOnly||SurveyAssembly)&&WallTint.valid&&
              GroundedBasis==TEXT("terrain-outline-height-surface-rgb-v1");
            const bool AerialTone=RecoveryCurrentRoofPhoto&&GroundedBasis==TEXT("terrain-outline-height-roof-photo-v1");
                        FString RidgeSource;
            const bool PartialRidgeInput=Regional&&Patch.bVerifiedRoofTint&&
                GeometryEvidence==TEXT("orthophoto-roof-ridge")&&
                (*O)->TryGetStringField(TEXT("roofFootprintEvidence"),RidgeSource)&&
                RidgeSource==TEXT("open-orthophoto-ridge-with-checked-image-halo")&&
                Rise>0.&&!RoofVertices.IsEmpty()&&WallProfiles.Num()==Coords.Num();
            bool PartialRidgeSupport=false;
            if(PartialRidgeInput){
                NRRecovery::Bounds RoofBounds;
                for(const auto& Q:Coords)NRRecovery::Add(RoofBounds,{Q.X,Q.Y});
                for(const auto& Q:RoofXY)NRRecovery::Add(RoofBounds,{Q.X,Q.Y});
                const auto MidLat=LatLon((Key.X+.5)/8.,(Key.Y+.5)/8.).X;
                const double Metres=40075016.68557849*FMath::Cos(FMath::DegreesToRadians(MidLat))/NRComposite::Extent;
                const double Pad=Metres>0.?FMath::Max(12./512.,6.5/Metres):std::numeric_limits<double>::infinity();
                PartialRidgeSupport=NRRecovery::PartialObservedRidgeSupport(Patch.RoofPartMask,RoofBounds,true,Pad);
            }
            GroundedInfill=(Provisional&&GroundedBasis==TEXT("terrain-outline-provisional-v1")&&
                (!Shape||!RoofVertices.IsEmpty())&&Pyramid==0.&&Tops.Num()==Bases.Num())||
                NRRecovery::GroundedEnvelope(AerialTone,DirectTone,true,GroundedHeight,
                Registration.applied||PartialRidgeSupport);
            if(GroundedInfill){
                // Ground is established independently of photos and height attributes.
                // All endpoints must reach the canopy/roof from valid local terrain.
                for(int32 K=0;K<Bases.Num();++K)
                    if(Bases[K].ContainsNaN()||Tops[K].ContainsNaN()||Tops[K].Z-Bases[K].Z<80.){
                        GroundedInfill=false;break;
                    }
            }
            if(!GroundedInfill&&!RecoveredWallsOnly){UE_LOG(LogNightRelayWorld,Verbose,TEXT("NightRelay missing building audit z17/%d/%d row %d: no grounded closed shape"),Key.X,Key.Y,Patch.Cursor);++Patch.Cursor;continue;} // no floating inferred roof
        }
        const bool ObservedRoofGeometry=!Recovery&&ExplicitRoof&&!RoofVertices.IsEmpty()&&!RecoveredWallsOnly&&!RelativePhotoRoof;
        // Both arrays use the same ring order; preserve outward normals and clockwise UE triangles.
        auto ReadRPCSlot=[&](const TSharedPtr<FJsonObject>* Binding,double& Slot,int32& Band,bool& Rectified){
            if(!Binding||!Binding->IsValid())return false;
            double Seen=0,Views=0,Rough=0,Used=0,Stretch=0;FString SeenMask,Method;FVector2D Probe;
            Rectified=(*Binding)->HasField(TEXT("rectification"));
            if(Rectified&&(!(*Binding)->TryGetStringField(TEXT("rectification"),Method)||Method!=TEXT("calibrated-partial-v1")||
                           !(*Binding)->TryGetNumberField(TEXT("projectiveStretch"),Stretch)))return false;
            if(!Rectified&&(*Binding)->HasField(TEXT("projectiveStretch")))return false;
            if(!(*Binding)->TryGetNumberField(TEXT("slot"),Slot)||!NRSceneDetail::RPCUV(Slot,0.,0.,Probe)||
               !(*Binding)->TryGetNumberField(TEXT("coverage"),Seen)||
               !(*Binding)->TryGetNumberField(TEXT("views"),Views)||!FMath::IsFinite(Views)||Views<1.||Views>8.||Views!=int32(Views)||
               !(*Binding)->TryGetNumberField(TEXT("viewMask"),Used)||NRComposite::ViewBits(Used)<int32(Views)||
               !(*Binding)->TryGetStringField(TEXT("mask"),SeenMask)||SeenMask.Len()!=16)return false;
            for(int32 C=0;C<16;++C){
                const TCHAR Digit=SeenMask[C];if(!((Digit>=TEXT('0')&&Digit<=TEXT('9'))||(Digit>=TEXT('a')&&Digit<=TEXT('f'))))return false;
            }
            if(!NRComposite::RPCPhotoCoverage(Seen,Rectified,Stretch,SeenMask!=TEXT("0000000000000000")))return false;
            if((*Binding)->HasField(TEXT("groundEllipsoidM"))){
                double Ground=0.;
                if(!(*Binding)->TryGetNumberField(TEXT("groundEllipsoidM"),Ground)||
                   !NRComposite::RegisteredSingle(SurveyDatumOK,Ground,MinH,MaxH,Used,Views))return false;
            }
            if(!(*Binding)->TryGetNumberField(TEXT("roughnessHint"),Rough))return false;
            Band=NRSceneDetail::RPCBand(Rough);
            return Band>=0&&Patch.RPCAtlas[Band].IsValid();
        };
        // A resident or registered photograph is authoritative. RPC is explicitly
        // a separate appearance atlas; no absolute satellite datum enters this mesh.
        double RoofSlot=-1.,Bounds[4]{};int32 RoofBand=0;bool RoofRectified=false;
        const TSharedPtr<FJsonObject>* RoofRPC=nullptr;
        const TArray<TSharedPtr<FJsonValue>>* RoofBounds=nullptr;
        bool UseRPCRoof=!RecoveredWallsOnly&&!RelativePhotoRoof&&MaxH-MinH<=2.5&&(!Shape||!RoofVertices.IsEmpty())&&
            (*O)->TryGetObjectField(TEXT("rpcRoof"),RoofRPC)&&ReadRPCSlot(RoofRPC,RoofSlot,RoofBand,RoofRectified)&&
            (*RoofRPC)->TryGetArrayField(TEXT("bounds"),RoofBounds)&&RoofBounds&&RoofBounds->Num()==4;
        if(UseRPCRoof){
            double Extent[4]={1.e9,1.e9,-1.e9,-1.e9};
            for(const auto& Q:Coords){Extent[0]=FMath::Min(Extent[0],Q.X);Extent[1]=FMath::Min(Extent[1],Q.Y);
                Extent[2]=FMath::Max(Extent[2],Q.X);Extent[3]=FMath::Max(Extent[3],Q.Y);}
            for(int32 Q=0;Q<4;++Q){if(!Num((*RoofBounds)[Q],Bounds[Q])||FMath::Abs(Extent[Q]-Bounds[Q])>1.e-6)UseRPCRoof=false;}
            UseRPCRoof=UseRPCRoof&&Bounds[2]-Bounds[0]>1.e-6&&Bounds[3]-Bounds[1]>1.e-6;
        }
        // Texture registration alone no longer promotes an inferred flat
        // extrusion. Keep actual observed flat roof geometry, and keep the
        // single-image route when it computed genuine piecewise roof planes.
        if(Recovery&&!Provisional&&!RecoveredWallsOnly&&RoofVertices.IsEmpty()){
            ++Patch.Cursor;continue;
        }
        auto RoofTex=[&](const FVector2D& XY,const FVector2D& Prior){
            FVector2D Assigned;
            if(UseRPCRoof&&NRSceneDetail::RPCUV(RoofSlot,FMath::Clamp((XY.X-Bounds[0])/(Bounds[2]-Bounds[0]),0.,1.),
                1.-FMath::Clamp((XY.Y-Bounds[1])/(Bounds[3]-Bounds[1]),0.,1.),Assigned))return Assigned;
            return Color?Prior:FVector2D::ZeroVector;
        };
        TArray<TPair<FVector2D,FLinearColor>> RoofSamples;
        const TArray<TSharedPtr<FJsonValue>>* SampleJson=nullptr;
        if(Regional&&Recovery&&RecoveryCurrentRoofPhoto&&!RecoveredWallsOnly&&!Color&&!UseRPCRoof&&
            (*O)->TryGetArrayField(TEXT("roofPixelSamples"),SampleJson)&&SampleJson&&SampleJson->Num()>=5&&SampleJson->Num()<=25){
            NRRecovery::Point Hull[NRComposite::MaxRing];for(int32 K=0;K<Coords.Num();++K)Hull[K]={Coords[K].X,Coords[K].Y};
            for(const auto& Entry:*SampleJson){
                const TArray<TSharedPtr<FJsonValue>>* Values=nullptr; double X=0,Y=0; FString Hex;
                if(!Entry.IsValid()||!Entry->TryGetArray(Values)||!Values||Values->Num()!=3||!Num((*Values)[0],X)||!Num((*Values)[1],Y)||
                    !(*Values)[2].IsValid()||!(*Values)[2]->TryGetString(Hex)||!NRRecovery::Inside(Hull,Coords.Num(),{X,Y}))continue;
                if(Patch.RoofPartMask&&(X<0||Y<0||X>=1||Y>=1||!(Patch.RoofPartMask&(1u<<(int32(Y*2.)*2+int32(X*2.))))))continue;
                const auto C=NRComposite::Hex(*Hex,Hex.Len());
                if(C.valid)RoofSamples.Emplace(FVector2D(X,Y),FLinearColor::FromSRGBColor(FColor(C.r,C.g,C.b)));
            }
            if(RoofSamples.Num()<5)RoofSamples.Reset();
        }
        auto RealRoofTone=[&](FVector2D AtXY,FLinearColor BaseTint){
            float Best=1.e10f;FLinearColor Sample=BaseTint;
            for(const auto& Entry:RoofSamples){
                const float Dist=float(FVector2D::DistSquared(Entry.Key,AtXY));
                if(Dist<Best){Best=Dist;Sample=Entry.Value;}
            }
            return FMath::Lerp(BaseTint,Sample,.82f);
        };
        if(UseRPCRoof||ObservedRoofGeometry||(Recovery&&(!RecoveredWallsOnly||PhotoLaserFit))){
        FNRMeshData& R=UseRPCRoof?(Regional?LocalRPC[RoofBand]:RPCData[RoofBand]):(Color?RoofData:(Regional?LocalRoofPlain:Plain));
        const FLinearColor RoofTint=UseRPCRoof?FLinearColor::White:RoofColor;
        const bool Inferred=Recovery&&!UseRPCRoof&&!ObservedRoofGeometry;
        const int32 OldRoofIndices=R.I.Num();
        auto InferredFaceProtected=[&](FVector2D A,FVector2D B,FVector2D C){
            const NRRecovery::Point P[]={{A.X,A.Y},{B.X,B.Y},{C.X,C.Y}};
            return Inferred&&!SurveyAssembly&&Patch.ObservedRoofMask.OverlapsShape(P,3);
        };
        if(!RoofVertices.IsEmpty()){
            for(int32 I=0;I<RoofVertices.Num();I+=3){if(InferredFaceProtected(RoofXY[I],RoofXY[I+1],RoofXY[I+2]))continue;const FVector A=RoofVertices[I],B=RoofVertices[I+1],C=RoofVertices[I+2];FVector N=FVector::CrossProduct(B-A,C-A).GetSafeNormal();if(N.IsNearlyZero())continue;const bool Up=N.Z>=0;if(!Up)N=-N;const FVector T=(B-A).GetSafeNormal();const int32 K=R.V.Num();for(int32 J=0;J<3;++J)R.Vertex(RoofVertices[I+J],N,RoofTex(RoofXY[I+J],RoofUV[I+J]),RealRoofTone(RoofXY[I+J]*.72+(RoofXY[I]+RoofXY[I+1]+RoofXY[I+2])*(.28/3.),RoofTint),T);R.I.Append({K,K+(Up?2:1),K+(Up?1:2)});}if(R.I.Num()>OldRoofIndices)++Patch.Shaped;
        }else if(Pyramid>0){
            // Convex source footprint + supplied pyramidal roof height. The apex
            // is a reconstruction, not a surveyed ridge. Correct UVs per face.
            const FVector Apex=At(U,V,Datum+Height);const auto AUV=ImageUV(ImageGrid,U,V);
            for(int32 I=0;I<Tops.Num();++I){const int32 J=(I+1)%Tops.Num(),K=R.V.Num();if(InferredFaceProtected(Coords[I],Coords[J],FVector2D(U,V)))continue;FVector N=FVector::CrossProduct(Tops[J]-Tops[I],Apex-Tops[I]).GetSafeNormal();const bool Up=N.Z>=0;if(!Up)N=-N;const FVector T=(Tops[J]-Tops[I]).GetSafeNormal();R.Vertex(Tops[I],N,RoofTex(Coords[I],UVs[I]),RoofTint,T);R.Vertex(Tops[J],N,RoofTex(Coords[J],UVs[J]),RoofTint,T);R.Vertex(Apex,N,RoofTex(FVector2D(U,V),FVector2D(AUV.u,AUV.v)),RoofTint,T);R.I.Append({K,K+(Up?2:1),K+(Up?1:2)});}++Patch.Pyramids;
        }else{const int32 Base=R.V.Num();for(int32 I=0;I<Tops.Num();++I)R.Vertex(Tops[I],FVector::UpVector,RoofTex(Coords[I],UVs[I]),RealRoofTone(FMath::Lerp(Coords[I],FVector2D(U,V),.24),RoofTint),FVector::ForwardVector);
        for(int32 I=0;I<Indices.Num();I+=3){const int32 A=Indices[I],B=Indices[I+1],C=Indices[I+2];if(InferredFaceProtected(Coords[A],Coords[B],Coords[C]))continue;const bool Up=FVector::CrossProduct(Tops[B]-Tops[A],Tops[C]-Tops[A]).Z>0;R.I.Append({Base+A,Base+(Up?C:B),Base+(Up?B:C)});}}
        if(Inferred)InferredRoofTriangles=(R.I.Num()-OldRoofIndices)/3;
        }
        NRCityArchitecture::FHouse PhotoHouse;
        const bool PlanInfill=HasPatchPlan&&Recovery&&GroundedInfill&&!SurveyAssembly&&!RecoveredWallsOnly;
        if(Regional&&CityStudio&&Bases.Num()==Tops.Num()&&Bases.Num()>2){
            PhotoHouse.Base=Bases;
            PhotoHouse.Plan=PatchPlan;
            PhotoHouse.Family=PatchPlan.Family(false);
            PhotoHouse.ContactShell=Original;
            PhotoHouse.Composite=true;PhotoHouse.HasPhoto=true;
            PhotoHouse.Slates=RoofColor;
            PhotoHouse.Paint=WallTint.valid?FLinearColor::FromSRGBColor(FColor(WallTint.r,WallTint.g,WallTint.b)):RoofColor;
            PhotoHouse.Japan=CenterLat>=24.&&CenterLat<=46.&&CenterLon>=123.&&CenterLon<=146.;
            PhotoHouse.Protected.Init(1,Bases.Num());
            for(const auto& Upper:Tops)PhotoHouse.Cornice.Add(Upper.Z);
        }
        int32 ConnectedEdges=0, StreetFaceCount=0;
        const bool CloseFacade=FVector::DistSquared(Pawn->GetActorLocation(),Bases[0])<22500.*22500.;
        const TArray<TSharedPtr<FJsonValue>>* HouseEdges=nullptr;
        double HouseFloors=0.;
        int HouseBudget=CloseFacade?36:18;
        const bool HouseEnabled=Regional&&Recovery&&GroundedInfill&&!SurveyAssembly&&!RecoveredWallsOnly&&
            (*O)->TryGetNumberField(TEXT("houseFloors"),HouseFloors)&&FMath::IsFinite(HouseFloors)&&
            HouseFloors>=1.&&HouseFloors<=4.&&HouseFloors==int32(HouseFloors)&&
            (*O)->TryGetArrayField(TEXT("houseEdges"),HouseEdges)&&HouseEdges&&HouseEdges->Num()==Bases.Num();
        const TArray<TSharedPtr<FJsonValue>>* SurveyWallColours=nullptr;
        if(SurveyAssembly)(*O)->TryGetArrayField(TEXT("surveyWallColours"),SurveyWallColours);
        const TArray<TSharedPtr<FJsonValue>>* RPCWalls=nullptr;
        (*O)->TryGetArrayField(TEXT("rpcWalls"),RPCWalls);
        for(int32 I=0;I<Bases.Num();++I){const int32 J=(I+1)%Bases.Num();const auto Edge=(Tops[J]-Tops[I]).GetSafeNormal();const FVector N=FVector::CrossProduct(Edge,FVector::UpVector).GetSafeNormal();
            TArray<FVector2D> Profile;if(WallProfiles.IsValidIndex(I))Profile=WallProfiles[I];else Profile={FVector2D(0,0),FVector2D(1,0)};
            // Atlas registration is checked against the same ellipsoid elevations and edge.
            FVector2D Atlas[4];double FBase=0,FTop=0;bool Mapped=false;const TArray<TSharedPtr<FJsonValue>>* Bindings=nullptr;
            if(Patch.FacadeAtlas.IsValid()&&(*O)->TryGetArrayField(TEXT("facades"),Bindings)&&Bindings&&Bindings->Num()==Bases.Num()){
                const TSharedPtr<FJsonObject>* Bnd=nullptr;const TArray<TSharedPtr<FJsonValue>>* Tex=nullptr;const auto& Entry=(*Bindings)[I];
                if(Entry.IsValid()&&Entry->TryGetObject(Bnd)&&Bnd&&Bnd->IsValid()&&(*Bnd)->TryGetNumberField(TEXT("base"),FBase)&&(*Bnd)->TryGetNumberField(TEXT("top"),FTop)&&FMath::IsFinite(FBase)&&FMath::IsFinite(FTop)&&FTop-FBase>.5&&NRComposite::FacadeHeightAligned(SurveyDatumOK,FBase,FTop,MinH,MaxH,Height)&&(*Bnd)->TryGetArrayField(TEXT("uv"),Tex)&&Tex&&Tex->Num()==4){Mapped=true;for(int32 Q=0;Q<4;++Q){const TArray<TSharedPtr<FJsonValue>>* A=nullptr;double X=0,Y=0;if(!(*Tex)[Q].IsValid()||!(*Tex)[Q]->TryGetArray(A)||A->Num()!=2||!Num((*A)[0],X)||!Num((*A)[1],Y)||X<0||X>1||Y<0||Y>1){Mapped=false;break;}Atlas[Q]=FVector2D(X,Y);}}
            }
            if(Mapped){if(!SurveyDatumOK){FBase=Datum;FTop=Datum+Height;}++Patch.FacadePhotoCount;}
            const TSharedPtr<FJsonObject>* WallRPC=nullptr;
            double WallSlot=-1.,Panel=0.;int32 WallBand=0;bool WallRectified=false;
            if(!Mapped&&RPCWalls&&RPCWalls->Num()==Bases.Num()&&MaxH-MinH<=2.5&&
               (*RPCWalls)[I].IsValid()&&(*RPCWalls)[I]->TryGetObject(WallRPC)&&ReadRPCSlot(WallRPC,WallSlot,WallBand,WallRectified)&&
               (*WallRPC)->TryGetNumberField(TEXT("relief"),Panel)&&FMath::IsFinite(Panel)&&FMath::Abs(Panel)<=.8){
                auto& FaceRPC=Regional?LocalRPC[WallBand]:RPCData[WallBand];
                const TArray<TSharedPtr<FJsonValue>>* DepthNodes=nullptr;
                double Grid[NRSceneDetail::RPCDepthCount]{},DepthViews=0.;
                FString DepthEvidence,DepthMask;
                if(WallRectified)Panel=0.;
                bool HasGrid=!WallRectified&&Profile.Num()==2&&FMath::Abs(Profile[0].Y-Profile[1].Y)<.001&&
                    (*WallRPC)->TryGetNumberField(TEXT("depthViews"),DepthViews)&&NRComposite::ViewBits(DepthViews)==2&&
                    (*WallRPC)->TryGetStringField(TEXT("depthEvidence"),DepthEvidence)&&DepthEvidence==TEXT("paired-rpc-facade-disparity")&&
                    (*WallRPC)->TryGetStringField(TEXT("depthMask"),DepthMask)&&DepthMask.Len()==12&&DepthMask!=TEXT("000000000000")&&
                    (*WallRPC)->TryGetArrayField(TEXT("depthGrid"),DepthNodes)&&DepthNodes&&DepthNodes->Num()==NRSceneDetail::RPCDepthCount;
                if(HasGrid){
                    for(int32 G=0;G<NRSceneDetail::RPCDepthCount;++G)if(!Num((*DepthNodes)[G],Grid[G])){HasGrid=false;break;}
                    HasGrid=HasGrid&&NRSceneDetail::RPCDepthValid(Grid);
                }
                auto WallPoint=[&](double T,double Lift,double H){
                    const auto XY=FMath::Lerp(Coords[I],Coords[J],T);
                    return FMath::Lerp(FMath::Lerp(Bases[I],Bases[J],T),At(XY.X,XY.Y,Datum+RoofDatumHeight-Rise+Lift),H)+
                        N*(HasGrid?NRSceneDetail::RPCGridOffset(Grid,T,H):NRSceneDetail::RPCPanelOffset(Panel,T,H));
                };
                for(int32 L=0;L+1<Profile.Num();++L){
                    const auto A=Profile[L],B=Profile[L+1];
                    const int32 Sub=FMath::Abs(Panel)>.01&&CloseFacade?4:1;
                    const int32 CountU=HasGrid?(CloseFacade?NRSceneDetail::RPCDepthCols:4):Sub,CountV=HasGrid?(CloseFacade?NRSceneDetail::RPCDepthRows:3):Sub;
                    for(int32 M=0;M<CountU;++M)for(int32 K=0;K<CountV;++K){
                        const double T0=double(M)/CountU,T1=double(M+1)/CountU,V0=double(K)/CountV,V1=double(K+1)/CountV;
                        const auto Q0=FMath::Lerp(A,B,T0),Q1=FMath::Lerp(A,B,T1);
                        const FVector Points[]={WallPoint(Q0.X,Q0.Y,V0),WallPoint(Q1.X,Q1.Y,V0),WallPoint(Q1.X,Q1.Y,V1),WallPoint(Q0.X,Q0.Y,V1)};
                        const double Uv[]={Q0.X,Q1.X,Q1.X,Q0.X},Vv[]={V0,V0,V1,V1};
                        const FVector FaceN=FVector::CrossProduct(Points[1]-Points[0],Points[3]-Points[0]).GetSafeNormal();
                        const int32 Base=FaceRPC.V.Num();
                        for(int32 Corner=0;Corner<4;++Corner){
                            FVector2D Tex;
                            NRSceneDetail::RPCUV(WallSlot,Uv[Corner],Vv[Corner],Tex);
                            FaceRPC.Vertex(Points[Corner],FaceN,Tex,FLinearColor::White,Edge);
                        }
                        FaceRPC.I.Append({Base,Base+2,Base+1,Base,Base+3,Base+2});
                    }
                }
                if(WallRectified)++NewRectWalls;else ++NewRPCWalls;if(HasGrid)++NewRPCDepthWalls;
                continue;
            }
            if(!Mapped){
                // Only the shape reaches the ground by inference. Use the
                // same roof's genuine RGB as a plain opaque base, not a
                // projected roof pattern nor a fabricated wall observation.
                const NRRecovery::Point Side[]={{Coords[I].X,Coords[I].Y},{Coords[J].X,Coords[J].Y}};
                FLinearColor SideColor=Provisional?FLinearColor::FromSRGBColor(FColor(WallTint.r,WallTint.g,WallTint.b)):RoofColor;
                if(HouseEnabled&&(*HouseEdges)[I].IsValid()&&(*HouseEdges)[I]->Type==EJson::Array){
                    FString PaintHex;
                    if((*O)->TryGetStringField(TEXT("housePaint"),PaintHex)){
                        const auto Paint=NRComposite::Hex(*PaintHex,PaintHex.Len());
                        if(Paint.valid)SideColor=FLinearColor::FromSRGBColor(FColor(Paint.r,Paint.g,Paint.b));
                    }
                }
                if(SurveyAssembly&&WallTint.valid)SideColor=FLinearColor::FromSRGBColor(FColor(WallTint.r,WallTint.g,WallTint.b));
                if(SurveyWallColours&&SurveyWallColours->Num()==Bases.Num()){
                    FString SideHex;
                    if((*SurveyWallColours)[I].IsValid()&&(*SurveyWallColours)[I]->TryGetString(SideHex)){
                        const auto C=NRComposite::Hex(*SideHex,SideHex.Len());
                        if(C.valid)SideColor=FLinearColor::FromSRGBColor(FColor(C.r,C.g,C.b));
                    }
                }
                if(Recovery&&!(RecoveryCoveredEdges&(1u<<I))&&!Patch.ObservedWallMask.OverlapsShape(Side,2)){
                    auto& Fill=Regional?LocalGroundedWalls:Plain;
                    const int32 Before=Fill.I.Num();
                    bool ObservedStreetEdge=false;const double WallLengthMeters=FVector::Dist2D(Bases[I],Bases[J])/100.;
                    TArray<FLinearColor> ShadowWallColors;
                    const TArray<TSharedPtr<FJsonValue>>* ShadowBands=nullptr;
                    if(GroundedHeight==NRRecovery::Height::ShadowEstimate&&
                        (*O)->TryGetArrayField(TEXT("shadowWallBands"),ShadowBands)&&ShadowBands&&ShadowBands->Num()<=Ring->Num()){
                        for(const auto& Item:*ShadowBands){
                            const TSharedPtr<FJsonObject>* W=nullptr;const TArray<TSharedPtr<FJsonValue>>* C=nullptr;double EdgeIndex=-1;
                            if(!Item.IsValid()||!Item->TryGetObject(W)||!W||!W->IsValid()||!(*W)->TryGetNumberField(TEXT("edge"),EdgeIndex)||
                               EdgeIndex!=double(I)||!(*W)->TryGetArrayField(TEXT("colors"),C)||!C||C->Num()!=20)continue;
                            for(const auto& ShadowColorValue:*C){FString Hex;if(!ShadowColorValue.IsValid()||!ShadowColorValue->TryGetString(Hex))break;
                                const auto RGB=NRComposite::Hex(*Hex,Hex.Len());if(!RGB.valid)break;
                                ShadowWallColors.Add(FLinearColor::FromSRGBColor(FColor(RGB.r,RGB.g,RGB.b)));}
                            if(ShadowWallColors.Num()!=20)ShadowWallColors.Reset();
                            break;
                        }
                    }
                    if(GroundedInfill&&!N.IsNearlyZero())for(int32 L=0;L+1<Profile.Num();++L){
                        const auto A=Profile[L],B=Profile[L+1];
                        const auto U0=FMath::Lerp(Coords[I],Coords[J],A.X),U1=FMath::Lerp(Coords[I],Coords[J],B.X);
                        const FVector P0=FMath::Lerp(Bases[I],Bases[J],A.X),P1=FMath::Lerp(Bases[I],Bases[J],B.X);
                        const FVector P2=At(U1.X,U1.Y,Datum+RoofDatumHeight-Rise+B.Y),P3=At(U0.X,U0.Y,Datum+RoofDatumHeight-Rise+A.Y);
                        if(P2.ContainsNaN()||P3.ContainsNaN()||P2.Z-P1.Z<80.||P3.Z-P0.Z<80.)continue;
                        if(ShadowWallColors.Num()==20){
                            auto FillSample=[&](int32 X,int32 Y){
                                const double T=double(X)/3.,H=double(Y)/4.,U=FMath::Lerp(A.X,B.X,T);
                                const double S=FMath::Clamp(U*3.,0.,3.);
                                const int32 Lx=FMath::Min(int32(S),2);
                                const auto Tint=FMath::Lerp(ShadowWallColors[Y*4+Lx],ShadowWallColors[Y*4+Lx+1],S-Lx);
                                Fill.Vertex(FMath::Lerp(FMath::Lerp(P0,P1,T),FMath::Lerp(P3,P2,T),H),N,FVector2D::ZeroVector,Tint,Edge);
                            };
                            for(int32 Y=0;Y<4;++Y)for(int32 X=0;X<3;++X){
                                const int32 K=Fill.V.Num();
                                FillSample(X,Y);FillSample(X+1,Y);FillSample(X+1,Y+1);FillSample(X,Y+1);
                                Fill.I.Append({K,K+2,K+1,K,K+3,K+2});
                            }
                        }else{
                            const int32 K=Fill.V.Num();
                            if(Provisional){
                                // Keep the base opaque below photographs and optional visual trim.
                                const auto T0=FMath::Lerp(P0,P3,.14),T1=FMath::Lerp(P1,P2,.14);
                                const FLinearColor Contact(SideColor.R*.78f,SideColor.G*.78f,SideColor.B*.78f,1.f);
                                Fill.Vertex(P0,N,FVector2D::ZeroVector,Contact,Edge);
                                Fill.Vertex(P1,N,FVector2D::ZeroVector,Contact,Edge);
                                Fill.Vertex(T1,N,FVector2D::ZeroVector,SideColor,Edge);
                                Fill.Vertex(T0,N,FVector2D::ZeroVector,SideColor,Edge);
                                Fill.I.Append({K,K+2,K+1,K,K+3,K+2});
                                const int32 Upper=Fill.V.Num();
                                for(const auto& P:{T0,T1,P2,P3})Fill.Vertex(P,N,FVector2D::ZeroVector,SideColor,Edge);
                                Fill.I.Append({Upper,Upper+2,Upper+1,Upper,Upper+3,Upper+2});
                                continue;
                            }
                            for(const FVector& P:{P0,P1,P2,P3})Fill.Vertex(P,N,FVector2D::ZeroVector,SideColor,Edge);
                            Fill.I.Append({K,K+2,K+1,K,K+3,K+2});
                        }
                    }
                    if(Fill.I.Num()>Before&&Regional&&Patch.Source.Contains(TEXT("Panoramax / "))&&FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_STREET_QA_UNPAINT"))!=TEXT("1")){
                        const TArray<TSharedPtr<FJsonValue>>* Entries=nullptr;
                        if((*O)->TryGetArrayField(TEXT("streetFacade"),Entries)&&Entries&&Entries->Num()<=8){
                            for(const auto& PanelEntry:*Entries){
                                const TSharedPtr<FJsonObject>* Bnd=nullptr;
                                const TArray<TSharedPtr<FJsonValue>>* Interval=nullptr,*Frames=nullptr;
                                FString Bytes,First,Second;double EdgeID=-1.,Score=0.;bool UpperBand=false;
                                if(!PanelEntry.IsValid()||!PanelEntry->TryGetObject(Bnd)||!Bnd||!Bnd->IsValid()||
                                   !(*Bnd)->TryGetNumberField(TEXT("edge"),EdgeID)||EdgeID!=I||
                                   !(*Bnd)->TryGetNumberField(TEXT("score"),Score)||!FMath::IsFinite(Score)||Score<.79||Score>1.||
                                   !(*Bnd)->TryGetArrayField(TEXT("frames"),Frames)||!Frames||(Frames->Num()<2||Frames->Num()>6)||
                                   !(*Frames)[0].IsValid()||!(*Frames)[1].IsValid()||!(*Frames)[0]->TryGetString(First)||
                                   !(*Frames)[1]->TryGetString(Second)||First.Len()!=36||Second.Len()!=36||First==Second||
                                   !(*Bnd)->TryGetArrayField(TEXT("interval"),Interval)||!Interval||Interval->Num()!=4||
                                   !(*Bnd)->TryGetStringField(TEXT("rgb"),Bytes)||Bytes.Len()!=16896||!(*Bnd)->TryGetBoolField(TEXT("upper"),UpperBand))continue;
                                if(!Algo::AllOf(*Frames,[](const TSharedPtr<FJsonValue>& FrameValue){FString ID;return FrameValue.IsValid()&&FrameValue->TryGetString(ID)&&ID.Len()==36;}))continue;
                                double PanelRange[4]{};bool Good=true;for(int32 K=0;K<4;++K)if(!Num((*Interval)[K],PanelRange[K]))Good=false;
                                FString Boundary,FaceBinding,FaceMask;
                                const bool Fold=(*Bnd)->TryGetStringField(TEXT("boundary"),Boundary)&&Boundary==TEXT("dual-view-fold-edges-v1");
                                if(!Fold||!(*Bnd)->TryGetStringField(TEXT("binding"),FaceBinding)||FaceBinding!=TEXT("same-wall-masked-v1")||
                                   !(*Bnd)->TryGetStringField(TEXT("mask"),FaceMask)||FaceMask.Len()!=2709)continue;
                                bool MaskOK=true;
                                for(const TCHAR Bit:FaceMask)if(Bit!=TEXT('0')&&Bit!=TEXT('1')){MaskOK=false;break;}
                                if(!MaskOK)continue;
                                bool WholeWall=false;(*Bnd)->TryGetBoolField(TEXT("wholeWall"),WholeWall);
                                if(!Good||PanelRange[0]<(WholeWall?0.:.005)||PanelRange[1]>(WholeWall?1.:.995)||PanelRange[1]-PanelRange[0]<.18||PanelRange[2]<(WholeWall?0.:.30)||
                                    PanelRange[3]>FMath::Min(Height-(WholeWall?0.:.25),UpperBand?Height-(WholeWall?0.:.25):3.30)||PanelRange[3]-PanelRange[2]<(WholeWall?.55:.70)||(UpperBand&&PanelRange[2]<2.74))continue;
                                // Validate the actually connected wall, using the roof profile at both
                                // panel boundaries. Never extend a cropped photo to the roof, ground
                                // or another orientation, even when the rest of the facade is unknown.
                                auto TopAt=[&](double T){
                                    double Lift=0.;
                                    for(int32 K=0;K+1<Profile.Num();++K)if(T>=Profile[K].X&&T<=Profile[K+1].X){
                                        const double D=Profile[K+1].X-Profile[K].X;
                                        if(D>0.)Lift=FMath::Lerp(Profile[K].Y,Profile[K+1].Y,(T-Profile[K].X)/D);
                                        break;
                                    }
                                    const FVector2D XY=FMath::Lerp(Coords[I],Coords[J],T);
                                    const FVector ZZ=At(XY.X,XY.Y,Datum+RoofDatumHeight-Rise+Lift);
                                    return (ZZ.Z-FMath::Lerp(Bases[I],Bases[J],T).Z)/100.;
                                };
                                // A band can cross an eave on a sloping wall. Keep only image
                                // cells that fit below the actual roof; never rescale the picture.
                                double CeilingByCell[63]{};
                                const double ViewDX=(PanelRange[1]-PanelRange[0])/63.;
                                const double ViewDZ=(PanelRange[3]-PanelRange[2])/43.;
                                int32 VisibleCells=0;
                                bool Cropped=false;
                                for(int32 Column=0;Column<63;++Column){
                                    const double TA=PanelRange[0]+Column*ViewDX,TB=TA+ViewDX;
                                    double Cap=FMath::Min(TopAt(TA),TopAt(TB));
                                    for(const FVector2D& Knot:Profile)
                                        if(Knot.X>TA&&Knot.X<TB)Cap=FMath::Min(Cap,TopAt(Knot.X));
                                    CeilingByCell[Column]=FMath::IsFinite(Cap)?Cap-(WholeWall?.02:.12):-1.;
                                    const double HeightRoom=CeilingByCell[Column]-PanelRange[2];
                                    if(HeightRoom>=(WholeWall?.55:.70)){
                                        const int32 Rows=FMath::Clamp(FMath::FloorToInt((HeightRoom+1.e-7)/ViewDZ),0,43);
                                        for(int32 Y=0;Y<Rows;++Y)if(FaceMask[Y*63+Column]==TEXT('1'))++VisibleCells;
                                    }
                                    if(CeilingByCell[Column]+1.e-6<PanelRange[3])Cropped=true;
                                }
                                if(VisibleCells<55)continue;
                                auto Byte=[&](int32 K)->int32{
                                    auto Nibble=[](TCHAR Ch)->int32{return Ch>='0'&&Ch<='9'?Ch-'0':Ch>='a'&&Ch<='f'?Ch-'a'+10:-1;};
                                    const int32 A=Nibble(Bytes[K]),B=Nibble(Bytes[K+1]);return (A<0||B<0)?-1:16*A+B;
                                };
                                TArray<FLinearColor> RGB;RGB.Reserve(2816);
                                for(int32 K=0;K<16896;K+=6){const int32 R=Byte(K),G=Byte(K+2),B=Byte(K+4);
                                    if(R<0||G<0||B<0)break;RGB.Add(FLinearColor::FromSRGBColor(FColor(R,G,B)));}
                                if(RGB.Num()!=2816)continue;
                                const int32 Vertex=Fill.V.Num();
                                for(int32 Y=0;Y<44;++Y)for(int32 X=0;X<64;++X){
                                    const double T=FMath::Lerp(PanelRange[0],PanelRange[1],double(X)/63.);
                                    const double H=100.*FMath::Lerp(PanelRange[2],PanelRange[3],double(Y)/43.);
                                    const FVector P=FMath::Lerp(Bases[I],Bases[J],T)+FVector(0,0,H)+N*1.7;
                                                                        // Edge transition inside the measured footprint only. Keep the
                                    // center photographic, and keep guessed wall and photo opaque.
                                    Fill.Vertex(P,N,FVector2D::ZeroVector,RGB[Y*64+X],Edge);
                                }
                                for(int32 Y=0;Y<43;++Y)for(int32 X=0;X<63;++X){
                                    const double TopY=PanelRange[2]+(Y+1)*ViewDZ;
                                    if(FaceMask[Y*63+X]!=TEXT('1')||CeilingByCell[X]-PanelRange[2]<(WholeWall?.55:.70)||TopY>CeilingByCell[X]+1.e-6)continue;
                                    const int32 K=Vertex+Y*64+X;Fill.I.Append({K,K+65,K+1,K,K+64,K+65});
                                }
                                ++StreetFaceCount;ObservedStreetEdge=true;
                                const double RetainedArea=WallLengthMeters*ViewDX*ViewDZ*VisibleCells;
                                Patch.ObservedStreetSquareMeters+=RetainedArea;
                                if(Cropped)UE_LOG(LogTemp,Display,TEXT("NightRelay photo wall clipped at eave z17/%d/%d edge %d, %.2f m2 retained in verified grid"),Key.X,Key.Y,I,RetainedArea);
                                UE_LOG(LogTemp,Display,TEXT("NightRelay boundary face committed z17/%d/%d edge %d, %d source cells, %.2f m2"),Key.X,Key.Y,I,VisibleCells,RetainedArea);
                                if(UpperBand)UE_LOG(LogTemp,Display,TEXT("NightRelay observed upper street wall z17/%d/%d edge %d %.2f-%.2f m span %.3f-%.3f"),Key.X,Key.Y,I,PanelRange[2],PanelRange[3],PanelRange[0],PanelRange[1]);
                            }
                        }
                    }
                    if(Fill.I.Num()>Before){
                        ++ConnectedEdges;
                        if(PlanInfill&&!ObservedStreetEdge&&ShadowWallColors.IsEmpty()&&PhotoHouse.Protected.IsValidIndex(I)){
                            PhotoHouse.Protected[I]=0;
                            if(I==PatchPlan.Front||PatchPlan.Front<0)PhotoHouse.Paint=SideColor;
                        }
                        if(!PlanInfill&&HouseEnabled&&!ObservedStreetEdge&&ShadowWallColors.IsEmpty()&&HouseBudget>0){
                            const TArray<TSharedPtr<FJsonValue>>* HousePlan=nullptr;
                            const auto& HouseEdge=(*HouseEdges)[I];
                            double Kind=0.,HouseSeed=0.,Bits=0.;
                            if(HouseEdge.IsValid()&&HouseEdge->TryGetArray(HousePlan)&&HousePlan&&HousePlan->Num()==3&&
                               Num((*HousePlan)[0],Kind)&&Kind>=0.&&Kind<=4.&&Kind==int32(Kind)&&
                               Num((*HousePlan)[1],HouseSeed)&&HouseSeed>=0.&&HouseSeed<=4294967295.&&HouseSeed==uint32(HouseSeed)&&
                               Num((*HousePlan)[2],Bits)&&Bits>=0.&&Bits<16777216.&&Bits==int32(Bits)){
                                NRHouseDetail::Append(Fill,Tops[I],Tops[J],Bases[I],Bases[J],N,Profile,SideColor,
                                    int32(HouseFloors),int32(Kind),uint32(HouseSeed),int32(Bits),CloseFacade,HouseBudget);
                            }
                        }
                        if(Regional){
                            ++Patch.WallCoverageEdges;
                            for(int32 K=0;K+1<Profile.Num();++K){
                                const auto A=Profile[K],B=Profile[K+1];
                                const FVector2D AXY=FMath::Lerp(Coords[I],Coords[J],A.X),BXY=FMath::Lerp(Coords[I],Coords[J],B.X);
                                const double HA=(At(AXY.X,AXY.Y,Datum+RoofDatumHeight-Rise+A.Y).Z-FMath::Lerp(Bases[I],Bases[J],A.X).Z)/100.;
                                const double HB=(At(BXY.X,BXY.Y,Datum+RoofDatumHeight-Rise+B.Y).Z-FMath::Lerp(Bases[I],Bases[J],B.X).Z)/100.;
                                if(FMath::IsFinite(HA)&&FMath::IsFinite(HB))Patch.EligibleWallSquareMeters+=WallLengthMeters*(B.X-A.X)*(FMath::Max(0.,HA)+FMath::Max(0.,HB))*.5;
                            }
                            if(ObservedStreetEdge)++Patch.WallPhotoEdges;


                        }
                    }
                    else ++Patch.RecoveryOmittedWalls;
                }
                continue;
            }
            auto WallUV=[&](double T,double Z){
                const double H=FMath::Clamp((Z-FBase)/(FTop-FBase),0.,1.);
                return FMath::Lerp(FMath::Lerp(Atlas[0],Atlas[1],T),FMath::Lerp(Atlas[3],Atlas[2],T),H);
            };
            for(int32 L=0;L+1<Profile.Num();++L){
                const auto A=Profile[L],B=Profile[L+1];
                const auto AXY=FMath::Lerp(Coords[I],Coords[J],A.X),BXY=FMath::Lerp(Coords[I],Coords[J],B.X);
                const int32 K=FacadeData.V.Num();const double ZA=Datum+RoofDatumHeight-Rise+A.Y,ZB=Datum+RoofDatumHeight-Rise+B.Y;
                FacadeData.Vertex(FMath::Lerp(Bases[I],Bases[J],A.X),N,WallUV(A.X,FBase),FLinearColor::White,Edge);
                FacadeData.Vertex(FMath::Lerp(Bases[I],Bases[J],B.X),N,WallUV(B.X,FBase),FLinearColor::White,Edge);
                FacadeData.Vertex(At(BXY.X,BXY.Y,ZB),N,WallUV(B.X,ZB),FLinearColor::White,Edge);
                FacadeData.Vertex(At(AXY.X,AXY.Y,ZA),N,WallUV(A.X,ZA),FLinearColor::White,Edge);
                FacadeData.I.Append({K,K+2,K+1,K,K+3,K+2});
            }
        }

        bool Added=ConnectedEdges>0||UseRPCRoof||ObservedRoofGeometry||InferredRoofTriangles>0||NewRPCWalls||NewRectWalls||Patch.FacadePhotoCount>OldFacade;
        if(Regional){
            Added=false;
            if((ObservedRoofGeometry||(Recovery&&(!RecoveredWallsOnly||PhotoLaserFit)))&&!UseRPCRoof){
                const bool Contact=ObservedRoofGeometry&&SurveyDatumOK&&IsValid(Original)&&
                    Original->ComponentHasTag(TEXT("NRVisibleMappedBase"))&&
                    (ReplacedRoofCollision.Contains(Original)||(Original->GetProcMeshSection(0)&&Original->GetProcMeshSection(0)->bEnableCollision));
                const bool Colored=QueueBatch(LocalRoof,RoofMaterial,Contact);
                const bool PlainRoof=QueueBatch(LocalRoofPlain,SurfaceMaterial.Get(),Contact);
                Added|=Colored||PlainRoof;
                if(Contact&&(Colored||PlainRoof)&&!Patch.ContactRoofOwners.Contains(Original))NewContactOwners.AddUnique(Original);
            }
            const bool Whole=IsValid(Original)&&ConnectedEdges==Bases.Num()&&ConnectedEdges>=3&&!LocalGroundedWalls.I.IsEmpty();
            // Partial observations retain their supporting facade. A small
            // offset keeps those measured fragments off the exact depth plane.
            if(!Whole&&Original)for(int32 K=0;K<LocalGroundedWalls.V.Num();++K)
                LocalGroundedWalls.V[K]+=LocalGroundedWalls.N[K]*3.4;
            const bool Published=QueueBatch(LocalGroundedWalls,SurfaceMaterial.Get());
            if(Whole&&Published&&!Patch.Replaced.ContainsByPredicate([&](const auto& Face){return Face.Mesh.Get()==Original;}))
                Patch.Replaced.Add({Original,false});
            Added|=Published;
            Added|=QueueBatch(LocalFacade,Patch.FacadeAtlas.Get());
            for(int32 Band=0;Band<4;++Band)Added|=QueueBatch(LocalRPC[Band],Patch.RPCAtlas[Band].Get());
        }
        if(!Added){Patch.Shaped=OldShaped;Patch.Pyramids=OldPyramids;Patch.FacadePhotoCount=OldFacade;++Patch.Cursor;continue;}
        if(Recovery)UE_LOG(LogNightRelayWorld,Verbose,TEXT("NightRelay building outcome z17/%d/%d row %d uv %.7f %.7f: committed, independent mapped fallback %d, wall edges %d, street bands %d"),Key.X,Key.Y,Patch.Cursor,U,V,int32(MapOutlineAdmitted),ConnectedEdges,StreetFaceCount);
        if(CityStudio&&Patch.Mesh.IsValid()&&!PhotoHouse.Base.IsEmpty()&&
           (ConnectedEdges==Bases.Num()||PlanInfill||NewRPCWalls||NewRectWalls||Patch.FacadePhotoCount>OldFacade||StreetFaceCount>0||SurveyAssembly))
            CityStudio->Add(MoveTemp(PhotoHouse),Patch.Mesh.Get());
        if(IsValid(Original)&&(ObservedRoofGeometry||UseRPCRoof)&&
           (Original->ComponentHasTag(TEXT("NRRegionalPhotoRoof"))||Original->ComponentHasTag(TEXT("NRVisibleMappedBase")))&&!Patch.SuppressedRoofs.Contains(Original)){
            Patch.SuppressedRoofs.Add(Original);SetRegionalRoofSuppression(Original,1);
        }
        if(ObservedRoofGeometry&&!UseRPCRoof)++Patch.SurveyedRoofs;
        if(Recovery){
            Patch.RecoveryGroundedWallEdges+=ConnectedEdges;
            if(ConnectedEdges>0)++Patch.RecoveryGroundedBuildings;
            if(SurveyAssembly&&ConnectedEdges>0&&InferredRoofTriangles>0)
                UE_LOG(LogTemp,Display,TEXT("NightRelay connected surveyed building %d/%d relative roof peak %.2fm, roof faces %d, terrain-connected edges %d/%d"),
                    Key.X,Key.Y,RoofDatumHeight,InferredRoofTriangles,ConnectedEdges,Bases.Num());

            if(InferredRoofTriangles>0){
                FString OpenRoofEvidence;
                if(ConnectedEdges>0&&(*O)->TryGetStringField(TEXT("roofFootprintEvidence"),OpenRoofEvidence)&&
                   OpenRoofEvidence==TEXT("open-orthophoto-ridge-with-checked-image-halo")){
                    UE_LOG(LogTemp,Display,TEXT("NightRelay global inferred roof-to-ground assembly %d/%d: roof %d faces, grounded edges %d/%d, no observed facade claim"),
                        Key.X,Key.Y,InferredRoofTriangles,ConnectedEdges,Bases.Num());
                }
                ++Patch.RecoveryRoofs;

            }
            if(Provisional&&ConnectedEdges==Bases.Num()&&InferredRoofTriangles>0){
                ++Patch.ProvisionalDrawn;
                if(Patch.ProvisionalDrawn<=4||Patch.ProvisionalDrawn%16==0||Patch.Cursor+1==Patch.Rows.Num())
                    UE_LOG(LogNightRelayWorld,Verbose,TEXT("NightRelay provisional building draw z17/%d/%d: %d confirmed footprint bodies"),Key.X,Key.Y,Patch.ProvisionalDrawn);
            }
            if(!RoofSamples.IsEmpty()&&InferredRoofTriangles>0)++Patch.PhotoRoofPaletteDrawn;
            Patch.StreetFacadeDrawn+=StreetFaceCount;if(StreetFaceCount>0)++Patch.WallPhotoBuildings;
            if(AuditedStreetRow)UE_LOG(LogTemp,Display,TEXT("NightRelay facade candidate result z17/%d/%d at %.5f,%.5f: wall edges %d, drawn photo bands %d"),Key.X,Key.Y,U,V,ConnectedEdges,StreetFaceCount);
            ++Patch.RecoveryDrawn;
        }
        Patch.RPCWallDrawn+=NewRPCWalls;Patch.RectWallDrawn+=NewRectWalls;Patch.RPCDepthDrawn+=NewRPCDepthWalls;
        if(UseRPCRoof){if(RoofRectified)++Patch.RectRoofDrawn;else ++Patch.RPCRoofDrawn;}
        if(SupportedHouseHeight&&(UseRPCRoof||NewRPCWalls||NewRectWalls))++Patch.RPCHouseHeightDrawn;
        if(ObservedRoofGeometry&&Color&&!UseRPCRoof){++Patch.Textured;if(!ResidentImage&&ImageGrid==2&&Registration.applied)++Patch.RegisteredRoofs;if(ResidentImage&&Patch.Credit.IsEmpty())Patch.Credit=DetailAttribution.Left(500);}
        ++Patch.Cursor;++Patch.Drawn;
    }
    if(Patch.Cursor>=Patch.Rows.Num()&&Patch.RecoverySupplied>0&&!Patch.bProgressiveLogged){
        Patch.bProgressiveLogged=true;
        UE_LOG(LogTemp,Display,TEXT("NightRelay progressive patch z17/%d/%d: supplied %d, recovery committed %d, grounded %d, provisional connected %d, photographic roof palette %d, dual-view street facades %d"),
            Key.X,Key.Y,Patch.RecoverySupplied,Patch.RecoveryDrawn,Patch.RecoveryGroundedBuildings,Patch.ProvisionalDrawn,Patch.PhotoRoofPaletteDrawn,Patch.StreetFacadeDrawn);
        UE_LOG(LogTemp,Display,TEXT("NightRelay wall material coverage z17/%d/%d: eligible wall edges %d, with observed street strip %d, photo buildings %d, observed area %.2f m2 of %.2f m2"),
            Key.X,Key.Y,Patch.WallCoverageEdges,Patch.WallPhotoEdges,Patch.WallPhotoBuildings,Patch.ObservedStreetSquareMeters,Patch.EligibleWallSquareMeters);
    }
    if(Patch.Cursor>=Patch.Rows.Num()&&!Patch.Deferred.IsEmpty()&&!Patch.bRetried)Patch.RetryAt=FPlatformTime::Seconds()+5.;
    // The graded terrain owns all ground. Canopy records below supply model
    // placements, so legacy RGB triangle overlays cannot double either layer.
    Patch.SurfaceCursor=Patch.SurfaceRows.Num();
    // Work is spread across frames; no tree gets a guessed terrain height.
    for(int32 Q=0;Q<8&&Patch.CanopyCursor<Patch.CanopyRows.Num()&&FPlatformTime::Seconds()<Deadline;++Q){
        const auto Entry=Patch.CanopyRows[Patch.CanopyCursor++];
        const TArray<TSharedPtr<FJsonValue>>* Cells=nullptr;
        if(!Entry.IsValid()||!Entry->TryGetArray(Cells)||!Cells||Cells->Num()!=8)continue;
        double Values[7]{};bool ValidCrown=true;
        for(int32 I=0;I<7;++I)if(!(*Cells)[I].IsValid()||!(*Cells)[I]->TryGetNumber(Values[I])||!FMath::IsFinite(Values[I])){ValidCrown=false;break;}
        FString Kind;
        if(!ValidCrown||!(*Cells)[7].IsValid()||!(*Cells)[7]->TryGetString(Kind)||(Kind!=TEXT("height")&&Kind!=TEXT("cover")&&Kind!=TEXT("rgb"))||
           !NRComposite::Owns(Values[0],Values[1])||Values[2]<2||Values[2]>40||Values[3]<.5||Values[3]>5.5)continue;
        for(int32 I=4;I<7;++I)if(Values[I]<0||Values[I]>255)ValidCrown=false;
        if(!ValidCrown)continue;
        FVector Anchor;
        if(Regional){
            if(!Project(Values[0],Values[1],ReferenceHeight,Anchor))continue;
            Anchor.Z=GroundHeight(Anchor.X,Anchor.Y,true);
        }else{
            FHitResult Hit;
            const auto Above=At(Values[0],Values[1],12000),Below=At(Values[0],Values[1],-12000);
            if(Above.ContainsNaN()||Below.ContainsNaN()||!GetWorld()->LineTraceSingleByChannel(Hit,Above,Below,ECC_Visibility,Query)||!IsGround(Hit))continue;
            Anchor=Hit.ImpactPoint;
        }
        if(Anchor.ContainsNaN())continue;
        if(auto* CurrentMesh=Patch.Mesh.Get()){
            FNRPlanting Canopy;Canopy.Tree(Anchor,Values[2]*100.,Values[3]*200.,GetTypeHash(Anchor));
            Grove.Submit(CurrentMesh->GetOwner(),MoveTemp(Canopy));
        }
        ++Patch.CanopyDrawn;
    }
    // Observe at most one lightweight silhouette per frame. The projected
    // height is relative to verified ground; never change terrain or physics.
    if(Patch.StreetCursor<Patch.StreetRows.Num()&&FPlatformTime::Seconds()<Deadline){
        const auto Entry=Patch.StreetRows[Patch.StreetCursor++];
        const auto StreetNumber=[](const TSharedPtr<FJsonValue>& J,double& D){return J.IsValid()&&J->TryGetNumber(D)&&FMath::IsFinite(D);};
        auto CopyStreet=[&](){
            const TSharedPtr<FJsonObject>* Obj=nullptr;
            if(!Entry.IsValid()||!Entry->TryGetObject(Obj)||!Obj||!Obj->IsValid())return;
            const TArray<TSharedPtr<FJsonValue>> *Vertices=nullptr,*Triangles=nullptr;
            FString Evidence,Top;
            if(!(*Obj)->TryGetStringField(TEXT("evidence"),Evidence)||Evidence!=TEXT("rpc-raised-silhouette")||
               !(*Obj)->TryGetStringField(TEXT("top"),Top)||
               !(*Obj)->TryGetArrayField(TEXT("v"),Vertices)||!Vertices||Vertices->Num()<6||Vertices->Num()>128||Top.Len()!=Vertices->Num()||
               !(*Obj)->TryGetArrayField(TEXT("i"),Triangles)||!Triangles||Triangles->Num()<9||Triangles->Num()>756||Triangles->Num()%3)return;
            TArray<FVector> XYH,Positions;TArray<FLinearColor> Tints;TArray<int32> Indices;
            XYH.Reserve(Vertices->Num());Tints.Reserve(Vertices->Num());Positions.Reserve(Vertices->Num());
            double U0=1.,V0=1.,U1=0.,V1=0.;
            for(int32 J=0;J<Vertices->Num();++J){
                const auto& Item=(*Vertices)[J];
                const TArray<TSharedPtr<FJsonValue>>* Parts=nullptr;
                if(!Item.IsValid()||!Item->TryGetArray(Parts)||!Parts||Parts->Num()!=6)return;
                double D[6]{};
                for(int32 K=0;K<6;++K)if(!StreetNumber((*Parts)[K],D[K]))return;
                if(!NRSceneDetail::RpcSilhouettePoint(D[0],D[1],D[2],D[3],D[4],D[5])||
                   (Top[J]!=(D[2]>0.?TEXT('1'):TEXT('0'))))return;
                U0=FMath::Min(U0,D[0]);V0=FMath::Min(V0,D[1]);U1=FMath::Max(U1,D[0]);V1=FMath::Max(V1,D[1]);
                XYH.Add(FVector(D[0],D[1],D[2]));
                Tints.Add(FLinearColor::FromSRGBColor(FColor(uint8(D[3]),uint8(D[4]),uint8(D[5]))));
            }
            for(const auto& I:*Triangles){
                double D=0.;
                if(!StreetNumber(I,D)||D<0.||D>=XYH.Num()||D!=int32(D))return;
                Indices.Add(int32(D));
            }
            if(U1-U0<=.000001||V1-V0<=.000001)return;
            auto TerrainAt=[&](double U,double V,double& H){
                FVector P;
                if(Regional){
                    if(!Project(U,V,ReferenceHeight,P))return false;
                    H=ReferenceHeight+GroundHeight(P.X,P.Y,true)/100.;
                    return FMath::IsFinite(H);
                }
#if NR_WITH_CESIUM
                const FVector Above=At(U,V,12000.),Below=At(U,V,-12000.);
                FHitResult Hit;
                if(Above.ContainsNaN()||Below.ContainsNaN()||
                   !GetWorld()->LineTraceSingleByChannel(Hit,Above,Below,ECC_Visibility,Query)||!IsGround(Hit))return false;
                H=Geo->TransformUnrealPositionToLongitudeLatitudeHeight(Hit.ImpactPoint).Z;
                return FMath::IsFinite(H);
#else
                return false;
#endif
            };
            double G[4]{};
            if(!TerrainAt(U0,V0,G[0])||!TerrainAt(U1,V0,G[1])||!TerrainAt(U1,V1,G[2])||!TerrainAt(U0,V1,G[3]))return;
            const double High=FMath::Max(FMath::Max(G[0],G[1]),FMath::Max(G[2],G[3])),Low=FMath::Min(FMath::Min(G[0],G[1]),FMath::Min(G[2],G[3]));
            if(High-Low>3.)return;
            const FVector First=At(U0,V0,G[0]),Last=At(U1,V1,G[2]);
            if(First.ContainsNaN()||Last.ContainsNaN()||FVector::DistSquared(First,Last)>2900.*2900.)return;
            for(const auto& H:XYH){
                const double U=(H.X-U0)/(U1-U0),V=(H.Y-V0)/(V1-V0);
                const auto P=At(H.X,H.Y,FMath::Lerp(FMath::Lerp(G[0],G[1],U),FMath::Lerp(G[3],G[2],U),V)+H.Z);
                if(P.ContainsNaN())return;
                Positions.Add(P);
            }
            bool Drawn=false;
            for(int32 J=0;J<Indices.Num();J+=3){
                const int32 A=Indices[J],B=Indices[J+1],C=Indices[J+2];
                Drawn|=NRSceneDetail::RpcSilhouetteTriangle(Plain,Positions[A],Positions[B],Positions[C],Tints[A],Tints[B],Tints[C]);
            }
            if(Drawn)++Patch.StreetDrawn;
        };
        CopyStreet();
    }
    if(auto* Mesh=Patch.Mesh.Get()){
        for(auto& Batch:ContactBatches)if(IsValid(Batch.Key)&&!Batch.Value.I.IsEmpty()){
            const int32 S=Patch.Section++;Batch.Value.Section(Mesh,S,true);Mesh->SetMaterial(S,Batch.Key);
        }
        if(!ContactBatches.IsEmpty()){
            Mesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
            const bool bAlreadyActive=Patch.bRoofCollisionActive;
            Patch.ContactRoofOwners.Append(NewContactOwners);
            if(bAlreadyActive){
                for(const auto& ContactOwner:NewContactOwners)if(auto* Old=ContactOwner.Get())
                    if(ReplacedRoofCollision.FindOrAdd(ContactOwner)++==0)SetRoofContact(Old,false);
            }else ApplyCompositeRoofCollision(Patch);
        }
        for(auto& Batch:Batches)if(IsValid(Batch.Key)&&!Batch.Value.I.IsEmpty()){
            const int32 S=Patch.Section++;Batch.Value.Section(Mesh,S,false);Mesh->SetMaterial(S,Batch.Key);
            NRImpact::Register(Mesh,NRImpact::EPart::Facade,S);
        }
        if(!Mesh->GetOwner()->IsHidden())SetFacadeClaims(Patch,true);
        if(Patch.Drawn>0&&LastWarpAccepted>0.&&!bWarpCompositeLogged){
            bWarpCompositeLogged=true;const double VisibleAt=FPlatformTime::Seconds();
            UE_LOG(LogTemp,Display,TEXT("NightRelay warp first composite building: after-request=%.0f ms after-ground=%.0f ms optical=%d"),
                (VisibleAt-LastWarpAccepted)*1000.,(VisibleAt-SceneGroundReady)*1000.,Patch.OpticalDrawn);
        }
        for(int32 Band=0;Band<4;++Band)if(!RPCData[Band].I.IsEmpty()){const int32 S=Patch.Section++;RPCData[Band].Section(Mesh,S,false);Mesh->SetMaterial(S,Patch.RPCAtlas[Band].Get());}
        if(!Roof.I.IsEmpty()){const int32 S=Patch.Section++;Roof.Section(Mesh,S,false);Mesh->SetMaterial(S,Patch.Photo.Get());}if(!Plain.I.IsEmpty()){const int32 S=Patch.Section++;Plain.Section(Mesh,S,false);Mesh->SetMaterial(S,SurfaceMaterial.Get());}if(!FacadePhoto.I.IsEmpty()){const int32 S=Patch.Section++;FacadePhoto.Section(Mesh,S,false);Mesh->SetMaterial(S,Patch.FacadeAtlas.Get());}
        if(!Patch.bRPCCommitted&&(Patch.RPCWallDrawn>0||Patch.RPCRoofDrawn>0||Patch.RectWallDrawn>0||Patch.RectRoofDrawn>0)){
            Patch.bRPCCommitted=true;
            CompositeInputState.Add(Key,TEXT("mesh material applied"));
            UE_LOG(LogTemp,Display,TEXT("NightRelay RPC mesh material applied patch %d/%d wall %d roof %d; rectified partial wall %d roof %d"),
                Key.X,Key.Y,Patch.RPCWallDrawn,Patch.RPCRoofDrawn,Patch.RectWallDrawn,Patch.RectRoofDrawn);
        }
    }
}
FString ANRGameMode::CompositeInputStamp(FIntPoint Key) const{
    const FString Name=FString::Printf(TEXT("17-%d-%d.json"),Key.X,Key.Y);
    FString Stamp;
    auto AddStamp=[&](const FString& F){const int64 Size=IFileManager::Get().FileSize(*F);
        Stamp+=FString::Printf(TEXT("/%lld:%lld"),static_cast<long long>(Size),
            static_cast<long long>(IFileManager::Get().GetTimeStamp(*F).GetTicks()));return Size;};
    const FString RPC=FPaths::Combine(WorldDir(),TEXT("satellite-rpc")),Manifest=FPaths::Combine(RPC,Name);
    const int64 Size=AddStamp(Manifest);
    if(Size>0&&Size<=32768){
        FString Read;TSharedPtr<FJsonObject> O;const TArray<TSharedPtr<FJsonValue>>* Views=nullptr;
        if(FFileHelper::LoadFileToString(Read,*Manifest)&&FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Read),O)
            &&O.IsValid()&&O->TryGetArrayField(TEXT("views"),Views)&&Views&&Views->Num()<=8){
            auto AddAsset=[&](const TSharedPtr<FJsonObject>* Item){
                FString File;
                if(!Item||!Item->IsValid()||!(*Item)->TryGetStringField(TEXT("file"),File)||File.Len()>85)return;
                const FString Ext=FPaths::GetExtension(File),Stem=FPaths::GetBaseFilename(File);
                if((!Ext.Equals(TEXT("tif"),ESearchCase::IgnoreCase)&&!Ext.Equals(TEXT("tiff"),ESearchCase::IgnoreCase))||Stem.IsEmpty()||File!=Stem+TEXT(".")+Ext)return;
                bool Safe=true;for(const TCHAR Ch:Stem)if(!FChar::IsAlnum(Ch)&&Ch!=TEXT('_')&&Ch!=TEXT('-')){Safe=false;break;}
                if(Safe)AddStamp(FPaths::Combine(RPC,File));
            };
            for(const auto& V:*Views){
                const TSharedPtr<FJsonObject>* Row=nullptr,* Mask=nullptr;
                if(!V.IsValid()||!V->TryGetObject(Row)||!Row||!Row->IsValid())continue;
                AddAsset(Row);
                if((*Row)->TryGetObjectField(TEXT("surfaceMask"),Mask))AddAsset(Mask);
            }
        }
    }
    const FString Survey=FPaths::Combine(WorldDir(),TEXT("composite-surveys"),Name);
    AddStamp(Survey);AddStamp(Survey+TEXT(".jpg"));
    const FString Capture=FPaths::Combine(WorldDir(),TEXT("composite-capture"));
    AddStamp(FPaths::Combine(Capture,Name));AddStamp(FPaths::Combine(Capture,TEXT("providers.json")));
    // A separate worker commits its checked mesh after publishing fallback
    // geometry. Treat the receipt as an input only for this one visible patch.
    const FString CaptureKey=FString::Printf(TEXT("17-%d-%d"),Key.X,Key.Y);
    AddStamp(FPaths::Combine(WorldDir(),TEXT("photogrammetry-v2"),CaptureKey,TEXT("receipt.json")));
    AddStamp(FPaths::Combine(WorldDir(),TEXT("measured-lidar-v1"),CaptureKey,TEXT("receipt.json")));
    AddStamp(FPaths::Combine(WorldDir(),TEXT("measured-lidar-v1"),CaptureKey+TEXT("-retry.json")));
    // Provisional optical volumes must give way if mapped or measured
    // sources finish streaming after the photo-only pass.
    const FString Region=FString::Printf(TEXT("14-%d-%d"),Key.X/8,Key.Y/8);
    AddStamp(FPaths::Combine(WorldDir(),TEXT("overture-vectors-v3"),Region+TEXT(".json")));
    AddStamp(FPaths::Combine(WorldDir(),TEXT("plateau-v1"),Region+TEXT(".json")));
    AddStamp(FPaths::Combine(WorldDir(),TEXT("regions"),Region,TEXT("region.json")));
    return Stamp;
}
void ANRGameMode::PollCompositeWorld(){
#if PLATFORM_DESKTOP
    // Full photomesh stands alone. A non-photo auxiliary
    // tileset may coexist with reconstruction over verified reference terrain;
    // the terrain actor check rejects drawing through existing measured bodies.
    auto* PC=GetWorld()->GetFirstPlayerController();APawn* Pawn=PC ? static_cast<APawn*>(PC->GetPawn()) : nullptr;
    const bool Enabled=Pawn&&(bEarthPreview?bObservedGroundReady&&!bEarthLanding&&!bObservedFullScene:HasTerrain());
    const double Now=FPlatformTime::Seconds();NRComposite::Patch Center;
    if(Enabled){const auto LL=GeographicPosition(Pawn->GetActorLocation());const auto M=Mercator(LL.X,LL.Y);Center=NRComposite::At(M.X,M.Y);}
    auto Nearby=[&](FIntPoint K){return NRComposite::Nearby(Center,{K.X,K.Y});};
    for(auto It=CompositePatches.CreateIterator();It;++It)if(!Nearby(It.Key())){ReleaseCompositePatch(It.Value());It.RemoveCurrent();}
    for(auto It=CompositeBackdrop.CreateIterator();It;++It)if(!Nearby(It.Key())){ReleaseCompositePatch(It.Value());It.RemoveCurrent();}
    for(auto It=CompositeRefresh.CreateIterator();It;++It)if(!Nearby(*It))It.RemoveCurrent();
    for(auto It=CompositeRetry.CreateIterator();It;++It)if(!Nearby(It.Key()))It.RemoveCurrent();
    for(auto It=CompositeInputStamps.CreateIterator();It;++It)if(!Nearby(It.Key()))It.RemoveCurrent();
    for(auto It=CompositePhotoIds.CreateIterator();It;++It)if(!Nearby(It.Key()))It.RemoveCurrent();
    for(auto It=CompositeInputState.CreateIterator();It;++It)if(!Nearby(It.Key()))It.RemoveCurrent();
    for(auto It=CompositeObservationState.CreateIterator();It;++It)if(!Nearby(It.Key()))It.RemoveCurrent();
    if(Now>=CompositeShadowAt){
        CompositeShadowAt=Now+.25;
        for(auto& Pair:CompositePatches){
            auto& P=Pair.Value;
            const bool Local=Enabled&&Center.valid()&&Pair.Key==FIntPoint(Center.x,Center.y)&&!bGroundHeld;
            // Resident contact shadows follow geometry, independent of
            // transient stalls while loading data or opening a menu.
            const bool Shadow=Local&&(P.Drawn>0||P.RecoveryRoofs>0);
            if(P.Mesh.IsValid()&&Shadow!=P.bContactShadow){P.Mesh->SetCastShadow(Shadow);P.bContactShadow=Shadow;}
        }
    }
    if(Enabled&&Center.valid()&&!IsMapBusy()&&Now>=CompositeInputNext){
        CompositeInputNext=Now+3.;
        const FString StatusTile=FString::Printf(TEXT("14-%d-%d"),Center.x/8,Center.y/8);
        const FString StatusPath=FPaths::Combine(WorldDir(),TEXT("regions"),StatusTile,TEXT("satellite-view.hud.json"));
        const FDateTime StatusMTime=IFileManager::Get().GetTimeStamp(*StatusPath);
        const double StatusNow=double(FDateTime::UtcNow().ToUnixTimestamp())*1000.;
        if(StatusPath!=SatelliteStatusFile||StatusMTime!=SatelliteViewModified){
            SatelliteStatusFile=StatusPath;SatelliteViewModified=StatusMTime;
            SatelliteViewStatus.Empty();SatelliteViewExpiresMs=0.;
            const int64 StatusSize=IFileManager::Get().FileSize(*StatusPath);
            FString StatusText,StatusIdentity;TSharedPtr<FJsonObject> StatusDoc;
            double ReportSchema=0.,ReportCount=0.,ReportTracks=0.,ReportAngle=0.,ReportUntil=0.;bool ReportDepth=true;
            if(StatusSize>0&&StatusSize<=1024&&FFileHelper::LoadFileToString(StatusText,*StatusPath)&&
               FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(StatusText),StatusDoc)&&StatusDoc.IsValid()&&
               StatusDoc->TryGetNumberField(TEXT("schema"),ReportSchema)&&ReportSchema==1.&&
               StatusDoc->TryGetStringField(TEXT("tile"),StatusIdentity)&&StatusIdentity==StatusTile&&
               StatusDoc->TryGetBoolField(TEXT("geometry"),ReportDepth)&&!ReportDepth&&
               StatusDoc->TryGetNumberField(TEXT("count"),ReportCount)&&ReportCount>=1.&&ReportCount<=5.&&ReportCount==int32(ReportCount)&&
               StatusDoc->TryGetNumberField(TEXT("tracks"),ReportTracks)&&ReportTracks>=1.&&ReportTracks<=ReportCount&&ReportTracks==int32(ReportTracks)&&
               StatusDoc->TryGetNumberField(TEXT("maxSeparationDeg"),ReportAngle)&&FMath::IsFinite(ReportAngle)&&ReportAngle>=0.&&ReportAngle<=60.&&
               StatusDoc->TryGetNumberField(TEXT("until"),ReportUntil)&&FMath::IsFinite(ReportUntil)&&ReportUntil>StatusNow&&ReportUntil<StatusNow+691200000.){
                SatelliteViewExpiresMs=ReportUntil;
                SatelliteViewStatus=FString::Printf(TEXT(" | S2 look %d/%d tracks, %.2f deg (ortho; no depth)"),int32(ReportCount),int32(ReportTracks),ReportAngle);
            }
        }
        if(SatelliteViewExpiresMs<=StatusNow)SatelliteViewStatus.Empty();
        for(int32 DY=-1;DY<=1;++DY)for(int32 DX=-1;DX<=1;++DX){
            const auto P=NRComposite::Offset(Center,DX,DY);if(!P.valid())continue;
            const FIntPoint K(P.x,P.y);const FString Fresh=CompositeInputStamp(K);
            const auto* Previous=CompositeInputStamps.Find(K);
            const auto* PreviousPhoto=CompositePhotoIds.Find(K);
            const FString Photo=ReadSharedPhoto(K).Id;
            auto* Existing=CompositePatches.Find(K);
            const bool InFlight=K==CompositeJob&&(CompositeWorker.IsValid()||CompositeRead.IsValid());
            const auto Refresh=NRNearPhoto::OnCompositeChange(Previous&&*Previous!=Fresh,
                PreviousPhoto&&*PreviousPhoto!=Photo, !Photo.IsEmpty(), Existing!=nullptr, InFlight);
            CompositeInputStamps.Add(K,Fresh);
            CompositePhotoIds.Add(K,Photo);
            if(!Refresh.wake)continue;
            if(Refresh.discardVisible&&Existing){CompositeRefresh.Add(K);UE_LOG(LogTemp,Display,TEXT("NightRelay composite refresh queued z17/%d/%d retaining drawn %d"),K.X,K.Y,Existing->Drawn);}
            CompositeRetry.Remove(K);
            if(Refresh.abort)++CompositeEpoch;
            CompositeObservationState.Remove(K);CompositeInputState.Add(K,TEXT("inputs updated"));CompositeNext=0.;
        }
    }
    // Worker/decoder latency must not stall already available geometry uploads.
    auto LegacyPending=[](const FCompositePatch& P){return P.Cursor<P.Rows.Num()||P.SurfaceCursor<P.SurfaceRows.Num()||P.CanopyCursor<P.CanopyRows.Num()||P.StreetCursor<P.StreetRows.Num();};
    const uint64 GroundRevision=PhotogrammetryGroundRevision();
    auto PhotoPending=[Now,GroundRevision](const FCompositePatch& P){
        const auto& Datum=P.PhotogrammetryDatum;
        return (P.PhotogrammetryCursor<P.PhotogrammetryRows.Num()||!P.PhotogrammetryPrepared.IsEmpty())&&
            (Datum.state==NRPhotogrammetry::DatumState::Ready||Datum.Due(Now,GroundRevision));
    };
    auto BuildPending=[&](){if(!Enabled||!Center.valid()||bGroundHeld||Now<CompositeBuildAt)return;
        FIntPoint Target(-1,-1);int32 Best=100;
        for(auto& Pair:CompositePatches){auto& P=Pair.Value;if(P.Cursor>=P.Rows.Num()&&!P.Deferred.IsEmpty()&&!P.bRetried&&Now>=P.RetryAt){P.Rows=MoveTemp(P.Deferred);P.Deferred.Reset();P.Cursor=0;P.bRetried=true;}
            if(P.Cursor>=P.Rows.Num()&&!P.RecoveryDeferred.IsEmpty()&&
               P.PhotogrammetryCursor>=P.PhotogrammetryRows.Num()&&P.PhotogrammetryPrepared.IsEmpty()){
                P.Rows.Append(MoveTemp(P.RecoveryDeferred));P.RecoveryDeferred.Reset();
            }
            const bool bSwapReady=CompositeBackdrop.Contains(Pair.Key)&&P.Cursor>=P.Rows.Num()&&P.Deferred.IsEmpty()&&P.RecoveryDeferred.IsEmpty()&&P.PhotogrammetryCursor>=P.PhotogrammetryRows.Num()&&P.PhotogrammetryPrepared.IsEmpty()&&P.SurfaceCursor>=P.SurfaceRows.Num();
            if(LegacyPending(P)||PhotoPending(P)||bSwapReady){const int32 Dx=FMath::Abs(Pair.Key.X-Center.x),D=FMath::Min(Dx,NRComposite::Extent-Dx)+FMath::Abs(Pair.Key.Y-Center.y);if(D<Best){Best=D;Target=Pair.Key;}}}
        if(Best<100){
            CompositeBuildAt=Now+(ContextFrameMs>40.?.15:0.);
            auto& P=CompositePatches.FindChecked(Target);
            if(NRObservation::PrioritizePhotogrammetry(PhotoPending(P),!P.bPhotogrammetryStarted,LegacyPending(P),P.bPhotogrammetryTurn)){P.bPhotogrammetryStarted=true;P.bPhotogrammetryTurn=false;BuildPhotogrammetryBatch(Target,P,Pawn);}
            else{P.bPhotogrammetryTurn=true;BuildCompositeBatch(Target,P,Pawn);}
            if(auto* Old=CompositeBackdrop.Find(Target)){
                auto Show=[](FCompositePatch& R,bool b){
                    if(R.Mesh.IsValid())R.Mesh->GetOwner()->SetActorHiddenInGame(!b);
                    if(R.PhotogrammetryMesh.IsValid())R.PhotogrammetryMesh->GetOwner()->SetActorHiddenInGame(!b);
                };
                if(P.Mesh.IsValid())P.Mesh->GetOwner()->SetActorEnableCollision(false);
                if(P.PhotogrammetryMesh.IsValid())P.PhotogrammetryMesh->GetOwner()->SetActorEnableCollision(false);
                Show(P,false);
                if(P.Cursor>=P.Rows.Num()&&P.Deferred.IsEmpty()&&P.RecoveryDeferred.IsEmpty()&&
                   P.PhotogrammetryCursor>=P.PhotogrammetryRows.Num()&&P.PhotogrammetryPrepared.IsEmpty()&&
                   P.SurfaceCursor>=P.SurfaceRows.Num()){
                    const bool bKeep=P.Drawn<Old->Drawn||P.StreetFacadeDrawn<Old->StreetFacadeDrawn||P.PhotogrammetryDrawn<Old->PhotogrammetryDrawn;
                    if(bKeep){
                        ReleaseCompositePatch(P);P=MoveTemp(*Old);
                    }else{
                        SetFacadeClaims(P,true);ReleaseCompositePatch(*Old);Show(P,true);
                        if(P.Mesh.IsValid())P.Mesh->GetOwner()->SetActorEnableCollision(true);
                        if(P.PhotogrammetryMesh.IsValid())P.PhotogrammetryMesh->GetOwner()->SetActorEnableCollision(true);
                        if(!P.bRoofCollisionActive)ApplyCompositeRoofCollision(P);
                    }
                    CompositeBackdrop.Remove(Target);
                    UE_LOG(LogTemp,Display,TEXT("NightRelay composite continuity z17/%d/%d: %s, drawn %d"),Target.X,Target.Y,bKeep?TEXT("kept validated previous scene"):TEXT("swapped completed scene"),P.Drawn);
                }
            }
        }
    };
    if(CompositeWorker.IsValid()){
        const bool Current=Nearby(CompositeJob)&&CompositeEpoch==CompositeJobEpoch;
        if(Current&&Now-CompositeStarted<90.&&FPlatformProcess::IsProcRunning(CompositeWorker)){BuildPending();return;}
        if(FPlatformProcess::IsProcRunning(CompositeWorker))FPlatformProcess::TerminateProc(CompositeWorker,true);int32 Code=-1;FPlatformProcess::GetProcReturnCode(CompositeWorker,&Code);FPlatformProcess::CloseProc(CompositeWorker);CompositeWorker=FProcHandle();
        if(!Current||Code!=0){if(Current)CompositeRetry.Add(CompositeJob,Now+30.);IFileManager::Get().Delete(*(CompositeDir+TEXT(".json")));IFileManager::Get().DeleteDirectory(*CompositeDir,false,true);CompositeDir.Empty();return;}
        const FString Dir=CompositeDir;auto* Mod=&FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper"));
        CompositeRead=Async(EAsyncExecution::ThreadPool,[Dir,Mod](){FCompositeResult R;FString Text;const FString File=Dir+TEXT(".json");const int64 Size=IFileManager::Get().FileSize(*File);if(Size>0&&Size<4*1024*1024&&FFileHelper::LoadFileToString(Text,*File))FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),R.Root);
            const TSharedPtr<FJsonObject>* Image=nullptr;double Grid=0;std::atomic_bool Cancel{false};if(R.Root.IsValid()&&R.Root->TryGetObjectField(TEXT("image"),Image)&&Image&&Image->IsValid()&&(*Image)->TryGetNumberField(TEXT("grid"),Grid)){
                FString RoofProvenance,RoofDigest;
                if((*Image)->TryGetStringField(TEXT("roofOnlyProvenance"),RoofProvenance)&&RoofProvenance==TEXT("z17-aerial-base-tint")&&
                   (*Image)->TryGetStringField(TEXT("roofOnlySha256"),RoofDigest)&&PhotoHex(RoofDigest)){
                    const auto Checked=DecodeGroundPhoto(FPaths::Combine(Dir,TEXT("roof-evidence.jpg")),false,4,*Mod,Cancel,EImageFormat::JPEG,RoofDigest);
                    R.bVerifiedRoofTint=Checked.Width>=256&&Checked.Width<=1024&&Checked.Height==Checked.Width&&!Checked.Pixels.IsEmpty();
                }else if(RoofProvenance==TEXT("partial-z18-aerial-base-tint")){
                    const TArray<TSharedPtr<FJsonValue>>* RoofParts=nullptr;
                    if((*Image)->TryGetArrayField(TEXT("roofOnlyParts"),RoofParts)&&RoofParts&&RoofParts->Num()>=1&&RoofParts->Num()<=NRRecovery::RoofPartCount){
                        NRRecovery::PartialRoofReceipt Receipt;FString Digests[NRRecovery::RoofPartCount];
                        for(const auto& Row:*RoofParts){
                            const TSharedPtr<FJsonObject>* Spec=nullptr;double Index=-1.;FString Hash;
                            const bool Read=Row.IsValid()&&Row->TryGetObject(Spec)&&Spec&&Spec->IsValid()&&(*Spec)->TryGetNumberField(TEXT("index"),Index)&&
                                (*Spec)->TryGetStringField(TEXT("sha256"),Hash)&&PhotoHex(Hash);
                            if(!Receipt.Add(Index,Read))break;
                            Digests[int32(Index)]=MoveTemp(Hash);
                        }
                        unsigned Checked=0;
                        if(Receipt.valid)for(int32 I=0;I<NRRecovery::RoofPartCount;++I)if(!Digests[I].IsEmpty()){
                            const auto Piece=DecodeGroundPhoto(FPaths::Combine(Dir,FString::Printf(TEXT("roof-evidence-%d.jpg"),I)),false,4,*Mod,Cancel,EImageFormat::JPEG,Digests[I]);
                            if(Piece.Width!=256||Piece.Height!=256||Piece.Pixels.Num()!=256*256*4)break;
                            Checked|=1u<<I;
                        }
                        bool ExtraReady=!(*Image)->HasField(TEXT("roofOnlySha256"));
                        if(!ExtraReady&&(*Image)->TryGetStringField(TEXT("roofOnlySha256"),RoofDigest)&&PhotoHex(RoofDigest)){
                            const auto Extra=DecodeGroundPhoto(FPaths::Combine(Dir,TEXT("roof-evidence.jpg")),false,4,*Mod,Cancel,EImageFormat::JPEG,RoofDigest);
                            ExtraReady=Extra.Width==256&&Extra.Height==256&&Extra.Pixels.Num()==256*256*4;
                        }
                        R.bVerifiedRoofTint=Receipt.Ready(RoofParts->Num(),Checked)&&ExtraReady;
                        if(R.bVerifiedRoofTint){R.RoofTintParts=RoofParts->Num();R.RoofPartMask=Checked;}
                    }
                }
                if(Grid==1)R.Photo=DecodeGroundPhoto(FPaths::Combine(Dir,TEXT("base.jpg")),false,4,*Mod,Cancel);
                else if(Grid==2){R.Photo.Width=R.Photo.Height=512;R.Photo.Pixels.SetNumUninitialized(512*512*4);for(int32 Child=0;Child<4;++Child){auto P=DecodeGroundPhoto(FPaths::Combine(Dir,FString::Printf(TEXT("%d.jpg"),Child)),false,4,*Mod,Cancel);if(P.Width!=256||P.Height!=256||P.Pixels.Num()!=256*256*4){R.Photo=FNRDecodedGroundPhoto();break;}for(int32 Row=0;Row<256;++Row)FMemory::Memcpy(R.Photo.Pixels.GetData()+NRNearPhoto::MosaicOffset(Child,Row),P.Pixels.GetData()+Row*256*4,256*4);}}
            }
            bool HasFinish=false;
            if(R.Root.IsValid()&&R.Root->TryGetBoolField(TEXT("finishAtlas"),HasFinish)&&HasFinish)
                R.FinishAtlas=DecodeGroundPhoto(FPaths::Combine(Dir,TEXT("finish.jpg")),false,4,*Mod,Cancel);
            bool HasRPC=false;
            if(R.Root.IsValid()&&R.Root->TryGetBoolField(TEXT("rpcAtlas"),HasRPC)&&HasRPC)
                R.RPCAtlas=DecodeGroundPhoto(FPaths::Combine(Dir,TEXT("rpc-faces.png")),false,4,*Mod,Cancel,EImageFormat::PNG);
            const TSharedPtr<FJsonObject>* PhotoMesh=nullptr;
            const TArray<TSharedPtr<FJsonValue>>* Textures=nullptr;
            if(R.Root.IsValid()&&R.Root->TryGetObjectField(TEXT("photogrammetry"),PhotoMesh)&&PhotoMesh&&PhotoMesh->IsValid()&&
               (*PhotoMesh)->TryGetArrayField(TEXT("textures"),Textures)&&Textures&&Textures->Num()<=NRPhotogrammetry::AtlasSlots)
                for(int32 Slot=0;Slot<Textures->Num();++Slot)R.PhotogrammetryAtlases[Slot]=DecodePhotogrammetryAtlas(Dir,Slot,(*Textures)[Slot],*Mod,R.PhotogrammetryOpaque[Slot]);
            if(R.Root.IsValid())R.FacadeAtlas=DecodeGroundPhoto(FPaths::Combine(Dir,TEXT("facades.jpg")),false,4,*Mod,Cancel);IFileManager::Get().Delete(*File);IFileManager::Get().DeleteDirectory(*Dir,false,true);return R;});return;
    }
    if(CompositeRead.IsValid()){
        if(!CompositeRead.IsReady()){BuildPending();return;}auto R=CompositeRead.Get();CompositeRead=TFuture<FCompositeResult>();CompositeDir.Empty();if(!Nearby(CompositeJob)||CompositeEpoch!=CompositeJobEpoch)return;
        const TSharedPtr<FJsonObject>* Key=nullptr,*Image=nullptr;const TArray<TSharedPtr<FJsonValue>>* Rows=nullptr;double X=-1,Y=-1,Z=-1,Schema=0,Grid=0;bool Ready=false;FString Source,Credit;
        if(!R.Root.IsValid()||!R.Root->TryGetNumberField(TEXT("schema"),Schema)||Schema!=1||!R.Root->TryGetBoolField(TEXT("ready"),Ready)||
           !R.Root->TryGetObjectField(TEXT("patch"),Key)||!Key||!Key->IsValid()||!(*Key)->TryGetNumberField(TEXT("x"),X)||
           !(*Key)->TryGetNumberField(TEXT("y"),Y)||!(*Key)->TryGetNumberField(TEXT("z"),Z)||Z!=17||X!=CompositeJob.X||Y!=CompositeJob.Y){
            CompositeRetry.Add(CompositeJob,Now+30.);return;
        }
        // This report describes the reconstruction worker, never the number of meshes drawn.
        // Keep it before the geometry/ready gate so absent coverage has an actionable HUD.
        const auto ReadOriginalObservations=[&](const TSharedPtr<FJsonObject>& Doc,const TCHAR* Name){
            const TSharedPtr<FJsonObject>* Report=nullptr;double Candidates=0.,Registered=0.,Attempted=0.,Supported=0.;
            if(!Doc->TryGetObjectField(Name,Report)||!Report||!Report->IsValid()||
               !(*Report)->TryGetNumberField(TEXT("candidates"),Candidates)||!(*Report)->TryGetNumberField(TEXT("registered"),Registered)||
               !(*Report)->TryGetNumberField(TEXT("attempted"),Attempted)||!(*Report)->TryGetNumberField(TEXT("contributed"),Supported)||
               !NRPhotogrammetry::ValidObservationCounts(Candidates,Registered,Attempted,Supported))return false;
            FString Summary=FString::Printf(TEXT("original views: %d candidates, %d registered, %d tested, %d support worker result"),
                int32(Candidates),int32(Registered),int32(Attempted),int32(Supported));
            if(Registered<20.)Summary+=TEXT(" (below 20 registered)");
            UE_LOG(LogTemp,Display,TEXT("NightRelay original observations z17/%d/%d candidates=%d registered=%d tested=%d supportWorkerResult=%d"),
                CompositeJob.X,CompositeJob.Y,int32(Candidates),int32(Registered),int32(Attempted),int32(Supported));
            CompositeObservationState.Add(CompositeJob,MoveTemp(Summary));return true;
        };
        CompositeObservationState.Remove(CompositeJob);
        if(!ReadOriginalObservations(R.Root,TEXT("photogrammetryObservations"))&&Ready){
            const TSharedPtr<FJsonObject>* Scene=nullptr;FString SceneMethod,SceneDatum;
            if(R.Root->TryGetObjectField(TEXT("photogrammetry"),Scene)&&Scene&&Scene->IsValid()&&
               (*Scene)->TryGetStringField(TEXT("method"),SceneMethod)&&SceneMethod==TEXT("calibrated-multiview")&&
               (*Scene)->TryGetStringField(TEXT("datum"),SceneDatum)&&(SceneDatum==TEXT("WGS84-ellipsoid")||SceneDatum==TEXT("JGD-orthometric-local-v1")))
                ReadOriginalObservations(*Scene,TEXT("observations"));
        }
        if(!Ready||!R.Root->TryGetArrayField(TEXT("buildings"),Rows)||Rows->Num()>NRComposite::MaxBuildings||
           !R.Root->TryGetStringField(TEXT("source"),Source)||Source.Len()>500){CompositeRetry.Add(CompositeJob,Now+30.);return;}
        FString RPCStatus,RPCCredit;double RPCViews=0.,IncomingWalls=0.,IncomingRoofs=0.,SemanticTexels=0.,RectIncomingWalls=0.,RectIncomingRoofs=0.,Anchors=0.;
        const TSharedPtr<FJsonObject>* RPCInput=nullptr;
        if(R.Root->TryGetObjectField(TEXT("rpcInput"),RPCInput)&&RPCInput&&RPCInput->IsValid()){
            (*RPCInput)->TryGetStringField(TEXT("state"),RPCStatus);
            (*RPCInput)->TryGetNumberField(TEXT("count"),RPCViews);
        }
        R.Root->TryGetStringField(TEXT("rpcCredit"),RPCCredit);
        R.Root->TryGetNumberField(TEXT("rpcWalls"),IncomingWalls);
        R.Root->TryGetNumberField(TEXT("rpcRoofs"),IncomingRoofs);
        R.Root->TryGetNumberField(TEXT("rpcSemanticTexels"),SemanticTexels);
        R.Root->TryGetNumberField(TEXT("rpcRectWalls"),RectIncomingWalls);
        R.Root->TryGetNumberField(TEXT("rpcRectRoofs"),RectIncomingRoofs);
        R.Root->TryGetNumberField(TEXT("rpcGroundAnchorCount"),Anchors);
        const bool WantsRPC=IncomingWalls>0.||IncomingRoofs>0.;
        const bool ValidRPCPhoto=RPCCredit.Len()>0&&RPCCredit.Len()<=256&&R.RPCAtlas.Width==1024&&R.RPCAtlas.Height==1024;
        CompositeInputState.Add(CompositeJob,WantsRPC&&!ValidRPCPhoto?TEXT("atlas unavailable"):RPCStatus.Left(72));
        if(!RPCStatus.IsEmpty()&&RPCStatus!=TEXT("not-registered"))
            UE_LOG(LogTemp,Display,TEXT("NightRelay photo input patch %d/%d: %s, views %.0f, faces wall %.0f roof %.0f, atlas %dx%d, label-supported samples %.0f, partial %.0f/%.0f, ground anchors %.0f"),
                CompositeJob.X,CompositeJob.Y,*RPCStatus.Left(120),RPCViews,IncomingWalls,IncomingRoofs,R.RPCAtlas.Width,R.RPCAtlas.Height,SemanticTexels,RectIncomingWalls,RectIncomingRoofs,Anchors);
        const TSharedPtr<FJsonObject>* Timing=nullptr;
        if(R.Root->TryGetObjectField(TEXT("timing"),Timing)&&Timing&&Timing->IsValid()){
            double Vector=0.,ImageMs=0.,Fit=0.;bool Cached=false;(*Timing)->TryGetBoolField(TEXT("fitCache"),Cached);(*Timing)->TryGetNumberField(TEXT("vectorMs"),Vector);
            (*Timing)->TryGetNumberField(TEXT("imageryMs"),ImageMs);(*Timing)->TryGetNumberField(TEXT("analysisMs"),Fit);
            UE_LOG(LogTemp,Display,TEXT("NightRelay composite pipeline %d/%d vector=%.0f ms imagery=%.0f ms analysis=%.0f ms cached=%d ready=%.0f ms"),CompositeJob.X,CompositeJob.Y,Vector,ImageMs,Fit,int32(Cached),(Now-CompositeStarted)*1000.);
        }
        const TArray<TSharedPtr<FJsonValue>>* SurfaceRows=nullptr;FString SurveyCredit;R.Root->TryGetStringField(TEXT("surveyCredit"),SurveyCredit);R.Root->TryGetArrayField(TEXT("surfaces"),SurfaceRows);const bool SurveyOK=!SurveyCredit.IsEmpty()&&SurveyCredit.Len()<=500&&SurfaceRows&&SurfaceRows->Num()<=1024;
        const TArray<TSharedPtr<FJsonValue>>* Trees=nullptr;
        const bool TreesOK=R.Root->TryGetArrayField(TEXT("canopy"),Trees)&&Trees&&!Trees->IsEmpty()&&Trees->Num()<=192&&!Source.IsEmpty();
        const TArray<TSharedPtr<FJsonValue>>* Street=nullptr;
        const bool StreetOK=R.Root->TryGetArrayField(TEXT("street"),Street)&&Street&&!Street->IsEmpty()&&Street->Num()<=16&&!Source.IsEmpty();
        const TSharedPtr<FJsonObject>* PhotoMesh=nullptr;
        const TArray<TSharedPtr<FJsonValue>>* FaceRows=nullptr,*GroundTies=nullptr;
        FString PhotoMeshId,PhotoMeshCredit,Method,Datum;double PhotoMeshSchema=0.;
        const bool SurfaceEnvelope=R.Root->TryGetObjectField(TEXT("photogrammetry"),PhotoMesh)&&PhotoMesh&&PhotoMesh->IsValid()&&
           (*PhotoMesh)->TryGetNumberField(TEXT("schema"),PhotoMeshSchema)&&PhotoMeshSchema==1.&&
           (*PhotoMesh)->TryGetStringField(TEXT("id"),PhotoMeshId)&&PhotoHex(PhotoMeshId)&&
           (*PhotoMesh)->TryGetStringField(TEXT("credit"),PhotoMeshCredit)&&!PhotoMeshCredit.TrimStartAndEnd().IsEmpty()&&PhotoMeshCredit.Len()<=500&&
           !PhotoMeshCredit.Contains(TEXT("\n"))&&!PhotoMeshCredit.Contains(TEXT("\r"))&&
           (*PhotoMesh)->TryGetStringField(TEXT("method"),Method)&&
           (*PhotoMesh)->TryGetStringField(TEXT("datum"),Datum)&&
           (*PhotoMesh)->TryGetArrayField(TEXT("faces"),FaceRows)&&FaceRows&&FaceRows->Num()>0&&FaceRows->Num()<=NRPhotogrammetry::MaxFaces;
        const TSharedPtr<FJsonObject>* LaserProof=nullptr;double LaserRoof=0.,LaserWall=0.,LaserChecks=0.;
        const bool LaserOK=SurfaceEnvelope&&(Method==TEXT("aist-prefecture-lidar-surface-v1")||Method==TEXT("nagasaki-official-las-surface-v1"))&&Datum==TEXT("provider-ground-tied")&&
           PhotoMeshCredit.Contains(TEXT("https://opennagasaki.nerc.or.jp/"))&&PhotoMeshCredit.Contains(TEXT("CC BY 4.0"))&&
           (*PhotoMesh)->TryGetArrayField(TEXT("groundAnchors"),GroundTies)&&GroundTies&&GroundTies->Num()>=NRPhotogrammetry::MinAnchors&&GroundTies->Num()<=NRPhotogrammetry::MaxAnchors&&
           (*PhotoMesh)->TryGetObjectField(TEXT("evidence"),LaserProof)&&LaserProof&&LaserProof->IsValid()&&
           (*LaserProof)->TryGetNumberField(TEXT("roofFaces"),LaserRoof)&&(*LaserProof)->TryGetNumberField(TEXT("wallFaces"),LaserWall)&&
           (*LaserProof)->TryGetNumberField(TEXT("checks"),LaserChecks)&&NRPhotogrammetry::LaserProof(LaserRoof,LaserWall,LaserChecks,FaceRows->Num(),GroundTies->Num());
        const TSharedPtr<FJsonObject>* LocalProof=nullptr;
        FString LocalMethod,LocalSource;
        double LocalPoints=0.,LocalBlocks=0.,LocalMedian=0.,LocalP90=0.,LocalXY=0.,LocalPixels=0.;
        bool LocalAccepted=false,PhotoReview=false;
        if(SurfaceEnvelope)(*PhotoMesh)->TryGetBoolField(TEXT("visualOnly"),PhotoReview);
        const bool LocalPhotoOK=SurfaceEnvelope&&Method==TEXT("calibrated-multiview")&&Datum==TEXT("JGD-orthometric-local-v1")&&
            !bEarthPreview&&(TerrainDatum==TEXT("JGD-orthometric")||(PhotoReview&&TerrainDatum==TEXT("regional-orthometric-transition")))&&
            (*PhotoMesh)->TryGetArrayField(TEXT("groundAnchors"),GroundTies)&&GroundTies&&GroundTies->Num()>=5&&GroundTies->Num()<=NRPhotogrammetry::MaxAnchors&&
            (*PhotoMesh)->TryGetObjectField(TEXT("localGroundProof"),LocalProof)&&LocalProof&&LocalProof->IsValid()&&
            (*LocalProof)->TryGetStringField(TEXT("method"),LocalMethod)&&LocalMethod==(PhotoReview?TEXT("gsi-photo-visual-v1"):TEXT("gsi-dem-heldout-v1"))&&
            (*LocalProof)->TryGetStringField(TEXT("source"),LocalSource)&&LocalSource==TEXT("GSI DEM1A")&&
            (*LocalProof)->TryGetBoolField(TEXT("accepted"),LocalAccepted)&&LocalAccepted!=PhotoReview&&
            (*LocalProof)->TryGetNumberField(TEXT("points"),LocalPoints)&&(*LocalProof)->TryGetNumberField(TEXT("cells"),LocalBlocks)&&
            (*LocalProof)->TryGetNumberField(TEXT("medianM"),LocalMedian)&&(*LocalProof)->TryGetNumberField(TEXT("p90M"),LocalP90)&&
            (*LocalProof)->TryGetNumberField(TEXT("xyP90M"),LocalXY)&&(*LocalProof)->TryGetNumberField(TEXT("reprojectionP90Px"),LocalPixels)&&
            (PhotoReview?NRPhotogrammetry::LocalVisualProof(LocalPoints,LocalBlocks,LocalMedian,LocalP90,LocalXY,LocalPixels):
                         NRPhotogrammetry::LocalGroundProof(LocalPoints,LocalBlocks,LocalMedian,LocalP90,LocalXY,LocalPixels));
        const bool HasPhotoMesh=LaserOK||LocalPhotoOK||(SurfaceEnvelope&&Method==TEXT("calibrated-multiview")&&Datum==TEXT("WGS84-ellipsoid"));
        const TArray<TSharedPtr<FJsonValue>>* Footprints=nullptr;
        FString FootprintCredit,PhotogrammetryStatus,LidarStatus;
        R.Root->TryGetStringField(TEXT("photogrammetryStatus"),PhotogrammetryStatus);PhotogrammetryStatus=PhotogrammetryStatus.Left(72);
        R.Root->TryGetStringField(TEXT("lidarStatus"),LidarStatus);LidarStatus=LidarStatus.Left(96);
        if(!LidarStatus.IsEmpty())UE_LOG(LogTemp,Display,TEXT("NightRelay surveyed laser patch %d/%d: %s roofs %.0f walls %.0f"),CompositeJob.X,CompositeJob.Y,*LidarStatus,LaserRoof,LaserWall);
        const TSharedPtr<FJsonObject>* PhotoCatalogue=nullptr;
        if(R.Root->TryGetObjectField(TEXT("originalPhotoCatalogue"),PhotoCatalogue)&&PhotoCatalogue&&PhotoCatalogue->IsValid()){
            double Candidates=0.,Years=0.,TilesRead=0.;FString CatalogueState;
            if((*PhotoCatalogue)->TryGetNumberField(TEXT("candidateCentres"),Candidates)&&Candidates>=0&&Candidates<=48&&
                (*PhotoCatalogue)->TryGetNumberField(TEXT("years"),Years)&&Years>=0&&Years<=48&&
                (*PhotoCatalogue)->TryGetNumberField(TEXT("sourceTiles"),TilesRead)&&TilesRead>=0&&TilesRead<=4&&
                (*PhotoCatalogue)->TryGetStringField(TEXT("state"),CatalogueState))
                UE_LOG(LogTemp,Display,TEXT("NightRelay GSI original-photo index patch %d/%d: %s, %.0f camera-centre candidates across %.0f years, %.0f source tiles; catalogue is not calibrated coverage"),
                    CompositeJob.X,CompositeJob.Y,*CatalogueState.Left(45),Candidates,Years,TilesRead);
        }
        if(!PhotogrammetryStatus.IsEmpty())UE_LOG(LogTemp,Display,TEXT("NightRelay multiview patch %d/%d: %s"),CompositeJob.X,CompositeJob.Y,*PhotogrammetryStatus);
        const bool HintsOK=R.Root->TryGetArrayField(TEXT("footprintHints"),Footprints)&&Footprints&&Footprints->Num()>0&&Footprints->Num()<=NRObservation::MaxHints&&
           R.Root->TryGetStringField(TEXT("footprintCredit"),FootprintCredit)&&!FootprintCredit.TrimStartAndEnd().IsEmpty()&&FootprintCredit.Len()<=500&&
           !FootprintCredit.Contains(TEXT("\n"))&&!FootprintCredit.Contains(TEXT("\r"));
        const TSharedPtr<FJsonObject>* TopologyDoc=nullptr;
        if(R.Root->TryGetObjectField(TEXT("roofTopology"),TopologyDoc)&&TopologyDoc&&TopologyDoc->IsValid()){
            FString TopologyMethod;double CandidateFaces=0.,AcceptedRoofs=0.,AcceptedWalls=0.,MissingSupport=0.,ClosedBuildings=0.;
            if((*TopologyDoc)->TryGetStringField(TEXT("method"),TopologyMethod)&&TopologyMethod==TEXT("roof-ground-topology-v1")&&
               (*TopologyDoc)->TryGetNumberField(TEXT("samples"),CandidateFaces)&&CandidateFaces>=0&&CandidateFaces<=3072&&
               (*TopologyDoc)->TryGetNumberField(TEXT("roofFaces"),AcceptedRoofs)&&AcceptedRoofs>=0&&AcceptedRoofs<=3072&&
               (*TopologyDoc)->TryGetNumberField(TEXT("inferredWallFaces"),AcceptedWalls)&&AcceptedWalls>=0&&AcceptedWalls<=120&&
               (*TopologyDoc)->TryGetNumberField(TEXT("unsupported"),MissingSupport)&&MissingSupport>=0&&MissingSupport<=3072&&
               (*TopologyDoc)->TryGetNumberField(TEXT("fullyConnected"),ClosedBuildings)&&ClosedBuildings>=0&&ClosedBuildings<=384)
                UE_LOG(LogTemp,Display,TEXT("NightRelay roof topology worker z17/%d/%d: input %.0f, roof %.0f, inferred wall %.0f, unsupported %.0f, substantially closed buildings %.0f"),
                    CompositeJob.X,CompositeJob.Y,CandidateFaces,AcceptedRoofs,AcceptedWalls,MissingSupport,ClosedBuildings);
            double PartialEaveAssemblies=0.,EaveChecks=0.;
            if((*TopologyDoc)->TryGetNumberField(TEXT("roofFacadeIntegrated"),PartialEaveAssemblies)&&PartialEaveAssemblies>=0&&PartialEaveAssemblies<=384&&
                (*TopologyDoc)->TryGetNumberField(TEXT("roofFacadeCandidates"),EaveChecks)&&EaveChecks>=0&&EaveChecks<=10000000)
            {
                UE_LOG(LogTemp,Display,TEXT("NightRelay eave assemblies z17/%d/%d: %.0f buildings with connected observed roof and facade, %.0f candidate checks"),
                    CompositeJob.X,CompositeJob.Y,PartialEaveAssemblies,EaveChecks);
            }
        }
        // Propagate only stable, bounded worker codes into the game log and
        // Manager diagnostics. The worker's stderr and filesystem paths never enter.
        const TSharedPtr<FJsonObject>* Recovery=nullptr;
        int32 RecoveryEligible=0,RecoverySupplied=0,RecoveryUnresolved=0,ReasonCount=0;
        const TCHAR* WorkerCode=TEXT("not-reported");const TCHAR* ReasonCode=TEXT("none");
        const TCHAR* WorkerAction=nullptr;const TCHAR* ReasonText=nullptr;
        FString RecoveryReason;
        if(R.Root->TryGetObjectField(TEXT("buildingRecovery"),Recovery)&&Recovery&&Recovery->IsValid()){
            auto Count=[](const TSharedPtr<FJsonObject>& Doc,const TCHAR* Name){
                double N=0.;return Doc->TryGetNumberField(Name,N)&&FMath::IsFinite(N)&&N>=0.&&N<=10000.&&N==int32(N)?int32(N):0;
            };
            RecoveryEligible=Count(*Recovery,TEXT("eligible"));RecoverySupplied=Count(*Recovery,TEXT("recovered"));
            RecoveryUnresolved=Count(*Recovery,TEXT("unresolved"));
            FString State;
            struct FWorkerDiagnostic{const TCHAR* Code;const TCHAR* Action;};
            const FWorkerDiagnostic States[]={
                {TEXT("primary"),nullptr},{TEXT("alternate"),nullptr},{TEXT("cached"),nullptr},
                {TEXT("no-runtime"),TEXT("image runtime missing; launch from Manager")},
                {TEXT("runtime-dependency"),TEXT("image dependency missing or incompatible; launch from Manager")},
                {TEXT("worker-timeout"),TEXT("image analysis timed out; retry or copy diagnostics")},
                {TEXT("worker-error"),TEXT("image analysis failed; copy diagnostics")},
                {TEXT("invalid-result"),TEXT("invalid image analysis output; copy diagnostics")},
                {TEXT("no-image"),TEXT("no usable building image in this area")}};
            if((*Recovery)->TryGetStringField(TEXT("workerStatus"),State)&&State.Len()<=32)
                for(const auto& KnownDiagnostic:States)if(State==KnownDiagnostic.Code){WorkerCode=KnownDiagnostic.Code;WorkerAction=KnownDiagnostic.Action;break;}
            const TSharedPtr<FJsonObject>* Reasons=nullptr;
            if((*Recovery)->TryGetObjectField(TEXT("unresolvedReasons"),Reasons)&&Reasons&&Reasons->IsValid()){
                const FWorkerDiagnostic Labels[]={
                    {TEXT("noBuildingImage"),TEXT("no usable building image in this area")},
                    {TEXT("rasterRuntimeUnavailable"),TEXT("image runtime missing; launch from Manager")},
                    {TEXT("rasterAnalysisTimedOut"),TEXT("image analysis timed out; retry or copy diagnostics")},
                    {TEXT("rasterAnalysisFailed"),TEXT("image analysis failed; copy diagnostics")},
                    {TEXT("invalidRasterResult"),TEXT("invalid image analysis output; copy diagnostics")},
                    {TEXT("exclusionBudget"),TEXT("mapped safety exclusions exceed local budget")},
                    {TEXT("candidateAnalysisFailed"),TEXT("individual outlines could not be analysed")},
                    {TEXT("noGroundedHeight"),TEXT("roof has no supported ground-to-roof height")},{TEXT("noRoofEvidence"),TEXT("no reliable roof evidence")},{TEXT("missingImagePixels"),TEXT("roof pixels missing")},
                    {TEXT("waterConflict"),TEXT("mapped water conflict")},{TEXT("roadConflict"),TEXT("mapped road conflict")},
                    {TEXT("invalidOutline"),TEXT("invalid mapped outline")}};
                for(const auto& KnownDiagnostic:Labels){
                    const int32 N=Count(*Reasons,KnownDiagnostic.Code);
                    if(N>ReasonCount){ReasonCode=KnownDiagnostic.Code;ReasonText=KnownDiagnostic.Action;ReasonCount=N;}
                }
            }
        }
        const TSharedPtr<FJsonObject>* StreetStatus=nullptr;
        if(R.Root->TryGetObjectField(TEXT("streetFacadeStatus"),StreetStatus)&&StreetStatus&&StreetStatus->IsValid()){
            const auto ReadStreetCount=[](const TSharedPtr<FJsonObject>& Object,const TCHAR* Field)->int32{
                double Count=0.;return Object.IsValid()&&Object->TryGetNumberField(Field,Count)&&FMath::IsFinite(Count)&&Count>=0.&&Count<=100000.?int32(Count):0;
            };
            const TSharedPtr<FJsonObject>* Allocation=nullptr,*Ranked=nullptr,*Planned=nullptr;
            int32 OldPredicted=0,PlannedBuildings=0,WallTests=0;
            if((*StreetStatus)->TryGetObjectField(TEXT("allocation"),Allocation)&&Allocation&&Allocation->IsValid()){
                WallTests=ReadStreetCount(*Allocation,TEXT("testedWalls"));
                if((*Allocation)->TryGetObjectField(TEXT("previousRanked"),Ranked)&&Ranked)OldPredicted=ReadStreetCount(*Ranked,TEXT("buildings"));
                if((*Allocation)->TryGetObjectField(TEXT("allocated"),Planned)&&Planned)PlannedBuildings=ReadStreetCount(*Planned,TEXT("buildings"));
            }
            FString RawReason;(*StreetStatus)->TryGetStringField(TEXT("reason"),RawReason);
            const TCHAR* StreetReason=RawReason==TEXT("catalog-unavailable")?TEXT("catalog-unavailable"):
                RawReason==TEXT("no-eligible-licensed-view-pair")?TEXT("no-eligible-licensed-view-pair"):
                RawReason==TEXT("licensed-photos-unreadable-or-insufficient")?TEXT("licensed-photos-unreadable-or-insufficient"):TEXT("checked");
            UE_LOG(LogTemp,Display,TEXT("NightRelay automatic street coverage z17/%d/%d: candidates %d, downloaded/cached frames %d, tested walls %d, predicted buildings %d->%d, validated wall bands %d, %s"),
                CompositeJob.X,CompositeJob.Y,ReadStreetCount(*StreetStatus,TEXT("candidates")),ReadStreetCount(*StreetStatus,TEXT("frames")),WallTests,
                OldPredicted,PlannedBuildings,ReadStreetCount(*StreetStatus,TEXT("walls")),StreetReason);
        }
        const bool HasRecoveryReport=RecoveryEligible>0||RecoverySupplied>0||RecoveryUnresolved>0;
        if(HasRecoveryReport){
            // A specific runtime/timeout code is more actionable than a generic
            // aggregate error; an actual dominant map conflict remains shown.
            const TCHAR* Label=(WorkerAction&&(!ReasonText||FString(ReasonCode)==TEXT("rasterAnalysisFailed")||
                FString(ReasonCode)==TEXT("rasterRuntimeUnavailable")||FString(ReasonCode)==TEXT("invalidRasterResult")))?WorkerAction:ReasonText;
            if(Label)RecoveryReason=FString::Printf(TEXT("%s (%d)"),Label,ReasonCount>0?ReasonCount:RecoveryUnresolved);
            UE_LOG(LogTemp,Display,TEXT("NightRelay building recovery z17/%d/%d worker=%s reason=%s count=%d eligible=%d supplied=%d unresolved=%d"),
                CompositeJob.X,CompositeJob.Y,WorkerCode,ReasonCode,ReasonCount,RecoveryEligible,RecoverySupplied,RecoveryUnresolved);
        }
        if(!HasPhotoMesh&&!HintsOK&&!HasRecoveryReport&&LidarStatus.IsEmpty()&&!TreesOK&&!StreetOK&&Rows->IsEmpty()&&(!SurveyOK||SurfaceRows->IsEmpty())){CompositeRetry.Add(CompositeJob,Now+300.);return;}if(!Rows->IsEmpty()&&Source.IsEmpty()){CompositeRetry.Add(CompositeJob,Now+60.);return;}
        if(!SurfaceMaterial)SurfaceMaterial=Surface();if(!SurfaceMaterial){CompositeRetry.Add(CompositeJob,Now+30.);return;}
        auto* Mesh=MakeMesh(GetWorld());if(!Mesh){CompositeRetry.Add(CompositeJob,Now+30.);return;}Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);Mesh->SetCastShadow(false);
        if(auto* Old=CompositePatches.Find(CompositeJob)){
            if(!CompositeBackdrop.Contains(CompositeJob)&&(Old->Drawn>0||Old->PhotogrammetryDrawn>0))CompositeBackdrop.Add(CompositeJob,MoveTemp(*Old));
            else ReleaseCompositePatch(*Old);
            CompositePatches.Remove(CompositeJob);
        }
        CompositeRefresh.Remove(CompositeJob);
        if(CompositeBackdrop.Contains(CompositeJob)){Mesh->GetOwner()->SetActorHiddenInGame(true);Mesh->GetOwner()->SetActorEnableCollision(false);}
        auto& P=CompositePatches.FindOrAdd(CompositeJob);P.Rows=*Rows;P.Mesh=Mesh;P.Source=Source;if(SurveyOK){P.SurveyCredit=SurveyCredit;if(R.FacadeAtlas.Width<=1024&&R.FacadeAtlas.Height<=1024)if(auto* T=UploadPhotoPixels(R.FacadeAtlas.Pixels,R.FacadeAtlas.Width,R.FacadeAtlas.Height))if(auto* MID=UMaterialInstanceDynamic::Create(SurfaceMaterial,Mesh)){T->AddressX=T->AddressY=TA_Clamp;T->UpdateResource();MID->SetTextureParameterValue(TEXT("Photo"),T);MID->SetScalarParameterValue(TEXT("PhotoWeight"),1);MID->SetScalarParameterValue(TEXT("PhotoColorSupport"),float(NRComposite::PhotoColorSupport(Hour)*.8));Mesh->SetMaterial(0,MID);P.FacadeAtlas=MID;}}
        if(LocalPhotoOK&&PhotoReview&&PhotoMesh&&PhotoMesh->IsValid()){
            const TSharedPtr<FJsonObject>* Evidence=nullptr;const TArray<TSharedPtr<FJsonValue>>* Counted=nullptr;
            if((*PhotoMesh)->TryGetObjectField(TEXT("reviewSurfaceEvidence"),Evidence)&&Evidence&&Evidence->IsValid()&&
               (*Evidence)->TryGetArrayField(TEXT("inferred"),Counted)&&Counted&&Counted->Num()>0&&Counted->Num()<=144)
                PhotogrammetryStatus=FString::Printf(TEXT("photo review: %d inferred side patches"),Counted->Num());
        }
        P.PhotogrammetryStatus=PhotogrammetryStatus;P.LidarStatus=LidarStatus;P.bLidarGeometry=LaserOK;P.bOfficialArchiveLidar=LaserOK&&Method==TEXT("nagasaki-official-las-surface-v1");P.bLocalOrthometricPhotos=LocalPhotoOK;P.bPhotoVisualReview=LocalPhotoOK&&PhotoReview;
        if(P.bPhotoVisualReview){
            const TSharedPtr<FJsonObject>* Placement=nullptr;FString PlaceMethod;double Count=0.,Raw=0.,Spread=0.,Offset=0.;
            if((*PhotoMesh)->TryGetObjectField(TEXT("visualPlacement"),Placement)&&Placement&&Placement->IsValid()&&
                (*Placement)->TryGetStringField(TEXT("method"),PlaceMethod)&&PlaceMethod==TEXT("coherent-visual-placement-v1")&&
                (*Placement)->TryGetNumberField(TEXT("count"),Count)&&(*Placement)->TryGetNumberField(TEXT("rawMedianM"),Raw)&&
                (*Placement)->TryGetNumberField(TEXT("dispersionP90M"),Spread)&&(*Placement)->TryGetNumberField(TEXT("offsetM"),Offset)&&
                NRPhotogrammetry::VisualPlacement(Count,Raw,Spread,Offset)){
                UE_LOG(LogTemp,Display,TEXT("NightRelay photo review z17/%d/%d: historical suggested offset=%+.3fm not applied; live ground required; raw median=%+.3fm, support=%.0f"),CompositeJob.X,CompositeJob.Y,Offset,Raw,Count);
            }
        }
        P.RecoveryEligible=RecoveryEligible;P.RecoverySupplied=RecoverySupplied;P.RecoveryUnresolved=RecoveryUnresolved;
        P.RecoveryReason=MoveTemp(RecoveryReason);
        if(TreesOK)P.CanopyRows=*Trees;if(StreetOK)P.StreetRows=*Street;if(HintsOK)P.FootprintCandidates=Footprints->Num();
        if(HasPhotoMesh){
            const TSharedPtr<FJsonObject>* Appearance=nullptr;FString ColourMethod;double ColourFaces=0.;
            if(!LaserOK&&(*PhotoMesh)->TryGetObjectField(TEXT("appearance"),Appearance)&&Appearance&&Appearance->IsValid()&&
                (*Appearance)->TryGetStringField(TEXT("method"),ColourMethod)&&(*Appearance)->TryGetNumberField(TEXT("faces"),ColourFaces))
                P.bOriginalRgbProof=NRPhotogrammetry::OriginalRgbProof(ColourMethod==TEXT("depth-aligned-original-rgb-v1"),ColourFaces,FaceRows->Num());
            if(LaserOK&&LaserProof&&(*LaserProof)->TryGetStringField(TEXT("color"),ColourMethod)&&
                (ColourMethod==TEXT("provider RGB")||ColourMethod==TEXT("neutral measured surface")||ColourMethod==TEXT("orthophoto roof color only")))
                {P.LaserColourEvidence=ColourMethod;P.LaserRoofColourFaces=int32(LaserRoof);}
            if(P.bPhotoVisualReview){
                const TSharedPtr<FJsonObject>* RoofSemanticReceipt=nullptr;const TArray<TSharedPtr<FJsonValue>>* RoofSemanticRowValues=nullptr;FString TagsMethod;
                if((*PhotoMesh)->TryGetObjectField(TEXT("semanticReview"),RoofSemanticReceipt)&&RoofSemanticReceipt&&RoofSemanticReceipt->IsValid()&&
                    (*RoofSemanticReceipt)->TryGetStringField(TEXT("method"),TagsMethod)&&TagsMethod==TEXT("roof-ground-topology-v1")&&
                    (*RoofSemanticReceipt)->TryGetArrayField(TEXT("roles"),RoofSemanticRowValues)&&RoofSemanticRowValues&&RoofSemanticRowValues->Num()==FaceRows->Num()){
                    for(const auto& Tag:*RoofSemanticRowValues){
                        double RoofSemanticRoleValue=0.;
                        if(!Tag.IsValid()||!Tag->TryGetNumber(RoofSemanticRoleValue)||(RoofSemanticRoleValue!=1.&&RoofSemanticRoleValue!=2.&&RoofSemanticRoleValue!=10.&&!NRPhotogrammetry::FacadeReviewGroundMask(RoofSemanticRoleValue))){
                            P.PhotoRoofSemanticRoles.Reset();break;
                        }
                        P.PhotoRoofSemanticRoles.Add(uint8(RoofSemanticRoleValue));
                    }
                }
            }
            P.PhotogrammetryRows=*FaceRows;P.PhotogrammetryProtectRows=*Rows;P.PhotogrammetryCredit=PhotoMeshCredit;P.PhotogrammetryId=PhotoMeshId;
            for(int32 Slot=0;Slot<NRPhotogrammetry::AtlasSlots;++Slot){
                auto& Atlas=R.PhotogrammetryAtlases[Slot];P.PhotogrammetrySize[Slot]=FIntPoint(Atlas.Width,Atlas.Height);
                P.PhotogrammetryDecoded[Slot]=MoveTemp(Atlas);P.PhotogrammetryOpaque[Slot]=MoveTemp(R.PhotogrammetryOpaque[Slot]);
            }
            const TSharedPtr<FJsonObject>* Coverage=nullptr;double Seen=0.,Available=0.,Angles=0.,Sectors=0.;
            if(!LaserOK&&(*PhotoMesh)->TryGetObjectField(TEXT("coverage"),Coverage)&&Coverage&&Coverage->IsValid()&&
               (*Coverage)->TryGetNumberField(TEXT("views"),Seen)&&Seen>=2.&&Seen<=NRPhotogrammetry::MaxOriginalObservations&&Seen==int32(Seen)&&
               (*Coverage)->TryGetNumberField(TEXT("available"),Available)&&Available>=Seen&&Available<=NRPhotogrammetry::MaxOriginalObservations&&Available==int32(Available)&&
               (*Coverage)->TryGetNumberField(TEXT("smallAnglePairs"),Angles)&&Angles>=0.&&Angles<=NRPhotogrammetry::MaxObservationPairs&&Angles==int32(Angles)&&
               (*Coverage)->TryGetNumberField(TEXT("sectors"),Sectors)&&Sectors>=1.&&Sectors<=64.&&Sectors==int32(Sectors)){
                P.PhotoInputViews=int32(Seen);P.PhotoAvailableViews=int32(Available);P.PhotoSmallAnglePairs=int32(Angles);P.PhotoCoverageSectors=int32(Sectors);
            }
            if(!LaserOK&&Coverage&&Coverage->IsValid()){
                double LocalSide=0.,SteepFaces=0.;
                if((*Coverage)->TryGetNumberField(TEXT("localSidePairs"),LocalSide)&&
                    NRPhotogrammetry::WholeCount(LocalSide,0,NRPhotogrammetry::MaxObservationPairs)&&
                    (*Coverage)->TryGetNumberField(TEXT("steepFaces"),SteepFaces)&&
                    NRPhotogrammetry::WholeCount(SteepFaces,0,FaceRows->Num())){
                    P.PhotoLocalSidePairs=int32(LocalSide);P.PhotoWorkerSteepFaces=int32(SteepFaces);
                }
            }
            const TSharedPtr<FJsonObject>* EpochProof=nullptr;const TArray<TSharedPtr<FJsonValue>>* Dates=nullptr;
            FString EpochMethod;double EpochViews=0.,EpochFaces=0.;
            if(!LaserOK&&(*PhotoMesh)->TryGetObjectField(TEXT("temporal"),EpochProof)&&EpochProof&&EpochProof->IsValid()&&
               (*EpochProof)->TryGetStringField(TEXT("method"),EpochMethod)&&EpochMethod==TEXT("cross-epoch-stable-depth-v1")&&
               (*EpochProof)->TryGetNumberField(TEXT("faces"),EpochFaces)&&EpochFaces>=1.&&EpochFaces<=FaceRows->Num()&&EpochFaces==int32(EpochFaces)&&
               (*EpochProof)->TryGetNumberField(TEXT("views"),EpochViews)&&EpochViews>=3.&&EpochViews<=NRPhotogrammetry::MaxOriginalObservations&&EpochViews==int32(EpochViews)&&
               (*EpochProof)->TryGetArrayField(TEXT("dates"),Dates)&&Dates&&Dates->Num()>=2&&Dates->Num()<=NRPhotogrammetry::MaxObservationDates){
                bool DateOrder=true;FString LastDate;
                for(const auto& Date:*Dates){
                    FString CurrentDate;FDateTime ParsedDate;
                    if(!Date.IsValid()||!Date->TryGetString(CurrentDate)||CurrentDate.Len()!=10||
                       !FDateTime::ParseIso8601(*(CurrentDate+TEXT("T00:00:00Z")),ParsedDate)||(!LastDate.IsEmpty()&&CurrentDate.Compare(LastDate)<=0)){DateOrder=false;break;}
                    LastDate=CurrentDate;
                }
                if(DateOrder){
                    P.PhotoEpochFaces=int32(EpochFaces);P.PhotoEpochDates=Dates->Num();
                    UE_LOG(LogTemp,Display,TEXT("NightRelay epoch coordinate proof %d/%d: %d candidate faces, %d views across %d dates"),
                        CompositeJob.X,CompositeJob.Y,P.PhotoEpochFaces,int32(EpochViews),P.PhotoEpochDates);
                }
            }
            const TSharedPtr<FJsonObject>* FusedProof=nullptr;FString FusionMethod;double FusedCount=0.,SteepCount=0.,SourceCount=0.;
            if((*PhotoMesh)->TryGetObjectField(TEXT("fusion"),FusedProof)&&FusedProof&&FusedProof->IsValid()&&
               (*FusedProof)->TryGetStringField(TEXT("method"),FusionMethod)&&FusionMethod==TEXT("same-day-consensus-depth-v1")&&
               (*FusedProof)->TryGetNumberField(TEXT("confirmedFaces"),FusedCount)&&FusedCount>=1.&&FusedCount<=FaceRows->Num()&&FusedCount==int32(FusedCount)&&
               (*FusedProof)->TryGetNumberField(TEXT("confirmedWalls"),SteepCount)&&SteepCount>=0.&&SteepCount<=FusedCount&&SteepCount==int32(SteepCount)&&
               (*FusedProof)->TryGetNumberField(TEXT("maxSources"),SourceCount)&&SourceCount>=3.&&SourceCount<=NRPhotogrammetry::MaxOriginalObservations&&SourceCount==int32(SourceCount)){
                P.PhotoFusedFaces=int32(FusedCount);P.PhotoFusedWalls=int32(SteepCount);
            }
            if((*PhotoMesh)->TryGetArrayField(TEXT("groundAnchors"),GroundTies)&&GroundTies&&GroundTies->Num()<=NRPhotogrammetry::MaxAnchors)
                P.PhotogrammetryAnchors=*GroundTies;
        }
        FString PhotoId;
        P.bVerifiedRoofTint=R.bVerifiedRoofTint;P.RoofTintParts=R.RoofTintParts;P.RoofPartMask=R.RoofPartMask;
        bool bHouseWarmCache=false;R.Root->TryGetBoolField(TEXT("houseWarmCache"),bHouseWarmCache);
        if(bHouseWarmCache)UE_LOG(LogTemp,Display,TEXT("NightRelay checked house-composite reused z17/%d/%d through original photo proof"),CompositeJob.X,CompositeJob.Y);
        const bool HasCanonicalImage=R.Root->TryGetObjectField(TEXT("image"),Image)&&Image&&Image->IsValid()&&
           (*Image)->TryGetNumberField(TEXT("grid"),Grid)&&Grid==2.;
        if(HasCanonicalImage&&(*Image)->TryGetStringField(TEXT("photoId"),PhotoId)&&PhotoHex(PhotoId))
            P.bCurrentRoofPhotoProof=ReadSharedPhoto(CompositeJob).Id==PhotoId;
        if(HasCanonicalImage&&!P.bCurrentRoofPhotoProof){
            // A changed orthophoto cannot invalidate a checked independent
            // survey or original-camera mesh. Withhold only the stale pixels.
            R.Photo=FNRDecodedGroundPhoto();R.FinishAtlas=FNRDecodedGroundPhoto();
            UE_LOG(LogTemp,Display,TEXT("NightRelay composite patch %d/%d: stale ground image withheld; independent surfaces retained"),CompositeJob.X,CompositeJob.Y);
        }
        if(P.bVerifiedRoofTint||P.bCurrentRoofPhotoProof){
            FString Attribution;
            if((*Image)->TryGetStringField(TEXT("roofOnlyAttribution"),Attribution)&&Attribution.Len()<=500&&!Attribution.Contains(TEXT("\r"))&&!Attribution.Contains(TEXT("\n")))P.Credit=Attribution;
            else if((*Image)->TryGetStringField(TEXT("attribution"),Attribution)&&Attribution.Len()<=500&&!Attribution.Contains(TEXT("\r"))&&!Attribution.Contains(TEXT("\n")))P.Credit=Attribution;
        }
        if(!Source.IsEmpty()&&ValidRPCPhoto){
            if(auto* Tex=UploadPhotoPixels(R.RPCAtlas.Pixels,1024,1024)){
                Tex->AddressX=Tex->AddressY=TA_Clamp;Tex->Filter=TF_Bilinear;Tex->UpdateResource();
                for(int32 Band=0;Band<4;++Band)if(auto* MID=UMaterialInstanceDynamic::Create(SurfaceMaterial,Mesh)){
                    MID->SetTextureParameterValue(TEXT("Photo"),Tex);MID->SetScalarParameterValue(TEXT("PhotoWeight"),1.);
                    MID->SetScalarParameterValue(TEXT("RPCSurfaceRoughness"),NRSceneDetail::RPCRoughness[Band]);
                    MID->SetScalarParameterValue(TEXT("PhotoColorSupport"),float(NRComposite::PhotoColorSupport(Hour)*.8));
                    Mesh->SetMaterial(3+Band,MID);P.RPCAtlas[Band]=MID;P.RPCCredit=RPCCredit;
                }
            }
        }
        if(WantsRPC){
            if(P.RPCCredit.IsEmpty())CompositeInputState.Add(CompositeJob,TEXT("upload rejected"));
            else CompositeInputState.Add(CompositeJob,TEXT("registered / atlas ready"));
        }
        if(R.FinishAtlas.Width==1024&&R.FinishAtlas.Height==1024){
            if(auto* Texture=UploadPhotoPixels(R.FinishAtlas.Pixels,1024,1024)){
                if(auto* Mat=UMaterialInstanceDynamic::Create(SurfaceMaterial,Mesh)){
                    Texture->AddressX=Texture->AddressY=TA_Clamp;Texture->UpdateResource();
                    Mat->SetTextureParameterValue(TEXT("Photo"),Texture);Mat->SetScalarParameterValue(TEXT("PhotoWeight"),1);
                    Mesh->SetMaterial(2,Mat);P.FinishAtlas=Mat;
                }
            }
        }
        if(R.Root->TryGetObjectField(TEXT("image"),Image)&&Image&&Image->IsValid()&&(*Image)->TryGetNumberField(TEXT("grid"),Grid)&&(Grid==1||Grid==2)&&(*Image)->TryGetStringField(TEXT("attribution"),Credit)&&!Credit.IsEmpty()&&Credit.Len()<=500&&R.Photo.Width==256*Grid&&R.Photo.Height==256*Grid){
            if(auto* T=UploadPhotoPixels(R.Photo.Pixels,R.Photo.Width,R.Photo.Height))if(auto* MID=UMaterialInstanceDynamic::Create(SurfaceMaterial,Mesh)){T->AddressX=T->AddressY=TA_Clamp;T->UpdateResource();MID->SetTextureParameterValue(TEXT("Photo"),T);MID->SetScalarParameterValue(TEXT("PhotoWeight"),1);MID->SetScalarParameterValue(TEXT("PhotoColorSupport"),float(NRComposite::PhotoColorSupport(Hour)));Mesh->SetMaterial(1,MID);P.Photo=MID;P.Grid=int32(Grid);P.Credit=Credit;if(Grid==2&&PhotoHex(PhotoId)){P.PhotoId=PhotoId;
                UE_LOG(LogTemp,Display,TEXT("NightRelay composite roof z18 patch %d/%d | photo %s"),CompositeJob.X,CompositeJob.Y,*PhotoId);}}}
        return;
    }
    if(!Enabled||!Center.valid()||bGroundHeld||IsMapBusy())return;
    // At most one geometry batch and one worker in flight; overlap computation and I/O.
    BuildPending();FIntPoint Target(-1,-1);
    if(Now<CompositeNext)return;
    // Terrain may have been unavailable during a build. Retry only a completely
    // empty patch, never replace existing visible geometry during a frame.
    for(auto It=CompositePatches.CreateIterator();It;++It)if(!CompositeBackdrop.Contains(It.Key())&&It.Value().Drawn==0&&It.Value().FootprintCandidates==0&&It.Value().PhotogrammetryRows.IsEmpty()&&It.Value().SurfaceDrawn==0&&It.Value().CanopyDrawn==0&&It.Value().StreetDrawn==0&&It.Value().StreetCursor>=It.Value().StreetRows.Num()&&It.Value().CanopyCursor>=It.Value().CanopyRows.Num()&&It.Value().Cursor>=It.Value().Rows.Num()&&It.Value().Deferred.IsEmpty()&&It.Value().SurfaceCursor>=It.Value().SurfaceRows.Num()){ReleaseCompositePatch(It.Value());CompositeRetry.Add(It.Key(),Now+180.);It.RemoveCurrent();}
    constexpr int DX[]={0,0,1,0,-1,1,1,-1,-1},DY[]={0,-1,0,1,0,-1,1,1,-1};
    for(int I=0;I<9;++I){const auto P=NRComposite::Offset(Center,DX[I],DY[I]);if(!P.valid())continue;FIntPoint K(P.x,P.y);const auto* Retry=CompositeRetry.Find(K);if((CompositePatches.Contains(K)&&!CompositeRefresh.Contains(K))||(Retry&&Now<*Retry))continue;Target=K;break;}
    if(Target.X<0||(CompositePatches.Num()>=NRComposite::MaxPatches&&!CompositeRefresh.Contains(Target))){CompositeNext=Now+1.;return;}
    const FString Node=FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_NODE")),Script=FPaths::Combine(FPaths::GetPath(FPlatformMisc::GetEnvironmentVariable(TEXT("NIGHTRELAY_MAP_WORKER"))),TEXT("world-composite.mjs"));if(!FPaths::FileExists(Node)||!FPaths::FileExists(Script)){CompositeNext=Now+15.;return;}
    const FString Id=FGuid::NewGuid().ToString(EGuidFormats::Digits);CompositeDir=FPaths::Combine(WorldDir(),TEXT("runtime"),Id+TEXT(".composite"));CompositeJob=Target;CompositeJobEpoch=CompositeEpoch;CompositeStarted=Now;CompositeNext=Now+(ContextFrameMs>40.?2.:.5);
    FString SourceMode=TEXT("auto");if(!bEarthPreview){const auto LL=LatLon((Target.X+.5)/8.,(Target.Y+.5)/8.);FVector Location;if(!LocalPosition(LL,Location)){CompositeRetry.Add(Target,Now+30.);CompositeDir.Empty();return;}const double Span=RegionSize*100/TileWidth;const int32 Section=FMath::Clamp(int32(std::floor(-Location.X/Span+TileWidth*.5)),0,TileWidth-1)*TileWidth+FMath::Clamp(int32(std::floor(Location.Y/Span+TileWidth*.5)),0,TileWidth-1);if(auto* Objects=ObjectTiles.Find(Section))for(const auto& Entry:Objects->Buildings){const TSharedPtr<FJsonObject>* Item=nullptr;FString Provenance;if(Entry.IsValid()&&Entry->TryGetObject(Item)&&Item&&Item->IsValid()&&(*Item)->TryGetStringField(TEXT("heightProvenance"),Provenance)){if(Provenance==TEXT("plateau:measuredHeight")){SourceMode=TEXT("plateau");break;}SourceMode=Provenance==TEXT("gba:height")?TEXT("gba"):TEXT("overture");}}}
    const FString Args=FString::Printf(TEXT("\"%s\" %d %d %s %s"),*Script,Target.X,Target.Y,*Id,*SourceMode);CompositeWorker=FPlatformProcess::CreateProc(*Node,*Args,false,true,true,nullptr,0,nullptr,nullptr);if(!CompositeWorker.IsValid()){CompositeRetry.Add(Target,Now+30.);CompositeDir.Empty();}
#endif
}






// NightRelay build check: fast-cpp TU marker
