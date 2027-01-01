import assert from 'node:assert/strict';
import {readFile} from 'node:fs/promises';
const file=await readFile(new URL('../Source/NightRelay/NRGameMode.cpp',import.meta.url),'utf8');
const sub=(a,b)=>file.slice(file.indexOf(a),file.indexOf(b,file.indexOf(a)+a.length));
const draw=sub('void ANRGameMode::BuildCompositeBatch','FString ANRGameMode::CompositeInputStamp');
const tick=sub('void ANRGameMode::PollCompositeWorld','const FString Node=FPlatformMisc::GetEnvironmentVariable');
const mesh=sub('void ANRGameMode::BuildPhotogrammetryBatch','void ANRGameMode::BuildCompositeBatch');
assert(tick.includes('BuildCompositeBatch(Target,P,Pawn)'));
assert(draw.includes('TEXT("nightrelay:building-recovery")')&&draw.includes('NRRecovery::Eligible('));
assert(draw.includes('PhotoHex(Patch.PhotoId)')&&draw.includes('!Recovery||RecoveryImage'));
assert(draw.includes('if(PhotoWork){Patch.RecoveryDeferred.Add(Row)')&&tick.includes('P.Rows.Append(MoveTemp(P.RecoveryDeferred))'));
assert(mesh.includes('Patch.ObservedRoofMask.MarkTriangle(T.SourceTriangle)')&&draw.includes('Patch.ObservedRoofMask.OverlapsShape(RingPoints,Coords.Num())')&&draw.includes('NRRecovery::ResolveOnSite('));
assert(draw.includes('RecoveryCoveredEdges&(1u<<I)')&&draw.includes('Patch.ObservedWallMask.OverlapsShape(Side,2)'));
assert(draw.includes('roofTextureEligible')&&draw.includes('RecoveryTexture=Proof.texture')&&draw.includes('Color=RecoveryTexture'));
assert(draw.includes('RelativePhotoRoof=true')&&draw.includes('RC')&&draw.includes('&&UV.valid()')&&draw.includes('!RecoveredWallsOnly&&!RelativePhotoRoof'));
assert(draw.includes('if(UseRPCRoof||ObservedRoofGeometry||(Recovery&&(!RecoveredWallsOnly||PhotoLaserFit)))'));
const unobserved=draw.slice(draw.indexOf('if(!Mapped){'),draw.indexOf('auto WallUV='));
assert(unobserved.includes('if(GroundedInfill&&!N.IsNearlyZero())')&&unobserved.includes('Fill.Vertex(P,N,FVector2D::ZeroVector,SideColor,Edge)')&&unobserved.includes('++Patch.RecoveryOmittedWalls'), 'bounded sides preserve local observed color where available and are not committed with unsupported geometry');
assert(draw.includes('if(!GroundedInfill&&!RecoveredWallsOnly)')&&draw.includes('QueueBatch(LocalGroundedWalls,SurfaceMaterial.Get())'),'unsupported inferred roof not floated; grounded visual sides are emitted');
assert(draw.includes('CalibratedRoof&&!Patch.bLidarGeometry&&Patch.bOriginalRgbProof'),'On-site calibrated photo roof supports an inferred connection after native commit');
assert(draw.includes('FacadeData.Vertex')&&draw.includes('FaceRPC.Vertex')&&mesh.includes('Data.Section(Mesh,S,false)'),'independent observed wall sources still emit');
assert(draw.includes('InferredRoofTriangles=(R.I.Num()-OldRoofIndices)/3')&&draw.includes('QueueBatch(LocalRoofPlain,SurfaceMaterial.Get())'),'verified colour/shape roof rescue remains connected');
assert(tick.includes('Local&&P.RecoveryRoofs==0')&&draw.includes('RecoveryComponent->SetCastShadow(false)'),'proxy roof excludes only its mixed procedural component from the shadow queue');
const read=sub('CompositeRead=Async','if(!Source.IsEmpty()&&ValidRPCPhoto)');
assert(read.includes('TEXT("roof-evidence.jpg")')&&read.includes('TEXT("roofOnlySha256")')&&read.includes('EImageFormat::JPEG,RoofDigest'));
const parts=read.slice(read.indexOf('partial-z18-aerial-base-tint'),read.indexOf('if(Grid==1)'));
assert(parts.includes('roofOnlyParts')&&parts.includes('roof-evidence-%d.jpg')&&
       parts.includes('!Receipt.Add(Index,Read)')&&parts.includes('PhotoHex(Hash)')&&
       parts.includes('Piece.Width!=256||Piece.Height!=256')&&parts.includes('Receipt.Ready(RoofParts->Num(),Checked)'));
assert(parts.includes('!(*Image)->HasField(TEXT("roofOnlySha256"))')&&parts.includes('EImageFormat::JPEG,RoofDigest')&&
       parts.includes('Extra.Width==256&&Extra.Height==256')&&parts.includes('Receipt.Ready(RoofParts->Num(),Checked)&&ExtraReady'));
assert(!parts.includes('R.Photo='),'partial parts are tint evidence, never a GPU atlas');
assert(read.includes('bCurrentRoofPhotoProof=ReadSharedPhoto(CompositeJob).Id==PhotoId'));
const stale=read.slice(read.indexOf('if(HasCanonicalImage&&!P.bCurrentRoofPhotoProof)'),read.indexOf('if(P.bVerifiedRoofTint||P.bCurrentRoofPhotoProof)'));
assert(stale.includes('R.Photo=FNRDecodedGroundPhoto()')&&!stale.includes('ReleaseCompositePatch'),'independent observations still commit on stale ortho');
assert(draw.includes('NRRecovery::Evidence(Patch.bCurrentRoofPhotoProof,Patch.bVerifiedRoofTint,')&&draw.includes('InferredFaceProtected('));
assert(file.includes('inferred roofs %d, grounded inferred sides %d (%d buildings), unobserved walls omitted %d')&&file.includes('photo mesh %d (atlas %d, source RGB %d), laser %d'));
console.log('PASS native worker-row entry, deferred supported appearance, observed-first per-part, visual-only mesh and separate HUD counts (source assertions)');

assert(file.includes('const bool ObservedRoofGeometry=!Recovery&&ExplicitRoof'),
 'an optically inferred ridge must never increment the surveyed roof count');
assert.equal((file.match(/Attribution\.Contains\(TEXT\("\\r"\)\)/g)??[]).length,2);
assert.equal((file.match(/Attribution\.Contains\(TEXT\("\\n"\)\)/g)??[]).length,2,
 'attribution C++ literals must stay on one source line');

assert(draw.includes('NRRecovery::MeasuredRidge(Height,Peak,MeasuredRise,Samples,Residual)')&&
 draw.includes('Inferred&&!SurveyAssembly&&Patch.ObservedRoofMask.OverlapsShape(P,3)')&&
 draw.includes('if(!PhotoLaserFit){'),
 'confirmed photographic gaps only, independent measured roof data remains authoritative');

assert(mesh.includes('if(Regional&&Patch.bLidarGeometry)')&&draw.includes('if(!SurveyAssembly||RoofVertices.IsEmpty())'));
assert(draw.includes('NRRecovery::MeasuredPlane(')&&draw.includes('surveyWallColours')&&draw.includes('ConnectedEdges>0&&InferredRoofTriangles>0'));
assert(draw.includes('else if(Regional&&!Provisional&&!ExplicitRoof&&!CalibratedRoof&&RoofVertices.IsEmpty()&&!Registered&&!RPC)'));
assert(draw.includes('if(Recovery&&!Provisional&&!RecoveredWallsOnly&&RoofVertices.IsEmpty())'));
assert(draw.includes('Provisional&&GroundedBasis==TEXT("terrain-outline-provisional-v1")'));
assert(draw.includes('Tops[K].Z-Bases[K].Z<80.'));
