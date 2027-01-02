// Documented official GSI photo-centre point tiles (not metres or camera poses).
// This inventory must not register photos, synthesize angles, or supply depth.
import {isJapanPhoto} from './jp-photo-region.mjs';
import {readFile,mkdir,stat} from 'node:fs/promises';
import {resolve} from 'node:path';
import {atomic,sha} from './import-map.mjs';
import {tileCenter} from './window.mjs';
const HOST='cyberjapandata.gsi.go.jp', LIMIT=262144, AGE=7*864e5;
const source='GSI original-photo centres (catalogue only) | https://maps.gsi.go.jp/development/ichiran.html';
const flights=new Map();
const check=t=>t?.z===14&&[t.x,t.y].every(v=>Number.isInteger(v)&&v>=0&&v<16384);
const photoId=n=>Number.isInteger(n)&&n>0&&n<=10000000;
function decode(bytes){
 if(!Buffer.isBuffer(bytes)||bytes.length>LIMIT)throw Error('GSI catalogue size');
 const j=JSON.parse(new TextDecoder('utf-8',{fatal:true}).decode(bytes));
 if(j?.type!=='FeatureCollection'||!Array.isArray(j.features)||j.features.length>1600)throw Error('GSI catalogue format');
 return j.features.flatMap(f=>{
  const q=f?.properties,g=f?.geometry;
  const d=q?.['撮影年月日'],alt=q?.['撮影高度'],scale=q?.['撮影縮尺'];
  if(!photoId(q?.ID)||q?.['撮影計画機関']!=='国土地理院'||q?.['カラー種別']!=='カラー'||
     typeof d!=='string'||!/^\d{4}-\d{2}-\d{2}$/.test(d)||!Number.isFinite(Date.parse(d))||
     !Number.isFinite(alt)||alt<80||alt>14000||!Number.isFinite(scale)||scale<2000||scale>100000||
     g?.type!=='Point'||!Array.isArray(g.coordinates)||g.coordinates.length!==2||
     !g.coordinates.every(Number.isFinite)||Math.abs(g.coordinates[0])>180||Math.abs(g.coordinates[1])>90)return [];
  return [{id:q.ID,date:d,altitudeM:alt,scale,longitude:g.coordinates[0],latitude:g.coordinates[1]}];
 });
}
async function provider(t,fetcher){
 const r=await fetcher(`https://${HOST}/xyz/pp/14/${t.x}/${t.y}.geojson`,{redirect:'error',signal:AbortSignal.timeout(2600)});
 if(r.status===404)return null;
 const length=Number(r.headers.get('content-length'));
 if(r.status!==200||!r.body||length>LIMIT)throw Error('GSI catalogue transport');
 const rd=r.body.getReader(),chunks=[];let n=0;
 try{for(;;){const {done,value}=await rd.read();if(done)break;if((n+=value.length)>LIMIT){await rd.cancel();throw Error('GSI catalogue payload');}chunks.push(value);}}
 finally{rd.releaseLock();}
 return Buffer.concat(chunks);
}
async function readTile(dir,t,fetcher,offline){
 if(!check(t))return {state:'outside',records:[]};
 const folder=resolve(dir,'gsi-camera-index-v1'),f=resolve(folder,`14-${t.x}-${t.y}.json`);
 let old=null;
 try{
  const meta=await stat(f),receipt=await stat(f+'.sha256');
  if(meta.size>LIMIT||receipt.size>256)throw Error('cache limit');
  const b=await readFile(f);if(sha(b)!==(await readFile(f+'.sha256','utf8')).trim())throw Error('catalogue hash');
  old=decode(b);if(offline||Date.now()-meta.mtimeMs<=AGE)return {state:'ready',records:old};
 }catch{}
 if(offline)return {state:'cache miss',records:[]};
 let work=flights.get(f);
 if(!work){work=(async()=>{
  try{
   const b=await provider(t,fetcher);
   if(!b)return {state:'ready',records:[]};
   const records=decode(b);
   try{await mkdir(folder,{recursive:true});await atomic(f,b);await atomic(f+'.sha256',sha(b));}catch{}
   return {state:'ready',records};
  }catch{return old?{state:'stale',records:old}:{state:'temporarily unavailable',records:[]};}
 })().finally(()=>flights.delete(f));flights.set(f,work);}
 return work;
}
export async function gsiOriginalCatalogue(dir,p,{fetcher=globalThis.fetch,offline=process.env.NIGHTRELAY_OFFLINE==='1'}={}){
 if(p?.z!==17||![p.x,p.y].every(v=>Number.isInteger(v)&&v>=0&&v<131072))return null;
 const at=tileCenter(p);
 if(!isJapanPhoto(at.lat,at.lon))return null;
 const x=p.x>>3,y=p.y>>3,dx=(p.x&7)<4?-1:1,dy=(p.y&7)<4?-1:1;
 const results=await Promise.all([[x,y],[x+dx,y],[x,y+dy],[x+dx,y+dy]].map(([x,y])=>readTile(dir,{z:14,x,y},fetcher,offline)));
 const unique=new Map();
 for(const r of results)for(const q of r.records){
  const metres=Math.round(111195*Math.hypot((q.longitude-at.lon)*Math.cos(at.lat*Math.PI/180),q.latitude-at.lat));
  if(metres>1750)continue;
  if(!unique.has(q.id))unique.set(q.id,{...q,distanceM:metres});
 }
 const records=[...unique.values()].sort((a,b)=>b.date.localeCompare(a.date)||a.distanceM-b.distanceM).slice(0,48);
 const years=new Set(records.map(q=>q.date.slice(0,4))).size;
 const dates=new Map();for(const q of records)dates.set(q.date,(dates.get(q.date)??0)+1);
 const read=results.filter(r=>r.state==='ready'||r.state==='stale').length;
 return {source,state:read===results.length?'catalogue ready':read?'partial catalogue':offline?'catalogue cache only':'catalogue temporarily unavailable',
   candidateCentres:records.length,sourceTiles:read,years,daysWithMultipleCentres:[...dates.values()].filter(n=>n>=2).length,
   imageDownloads:0,verifiedViews:0,records};
}
