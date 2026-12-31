import {registeredStreetWalls,streetTerrain} from './street-facade.mjs';
// Runtime-only reconstruction from independently permitted geometry and imagery.
// Roof imagery is a projection, not measured roof geometry or a measured facade.
import {frontages} from './frontage.mjs';
import {decorateHouses} from './house-assets.mjs';
import {planArchitecture} from './architecture.mjs';
import {fitSurfaces} from './surface-fit.mjs';
import {readOpen,surveyExclusion} from './open-earth.mjs';
import {plateau,fuse} from './plateau.mjs';
import {resolve} from 'node:path';
import {fileURLToPath} from 'node:url';
import {mkdir,readFile,stat} from 'node:fs/promises';
import {atomic,sha} from './import-map.mjs';
import {tileCenter,triangulate,jpegSize} from './window.mjs';
import {vectorTile,convert,colorHex} from './overture.mjs';
import {localNC,ncEnabled,GBA} from './nc-data.mjs';
import {nearPhoto} from './near-photo.mjs';
import {autoCapture} from './auto-capture.mjs';
import {activePhotogrammetry} from './photogrammetry.mjs';

import {survey,facadeBindings} from './composite-survey.mjs';
import {reconstructRoof} from './composite-roof.mjs';
import {dynamicImageRoof} from './dynamic-image-roof.mjs';
import {basePhoto,cacheTile} from './runtime-map.mjs';
import {inspectRPC} from './rpc-input.mjs';
import {isolatedFootprints,waterMasks,OPTICAL_LABEL} from './aerial-roofs.mjs';
import {gsiOriginalCatalogue} from './gsi-original-catalog.mjs';
import {gsiBuildingFootprints} from './gsi-building-footprints.mjs';
import {recoverBuildings} from './building-recovery.mjs';
import {spotCatalogue} from './spot-runtime.mjs';
import {recoveryPhoto} from './recovery-photo.mjs';
import {cachedSatelliteAngles,viewSummary} from './sentinel-view.mjs';
import {roofGround,semanticPhotoReview} from './roof-ground-topology.mjs';
import {foldsFromSupportedPlanes} from './shadow-folds.mjs';
import {shadowBuildingHeights} from './shadow-height.mjs';
import {loadSurfaceBoundaries,partitionPhotoScene,partitionRoof} from './photo-surface-boundaries.mjs';
import {readHouseComposite,keepHouseComposite} from './house-composite-cache.mjs';
const N=2**17, MAX=64, PLATEAU_MAX=384;
export const valid=p=>p?.z===17&&[p.x,p.y].every(v=>Number.isInteger(v)&&v>=0&&v<N);
const parent=p=>({z:14,x:Math.floor(p.x/8),y:Math.floor(p.y/8)});
const size=t=>40075016.68557849*Math.cos(tileCenter(t).lat*Math.PI/180)/2**t.z;
export function volumes(p,rows,provenance){
 if(!valid(p))throw Error('Invalid composite patch');
 const t=parent(p),s=size(t),out=[];
 for(const b of rows??[]){
  const estimate=provenance==='overture:floor-estimate';
  if(estimate&&(b?.observedHeight!=null||b?.heightProvenance||!Number.isInteger(b?.floors)||b.floors<1||b.floors>80))continue;
  const height=estimate?b.floors*3.15:b?.observedHeight;
  if((!estimate&&b?.heightProvenance!==provenance)||!Number.isFinite(height)||height<1||height>1000||!Array.isArray(b.ring)||b.ring.length<3||b.ring.length>32)continue;
  if((Number.isFinite(b.minHeight)&&b.minHeight>0)||(Number.isFinite(b.minFloor)&&b.minFloor>0))continue;
  if(b.ring.some(q=>!Array.isArray(q)||q.length!==2||!q.every(Number.isFinite)))continue;
  const coord=q=>[(q[0]/s+.5)*8-p.x%8,(q[1]/s+.5)*8-p.y%8];
  const center=b.ring.reduce((a,q)=>[a[0]+q[0]/b.ring.length,a[1]+q[1]/b.ring.length],[0,0]);
  const [u,v]=coord(center);if(u<0||u>=1||v<0||v>=1)continue; // one owner, even across a patch edge
  const poly=triangulate(b.ring);if(!poly)continue;
  const ring=poly.ring.map(coord);if(ring.some(q=>q.some(x=>x< -1||x>2)))continue;
  const convex=poly.ring.every((q,i,a)=>{const r=a[(i+1)%a.length],s=a[(i+2)%a.length];return (r[0]-q[0])*(s[1]-r[1])-(r[1]-q[1])*(s[0]-r[0])>1e-6;});
  const pyramid=b.roofShape==='pyramidal'&&convex&&Number.isFinite(b.roofHeight)&&b.roofHeight>0&&b.roofHeight<height-.5?b.roofHeight:0;
  const roofMesh=reconstructRoof(ring,poly.triangles,b.roofShape,b.roofHeight,height,b.roofDirection,b.roofOrientation);
  out.push({id:typeof b.id==='string'&&b.id.length<=160?b.id:undefined,ring,roofMesh,use:typeof b.use==='string'?b.use.slice(0,48):undefined,floors:Number.isInteger(b.floors)&&b.floors>0?b.floors:undefined,levelsProvenance:b.levelsProvenance==='overture:num_floors'?b.levelsProvenance:undefined,levelsSourceId:typeof b.levelsSourceId==='string'&&b.levelsSourceId.length<=160?b.levelsSourceId:undefined,triangles:poly.triangles,height,provenance,center:[u,v],pyramid,facadeColor:colorHex(b.facadeColor),roofColor:colorHex(b.roofColor)});
 }
 out.sort((a,b)=>Math.hypot(a.center[0]-.5,a.center[1]-.5)-Math.hypot(b.center[0]-.5,b.center[1]-.5));
 // A pawn can stand on a patch edge. Preserve coverage there even when a
 // very dense block in the middle would otherwise consume the entire budget.
 if(provenance==='plateau:measuredHeight'&&out.length>PLATEAU_MAX){
  const bins=Array.from({length:64},()=>[]);
  for(const b of out)bins[Math.floor(b.center[1]*8)*8+Math.floor(b.center[0]*8)].push(b);
  const chosen=[];
  for(let i=0;chosen.length<PLATEAU_MAX;i++)for(const bin of bins){
   if(bin[i])chosen.push(bin[i]);
   if(chosen.length===PLATEAU_MAX)break;
  }
  return chosen;
 }
 return out.slice(0,provenance==='plateau:measuredHeight'?PLATEAU_MAX:MAX);
}
function observedParts(b){
 // Exact registered imagery or a supported RPC face/roof survives, but
 // neither its parent extent nor a height tag constitutes a complete body.
 return b?.facades?.some(Boolean)||b?.rpcWalls?.some(Boolean)||!!b?.rpcRoof||
  !!b?.roofMesh&&['lidar-fit','rpc-estimate'].includes(b.roofEvidence)||
  ['laser-relative-protrusions','rpc-stereo-relative-protrusions'].includes(b?.roofObjectEvidence)&&b?.roofObjects?.length>0;
}
export function verifiedRPCSurfacePrior(b){
 const p=b?.rpcHouseHeight;
 return b?.provenance==='overture:floor-estimate'&&p?.source==='rpc-local-roof-ground-3plus-v1'&&
  Number.isFinite(p.relativeM)&&p.relativeM>=3&&p.relativeM<=85&&p.relativeM===b.height&&
  Number.isInteger(p.roofCells)&&p.roofCells>=8&&p.roofCells<=3100&&Number.isInteger(p.groundCells)&&
  p.groundCells>=12&&p.groundCells<=3100&&Number.isFinite(p.heightStepM)&&p.heightStepM>=.49&&p.heightStepM<=1.25&&
  Boolean(b.rpcRoof||b.rpcWalls?.some(Boolean));
}
function footprintHints(rows,volumes,p,span){
 if(!(span>0))return [];
 // Normalized outlines are hints only: never a height, floor count, wall,
 // closed volume or collision. Accept adjacent edges without moving roofs.
 const valid=r=>Array.isArray(r)&&r.length>=3&&r.length<=32&&r.every(v=>
  Array.isArray(v)&&v.length===2&&v.every(a=>Number.isFinite(a)&&a>=-.18&&a<=1.18));
 const seen=new Set(),items=[];
 for(const r of [...volumes.map(b=>b.ring),...(rows??[]).slice(0,10000).map(b=>b?.ring?.slice(0,33).map(v=>
   Array.isArray(v)?[v[0]/span+4-p.x%8,v[1]/span+4-p.y%8]:[]))]){
  if(!valid(r))continue;
  const c=r.reduce((a,v)=>[a[0]+v[0]/r.length,a[1]+v[1]/r.length],[0,0]);
  if(c.some(x=>x<0||x>=1))continue;
  const area=Math.abs(r.reduce((s,a,i)=>{const b=r[(i+1)%r.length];return s+a[0]*b[1]-a[1]*b[0]},0))/2;
  if(area*span*span<2)continue;
  const key=r.map(v=>v.map(x=>Math.round(x*10000)).join(',')).sort().join('/');
  if(seen.has(key))continue;seen.add(key);items.push({ring:r,c});
 }
 // Spread the quota between streets, not only one high-density cluster.
 const bins=Array.from({length:64},()=>[]);
 for(const item of items)bins[Math.floor(item.c[1]*8)*8+Math.floor(item.c[0]*8)].push(item);
 const chosen=[];for(let ith=0;chosen.length<Math.min(384,items.length);ith++){
  for(const bucket of bins)if(bucket[ith]){
   chosen.push({ring:bucket[ith].ring});if(chosen.length>=384)break;
  }
 }
 return chosen;
}
export async function composite(dir,p,out,{load=vectorTile,loadNC=localNC,photo=nearPhoto,roofPhoto=recoveryPhoto,base=basePhoto,loadSurvey=survey,capture=autoCapture,photoMesh=activePhotogrammetry,laser=async()=>({status:'no independently licensed global survey for this patch'}),preferred="auto",loadWater,loadOutlines=gsiBuildingFootprints,photoFirst=false}={}){
 if(!valid(p)||!['auto','overture','gba','plateau'].includes(preferred))throw Error('Invalid composite patch/source');const t=parent(p);
 // The existing world-road scheduler owns network vector acquisition. Never issue a duplicate download.
 const usePlateau=preferred==='plateau'||preferred==='auto';
 const t0=performance.now(),span=size(t)/8;
 await mkdir(out,{recursive:true});
 const estimate=process.env.NIGHTRELAY_ESTIMATED_DETAIL!=='0';
 const offline=process.env.NIGHTRELAY_OFFLINE==='1'?{getBytes:async()=>{throw Error('offline')}}:{};
 const meshTask=photoMesh(dir,p).catch(()=>({status:'capture unavailable'}));
 const viewingTask=cachedSatelliteAngles(dir,t).then(viewSummary).catch(()=>undefined);
 // The 3D source keeps the same image as the map. Start its independent
 // acquisition while checking geometry, rather than waiting for a source
 // table that could legitimately have no building heights.
 const takePhoto=async()=>{
  try{
   const r=await photo(dir,p,out,offline);
   if(r.ready&&r.attribution&&r.attribution.length<=500)return {grid:2,attribution:r.attribution,photoId:r.photoId};
  }catch{}
  return {grid:0,attribution:''};
 };
 // Source acquisition also supplies a verified warm geometry cache even if
 // the preferred local Python needs repair. Missing one interpreter does not
 // promise that original tiles or registered geometry are unavailable.
 const earlyPhoto=estimate&&(photoFirst||process.env.NIGHTRELAY_GEO_PYTHON)?takePhoto():null;
 // Retain source-height/shape/road authority. An official footprint layer
 // can supply the outline where the independent source has no volume.
 // preferred describes the active region's primary collision source, not
 // a coverage guarantee for every building in this Z17 patch. Uncovered
 // footprints are eligible in every mode; isolation below keeps them out
 // of measured buildings and excluded terrain.
 const wantOutlines=estimate&&(photoFirst||!!process.env.NIGHTRELAY_GEO_PYTHON);
 const [vector,authoritative,official,openData]=await Promise.all([
  load(dir,t,{allowNetwork:false}).catch(()=>null),plateau(dir,t),
  wantOutlines?loadOutlines(dir,p,{allowNetwork:process.env.NIGHTRELAY_OFFLINE!=='1'}).catch(()=>null):null,
  load===vectorTile?readOpen(dir,t):null
 ]);
 const superseded=surveyExclusion(openData,p);
 const existing=vector??(load===vectorTile?await cacheTile(dir,t).catch(()=>null):null);
 const permitted=Array.isArray(official?.buildings)&&official.buildings.length<=800&&
  typeof official.source==='string'&&official.source.length<=240&&!/[\r\n]/.test(official.source);
 const auxiliary=permitted?official.buildings.map(b=>({...b,footprintSource:'gsi:BldA',
   observedHeight:undefined,heightProvenance:undefined,floors:undefined})):[];
 const combinedCredit=[...new Set([existing?.source,auxiliary.length?official?.source:''].filter(Boolean))].join(' | ');
 const context=auxiliary.length&&combinedCredit.length<=500?{
  ...existing,roads:existing?.roads??[],source:combinedCredit,buildings:[...(existing?.buildings??[]),...auxiliary]
 }:existing;
 const d=fuse(context,usePlateau?authoritative:[],{patch:true});
 let buildings=preferred==='gba'?[]:volumes(p,d?.buildings,'overture:height'),source=preferred==='gba'?'':d?.source??'';
 if(d?.plateau){
  buildings=[...volumes(p,d.buildings,'plateau:measuredHeight'),...buildings].sort((a,b)=>Math.hypot(a.center[0]-.5,a.center[1]-.5)-Math.hypot(b.center[0]-.5,b.center[1]-.5)).slice(0,PLATEAU_MAX);
 }
 let alternate=[];
 // Avoid blending potentially overlapping datasets without a verified correspondence.
 if(!d?.plateau&&preferred!=='plateau'&&preferred!=='overture'&&!buildings.length&&ncEnabled())try{const nc=await loadNC(dir,t,'gba');if(nc){const rows=convert(t,nc,{type:'FeatureCollection',features:[]}).buildings.map(b=>({...b,heightProvenance:'gba:height'}));alternate=rows;buildings=volumes(p,rows,'gba:height');if(buildings.length)source=GBA;}}catch{}
 if(!photoFirst&&d&&!d.plateau&&source===d.source&&preferred!=='gba'&&preferred!=='plateau'&&process.env.NIGHTRELAY_ESTIMATED_DETAIL!=='0'){
  const estimated=volumes(p,d.buildings,'overture:floor-estimate');
  const label=' | Visual height estimated from Overture floor counts';
  if(estimated.length&&source&&source.length+label.length<=500){
   buildings.push(...estimated);source+=label;
  }
 }
 if(photoFirst){
  for(const b of buildings){delete b.roofMesh;b.pyramid=0;}
 }
 const observedTask=(async()=>{const manual=await loadSurvey(dir,p,out);
  return manual&&(manual.surfaces.length||manual.facades.length)?manual:await capture(dir,p,out);
 })();
 const timing={vectorMs:Math.round(performance.now()-t0)};
 const photoTask=earlyPhoto??(buildings.length?takePhoto():Promise.resolve({grid:0,attribution:''}));
 const [observed,photoNow,multiview,satelliteView]=await Promise.all([observedTask,photoTask,meshTask,viewingTask]);let image=photoNow;
 // Z14 parents / Sentinel / Blue Marble / EOX stay ground backgrounds.
 // Only an original, independently valid Z17 aerial tile can supply color.
 const roofPhotoTask=photoFirst&&earlyPhoto&&!image.grid&&(context?.buildings?.length||authoritative.length||alternate.length)?
  roofPhoto(dir,p,out,offline).catch(()=>null):null;
 let photoScene=multiview?.scene;
 const gsiCatalogueTask=photoFirst&&!photoScene?gsiOriginalCatalogue(dir,p,{offline:process.env.NIGHTRELAY_OFFLINE==='1'}).catch(()=>null):null;
 const spotArchive=photoFirst&&!photoScene?await spotCatalogue(dir,p).catch(()=>null):null;
 let measuredLaser;
 // Do not displace independently registered / calibrated photographs.
 // Footprints and heights are admission aids, never a rendered substitute.
 if(photoFirst&&(!photoScene||photoScene.visualOnly)){
  const candidate=footprintHints(auxiliary.length?auxiliary:(existing?.buildings??[]),[],p,span).map(q=>q.ring);
  measuredLaser=await laser(dir,p,{footprints:candidate}).catch(()=>({status:'laser intake unavailable'}));
  if(measuredLaser?.scene)photoScene=measuredLaser.scene;
 }
 if(photoScene?.textures?.length){
  try{
   if(!Array.isArray(multiview.atlases)||multiview.atlases.length!==photoScene.textures.length)
    throw Error('display texture count');
   for(const [i,a] of multiview.atlases.entries()){
    if(!Buffer.isBuffer(a?.b)||sha(a.b)!==photoScene.textures[i].sha256)throw Error('display texture SHA');
    await atomic(resolve(out,'photogrammetry-'+i+'.png'),a.b);
   }
  }catch{
   photoScene=photoScene.appearance?.method==='depth-aligned-original-rgb-v1'&&photoScene.appearance.faces===photoScene.faces.length?
    {...photoScene,textures:[],faces:photoScene.faces.map(f=>f.slice(0,3).map(v=>v.slice(0,6)))}:null;
  }
 }
 if(!photoFirst&&!d&&!image.grid&&!buildings.length&&!observed?.surfaces.length&&!observed?.facades.length&&!photoScene){
  const rpcInput=await inspectRPC(dir,p);
  if(rpcInput.state==='not-registered')return {schema:1,ready:false,patch:p,reason:'Awaiting vector cache',photogrammetryStatus:multiview?.status,...(multiview?.groundAudit?{originalGroundAudit:multiview.groundAudit}:{}),photogrammetryObservations:multiview?.stats?.observations??multiview?.scene?.observations,satelliteView};
  return {schema:1,ready:true,patch:p,source:'',buildings:[],image,satelliteView,rpcInput:{
   state:rpcInput.views?'geometry-wait':rpcInput.state,count:rpcInput.count,files:rpcInput.files}};
 }
 if(buildings.length&&(!source||source.length>500))throw Error('Missing geometry attribution');
 if(buildings.length||observed?.surfaces.length){
  if(!image.grid&&observed?.surfaces.length&&!buildings.length)try{
   const r=await photo(dir,p,out,offline);
   if(r.ready&&r.attribution&&r.attribution.length<=500)image={grid:2,attribution:r.attribution,photoId:r.photoId};
  }catch{}
  // Coarse parent imagery is explicitly distinguished; never stretch a patch across its boundary.
  if(!image.grid)try{const r={};await base(dir,t,r,offline);if(r.photo&&['photo.jpg','swiss-photo.jpg','eox-photo.jpg','global-photo.jpg','sentinel-photo.jpg','temporal-photo.jpg'].includes(r.photoFile)&&r.photoAttribution&&r.photoAttribution.length<=500){const f=resolve(dir,'regions',`14-${t.x}-${t.y}`,r.photoFile);if((await stat(f)).size>4*1024*1024)throw Error('size');const b=await readFile(f),s=jpegSize(b);if(s.w!==256||s.h!==256||sha(b)!==(await readFile(f+'.sha256','utf8')).trim())throw Error('invalid parent image');await mkdir(out,{recursive:true});await atomic(resolve(out,'base.jpg'),b);image={grid:1,attribution:r.photoAttribution};}}catch{}
 }
 if(observed?.facades.length)for(const b of buildings)b.facades=facadeBindings(b,observed.facades);
 if(roofPhotoTask){
  const proof=await roofPhotoTask;
  if(proof)Object.assign(image,proof);
 }
 // Independent recovery uses true local outlines. It may estimate a
 // bounded visible envelope from roof imagery, or fill absent walls around
 // a verified measured roof; recovered surfaces never drive collision.
 const recoveryStart=performance.now(),mappedProperties=new WeakMap();
 // A fused PLATEAU outline carries its same-building attributes. Keep it
 // ahead of duplicate, lower-priority outlines in the recovery projection.
 const localRows=d?.plateau?[...d.buildings,...(context?.buildings??[]),...alternate].filter(b=>{
  const q=b?.ring?.[0];if(!Array.isArray(q))return false;
  return Math.abs(q[0]/span+3.5-p.x%8)<=.7&&Math.abs(q[1]/span+3.5-p.y%8)<=.7;
 }):[...(context?.buildings??[]),...authoritative,...alternate];
 if(openData)buildings=buildings.filter(b=>!superseded(b));
 const recoveredTask=photoFirst&&estimate?recoverBuildings(dir,p,out,{mappedProperties,rows:localRows,
   existing:buildings,roads:context?.roads??d?.roads??[],image,scene:measuredLaser?.metricScene??(photoScene?.visualOnly?null:photoScene),observed,loadWater}).catch(()=>null):null;
 timing.imageryMs=Math.round(performance.now()-t0)-timing.vectorMs;
 const extras={};
 const fitTime=performance.now();
 // Retain the unused footprints as exclusions even when a source is selected
 // only for building collision and those rows are not rendered.
 const masks=context?{...d,roads:context.roads,buildings:[...new Set([...(context.buildings??[]),...authoritative,...alternate])]}:d;
 // Counted floors may bound the ray-occlusion search for independently
 // registered imagery. They are excluded from the scene and cannot set depth
 // in the calibrated multi-camera worker or manufacture any visible wall.
 const floorPriors=photoFirst&&estimate&&preferred!=='gba'&&preferred!=='plateau'
   ?volumes(p,d?.buildings,'overture:floor-estimate').slice(0,Math.max(0,PLATEAU_MAX-buildings.length)):[];
 for(const prior of floorPriors){delete prior.roofMesh;prior.pyramid=0;}
 const evidenceRows=photoFirst&&floorPriors.length?[...buildings,...floorPriors]:buildings;
 const permitOptical=!photoFirst&&estimate&&(image.grid===2||!!context?.buildings?.length)&&
  !observed?.surfaces?.some(s=>s.kind==='roof');
 let optical=null;
 if(permitOptical){
  // Credit the actual source. A photo-only patch must not be attributed to
  // nonexistent vector coverage, and explicitly selected sources stay separate.
  const mapped=isolatedFootprints(p,span,context?.buildings,buildings,
    [...authoritative,...alternate,...(context?.buildings??[])]);
  if(observed?.facades.length)for(const b of mapped)b.facades=facadeBindings(b,observed.facades);
  optical={...await waterMasks(dir,p,t,loadWater),footprints:mapped,photoOnly:image.grid===2};
 }
 source=await fitSurfaces(dir,p,out,evidenceRows,image,source,extras,masks,span,
  observed?.surfaces?.some(s=>s.kind==='roof'),
  observed?.surfaces?.some(s=>s.kind==='ground'||s.kind==='retaining'),optical,photoFirst?'photo-first-v1':'legacy');
 const candidates=photoFirst?[]:extras.hypotheses??[];delete extras.hypotheses;
 const count=Math.min(candidates.length,PLATEAU_MAX-buildings.length);
 const admitted=(openData?candidates.filter(b=>!superseded(b)):candidates).slice(0,count);
 // Do not imply that a GBA-backed base includes the supplemental GSI or
 // Overture footprint attribution. Include the credit of each used source.
 const estimateCredit=[...new Set([source||'', 
  admitted.some(b=>b.provenance==='overture:roof-height-estimate')?existing?.source:'',
  admitted.some(b=>b.provenance==='gsi:roof-height-estimate')?official?.source:'',
  !source&&admitted.some(b=>b.provenance==='aerial:roof-estimate')?image.attribution:''
 ].flatMap(c=>(c??'').split(' | ')).filter(Boolean))].join(' | ');
 if(count>0&&estimateCredit&&estimateCredit.length+3+OPTICAL_LABEL.length<=500){
  buildings.push(...admitted);
  source=estimateCredit+' | '+OPTICAL_LABEL;
 }
 timing.analysisMs=Math.round(performance.now()-fitTime);
 timing.fitCache=extras.fitCache===true;delete extras.fitCache;
 let hints=[];
 if(photoFirst){
  hints=footprintHints([...(context?.buildings??[]),...authoritative,...alternate],buildings,p,span);
  // Only genuinely covered parts enter the renderer; a body supported only
  // by metadata is *not* a renderable building record.
  buildings=buildings.filter(observedParts);
  // The mapped floor count is only a starting search range. Promote RPC
  // photographic roof/wall parts, not a closed body or a collision surface.
  if(!d?.plateau&&!alternate.length&&source&&extras.rpcAtlas)
   buildings.push(...floorPriors.filter(verifiedRPCSurfacePrior).slice(0,PLATEAU_MAX-buildings.length));
  delete extras.finishAtlas;
 }else frontages(buildings,masks,p,span);
 const modelLabel=' | Modelled openings / roof estimates';
 if(!photoFirst&&buildings.some(b=>b.layoutLevels||b.roofEvidence)&&source.length+modelLabel.length<=500)source+=modelLabel;

 let coverage=null;
 if(recoveredTask){
  const recovery=await recoveredTask;timing.recoveryConcurrentMs=Math.round(performance.now()-recoveryStart);
  if(recovery){
   const used=recovery.rows.slice(0,Math.max(0,PLATEAU_MAX-buildings.length));
   const credits=[...new Set([source,context?.source,authoritative.length?d?.source:null,alternate.length?GBA:null,
      used.some(b=>b.roofImageEvidence)?image.roofOnlyAttribution:null]
      .filter(Boolean).flatMap(s=>s.split(' | ')))].join(' | ');
   if(used.length&&credits&&credits.length<=500){source=credits;buildings.push(...used);}
   coverage={...recovery.stats,
     recovered:buildings.filter(b=>b.recoveredBuilding).length,
     estimatedRoofs:buildings.filter(b=>b.recoveredBuilding&&!b.observedRoofOnSite).length};
   coverage.completedWalls=buildings.filter(b=>b.recoveredBuilding).reduce((n,b)=>n+b.ring.length-b.observedWallEdges.length,0);
   coverage.unresolved=Math.min(coverage.eligible,coverage.unresolved+Math.max(0,recovery.stats.estimatedRoofs-coverage.estimatedRoofs));
  }
 }
 const hintCredit=[...new Set([context?.source,alternate.length?GBA:null,authoritative.length?d?.source:null,source].filter(Boolean).flatMap(c=>c.split(' | ')))].join(' | ');
 if(photoFirst&&hintCredit.length>500)hints=[]; // do not omit required attribution
 const originalPhotoCatalogue=await gsiCatalogueTask;
 let imageSurfaceBoundaries, boundaryEvidence=[];
 const dynamicRoofStats={single:0,compound:0,aerial:0,satellite:0,roofPanels:0,inferredSlope:0};
 const boundaryCredits=(base,credits)=>[...new Set([base,...credits].filter(Boolean).flatMap(s=>s.split(' | ')))].join(' | ');
 if(photoFirst&&(photoScene||buildings.some(b=>b.recoveredBuilding&&b.roofImageEvidence))){
  const evidence=await loadSurfaceBoundaries(dir,p,out,image,photoScene,t).catch(()=>[]);
  if(evidence.length){
   boundaryEvidence=evidence;
   const allowed=(base)=>evidence.filter(e=>!e.source||boundaryCredits(base,[e.source]).length<=500);
   let mesh=photoScene&&!measuredLaser?.scene?partitionPhotoScene(photoScene,allowed(photoScene.credit),span):null;
   if(mesh&&mesh.scene!==photoScene){
    const credit=boundaryCredits(photoScene.credit,mesh.stats.usedSources??[]);
    if(credit.length<=500)photoScene={...mesh.scene,credit};
    else mesh=null; // preserve original geometry if all applied inputs cannot be credited
   }
   const boundaryCases={registeredCuts:0,aerialCuts:0,satelliteCuts:0,shadeCuts:0,depthMoves:0,retiredFlatFaces:0,...mesh?.stats};
   let roofPartitions=0;
   for(const b of buildings){
    const r=partitionRoof(b,allowed(source),span);
    if(!r)continue;
    const roofCredit=boundaryCredits(source,r.stats.usedSources??[]);
    if(roofCredit.length>500)continue;
    source=roofCredit;b.roofMesh=r.mesh;++roofPartitions;
    for(const k of ['aerialCuts','satelliteCuts','shadeCuts'])boundaryCases[k]+=r.stats[k];
   }
   const dyn=evidence.map(e=>({...e,gsd:e.gsd??(e.pixels>0?span*e.scale/e.pixels:undefined)}));
   for(const b of buildings){
    const shaped=dynamicImageRoof(b,dyn,span);
    if(!shaped)continue;
    const credit=boundaryCredits(source,shaped.credits);
    if(credit.length>500)continue;
    source=credit;b.roofMesh=shaped.mesh;b.roofEvidence='orthophoto-roof-ridge';
    b.dynamicRoofEvidence={method:shaped.mesh.kind,slope:'inferred',roles:shaped.roles,credits:shaped.credits};
    dynamicRoofStats[shaped.mesh.kind.includes('compound')?'compound':'single']++;
    dynamicRoofStats.aerial+=Number(shaped.roles.includes('aerial-ortho'));
    dynamicRoofStats.satellite+=Number(shaped.roles.includes('satellite-ortho'));
    dynamicRoofStats.roofPanels+=shaped.mesh.faces.length;
    dynamicRoofStats.inferredSlope++;
   }
   imageSurfaceBoundaries={...boundaryCases,method:'image-topology-boundaries-v1',roofPartitions,sources:evidence.map(s=>({role:s.role,lines:s.lines.length,gsd:s.gsd,source:s.source})).filter(s=>s.source)};
  }
 }
 const independentShadows=buildings.filter(b=>b.recoveredBuilding&&b.observedRoofOnSite&&b.heightEvidence==='relative-lidar-envelope'&&
   b.surveyPlane?.method==='locally-surveyed-roof-plane-v1'&&b.surveyPlane.rise<=.55&&b.surveyPlane.coverage>=.7).map(b=>({
    id:b.id??JSON.stringify(b.ring),ring:b.ring,height:b.surveyPlane.peakM,method:'surveyed-flat-roof'}));
 const shadow=photoFirst?await shadowBuildingHeights(dir,p,t,span,buildings,hints,source,existing?.terrain,independentShadows).catch(()=>null):null;
 if(shadow){
  source=shadow.credit;shadow.stats.supportedFoldRoofs=0;shadow.stats.supportedFoldPatches=0;
  if(!measuredLaser?.scene)for(const b of buildings){
   const folds=foldsFromSupportedPlanes(b,photoScene,span);
   if(!folds)continue;
   const combined=boundaryCredits(source,[photoScene.credit]);
   if(combined.length>500)continue;
   source=combined;b.roofMesh=folds;b.height=folds.peakM;b.roofEvidence='orthophoto-roof-ridge';
   b.shadowFoldEvidence={method:'sectioned-roof-from-observed-planes-v1',patches:folds.planeCount};
   shadow.stats.supportedFoldRoofs++;shadow.stats.supportedFoldPatches+=folds.planeCount;
  }
 }
 let roofTopology;
 if(photoFirst&&photoScene&&!measuredLaser?.scene){
  const roofElev=await roofGround(dir,p,t).catch(()=>null);
  const candidate=semanticPhotoReview(photoScene,hints,roofElev,span,boundaryEvidence.filter(e=>
    !e.source||boundaryCredits(photoScene.credit,[e.source]).length<=500));
  if(candidate.stats){
   roofTopology=candidate.stats;
   const credit=boundaryCredits(photoScene.credit,roofTopology.usedSources);
   // Don't replace source credit with a classification-only label.
   if(credit.length<=500)photoScene={...candidate.scene,credit,id:sha(Buffer.from(JSON.stringify([photoScene.id,roofTopology.method,candidate.scene.faces,candidate.scene.semanticReview.roles])))};
   else roofTopology=null; // native visual-review admission also refuses raw elevated fragments
  }
 }
 let streetFacadeStatus=null;
 if(photoFirst&&buildings.length&&process.env.NIGHTRELAY_STREET_FACADE!=='0'){
  const terrain=(existing?.terrain??(await cacheTile(dir,t).catch(()=>null))?.terrain??await streetTerrain(dir,t));
  if(terrain&&['mean-sea-level','JGD-orthometric','regional-orthometric-transition'].includes(terrain.datum))
   streetFacadeStatus=await registeredStreetWalls(dir,p,out,buildings,terrain).catch(()=>null);
  if(streetFacadeStatus?.walls){
   const producers=[...new Set(streetFacadeStatus.sources.map(f=>f.producer))].join(', ');
   const licences=[...new Set(streetFacadeStatus.sources.map(f=>f.rights==='Licence Ouverte 2.0'?f.rights:
        f.rights+' '+f.license))].join(', ');
    const credit=boundaryCredits(source,['Panoramax / '+producers+' ('+licences+'; projected excerpts)']);
   if(credit.length<=500){
    source=credit;
    // Do not let a missing roof shape suppress a verified street facade.
    // Retain known height and all credits; only the roof form is provisional.
    for(const b of buildings){
     if(!b.streetFacade?.length||b.roofMesh||b.observedRoofOnSite||
        b.roofEvidence!=='orthophoto-roof-color'||!['mapped-height-attribute','mapped-floor-estimate'].includes(b.heightEvidence))continue;
     b.roofEvidence='provisional-unobserved-roof-shape';
     b.volumeEvidence='mapped-footprint-provisional-envelope-v1';
     b.groundedWallEvidence='terrain-outline-provisional-v1';
     b.facadeAppearance='dual-view-photo-patch-plus-unknown-opaque';
    }
   }
   else {for(const b of buildings){delete b.streetFacade;delete b.streetWallTones;}streetFacadeStatus=null;}
  }
 }
 if(estimate&&process.env.NIGHTRELAY_HOUSE_DETAIL!=='0'){
  planArchitecture(buildings,masks?.roads,{span,patch:p,objects:(d?.plateau?d.buildings:masks?.buildings)??[],mappedProperties});
 }
 if(photoFirst&&estimate&&process.env.NIGHTRELAY_HOUSE_DETAIL!=='0'){
  const then=performance.now();
  dynamicRoofStats.houses=decorateHouses(buildings,masks,p,span,mappedProperties);
  timing.houseMs=Math.round(performance.now()-then);
 }
 if(openData)buildings=buildings.filter(b=>!superseded(b));
 const result={schema:1,ready:true,patch:p,source,buildings,image,timing,dynamicRoofStats,...(streetFacadeStatus?{streetFacadeStatus}:{}),...(roofTopology?{roofTopology}:{}),...(shadow?{shadowHeight:shadow.stats}:{}),...(imageSurfaceBoundaries?{imageSurfaceBoundaries}:{}),...(originalPhotoCatalogue?{originalPhotoCatalogue}:{}),...extras,photogrammetryStatus:multiview?.status,...(multiview?.groundAudit?{originalGroundAudit:multiview.groundAudit}:{}),photogrammetryObservations:multiview?.stats?.observations??multiview?.scene?.observations,...(spotArchive?{spotArchive}:{}),lidarStatus:measuredLaser?.status,satelliteView,
   ...(photoFirst?{scenePolicy:'photo-first-v1',footprintHints:hints,
      footprintCredit:hints.length?hintCredit:'',
      volumeFallback:coverage?.recovered?'observed-first-with-derived-surfaces':!photoScene?'ground-with-unrendered-outlines':'observed-surface-first',
      ...(coverage?{buildingRecovery:coverage}:{})}:{}),
   ...(photoScene?{photogrammetry:photoScene}:{}),surveyCredit:observed?.credit??'',surfaces:(observed?.surfaces??[]).flatMap(s=>s.faces.map(vertices=>({kind:s.kind,vertices})))};
 // Worst-case roof complexity is bounded before publication. Retain the nearer buildings.
 while(Buffer.byteLength(JSON.stringify(result))>3*1024*1024&&(hints.length||result.buildings.length)){
  if(hints.length){hints.pop();continue;}
  const dropped=result.buildings.pop();
  if(coverage&&dropped?.recoveredBuilding){
   coverage.recovered--;coverage.completedWalls-=dropped.ring.length-dropped.observedWallEdges.length;
   if(!dropped.observedRoofOnSite){coverage.estimatedRoofs--;coverage.unresolved=Math.min(coverage.eligible,coverage.unresolved+1);}
  }
 }
 return result;
}
if(process.argv[1]&&resolve(process.argv[1])===fileURLToPath(import.meta.url)){
 const [x,y,id,preferred='auto']=process.argv.slice(2);if(!/^[a-f0-9]{32}$/i.test(id??''))throw Error('Invalid request ID');const dir=resolve(process.env.NIGHTRELAY_WORLD_DIR??'world'),out=resolve(dir,'runtime',id+'.composite');await mkdir(resolve(dir,'runtime'),{recursive:true});
 const p={z:17,x:Number(x),y:Number(y)},recipe=['architecture-and-three-view-v2',preferred,process.env.NIGHTRELAY_NONCOMMERCIAL??'',process.env.NIGHTRELAY_ESTIMATED_DETAIL??'',process.env.NIGHTRELAY_HOUSE_DETAIL??''].join('|');
 try{const warm=await readHouseComposite(dir,p,recipe,out);const result=warm??await composite(dir,p,out,{preferred,photoFirst:true});if(!warm)await keepHouseComposite(dir,p,recipe,out,result).catch(()=>false);if(warm)console.log('NightRelay checked house-composite cache hit');await atomic(out+'.json',JSON.stringify(result));}catch(e){await atomic(out+'.json',JSON.stringify({ready:false,reason:String(e.message).slice(0,160)}));process.exitCode=1;}
}
