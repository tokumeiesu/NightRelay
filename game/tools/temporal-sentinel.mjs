// Bounded Earth Search L2A discovery. Georeferenced orthophotos, NEVER stereo cameras.
import {lstat,mkdir,open,readFile,readdir,unlink} from 'node:fs/promises';
import {resolve} from 'node:path';
import {get,atomic,sha} from './import-map.mjs';
import {acquisitionFromFeature,approvedAcquisition,chooseAngleAcquisitions} from './sentinel-angle-intake.mjs';

export const TEMPORAL_SENTINEL_HOST='earth-search.aws.element84.com';
export const TEMPORAL_SENTINEL_COLLECTION='sentinel-2-l2a';
export const TEMPORAL_SENTINEL_CREDIT='Contains modified Copernicus Sentinel-2 data / Earth Search (Element 84)';
export const TEMPORAL_SENTINEL_LICENSE='Copernicus Sentinel data legal notice';
const DAY=86400000,CT=28,MAX_CLOUD=42,JSON_CAP=650*1024,CACHE_CAP=22*1024;
const HOSTS=new Set(['sentinel-cogs.s3.us-west-2.amazonaws.com','sentinel-cogs.s3.amazonaws.com']);
const product=/^S2[ABC]_([0-9]{2})([C-HJ-NP-X])([A-HJ-NP-Z]{2})_([0-9]{4})([0-9]{2})([0-9]{2})_[0-9]{1,2}_L2A$/;
const dayText=/^20\d\d-\d\d-\d\d$/;
const sceneDay=s=>{if(typeof s!=='string'||!dayText.test(s))return NaN;const t=Date.parse(s+'T00:00:00Z');return Number.isFinite(t)&&new Date(t).toISOString().slice(0,10)===s?t:NaN;};
const norm=p=>p&&Number.isInteger(p.z)&&p.z>=12&&p.z<=18&&[p.x,p.y].every(n=>Number.isInteger(n)&&n>=0&&n<2**p.z)?p:null;
const tkey=p=>p.z+'-'+p.x+'-'+p.y;
const planar=p=>{const n=2**p.z;const lat=y=>Math.atan(Math.sinh(Math.PI*(1-2*y/n)))*180/Math.PI;return [p.x/n*360-180,lat(p.y+1),(p.x+1)/n*360-180,lat(p.y)];};
const intersects=(b,v)=>Array.isArray(b)&&b.length===4&&b.every(Number.isFinite)&&b[0]<v[2]&&b[1]<v[3]&&b[2]>v[0]&&b[3]>v[1]&&b[0]<b[2]&&b[1]<b[3];
const pointOK=q=>Array.isArray(q)&&q.length===2&&q.every(Number.isFinite)&&Math.abs(q[0])<=180&&Math.abs(q[1])<=90;
function ringOK(r){
 return Array.isArray(r)&&r.length>=4&&r.length<=80&&r.every(pointOK)&&r[0][0]===r.at(-1)[0]&&r[0][1]===r.at(-1)[1]&&r.every((q,i)=>!i||Math.abs(q[0]-r[i-1][0])<180);
}
function inside(r,[x,y]){
 let v=false;for(let i=0,j=r.length-1;i<r.length;j=i++){const a=r[i],b=r[j];if((a[1]>y)!==(b[1]>y)&&x<(b[0]-a[0])*(y-a[1])/(b[1]-a[1])+a[0])v=!v;}return v;
}
function footprintFraction(r,v){
 if(!ringOK(r))return 0;
 const [a,b,c,d]=v;
 let supported=0;
 for(const x of [.1,.3,.5,.7,.9])for(const y of [.1,.3,.5,.7,.9])
  if(inside(r,[a+(c-a)*x,b+(d-b)*y]))++supported;
 return supported/25;
}
function safeAsset(h,id,name){
 if(typeof h!=='string'||h.length>260||h.includes('%')||h.includes('\\')||h.includes('..'))return false;
 const m=product.exec(id);if(!m||+m[1]<1||+m[1]>60)return false;
 try{const u=new URL(h);return u.protocol==='https:'&&HOSTS.has(u.hostname)&&!u.username&&!u.password&&!u.port&&!u.search&&!u.hash&&
  u.pathname==='/sentinel-s2-l2a-cogs/'+Number(m[1])+'/'+m[2]+'/'+m[3]+'/'+m[4]+'/'+Number(m[5])+'/'+id+'/'+name+'.tif';}catch{return false}
}
function sizeOK(a,id,name,gsd,n,role){
 return a&&safeAsset(a.href,id,name)&&a.type==='image/tiff; application=geotiff; profile=cloud-optimized'&&(a.gsd===undefined||a.gsd===gsd)&&
  Array.isArray(a.roles)&&a.roles.includes(role)&&
  // Old original STAC records omit these fields but do publish the exact
  // orthorectified grid. The raster reader still checks actual band count.
  (a['raster:bands']===undefined&&role==='visual'||Array.isArray(a['raster:bands'])&&a['raster:bands'].length===n&&
  a['raster:bands'].every(r=>r?.spatial_resolution===gsd&&r?.data_type==='uint8'))&&
  Array.isArray(a['proj:transform'])&&a['proj:transform'].length>=6&&a['proj:transform'].slice(0,6).every(Number.isFinite)&&
  a['proj:transform'][0]===gsd&&a['proj:transform'][1]===0&&a['proj:transform'][3]===0&&a['proj:transform'][4]===-gsd;
}
function checkScene(s,b,min,max){
 const ds=sceneDay(s?.date),pid=product.exec(s?.id??'');
 return pid&&ds>=min&&ds<=max&&s.date===pid[4]+'-'+pid[5]+'-'+pid[6]&&Number.isFinite(s.cloud)&&s.cloud>=0&&s.cloud<=MAX_CLOUD&&
  s.visualGsd===10&&s.sclGsd===20&&safeAsset(s.visualURL,s.id,'TCI')&&safeAsset(s.sclURL,s.id,'SCL')&&
  s.source===TEMPORAL_SENTINEL_CREDIT&&s.license===TEMPORAL_SENTINEL_LICENSE&&footprintFraction(s.footprint,b)>=.12&&
  (s.acquisition===undefined||approvedAcquisition(s.acquisition,s.id));
}
export function temporalSentinelCandidates(doc,p,min,max){
 if(!norm(p)||doc?.type!=='FeatureCollection'||!Array.isArray(doc.features)||doc.features.length>CT)return [];
 const b=planar(p),out=[];
 for(const f of doc.features){
  const r=f?.properties,g=f?.geometry,v=f?.assets?.visual,k=f?.assets?.scl;
  if(f?.type!=='Feature'||f.collection!==TEMPORAL_SENTINEL_COLLECTION||!intersects(f.bbox,b)||!product.test(f.id??'')||
   (r?.license!==undefined&&!['other','various','Copernicus Sentinel data legal notice'].includes(r.license))||g?.type!=='Polygon'||g.coordinates?.length!==1||
   !sizeOK(v,f.id,'TCI',10,3,'visual')||!sizeOK(k,f.id,'SCL',20,1,'data')||
   v['proj:transform'][2]!==k['proj:transform'][2]||v['proj:transform'][5]!==k['proj:transform'][5])continue;
  const s={id:f.id,date:r.datetime?.slice(0,10),visualURL:v.href,sclURL:k.href,visualGsd:10,sclGsd:20,
   cloud:r['eo:cloud_cover'],source:TEMPORAL_SENTINEL_CREDIT,license:TEMPORAL_SENTINEL_LICENSE,footprint:g.coordinates[0]};
  const capture=acquisitionFromFeature(f);if(capture)s.acquisition=capture;
  if(checkScene(s,b,min,max))out.push(s);
 }
 return out;
}
function monthDay(s){const d=new Date(sceneDay(s));return Date.UTC(2000,d.getUTCMonth(),d.getUTCDate())/DAY;}
function seasonal(a,b){const n=Math.abs(monthDay(a)-monthDay(b));return Math.min(n,366-n);}
function annualGroups(groups,b,{seasonalOnly=true}={}){
 // Capture years, not processed versions. Match comparable seasons and prefer the most recent viable span.
 const recent=groups.findIndex(a=>a.length);
 if(recent<0)return [];
 const older=groups.slice(recent+1).filter(a=>a.length);
 const out=[];
 for(const latest of groups[recent]) {
  const result=[latest],years=new Set([latest.date.slice(0,4)]);
  let score=latest.cloud+(1-footprintFraction(latest.footprint,b))*40;
  for(const g of older){
   const c=g.filter(s=>!years.has(s.date.slice(0,4))&&result.every(x=>Math.abs(sceneDay(x.date)-sceneDay(s.date))>=300*DAY)&&(!seasonalOnly||seasonal(latest.date,s.date)<=49))
    .sort((x,y)=>rank(x,latest,b,seasonalOnly)-rank(y,latest,b,seasonalOnly)||y.date.localeCompare(x.date))[0];
   if(!c)continue;
   years.add(c.date.slice(0,4));result.push(c);score+=rank(c,latest,b,seasonalOnly);
  }
  out.push({result,score});
 }
 return out.sort((a,b)=>b.result.length-a.result.length||a.score-b.score||b.result[0].date.localeCompare(a.result[0].date))[0].result
  .sort((a,b)=>a.date.localeCompare(b.date));
}
function rank(item,latest,b,seasonalOnly){
 return item.cloud+(1-footprintFraction(item.footprint,b))*40+seasonal(item.date,latest.date)*(seasonalOnly?.75:.18);
}
function olderPeriods(stamp,present){
 const current=new Date(stamp).getUTCFullYear();
 const out=[];
 for(let year=current-1;year>=Math.max(2019,current-7)&&out.length<2;--year){
  if(present.has(String(year)))continue;
  const lo=Date.UTC(year,0,1),hi=Date.UTC(year,11,31);
  out.push([lo,hi,new Date(lo).toISOString().slice(0,10),new Date(hi).toISOString().slice(0,10)]);
 }
 return out;
}
function periods(now){
 const d=new Date(now);
 const iso=t=>new Date(t).toISOString().slice(0,10);
 const years=[];
 for(let ago=0;ago<3;ago++){
  const y=d.getUTCFullYear()-ago,end=Date.UTC(y,d.getUTCMonth(),d.getUTCDate())-DAY;
  const start=Math.max(Date.UTC(2019,0,1),end-71*DAY);
  if(start<=end&&y>=2019)years.push([start,end,iso(start),iso(end)]);
 }
 return years;
}
export function temporalSentinelUrl(p,a,b){
 if(!norm(p)||!Number.isFinite(sceneDay(a))||!Number.isFinite(sceneDay(b))||sceneDay(b)<sceneDay(a))throw Error('invalid temporal search bounds');
 const q=new URLSearchParams({collections:TEMPORAL_SENTINEL_COLLECTION,bbox:planar(p).map(x=>x.toFixed(8)).join(','),limit:String(CT),
  datetime:a+'T00:00:00Z/'+b+'T23:59:59Z',query:JSON.stringify({'eo:cloud_cover':{lte:MAX_CLOUD}})});
 return 'https://'+TEMPORAL_SENTINEL_HOST+'/v1/search?'+q;
}
async function small(file,n){
 const s=await lstat(file);if(!s.isFile()||s.size<2||s.size>n)throw Error('catalog cache size');
 const b=await readFile(file);if(b.length!==s.size)throw Error('catalog cache changed');return b;
}
async function trim(folder){
 try{
  const f=(await readdir(folder)).filter(n=>/^\d+-\d+-\d+\.json$/.test(n));if(f.length<360)return;
  const rows=(await Promise.all(f.slice(0,700).map(async n=>{
   const p=resolve(folder,n),v=await lstat(p).catch(()=>null);return v?.isFile()?{p,t:v.mtimeMs}:null;
  }))).filter(Boolean).sort((a,b)=>b.t-a.t);
  await Promise.all(rows.slice(300).map(v=>unlink(v.p).catch(()=>{})));
 }catch{}
}
export async function temporalSentinel(dir,p,{fetch=get,now=Date.now,offline=process.env.NIGHTRELAY_OFFLINE==='1',readOnly=false}={}){
 const empty=s=>({state:s,scenes:[]});
 if(!norm(p))return empty('unsupported');
 const stamp=now();
 if(!Number.isFinite(stamp)||stamp<Date.UTC(2020,0,1)||stamp>Date.UTC(2050,0,1))return empty('unsupported');
 const folder=resolve(dir,'sentinel-history-catalog-v2'),f=resolve(folder,tkey(p)+'.json'),lock=f+'.lock';
 let cached=null;
 try{
  const record=JSON.parse((await small(f,CACHE_CAP)).toString('utf8')),payload=record.payload;
  if(record.sha!==sha(Buffer.from(JSON.stringify(payload)))||payload?.v!==2||payload.key!==tkey(p)||!Number.isFinite(payload.until)||
   payload.until>stamp+14*DAY||!['ready','insufficient','unavailable'].includes(payload.state)||!Array.isArray(payload.scenes)||payload.scenes.length>3||
   !Array.isArray(payload.angles)||payload.angles.length>5||new Set(payload.angles.map(s=>s?.id)).size!==payload.angles.length||
   payload.angles.some(s=>!approvedAcquisition(s)||sceneDay(s.date)>stamp)||
   !payload.scenes.every((s,i,a)=>checkScene(s,planar(p),Date.UTC(2019,0,1),stamp)&&
    (!i||sceneDay(s.date)-sceneDay(a[i-1].date)>=300*DAY&&s.date.slice(0,4)!==a[i-1].date.slice(0,4))))throw Error('temporal cache');
  cached=payload;
  if(payload.until>stamp&&(payload.scenes.length>=2||payload.coverageSearch===2)||offline||readOnly)return {state:payload.state,scenes:payload.scenes,angles:payload.angles,cached:true};
 }catch{}
 if(offline)return empty('offline');
 if(readOnly)return empty('pending');
 await mkdir(folder,{recursive:true});
 let lease;
 try{lease=await open(lock,'wx');}catch{
  try{const s=await lstat(lock);if(stamp-s.mtimeMs>45000){await unlink(lock);lease=await open(lock,'wx');}}catch{}
  if(!lease)return cached?.scenes?.length?{state:cached.state,scenes:cached.scenes,angles:cached.angles,cached:true}:empty('pending');
 }
 try{
  const query=async ([lo,hi,a,b])=>{
   try{
    const raw=await fetch(temporalSentinelUrl(p,a,b),TEMPORAL_SENTINEL_HOST,JSON_CAP,8200);
    if(!Buffer.isBuffer(raw)||raw.length>JSON_CAP)throw Error('catalog size');
    const o=JSON.parse(raw);
    if(o?.type!=='FeatureCollection'||!Array.isArray(o.features)||o.features.length>CT)throw Error('catalog shape');
    return {ok:true,scenes:temporalSentinelCandidates(o,p,lo,hi)};
   }catch{return {ok:false,scenes:[]};}
  };
  const epochs=await Promise.all(periods(stamp).map(query));
  const bounds=planar(p);
  let scenes=annualGroups(epochs.map(x=>x.scenes),bounds);
  if(scenes.length<2&&epochs.some(e=>e.ok)){
   // Only add up to two archive requests, and never scan more tiles than
   // requested. More widely separated seasons are legitimate coordinate-
   // evaluated color fallback, not evidence that a surface has changed.
   const present=new Set(epochs.flatMap(e=>e.scenes).map(s=>s.date.slice(0,4)));
   epochs.push(...await Promise.all(olderPeriods(stamp,present).map(query)));
   const groups=new Map();
   for(const s of epochs.flatMap(x=>x.scenes)){
    const y=s.date.slice(0,4);if(!groups.has(y))groups.set(y,[]);
    groups.get(y).push(s);
   }
   const extra=annualGroups([...groups.keys()].sort().reverse().map(y=>groups.get(y)),bounds,{seasonalOnly:false});
   if(extra.length>scenes.length)scenes=extra;
  }
  let status=scenes.length>=2?'ready':epochs.some(x=>x.ok)?'insufficient':'unavailable';
  if(scenes.length<2&&cached?.scenes?.length>=2){scenes=cached.scenes;status='ready';}
  const until=stamp+(epochs.some(e=>!e.ok)?4/24:status==='ready'?7:1)*DAY;
  const angles=chooseAngleAcquisitions(scenes,epochs.flatMap(x=>x.scenes));
  const payload={v:2,coverageSearch:2,key:tkey(p),until,state:status,scenes,angles:angles.length?angles:cached?.angles??[]};
  await atomic(f,Buffer.from(JSON.stringify({payload,sha:sha(Buffer.from(JSON.stringify(payload)))})));
  await trim(folder);
  return {state:status,scenes,angles:payload.angles,cached:false};
 }finally{await lease.close();await unlink(lock).catch(()=>{});}
}
