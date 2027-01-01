import assert from 'node:assert/strict';
import fs from 'node:fs';
const read=name=>fs.readFileSync(new URL('../Source/NightRelay/'+name,import.meta.url),'utf8');
const gm=read('NRGameMode.cpp'), character=read('NRCharacter.cpp');
assert.doesNotMatch(gm,/\?\s*PC->GetPawn\(\)\s*:\s*nullptr/);
assert.equal((gm.match(/PC \? static_cast<APawn\*>\(PC->GetPawn\(\)\) : nullptr/g)||[]).length,9);
assert.equal((gm.match(/APawn\* (?:Pawn|P)=PC \? static_cast<APawn\*>/g)||[]).length,5);
const vegetation=gm.slice(gm.indexOf('void ANRGameMode::AddVegetation('),gm.indexOf('\nnamespace {',gm.indexOf('void ANRGameMode::AddVegetation(')));
assert.ok(vegetation.length>0);
assert.doesNotMatch(vegetation,/\bOwner\b/);
assert.match(vegetation,/VegetationActors\.Add\(Section,VegetationOwner\)/);
assert.doesNotMatch(character,/FObjectFinder<UStaticMesh>\s+Mesh\b/);
assert.match(character,/Body->SetStaticMesh\(BodyMeshAsset\.Object\)/);
assert.doesNotMatch(gm,/Glass->AddInstances|AddVegetation\(Section\);/);
assert.match(gm,/Data\.Section\(Mesh,0,bNear&&!bRepair\)/);
assert.match(gm,/Data\.Section\(Mesh,1,true\);Mesh->SetMeshSectionVisible\(1,false\)/);
assert.match(gm,/RuleVersion==1\)return false/);
assert.match(gm,/if\(bEarthPreview\)\{ClearWorldContext\(\);if\(EarthBuildings\)EarthBuildings->Destroy\(\)/);
console.log('UE compiler regression guards PASS (source checks, not UE compilation)');

assert.match(gm,/NRReality::Select\(Lat,Lon\)/);
assert.match(gm,/NRReality::GroundCandidate/);
assert.match(gm,/NRReality::NeighborCandidate/);
assert.match(gm,/SetActorHiddenInGame\(true\);EarthTerrain->SetActorEnableCollision\(false\)/);
assert.match(gm,/RestoreReferenceTerrain\(\);bObservedFallback=true/);
assert.match(gm,/if\(bObservedGroundReady&&!bGroundHeld&&C->GetCharacterMovement\(\)->IsMovingOnGround\(\)\)/);
assert.match(gm,/QueueObjects\(Root\);/);
assert.match(gm,/Provenance!=TEXT\("overture:height"\)/);
assert.match(gm,/PhotoRoofs/);
assert.match(gm,/GuardObservedGround\(\)/);
console.log('PASS observed source selection / fallback wiring (source checks)');

// C4458: local Owner shadows AActor::Owner in member bodies. Free helpers are unaffected.
const memberBodies=gm.slice(gm.indexOf('ANRGameMode::ANRGameMode'));
assert.ok(memberBodies.length>0);
assert.doesNotMatch(memberBodies,/\b(?:auto|AActor)\s*\*\s*Owner\s*=/);
assert.match(gm,/PreparedActor=PreparedGround->GetOwner\(\)/);
assert.match(gm,/RetainedActor=RetainedGround->GetOwner\(\)/);
console.log('PASS C4458 Owner shadow regression');

// 0.3.32: outfit asset must not shadow ACharacter::Mesh (MSVC C4458).
const outfit=character.slice(character.indexOf('void ANRCharacter::ApplyOutfit('),character.indexOf('NRAction::Snapshot ANRCharacter::Snapshot'));
assert.ok(outfit.length>0);
assert.doesNotMatch(outfit,/\b(?:auto|USkeletalMesh)\s*\*\s*Mesh\s*=/);
assert.match(outfit,/auto\* SelectedOutfitAsset=Asset\.IsEmpty\(\)\?nullptr:LoadObject<USkeletalMesh>/);
assert.match(outfit,/SelectedOutfitAsset->GetSkeleton\(\)==BaseCharacterMesh->GetSkeleton\(\)/);
assert.match(outfit,/SetSkeletalMeshAsset\(SelectedOutfitAsset\)/);
const transit=read('NRTransitScene.h');
assert.doesNotMatch(transit,/Segment==0\?Door-65:Length\*\.5;MeshPart\(A,Cube,FVector\(\(L\+R\)/);
assert.match(transit,/SegmentRight=Segment==0\?Door-65:Length\*\.5/);
assert.match(transit,/FVector\(\(L\+SegmentRight\)\*\.5,Y,112\)/);
console.log('PASS 0.3.32 outfit shadow and transit parameter shadow source guards');
// 0.3.37: the SkyAtmosphere actor lives in the component header (Epic API).
assert.doesNotMatch(gm,/#include\s+"Engine\/SkyAtmosphere.h"/);
assert.match(gm,/#include "Components\/SkyAtmosphereComponent.h"/);
assert.match(gm,/SpawnActor<ASkyAtmosphere>\(\)/);
const photoWorker=gm.slice(gm.indexOf('FNRDecodedGroundPhoto DecodeGroundPhoto'),gm.indexOf('void ANRGameMode::ApplyPhoto'));
assert.match(photoWorker,/GetRaw\(ERGBFormat::BGRA,8,Result.Pixels\)/);
assert.doesNotMatch(photoWorker,/CreateTransient|UpdateResource/);
const photoUpdate=gm.slice(gm.indexOf('void ANRGameMode::UpdatePhotos'),gm.indexOf('bool ANRGameMode::StartPreferredWorld'));
assert.match(photoUpdate,/P.Revision==PendingPhoto.Revision/);
assert.match(photoUpdate,/Current->Get\(\)==PendingPhotoMesh.Get\(\)/);
assert.match(photoUpdate,/Async\(EAsyncExecution::ThreadPool,\[File,Grid,bDetail,Mod,Cancel,TileTemporalDigest\]/);
assert.doesNotMatch(photoUpdate,/LoadFileToArray|GetRaw\(/);
console.log('PASS sky header and async imagery source guards (not UE compilation)');
// 0.3.38: reuse resident material on mesh replacement, retain stale-result guard, cancel obsolete atlas reads.
const gmHeader=read('NRGameMode.h');
assert.match(gmHeader,/UPROPERTY\(\) TMap<int32,TObjectPtr<UMaterialInstanceDynamic>> ResidentPhotoMaterials/);
const terrain=gm.slice(gm.indexOf('bool ANRGameMode::AddTerrainTile'),gm.indexOf('void ANRGameMode::AddVegetation'));
assert.match(terrain,/Mesh->SetMaterial\(0,Resident->Get\(\)\)/);
assert.match(terrain,/if\(bPendingPromotion\)PendingPhotoMesh=Mesh/);
assert.doesNotMatch(terrain,/P\.Attempted=false/);
const clear=gm.slice(gm.indexOf('void ANRGameMode::ClearRegion'),gm.indexOf('FVector2D ANRGameMode::GeographicPosition'));
assert.match(clear,/ResidentPhotoMaterials.Empty\(\);if\(PhotoCancel\)PhotoCancel->store\(true\);PendingPhotoMesh.Reset\(\)/);
assert.match(gm,/if\(Cancel.load\(\)\)return \{\};FString File=/);
assert.match(gm,/if\(PhotoCancel&&PendingPhotoMesh.IsValid\(\)&&PendingPhoto.Section==P.Section\)PhotoCancel->store\(true\)/);
assert.match(gm,/UpdatePhotos\(\);if\(!bUploadFrame\)/);
assert.match(read("NRRoadRuntime.inl"),/if\(!NRStreamBudget::BatchFits\(SurfaceBatch.Count\(\)\+DeckBatch.Count\(\),MeshBudget\)\)\{--Tile.RoadCursor;break;\}/);
console.log('PASS residency, LOD handoff, cancellation, frame scheduling and road cursor source guards');
// 0.3.39: runtime light getter (not an editor-only getter) and unique bathymetry locals.
assert.doesNotMatch(gm,/Sun->GetComponent\(/);
assert.match(gm,/ULightComponent\* SunLight=Sun->GetLightComponent\(\)/);
assert.match(gm,/Cast<UDirectionalLightComponent>\(SunLight\)/);
assert.match(gm,/Directional->SetAtmosphereSunLight\(true\)/);
const water=gm.slice(gm.indexOf('void ANRGameMode::UpdateWaterVisual()'),gm.indexOf('void ANRGameMode::PollWater()'));
assert.ok(water.length>0);
assert.match(water,/double Schema=0,TileJsonX=0,TileJsonY=0/);
assert.match(water,/TileJsonX!=TX\|\|TileJsonY!=TY/);
assert.match(water,/for\(int32 BedRow=0;BedRow<N;\+\+BedRow\)for\(int32 BedCol=0;BedCol<N;\+\+BedCol\)/);
assert.match(water,/InOcean\(\(BedCol\+DX\)\/N,\(BedRow\+DY\)\/N\)/);
assert.match(water,/const double U=\(BedCol\+DX\)\/N,V=\(BedRow\+DY\)\/N/);
assert.doesNotMatch(water,/for\(int32 [XY]=0;/);
console.log('PASS runtime sunlight getter and bathymetry variable shadow source guards');

// 0.3.40: keep lifecycle and priority gates on the real UE entry points.
assert.match(gm,/void ANRGameMode::ClearRegion\(\)\{ClearCompositeWorld\(\);[^\n]*StopPrefetch\(\)/);
assert.match(gm,/EndPlay\(const EEndPlayReason::Type Reason\)\{StopPrefetch\(\)/);
assert.match(gm,/StopPrefetch\(\);\s*FString Id=FGuid::NewGuid\(\).ToString\(EGuidFormats::Digits\);Candidate=/);
assert.match(gm,/PollPrefetch\(\);PollLivePhoto\(\)/);
assert.match(gm,/IsMapBusy\(\)\|\|PrefetchWorker.IsValid\(\)\|\|Now<NextLivePhoto/);
assert.match(gm,/if\(!Near&&\(!bAllowFar\|\|\(Initial&&TileWidth>3\)\)\)continue/);
const tm=gm.slice(gm.indexOf('bool ANRGameMode::AddTerrainTile'),gm.indexOf('void ANRGameMode::StreamTerrain'));
assert.match(tm,/NRTerrainGrid::Triangles/);assert.doesNotMatch(tm,/Skirt|5000\./);
assert.match(gm,/NRComposite::BuildVisual\(Height,Mode,Confirmed/);
assert.match(gm,/NRComposite::RegisteredSingle\(SurveyDatumOK,Ground,MinH,MaxH,Used,Views\)/);
assert.doesNotMatch(gm,/TryGetArrayField\(TEXT\("finishTones"\)/);
assert.match(gm,/if\(!bUploadFrame\)UpdateWaterVisual\(\)/);
console.log('PASS prefetch lifecycle and upload-frame priority guards (source checks)');

// 0.3.43: Google official visual-only scene uses native Cesium; no road sampling or local export.
const google=gm.slice(gm.indexOf('bool ANRGameMode::StartGoogleVisual()'),gm.indexOf('bool ANRGameMode::StartPreferredWorld'));
assert.match(google,/NIGHTRELAY_GOOGLE_VISUAL/);assert.match(google,/NIGHTRELAY_GOOGLE_ION_TOKEN/);assert.match(google,/SetIonAssetID\(2275207\)/);assert.match(google,/SetIonAccessToken\(AccessToken\)/);assert.match(google,/ETilesetSource::FromCesiumIon/);assert.match(gm,/Actor->ShowCreditsOnScreen=true/);assert.match(google,/SetCreatePhysicsMeshes\(false\)/);assert.match(google,/SetActorEnableCollision\(false\)/);assert.match(google,/ADefaultPawn::StaticClass/);assert.match(google,/ApplyMeasuredBudget\(GoogleTiles,NRMeasuredStream::Role::VisualOnly\)/);assert.doesNotMatch(google,/SampleHeight|RequestRegion|SaveArrayToFile|TEXT\("[^"]*%s/);assert.match(gm,/Super::Tick\(D\);if\(!bRuntimeTickLogged\).*?if\(bGoogleVisual\)return;/);assert.match(gmHeader,/GroundGameplayReady\(\) const \{return !bGoogleVisual/);
console.log('PASS official Google visual mode isolation and credits (source checks, not live API/UE)');
// 0.3.44: actual high-LOD child placement and lifetime guard (not an engine compile).
const near=gm.slice(gm.indexOf('bool ANRGameMode::PollNearPhoto'),gm.indexOf('// Official Cesium ion Google imagery'));
assert.match(near,/Target==NearPhotoRequested&&Patch.section==NearPhotoPendingSection/);
assert.match(near,/Overlay->SetCollisionEnabled\(ECollisionEnabled::NoCollision\);Overlay->SetCastShadow\(false\);Data.Section\(Overlay,0,false\)/);
assert.match(near,/NRNearPhoto::MosaicOffset\(Child,Row\)/);assert.match(near,/if\(!bCurrent\)return false/);
assert.match(gm,/ClearNearPhoto\(true\)/);assert.match(gm,/ClearRegion\(\)\{ClearCompositeWorld\(\);[^\n]*StopPrefetch\(\);ClearNearPhoto\(\)/);
assert.match(gm,/Photo.DisplayedGrid=Photo.Detail\?Photo.DetailGrid:1;Photo.DisplayedPixels=Texture->GetSizeX\(\)/);
assert.match(gm,/GroundPhotoStatus\(Pawn->GetActorLocation\(\)\)/);assert.match(gm,/bUploadFrame=bBaseUpload\|\|bNearUpload/);
console.log('PASS camera-local child overlay, stale result guard, no new collision/shadow, actual displayed resolution (source checks)');

assert.match(gm,/bEarthPreview=bGoogleVisual\|\|StartPreferredWorld\(\)/);
assert.match(gm,/REALTIME COMPOSITE \| regional ground \(no Cesium required\)/);
assert.match(gm,/seamlessphoto\/\{z\}\/\{x\}\/\{y\}/);
assert.match(gm,/FeatureTiles->SetCreatePhysicsMeshes\(false\);FeatureTiles->SetActorEnableCollision\(false\)/);
assert.match(gm,/FullScene=bOverrideFullScene&&bAllowFullScene/);
console.log('PASS measured startup, XYZ orientation, texture feature layers, bounded photomesh (source checks)');

assert.match(gm,/NRReality::NearbyLanding\(CandidateIndex\)/);
assert.match(gm,/RefHit.GetActor\(\)==EarthTerrain.Get\(\)/);
assert.match(gm,/bool Valid=bRefReady/);
assert.match(gm,/if\(Elapsed<40\)return/);
console.log('PASS nearby measured landing / independent reference trace / bounded fallback (source checks)');

// 0.3.56: compile the Cesium-enabled paths without Windows name rewriting or global Tiles shadow.
assert.doesNotMatch(gm,/auto\* Tiles=GetWorld\(\)->SpawnActor<ACesium3DTileset>/);
assert.doesNotMatch(gm,/UTF8_TO_TCHAR\([^;\n]*\?/);
assert.match(gm,/previous observed LOD collision available"\);return true;/);
assert.match(gm,/#include "NRWindowsMacroFence.h"\s*namespace/);
assert.match(read('NRLoadedMesh.h'),/#include "NRWindowsMacroFence.h"\s*#define NR_HAS_LOADED_MESH 1/);
assert.match(gm,/PollEarthLanding\(\);PollObservedFeatures\(\);/);
assert.match(gm,/CanStartFeature\(bObservedGroundReady,bEarthLanding,bGroundHeld,NextObservedFeature,Count\)/);
assert.match(gm,/ObservedLayers.Empty\(\);NextObservedFeature=-1/);
assert.match(gm,/ApplyMeasuredBudget\(PrimaryTiles,NRMeasuredStream::Role::Primary\)/);
assert.match(gm,/Actor->MaximumCachedBytes=B.bytes/);
console.log('PASS Cesium compile guards and streamed feature priority wiring (source checks)');
assert.match(gm,/bAllowObservedPreview=true;\s*if\(StartEarthPreview\(\)\)/);
assert.match(gm,/ContextScheduler.Select\(Here,Ahead,Now\)/);
assert.match(gm,/EnrichContextSerial!=ContextSerial\|\|ContextJob.tile!=ContextTile/);
assert.match(gm,/ContextScheduler.Finish\(ContextJob,Valid,Now\)/);
assert.match(gm,/Terrain->GetUrl\(\)!=DesiredTerrain/);
assert.match(gm,/MeasuredPressure.Update\(ContextFrameMs\)/);
assert.match(gm,/PollPreparedGround\(\);GuardObservedGround\(\);\}if\(FMath::IsFinite\(D\)/);
assert.match(gm,/WorldContext::DistanceMeters/);
assert.match(gm,/if\(Race.finished\)GM->AwardTrial\(\)/);
assert.match(read('NRVehicleController.cpp'),/BindAction\("FacilityUse",IE_Pressed/);
assert.match(read('NRTrafficRuntime.h'),/if\(bAllowMass\)Clear\(\);else NextSpawn=0/);
console.log('PASS globe runtime, context generation, feature pressure, gameplay readiness and fictional service wiring (source checks)');

// Composite volumes are runtime-only and must not duplicate the primary measured scene.
assert.match(gm,/Pawn&&\(bEarthPreview\?bObservedGroundReady&&!bEarthLanding&&!bObservedFullScene:HasTerrain\(\)\)/);
assert.match(gm,/if\(!bUploadFrame\)PollCompositeWorld\(\)/);
assert.match(gm,/CompositeEpoch!=CompositeJobEpoch/);
assert.match(gm,/NRComposite::ImageUV/);
assert.match(gm,/!IsGround\(H\)/);
assert.match(gm,/Roof.Section\(Mesh,S,false\)/);
assert.match(gm,/Plain.Section\(Mesh,S,false\)/);
assert.match(gm,/add\(GM->CompositeAttribution\(\)\)/);
console.log('PASS runtime composite guard, visual-only geometry, UV/foundation and credits wiring (source checks)');

assert.match(gm,/RoofVertices\.Num\(\)%3/);assert.match(gm,/WallProfiles\.IsValidIndex/);assert.match(gm,/FacadePhoto\.Section\(Mesh,S,false\)/);assert.match(gm,/SurveyGround\.Section\(Mesh,S,false\)/);assert.match(gm,/BuildPending\(\);return/);assert.match(gm,/NRRoadPatch::Fillable/);assert.match(gm,/C\.CenterSurface!=C\.Surface/);console.log('PASS reconstructed roof / registered facade and surface / overlapping worker / additive depression source wiring');

// 0.3.61: preserve facility transactions without shadowing AActor::Role.
assert.match(character,/NRFacility::Role ServiceRole,double Now,double Distance/);
assert.match(read('NRCharacter.h'),/NRFacility::Role ServiceRole,double Now,double Distance/);
assert.match(character,/Wallet\.Trade\(ServiceRole,Inventory,Now,Distance,/);
assert.match(gm,/const auto ServiceRole=Best->Role/);
assert.match(gm,/UseVirtualService\(ContextWallet,ServiceRole,/);
assert.doesNotMatch(character,/NRFacility::Role Role\b/);
assert.doesNotMatch(gm,/const auto Role=Best->Role/);
assert.match(read('NRLoadedMesh.h'),/for\(int32 Channel=0;Channel<3;\+\+Channel\)UVSnapshot->RGB\[I\*3\+Channel\]=static_cast<uint8>\(Asset->pixelData\[I\*Asset->channels\+Channel\]\)/);
console.log('PASS 0.3.61 facility role and RGB channel shadow regression guards');

// 0.3.62: all four tileset paths must assign the genuine credit BP before construction.
const creditBootstrap=gm.slice(gm.indexOf('ACesiumCreditSystem* EnsureMeasuredCredits'),gm.indexOf('FString WorldDir'));
assert.match(creditBootstrap,/LoadClass<ACesiumCreditSystem>.*CesiumCreditSystemBP_C/);
assert.match(creditBootstrap,/Params.OverrideLevel=World->PersistentLevel/);
assert.match(creditBootstrap,/Credits->Tags.AddUnique\(CreditTag\)/);
assert.match(creditBootstrap,/if\(!IsValid\(Credits\)\)return nullptr/);
assert.match(creditBootstrap,/SpawnActorDeferred<ACesium3DTileset>/);
assert.match(creditBootstrap,/Actor->SetCreditSystem\(TSoftObjectPtr<ACesiumCreditSystem>\(Credits\)\)/);
assert.match(creditBootstrap,/Actor->SetGeoreference\(TSoftObjectPtr<ACesiumGeoreference>\(Geo\)\)/);
assert.match(creditBootstrap,/Actor->FinishSpawning/);
assert.doesNotMatch(gm,/SpawnActor<ACesium3DTileset>/);
for(const name of ['GoogleTiles','TerrainTiles','PrimaryTiles','FeatureTiles']){
 assert.match(gm,new RegExp('auto\\* '+name+'=BeginMeasuredTiles\\('));
 assert.match(gm,new RegExp('FinishMeasuredTiles\\('+name+'\\)'));
}
assert.match(gm,/NightRelay runtime first tick/);
console.log('PASS explicit credit Blueprint, all four deferred tileset paths and first runtime tick marker (source checks)');

// 0.3.63: ordinary world is independent of the Cesium actor lifecycle.
const regionalStart=gm.slice(gm.indexOf('bool ANRGameMode::StartPreferredWorld'),gm.indexOf('void ANRGameMode::ReadObservedOverride'));
assert.match(regionalStart,/ordinary start: no remote Cesium tiles/);
assert.match(gm,/national PLATEAU aggregate disabled/);
assert.ok(gm.includes('(Warp||!HasTerrain())?TEXT("fast"):TEXT("auto")'));
assert.match(gm,/EnrichRegionEpoch!=RegionEpoch/);
assert.ok(gm.includes('RegionalBuildingKey(XY,Height,Provenance)'));
assert.ok(gm.includes('NRComposite::RegionalXY(Cell,X,Y'));
assert.ok(gm.includes('Mesh->SetMeshSectionVisible(0,false);Mesh->SetMeshSectionVisible(1,false)'));
assert.ok(!gm.includes('AddObservationHint'));
assert.ok(gm.includes('Batch.Value.Section(Mesh,S,false)'));
assert.ok(gm.includes('NRComposite::FacadeHeightAligned(SurveyDatumOK'));
assert.ok(gm.includes('if(!SurveyDatumOK)continue'));
assert.ok(gm.includes('Road->SetVisibility(false)'));
assert.ok(gm.includes('CompositeBuildAt=Now+(ContextFrameMs>40.?.15:0.)'));
console.log('PASS 0.3.63 generic compositor, source match, reversible visuals, epoch, datum and bounded low-FPS progress (source checks)');

for(const required of [
 '#include "NRSceneDetail.inl"', 'if(!Mapped){','++Patch.RecoveryOmittedWalls;',
 'if(UseRPCRoof||ObservedRoofGeometry||(Recovery&&!RecoveredWallsOnly))', 'AppearanceFor(Registered,RPC)',
 'TryGetArrayField(TEXT("canopy"),Trees)', 'Trees->Num()<=192',
 'P.CanopyCursor<P.CanopyRows.Num()', 'Q<8&&Patch.CanopyCursor<Patch.CanopyRows.Num()',
 'NRSceneDetail::Crown(Plain,Anchor',
 'It.Value().CanopyCursor>=It.Value().CanopyRows.Num()'
]) assert.ok(gm.includes(required),required);
console.log('PASS 0.3.68 registered image priority, separate visual-only materials, bounded canopy queue (source checks)');

for(const required of [
 'TryGetObjectField(TEXT("rpcRoof"),RoofRPC)','bool UseRPCRoof=!RecoveredWallsOnly&&!RelativePhotoRoof&&MaxH-MinH<=2.5',
 '!Mapped&&RPCWalls&&RPCWalls->Num()==Bases.Num()',
 'TryGetBoolField(TEXT("rpcAtlas"),HasRPC)', 'TEXT("rpc-faces.png")',
 'RPCData[Band].Section(Mesh,S,false)', 'RPCPanelOffset(Panel,T,H)',
 'TEXT("RPCSurfaceRoughness")'
]) assert.ok(gm.includes(required),required);
console.log('PASS 0.3.69 separate wall/roof assignment, registered photo precedence, bounded relief and visual-only rendering (source checks)');

for(const pattern of ['TryGetArrayField(TEXT("depthGrid"),DepthNodes)',
 'RPCDepthValid(Grid)','RPCGridOffset(Grid,T,H)','NRSceneDetail::RPCDepthCols',
 'RPCData[Band].Section(Mesh,S,false)','!Mapped&&RPCWalls'])
 assert.ok(gm.includes(pattern),pattern);
console.log('PASS 0.3.72 validated local wall depth grid drives non-colliding UE wall geometry; photo priority unchanged (source checks)');

for(const pattern of ['TryGetArrayField(TEXT("street"),Street)', 'Patch.StreetCursor<Patch.StreetRows.Num()',
 'rpc-raised-silhouette','RpcSilhouettePoint','RpcSilhouetteTriangle(Plain,',
 'StreetOK)P.StreetRows=*Street','FVector::DistSquared(First,Last)>2900.*2900.']) assert.ok(gm.includes(pattern),pattern);
console.log('PASS 0.3.73 observed raised silhouette bounds, terrain anchor and visual compositor routing (source checks)');

for(const part of [
 'CompositeInputStamp(K)','if(Refresh.discardVisible&&Existing)','CompositeRetry.Remove(K);','if(Refresh.abort)++CompositeEpoch;',
 'TryGetObjectField(TEXT("rpcInput"),RPCInput)','TryGetStringField(TEXT("rpcCredit"),RPCCredit)',
 'NightRelay photo input patch','RPCWallDrawn+=NewRPCWalls'
])assert.ok(gm.includes(part),part);
console.log('PASS local photo invalidation hooks, and explicit pipeline states (source checks)');

assert.match(gm,/ReadSharedPhoto\(Target\)\.Id!=PendingNearPhotoId/);
assert.match(gm,/R->PhotoId==NearPhotoId/);
assert.match(gm,/AtlasSharedVersions\.Find\(Key\)/);
assert.match(gm,/Scene preview \| height sources pending/);
console.log('PASS shared photo identity and source-height phase diagnostics in native ground/map/roof upload paths');

// .83 JPEG hashes are checked before offline reuse; photo-only publication
// cannot increment the worker epoch. A stale decoded result is still rejected.
const input=gm.slice(gm.indexOf('FString ANRGameMode::CompositeInputStamp('),gm.indexOf('void ANRGameMode::PollCompositeWorld('));
assert.doesNotMatch(input,/SharedPhotoPath/);
assert.match(gm,/NRNearPhoto::OnCompositeChange/);
assert.match(gm,/bCurrentRoofPhotoProof=ReadSharedPhoto\(CompositeJob\)\.Id==PhotoId/);
const rejectedOldOrtho=gm.slice(gm.indexOf('if(HasCanonicalImage&&!P.bCurrentRoofPhotoProof)'),
 gm.indexOf('if(P.bVerifiedRoofTint||P.bCurrentRoofPhotoProof)'));
assert.match(rejectedOldOrtho,/R\.Photo=FNRDecodedGroundPhoto\(\)/);
assert.doesNotMatch(rejectedOldOrtho,/ReleaseCompositePatch|CompositePatches\.Remove/,
 'reject only stale ground pixels; registered photographic or surveyed geometry is independent');
assert.match(gm,/RoofImageUV\(Cell,Grid,X,Y,Registration\)/);
assert.match(gm,/Mesh->SetCastShadow\(Shadow\)/);
assert.match(gm,/DisplayEvidence\(Pawn->GetActorLocation\(\)\)/);
assert.match(gm,/PhotoColorSupport/);
console.log('PASS live roof UV, contact shadows, daylight colour and stale result gates (source checks, not UE compilation)');

// Validated photo-capture metadata reaches the distinct native mesh; rendered
// counts come from committed sections, not a ready flag or source estimate.
assert.match(gm,/TryGetObjectField\(TEXT\("photogrammetry"\),PhotoMesh\)/);
assert.match(gm,/TEXT\("photogrammetry-v2"\),CaptureKey,TEXT\("receipt.json"\)/);
assert.match(gm,/NRPhotogrammetry::Accept\(Metric/);
assert.match(gm,/BuildPhotogrammetryBatch\(Target,P,Pawn\)/);
assert.ok(gm.includes('PhotogrammetryDrawn+=Data.I.Num()/3'));
assert.match(gm,/Patch.PhotogrammetryMesh->GetOwner\(\)->Destroy\(\)/);
assert.match(gm,/NRPhotogrammetry::Align\(/);
console.log('PASS photogrammetry receipt, native bounded color mesh and separate no-collision lifecycle guards (source checks)');

// Photographic material binds a fixed, independently verified PNG, keeps the
// previous color layer, and only paints unambiguous existing wall surfaces.
assert.match(gm,/NRSHA256::/);
assert.match(gm,/TEXT\("PhotoMaskWeight"\),1\./);
assert.ok(gm.includes('if(T.FacadeOverlay)++Patch.PhotogrammetryFacade'));
assert.match(gm,/!Cached&&!Regional&&!NAIP&&!OpenAerialEnabled/);
console.log('PASS observed PNG/alpha, same-wall overlay and independent public orthophoto routing (source checks)');

const photoFirst=gm.slice(gm.indexOf('void ANRGameMode::BuildCompositeBatch'),gm.indexOf('void ANRGameMode::PollCompositeWorld'));
assert.match(photoFirst,/if\(!Mapped\)\{[\s\S]+?\+\+Patch\.RecoveryOmittedWalls;[\s\S]+?continue;/);
assert.match(photoFirst,/if\(UseRPCRoof\|\|ObservedRoofGeometry\|\|\(Recovery&&!RecoveredWallsOnly\)\)/);
assert.match(gm,/NRObservation::PrioritizePhotogrammetry\(PhotoPending/);
assert.match(gm,/TryGetArrayField\(TEXT\("footprintHints"\),Footprints\)/);
assert.doesNotMatch(gm,/Hints\.Section\(Mesh,S,false\)/);
assert.doesNotMatch(photoFirst,/AddFacadeRelief|FinishData\.Section/);
assert.match(photoFirst,/NRRecovery::Eligible\(/);
assert.match(photoFirst,/const bool EstimateOnly=Optical\|\|FloorEstimate\|\|Recovery/);
console.log('PASS photo-first native render guards: evidence-gated recovery only, no collision on plain footprint hints (source checks)');

// The region-worker FString Candidate is a member. MSVC C4458 treats a
// photo-wall local of the same name as an error when compiling this method.
const photoBatch=gm.slice(gm.indexOf('void ANRGameMode::BuildPhotogrammetryBatch('),
                          gm.indexOf('void ANRGameMode::BuildCompositeBatch('));
assert.ok(photoBatch.length>0);
assert.match(memberBodies,/StopPrefetch\(\);\s*FString Id=FGuid::NewGuid\(\)\.ToString\(EGuidFormats::Digits\);Candidate=/);
assert.match(gmHeader,/FProcHandle Worker; FString Candidate,/);
assert.doesNotMatch(photoBatch,/\bCandidate\b/);
assert.match(photoBatch,/NRPhotogrammetry::Facade AlignedFacade;/);
assert.match(photoBatch,/AlignedFacade=Test;\+\+Count/);
assert.match(photoBatch,/AlignedFacade\.vertices\[I\]/);
assert.match(photoBatch,/AlignedFacade\.outward\.x/);
console.log('PASS 0.3.87 C4458 region-work member / photo-wall local regression (source checks, not UE compilation)');

// Temporal ground texture stays coarse, cannot replace active detailed imagery,
// and both rendering routes bind only the published JPEG hash.
assert.match(gm,/P\.TemporalGroundHash=TileTemporalHash/);
assert.match(gm,/!P\.Detail&&Coarse&&FPaths::FileExists/);
assert.match(gm,/ReadTemporalGroundAtlas\(RegionFolder,K,Digest,TemporalCredit\)/);
assert.match(gm,/ExpectedTemporalHash\.IsEmpty\(\).*?NRSHA256::Matches/);
assert.match(gm,/temporal-georeferenced-ground-only-v1/);
console.log('PASS temporal photo rendering at matching XYZ, hash validation and no downgrade of detailed imagery (source checks)');

// 0.3.101: catch the .100 Win64 errors in the included engines' member bodies.
const roads401=read('NRRoadFixturesRuntime.inl'),paint401=read('NRRoadPaintRuntime.inl');
for(const src of [roads401,paint401]){
 assert.doesNotMatch(src,/\b(?:auto|AActor)\s*\*\s*Owner\s*=/);
 assert.doesNotMatch(src,/\b(?:double|float|auto)\s+CenterLon\s*=/);
}
assert.match(paint401,/NRWorldContext::WebMercator14\(Lat,Lon\)/);
assert.doesNotMatch(paint401,/\bMercator\(Lat,Lon\)/);
assert.match(photoBatch,/const auto FaceBounds=NRPhotogrammetry::Box\(Q\);[\s\S]+?Intersects\(B\.Bounds,FaceBounds\)/);
assert.doesNotMatch(photoBatch,/\bconst FString Key=RegionalBuildingKey/);
console.log('PASS .101 Windows road compilation names, shared projection and real triangle bounds (source checks)');
