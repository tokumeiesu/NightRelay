import {mobilityNetwork} from './mobility-network.mjs';
import {ROAD_PASSAGE_VERSION} from './traffic-structures.mjs';
import {graphFromSegments} from './traffic-graph.mjs';
import {trafficSeeds} from './traffic-sim.mjs';
import {addTrafficPage,saveTrafficPage} from './traffic-pages.mjs';
import {TRAFFIC_LANE_VERSION} from './traffic-lanes.mjs';
import {sourceHeight} from './observed-volume.mjs';
import {roadParts,clippedRoad} from './city-rules.mjs';
import {roadName} from './drive-book.mjs';
// Official Overture CLI reads GeoParquet via STAC, not the inspection PMTiles service.
import {execFile} from 'node:child_process';
import {promisify} from 'node:util';
import {tileCenter,clipRoad} from './window.mjs';
import {readFile,mkdir,stat} from 'node:fs/promises';
import {existsSync} from 'node:fs';
import {resolve} from 'node:path';
import {sha,atomic} from './import-map.mjs';
const run=promisify(execFile), credit='OpenStreetMap contributors / Overture Maps Foundation (ODbL); https://docs.overturemaps.org/attribution/';
// Prefer an explicit CLI binary when present; otherwise invoke the Python
// module directly so relocated bundles never break on hardcoded venv shims.
export function overtureCommand({cli=process.env.NIGHTRELAY_OVERTURE_CLI,python=process.env.NIGHTRELAY_GEO_PYTHON}={}){
 if(cli&&existsSync(cli))return {exe:cli,prefix:[]};
 if(python&&existsSync(python))return {exe:python,prefix:['-B','-m','overturemaps']};
 return null;
}
export async function overtureDownload(type,bbox,{cli=process.env.NIGHTRELAY_OVERTURE_CLI,python=process.env.NIGHTRELAY_GEO_PYTHON,timeout=45000}={}){
 const cmd=overtureCommand({cli,python});
 if(!cmd)throw Error('Overture client unavailable');
 const {stdout}=await run(cmd.exe,[...cmd.prefix,'download','--bbox='+bbox.join(','),'-f','geojson','--type='+type],{timeout,maxBuffer:24*1024*1024,windowsHide:true,env:{...process.env,PYTHONDONTWRITEBYTECODE:'1'}});
 return JSON.parse(stdout);
}
import {hasSourceVolume} from './window.mjs';
export const APPEARANCE_VERSION=5;
const licensedOutline='overture-licensed-outline-v1';
// Backfill trusted footprints in checked old worker caches without downloading
// the tile again. A map label, satellite pixel or synthetic row is not evidence.
const verifiedOutlines=d=>d?.source===credit?{...d,buildings:d.buildings.map(b=>
 b.id&&typeof b.id==='string'&&b.id.length<=160&&!b.heightProvenance&&b.observedHeight==null&&!(b.minHeight>0||b.minFloor>0)?
 {...b,cityFootprintEvidence:licensedOutline}:b)}:d;
function buildingMapLabel(t,ring,size,n,id){
 if(typeof n!=='string'||n.length>120||!n.trim()||/[\u0000-\u001f\u007f-\u009f\u202a-\u202e\u2066-\u2069]/u.test(n)||typeof id!=='string'||!id||id.length>160)return undefined;
 // Pick an interior scanline segment, not a vertex mean that can land
 // outside a concave building. Tile clipping is for label placement only.
 const min=Math.max(-size/2,Math.min(...ring.map(q=>q[1]))),max=Math.min(size/2,Math.max(...ring.map(q=>q[1])));
 let best=null;
 for(const f of [.5,.37,.63]){
  const y=min+(max-min)*f, hits=[];
  for(let i=0;i<ring.length;i++){
   const a=ring[i],b=ring[(i+1)%ring.length];
   if((a[1]>y)!==(b[1]>y))hits.push(a[0]+(b[0]-a[0])*(y-a[1])/(b[1]-a[1]));
  }
  hits.sort((a,b)=>a-b);
  for(let i=0;i+1<hits.length;i+=2){const a=Math.max(-size/2,hits[i]),b=Math.min(size/2,hits[i+1]);if(b-a>.5&&(!best||b-a>best.width))best={x:(a+b)/2,y,width:b-a};}
 }
 if(!best)return undefined;
 const tiles=2**t.z,lat=Math.atan(Math.sinh(Math.PI*(1-2*(t.y+.5+best.y/size)/tiles)))*180/Math.PI;
 const lon=((t.x+.5+best.x/size)/tiles*360+360)%360-180;
 return {name:n.trim(),id,lat,lon};
}
const empty={type:'FeatureCollection',features:[]};
const sizeLimit=24*1024*1024;
export function colorHex(c){if(typeof c!=='string'||!/^#(?:[0-9a-f]{3}|[0-9a-f]{6})$/i.test(c))return undefined;return c.length===4?'#'+[...c.slice(1)].map(x=>x+x).join('').toLowerCase():c.toLowerCase();}
const appearance=a=>({facadeColor:colorHex(a.facade_color),roofColor:colorHex(a.roof_color),facadeMaterial:a.facade_material,roofMaterial:a.roof_material,minHeight:a.min_height,minFloor:a.min_floor});
const STRUCTURE_VERSION=1;
const walking={footway:2.4,pedestrian:3.5,steps:2.2,path:2,cycleway:2.6};
const widths={motorway:12,trunk:11,primary:10,secondary:9,tertiary:8,residential:6,living_street:5,unclassified:6,service:4.3,track:4};
export function bounds(t){let n=2**t.z,lat=y=>Math.atan(Math.sinh(Math.PI*(1-2*y/n)))*180/Math.PI;return [t.x/n*360-180,lat(t.y+1),(t.x+1)/n*360-180,lat(t.y)];}
export function convert(t,building,segment){let n=2**t.z,p=tileCenter(t),size=40075016.68557849*Math.cos(p.lat*Math.PI/180)/n,roads=[],buildings=[];
 const point=q=>{if(!Array.isArray(q)||q.length<2||!Number.isFinite(q[0])||!Number.isFinite(q[1])||Math.abs(q[1])>=85.052||Math.abs(q[0])>180)throw Error('Invalid coordinate');let x=(q[0]+180)/360*n-t.x-.5;x-=Math.round(x/n)*n;let y=(1-Math.asinh(Math.tan(q[1]*Math.PI/180))/Math.PI)*.5*n-t.y-.5;return [x*size,y*size];};
 const features=d=>{if(d?.type!=='FeatureCollection'||!Array.isArray(d.features)||d.features.length>100000)throw Error('Invalid Overture collection');return d.features;};
 for(let f of features(segment)){let a=f.properties??{},g=f.geometry;if(a.subtype!=='road'||!g||(!Object.hasOwn(widths,a.class)&&!Object.hasOwn(walking,a.class)))continue;for(let line of g.type==='LineString'?[g.coordinates]:g.type==='MultiLineString'?g.coordinates:[]){try{for(let part of roadParts(line.map(point),a)){if(roads.length>=20000)break;const walk=walking[a.class];if(part.underConstruction||(walk&&(!part.bridge||!part.bridgeEvidence)))continue;let c=clipRoad(part.a,part.b,size/2);if(c&&Math.hypot(c[0][0]-c[1][0],c[0][1]-c[1][1])>.05){const rn=roadName(a),sid=typeof f.id==='string'?f.id:typeof a.id==='string'?a.id:undefined;roads.push({...clippedRoad(part,c),width:walk??widths[a.class],class:a.class,...(rn?{roadName:rn}:{}),...(sid?{segId:sid}:{})});}}}catch{}}}
 for(let f of features(building)){let g=f.geometry,a=f.properties??{};if(!g||a.is_underground===true)continue;for(let poly of g.type==='Polygon'?[g.coordinates]:g.type==='MultiPolygon'?g.coordinates:[]){if(!poly?.[0]||poly.length!==1)continue;try{let ring=poly[0].map(point);if(ring.length>256||ring.length<4)continue;if(ring[0].every((v,i)=>v===ring.at(-1)[i]))ring.pop();let cx=ring.reduce((v,q)=>v+q[0],0)/ring.length,cy=ring.reduce((v,q)=>v+q[1],0)/ring.length;if(Math.abs(cx)>=size/2||Math.abs(cy)>=size/2)continue;let area=ring.reduce((v,q,i)=>v+q[0]*ring[(i+1)%ring.length][1]-q[1]*ring[(i+1)%ring.length][0],0);if(Math.abs(area)<1)continue;if(area<0)ring.reverse();buildings.push({id:typeof f.id==='string'?f.id:typeof a.id==='string'?a.id:undefined,ring,mapLabel:buildingMapLabel(t,ring,size,a.names?.primary,typeof f.id==='string'?f.id:a.id),...sourceHeight(a),...appearance(a),height:Math.max(3,Math.min(300,Number(a.height)||Number(a.num_floors)*3||6)),roofShape:a.roof_shape,roofHeight:a.roof_height,roofOrientation:a.roof_orientation,roofDirection:a.roof_direction,cityFootprintEvidence:licensedOutline,floors:a.num_floors,use:a.class??a.subtype});}catch{}}}
 // Dense tiles may exceed the cap before the first height-bearing feature.
 if(buildings.length>10000){
  buildings.sort((a,b)=>Number(hasSourceVolume(b))-Number(hasSourceVolume(a)));
  buildings.length=10000;
 }
 return {roads,buildings,source:credit};}
export async function vectorTile(dir,t,{cli=process.env.NIGHTRELAY_OVERTURE_CLI,python=process.env.NIGHTRELAY_GEO_PYTHON,query,allowNetwork=true,onNetwork=()=>{},onGeometry=async()=>{}}={}){const folder=resolve(dir,'overture-vectors-v3'),file=resolve(folder,`${t.z}-${t.x}-${t.y}.json`);await mkdir(folder,{recursive:true});let cached=null,foreground=null;const fg=file+'.buildings.json';const hasClient=Boolean(overtureCommand({cli,python})||query);
 const readForeground=async()=>{try{const st=await stat(fg);if(!st.isFile()||st.size>sizeLimit||Date.now()-st.mtimeMs>7*86400000)return null;const b=await readFile(fg);if(b.length>sizeLimit||sha(b)!==(await readFile(fg+'.sha256','utf8')).trim())return null;const a=JSON.parse(b);return a.schema===1&&a.appearanceVersion===APPEARANCE_VERSION&&a.geometryOnly===true&&Array.isArray(a.buildings)&&a.buildings.length<=10000&&a.roads?.length===0&&a.source===credit?a:null;}catch{return null;}};
 try{let b=await readFile(file);if(b.length>24*1024*1024||sha(b)!==(await readFile(file+'.sha256','utf8')).trim())throw Error('Cache hash');let d=JSON.parse(b);if(d.schema!==1||!Array.isArray(d.roads)||!Array.isArray(d.buildings))throw Error('Schema');cached=d;await addTrafficPage(file+'.traffic.json');if(allowNetwork&&hasClient){if(d.structureVersion!==STRUCTURE_VERSION&&d.roads.length)throw Error('Structure refresh');try{let g=await readFile(file+'.traffic.json');if(g.length>24*1024*1024||sha(g)!==(await readFile(file+'.traffic.json.sha256','utf8')).trim()||!((graph)=>graph.laneVersion===TRAFFIC_LANE_VERSION&&graph.passageVersion===ROAD_PASSAGE_VERSION)(JSON.parse(g)))throw Error('Traffic upgrade');let mobility=await readFile(file+'.mobility.json');if(mobility.length>24*1024*1024||sha(mobility)!==(await readFile(file+'.mobility.json.sha256','utf8')).trim()||JSON.parse(mobility).mobilityVersion!==2)throw Error('Mobility cache refresh');}catch{throw Error('Traffic cache refresh');}}if(allowNetwork&&hasClient&&(d.appearanceVersion!==APPEARANCE_VERSION)){
  // Refresh only the building attributes; preserve the existing road/traffic/mobility caches.
  try{const q=query??((type,bbox)=>overtureDownload(type,bbox,{cli,python}));const b=convert(t,await q('building',bounds(t)),{type:'FeatureCollection',features:[]}).buildings;const next={...d,buildings:b,appearanceVersion:APPEARANCE_VERSION};const bytes=Buffer.from(JSON.stringify(next));if(bytes.length>24*1024*1024)throw Error('Appearance cache limit');await atomic(file,bytes);await atomic(file+'.sha256',sha(bytes));return next;}catch(e){console.warn('Building appearance refresh deferred: '+e.message);}
 }return verifiedOutlines(d);}catch{}if(!allowNetwork||!hasClient){foreground=await readForeground();if(foreground)return verifiedOutlines(foreground);try{let old=resolve(dir,'overture-vectors',`${t.z}-${t.x}-${t.y}.json`),b=await readFile(old);if(b.length>24*1024*1024||sha(b)!==(await readFile(old+'.sha256','utf8')).trim())return null;let d=JSON.parse(b);return d.schema===1&&Array.isArray(d.roads)&&Array.isArray(d.buildings)?d:null;}catch{return null;}}
 onNetwork();
 const fetchType=query??((type,bbox)=>overtureDownload(type,bbox,{cli,python}));
 const bbox=bounds(t);
 const roadsTask=Promise.resolve().then(()=>fetchType('segment',bbox)).then(roads=>({roads}),error=>({error}));
 const geometryTask=(async()=>{
  if(cached)return verifiedOutlines(cached);
  foreground=await readForeground();
  if(foreground)return verifiedOutlines(foreground);
  const rows=convert(t,await fetchType('building',bbox),empty).buildings;
  const doc={schema:1,appearanceVersion:APPEARANCE_VERSION,geometryOnly:true,source:credit,roads:[],buildings:rows};
  const b=Buffer.from(JSON.stringify(doc));
  if(b.length>sizeLimit)throw Error('Foreground building cache size');
  // Capture the earliest valid geometry separately. An interrupted road
  // response cannot erase it or claim that mobility/traffic is ready.
  await atomic(fg,b);await atomic(fg+'.sha256',sha(b));
  return doc;
 })().then(async doc=>{
  try{await onGeometry(doc)}catch(e){console.warn('Foreground building publish: '+e.message.slice(0,100))}
  return {doc};
 },error=>({error}));
 const [{roads,error:roadError},{doc,error:geometryError}]=await Promise.all([roadsTask,geometryTask]);
 if(roadError){
  console.warn('Road completion deferred: '+roadError.message.slice(0,120));
  if(doc)return doc;
  throw roadError;
 }
 if(geometryError){
  console.warn('Building completion deferred: '+geometryError.message.slice(0,120));
  // Keep the result explicitly partial. A subsequent scene may still obtain heights.
  return {schema:1,appearanceVersion:APPEARANCE_VERSION,...convert(t,empty,roads),geometryIncomplete:true};
 }
 const d=cached?.structureVersion===STRUCTURE_VERSION?cached:{...doc,geometryOnly:false,structureVersion:STRUCTURE_VERSION,roads:convert(t,empty,roads).roads};
 // Separate observed rail, water and dedicated footway geometry.
 try{let network=Buffer.from(JSON.stringify(mobilityNetwork(roads)));if(network.length<=24*1024*1024){await atomic(file+'.mobility.json',network);await atomic(file+'.mobility.json.sha256',sha(network));}}catch(e){console.warn('Mobility topology skipped: '+e.message);}
 // Publish a separate graph so existing mesh cache readers remain compatible.
 try{let topology=graphFromSegments(roads);topology.simulationLinks=trafficSeeds(topology);let graph=Buffer.from(JSON.stringify(topology));if(graph.length<=24*1024*1024){await atomic(file+'.traffic.json',graph);await atomic(file+'.traffic.json.sha256',sha(graph));await saveTrafficPage(file+'.traffic.json',topology,sha(graph)).catch(()=>{});}}catch(e){console.warn('Traffic topology skipped: '+e.message);}if(d===cached)return d;let b=Buffer.from(JSON.stringify(d));if(b.length>24*1024*1024)throw Error('Vector output limit');await atomic(file,b);await atomic(file+'.sha256',sha(b));return d;}
