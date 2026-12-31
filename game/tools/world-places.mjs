// Runtime map semantics, not a registry of actual in-game businesses or property rights.
import {readOpen} from './open-earth.mjs';
import {resolve} from 'node:path';
import {readFile,mkdir,stat} from 'node:fs/promises';
import {execFile} from 'node:child_process';
import {promisify} from 'node:util';
import {bounds} from './overture.mjs';
import {atomic,sha,tileAt} from './import-map.mjs';
const run=promisify(execFile), limit=2*1024*1024;
export const CREDIT='Overture Maps Foundation / Places (CDLA-Permissive-2.0, Apache-2.0, CC0); https://docs.overturemaps.org/attribution/';
const groups={police:['police_station','police_department','police'],rail:['train_station','railway_station','subway_station','metro_station'],bus:['bus_stop','bus_station','bus_terminal'],airport:['airport','airfield','airport_terminal'],port:['ferry_terminal','marina','port','harbor'],medical:['hospital','medical_clinic','clinic','pharmacy'],auto:['car_dealership','car_dealer','auto_dealer','auto_repair','car_repair','automotive_repair'],fuel:['gas_station','fuel_station'],parking:['parking_lot','parking_garage','parking'],property:['apartment_building','residential_building','apartment_complex'],retail:['grocery_store','supermarket','convenience_store','shopping_mall','retail_store','department_store','restaurant','fast_food_restaurant','fast_food','coffee_shop','cafe','bakery','hardware_store','home_improvement_store','drugstore','drug_store','clothing_store','bookstore','electronics_store','florist','sporting_goods_store','pizza_restaurant','family_restaurant']};
const roleBy=new Map(Object.entries(groups).flatMap(([role,cats])=>cats.map(c=>[c,role])));
const visitBy=new Map([
 ...groups.parking.map(x=>[x,'parking']), ...['park','public_park','garden','botanical_garden','public_square','plaza'].map(x=>[x,'open-space']),
 ...['scenic_lookout','viewpoint','tourist_attraction','museum','landmark','historical_landmark'].map(x=>[x,'sight'])
]);
const safe=(s,max)=>typeof s==='string'&&s.length<=max&&!/[\u0000-\u001f\u007f-\u009f\u202a-\u202e\u2066-\u2069]/u.test(s);
const mapName=x=>safe(x,120)&&x.trim()?x.trim():'';
const validTile=t=>t?.z===14&&Number.isInteger(t.x)&&Number.isInteger(t.y)&&t.x>=0&&t.x<16384&&t.y>=0&&t.y<16384;
function inside(t,lon,lat){try{let p=tileAt(lat,lon);return p.x===t.x&&p.y===t.y;}catch{return false;}}
export function classifyPlaces(t,collection){if(!validTile(t)||collection?.type!=='FeatureCollection'||!Array.isArray(collection.features)||collection.features.length>100000)throw Error('Place input');const rows=new Map(),labels=new Map(),labelConflicts=new Set(),conflicts=new Set();
 for(const f of collection.features){const p=f?.properties??{},id=f?.id??p.id,xy=f?.geometry?.coordinates;if(!safe(id,160)||!id||f?.geometry?.type!=='Point'||!Array.isArray(xy)||xy.length<2||!inside(t,xy[0],xy[1])||p.operating_status==='permanently_closed'||(p.confidence!=null&&(!Number.isFinite(p.confidence)||p.confidence<.6||p.confidence>1)))continue;
  const primary=p.taxonomy?.primary??p.categories?.primary??p.basic_category;const candidates=[primary,p.basic_category,...(Array.isArray(p.taxonomy?.hierarchy)?p.taxonomy.hierarchy.slice(0,16).reverse():[])];const category=candidates.find(c=>roleBy.has(c));const name=mapName(p.names?.primary);
  if(name){const previous=labels.get(id),label={id,name,lon:xy[0],lat:xy[1]};const visit=visitBy.get(candidates.find(c=>visitBy.has(c)));if(visit)label.visitKind=visit;if(previous&&(previous.name!==name||previous.lat!==label.lat||previous.lon!==label.lon||previous.visitKind!==label.visitKind))labelConflicts.add(id);else if(!previous)labels.set(id,label);}
  if(!category)continue;
  // Do not infer roles from business names, alternate tags or private addresses.
  const item={id,lon:xy[0],lat:xy[1],category:primary&&safe(primary,120)?primary:category,role:roleBy.get(category),name,confidence:Number.isFinite(p.confidence)?p.confidence:null,accessVerified:false};
  if(rows.has(id)){const old=rows.get(id);if(old.lon!==item.lon||old.lat!==item.lat||old.role!==item.role)conflicts.add(id);}else rows.set(id,item);
 }
 return {schema:1,visitRevision:1,retailRevision:1,tile:t,source:CREDIT,places:[...rows.values()].filter(r=>!conflicts.has(r.id)).sort((a,b)=>a.id.localeCompare(b.id)).slice(0,2048),mapLabels:[...labels.values()].filter(r=>!labelConflicts.has(r.id)&&!conflicts.has(r.id)).sort((a,b)=>a.id.localeCompare(b.id)).slice(0,1536)};
}
export async function placeTile(dir,t,config={}){
 const atlas=await readOpen(dir,t);
 let source;
 try{source=await basePlaceTile(dir,t,config);}catch(e){if(!atlas?.places?.length)throw e;}
 if(!atlas?.places.length)return source;
 const rows=atlas.places.flatMap(p=>Array.isArray(p.geo)&&p.geo.every(Number.isFinite)&&p.name?[{
  type:'Feature',id:'open-'+p.openSource+'-'+sha(Buffer.from(JSON.stringify([p.geo,p.name]))).slice(0,22),
  geometry:{type:'Point',coordinates:p.geo},properties:{names:{primary:p.name},basic_category:p.kind}}]:[]);
 const open=classifyPlaces(t,{type:'FeatureCollection',features:rows});
 const combine=(a,b,n)=>{
  const kept=[],seen=new Set();
  for(const row of [...(a??[]),...(b??[])]){
   const k=[row.name,Math.round(row.lon*10000),Math.round(row.lat*10000)].join('|');
   if(!seen.has(k))kept.push(row);seen.add(k);
   if(kept.length>=n)break;
  }
  return kept;
 };
 return {...(source??open),openCredits:atlas.credits,mapLabels:combine(source?.mapLabels,open.mapLabels,1536),places:combine(source?.places,open.places,2048)};
}
async function basePlaceTile(dir,t,{cli=process.env.NIGHTRELAY_OVERTURE_CLI,python=process.env.NIGHTRELAY_GEO_PYTHON,query,allowNetwork=process.env.NIGHTRELAY_OFFLINE!=='1',now=Date.now()}={}){if(!validTile(t))throw Error('Place tile');const folder=resolve(dir,'places-v1'),file=resolve(folder,`14-${t.x}-${t.y}.json`);let cached=null;
 try{const s=await stat(file);if(s.size>limit||s.size<=0)throw Error('size');const b=await readFile(file);if(sha(b)!==(await readFile(file+'.sha256','utf8')).trim())throw Error('hash');const d=JSON.parse(b);if(d.schema!==1||d.tile?.x!==t.x||d.tile?.y!==t.y||d.tile?.z!==14||d.source!==CREDIT||!Array.isArray(d.places)||d.places.length>2048)throw Error('schema');if(d.mapLabels!==undefined&&(!Array.isArray(d.mapLabels)||d.mapLabels.length>1536))throw Error('labels');cached=d;if((d.visitRevision===1&&d.retailRevision===1&&d.mapLabels!==undefined&&now-s.mtimeMs<86400000)||!allowNetwork)return d;}catch{}
 const {overtureCommand,overtureDownload}=await import('./overture.mjs');
 if(!allowNetwork||(!query&&!overtureCommand({cli,python})))return cached;
 try{const c=query?await query('place',bounds(t)):await overtureDownload('place',bounds(t),{cli,python});const d=classifyPlaces(t,c),b=Buffer.from(JSON.stringify(d));if(b.length>limit)throw Error('Place output limit');await mkdir(folder,{recursive:true});await atomic(file,b);await atomic(file+'.sha256',sha(b));return d;}catch(e){if(cached)return cached;throw e;}
}
