// Local worker invoked by native game. No public vector-tile harvesting.
import {sceneBytes} from './scene-envelope.mjs';
import {readFile,mkdir,stat} from 'node:fs/promises';
import {resolve} from 'node:path';
import {fileURLToPath} from 'node:url';
import {tileAt,importRegion,get,sha,atomic} from './import-map.mjs';
import {upgradeActiveScene} from './scene-cache-upgrade.mjs';
import {mergeMappedAppearance} from './building-levels.mjs';
import {plateau,fuse,nearFirst} from './plateau.mjs';
import {readOpen,loadOpen,mergeOpenWindow,openOnly} from './open-earth.mjs';
import {tileCenter,neighborhood,mergeWindow,jpegSize} from './window.mjs';
import {decodeTerrain} from './terrain.mjs';
import {refineCoastalTerrain} from './coastal-dem.mjs';
import {holeCandidates,corroborateHoles,TERRAIN_COVERAGE_VERSION} from './terrain-holes.mjs';
import {exportMSFS} from './msfs-runtime.mjs';
import {importExternalDetail,loadDetail} from './detail.mjs';
import {cachedJpeg,groundUrl,NASA,GSI} from './map-atlas.mjs';
import {vectorTile,convert} from './overture.mjs';
import {ncEnabled,eoxUrl,EOX,GBA,localNC,fetchRegionalNC} from './nc-data.mjs';
import {swiss,swissUrl,SWISS} from './regional-photo.mjs';
import {sentinelTile,SENTINEL} from './sentinel.mjs';
import {planCity} from './city-rules.mjs';
import {conditionGround} from './ground-rules.mjs';
import {registeredTunnelRegion} from './registered-tunnel-region.mjs';
import {orderedPool} from './stream-pool.mjs';
import {cachedTemporalGround,activeTemporalGround} from './temporal-ground.mjs';
import {withDeckMaps} from './mapped-decks.mjs';
import {activeRoadFixtures} from './road-fixtures.mjs';
import {enrichWindowCorridors} from './corridor-enrich.mjs';
const key=t=>`${t.z}-${t.x}-${t.y}`;
const source='Mapzen / AWS Terrain Tiles; source credits: https://github.com/tilezen/joerd/blob/master/docs/attribution.md';
async function checked(file,max){let s=await stat(file);if(!s.isFile()||s.size<1||s.size>max)throw Error('Cache size');let b=await readFile(file);if(sha(b)!==(await readFile(file+'.sha256','utf8')).trim())throw Error('Cache hash');return b;}
export async function cacheTile(dir,t){let f=resolve(dir,'regions',key(t),'region.json'),d=JSON.parse(await checked(f,32*1024*1024));if(d.schema!==1||key(d.tile)!==key(t)||d.terrain?.n!==65||!Array.isArray(d.terrain.heights)||d.terrain.heights.length!==65*65||!d.terrain.heights.every(h=>Number.isFinite(h)&&h>=-12000&&h<=10000))throw Error('Cache schema');return d;}
const terrainHost='s3.amazonaws.com',demLimit=4*1024*1024,parentDemPending=new Map();
async function demTile(dir,t,getBytes,crop){
 const folder=resolve(dir,'auto-terrain',key(t)),file=resolve(folder,'dem.png');
 await mkdir(folder,{recursive:true});
 let b,decoded;
 try{b=await checked(file,demLimit);decoded=decodeTerrain(b,65,'terrarium',crop);}
 catch{
  const download=async()=>{
   const raw=await getBytes(`https://${terrainHost}/elevation-tiles-prod/terrarium/${t.z}/${t.x}/${t.y}.png`,terrainHost,demLimit);
   decodeTerrain(raw,65,'terrarium');await atomic(file,raw);await atomic(file+'.sha256',sha(raw));return raw;
  };
  // Failed children in the same parent may arrive together. Share one request;
  // do not save the low-resolution parent in the child's authoritative cache.
  if(crop){
   let p=parentDemPending.get(file);
   if(!p){p=download().finally(()=>parentDemPending.delete(file));parentDemPending.set(file,p);}
   b=await p;
  }else b=await download();
  decoded=decodeTerrain(b,65,'terrarium',crop);
 }
 return decoded;
}
export async function terrainOnly(dir,t,getBytes){
 let decoded,coarse=false;
 
 try{decoded=await demTile(dir,t,getBytes);}
 catch(error){
  if(t.z!==14)throw error;
  try{decoded=await parentTerrain(dir,t,getBytes);coarse=true;}
  catch{const primary=openOnly(t,await readOpen(dir,t));if(primary)return primary;throw error;}
 }
 const p=tileCenter(t),size=40075016.68557849*Math.cos(p.lat*Math.PI/180)/2**t.z;
 return {schema:1,source,tile:t,...p,size,roads:[],buildings:[],land:[],terrain:{...decoded,source:source+(coarse?' | parent DEM z13 (lower resolution)':''),...(coarse?{coarse:true}:{})}};
}
async function parentTerrain(dir,t,getBytes){
 if(t.z!==14)throw Error('Unsupported terrain fallback');
 const x=t.x%2/2,y=t.y%2/2,parent={z:13,x:Math.floor(t.x/2),y:Math.floor(t.y/2)};
 return demTile(dir,parent,getBytes,[x,y,x+.5,y+.5]);
}
async function checkCoverage(entries,dir,getBytes){
 let changed=0,unconfirmed=0;
 await orderedPool(entries,3,async d=>{
  const dem=d.terrain;
  if(dem.coarse||dem.datum!=='mean-sea-level'||!/Mapzen|Mapterhorn/i.test(dem.source??'')||dem.n!==65)return;
  const holes=holeCandidates(dem,d.size/(dem.n-1));
  if(!holes.length)return;
  try{
   const corrected=corroborateHoles(dem,await parentTerrain(dir,d.tile,getBytes),holes);
   if(corrected.changed){d.terrain={...corrected.terrain,source:dem.source+' | verified parent-backed gap repair'};changed+=corrected.changed;}
   unconfirmed+=holes.length-corrected.changed;
  }catch{unconfirmed+=holes.length;}
 });
 return {version:TERRAIN_COVERAGE_VERSION,changed,unconfirmed,method:'local-support-and-same-datum-parent-dem'};
}
// GSI 5 m source where available; use 10 m source if the 5 m tile is incomplete.
// Never merge different height datums in one lattice.
export async function japanTerrain(dir,t,getBytes,{partial=false}={}){
 const pos=tileCenter(t);if(pos.lat<24||pos.lat>46||pos.lon<123||pos.lon>146)return null;
 const folder=resolve(dir,'gsi-dem-v1',key(t));await mkdir(folder,{recursive:true});
 for(const kind of ['dem5a_png','dem_png']){
  try{
   const file=resolve(folder,kind+'.png');
   const decode=b=>decodeTerrain(b,97,'gsi',[0,0,1,1],{allowGsiNoData:true});
   let d;try{d=decode(await checked(file,4*1024*1024));}catch{
    const b=await getBytes(`https://cyberjapandata.gsi.go.jp/xyz/${kind}/14/${t.x}/${t.y}.png`,'cyberjapandata.gsi.go.jp',4*1024*1024);
    d=decode(b);
    // Save valid tiles including documented no-data pixels; do not redownload on each warp.
    await atomic(file,b);await atomic(file+'.sha256',sha(b));
   }
   const available=d.heights.reduce((n,h)=>n+Number(Number.isFinite(h)),0);
   if(!available||(!partial&&available!==d.heights.length))continue;
   return {...d,partial:available!==d.heights.length,datum:'JGD-orthometric',source:'GSI Japan '+(kind==='dem5a_png'?'DEM5A':'DEM10B')+' | https://maps.gsi.go.jp/development/'};
  }catch{}
 }
 return null;
}
export async function runtimeWindow(lat,lon,dir,{explicitDetail=false,getBytes=get,onProgress=()=>{},vectorQuery,globalPhoto=true,vectorBudget=3,ncInvoke}={}){
 const c=tileAt(lat,lon),tiles=neighborhood(c,1),entries=[],warnings=[];let used=0,vectorRequests=0;
 const bounded=async(url,host,max=12*1024*1024)=>{if(host==='tiles.openfreemap.org'&&!explicitDetail)throw Error('Automatic vector network disabled');let lim=host==='tiles.openfreemap.org'?Math.min(max,50_000_000-used):max;if(lim<=0)throw Error('Vector budget');let b=await getBytes(url,host,lim);if(b.length>lim)throw Error('Response limit');if(host==='tiles.openfreemap.org')used+=b.length;return b;};
 // Acquire a bounded official region once per request, not on the game thread.
 if(!ncInvoke&&ncEnabled()){await Promise.all(['fabdem','gba'].map(async kind=>{try{await fetchRegionalNC(dir,c,kind);}catch(e){warnings.push(kind+' auto fallback: '+e.message.split('\n')[0]);}}));}
 // Prefer full-window local FABDEM. Do not average different vertical datums.
 const localDem=new Map();if(ncEnabled())try{for(const t of tiles){const v=await localNC(dir,t,'fabdem',{invoke:ncInvoke});if(!v)break;localDem.set(key(t),v);}if(localDem.size!==tiles.length)localDem.clear();}catch(e){localDem.clear();warnings.push('FABDEM fallback: '+e.message);}
 // Center first; explicit user action downloads a single vector area only.
 const order=[tiles.find(t=>t.dx===0&&t.dy===0),...tiles.filter(t=>t.dx!==0||t.dy!==0)];
 for(let t of order){onProgress({done:entries.length,total:9,tile:key(t)});let d;try{d=await cacheTile(dir,t);}catch{if(explicitDetail&&t.dx===0&&t.dy===0){try{const p=tileCenter(t);await importRegion(p.lat,p.lon,dir,{activate:false,getBytes:bounded});d=await cacheTile(dir,t);}catch(e){warnings.push('Detailed vector unavailable: '+e.message);}}if(!d){try{if(localDem.has(key(t))){const p=tileCenter(t),size=40075016.68557849*Math.cos(p.lat*Math.PI/180)/2**t.z;d={schema:1,source:localDem.get(key(t)).source,tile:t,...p,size,roads:[],buildings:[],land:[],terrain:localDem.get(key(t))};}else d=await terrainOnly(dir,t,bounded);}catch(e){warnings.push(key(t)+': '+e.message);if(t.dx===0&&t.dy===0)throw Error('Destination terrain unavailable: '+e.message);continue;}}}
  if(localDem.has(key(t)))d.terrain=localDem.get(key(t));
  if(!d.roads.length||!d.buildings.some(b=>b.heightProvenance==='overture:height')){try{const v=await vectorTile(dir,t,{query:vectorQuery,allowNetwork:vectorRequests<vectorBudget, onNetwork:()=>{vectorRequests++;}});if(v){if(v.roads.length)d.roads=v.roads;if(v.buildings.length)d.buildings=mergeMappedAppearance(d.buildings,v.buildings,{legacyOpen:d.source==="OpenFreeMap / OpenMapTiles / OpenStreetMap (ODbL)"});d.source=[...new Set([d.source,v.source])].filter(Boolean).join(" | ");}}catch(e){warnings.push('Overture: '+e.message);}}
  // NC building layer is selected independently; never persist it in the Overture cache.
  if(ncEnabled())try{const gba=await localNC(dir,t,'gba',{invoke:ncInvoke});if(gba){const v=convert(t,gba,{type:'FeatureCollection',features:[]}).buildings.filter(b=>b.observedHeight);if(v.length){d.buildings=v.map(b=>({...b,heightProvenance:'gba:height'}));d.source=GBA+' | '+d.source;}}}catch(e){warnings.push('GBA: '+e.message);}
  const folder=resolve(dir,'regions',key(t));await mkdir(folder,{recursive:true});d.photo=false;d.photoDetail=false;d.photoDetailGrid=4;d.photoAttribution='';d.photoEOX=false;d.photoSentinel=false;d.photoGlobal=false;d.photoSwiss=false;d.photoTemporal=false;
  try{jpegSize(await checked(resolve(folder,'photo.jpg'),4*1024*1024));d.photo=true;d.photoAttribution=GSI;}catch{
   // On-demand raster display within Japan only, one center tile per window. Credit GSI and GRUS.
   const pos=tileCenter(t);if(t.dx===0&&t.dy===0&&pos.lat>=24&&pos.lat<=46&&pos.lon>=123&&pos.lon<=146){try{const image=await bounded(`https://cyberjapandata.gsi.go.jp/xyz/seamlessphoto/14/${t.x}/${t.y}.jpg`,'cyberjapandata.gsi.go.jp',4*1024*1024);jpegSize(image);const f=resolve(folder,'photo.jpg');await atomic(f,image);await atomic(f+'.sha256',sha(image));d.photo=true;d.photoAttribution=GSI;}catch(e){warnings.push('GSI photo unavailable: '+e.message);}}
  }
  if(!d.photo&&globalPhoto&&swiss(t)){try{await cachedJpeg(resolve(folder,'swiss-photo.jpg'),swissUrl(t),'wmts.geo.admin.ch',t.dx===0&&t.dy===0?bounded:async()=>{throw Error('Swiss cache only for neighbors');},[256,256]);d.photo=d.photoSwiss=true;d.photoAttribution=SWISS;}catch(e){if(t.dx===0&&t.dy===0)warnings.push('Swiss imagery: '+e.message);}}
  const epochPhoto=globalPhoto?(await activeTemporalGround(dir,t,{enqueue:t.dx===0&&t.dy===0}).catch(()=>null)):null;
  if(!d.photo&&epochPhoto)assignTemporal(d,epochPhoto);
  if(!d.photo&&globalPhoto){try{const f=resolve(folder,'eox-photo.jpg');await cachedJpeg(f,eoxUrl(t),'tiles.maps.eox.at',t.dx===0&&t.dy===0?bounded:async()=>{throw Error('EOX cache only for neighbors');},[256,256]);d.photo=true;d.photoEOX=true;d.photoAttribution=EOX;}catch(e){if(t.dx===0&&t.dy===0)warnings.push('EOX: '+e.message);}}
  if(!d.photo&&globalPhoto){try{const f=resolve(folder,'sentinel-photo.jpg');if(await sentinelTile(f,t,{getBytes:bounded,warp:t.dx===0&&t.dy===0?process.env.NIGHTRELAY_GDALWARP:'',translate:t.dx===0&&t.dy===0?process.env.NIGHTRELAY_GDALTRANSLATE:'',python:t.dx===0&&t.dy===0?process.env.NIGHTRELAY_GEO_PYTHON:''})){d.photo=true;d.photoSentinel=true;d.photoAttribution=SENTINEL;}}catch(e){warnings.push('Sentinel: '+e.message);}}
  if(!d.photo&&globalPhoto&&t.dx===0&&t.dy===0){try{await cachedJpeg(resolve(folder,'global-photo.jpg'),groundUrl(t),'gibs.earthdata.nasa.gov',bounded,[256,256]);d.photo=true;d.photoGlobal=true;d.photoAttribution=NASA;}catch(e){warnings.push('NASA imagery: '+e.message);}}
  // Existing independently exported, explicitly licensed tiles take precedence. Never fetch Google/Bing.
  if(t.dx===0&&t.dy===0){await exportMSFS(dir,t);try{d.photoAttribution=await importExternalDetail(resolve(dir,'external-xyz'),folder,t,jpegSize);d.photo=d.photoDetail=true;d.photoGlobal=false;d.photoSentinel=false;d.photoEOX=false;d.photoSwiss=false;}catch{try{const allowed=swiss(t)||(d.lat>=24&&d.lat<=46&&d.lon>=123&&d.lon<=146);if(!allowed)throw Error('No supported regional aerial provider');try{d.photoAttribution=await loadDetail(folder,t,{grid:16,offline:!explicitDetail,getBytes:bounded,jpegSize});d.photoDetailGrid=16;}catch{try{d.photoAttribution=await loadDetail(folder,t,{grid:8,offline:!explicitDetail,getBytes:bounded,jpegSize});d.photoDetailGrid=8;}catch{d.photoAttribution=await loadDetail(folder,t,{offline:!explicitDetail,getBytes:bounded,jpegSize});}}d.photo=d.photoDetail=true;d.photoGlobal=false;d.photoSentinel=false;d.photoEOX=false;d.photoSwiss=swiss(t);}catch{}}}
  entries.push(d);
 }
 for(const entry of entries){
  const rows=await plateau(dir,entry.tile);
  if(rows.length)Object.assign(entry,fuse(entry,rows,{tile:entry.tile,lat,lon}));
 }
 if(explicitDetail)await loadOpen(dir,c,{lat,lon,seconds:40,megabytes:138}).catch(e=>warnings.push('Open data: '+e.message));
 await mergeOpenWindow(dir,entries,lat,lon);
 const full=entries.length===9,center=entries[0];
 const selection=full?entries:[center],coverage=await checkCoverage(selection,dir,bounded);
 const result=await enrichWindowCorridors(dir,mergeWindow(c,full?1:0,await withDeckMaps(dir,selection)));result.terrain.coverage=coverage;
 result.terrain.source=entries.map(e=>e.terrain.source).filter((v,i,a)=>a.indexOf(v)===i).join(' | ');result.source=entries.map(e=>e.source).filter((v,i,a)=>a.indexOf(v)===i).join(' | ');result.runtimeWarnings=warnings;result.usesNoncommercial=entries.some(e=>e.photoEOX||(e.terrain.datum==='EGM2008'&&/FABDEM/i.test(e.terrain.source??''))||e.buildings.some(b=>b.heightProvenance==='gba:height'));return conditionGround(planCity(result));
}
 const cacheOnly=async()=>{throw Error('cache only');};
 function assignTemporal(d,photo){
  Object.assign(d,{photo:true,photoTemporal:true,photoTemporalHash:photo.sha256,photoFile:'temporal-photo.jpg',photoAttribution:photo.credit,photoEOX:photo.eoxIncluded===true});
 }
 export async function basePhoto(dir,t,d,{getBytes=(u,h,m)=>get(u,h,m,6000),globalPhoto=true,warnings=[]}={}){const folder=resolve(dir,'regions',key(t));await mkdir(folder,{recursive:true});Object.assign(d,{photo:false,photoDetail:false,photoDetailGrid:4,photoAttribution:'',photoEOX:false,photoSentinel:false,photoGlobal:false,photoSwiss:false,photoTemporal:false});if(!globalPhoto)return;
  const p=tileCenter(t),jp=p.lat>=24&&p.lat<=46&&p.lon>=123&&p.lon<=146;
  const choices=[];if(jp)choices.push(['photo.jpg',`https://cyberjapandata.gsi.go.jp/xyz/seamlessphoto/14/${t.x}/${t.y}.jpg`,'cyberjapandata.gsi.go.jp',GSI,'']);
  if(swiss(t))choices.push(['swiss-photo.jpg',swissUrl(t),'wmts.geo.admin.ch',SWISS,'photoSwiss']);
  const temporal=await cachedTemporalGround(dir,t);
  if(temporal&&!jp&&!swiss(t)){assignTemporal(d,temporal);return;}
  choices.push(['eox-photo.jpg',eoxUrl(t),'tiles.maps.eox.at',EOX,'photoEOX']);
  choices.push(['global-photo.jpg',groundUrl(t),'gibs.earthdata.nasa.gov',NASA,'photoGlobal']);
  // Reuse verified world-map imagery instead of requesting the same tile again.
  for(const [name,url,host,credit,flag] of choices){if(temporal&&(flag==='photoEOX'||flag==='photoGlobal')){assignTemporal(d,temporal);return;}const atlasName=flag==='photoEOX'?`eox-14-${t.x}-${t.y}.jpg`:flag==='photoSwiss'?`swiss-14-${t.x}-${t.y}.jpg`:flag===''?`14-${t.x}-${t.y}.jpg`:null;
   try{await cachedJpeg(resolve(folder,name),url,host,cacheOnly,[256,256]);}catch{if(!atlasName)continue;try{let b=await checked(resolve(dir,'map-atlas',atlasName),4*1024*1024);let sz=jpegSize(b);if(sz.w!==256||sz.h!==256)continue;await atomic(resolve(folder,name),b);await atomic(resolve(folder,name)+'.sha256',sha(b));}catch{continue;}}
   d.photo=true;d.photoFile=name;d.photoAttribution=credit;if(flag)d[flag]=true;return;}
  if(temporal){assignTemporal(d,temporal);return;}
  // Reuse already approved Sentinel coverage without adding a cloud request
  // on the warp-critical path. GSI and Swiss detail keep priority.
  const sf=resolve(folder,'sentinel-photo.jpg');
  try{const b=await checked(sf,4*1024*1024);const d0=jpegSize(b);if(d0.w===256&&d0.h===256&&!d.photo){
   d.photo=true;d.photoSentinel=true;d.photoAttribution=SENTINEL;d.photoFile='sentinel-photo.jpg';return;
  }}catch{}
  // The best regional provider and global fallback are independent; at most two live requests.
  const first=choices[0],last=choices.at(-1);for(const choice of first===last?[first]:[first,last]){const [name,url,host,credit,flag]=choice;try{await cachedJpeg(resolve(folder,name),url,host,getBytes,[256,256]);d.photo=true;d.photoFile=name;d.photoAttribution=credit;if(flag)d[flag]=true;return;}catch(e){warnings.push(key(t)+' imagery: '+e.message.split('\n')[0]);}}
 }
// Fast playable window: no bulk dataset download or vector CLI on the critical path.
// Cached and newly fetched photos use the same XYZ coordinates as collision terrain.
export async function quickWindow(lat,lon,dir,{getBytes=(u,h,m)=>get(u,h,m,6000),onProgress=()=>{},vectorLoad=vectorTile,globalPhoto=true,initialDetail=true,centerOnly=false}={}){
 const c=tileAt(lat,lon),all=neighborhood(c,1),center=all.find(t=>!t.dx&&!t.dy),order=[center,...all.filter(t=>t!==center).sort((a,b)=>Math.hypot(a.dx,a.dy)-Math.hypot(b.dx,b.dy))],warnings=[];

 async function load(t){const images={};const surveyTask=japanTerrain(dir,t,getBytes,{partial:true}).catch(()=>null);const gsiTask=surveyTask.then(v=>v&&!v.partial?v:null);const photoTask=basePhoto(dir,t,images,{getBytes,globalPhoto,warnings}).catch(e=>warnings.push(key(t)+' imagery: '+e.message));// Find local roads and buildings while independent elevation and photo I/O
 // is in flight. These two lookups cannot issue network requests.
 const vectorTask=Promise.all([vectorLoad(dir,t,{allowNetwork:false}).catch(()=>null),plateau(dir,t)])
  .then(([ov,survey])=>({value:fuse(ov,survey,{tile:t,lat,lon})}),error=>({error}));
 let d;try{d=await cacheTile(dir,t);}catch{try{const high=centerOnly?await gsiTask:null;if(high){const pos=tileCenter(t);d={schema:1,source:high.source,tile:t,...pos,size:40075016.68557849*Math.cos(pos.lat*Math.PI/180)/2**t.z,roads:[],buildings:[],land:[],terrain:high};}else d=await terrainOnly(dir,t,getBytes);}catch(e){const high=await gsiTask;if(!high){await photoTask;throw e;}const pos=tileCenter(t);d={schema:1,source:high.source,tile:t,...pos,size:40075016.68557849*Math.cos(pos.lat*Math.PI/180)/2**t.z,roads:[],buildings:[],land:[],terrain:high};}}const {value:v,error:vectorError}=await vectorTask;if(vectorError)throw vectorError;if(v){if(v.roads.length)d.roads=v.roads;if(v.buildings.length)d.buildings=mergeMappedAppearance(d.buildings,v.buildings,{legacyOpen:d.source==="OpenFreeMap / OpenMapTiles / OpenStreetMap (ODbL)"});d.source=[...new Set([d.source,v.source])].filter(Boolean).join(' | ');}await photoTask;images.photoBaseAttribution=images.photoAttribution;const folder=resolve(dir,'regions',key(t)),p=tileCenter(t),regional=swiss(t)||(p.lat>=24&&p.lat<=46&&p.lon>=123&&p.lon<=146);
 // Select the finest complete cached atlas, including approved independent MSFS exports.
 for(const grid of [16,8,4]){let credit='';try{credit=await importExternalDetail(resolve(dir,'external-xyz'),folder,t,jpegSize,{grid});}catch{if(regional)try{credit=await loadDetail(folder,t,{grid,offline:true,getBytes,jpegSize});}catch{}}if(credit){Object.assign(images,{photo:true,photoDetail:true,photoDetailGrid:grid,photoAttribution:credit});break;}}
 // Try the already installed MSFS cache only for the foreground center, not a network crawl.
 if(t===center&&initialDetail&&globalPhoto&&!images.photoDetail){const deadline=Date.now()+3000;for(const grid of [16,8,4]){const remaining=deadline-Date.now();if(remaining<250)break;try{if(!await exportMSFS(dir,t,{grid,timeoutMs:remaining}))continue;const credit=await importExternalDetail(resolve(dir,'external-xyz'),folder,t,jpegSize,{grid});Object.assign(images,{photo:true,photoDetail:true,photoDetailGrid:grid,photoAttribution:credit});break;}catch{}}}
 if(t===center&&initialDetail&&globalPhoto&&regional&&!images.photoDetail){try{const credit=await loadDetail(folder,t,{grid:4,timeBudgetMs:6000,getBytes,jpegSize});Object.assign(images,{photo:true,photoDetail:true,photoDetailGrid:4,photoAttribution:credit});}catch(e){warnings.push(key(t)+' detail deferred: '+e.message);}}
 Object.assign(d,images);d.highTerrain=await gsiTask;d.surveyTerrain=await surveyTask;return d;}
 // Center starts first; maximum 3 independent tiles in flight. No silent fabricated terrain.
 const work=centerOnly?[center]:order;const settled=await orderedPool(work,3,load,done=>onProgress({done,total:work.length,stage:'terrain-imagery'}));const entries=[];for(let i=0;i<settled.length;i++){const b=settled[i];if(b.status==='fulfilled')entries.push(b.value);else warnings.push(key(work[i])+': '+String(b.reason?.message??b.reason));}if(!entries.some(e=>key(e.tile)===key(c)))throw Error('Destination terrain unavailable: '+warnings.join('; '));
 const core=entries.find(e=>key(e.tile)===key(c));const allHigh=entries.length===9&&entries.every(e=>e.highTerrain);const complete=allHigh||entries.length===9&&entries.every(e=>e.terrain.datum===core.terrain.datum);const selected=complete?entries:[core];if(selected.every(e=>e.highTerrain)){for(const e of selected)e.terrain=e.highTerrain;}await mergeOpenWindow(dir,selected,lat,lon);const coverage=await checkCoverage(selected,dir,getBytes);let result=await enrichWindowCorridors(dir,mergeWindow(c,complete?1:0,await withDeckMaps(dir,selected),{centerFirst:true}));result.terrain.source=[...new Set(selected.map(e=>e.terrain.source))].join(" | ");// A matching active FABDEM window is already downloaded; preserve its original lattice rather than downgrade to Terrarium.
 if(ncEnabled())try{const active=resolve(dir,'region.json');if((await stat(active)).size>32*1024*1024)throw Error('size');const old=JSON.parse(await readFile(active,'utf8')),dem=old.terrain;if(key(old.tile)===key(c)&&old.window?.width===result.window.width&&Math.abs(old.size-result.size)<.001&&dem?.datum==='EGM2008'&&/FABDEM/i.test(dem.source??'')&&!selected.some(e=>e.openGround)&&!selected.every(e=>e.highTerrain)&&dem.n===result.terrain.n&&dem.heights?.length===dem.n*dem.n&&dem.heights.every(h=>Number.isFinite(h)&&h>=-12000&&h<=10000)&&dem.conditioning?.version!==1){result.terrain={n:dem.n,heights:dem.heights,source:dem.source,datum:dem.datum};}}catch{}
 result=refineCoastalTerrain(result,selected);
 result.terrain.coverage=coverage;result.runtimeWarnings=warnings;result.usesNoncommercial=result.window.tiles.some(t=>t.photoEOX)||(result.terrain.datum==='EGM2008'&&/FABDEM/i.test(result.terrain.source??''))||result.buildings.some(b=>b.heightProvenance==='gba:height');result.sceneStage='terrain-imagery';if(result.buildings.length)nearFirst(result.buildings,c,lat,lon);return conditionGround(planCity(result));
}
// Warm only the new fringe of a cardinal 3x3 move. Never activate a region or fetch bulk/vector data.
export async function prefetchFringe(lat,lon,dir,dx,dy,{getBytes=(u,h,m)=>get(u,h,m,6000),terrainLoad=terrainOnly,highLoad=japanTerrain,photoLoad=basePhoto,warmDetail=photoLoad===basePhoto,driveOnly=false}={}){
 if(!Number.isInteger(dx)||!Number.isInteger(dy)||Math.abs(dx)+Math.abs(dy)!==1)throw Error('Invalid prefetch direction');
 const c=tileAt(lat,lon),n=2**c.z,target={...c,x:(c.x+dx+n)%n,y:c.y+dy};
 const prior=new Set(neighborhood(c,1).map(key));const fringe=neighborhood(target,1).filter(t=>!prior.has(key(t))).sort((a,b)=>Math.abs(a.dx)+Math.abs(a.dy)-Math.abs(b.dx)-Math.abs(b.dy));
 const warnings=[];let ready=0,photos=0;
 for(const t of fringe){try{try{await cacheTile(dir,t);}catch{await terrainLoad(dir,t,getBytes);}ready++;}catch(e){warnings.push(key(t)+' terrain: '+e.message);continue;}
  if(driveOnly)continue;
  // Sequential background requests: never occupy the foreground's three tile slots.
  try{await highLoad(dir,t,getBytes);}catch(e){warnings.push(key(t)+' high terrain: '+e.message);}
  const image={};try{await photoLoad(dir,t,image,{getBytes,warnings});if(image.photo)photos++;}catch(e){warnings.push(key(t)+' imagery: '+e.message);}
 }
 // Base terrain and photos for every fringe tile take precedence. Then warm regional z16, with a bounded pass per tile.
 if(warmDetail&&!driveOnly)for(const t of fringe){const p=tileCenter(t);if(!(swiss(t)||(p.lat>=24&&p.lat<=46&&p.lon>=123&&p.lon<=146)))continue;const folder=resolve(dir,'regions',key(t));try{await mkdir(folder,{recursive:true});await loadDetail(folder,t,{grid:4,timeBudgetMs:6000,getBytes,jpegSize});}catch{}}
 return {ready,photos,total:fringe.length,warnings};
}
if(process.argv[1]&&resolve(process.argv[1])===fileURLToPath(import.meta.url)){
 const [lat,lon,id,mode,dx,dy]=process.argv.slice(2);const dir=resolve(process.env.NIGHTRELAY_WORLD_DIR??'world');
 if(mode==='prefetch'||mode==='prefetch-drive'){const driveOnly=mode==='prefetch-drive';const result=await prefetchFringe(Number(lat),Number(lon),dir,Number(dx),Number(dy),{driveOnly});console.log(JSON.stringify({...result,driveOnly}));if(result.ready!==result.total||(!driveOnly&&result.photos!==result.total))process.exitCode=1;}else{
 if(!/^[a-f0-9]{32}$/i.test(id??'')||!['auto','detail','fast','refresh-scene'].includes(mode))throw Error('Invalid request');
 const out=resolve(dir,'runtime',id+'.json');await mkdir(resolve(dir,'runtime'),{recursive:true});
 try{const t=tileAt(Number(lat),Number(lon));if(mode==='refresh-scene'){const result=await upgradeActiveScene(dir,t,out);console.log(JSON.stringify({ok:true,tile:result.tile,roads:result.roads.length,sceneDetailGeneration:result.sceneDetailGeneration}));}else{await Promise.all([activeTemporalGround(dir,t).catch(()=>{}),activeRoadFixtures(dir,t).catch(()=>{})]);let result=await registeredTunnelRegion(Number(lat),Number(lon)).catch(()=>null)??await (mode==='detail'?runtimeWindow:quickWindow)(Number(lat),Number(lon),dir,{explicitDetail:mode==='detail',centerOnly:mode==='fast',initialDetail:mode==='detail',onProgress:p=>{console.log(JSON.stringify(p));}});let b=sceneBytes(result);await atomic(out,b);console.log(JSON.stringify({ok:true,tile:result.tile,warnings:result.runtimeWarnings}));}}catch(e){await atomic(out+'.error',String(e.message));console.error(e.stack);process.exitCode=1;}
 }
}
