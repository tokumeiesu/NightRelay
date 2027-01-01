// Public USDA NAIP publication only. An orthomosaic is not an oblique
// capture: do not manufacture camera poses, views, or measured wall colors.
import {mkdir,readFile,lstat,open,unlink,mkdtemp,rm} from 'node:fs/promises';
import {resolve} from 'node:path';
import {execFile} from 'node:child_process';
import {promisify} from 'node:util';
import {fileURLToPath} from 'node:url';
import {bounds} from './overture.mjs';
import {mercatorBounds} from './sentinel.mjs';
import {get,atomic,sha} from './import-map.mjs';
import {jpegSize} from './window.mjs';

export const NAIP_HOST='apps.geo.fpac.usda.gov';
export const NAIP_SERVICE='https://'+NAIP_HOST+'/geo-imagery/rest/services/naip/conus_naip/ImageServer';
export const NAIP='USDA National Agriculture Imagery Program (NAIP) | U.S. public domain | reprojected orthophoto | '+NAIP_SERVICE;
const run=promisify(execFile), valid=p=>p?.z===17&&[p.x,p.y].every(v=>Number.isInteger(v)&&v>=0&&v<131072);
const pngLimit=2*1024*1024,jpgLimit=384*1024,ttl=60*24*3600000;
const files=['0.jpg','1.jpg','2.jpg','3.jpg'], shaRE=/^[a-f0-9]{64}$/;
const key=p=>'17-'+p.x+'-'+p.y;
const box=p=>mercatorBounds(p).map(v=>v.toFixed(6)).join(',');

// Broad published CONUS bounds, not a coverage promise. Product nodata,
// oceans, unsupported coastal cells and missing seasons are rejected on bytes.
export function naipUrl(p){
 if(!valid(p))return null;
 const [xmin,ymin,xmax,ymax]=bounds(p);
 if(xmin< -125||xmax> -66||ymin<24||ymax>50)return null;
 const q=new URLSearchParams({bbox:box(p),bboxSR:'3857',imageSR:'3857',size:'512,512',format:'png32',
  bandIds:'0,1,2',interpolation:'RSP_BilinearInterpolation',adjustAspectRatio:'false',f:'image'});
 return NAIP_SERVICE+'/exportImage?'+q;
}
async function bounded(f,m){
 const s=await lstat(f);if(!s.isFile()||s.size<1||s.size>m)throw Error('NAIP file bounds');
 const b=await readFile(f);if(!b.length||b.length>m)throw Error('NAIP file bounds');return b;
}
function validImages(images){
 return images.length===4&&images.every(b=>Buffer.isBuffer(b)&&b.length>0&&b.length<=jpgLimit&&
  b[0]===255&&b[1]===216&&b.at(-2)===255&&b.at(-1)===217&&
  jpegSize(b).w===256&&jpegSize(b).h===256);
}
function pngHeader(b){
 return Buffer.isBuffer(b)&&b.length>=45&&b.length<=pngLimit&&b.subarray(0,8).equals(Buffer.from([137,80,78,71,13,10,26,10]))&&
  b.readUInt32BE(8)===13&&b.subarray(12,16).toString('ascii')==='IHDR'&&b.readUInt32BE(16)===512&&b.readUInt32BE(20)===512&&
  b[24]===8&&b[25]===6;
}
async function cache(folder,p){
 const m=JSON.parse(await bounded(resolve(folder,'source.json'),1024));
 if(m.schema!==1||m.patch!==key(p)||m.bbox!==box(p)||m.license!=='US-Public-Domain'||m.kind!=='orthophoto'||
    m.attribution!==NAIP||!Number.isSafeInteger(m.at)||!Array.isArray(m.sha256)||m.sha256.length!==4||
    m.sha256.some(x=>!shaRE.test(x)))throw Error('NAIP metadata');
 const images=await Promise.all(files.map(f=>bounded(resolve(folder,f),jpgLimit)));
 if(!validImages(images)||images.some((b,i)=>sha(b)!==m.sha256[i]))throw Error('NAIP cache integrity');
 return {images,attribution:NAIP,at:m.at};
}
async function active(f,now,horizon){
 try{const t=JSON.parse(await bounded(f,256)).until;return Number.isSafeInteger(t)&&t>now&&t<=now+horizon;}catch{return false;}
}
async function hold(root,now){
 const f=resolve(root,'service.lock');
 let h;try{h=await open(f,'wx');}
 catch(e){
  if(e.code!=='EEXIST')throw e;
  try{const st=await lstat(f);if(now-st.mtimeMs>30000&&st.isFile())await unlink(f);}catch{}
  return null;
 }
 return async()=>{await h.close();await unlink(f).catch(()=>{});};
}
export async function naipPatch(dir,p,{
 getBytes=(u,h,m)=>get(u,h,m,9000),python=process.env.NIGHTRELAY_GEO_PYTHON,
 offline=process.env.NIGHTRELAY_OFFLINE==='1',
 now=Date.now
}={}){
 const url=naipUrl(p);
 if(!url||process.env.NIGHTRELAY_NAIP==='0')return null;
 const root=resolve(dir,'usda-naip-v1'),folder=resolve(root,key(p));
 const old=await cache(folder,p).catch(()=>null),t=now();
 if(old&&t>=old.at&&t-old.at<ttl)return old;
 if(offline||!python)return old;
 const miss=resolve(root,key(p)+'.retry.json'),throttle=resolve(root,'service.retry.json');
 if(await active(miss,t,24*3600000)||await active(throttle,t,3600000))return old;
 await mkdir(root,{recursive:true});
 // One in flight across Node workers per world; a neighboring patch falls
 // back rather than piling on, and can try again later on movement/revisit.
 const unlock=await hold(root,t);if(!unlock)return old;
 let temp;
 try{
  if(await active(throttle,t,3600000))return old;
  const b=await getBytes(url,NAIP_HOST,pngLimit);
  if(!pngHeader(b))throw Error('NAIP invalid response');
  temp=await mkdtemp(resolve(root,'.naip-'));
  const png=resolve(temp,'source.png');await atomic(png,b);
  await run(python,['-B',fileURLToPath(new URL('./naip-photo.py',import.meta.url)),png,temp],
   {timeout:3500,maxBuffer:8192,windowsHide:true});
  const images=await Promise.all(files.map(f=>bounded(resolve(temp,f),jpgLimit)));
  if(!validImages(images))throw Error('NAIP child invalid');
  await mkdir(folder,{recursive:true});
  await Promise.all(files.map((f,i)=>atomic(resolve(folder,f),images[i])));
  await atomic(resolve(folder,'source.json'),JSON.stringify({schema:1,patch:key(p),bbox:box(p),
   attribution:NAIP,license:'US-Public-Domain',kind:'orthophoto',at:t,sha256:images.map(sha)}));
  return {images,attribution:NAIP,at:t};
 }catch(e){
  const hard=/^HTTP (401|403|429|5[0-9]{2})$/.test(e?.message??'');
  const retry=hard?throttle:miss;
  // Service throttling/errors slow all consumers. No coverage expires by
  // patch; transient client/network faults get a much shorter retry.
  const pause=hard?30*60000:/Time|abort|fetch|network|ENOTFOUND/i.test(e?.message??'')?10*60000:12*3600000;
  await atomic(retry,JSON.stringify({until:t+pause})).catch(()=>{});
  return old;
 }finally{try{if(temp)await rm(temp,{recursive:true,force:true});}finally{await unlock();}}
}
