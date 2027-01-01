// Approved capture index -> bounded acquisition -> stereo reconstruction -> existing survey renderer.
import {readFile,stat,mkdir,realpath,rm,mkdtemp} from 'node:fs/promises';
import {resolve,relative,isAbsolute,dirname,join} from 'node:path';
import {tmpdir} from 'node:os';import {fileURLToPath} from 'node:url';import {execFile} from 'node:child_process';import {promisify} from 'node:util';
import {get,atomic,sha} from './import-map.mjs';import {validateSurvey} from './composite-survey.mjs';import {jpegSize} from './window.mjs';
const script=fileURLToPath(new URL('./capture-reconstruct.py',import.meta.url));const maxImage=8*1024*1024, maxDoc=128*1024, maxResult=2*1024*1024;
const finite=Number.isFinite,between=(x,a,b)=>finite(x)&&x>=a&&x<=b,vec=(v,n)=>Array.isArray(v)&&v.length===n&&v.every(finite),hash=s=>typeof s==='string'&&/^[a-f0-9]{64}$/.test(s),deny=s=>/google|googleapis|gstatic|cesium\s*ion|bing|virtualearth/i.test(s);
const safeLabel=s=>typeof s==='string'&&s.trim().length>0&&s.length<=200&&!deny(s);
const contained=(base,path)=>{const r=relative(base,path);return r&&!isAbsolute(r)&&r!=='..'&&!r.startsWith('..'+(process.platform==='win32'?'\\':'/'));};
function asset(a){if(!a||!hash(a.sha256)||Boolean(a.url)===Boolean(a.file))return false;if(a.file)return typeof a.file==='string'&&a.file.length<=200&&/^[a-zA-Z0-9_. /-]+$/.test(a.file)&&!a.file.split('/').some(s=>s==='..'||s==='.'||!s)&&!isAbsolute(a.file);
 try{const u=new URL(a.url);return u.protocol==='https:'&&!u.username&&!u.password&&!u.search&&!u.hash&&!u.port&&!deny(u.hostname)&&u.hostname.includes('.')&&!/^\d|^localhost|\.local$|\.internal$/i.test(u.hostname)&&u.hostname===a.approvedHost;}catch{return false;}}
export function captureManifest(d,p){
 if(d?.schema!==1||d.patch?.z!==17||d.patch.x!==p.x||d.patch.y!==p.y||d.datum!=='WGS84-ellipsoid'||d.rightsConfirmed!==true||d.derivativesAllowed!==true||!safeLabel(d.source)||!safeLabel(d.license)||!between(d.poseErrorM,0,.10)||!Array.isArray(d.imageSize)||d.imageSize.length!==2||!d.imageSize.every(v=>Number.isInteger(v)&&between(v,256,1600))||d.imageSize[0]*d.imageSize[1]>1600000||!asset(d.left)||!asset(d.right)||d.left.sha256===d.right.sha256)return false;
 if(process.env.NIGHTRELAY_NONCOMMERCIAL==='0'&&(d.noncommercial!==false||/non.?commercial|(?:^|[ -])NC(?:$|[ -])/i.test(d.license)))return false;
 const grid=g=>['ground','road','sidewalk','vegetation'].includes(g?.kind)&&[g.width,g.height].every(n=>Number.isInteger(n)&&between(n,2,17))&&vec(g.bounds,4)&&g.bounds.every(n=>between(n,0,1))&&g.bounds[2]-g.bounds[0]>=.001&&g.bounds[3]-g.bounds[1]>=.001&&g.bounds[2]-g.bounds[0]<=.10&&g.bounds[3]-g.bounds[1]<=.10;
 const facade=f=>typeof f?.buildingId==='string'&&f.buildingId.length>0&&f.buildingId.length<=160&&[f.a,f.b].every(a=>vec(a,2)&&a.every(n=>between(n,-1,2)))&&Math.hypot(f.a[0]-f.b[0],f.a[1]-f.b[1])>=1e-6&&between(f.base,-500,10000)&&between(f.top,f.base+.5,f.base+1000);
 return Array.isArray(d.grids)&&d.grids.length<=8&&d.grids.every(grid)&&Array.isArray(d.facades??[])&&(d.facades??[]).length<=4&&(d.facades??[]).every(facade)&&d.grids.length+(d.facades??[]).length>0;
}
async function bounded(path,max){const s=await stat(path);if(!s.isFile()||s.size<=0||s.size>max)throw Error('invalid file size');const b=await readFile(path);if(b.length>max)throw Error('invalid file size');return b;}
async function acquire(folder,a,download){let b;if(a.file){const root=await realpath(folder),p=await realpath(resolve(root,a.file));if(!contained(root,p))throw Error('capture path escapes index');b=await bounded(p,maxImage);}else b=await download(a.url,a.approvedHost,maxImage,6000);if(!Buffer.isBuffer(b)||b.length>maxImage||sha(b)!==a.sha256)throw Error('capture image SHA-256 mismatch');return b;}
async function defaultRun(args){const python=process.env.NIGHTRELAY_CAPTURE_PYTHON||process.env.NIGHTRELAY_GEO_PYTHON;if(!python||!isAbsolute(python))throw Error('capture Python not configured');await promisify(execFile)(python,['-B',script,...args],{timeout:25000,windowsHide:true,maxBuffer:128*1024,env:{...process.env,PYTHONDONTWRITEBYTECODE:'1'}});}
async function decoded(doc,p,atlas,out){const survey=validateSurvey(doc,p);if(!survey||(!survey.surfaces.length&&!survey.facades.length))return null;if(survey.facades.length){try{const s=jpegSize(atlas);if(s.w!==512||s.h!==512||sha(atlas)!==doc.atlasHash)throw Error('atlas mismatch');await atomic(resolve(out,'facades.jpg'),atlas);}catch{survey.facades=[];}}
 if(!survey.surfaces.length&&!survey.facades.length)return null;return survey;}
// Only explicitly approved providers, an exact patch, strict same-origin
// manifests/images and bounded requests. Returned order follows the registry.
async function captureRegistry(folder,providerTest){
 try{
  const raw=await bounded(resolve(folder,'providers.json'),maxDoc),d=JSON.parse(raw);
  if(d?.schema!==1||!Array.isArray(d.providers)||d.providers.length>4)return null;
  return {id:sha(raw),providers:d.providers.filter(v=>{
   try{return providerTest(v)&&v?.rightsConfirmed===true&&v.derivativesAllowed===true&&safeLabel(v.source)&&safeLabel(v.license)&&
    typeof v.template==='string'&&['{z}','{x}','{y}'].every(t=>v.template.includes(t))&&
    (process.env.NIGHTRELAY_NONCOMMERCIAL!=='0'||v.noncommercial===false);}catch{return false;}
  })};
 }catch{return null;}
}
async function remoteCapture(folder,p,name,download,provider,{validate,cacheOnly}){
 try{
  const url=provider.template.replaceAll('{z}','17').replaceAll('{x}',String(p.x)).replaceAll('{y}',String(p.y));
  if(!asset({url,approvedHost:provider.approvedHost,sha256:'0'.repeat(64)}))return null;
  const cached=resolve(folder,'provider-index-cache'),entry=resolve(cached,sha(JSON.stringify(provider)).slice(0,32)+'-'+name);
  let raw,hit=false;
  try{if(Date.now()-(await stat(entry)).mtimeMs<24*3600*1000){raw=await bounded(entry,maxDoc);hit=true;}}catch{}
  if(!raw){if(cacheOnly||process.env.NIGHTRELAY_OFFLINE==='1')return null;raw=await download(url,provider.approvedHost,maxDoc,4000);if(!Buffer.isBuffer(raw)||!raw.length||raw.length>maxDoc)return null;}
  const d=JSON.parse(raw),views=d.schema===2?d.views:[d.left,d.right];
  if(!validate(d,p)||d.sourceAttribution!==undefined||d.source!==provider.source||d.license!==provider.license||d.noncommercial!==provider.noncommercial||
    !Array.isArray(views)||views.some(a=>!a?.url||a.approvedHost!==provider.approvedHost))return null;
  if(!hit){await mkdir(cached,{recursive:true});await atomic(entry,raw);}
  return raw;
 }catch{return null;}
}
export async function captureDescriptor(folder,p,download,{validate=captureManifest,cacheOnly=false,providerTest=()=>true}={}){
 const name='17-'+p.x+'-'+p.y+'.json';
 try{return await bounded(resolve(folder,name),maxDoc);}catch(e){if(e.code!=='ENOENT')return null;}
 const registry=await captureRegistry(folder,providerTest);
 for(const provider of registry?.providers??[]){
  const raw=await remoteCapture(folder,p,name,download,provider,{validate,cacheOnly});
  if(raw)return raw;
 }
 return null;
}
export async function captureSources(folder,p,download,{validate,cacheOnly,providerTest,skipRemote=()=>false}){
 const name='17-'+p.x+'-'+p.y+'.json',catalog=await captureRegistry(folder,providerTest);
 let local=null;
 try{local=await bounded(resolve(folder,name),maxDoc);}catch{}
 const providers=catalog?.providers??[],descriptors=[],registry=providers.length?catalog.id:'';
 const cachedOnly=cacheOnly||await skipRemote(registry);
 for(let i=0;i<providers.length;i+=2){
  const batch=await Promise.all(providers.slice(i,i+2).map(v=>remoteCapture(folder,p,name,download,v,{validate,cacheOnly:cachedOnly})));
  descriptors.push(...batch.filter(Boolean));
 }
 return {local,descriptors,registry,expected:providers.length};
}
export async function autoCapture(dir,p,out,{download=get,run=defaultRun}={}){
 const folder=resolve(dir,'composite-capture');let raw,d;try{raw=await captureDescriptor(folder,p,download);if(!raw)return null;d=JSON.parse(raw);if(!captureManifest(d,p))return null;}catch{return null;}
 const cache=resolve(dir,'composite-capture-cache'),key=sha(Buffer.concat([raw,await readFile(script),await readFile(fileURLToPath(import.meta.url))])),cached=resolve(cache,`17-${p.x}-${p.y}`);await mkdir(cached,{recursive:true});
 const resultFile=resolve(cached,'survey.json'),receipt=resolve(cached,'receipt.json'),atlasFile=resolve(cached,'atlas.jpg');
 try{const r=JSON.parse(await bounded(receipt,4096));const b=await bounded(resultFile,maxResult);if(r.key!==key||r.hash!==sha(b))throw Error('cache mismatch');const doc=JSON.parse(b),img=doc.atlasHash?await bounded(atlasFile,4*1024*1024):null;const s=await decoded(doc,p,img,out);if(s)return s;}catch{}
 // Do not block ordinary map streaming when no approved capture exists or it fails.
 let temp;try{temp=await mkdtemp(join(tmpdir(),'nr-capture-'));const [l,r]=await Promise.all([acquire(folder,d.left,download),acquire(folder,d.right,download)]);const files=['capture.json','left.image','right.image','result.json','atlas.jpg'].map(n=>resolve(temp,n));await Promise.all([atomic(files[0],raw),atomic(files[1],l),atomic(files[2],r)]);await run(files);const result=JSON.parse(await bounded(files[3],maxResult));
 if(!between(result.stats?.maxDepthEnvelopeM,0,.3)||!between(result.stats?.epipolarMedianPx,0,.65)||!Number.isInteger(result.stats?.features)||result.stats.features<24||!Number.isInteger(result.stats?.acceptedPixels)||result.stats.acceptedPixels<100)throw Error('stereo verification failed');
 const doc={schema:1,patch:p,datum:d.datum,rightsConfirmed:true,derivativesAllowed:true,source:d.source,license:d.license,noncommercial:d.noncommercial,method:'registered-multiview',registrationErrorM:result.stats.maxDepthEnvelopeM,grids:result.grids,facades:result.facades};let img=null;
 if(doc.facades?.length){img=await bounded(files[4],4*1024*1024);doc.atlasHash=sha(img);}
 const b=Buffer.from(JSON.stringify(doc));if(b.length>maxResult)throw Error('result too large');const s=await decoded(doc,p,img,out);if(!s)return null;
 // Receipts commit last. Original imagery remains untouched; successful output reused by patch.
 if(img)await atomic(atlasFile,img);await atomic(resultFile,b);await atomic(receipt,JSON.stringify({key,hash:sha(b),stats:result.stats}));return s;
 }catch(e){console.error('Capture reconstruction skipped:',String(e.message).slice(0,180));return null;}finally{if(temp)await rm(temp,{recursive:true,force:true});}
}
