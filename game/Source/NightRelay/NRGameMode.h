#pragma once
#include "CoreMinimal.h"
#include "NRFlora.h"
#include "NRFramePacing.h"
#include "NRPhotogrammetryPolicy.h"
#if !UE_BUILD_SHIPPING
#include "NRDriveRoute.h"
#endif
#include "NRBuildingRecoveryPolicy.h"
#include "NRRoadFixturePolicy.h"
#include "NRRoadEvidence.h"
#include <map>
#include <string>
#include "GameFramework/GameModeBase.h"
#include "GameFramework/HUD.h"
#include "HAL/PlatformProcess.h"
#include "Async/Future.h"
#include <atomic>
#include <memory>
#include "NRTrafficRuntime.h"
#include "NRLaneSupport.h"
#include "NRTransitRuntime.h"
#include "NRTransitScene.h"
#include "NRPedestrianRuntime.h"
#include "NRGameplayState.h"
#include "NRSessionMenu.h"
#include "NRMapDirectory.h"
#include "NRFootJourney.h"
#include "NRBayGuide.h"
#include "NRMapRoadIndex.h"
#include "NRDriveBook.h"
#include "NRActionRoad.h"
#include "NRWorldContextPolicy.h"
#include "NRFacilityPolicy.h"
#include "NRShopLedger.h"
#include "NRMeasuredStreamPolicy.h"
#include "NRCompositePolicy.h"
#include "NRTunnelCut.h"
#include "NRRoadTrench.h"
#include "NRRoadFormation.h"
#include "NRViaduct.h"
#include "NRCorridorGraph.h"
#include "NRGameMode.generated.h"
class UInstancedStaticMeshComponent;
class ADirectionalLight;
class UProceduralMeshComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class AActor;
class ANRCharacter;
class UTexture2D;
class UActorComponent;
struct FNRDecodedGroundPhoto { TArray64<uint8> Pixels; TArray<uint8> GreenBits,Habitat; int32 Width=0, Height=0; double ReadyAt=0.; };
class FJsonObject;
class FJsonValue;
UCLASS()
class NIGHTRELAY_API ANRGameMode : public AGameModeBase {
    GENERATED_BODY()
public:
    ANRGameMode();
    bool bStartupProfileMenu=false,bResumeProfile=false;
    bool ShouldResumeProfile()const{return bResumeProfile;}
    virtual void InitGame(const FString& MapName,const FString& Options,FString& ErrorMessage) override;
    virtual void Tick(float DeltaSeconds) override;
    TSharedPtr<struct FNRImpactScene> Impacts;
    TSharedPtr<struct FNRWeatherScene> WeatherScene;
    double GeographicElevation(const FVector& P) const{return ReferenceHeight+P.Z/100.;}
    double LocalElevation(double M)const{return (M-ReferenceHeight)*100.;}
    float GetHour() const {return Hour;}
    bool IsTimeFrozen() const {return bTimeFrozen;}
    void SetHour(float NewHour);
    void ToggleTimeFrozen(){bTimeFrozen=!bTimeFrozen;}
    bool HasImportedRegion() const {return bImported;}
    bool HasTerrain() const {return GridN>1;}
    bool HasPhotos() const {return bPhotoDisplayed;}
    FString GroundPhotoStatus(const FVector& Position) const;
    TArray<FString> SurveyRecords(const FVector& Position) const;
    FString DisplayEvidence(const FVector& Position) const;
    bool HasLocalBuildingGeometry(const FVector& Position) const;
    void MiniBuildingShapes(const FVector& Origin,double Reach,TArray<TArray<FVector2D>>& Out) const;
    const FString& FacilityStatus() const{return FacilityNote;}
    const FString& MappedRoadFixtureStatus() const{return RoadFixtureStatus;}
    const FString& MappedRoadAccessStatus() const{return RoadFixtureAccess;}
    FString CompositeAttribution() const;
    const FString& FacilityAttribution() const{return FacilityCredit;}
    bool UseFacility(APlayerController* PC);
    bool RetailDoor(APlayerController* PC);
    bool InShop() const;
    bool AtHome()const;
    bool UseHome(APlayerController* PC);
    bool DesignateHome(const FVector2D* Pin,FString& Message);
    bool HomeLocation(FVector2D& Result)const;
    bool BeginDecorating(int32 Kind,FString& Message);
    void CancelFurnishing();
    bool FurnishingKey(FKey Key,bool Repeated);
    bool TakeFurniture(FString& Message);
    FString HomeSummary()const;
    FString FurnishingPrompt()const;
    bool InsideBuilding()const;
    FString BuildingPrompt()const;
    bool LiftSelector(FKey Key);
    void IndoorPlants(AActor* PlantHost,FNRPlanting&& Batch){Grove.Submit(PlantHost,MoveTemp(Batch));}
    bool HomeReserved(const FVector2D& Center)const;
    bool CampaignAction(APlayerController* PC,int32 Choice);
    void CampaignLog(TArray<FString>& Lines,int32 Stage=-1)const;
    bool MissionTarget(FVector2D& Geo,FString& Hint)const;
    FString MissionPrompt()const;
    int32 CampaignStage()const;
    bool AtReceiver()const;
    bool RightHandCab() const;
    FNRTransitScene& LocalServices(){return TransitScene;}
    bool CheckHullWater(FVector Center,double Heading,double& WaterZ,bool Full=false)const;
    bool FindInshoreLaunch(const FVector& Near,FVector& Location,FRotator& Rotation,double& WaterZ)const;
    bool PublishedWaterLevel(const FVector& Point,double& Level,bool RegionalOnly=false)const;
    bool SwimSurface(const FVector& P,double& Z,bool& Interior)const;
    FString ShopMessage(bool Detail=false) const;
    bool ReadCheckout(FNRShopScreen& Out)const;
    bool CheckoutKey(FKey Key,bool Repeat,APlayerController* PC);
    FNRShopLedger ReadBag(const ANRCharacter& Player)const;
    void ApplyBag(ANRCharacter& Player,const FNRShopLedger& Bag);
    void AwardTrial();
    bool HasWaterVisual() const {return !WaterVisualActors.IsEmpty();}
    bool HasGsiPhotos() const {return bGsiPhotoDisplayed;}
    int32 GetLoadedTileCount() const {return TerrainTiles.Num();}
    const FString& GetDetailAttribution() const {return DetailAttribution;}
    FString NearPhotoAttribution() const {return NearPhotoMesh.IsValid()?NearPhotoCredit:FString();}
    bool IsEarthPreview() const {return bEarthPreview;}
    bool GroundGameplayReady() const {return (bEarthPreview?bObservedGroundReady&&!bEarthLanding&&!bGroundHeld:HasTerrain());}
    double GeographicHeading(double Yaw) const {return bEarthPreview?Yaw+90.:Yaw;}
    const FString& Observed3DAttribution() const {return Observed3DSource;}
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    FVector2D GeographicPosition(const FVector& P) const;
    struct FMapPhotoFrame {
        TWeakObjectPtr<UTexture2D> Texture;
        FString Credit;
        FIntPoint Key=FIntPoint::ZeroValue;
        int32 EffectiveZoom=14;
    };
    void MapFrames(TArray<FMapPhotoFrame>& Out)const;
    struct FMapName {FString Id,Name;FVector2D Geo;bool bBuilding=false,bVisit=false,bParking=false;};
    struct FMappedParkingVisit {FString Id,Name; TArray<FVector2D> Path; TArray<int8> Grades; int32 StopIndex=INDEX_NONE;};
    const TArray<FMappedParkingVisit>& MappedParkingVisits() const {return StreetParkingVisits;}
    bool ParkingRejoinOnLayer(const FVector& Car,const FVector2D& Heading,int8 Grade) const;
    bool ParkingVisitGround(FVector2D Geo,FVector& Spot) const {if(!LocalPosition(Geo,Spot))return false;Spot.Z=GroundHeight(Spot.X,Spot.Y);return true;}
    void NearbyShops(TArray<NRPlaces::FSpot>& Points) const;
    bool AtSelectedShop(FVector2D Door)const;
    uint32 WalkPublication()const;
    void RefreshParkingGuide(APawn* Player,FNRBayGuide& Guide,const FVector2D* Stop)const;
    float WalkCost(FVector2D XY,FVector2D Goal,bool GoingToDoor)const;
    uint64 MapNamesVersion()const{return MapNameEpoch;}
    const TArray<FMapName>& MapPlaceNames() const {return PlaceMapNames;}
    const TArray<FMapName>& MapContextBuildingNames() const {return PlaceTileBuildingNames;}
    const TMap<int32,TArray<FMapName>>& MapBuildingNames() const {return BuildingMapNames;}
    const FString& MapPlaceAttribution() const {return FacilityCredit;}
    bool TryMapPlayerLocation(const APawn* Pawn,FVector2D& Location,FVector2D& Ahead,bool& bHasHeading) const;
    bool RequestRegion(double Lat,double Lon,bool Warp,bool Detail=false,bool PreferObserved=false,bool SceneCacheRefresh=false);
    const FString& MapStatus() const {return RuntimeStatus;}
    const FString& TerrainAttribution() const {return TerrainSource;}
    const FString& VectorAttribution() const {return VectorSource;}
    bool IsMapBusy() const {return Worker.IsValid()||RegionRead.IsValid();}
    bool UseOpening(APlayerController* PC);
    FString OpeningAction(ANRCharacter* C,bool Activate)const;
    bool TransitInteract(APlayerController* PC){return TransitScene.Interact(PC);}
    FString TransitPrompt(const FVector& Here) const {return TransitScene.Prompt(Here);}
    const FNRTransitRuntime& Transit() const {return TransitRuntime;}
    bool FindCraftSite(bool Boat,const FVector& Near,FVector& Location,FRotator& Rotation,double& WaterZ,TArray<FVector2D>& WaterArea) const;
    bool LocalPosition(const FVector2D& Geo,FVector& Out) const;
    bool TrafficProjection(const FVector2D& Geo,FVector& Out) const;
    FNRActionRoad& RoadActions(){return ActionRoad;}
    const FNRPedestrianRuntime& Pedestrians() const {return PedestrianRuntime;}
    bool LakeReference(const FVector2D& Geo,double& Surface,double& MeanDepth) const;
    bool WaterBed(const FVector2D& Geo,double& Bed,bool* Ocean=nullptr) const;
    void AdvanceMapRoads(bool Expanded);
    bool TryBusLane(const FVector& At,const FVector& Heading,int32 Side,FVector& Out) const;
    void MiniRoads(const FVector& Center,double Radius,TArray<FNRMapStroke>& Out) const;
private:
    double NextSemanticSnapshot=0; FString LastSemanticImage;
    FNRTrafficRuntime TrafficRuntime; FNRActionRoad ActionRoad;
    FNRTransitRuntime TransitRuntime;
    FNRTransitScene TransitScene; uint64 TransitRevision=0;
    FNRPedestrianRuntime PedestrianRuntime;
    UPROPERTY() TObjectPtr<ADirectionalLight> Sun;
    UPROPERTY() TObjectPtr<class ASkyLight> CitySky;
    UPROPERTY() TObjectPtr<class AExponentialHeightFog> CityHaze;
    UPROPERTY() TObjectPtr<class APostProcessVolume> CityGrade;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> CityCladdingMaterial;
    UPROPERTY() TObjectPtr<UMaterialInterface> CityHardwareMaterial;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> CityRoofMaterial;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> CityGlassMaterial;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> CitySignMaterial;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> CityAsphaltMaterial;
    UPROPERTY() TObjectPtr<ADirectionalLight> CityMoon;
    UPROPERTY() TMap<int32,TObjectPtr<UMaterialInstanceDynamic>> CityGroundMaterials;
    struct FBuildingVisit;
    TSharedPtr<FBuildingVisit> BuildingVisitState;
    void TickBuildings(APawn* Pawn);
    void LeaveBuilding(bool Relocate);
    void AttachSurveySurface(UProceduralMeshComponent* C,UProceduralMeshComponent* Layer);
    struct FWorldLife;
    TSharedPtr<FWorldLife> Life;
    void LoadWorldLife();
    void SaveWorldLife();
    void TickWorldLife(APawn* Pawn);
    void ReleaseHome();
    bool BindHome(const FVector2D* Pin,bool Restore,FString& Message);
    void TickFurnishing(ANRCharacter* Player);
    void TickSignals(APawn* Pawn);
    bool LocateChapter(APawn* Pawn,int32 Stage);
    struct FRetailState;
    TSharedPtr<FRetailState> Retail;
    void TickRetail(APawn* Pawn);
    bool RetailBuy(APlayerController* PC);
    bool VendingBuy(APlayerController* PC);
    void RegisterDrinks(const FString& Id,const FVector& At);
    void ClearRetail();
    struct FOpenVolumes;
    TSharedPtr<FOpenVolumes> OpenVolumes;
    struct FCityStudio;
    TSharedPtr<FCityStudio> CityStudio;
    void InitCityMaterials();
    void StartCityLighting();
    void TickCityLighting();
    void TickCityArchitecture(APawn* Pawn);
    void ClearCityArchitecture();
    double NextCityLighting=0.;
    float CityNight=0.f;
    int32 SkyInterval=-1;
    UPROPERTY() TObjectPtr<AActor> EarthGeo;
    UPROPERTY() TObjectPtr<AActor> EarthTerrain;
    UPROPERTY() TObjectPtr<AActor> EarthBuildings;
    FString Observed3DSource;
    TSharedPtr<struct FNRMapRoadIndex> MapRoadIndex;
    FString ObservedOverrideUrl,ObservedOverrideAttribution;
    // A manager session is independent of persistent measured-world settings.
    TSet<FIntPoint> LocalTerrainCells;
    FVector2D LocalTerrainStart=FVector2D::ZeroVector;
    bool ReadLocalTerrainSession();
    bool bOverrideFullScene=false,bOverrideActive=false; FVector4 OverrideBounds=FVector4(0,0,0,0);
    UPROPERTY() TArray<TObjectPtr<AActor>> ObservedLayers;
    UPROPERTY() TObjectPtr<UActorComponent> EarthRaster;
    FString EarthRasterCredit,WorldModeNote;
    bool bEarthRasterJapan=false,bAllowObservedPreview=false;
    bool StartPreferredWorld();
    void ReadObservedOverride();
    void ClearObservedLayers();
    int32 NextObservedFeature=-1; void PollObservedFeatures();
    NRMeasuredStream::Pressure MeasuredPressure; double NextFeatureAt=0;
    void ConfigureEarthRaster(bool bJapan);
    bool OverrideCovers(double Lat,double Lon) const;
    bool bObservedFullScene=false; bool bObservedFallback=false; int32 ObservedChoice=-1;

    void SelectObservedSource(double Lat,double Lon,bool bAllowFullScene);
    void RestoreReferenceTerrain();
    bool bObservedGroundReady=false; bool bEarthLanding=false,bEarthSamplePending=false,bEarthSampleReady=false; double EarthLandingStarted=0; int32 EarthLandingSerial=0;
    FVector EarthDestination=FVector::ZeroVector; void BeginEarthLanding(double Lat,double Lon); void PollEarthLanding();
    bool bStableGround=false,bGroundHeld=false; FVector StablePawn=FVector::ZeroVector,StableContact=FVector::ZeroVector; void GuardObservedGround();
    TArray<FVector> StableTriangle; double SnapshotAt=0; UPROPERTY() TObjectPtr<UProceduralMeshComponent> RetainedGround; void ClearRetainedGround();
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> PreparedGround; double PreparedAt=0; bool bUsingPrepared=false; void ClearPreparedGround();
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> CookingGround;
    TWeakObjectPtr<APawn> CookingPawn; TArray<FVector> CookingContacts; FVector CookingPosition=FVector::ZeroVector; double CookingAt=0; int32 CookingSerial=0; bool bCookingVehicle=false;
    void QueuePreparedGround(APawn* Pawn,const TArray<FVector>& Triangles,const TArray<FVector>& Contacts,bool Vehicle);
    void PollPreparedGround(); void ClearCookingGround();
    bool GuardChaosGround(APawn* Pawn); TWeakObjectPtr<APawn> PreparedVehicle; FVector VehicleSnapshotPosition=FVector::ZeroVector; TArray<FVector> VehicleContacts;
    bool bRepairRequested=false; void TryObservedRoadRepair();
    float Hour=14.f; bool bTimeFrozen=false; bool bImported=false; bool bEarthPreview=false; bool bRuntimeTickLogged=false;
    int32 GridN=0; double RegionSize=0, ReferenceHeight=0;
    TArray<double> Heights, CollisionHeights; FVector StartPosition=FVector(0,0,250);
    struct FPhotoTile { FMapPhotoFrame Frame; uint64 Revision=0; FString File,TemporalGroundHash; FVector2D Center; int32 Section=0; double Radius=0; bool Attempted=false; bool Available=true; bool Detail=false; int32 DetailGrid=4,DisplayedGrid=0,DisplayedPixels=0; FString Attribution,BaseAttribution; TSharedPtr<TArray<uint8>> GreenBits; int32 GreenSide=0; };
    uint32 StreetPhotoRevision=0;
    TArray<FPhotoTile> PhotoTiles;
    // One resident material/texture per active geographic section; survives mesh LOD promotion.
    UPROPERTY() TMap<int32,TObjectPtr<UMaterialInstanceDynamic>> ResidentPhotoMaterials;
    std::shared_ptr<std::atomic_bool> PhotoCancel;
    TFuture<FNRDecodedGroundPhoto> PhotoRead; FPhotoTile PendingPhoto; TWeakObjectPtr<UProceduralMeshComponent> PendingPhotoMesh;
    void ApplyPhoto(UProceduralMeshComponent* Mesh,FPhotoTile& Photo,UTexture2D* Texture);
    struct FPhotoRoofBinding { TWeakObjectPtr<UProceduralMeshComponent> Mesh; int32 Section; };
    TMap<int32,TArray<FPhotoRoofBinding>> RoofBindings;
    TMap<TWeakObjectPtr<UProceduralMeshComponent>,int32> SuppressedRegionalRoofs,SuppressedRegionalWalls;
    int32 RegionalPhotoRoofs=0;
    TMap<TWeakObjectPtr<UProceduralMeshComponent>,int32> ReplacedRoofCollision;
    struct FCompositePatch;
    void ApplyCompositeRoofCollision(FCompositePatch& Patch);
    void SetFacadeClaims(FCompositePatch& Patch,bool Visible);
    void SetRegionalRoofSuppression(UProceduralMeshComponent* Mesh,int32 Delta);
    UPROPERTY() TMap<int32,TObjectPtr<UProceduralMeshComponent>> TerrainTiles;
    UPROPERTY() TMap<int32,TObjectPtr<AActor>> VegetationActors;
    int32 TileWidth=1,TileGrid=65;
    struct FPlant { FVector2D Position; bool Tree; };
    TArray<FPlant> Plants;
    struct FOpenGrid {
        FString Token;
        int32 Side=0,TileX=0,TileY=0;
        double Pitch=0.,Offset=0.;
        TArray<uint8> RejectLayer;
        bool Anchored=false;
    };
    TMap<int32,FOpenGrid> OpenSurveys;
    TMap<TWeakObjectPtr<UProceduralMeshComponent>,TSharedPtr<NRFormation::FCells>> NewOpenHeights;
    TMap<int32,TSharedPtr<NRFormation::FCells>> OpenHeights;
    TMap<int32,FVector2D> ReliefFocus;
    double NextReliefAt=0.;
    void ReceiveOpenGrid(const FJsonObject& Row,int32 Section,int32 TileX,int32 TileY);
    void CommitOpenHeights(int32 Section,UProceduralMeshComponent* Mesh);
    void FocusOpenGround(const FVector& Eye);
    struct FTerrainBake;
    struct FTerrainPacked;
    struct FTerrainWork;
    TSharedPtr<FTerrainWork> TerrainWork,FormationWork;
    TMap<int32,bool> TerrainRequests;
    void ClearTerrainBakes();
    void PumpTerrainBakes();
    bool ValidTerrainRequest(int32 Section)const;
    bool TerrainBakePending(int32 Section,bool bNear)const;
    void RequestTerrainBake(int32 Section,bool bNear,bool bRebuild);
    UProceduralMeshComponent* AttachTerrain(FTerrainPacked& Packed,int32 Section,bool bNear,bool bStaged);
    void InstallTerrain(int32 Section,bool bNear,UProceduralMeshComponent* Mesh,bool bCarved);
    FVector TerrainVertex(int32 X,int32 Y) const;
    FVector2D TileCenter(int32 Section) const;
    void StreamTerrain(const FVector2D& Position,bool Initial=false,bool bAllowFar=true);
    bool AddTerrainTile(int32 Section,bool bNear=true,bool bRebuild=false,bool bAsyncCook=false);
    TSet<int32> FarTerrain;
    void AddVegetation(int32 Section);
    FNRFloraScene Grove;
    void UpdateMappedLandscape();
    struct FNaturalSurfaceState;
    TSharedPtr<FNaturalSurfaceState> Nature;
    TMap<int32,FDateTime> NatureCacheSeen;
    void ReadLandforms(int32 Section,const TSharedPtr<FJsonObject>& Doc);
    void UpdateHabitat(int32 Section,TArray<uint8>&& Cells,bool bMapped);
    void TickNature();
    void ClearNature();
    void TerrainParameters(UMaterialInstanceDynamic* Ground)const;
    TSet<int32> LandscapeBuilt,LandscapeLegacy;
    TArray<TSharedPtr<FJsonValue>> LandscapePending;
    TMap<FString,int32> LandscapeCounts;
    int32 LandscapeSection=INDEX_NONE,LandscapeAt=0,LandscapePavingBatches=0;
    double LandscapeNext=0.;
    struct FProvisionalCityBatch;
    struct FProvisionalDeadline {double ReadyAt=0.;int32 ReleasedRows=0;};
    struct FNearIndexedBuilding { int32 Index; FVector2f Anchor; };
    struct FRoadReplacement {
        struct FPiece {
            TWeakObjectPtr<UProceduralMeshComponent> Mesh;
            TArray<FNRLaneSupport::FStrip> Lanes;
            bool Physical=false;
        };
        TArray<FPiece> Pieces;
        TArray<NRFormation::FPaving> Replay;
        TArray<NRRoadTrench::Cut> Cuts;
        TArray<TSharedPtr<FJsonValue>> VisibleRows,Incoming;
        TSet<const FJsonValue*> VisibleDecks;
        int32 VisibleCursor=0;
        bool Staged=false,Failed=false,NeedsTunnel=false;
        double RetryAt=0.;
        void Discard();
    };
    struct FObjectTile {
        TSharedPtr<NRStreets::FPavement> WalkCoverage;
        FString OpenSurveyId,OpenCityId,OpenRoadId;
        bool bOpenRefresh=false;
        TSharedPtr<FRoadReplacement> Replacement;
        const TArray<TSharedPtr<FJsonValue>>& RoadsInUse()const{return Replacement?Replacement->VisibleRows:Roads;}
        bool TrafficPending()const{return Replacement.IsValid()||RoadCursor<Roads.Num();}
        int32 ReflowCursor=0;
        TMap<int32,uint32> PlacedFootprints;
        bool HasStagedRoads()const{return Replacement?Replacement->Staged:RoadStaged;}
        int32 VisibleRoadCursor()const{return Replacement?Replacement->VisibleCursor:RoadCursor;}
        bool DeckInUse(const FJsonValue* Row)const{
            return Replacement?Replacement->VisibleDecks.Contains(Row):PreparedDeckRows.Contains(Row);
        }
        TWeakPtr<FJsonValue> AppendProbeFirst,AppendProbeLast; int32 AppendProbeRows=INDEX_NONE,AppendProbeOldRows=INDEX_NONE; bool RoadStaged=false,bReflowCity=false; TArray<NRRoadTrench::Cut> RampCuts; TArray<TWeakObjectPtr<UProceduralMeshComponent>> RoadVisuals; TArray<TSharedPtr<FJsonValue>> Roads,Buildings; int32 DeckOwnerSection=INDEX_NONE; TSet<const FJsonValue*> PreparedDeckRows; TMap<FIntPoint,TArray<FNearIndexedBuilding>> NearBuildingCells; TMap<FIntPoint,TSharedPtr<FProvisionalCityBatch>> PendingProvisional; TMap<FIntPoint,FProvisionalDeadline> EarlyCityDeadlines; int32 IndexedBuildingRows=0,NearMade=0,ForwardMade=0,CorridorJobs=0; int32 RoadCursor=0,BuildingCursor=0,MappedObstacles=0,VisibleMeasured=0,VisibleProvisional=0; bool bBuildingTotalsLogged=false; TArray<int32> DeferredBuildings,RetryBuildings; TSet<int32> BuildingsBuiltAhead; FVector2D DeferredAt=FVector2D::ZeroVector; TArray<TWeakObjectPtr<AActor>> Actors; TArray<TWeakObjectPtr<UProceduralMeshComponent>> PhotoRoofs; TWeakObjectPtr<UInstancedStaticMeshComponent> RoadMesh,BuildingMesh,MarkMesh,WalkMesh,BridgeMesh,PierMesh,WindowMesh,DoorMesh; };
    struct FDeckWindowRow { TWeakPtr<FJsonValue> Row; int32 Section=INDEX_NONE; };
    TMap<FIntPoint,TArray<FDeckWindowRow>> DeckWindowCells;
    TMap<const FJsonValue*,TWeakPtr<FJsonValue>> DeckWindowSeams;
    TSet<const FJsonValue*> DeckWindowRampRoutes;
    NRViaduct::FTable Viaducts;
    void PrepareViaducts();
    void BeginRoadReplacement(FObjectTile& Tile,const TArray<TSharedPtr<FJsonValue>>& Rows,bool NeedsTunnel);
    void RestartRoadReplacement(FObjectTile& Tile);
    void TickRoadReplacements();
    bool InstallRoadReplacement(int32 Section,FObjectTile& Tile);
    bool bDeckWindowIndexed=false;
    struct FPairedBridgeDeck{TWeakPtr<FJsonValue> Peer;int8 Side=0;};
    struct FBridgeEndPin{FVector2D Pos;double Z=0.;bool Foot=false;};
    TMap<const FJsonValue*,int8> DividedMedianSide; // -1: median on left of A->B, +1: median on right
    TSet<const FJsonValue*> DividedMedianNoOrange; // Non-canonical half of narrow divided pair (LaneMode=3, no double orange line)
    TMap<const FJsonValue*,FPairedBridgeDeck> PairedBridgeDecks;
    TMap<const FJsonValue*,uint8> BridgeSidewalkSides; // bit 0 (1): left integrated sidewalk, bit 1 (2): right
    TMap<FIntPoint,TArray<FBridgeEndPin,TInlineAllocator<4>>> BridgeEndPins;
    NRCorridorGraph::FState CorridorGraph;
    struct FCitySurvey;
    struct FCorridorWork;
    TSharedPtr<FCorridorWork> CorridorWork;
    uint32 CorridorInputRevision=0;
    TMap<int32,uint32> TransportFingerprints;
    bool bSurveyReady=false;
    double NextSurveyAt=0.;
    void CancelCorridorWork();
    void PumpCorridorWork();
    bool BuildCorridorGraph();
    double RetryCorridorAfter=0.;
    void ResetDeckWindow(){CancelCorridorWork();TransportFingerprints.Reset();Viaducts.Reset();DeckWindowCells.Reset();DeckWindowSeams.Reset();DeckWindowRampRoutes.Reset();DividedMedianSide.Reset();DividedMedianNoOrange.Reset();PairedBridgeDecks.Reset();BridgeSidewalkSides.Reset();BridgeEndPins.Reset();CorridorGraph.ResetAll();BoreCuts.Reset();BoreFloors.Reset();BoreApproaches.Reset();TransportGrade.Reset();TransportSections.Reset();bDeckWindowIndexed=false;}
    TMap<int32,FObjectTile> ObjectTiles; struct FRegionalBuildingBinding { TWeakObjectPtr<UProceduralMeshComponent> Mesh; FString SourceId; }; TMap<FString,FRegionalBuildingBinding> RegionalBuildings; TSet<FString> AmbiguousRegionalBuildings; int32 RegionEpoch=0,EnrichRegionEpoch=0;
    void QueueObjects(const TSharedPtr<FJsonObject>& Root); void StreamObjects(const FVector2D& Position,bool bVisual=true); FVector2D DriveStreamVelocity() const; void ReleaseObjects(int32 Section,bool bKeepRoads=false);
    void StageRoadNetwork(int32 Section,FObjectTile& Tile,const FVector2D& Focus);
    void BuildRoadBatch(FObjectTile& Tile,TSharedPtr<FJsonValue> PriorityRoad={},bool bSparseBudget=false);
    void PrimePredictedDeck(const FVector& PawnPosition,const FVector2D& Heading,double SpeedCm);
    bool RoadFloorNear(const FVector& Estimate,double Tolerance,double& FloorZ) const;
    void IndexNearBuildings(FObjectTile& Tile);
    void PublishProvisionalBuildings(const FVector2D& Position,const FVector2D& Drive,bool bUploadFree);
    double LastEarlyCityPublish=-1.;
#if !UE_BUILD_SHIPPING
    double CityPublishAuditStart=-1.;
    bool bCityNearPublishReference=false;
#endif
    void BuildObjectBatch(int32 Section,FObjectTile& Tile,bool bBuildRoads=true,bool bForward=false,bool bSparse=false,int32 NearRow=INDEX_NONE,int32 ReservedNear=0);
    bool SampleMappedRoadDeck(const FVector& Pt,int8 Grade,double Bearing,FVector& Out,const FString* RequiredWay=nullptr);
    void UpdateRoadPaint(const FVector& Player,FIntPoint Tile); void ClearRoadPaint();
    TWeakObjectPtr<UProceduralMeshComponent> RoadPaintSurface;
    TSet<FString> PaintSeen;
    // World-space ownership for map paint and inferred markings. Modes 1..6
    // are painted crosswalk, prohibited site, stop, occupied, hint and lines.
    struct FStreetMarkRef { FVector2D A,B; uint8 Mode=0; double Width=0.; bool Deck=false; };
    TArray<FStreetMarkRef> PaintReferences;
    uint32 PaintReferenceSerial=0;
    FString StreetNation,StreetTrafficSide;
    struct FPaintPage {
        TArray<TSharedPtr<FJsonValue>> Rows;
        FVector Origin=FVector::ZeroVector;
        FDateTime Stamp,HashStamp;
        FString Nation,Side;
        bool bValid=false;
    };
    TFuture<FPaintPage> PaintRead;
    TArray<TSharedPtr<FJsonValue>> PaintRows;
    FIntPoint PaintTile=FIntPoint(-1,-1); int32 PaintRegionEpoch=0,PaintCursor=0,PaintSection=0; bool bPaintPagePending=false;
    uint64 MapStructureSerial=0,PavingGeneration=0,PaintPavingGeneration=0; double PavingPublishedAt=0.,NextSparseRoadAt=0.;
    FDateTime PaintFileStamp,PaintHashStamp; double NextRoadPaintPoll=0.,PaintBuiltAt=0.; FVector PaintOrigin=FVector::ZeroVector;
    UPROPERTY() TObjectPtr<UMaterialInterface> SurfaceMaterial;
    UPROPERTY() TObjectPtr<UMaterialInterface> MappedFacadeMaterial;
    bool bPhotoDisplayed=false; bool bGsiPhotoDisplayed=false;
    FString DetailAttribution;
    float PhotoTimer=0;
    struct FRegionReadResult {
        TSharedPtr<FJsonObject> Root;
        bool bEqualToCurrent=false;
    };
    TFuture<FRegionReadResult> RegionRead;
    FDateTime LoadedWindowStamp;
    int64 LoadedWindowBytes=-1;
    int32 LoadedWindowEpoch=-1;
    void TrackLoadedWindow(const FString& File);
    void AuditWarpReady(const FVector2D& Dest,const APawn* Pawn,bool bRetained);

    FProcHandle Worker; FString Candidate,RuntimeStatus=TEXT("Preparing geographic world"),TerrainSource,VectorSource;
    double CenterLat=35.6595,CenterLon=139.7005; int32 CenterX=-1,CenterY=-1;
    bool bTerrainCoverageStale=false;
    uint64 RegionReadEpoch=0;
    std::map<std::string, NRRoadEvidence::Row> LoadedRoadGeometryEvidence;
    bool bRoadEvidenceRefreshAttempted=false;
    ANRCharacter* ReleaseForWarp();
    FVector WarpLanding(ANRCharacter* Walker,FVector At)const;
    bool bWarpQueued=false,bQueuedDetail=false,bQueuedObserved=false;
    FVector2D QueuedDestination=FVector2D::ZeroVector;
    double RequestedLat=0,RequestedLon=0; bool bWarpRequest=false,bInitialRequest=false,bSceneCacheRefresh=false,bSceneCacheUpgradeNeeded=false,bSceneCacheUpgradeAttempted=false;
    double NextRequest=0,RequestStarted=0,LastWarpAccepted=0,SceneGroundReady=0,NextWarpForegroundPoll=0;
    bool bWarpSourceLogged=false,bWarpCompositeLogged=false;
    UPROPERTY() TArray<TObjectPtr<AActor>> RegionActors;
    bool BuildLocalRegion(const FString& File,bool Fallback,TSharedPtr<FJsonObject> Prepared=nullptr);
    void PollRegion();
    void PollEnrichment(); void ApplyEnrichment();
    void ReceiveSceneSnapshot(const TSharedPtr<FJsonObject>& Root,bool bEarly);
    void RefreshWorldContext(); void ClearWorldContext();
    void ReceiveWorldContext(const TSharedPtr<FJsonObject>& Root);
    uint64 MapNameEpoch=1;
    TArray<FMapName> PlaceMapNames,PlaceTileBuildingNames;
    TMap<int32,TArray<FMapName>> BuildingMapNames;
    double NextLocalMapPlaces=0;
    struct FPostedPlate {
        FString Key,Layout,Legend,Translation,Route,Sub,Tone,Direction;
        FVector4 UV=FVector4(0.,0.,1.,1.);
        double Width=60.,Height=60.;
        int32 Sheet=INDEX_NONE,Outline=0;
        bool bMirror=false;
    };
    struct FRoadFixtureRow {
        TArray<FPostedPlate> Plates;
        int8 Arrow=0,ExtraArrow=0;
        bool bHighway=false,bGantry=false,bBidirectionalToll=false;
        uint8 Lanes=0;
        FString Primary,Secondary,Route,ExitName,ExitNumber,Extra,ExtraRoute,ExtraNumber,ExtraSecondary,Straight;
        FNRStopLink StopLink;
        bool bStationGeometry=false,bStreetRail=false,bRailSegregated=false;
        FVector2D StationGeo=FVector2D::ZeroVector;double StationRise=0.,StationAxis=0.,StationHand=1.;int8 StationGrade=0;
        uint8 Shelter=1;
        FString Id,RegionCode,Symbol;
        bool bMappedControl=false;
        NRRoadFixture::Kind Kind=NRRoadFixture::Kind::Invalid;
        NRRoadFixture::Sign Sign=NRRoadFixture::Sign::Generic;
        TArray<FVector2D> Shape;
        FVector4 Bounds;
        double Bearing=-1.; FString Label,Use; float GaugeM=1.435f,WireHeight=0.f; int16 DistanceM=0; bool bWire=false,bCrossing=false,bLights=false,bBarrier=false,bLeft=false;
        FVector2D RailA=FVector2D::ZeroVector,RailB=FVector2D::ZeroVector;
        float BlendA=800.f,BlendB=800.f,Setback=0.f,StreetWidth=0.f;
        bool bPedestrian=false,bCallButton=false,bCantilever=false,bMarkedSpace=false;
        double HydroRise=-1.,HydroLevel=-1.e6;
        double MappedHeight=-1.; int8 Grade=0; uint8 Detail=0, Country=0, Layout=0;
    };
    TArray<FRoadFixtureRow> RoadWarningRows;
    uint32 RoadWarningRevision=0;
    struct FRoadFixtureInput {
        FIntPoint Tile=FIntPoint(-1,-1);
        FDateTime Stamp;
        FString Source;
        TArray<FRoadFixtureRow> Rows;
        FString AccessHint; TArray<FMappedParkingVisit> ParkingVisits;
        bool bReadable=false,bValid=false;
    };
    TFuture<FRoadFixtureInput> RoadFixtureRead;
    TFuture<TMap<FIntPoint,FString>> RailReceipts;
    FIntPoint RailReceiptCenter=FIntPoint(-1,-1);
    int32 RailReceiptSpan=0;
    double RailPollAt=0.,RailRebuildAt=0.;
    void RefreshRailInputs(double Now);
    FIntPoint RoadFixtureTile=FIntPoint(-1,-1);
    FDateTime RoadFixtureStamp;
    FString RoadFixtureSource,RoadFixtureStatus,RoadFixtureAccess;
    NRSignal::FPlan StreetSignals,NextSignals;
    TArray<FRoadFixtureRow> RoadFixtureRows; TArray<FMappedParkingVisit> StreetParkingVisits;
    TArray<int32> RoadFixturePending;
    struct FFixtureBuffers;
    TSharedPtr<FFixtureBuffers> FixtureBuffers;
    TWeakObjectPtr<UProceduralMeshComponent> RoadFixtureLive,RoadFixtureBuild;
    TSet<FString> RoadEmbeddedRailIds;
    // Terrain-bound environment art, separate from evidence-backed road fixtures.
    struct FStreetScenery;
    TSharedPtr<FStreetScenery> StreetScenery;
    TSharedPtr<struct FNRParkedFleet> ParkedFleet;
    TSharedPtr<struct FNRTrafficLighting> TrafficLighting;
    struct FStreetWalk { FVector2D A,B; double Half; };
    TMap<FIntPoint,TArray<FStreetWalk>> StreetWalkCells;
    int32 StreetWalkEpoch=INDEX_NONE,StreetWalkRevision=0;
    void RegisterStreetWalk(const FVector& A,const FVector& B,double Half);
    void PublishStreetLayers(const FVector& Focus,double Now);
    void TickStreetScenery(const FVector& Focus);
    void ClearStreetScenery();
    void PublishEmbeddedStreetRail(bool bDeferred=false);
    TArray<FVector> RoadsideReserved;
    uint32 RoadsideRevision=0;
    FVector RoadFixtureFocus=FVector::ZeroVector;
    int32 RoadFixtureIndex=0,RoadFixtureSection=0,RoadFixtureParts=0,RoadFixtureDrawn=0,RoadFixtureVisible=0;
    int32 RoadFixtureSpanAt=1,RoadFixtureModuleAt=0,RoadFixtureRowEmitted=0;
    bool bRoadFixtureHasFocus=false,bRoadFixtureRowDrawn=false;
    struct FBridgeDeckCache{FVector2D A,B,Dir;double Length=0.,Half=0.,Rise0=0.,Rise1=0.;int32 Grade=0;const FJsonValue* Key=nullptr;};
    TArray<FBridgeDeckCache> CachedBridgeDecks;
    double RoadFixtureReadAt=0.,RoadFixtureRecheckAt=0.,RoadFixtureNextRebuildAt=0.;
    uint32 RoadFixtureBuiltSignature=0, RoadFixturePageSerial=0, RoadFixtureRequestEpoch=0, RoadFixtureReadEpoch=0;
    double FixtureDeckChanged=0.,FixtureDeckSnapped=0.;
    FVector2D FixturePageOrigin=FVector2D(999.,999.);
    double FixturePageView=0.;
    bool bFixtureWantsDeck=false,bRoadFixtureDirty=false;
    void TickMappedRoadFixtures(APawn* Pawn);
    void ClearMappedRoadFixtures(bool Wait=false);
    struct FFacility {FString Id,Role,Name,Category;FVector2D Geo;};
    TArray<FFacility> Facilities; TArray<FNRTransitRuntime::FMarker> ContextWalkTargets; FString FacilityNote,FacilityCredit;
    NRWorldContext::Scheduler ContextScheduler; NRWorldContext::Job ContextJob;
    NRWorldContext::Tile ContextTile; int32 ContextSerial=0,EnrichContextSerial=0;
    FNRFramePacing Pacing;
    bool bEnrichPlaces=false; double ContextFrameMs=0; NRFacility::Wallet ContextWallet;
    TMap<FString,int32> OwnedGoods;
    struct FCompositeResult { TSharedPtr<FJsonObject> Root; FNRDecodedGroundPhoto Photo,FacadeAtlas,FinishAtlas,RPCAtlas,PhotogrammetryAtlases[NRPhotogrammetry::AtlasSlots]; TArray<uint8> PhotogrammetryOpaque[NRPhotogrammetry::AtlasSlots]; bool bVerifiedRoofTint=false; int32 RoofTintParts=0; uint32 RoofPartMask=0; };
    struct FReplacedFacade {TWeakObjectPtr<UProceduralMeshComponent> Mesh;bool bWhole=false;};
    struct FPhotogrammetryTriangle {FVector P[3],N;FLinearColor C[3];FVector2D UV[3];int32 Slot=INDEX_NONE;FString FusedBuildingId,FusedBuildingSource; int32 FusedWall=INDEX_NONE; bool FacadeOverlay=false,bFusionRgb=false,bOpaqueOriginalAtlas=false;NRRecovery::Point SourceTriangle[3];bool AboveTerrain=false,ElevatedRoof=false;uint8 RoofReviewRole=0;};
    struct FPhotogrammetryProtection {NRPhotogrammetry::Bounds Bounds;TArray<FVector> Ring;double Top=0,RoofBottom=0,RoofTop=0,Side=0;FString VerifiedBuildingId,BuildingSource; uint32 CoveredEdges=0;bool ObservedRoof=false;};
    struct FCompositePatch { bool bRoofCollisionActive=false; TArray<TWeakObjectPtr<UProceduralMeshComponent>> ContactRoofOwners; TArray<TWeakObjectPtr<UProceduralMeshComponent>> SuppressedRoofs; TArray<FReplacedFacade> Replaced; TArray<TSharedPtr<FJsonValue>> Rows,SurfaceRows,CanopyRows,StreetRows; TWeakObjectPtr<UProceduralMeshComponent> Mesh; TWeakObjectPtr<UMaterialInstanceDynamic> Photo,FacadeAtlas,FinishAtlas,RPCAtlas[4]; FString Source,Credit,SurveyCredit,RPCCredit,PhotoId,PhotogrammetryStatus,LidarStatus; int32 Grid=0,Cursor=0,Section=7,CanopyCursor=0,CanopyDrawn=0,StreetCursor=0,StreetDrawn=0,FinishDrawn=0,RoofProps=0,RPCWallDrawn=0,RPCRoofDrawn=0,RPCDepthDrawn=0,RPCHouseHeightDrawn=0,RectWallDrawn=0,RectRoofDrawn=0,OpticalDrawn=0,Drawn=0,Textured=0,RegisteredRoofs=0,FacadeTagged=0,RoofTagged=0,Pyramids=0,Shaped=0,FacadePhotoCount=0,SurfaceCursor=0,SurfaceDrawn=0,FootprintCandidates=0; TArray<TSharedPtr<FJsonValue>> Deferred; double RetryAt=0; bool bRetried=false,bRPCCommitted=false,bContactShadow=false;
        TArray<TSharedPtr<FJsonValue>> PhotogrammetryRows,PhotogrammetryAnchors,PhotogrammetryProtectRows;
        TArray<FPhotogrammetryProtection> PhotogrammetryExclusions;
        TArray<FPhotogrammetryTriangle> PhotogrammetryPrepared; TArray<uint8> PhotoRoofSemanticRoles;
        TArray<TSharedPtr<FJsonValue>> RecoveryDeferred;
        NRRecovery::Mask ObservedRoofMask,ObservedWallMask;
        bool bVerifiedRoofTint=false,bCurrentRoofPhotoProof=false,bProgressiveLogged=false;int32 RoofTintParts=0; uint32 RoofPartMask=0;
        TSet<const FJsonValue*> RecoveryVisited;
        double EligibleWallSquareMeters=0.,ObservedStreetSquareMeters=0.;
        int32 RecoveryRoofs=0,RecoveryGroundedWallEdges=0,RecoveryGroundedBuildings=0,RecoveryOmittedWalls=0,RecoveryDrawn=0,ProvisionalDrawn=0,PhotoRoofPaletteDrawn=0,StreetFacadeDrawn=0,WallCoverageEdges=0,WallPhotoEdges=0,WallPhotoBuildings=0,SurveyedRoofs=0,SourceRoofTriangles=0,SourceWallTriangles=0,RecoveryProtected=0,RecoveryEligible=0,RecoverySupplied=0,RecoveryUnresolved=0;
        TWeakObjectPtr<UProceduralMeshComponent> PhotogrammetryMesh;
        TWeakObjectPtr<UMaterialInstanceDynamic> PhotogrammetryMaterials[NRPhotogrammetry::AtlasSlots];
        TWeakObjectPtr<UMaterialInstanceDynamic> PhotogrammetryRgbMaterial;
        FNRDecodedGroundPhoto PhotogrammetryDecoded[NRPhotogrammetry::AtlasSlots];
        TArray<uint8> PhotogrammetryOpaque[NRPhotogrammetry::AtlasSlots];
        FIntPoint PhotogrammetrySize[NRPhotogrammetry::AtlasSlots]{};
        FString PhotogrammetryCredit,PhotogrammetryId,RecoveryReason,LaserColourEvidence;
        TSet<FString> FusedBuildingIds; int32 FusedWallRgbFaces=0,FusedWallAtlasFaces=0,FusionWithheld=0; int32 PhotoObservedRgbFaces=0,PhotoAppearanceRejected=0,LaserRoofColourFaces=0,PhotoRecognizedRoofs=0,PhotoSeenWalls=0,PhotoInferredGroundWalls=0;
        bool bOriginalRgbProof=false,bAppearanceLogged=false;
        int32 PhotogrammetryCursor=0,PhotogrammetryProtectCursor=0,PhotogrammetryDrawn=0,PhotoFusedFaces=0,PhotoFusedWalls=0,PhotoInputViews=0,PhotoAvailableViews=0,PhotoSmallAnglePairs=0,PhotoLocalSidePairs=0,PhotoWorkerSteepFaces=0,PhotoCoverageSectors=0,PhotoEpochFaces=0,PhotoEpochDates=0,PhotogrammetryTextured=0,PhotogrammetryFacade=0,PhotogrammetrySection=0;
        TArray<NRPhotogrammetry::Anchor> OfficialArchiveLiveControls;
        NRPhotogrammetry::DatumRetry PhotogrammetryDatum;
        double PhotogrammetryDatumCm=0.;bool bPhotogrammetryTurn=false,bPhotogrammetryStarted=false,bLidarGeometry=false,bOfficialArchiveLidar=false,bLocalOrthometricPhotos=false,bPhotoVisualReview=false;
    };
    TMap<FIntPoint,FCompositePatch> CompositePatches,CompositeBackdrop; TSet<FIntPoint> CompositeRefresh; TMap<FIntPoint,double> CompositeRetry;
    TMap<FIntPoint,FString> CompositeInputState,CompositeInputStamps,CompositePhotoIds,CompositeObservationState;
    FString SatelliteViewStatus,SatelliteStatusFile;
    FDateTime SatelliteViewModified;
    double SatelliteViewExpiresMs=0.;
    double CompositeInputNext=0.;
    uint64 PhotogrammetryGroundRevision() const;
    uint64 GroundMeshRevision=0;
    double LastPhotoColorSupport=-1.,CompositeShadowAt=0.;
    void UpdatePhotoColorSupport();
    FString CompositeInputStamp(FIntPoint Key) const;
    FProcHandle CompositeWorker; TFuture<FCompositeResult> CompositeRead; FString CompositeDir; FIntPoint CompositeJob=FIntPoint(-1,-1); int32 CompositeEpoch=0,CompositeJobEpoch=0; double CompositeStarted=0,CompositeNext=0,CompositeBuildAt=0;
    void ReleaseCompositePatch(FCompositePatch& Patch); void PollCompositeWorld(); void InvalidateCompositeSection(int32 Section,bool bKeepVisible=false); void ClearCompositeWorld(bool bWait=false); void BuildCompositeBatch(FIntPoint Key,FCompositePatch& Patch,APawn* Pawn);
    void BuildPhotogrammetryBatch(FIntPoint Key,FCompositePatch& Patch,APawn* Pawn);


    FProcHandle EnrichWorker; FString EnrichFile; double EnrichStarted=0,NextEnrich=0,NextGba=0; int32 EnrichX=-1,EnrichY=-1,EnrichWidth=0; bool bEnrichRoads=false,bEnrichScene=false; int32 EnrichSection=INDEX_NONE; TSet<int32> SceneDone; TMap<int32,double> SceneRetry; TMap<int32,FString> SceneEvidence; FString LastGbaRevision;
    TFuture<TSharedPtr<FJsonObject>> EnrichRead,EnrichPreviewRead;
    int32 EnrichPreviewEpoch=-1,EnrichPreviewSection=INDEX_NONE;bool bEnrichPreviewScheduled=false;
 TMap<int32,TArray<TSharedPtr<FJsonValue>>> PendingBuildings;
    void ClearRegion(bool KeepTraffic=false,bool CarryRide=false);
    struct FClearDeckSpan { FVector2D A,B; double Width=0.,RiseA=0.,RiseB=0.; TWeakPtr<FJsonValue> Source; bool WorldZ=false; };
    struct FGroundRoadCorridor { FVector2D A,B; double HalfWidth=0.,Sidewalk=0.; };
    TArray<FClearDeckSpan> ClearanceDecks;
    TMap<FIntPoint,TArray<int32>> ClearanceDeckCells;
    TArray<FGroundRoadCorridor> GroundRoads;
    TMap<FIntPoint,TArray<int32>> GroundRoadCells;
    NRFormation::FCells LocalRoadGrade;
    NRFormation::FCells TransportGrade;
    TSet<int32> TransportSections;
    const NRFormation::FCell* GroundCell(FIntPoint Key) const {
        if (const auto* C=TransportGrade.Find(Key)) return C;
        return LocalRoadGrade.Find(Key);
    }
    void ApplyTransportTerrain(TSet<int32> Refresh);
    void BuildTransportTunnels();
    TMap<int32,TArray<NRRoadTrench::Cut>> BoreCuts;
    TMap<FIntPoint,TArray<FNRLaneSupport::FStrip>> BoreFloors;
    TSet<const FJsonValue*> BoreApproaches;
    bool BoreFloorNear(const FVector& Feet,double& OutZ)const;
    TArray<NRFormation::FBridgeCeiling> FlatBridgeDatums;
    TSharedPtr<NRFormation::FState> RoadFormation;
    TSet<int32> GradedSections;
    void QueueRoadFormation(int32 Section,const TArray<TSharedPtr<FJsonValue>>& IncomingLots);
    void UpdateRoadFormation();
    bool WaitingForFormation(int32 Section)const;
    void BeginRoadPublication(int32 Section,NRFormation::FResult&& Result);
    void PrepareRoadPublication();
    void CancelRoadPublication();
    void PublishRoadFormation();
    void SnapshotRoadRiders(TArray<NRFormation::FRider>& Out,const TSet<FIntPoint>* Changed) const;
    void RefitRoadRiders(const TArray<NRFormation::FRider>& Before,bool bRegionChanged);
    void SwapRoadSamples(NRFormation::FResult& Result);
    void BuildLocalRoadGrade(const TSharedPtr<FJsonObject>& Root);
    void IndexClearanceDecks(const TSharedPtr<FJsonObject>& Root);
    void ReserveStreet(const FVector2D& A,const FVector2D& B,double Radius,double Walk=0.);
    void RefreshCityPlacements();
    static uint32 PlacementStamp(const TArray<FVector2D>& Ring);
    bool BuildingCrossesDeck(const TArray<FVector2D>& Ring,double Base,double Top) const;
    bool ResolveBuildingGroundRoads(TArray<FVector2D>& Ring,const FVector2D& Mid,double HeightCm=0.) const;
#if !UE_BUILD_SHIPPING
    bool bCityLoadAudit=false,bCityLoadReference=false;
    mutable uint64 CityDeckTerrainProbes=0;
    uint64 CityRoofTerrainProbes=0;
    double CityLoadPrev=0.,CityLoadFirst=-1.;
    TArray<double> CityLoadIntervals;
#endif


    void UpdatePhotos();
    void QueueGroundPhoto(FPhotoTile& Tile);
    void PrimeWarpPhotoFromTerrain();
    void FinishPrimedWarpPhoto();
    TOptional<FVector2D> WarpPhotoPrimeDest;
    bool bWarpPhotoPrimed=false;
    double GroundPhotoQueueAudit=0.;
    mutable FString WaterGridKey; mutable TArray<double> WaterGrid; mutable double WaterGridRetry=0; mutable FString OceanMaskKey; mutable TSet<int32> OceanIndices; mutable double OceanMaskRetry=0; mutable FString LakeGridKey; mutable TMap<int32,FVector2D> LakeGrid; mutable double LakeGridRetry=0;
    void PollWater(); void UpdateWaterVisual();
    struct FWaterPatch {
        TWeakObjectPtr<UProceduralMeshComponent> Component;
        int32 Slot=0;
        TMap<FIntPoint,TArray<int32>> Cells;
        TArray<int32> Large;
    };
    TArray<FWaterPatch> WaterPatches;
    void PublishWater(UProceduralMeshComponent* Component,int32 Slot);
    UPROPERTY() TMap<int32,TObjectPtr<AActor>> WaterVisualActors;
    TSet<int32> WaterVisualDone, RiverBedsApplied; double WaterVisualNext=0; FString TerrainDatum;
    FProcHandle WaterWorker; double WaterNext=0,WaterStarted=0;
    void PollPrefetch(); void StopPrefetch();
#if !UE_BUILD_SHIPPING
    void TickDrivingQA(float D);
    void TickVisitChainQA();
    bool VisitChainSurface(FVector XY,FVector2D Dir,int8 Grade,double& Height,FVector2D* SpanA=nullptr,FVector2D* SpanB=nullptr,double* HalfWidth=nullptr) const;
    bool bVisitChainInitialized=false;
    int32 VisitChainStage=0;
    double VisitChainStart=0.,VisitChainEvent=0.,VisitChainNext=0.,VisitChainMeters=0.;
    FMappedParkingVisit VisitChain;
    NRDriveRoute::Route VisitChainIn,VisitChainOut;
    NRDriveRoute::State VisitChainProgress;
    TWeakObjectPtr<class ANRPlayerRoadPawn> VisitChainVehicle;
    FVector VisitChainPrevious=FVector::ZeroVector,VisitChainWalkOrigin=FVector::ZeroVector;
    void TickCityAudit();
    void TickCurbWalkQA();
    FVector CurbWalkSeam=FVector::ZeroVector,CurbWalkEdge=FVector::ZeroVector,CurbWalkDir=FVector::ZeroVector;
    FVector CurbWalkRoad=FVector::ZeroVector,CurbWalkSide=FVector::ZeroVector;
    double CurbWalkStart=0.,CurbWalkPhaseAt=0.,CurbWalkMaxLateral=0.,CurbWalkAir=0.;
    int32 CurbWalkPhase=0,CurbWalkSupportSamples=0;
    bool bCurbWalkMapped=false;
    double CityAuditStarted=0.; bool bCityAuditDone=false,bCityAppendBefore=false,bCityAppendIssued=false,bCityAppendTransition=false; FVector2D CityAuditPoint;
    TArray<FVector2D> DrivingQARoute;
    TArray<double> DrivingQAFrameMs;
    bool bDrivingQAVehicleShot=false;
    bool bDrivingQAInit=false,bDrivingQAFinished=false;
    NRDriveRoute::Route DrivingCurvePath;
    NRDriveRoute::State DrivingCurveProgress;
    bool bDrivingCurve=false;
    int32 DrivingSpawnNoSupport=0,DrivingSpawnOverlap=0;
    int32 DrivingQAIndex=1,DrivingQABareFrames=0,DrivingQAVisualChanges=0,DrivingQALastVisual=INDEX_NONE;
    double DrivingQAStarted=0.,DrivingQAReportAt=0.,DrivingQAPeak=0.,DrivingQALastFrame=0.,DrivingQAPathMeters=0.,DrivingQARouteCm=0.;
    FVector DrivingQALastLocation=FVector::ZeroVector;
#endif
    FProcHandle PrefetchWorker; double PrefetchStarted=0,NextPrefetch=0; int32 PrefetchX=-1,PrefetchY=-1; bool bPrefetchReady=false,bPrefetchDriving=false,bPrefetchReadyDriving=false; double DriveTraceNext=0.;
    void PollLivePhoto(); FProcHandle LivePhotoWorker; FString LivePhotoFile; int32 LivePhotoX=-1,LivePhotoY=-1,LivePhotoCenterX=-1,LivePhotoCenterY=-1,LivePhotoGrid=4; double LivePhotoStarted=0,NextLivePhoto=0;
    // Small camera-local high-resolution overlay; no collision or shadow allocation.
    bool PollNearPhoto(bool bAllowUpload); void ClearNearPhoto(bool bWait=false);
    FProcHandle NearPhotoWorker; FString NearPhotoDir; double NearPhotoStarted=0,NextNearPhoto=0;
    FIntPoint NearPhotoRequested=FIntPoint(-1,-1),NearPhotoVisible=FIntPoint(-1,-1);
    int32 NearPhotoPendingSection=INDEX_NONE,NearPhotoVisibleSection=INDEX_NONE;
    FString NearPhotoCredit,NearPhotoId,PendingNearPhotoCredit,PendingNearPhotoId,ExpectedNearPhotoId,NearPhotoRejectedId,NearPhotoAttemptId; double NearPhotoCheckAt=0.;
    FIntPoint NearPhotoManifestCell=FIntPoint(-1,-1);bool bNearPhotoCacheJob=false;
    TWeakObjectPtr<UProceduralMeshComponent> NearPhotoMesh;
    TFuture<FNRDecodedGroundPhoto> NearPhotoRead; std::shared_ptr<std::atomic_bool> NearPhotoCancel;
    double GroundHeight(double North,double East,bool bVisual=false) const;
    double BaseGroundHeight(double North,double East) const;
    FVector2D TunnelGeoOrigin{},TunnelGeoEast{},TunnelGeoNorth{};
    bool bTunnelLocalGeo=false;
    TArray<NRTunnel::Rect> VerifiedTunnelCuts;
    struct FRiverRoadSupport {FVector2D Joint,End;double HalfWidth=0.;};
    TArray<FRiverRoadSupport> RiverRoadSupports;
    TArray<TWeakObjectPtr<UProceduralMeshComponent>> VerifiedTunnelMeshes;
    void ClearVerifiedTunnelMouths();
#if !UE_BUILD_SHIPPING
    void RunTunnelDriveQA();
    void RunRegisteredTunnelQA(const TSharedPtr<class FJsonObject>& Root);
#endif
    void LoadVerifiedTunnelMouths(const TSharedPtr<class FJsonObject>& Root);
    bool LoadTerrain(const TSharedPtr<class FJsonObject>& Root);
    bool StartEarthPreview(bool bExplicit=false,double Lat=0,double Lon=0);
    bool LoadRegion(UInstancedStaticMeshComponent* Roads,UInstancedStaticMeshComponent* Buildings,const FString& File,TSharedPtr<FJsonObject> Prepared=nullptr);
};
UCLASS()
class NIGHTRELAY_API ANRHUD : public AHUD {
    GENERATED_BODY()
public: virtual void DrawHUD() override;
    void UpdateRace(ANRGameMode* GM,APawn* Pawn,float D);
    void ToggleMap(); void ToggleEquipment(); void TogglePhone(){bPhoneOpen=!bPhoneOpen;} void ToggleTimeTrial(); void SetWaypoint(); void ToggleScenicView(); void TogglePointer(); void MapPress(); void MapRelease(); void SelectMapCenter(); void MapClick(); bool MapBar(float mx,float my,int32 width,int32 height); void MapWarp(bool Detail); void RotateMap(float North,float East); void ZoomMap(float Amount);
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    bool IsMapOpen() const {return bMapOpen;}
    bool IsPhoneOpen() const {return bPhoneOpen;}
    bool IsMenuOpen()const{return Menu.Open;}
    float LookSpeed()const{return Menu.Speed*.1f;}
    bool InvertLook()const{return Menu.Invert;}
    void GameMenu();
    void OpenRecord(bool HomePin=false);
    void SessionKey(FKey Key,bool Repeated=false);
    void ToggleInventory();
    bool IsEquipmentOpen() const {return bEquipmentOpen;}
    bool LoadoutKey(FKey Key,bool Repeat);
    bool PlaceKey(FKey Key,bool Repeat);
private:
    NRSession::FMenu Menu;
    void CloseSession();
    void DrawSession();
    void DrawWorldLife(ANRGameMode* GM,APawn* Pawn);
    void SessionHome(int32 Direction);
    void SessionRecord();
    void PinWorldPlace(FVector2D Geo,const FString& Label,bool ShowMap);
    void SessionSelect(int32 Direction=0);
    void SessionSources(ANRGameMode* GM,APawn* Pawn);
    void RefreshSessionLocation(ANRGameMode* GM,APawn* Pawn);
    FProcHandle RouteProc; FString RouteFile; double RouteStarted=0,RouteNext=0; FVector2D RouteOrigin=FVector2D::ZeroVector; TArray<FVector2D> RoutePoints; double RouteMeters=0; NRGameplay::Trial Race; TWeakObjectPtr<APawn> RacePawn; double RaceLast=0;
    void CancelRoute(); void PollRoute(ANRGameMode* GM,APawn* Pawn);
    void ClearRouteJob();
    void UseParkingPath(const ANRGameMode::FMappedParkingVisit& Selected);
    void UpdateRoadGuidance(ANRGameMode* GM, APawn* Pawn, const FVector2D& End);
    bool bDriveToEntry=false;
    bool bLastLegReady=false;
    double LastRouteProbe=0.,AwayFromRouteSince=0.;
    int32 ApproachCut=0;
    FNRDriveBook DriveBook;
    TArray<FNRMapStroke> MiniRoadCache; FVector MiniOrigin=FVector::ZeroVector; double MiniNext=0.;
    TArray<TArray<FVector2D>> MiniFootprints; FVector MiniFootprintOrigin=FVector::ZeroVector; double MiniFootprintNext=0.,MiniFootprintSpan=0.;
    TArray<uint8> MiniWater; FVector MiniWaterOrigin=FVector::ZeroVector; double MiniWaterNext=0.,MiniWaterHeading=0.,MiniWaterSpan=0.;
    bool bGlobeRoads=true,bGlobeLabels=true,bGlobeTransit=true;
    TArray<FNRMapStroke> GlobeRoadCache; double GlobeRoadRadius=0.; FVector GlobeRoadOrigin=FVector::ZeroVector; double GlobeRoadNext=0;
    bool bDetour=false,bScenicView=false; FVector2D OriginalWaypoint=FVector2D::ZeroVector;
    FString WaypointLabel,OriginalWaypointLabel;
    bool bOriginalStore=false;
    void FinishJourneyLeg();
    bool SetExploreWaypoint(bool Detour); bool ResumeExploreWaypoint(); const ANRGameMode::FMapName* FindVisitSpot() const; bool StartVisitSpot();
    FString NearestMapLabel(FVector2D Geo) const;
    const ANRGameMode::FMappedParkingVisit* FindParkingVisit() const;
    ANRGameMode::FMappedParkingVisit ActiveParkingVisit;
    FNRShopJourney Arrival;
    FNRBayGuide BayGuide;
    void DrawBayGuide();
    const ANRGameMode::FMappedParkingVisit* ShopParking(const NRPlaces::FSpot& Store)const;
    void BeginShopGuide(const NRPlaces::FSpot& Store,bool UseLot);
    void SetWalkLeg(FNRShopJourney::ELeg Leg);
    bool GuideShopWalk(ANRGameMode* GM,APawn* Pawn);
    bool ToggleWalkGoal();
    bool MapFootChoice()const;
    TWeakObjectPtr<APawn> MappedParkedVehicle,ApproachVehicle;
    bool bParkingArrived=false,bParkingExit=false,bParkingPinOnly=false,bParkingFootOrigin=false,bParkingWalkConfirmed=false;
    FVector ParkingFootOrigin=FVector::ZeroVector;
    bool BeginParkingExit();
    void TickParkingVisit(ANRGameMode* GM,APawn* Pawn);
#if !UE_BUILD_SHIPPING
public:
    void ParkingDriveQA(ANRGameMode* GM,APawn* Pawn);
    bool BeginVisitChainQA(const ANRGameMode::FMappedParkingVisit& Visit,FVector2D Main);
    bool VisitChainArrived() const {return bParkingArrived;}
    bool VisitChainExitActive() const {return bParkingExit;}
    bool VisitChainResumeQA();
    bool VisitChainRestored() const {return ActiveParkingVisit.Path.IsEmpty()&&!bDetour&&bHasWaypoint;}
private:
    bool bParkingQAFinal=false;
#endif
    void CheckDiscoveryQA(ANRGameMode* GM,APawn* Pawn);
    bool bDiscoveryQADone=false;
    bool bEquipmentOpen=false,bPhoneOpen=false,bHasWaypoint=false; FVector2D Waypoint=FVector2D::ZeroVector;
    bool bMapOpen=false,bHasMapTarget=false,bMapRemember=false,bMapUserPin=false,bMapWaitingForFix=false;
    double MapFixDeadline=0.;
    FVector2D LastMapOrigin=FVector2D::ZeroVector; double ViewLat=35.6595,ViewLon=139.7005,TargetLat=35.6595,TargetLon=139.7005;
    double Zoom=14.,DesiredZoom=14.; double AtlasNext=0.,AtlasStarted=0.,AtlasRetry=0.; FString LastAtlas; FProcHandle AtlasProc;
    struct FAtlasStream;
    TSharedPtr<FAtlasStream> AtlasStream;
    void StopAtlas();
    void DrawAtlasLayers(float W,float H,float CX,float CY,double R);
    UPROPERTY() TObjectPtr<UTexture2D> EarthTexture;
    UPROPERTY() TMap<FString,TObjectPtr<UTexture2D>> AtlasTextures;
    double MiniSpan=0,StatusUntil=0;
    FString PreviousStatus;
    bool bGearPrevCursor=false;
    bool bInventoryPanel=false;
    int32 LoadoutFocus=0,BagSheet=0;
    double GearNoticeUntil=0.;
    FString GearNotice;
    FVector2D LoadoutPointer=FVector2D(-1.,-1.);
    void DrawSourceNotes(ANRGameMode* GM,APawn* Pawn);
    void DrawLoadout(class ANRCharacter* character);
    void ChooseSector(int32 slot);
    void DrawGlobe(); void DrawMiniMap(); void UpdateAtlas();
    void CenterOnMapPlayer();
    NRPlaces::FDirectory Places;
    void OpenPlaces(bool Open);
    void PopulatePlaces(bool Reset);
    void DrawPlaces();
    bool ChoosePlace(int32 Row);
    bool PlaceClick(double X,double Y);
    void StorePlace();
    void FrameJourney();
    void EndGuidance();
    NRPlaces::FSpot CurrentSpot()const;
    void PinPlace(const NRPlaces::FSpot& Place,bool Focus);
    void DrawSavedPins(float CX,float CY,double R);
    void LoadPlaces();
    void PointerInput(); bool ScreenGeo(FVector2D Screen,FVector2D& Geo) const; void AnchorScreen(FVector2D Screen,const FVector2D& Geo);
    bool bDragging=false,bDragged=false,bTouchDown=false,bPinch=false,bZoomAnchor=false;
    FVector2D PressScreen,DragGeo,ZoomScreen,ZoomGeo,TouchStart; double PinchDistance=0;
    TMap<FString,double> AtlasBirth; TMap<FString,FString> AtlasCredits,AtlasSharedVersions;
};
