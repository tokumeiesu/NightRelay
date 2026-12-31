import {sceneBytes} from './scene-envelope.mjs';
import {readOpen,loadOpen,refreshIn,mergeOpen,assetRows,attachModels} from './open-earth.mjs';
import {loadDeckMap,alignDecks} from './mapped-decks.mjs';
import {connectRoads} from './road-structures.mjs';
import {planArchitecture} from './architecture.mjs';
import {activeRoadFixtures} from './road-fixtures.mjs';
// Current-area enrichment without replacing terrain or using public vector tile scraping.
import {plateau,fuse,nearFirst} from './plateau.mjs';
import {resolve} from 'node:path';
import {fileURLToPath} from 'node:url';
import {readFile,stat,mkdir,readdir} from 'node:fs/promises';
import {tileAt,atomic,sha} from './import-map.mjs';
import {vectorTile,convert} from './overture.mjs';
import {TRAFFIC_LANE_VERSION} from './traffic-lanes.mjs';
import {placeTile} from './world-places.mjs';
import {localNC,ncEnabled,GBA,fetchRegionalNC} from './nc-data.mjs';
import {neighborhood,tileCenter,triangulate} from './window.mjs';
export async function ensureRoads(dir,t,opts={}){return await vectorTile(dir,t,opts);}
// A successful geometry cache alone is not proof that traffic/mobility sidecars exist.
export async function worldRoads(dir,t,opts={}){await activeRoadFixtures(dir,t).catch(()=>{});const d=await ensureRoads(dir,t,opts);if(!d)return false;const base=resolve(dir,'overture-vectors-v3',`${t.z}-${t.x}-${t.y}.json`);for(const [suffix,field,expected] of [['.traffic.json','laneVersion',TRAFFIC_LANE_VERSION],['.mobility.json','mobilityVersion',2]]){try{const f=base+suffix,b=await readFile(f);if(b.length>24*1024*1024||sha(b)!==(await readFile(f+'.sha256','utf8')).trim()||JSON.parse(b)[field]!==expected)return false;}catch{return false;}}return true;}

export async function gbaRevision(dir){try{let root=resolve(dir,'noncommercial','gba');let names=(await readdir(root)).filter(n=>n.endsWith('.sqlite')&&!n.startsWith('.')).sort();let parts=[];for(let n of names){let s=await stat(resolve(root,n));if(s.isFile())parts.push([n,s.size,s.mtimeMs]);}return sha(Buffer.from(JSON.stringify(parts)));}catch{return '';}}
export async function buildingUpdates(dir,c,w,{load=localNC}={}){if(!ncEnabled()||![1,3,5].includes(w))return [];let p=tileCenter(c),size=40075016.68557849*Math.cos(p.lat*Math.PI/180)/2**c.z,out=[];for(let t of neighborhood(c,(w-1)/2)){let data=await load(dir,t,'gba');if(!data)continue;let s=40075016.68557849*Math.cos(tileCenter(t).lat*Math.PI/180)/2**c.z;let b=convert(t,data,{type:'FeatureCollection',features:[]}).buildings.filter(x=>x.observedHeight);let section=(t.dy+(w-1)/2)*w+t.dx+(w-1)/2;let buildings=[];for(let x of b){let poly=triangulate(x.ring.map(q=>[(q[0]/s+t.dx)*size,(q[1]/s+t.dy)*size]));if(poly)buildings.push({...x,...poly,heightProvenance:'gba:height',tileSection:section});if(buildings.length>=10000)break;}if(buildings.length){planArchitecture(buildings,[],{tile:c,span:size,width:w});out.push({section,buildings});}}return out;}
// One section at a time, independent of terrain loading and NC regional downloads.
export async function sceneSection(dir,c,w,section,{load=vectorTile,measure=plateau,onPreview,lat,lon}={}){
 if(![1,3,5].includes(w)||!Number.isInteger(section)||section<0||section>=w*w)throw Error('Invalid scene section');
 const t=neighborhood(c,(w-1)/2).find(t=>(t.dy+(w-1)/2)*w+t.dx+(w-1)/2===section);
 const scale=q=>40075016.68557849*Math.cos(tileCenter(q).lat*Math.PI/180)/2**q.z,s=scale(c),local=scale(t),point=p=>[(p[0]/local+t.dx)*s,(p[1]/local+t.dy)*s];
 const deckMap=await loadDeckMap(dir,t);
 let atlas=await readOpen(dir,t);
 const openTask=load===vectorTile?loadOpen(dir,t,{cached:atlas,lat,lon,seconds:(t.dx||t.dy)?32:62,megabytes:(t.dx||t.dy)?94:184}).catch(()=>atlas):Promise.resolve(atlas);
 function snapshot(base,rows,stage){
  const d=mergeOpen(fuse(base,rows,{tile:t,lat,lon,patch:!!atlas}),atlas,{lat,lon});
  if(!d)return {ready:false,section,stage};

  const buildings=[];
  for(const b of d.buildings){
   if(!b.observedHeight&&!['overture-licensed-outline-v1','open-geodata-outline-v1'].includes(b.cityFootprintEvidence))continue;
   const poly=triangulate(b.ring.map(point));
   if(poly)buildings.push({...b,...poly,...(b.openAnchor?{openAnchor:point(b.openAnchor),openScale:s/local}:{}),tileSection:section});
   if(buildings.length>=10000)break;
  }
  const roads=connectRoads(alignDecks(d.roads.slice(0,20000),local,deckMap,[0,0],{split:true}).map(r=>({...r,a:point(r.a),b:point(r.b),tileSection:section})),{tiles:[{...t,ix:section%w,iy:Math.floor(section/w)}],size:s,width:w,buildings,retainTubes:true});
  planArchitecture(buildings,roads,{tile:c,span:s,width:w});
  if(buildings.length)nearFirst(buildings,c,lat,lon);
  const evidence=d.buildings.length||roads.length||d.openRevision?sha(Buffer.from(JSON.stringify([d.buildings,d.roads,d.openRevision]))):'';
  const mapLabels=(base?.buildings??[]).map(b=>b.mapLabel).filter(Boolean).slice(0,512);
  const openAssets=assetRows(d.openAssets,t,s,w);
  return {ready:true,section,stage,roads,buildings,mapLabels,evidence,source:d.source,
    openRevision:d.openRevision,openCity:d.openCity,openRoad:d.openRoad,openPending:!!(atlas&&!atlas.complete),openNext:refreshIn(atlas),openSources:d.openSources,openDetail:d.openDetail,openAssets,openGround:atlas?.terrain&&{token:atlas.terrain.token,side:atlas.terrain.side,datum:atlas.terrain.datum,source:atlas.terrain.sources[0]?.source,pitch:Math.max(atlas.size/(atlas.terrain.side-1),Math.min(...atlas.terrain.sources.map(v=>v.resolution))),surveyPitch:atlas.terrain.sources.map(v=>v.resolution)},
    ...(d.plateau?{plateau:true}:{}),incomplete:!!(d.geometryOnly||d.geometryIncomplete)};
 }
 const actual=load===vectorTile;
 const offline=process.env.NIGHTRELAY_OFFLINE==='1'||['offline','local'].includes(process.env.NIGHTRELAY_OPEN_EARTH);
 const outcomes=p=>p.catch(e=>{if(!actual&&!onPreview)throw e;return null});
 let oldBase=null,oldSurvey=[],sent=false;
 async function preview(base,rows,stage){
  if(!onPreview||sent)return;
  const preview=snapshot(base,rows,stage);
  if(!preview.ready||!preview.evidence)return;
  // Only one early publish. Don't replace it with a different source while
  // the native thread is decoding it; the final result can refine it later.
  sent=true;
  try{await onPreview(preview);}catch(e){console.warn('Early scene publish: '+e.message.slice(0,100))}
 }
 if(onPreview){
  [oldBase,oldSurvey]=await Promise.all([
   outcomes(Promise.resolve().then(()=>load(dir,t,{allowNetwork:false}))),
   outcomes(Promise.resolve().then(()=>measure(dir,t,false))).then(r=>r??[])
  ]);
  await preview(oldBase,oldSurvey,'verified-cache');
 }
 const baseTask=outcomes(Promise.resolve().then(()=>load(dir,t,{allowNetwork:!offline,onGeometry:b=>preview(b,oldSurvey,'source-buildings')}))
  .then(async b=>{await preview(b,oldSurvey,'source-vectors');return b}));
 const surveyTask=(actual||onPreview?outcomes(Promise.resolve().then(()=>measure(dir,t,!offline))):Promise.resolve([]))
  .then(async q=>{const rows=q??oldSurvey;await preview(oldBase,rows,'source-survey');return rows});
 const [base,rows,fresh]=await Promise.all([baseTask,surveyTask,openTask]);
 if(fresh?.features?.length&&fresh.revision!==atlas?.revision)await activeRoadFixtures(dir,t).catch(()=>{});
 atlas=fresh??atlas;
 const result=snapshot(base??oldBase,rows,'complete');
 if(result.ready&&atlas){
  const bytes=Buffer.byteLength(JSON.stringify(result));
  if(bytes<22800000)await attachModels(dir,[...result.buildings,...result.openAssets],Math.min(3100000,Math.floor((22800000-bytes)*.7)));
 }
 return result;
}
if(process.argv[1]&&resolve(process.argv[1])===fileURLToPath(import.meta.url)){let [mode,lat,lon,id,width,known="-"]=process.argv.slice(2);if(!['roads','gba','scene','places'].includes(mode)||!(/^[a-f0-9]{32}$/i.test(id)))throw Error('Invalid enrichment request');let dir=resolve(process.env.NIGHTRELAY_WORLD_DIR??'world'),t=tileAt(Number(lat),Number(lon)),out=resolve(dir,'runtime',id+'.enrich.json');await mkdir(resolve(dir,'runtime'),{recursive:true});if(mode==='scene'){const publish=async(result,file)=>{const b=sceneBytes(result,24*1024*1024);await atomic(file,b);};
 const result=await sceneSection(dir,t,Number(width),Number(known),{onPreview:r=>publish(r,out+'.preview'),lat:Number(process.argv[8]??lat),lon:Number(process.argv[9]??lon)});await publish(result,out);}else if(mode==='roads'){let ready=await worldRoads(dir,t);await atomic(out,JSON.stringify({mode,ready,tile:t}));}else if(mode==='places'){const [d,known]=await Promise.all([placeTile(dir,t).catch(()=>null),vectorTile(dir,t,{allowNetwork:false}).catch(()=>null)]);const buildingLabels=(known?.buildings??[]).map(b=>b.mapLabel).filter(Boolean).slice(0,512);await atomic(out,JSON.stringify(d?{...d,buildingLabels,mode,ready:true}:{mode,ready:false,tile:t}));}else{try{await fetchRegionalNC(dir,t,'gba');}catch(e){console.warn('GBA fetch retry: '+e.message);}let revision=await gbaRevision(dir),updates=revision&&revision!==known?await buildingUpdates(dir,t,Number(width)):[],b=Buffer.from(JSON.stringify({mode,revision,tile:t,width:Number(width),updates,source:GBA}));if(b.length>24*1024*1024)throw Error('Enrichment limit');await atomic(out,b);}}
