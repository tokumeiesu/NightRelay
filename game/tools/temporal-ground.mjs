
import {readFile,lstat,mkdir,open,unlink,readdir,rm,mkdtemp} from 'node:fs/promises';
import {resolve,isAbsolute} from 'node:path';
import {execFile,spawn} from 'node:child_process';
import {promisify} from 'node:util';
import {fileURLToPath} from 'node:url';
import {atomic,get,sha} from './import-map.mjs';
import {jpegSize,tileCenter} from './window.mjs';
import {mercatorBounds} from './sentinel.mjs';
import {eoxUrl,EOX,ncEnabled} from './nc-data.mjs';
import {temporalSentinel} from './temporal-sentinel.mjs';
import {cachedSatelliteAngles,prepareSatelliteAngles,blendWeights} from './sentinel-view.mjs';
const NOW=Date.now,SCALE=16384,DAY=86400000;
const pyScript=fileURLToPath(new URL('./temporal-ground-raster.py',import.meta.url));
const fusionModule=fileURLToPath(new URL('./temporal_ground.py',import.meta.url));
const here=fileURLToPath(import.meta.url),run=promisify(execFile);
const cacheDir=dir=>resolve(dir,'temporal-ground-v1');
const key=t=>'14-'+t.x+'-'+t.y;
const folder=(dir,t)=>resolve(dir,'regions',key(t));
const valid=t=>t?.z===14&&[t.x,t.y].every(n=>Number.isInteger(n)&&n>=0&&n<SCALE)&&Math.abs(tileCenter(t).lat)<82;
const goodHash=v=>typeof v==='string'&&/^[a-f0-9]{64}$/.test(v);
const goodDate=v=>typeof v==='string'&&/^(?:19|20)\d{2}-\d\d-\d\d$/.test(v);
const clipCredit=v=>typeof v==='string'&&v.length>=10&&v.length<=490&&!/[\r\n]/.test(v);
const operation='temporal-georeferenced-ground-only-v1';
// 0.3.89 imagery is safe to display while refreshing angular evidence; never require an online upgrade just to keep the colors.
const DISPLAY_ONLY_PREVIOUS_COLOR_LOGIC=new Set([
 'e4d895e0a827186fab7d80f5754849f6b0435b0f2b5d8d84266a759bbc88a5ed',
 'cc35cf700c320dcac4e81230518396318fa4cc7d8696c5413f2267c58a82ee4b',
 '3e1dd8e5c39baf0df613f444a60d91ec0de7cdf2e387be0a24380c89243c8925'
]);
export const NASA_GROUND_CREDIT='NASA Earth Observatory / NASA GIBS Blue Marble';
export function nasaGround(t){
 const [w,s,e,n]=mercatorBounds(t);
 return 'https://gibs.earthdata.nasa.gov/wms/epsg3857/best/wms.cgi?SERVICE=WMS&VERSION=1.1.1&REQUEST=GetMap&LAYERS=BlueMarble_ShadedRelief_Bathymetry&STYLES=&SRS=EPSG:3857&BBOX='+[w,s,e,n].join(',')+'&WIDTH=256&HEIGHT=256&FORMAT=image/jpeg';
}
const volatile=(()=>{let p;return ()=>p??=(async()=>sha(Buffer.concat(await Promise.all([here,pyScript,fusionModule].map(path=>readFile(path))))))();})();
async function bytes(f,max=1024*1024){
 const s=await lstat(f);if(!s.isFile()||s.size<1||s.size>max)throw Error('cache size');
 const b=await readFile(f);if(b.length!==s.size)throw Error('cache file changed');return b;
}
const sizeOK=b=>{let c=jpegSize(b);return c.w===256&&c.h===256;};
const weightProof=(w,scenes)=>sha(Buffer.from(JSON.stringify(Object.entries(w).filter(([id])=>scenes.some(s=>s.id===id)).sort())));
const proof=f=>f?.operation===operation&&f?.schema===1&&goodHash(f.sha256)&&goodHash(f.logic)&&(f.angleColors===undefined||goodHash(f.angleColors))&&
  Array.isArray(f.dates)&&f.dates.length>=1&&f.dates.length<=3&&f.dates.every(goodDate)&&
  new Set(f.dates.map(d=>d.slice(0,4))).size===f.dates.length&&clipCredit(f.credit)&&
  ['CC BY-NC-SA 4.0','Contains modified Copernicus Sentinel data'].includes(f.license)&&
  (f.eoxIncluded===true)===(f.license==='CC BY-NC-SA 4.0')&&(ncEnabled()||f.eoxIncluded!==true)&&
  (f.sceneFingerprint===undefined||goodHash(f.sceneFingerprint))&&
  (f.observationMode===undefined||f.background-f.eoxPixels-f.nasaPixels<=3276)&&
  (f.dates.length>1?f.observationMode===undefined||f.observationMode==='multiple-years':
   f.observationMode==='single-year-context'&&f.clear>=16384&&f.eoxPixels+f.nasaPixels>=256)&&
  ['clear','stable','olderFilled','background','eoxPixels','nasaPixels'].every(k=>Number.isInteger(f[k])&&f[k]>=0&&f[k]<=65536)&&
  f.clear+f.olderFilled+f.background===65536&&f.stable<=f.clear&&f.eoxPixels+f.nasaPixels<=f.background&&
  ['olderResidualFilled','coordinateFallback'].every(k=>f[k]===undefined||
   (Number.isInteger(f[k])&&f[k]>=0&&f[k]<=f.olderFilled));
export async function cachedTemporalGround(dir,t,{now=NOW,hashFiles=true}={}){
 if(!valid(t))return null;const path=folder(dir,t);
 try{
  const p=JSON.parse(await bytes(resolve(path,'temporal-photo.commit.json'),4096));
  if(!proof(p)||p.tile!==key(t)||(p.logic!==await volatile()&&!DISPLAY_ONLY_PREVIOUS_COLOR_LOGIC.has(p.logic))||p.until<=now()||p.until>now()+8*DAY)return null;
  if(hashFiles){
   const b=await bytes(resolve(path,'temporal-photo.jpg'));
   if(sha(b)!==p.sha256||!sizeOK(b))return null;
  }
  return p;
 }catch{return null;}
}
const queue=dir=>resolve(cacheDir(dir),'queue'),lock=dir=>resolve(cacheDir(dir),'worker.lock');
function spawnWorker(dir){
 const c=spawn(process.execPath,[here,'--queue',dir],{windowsHide:true,detached:true,stdio:'ignore',env:process.env});c.on('error',()=>{});c.unref();
}
export async function activeTemporalGround(dir,t,{now=NOW,launch=spawnWorker,enqueue=true}={}){
 if(!valid(t))return null;
 const got=await cachedTemporalGround(dir,t,{now});
 if(!enqueue||process.env.NIGHTRELAY_OFFLINE==='1'||got?.logic===await volatile()&&await cachedSatelliteAngles(dir,t,{now}))return got;
 const py=process.env.NIGHTRELAY_CAPTURE_PYTHON||process.env.NIGHTRELAY_GEO_PYTHON;
 if(!py||!isAbsolute(py))return got;
 const root=cacheDir(dir),name=resolve(queue(dir),key(t)+'.json');
 try{const until=JSON.parse(await bytes(resolve(root,key(t)+'.retry.json'),512)).until;if(until>now()&&until<=now()+DAY*2)return got;}catch{}
 try{
  const old=JSON.parse(await bytes(name,512));
  if(old.until>now()&&old.until<=now()+180000){if(!await lstat(lock(dir)).catch(()=>null))launch(dir);return got;}
 }catch{}
 try{await mkdir(queue(dir),{recursive:true});await atomic(name,JSON.stringify({z:14,x:t.x,y:t.y,until:now()+180000}));if(!await lstat(lock(dir)).catch(()=>null))launch(dir);}catch{}
 return got;
}
async function localContext(dir,t,target,{fetch}){
 const resolved={};
 for(const [name,host,url,paths] of [
   ['eox','tiles.maps.eox.at',eoxUrl(t),[resolve(folder(dir,t),'eox-photo.jpg'),resolve(dir,'map-atlas','eox-'+key(t)+'.jpg')]],
   ['nasa','gibs.earthdata.nasa.gov',nasaGround(t),[resolve(folder(dir,t),'global-photo.jpg')]]
 ]){
  if(name==='eox'&&!ncEnabled())continue;
  let b;
  for(const p of paths)try{
   b=await bytes(p);if(!sizeOK(b)||sha(b)!==(await bytes(p+'.sha256',128)).toString().trim())throw Error('parent context hash');break;
  }catch{b=null;}
  if(!b)try{b=await fetch(url,host,1024*1024,4500);if(!sizeOK(b))throw Error('context not a tile');}catch{b=null;}
  if(b){await atomic(resolve(target,name+'.jpg'),b);resolved[name]=sha(b);}
 }
 return resolved;
}
async function rasterize(request,dir){
 const py=process.env.NIGHTRELAY_CAPTURE_PYTHON||process.env.NIGHTRELAY_GEO_PYTHON;
 if(!py||!isAbsolute(py))throw Error('Rasterio runtime missing');
 const {stdout}=await run(py,['-B',pyScript,request,dir],{timeout:60000,maxBuffer:24000,windowsHide:true});
 return JSON.parse(stdout.trim());
}
async function clean(root){
 try{
  const entries=(await readdir(root)).filter(n=>/^14-\d+-\d+\.retry\.json$/.test(n));if(entries.length<=320)return;
  const known=(await Promise.all(entries.slice(0,900).map(async n=>{const f=resolve(root,n);return [f,(await lstat(f).catch(()=>null))?.mtimeMs??0];}))).sort((a,b)=>b[1]-a[1]);
  await Promise.all(known.slice(260).map(x=>unlink(x[0]).catch(()=>{})));
 }catch{}
}
export async function temporalGround(dir,t,{now=NOW,fetch=get,discover=temporalSentinel,render=rasterize,prepareAngles=prepareSatelliteAngles}={}){
 if(!valid(t))return {state:'outside ground tiling'};
 const prior=await cachedTemporalGround(dir,t,{now});
 const cachedAngles=await cachedSatelliteAngles(dir,t,{now});
 if(prior&&((prior.logic===await volatile()&&cachedAngles)||process.env.NIGHTRELAY_OFFLINE==='1'))return {state:'cached',...prior};
 if(process.env.NIGHTRELAY_OFFLINE==='1')return {state:'no offline cache'};
 const root=cacheDir(dir);await mkdir(root,{recursive:true});
 let temp;
 const later=async(state,ttl)=>{
  await atomic(resolve(root,key(t)+'.retry.json'),JSON.stringify({until:now()+ttl,state}));
  return {state};
 };
 try{
  const observations=await discover(dir,t,{fetch,now});
  const angleTask=cachedAngles?Promise.resolve(cachedAngles):prepareAngles(dir,t,observations?.angles??[],{now,fetch}).catch(()=>null);
  const ordered=(observations?.scenes??[]).filter(x=>goodDate(x?.date)).sort((a,b)=>b.date.localeCompare(a.date));
  const years=new Set();
  const scenes=ordered.filter(x=>{const y=x.date.slice(0,4);if(years.has(y))return false;years.add(y);return true;}).slice(0,3).reverse();
  const sceneFingerprint=sha(Buffer.from(JSON.stringify(scenes.map(s=>[s.date,s.id??'',s.visualURL??'',s.sclURL??'']))));
  if(prior?.logic===await volatile()&&prior.sceneFingerprint===sceneFingerprint){
   const w=blendWeights(await angleTask);
   if(prior.angleColors===weightProof(w,scenes))return {state:'cached',...prior};
  }
  if(!scenes.length){
   await angleTask;
   const ret=await later('no usable dated Sentinel-2 observations',DAY/3);
   return prior?{state:'cached',...prior}:ret;
  }
  temp=await mkdtemp(resolve(root,'.work-'));
  const [ctx,angles]=await Promise.all([localContext(dir,t,temp,{fetch}),angleTask]);
  const name=resolve(temp,'request.json');
  const weights=blendWeights(angles);
  await atomic(name,JSON.stringify({bounds:mercatorBounds(t),scenes,context:ctx,weights}));
  const stats=await render(name,temp);
  const tr=await bytes(resolve(temp,'ground.jpg'));
  if(!sizeOK(tr))throw Error('unusable fused photo');
  const dates=stats.dates;
  if(!Array.isArray(dates)||!dates.length||dates.some(d=>!scenes.some(s=>s.date===d)))throw Error('verified date list');
  const eoxIncluded=Boolean(ctx.eox&&(stats.eoxPixels>0||stats.eoxMatched>0));
  const credit='Contains modified Copernicus Sentinel-2 data ('+dates.join(', ')+') / Element 84 Earth Search'+
   (eoxIncluded?' | '+EOX:'')+(stats.nasaPixels>0?' | '+NASA_GROUND_CREDIT:'');
  const rec={schema:1,operation,tile:key(t),dates,logic:await volatile(),sha256:sha(tr),credit,
    license:eoxIncluded?'CC BY-NC-SA 4.0':'Contains modified Copernicus Sentinel data',
    eoxIncluded,sceneFingerprint,observationMode:dates.length===1?'single-year-context':'multiple-years',
    olderResidualFilled:stats.olderResidualFilled??0,coordinateFallback:stats.coordinateFallback??0,
    until:now()+(dates.length===1?DAY/3:7*DAY),angleColors:weightProof(weights,scenes),
    ...Object.fromEntries(['clear','stable','olderFilled','background','eoxPixels','nasaPixels'].map(k=>[k,stats[k]]))};
  if(!proof(rec)||dates.length>1&&rec.clear<35000&&rec.stable<300&&rec.olderFilled<64)throw Error('not enough independent comparable ground pixels');
  const out=folder(dir,t);await mkdir(out,{recursive:true});
  // Publish pixels before the receipt. No completed receipt is visible
  // during work and every consumer can check the new image's checksum.
  await atomic(resolve(out,'temporal-photo.jpg'),tr);
  await atomic(resolve(out,'temporal-photo.jpg.sha256'),rec.sha256);
  await atomic(resolve(out,'temporal-photo.commit.json'),JSON.stringify(rec));
  await rm(resolve(root,key(t)+'.retry.json'),{force:true});await clean(root);
  return {state:'ready',...rec};
 }catch(e){
  const ret=await later('temporal imagery unavailable: '+String(e.message).split('\n')[0].slice(0,120),2*3600000);
  return prior?{state:'cached',...prior}:ret;
 }
 finally{if(temp)await rm(temp,{recursive:true,force:true}).catch(()=>{});}
}
export async function processTemporalQueue(dir,{now=NOW,prepare=temporalGround}={}){
 await mkdir(cacheDir(dir),{recursive:true});let h;
 try{h=await open(lock(dir),'wx');}
 catch(e){
  if(e.code!=='EEXIST')throw e;
  try{const f=lock(dir),s=await lstat(f);if(now()-s.mtimeMs<240000)return 0;
      const id=Number((await bytes(f,30)).toString());if(Number.isSafeInteger(id)&&id>0){process.kill(id,0);return 0;}
      return 0;
  }catch(err){if(err.code!=='ESRCH')return 0;}
  try{await unlink(lock(dir));h=await open(lock(dir),'wx');}catch{return 0;}
 }
 try{
  await h.writeFile(String(process.pid));await h.close();h=null;
  let done=0;
  for(let i=0;i<3;i++){
   const pending=[];
   for(const n of (await readdir(queue(dir)).catch(()=>[])).filter(n=>/^14-\d+-\d+\.json$/.test(n)).slice(0,32)){
    const f=resolve(queue(dir),n);
    try{
      const t=JSON.parse(await bytes(f,512));if(!valid(t)||n!==key(t)+'.json'||t.until<now()||t.until>now()+180000)throw Error('stale');
      pending.push([t,f]);
    }catch{await rm(f,{force:true}).catch(()=>{});}
   }
   if(!pending.length)break;
   pending.sort((a,b)=>b[0].until-a[0].until);
   const [t,f]=pending[0];
   await prepare(dir,t).catch(()=>{});await rm(f,{force:true}).catch(()=>{});++done;
  }
  return done;
 }finally{if(h)await h.close().catch(()=>{});await rm(lock(dir),{force:true}).catch(()=>{});}
}
if(process.argv[1]&&resolve(process.argv[1])===here&&process.argv[2]==='--queue'&&process.argv.length===4){
 await processTemporalQueue(resolve(process.argv[3])).catch(()=>{process.exitCode=1;});
}
