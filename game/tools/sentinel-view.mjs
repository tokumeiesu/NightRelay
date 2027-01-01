
/** Bounded cache and reporting for official Sentinel incidence information.
 * Detection records are advisory for the color of measured 3D ground. These
 * L2A viewing directions must never be promoted to perspective cameras. */
import {lstat,mkdir,mkdtemp,readdir,readFile,rm,copyFile} from 'node:fs/promises';
import {resolve,isAbsolute} from 'node:path';
import {execFile} from 'node:child_process';
import {promisify} from 'node:util';
import {fileURLToPath} from 'node:url';
import {atomic,get,sha} from './import-map.mjs';
import {tileCenter} from './window.mjs';
import {approvedAcquisition,BANDS,detectorURL,SENSOR_MASK_HOST} from './sentinel-angle-intake.mjs';
const worker=promisify(execFile), script=fileURLToPath(new URL('./sentinel-view-sampler.py',import.meta.url));
const DAY=86400000,N=2**14, XML_CAP=1550*1024, MASK_CAP=350*1024, JSON_CAP=40*1024;
const valid=t=>t?.z===14&&[t.x,t.y].every(v=>Number.isInteger(v)&&v>=0&&v<N)&&Math.abs(tileCenter(t).lat)<82;
const key=t=>'14-'+t.x+'-'+t.y;
const dest=(root,t)=>resolve(root,'regions',key(t),'satellite-view.commit.json');
const store=root=>resolve(root,'sentinel-view-v1','raw');
const hex=h=>typeof h==='string'&&/^[a-f0-9]{64}$/.test(h);
const date=s=>typeof s==='string'&&/^(?:20)\d\d-\d\d-\d\d$/.test(s)&&Number.isFinite(Date.parse(s));
const unit=v=>Array.isArray(v)&&v.length===3&&v.every(Number.isFinite)&&Math.abs(Math.hypot(...v)-1)<1e-5&&v[2]>.90;
const allowedBand=b=>BANDS.includes(b);
const hasDetector=s=>s&&Number.isInteger(s.detector)&&s.detector>=1&&s.detector<=12&&unit(s.enu);
const knownDirection=(s,b)=>s?.directions?.[b]?.some(hasDetector)===true;
const calibrationSrc='Sentinel-2 L2A per-band per-detector incidence grid and footprint mask';
export const SENTINEL_VIEW_OPERATION='l2a-detector-angle-only-v1';
const missingReasons=['no usable acquisitions','metadata or detector coverage unavailable'];
async function bounded(file,max){
 const st=await lstat(file);if(!st.isFile()||st.size<1||st.size>max)throw Error('bounded size');
 const b=await readFile(file);if(b.length!==st.size)throw Error('file size mismatch');return b;
}
async function raw(cache,n,url,cap,fetch,looks){
 const f=resolve(cache,n);
 try{const b=await bounded(f,cap);if(sha(b)===(await bounded(f+'.sha256',80)).toString()&&looks(b))return f;}catch{}
 const body=await fetch(url,new URL(url).hostname,cap,5500);
 if(!Buffer.isBuffer(body)||!body.length||body.length>cap||!looks(body))throw Error('wrong Sentinel angle body');
 await atomic(f,body);await atomic(f+'.sha256',sha(body));return f;
}
const xmlOK=b=>/^\s*(?:<\?xml [^>]+\?>\s*)?<[^>\s]*Level-2A_Tile_ID(?:\s|>)/.test(b.toString('utf8',0,1500))&&!/<!\s*(DOCTYPE|ENTITY)\b/i.test(b.toString('utf8'));
const jp2OK=b=>b.length>2000&&b.subarray(0,12).toString('hex')==='0000000c6a5020200d0a870a';
async function requestRaw(root,s,i,work,fetch){
 if(!approvedAcquisition(s))return null;
 const cache=resolve(store(root),s.id);
 await mkdir(cache,{recursive:true});
 const ok=await Promise.all([['meta.xml',s.metadataURL,XML_CAP,xmlOK],
  ...BANDS.map(b=>[b+'.jp2',detectorURL(s,b),MASK_CAP,jp2OK])]
  .map(async ([name,url,cap,look])=>{
   try{await copyFile(await raw(cache,name,url,cap,fetch,look),resolve(work,i+'-'+name));return name;}catch{return '';}
  }));
 // Other channels are reported independently if their detector masks arrived.
 if(!ok[0]||!ok.slice(1).some(Boolean))return null;
 return {index:i,id:s.id,date:s.date,sensor:s.sensor,time:s.captureTime,mgrs:s.mgrs,orbit:s.orbit,
    ...(s.tileId?{tileId:s.tileId}:{})};
}
async function sample(request,dir){
 const py=process.env.NIGHTRELAY_CAPTURE_PYTHON||process.env.NIGHTRELAY_GEO_PYTHON;
 if(!py||!isAbsolute(py))throw Error('Rasterio runtime missing');
 return JSON.parse((await worker(py,['-B',script,request,dir],{maxBuffer:JSON_CAP,timeout:22000,windowsHide:true})).stdout);
}
async function trim(root){
 try{
  const files=(await readdir(store(root))).filter(x=>/^S2[ABC]_\d\d[A-Z]{3}_\d{8}_\d{1,2}_L2A$/.test(x));
  if(files.length<=90)return;
  const ages=(await Promise.all(files.slice(0,220).map(async n=>{
   const folder=resolve(store(root),n),st=await lstat(folder).catch(()=>null);
   return st?.isDirectory()?[folder,st.mtimeMs]:null;
  }))).filter(Boolean).sort((a,b)=>b[1]-a[1]);
  await Promise.all(ages.slice(75).map(([p])=>rm(p,{recursive:true,force:true}).catch(()=>{})));
 }catch{}
}
const capFraction=v=>Math.max(-1,Math.min(1,v));
export function angleComparison(rows){
 let maxSeparation=0,maxOrthoProxy=0,matched=0;
 for(let i=0;i<rows.length;i++)for(let j=i+1;j<rows.length;j++){
  const a=rows[i],b=rows[j];
  // B04 alone is the published representative (each RGB band has its own
  // grids, not three independent cameras in this analysis).
  if(a.sensor===b.sensor&&a.time===b.time)continue;
  for(let n=0;n<9;n++){
   const x=a.directions?.B04?.[n]?.enu,y=b.directions?.B04?.[n]?.enu;
   if(!unit(x)||!unit(y))continue;
   maxSeparation=Math.max(maxSeparation,Math.acos(capFraction(x.reduce((sum,v,k)=>sum+v*y[k],0)))*180/Math.PI);
   // A local optics scale comparison, not measured parallax. Ground
   // orthorectification removes the original ground position relationship.
   maxOrthoProxy=Math.max(maxOrthoProxy,Math.hypot(x[0]/x[2]-y[0]/y[2],x[1]/x[2]-y[1]/y[2]));
   matched++;
  }
 }
 return {maxSeparationDeg:+maxSeparation.toFixed(4),orthoUncorrectedOffsetPxPer10m:+maxOrthoProxy.toFixed(6),matchedAngleSamples:matched};
}
function rowOK(s){
 return typeof s?.id==='string'&&/^S2[ABC]_\d\d[A-Z]{3}_\d{8}_\d{1,2}_L2A$/.test(s.id)&&
  date(s.date)&&!s.id.includes('..')&&s.id.includes(s.date.replaceAll('-',''))&&s.sensor===s.id.slice(0,3)&&
  typeof s.time==='string'&&s.time.startsWith(s.date+'T')&&Number.isFinite(Date.parse(s.time))&&
  Number.isInteger(s.orbit)&&s.orbit>=1&&s.orbit<=143&& Number.isInteger(s.absoluteOrbit)&&s.absoluteOrbit>=0&&s.absoluteOrbit<1000000&&
  /^\d{2}[A-Z]{3}$/.test(s.mgrs??'')&&typeof s.tileId==='string'&&s.tileId.length<120&&s.tileId.startsWith(s.sensor+'_OPER_MSI_L2A_TL_')&&
  s.tileId.includes('_T'+s.mgrs+'_N')&&s.spacingM===5000&&hex(s.xmlSHA256)&&s.directions&&
  Object.entries(s.directions).every(([b,r])=>allowedBand(b)&&Array.isArray(r)&&r.length===9&&r.every(x=>x===null||hasDetector(x)))&&
  Object.keys(s.directions).some(b=>knownDirection(s,b));
}
function verified(p,t,now){
 return p?.schema===1&&p.operation===SENTINEL_VIEW_OPERATION&&p.tile===key(t)&&p.cameraModel===false&&p.heightEvidence===false&&
  p.acquisitionKind==='orthorectified-L2A'&&p.provenance===calibrationSrc&&Array.isArray(p.observations)&&p.observations.length<=5&&
  Number.isFinite(p.until)&&p.until>now&&p.until<=now+8*DAY&&
  p.observations.every(rowOK)&&new Set(p.observations.map(s=>s.id)).size===p.observations.length&&
  (p.observations.length>0?p.state==='verified':missingReasons.includes(p.state));
}
export async function cachedSatelliteAngles(dir,t,{now=Date.now}={}){
 if(!valid(t))return null;
 try{
  const raw=JSON.parse(await bounded(dest(dir,t),JSON_CAP));
  if(!verified(raw.data,t,now())||sha(Buffer.from(JSON.stringify(raw.data)))!==raw.sha256)return null;
  return raw.data;
 }catch{return null;}
}
export function viewSummary(report){
 if(!report)return undefined;
 const usable=report.observations.filter(r=>knownDirection(r,'B04'));
 return {count:usable.length,tracks:new Set(usable.map(r=>r.orbit)).size,...angleComparison(usable),
  geometry:false};
}
export function blendWeights(report){
 // Pixel-footprint anisotropy is larger at oblique angles. It is a small
 // color-only preference where all bands at all sample locations agree on
 // their individual detector. No missing view is treated as nearer nadir.
 const result={};
 for(const s of report?.observations??[]){
  const e=BANDS.map(b=>s.directions[b]);
  if(e.some(b=>!Array.isArray(b)||b.some(x=>!x)||new Set(b.map(x=>x.detector)).size!==1))continue;
  const up=e.flat().map(x=>x.enu[2]).sort((a,b)=>a-b)[13];
  result[s.id]=+Math.max(.7,Math.min(1,up**4)).toFixed(5);
 }
 return result;
}
export async function prepareSatelliteAngles(dir,t,candidates,{fetch=get,now=Date.now,run=sample}={}){
 if(!valid(t))return null;
 const prior=await cachedSatelliteAngles(dir,t,{now});if(prior)return prior;
 if(process.env.NIGHTRELAY_OFFLINE==='1')return null;
 const list=[];
 for(const row of (candidates??[]).slice(0,5)){
  if(approvedAcquisition(row)&&!list.some(x=>x.id===row.id))list.push(row);
 }
 const finish=async rows=>{
  if(!Array.isArray(rows)||rows.length>list.length||rows.some(s=>!rowOK(s)||!list.some(p=>p.id===s.id&&p.orbit===s.orbit&&p.mgrs===s.mgrs&&
    p.captureTime===s.time&&(!p.tileId||p.tileId===s.tileId))))throw Error('invalid detector output');
  const data={schema:1,operation:SENTINEL_VIEW_OPERATION,tile:key(t),cameraModel:false,heightEvidence:false,
   acquisitionKind:'orthorectified-L2A',provenance:calibrationSrc,observations:rows,
   state:rows.length?'verified':list.length?'metadata or detector coverage unavailable':'no usable acquisitions',
   until:now()+(rows.length>=list.length&&rows.length?7*DAY:(rows.length?12:3)*3600000)};
  if(!verified(data,t,now()))throw Error('invalid Sentinel report');
  const out=dest(dir,t);await mkdir(resolve(out,'..'),{recursive:true});
  await atomic(out,JSON.stringify({data,sha256:sha(Buffer.from(JSON.stringify(data)))}));
  // Small presentation-only record, not used by any depth or collision recipe.
  await atomic(resolve(out,'..','satellite-view.hud.json'),JSON.stringify({
    schema:1,tile:key(t),until:data.until,...viewSummary(data)
  })).catch(()=>{});
  return data;
 };
 if(!list.length)return finish([]);
 const home=resolve(dir,'sentinel-view-v1');await mkdir(home,{recursive:true});
 let temp;
 try{
  temp=await mkdtemp(resolve(home,'.work-'));
  const accesses=[];
  // Bounded concurrency: two acquisitions in flight, four small objects each.
  for(let offset=0;offset<list.length;offset+=2)
   accesses.push(...await Promise.all(list.slice(offset,offset+2).map((s,i)=>requestRaw(dir,s,offset+i,temp,fetch))));
  const scenes=accesses.filter(Boolean);
  if(!scenes.length)return await finish([]);
  const file=resolve(temp,'request.json');await atomic(file,JSON.stringify({tile:{z:14,x:t.x,y:t.y},scenes}));
  const body=await run(file,temp);
  const result=await finish(body);await trim(dir);return result;
 }catch{return finish([]);}
 finally{if(temp)await rm(temp,{recursive:true,force:true}).catch(()=>{});}
}
