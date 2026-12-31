// Experimentally bounded background streaming of surveyed airborne laser
// surfaces. The photographed and laser geometries remain independent.
import {execFile,spawn} from 'node:child_process';
import {mkdir,lstat,open,readFile,readdir,rmdir,writeFile,unlink} from 'node:fs/promises';
import {resolve} from 'node:path';
import {fileURLToPath} from 'node:url';
import {promisify} from 'node:util';
import {atomic,sha} from './import-map.mjs';
import {nagasakiTileBounds,nagasakiLidarSources,NAGASAKI_SOURCE} from './nagasaki-lidar-source.mjs';
const here=fileURLToPath(import.meta.url),py=fileURLToPath(new URL('./nagasaki_lidar.py',import.meta.url)),run=promisify(execFile);
const root=dir=>resolve(dir,'measured-lidar-v1'),key=p=>'17-'+p.x+'-'+p.y;
const geomCredit=NAGASAKI_SOURCE+' | AIST 3DDB | GSI DEM & building footprints: https://maps.gsi.go.jp/development/ichiran.html';
const archiveCredit=NAGASAKI_SOURCE+' | Nagasaki Prefecture original LAS | GSI DEM';
const ARCHIVE_METHOD='nagasaki-official-las-surface-v1';
const METHOD='aist-prefecture-lidar-surface-v1',DATUM='provider-ground-tied';
const ID=/^17-\d{1,6}-\d{1,6}$/;const MAX_SCENE=950*1024,MAX_OVERALL=44*1024*1024,MAX_RINGS=384,MAX_AGE=48*3600e3;
const now=Date.now;
async function data(f,max){
 const a=await lstat(f);if(!a.isFile()||a.isSymbolicLink()||a.size<2||a.size>max)throw Error('invalid local evidence receipt');
 const b=await readFile(f);if(b.length!==a.size)throw Error('incomplete local evidence receipt');return b;
}
async function safeDir(f){await mkdir(f,{recursive:true});const s=await lstat(f);if(!s.isDirectory()||s.isSymbolicLink())throw Error('not a managed lidar cache directory');return f;}
const iv=(v,min,max)=>Number.isInteger(v)&&v>=min&&v<=max;
const fv=(v,min,max)=>Number.isFinite(v)&&v>=min&&v<=max;
function ringsOk(rings){
 return Array.isArray(rings)&&rings.length>0&&rings.length<=MAX_RINGS&&rings.every(r=>Array.isArray(r)&&iv(r.length,3,40)&&
  r.every(x=>Array.isArray(x)&&x.length===2&&x.every(n=>fv(n,-.25,1.25))));
}
function anchors(a){
 return Array.isArray(a)&&iv(a.length,4,12)&&a.every(q=>Array.isArray(q)&&q.length===3&&fv(q[0],0,1)&&fv(q[1],0,1)&&fv(q[2],-200,1400));
}
function proof(r){
 if(!r||!iv(r.roofFaces,3,3000)||!iv(r.wallFaces,0,380)||!iv(r.buildings,1,MAX_RINGS)||!iv(r.measuredPoints,64,1_400_000)||
  !fv(r.validatedVerticalDeltaM,-65,65)||!['provider RGB','neutral measured surface','orthophoto roof color only'].includes(r.color))return false;
 if(r.archive){
  const a=r.archive,g=a.ground;
  return /^01[A-Z]{2}[0-9]{4}$/.test(a.sheet)&&/^[a-f0-9]{64}$/.test(a.digest)&&
     iv(g?.points,180,1400000)&&fv(g?.medianM,-.75,.75)&&fv(g?.absP90M,0,2)&&Math.abs(r.validatedVerticalDeltaM)<=.75;
 }
 return Array.isArray(r.providerIds)&&iv(r.providerIds.length,1,2)&&r.providerIds.every(id=>iv(id,1,99_999_999))&&
   new Set(r.providerIds).size===r.providerIds.length&&iv(r.bytes,1,20*1024*1024)&&iv(r.requests,1,84);
}
function faces(r,roof,wall){
 return Array.isArray(r)&&r.length<=3000&&r.length===roof+wall&&r.every(t=>Array.isArray(t)&&t.length===3&&t.every(v=>
   Array.isArray(v)&&v.length===6&&fv(v[0],0,1)&&fv(v[1],0,1)&&fv(v[2],-200,1400)&&v.slice(3).every(c=>iv(c,0,255))));
}
export async function cachedNagasakiLidar(dir,p){
 if(!nagasakiTileBounds(p))return null;
 const d=resolve(root(dir),key(p));
 try{
  if(!(await lstat(d)).isDirectory())return null;
  const rec=JSON.parse(await data(resolve(d,'receipt.json'),8192));
  const b=await data(resolve(d,'surface.json'),MAX_SCENE);
  if(rec?.schema!==1||rec.patch!==key(p)||rec.sha256!==sha(b)||!proof(rec.evidence))return null;
  const s=JSON.parse(b);
  if(s.method!==(rec.evidence.archive?ARCHIVE_METHOD:METHOD)||s.datum!==DATUM||s.credit!==(rec.evidence.archive?archiveCredit:geomCredit)||s.schema!==1||s.id!==rec.id||!/^[0-9a-f]{64}$/.test(s.id)||
      JSON.stringify(s.evidence)!==JSON.stringify(rec.evidence)||!anchors(s.groundAnchors)||
      !faces(s.faces,s.evidence.roofFaces,s.evidence.wallFaces))return null;
  return s;
 }catch{return null;}
}
function startWorker(dir){
 const c=spawn(process.execPath,[here,'--worker',dir],{windowsHide:true,detached:true,stdio:'ignore',env:process.env});
 c.on('error',()=>{});c.unref();
}
const fileEnd='-queued.json';
const retryFile=(dir,p)=>resolve(root(dir),key(p)+'-retry.json');
// Do not install neutral placeholders as walls or roofs. The complete
// surveyed cache (including uncolored geometry) remains intact for analysis.
export function photographedLaserScene(scene){
 const e=scene?.evidence;
 if(e?.color==='provider RGB')return scene;
 if(e?.color!=='orthophoto roof color only'||!proof(e)||!faces(scene.faces,e.roofFaces,e.wallFaces))return null;
 return {...scene,id:e.wallFaces?sha(JSON.stringify([scene.id,'visible-described-roof-only-v1'])):scene.id,
  faces:scene.faces.slice(0,e.roofFaces),evidence:{...e,wallFaces:0}};
}
export async function activeNagasakiLidar(dir,p,{footprints=[],launch=startWorker,clock=now,enqueue=true}={}){
 if(!nagasakiTileBounds(p))return {status:''};
 const scene=await cachedNagasakiLidar(dir,p);
 if(scene){
  const visible=photographedLaserScene(scene);
  return visible?{status:'surveyed laser mesh ready',scene:visible,metricScene:scene}:{status:'survey geometry available; no source colour',metricScene:scene};
 }
 if(process.env.NIGHTRELAY_OFFLINE==='1')return {status:'laser cache only'};
 if(!process.env.NIGHTRELAY_GEO_PYTHON)return {status:'laser decoder unavailable'};
 if(!ringsOk(footprints))return {status:'no mapped roof footprints'};
 try{
  const r=JSON.parse(await data(retryFile(dir,p),1024));
  if(fv(r.until,clock(),clock()+MAX_AGE)&&typeof r.status==='string')return {status:r.status.slice(0,95)};
 }catch{}
 if(!enqueue)return {status:'laser work pending'};
 try{
  const r=await safeDir(root(dir)),job=resolve(r,key(p)+fileEnd);
  let first=false;try{await lstat(job);}catch(e){if(e.code==='ENOENT')first=true;else throw e;}
  // The first scan may stage a few visible neighbors. Only one worker and
  // its youngest non-expired on-screen requests can consume the network.
  if(first){
   let count=0;
   for(const f of await readdir(r)){
    if(!/^17-\d{1,6}-\d{1,6}-queued\.json$/.test(f))continue;
    const x=resolve(r,f);
    try{const s=await lstat(x);
     if(!s.isFile()||s.isSymbolicLink())continue;
     if(clock()-s.mtimeMs>95000){await unlink(x).catch(()=>{});continue;}
     ++count;
    }catch{}
   }
   if(count>=7)return {status:'laser local queue budget'};
   await atomic(job,JSON.stringify({patch:p,footprints,at:clock()}));
  }
  // Extra UE composite subprocesses must not spawn extra workers during a
  // visible range read. Lock creation inside the worker also guards races.
  let busy=false;try{const s=await lstat(resolve(r,'active.lock'));
   busy=s.isFile()&&!s.isSymbolicLink()&&clock()-s.mtimeMs<250000;
  }catch{}
  if(!busy)launch(dir);
  return {status:'laser ground/surface processing'};
 }catch{return {status:'laser cache unavailable'};}
}
async function dem(p){
 const u='https://cyberjapandata.gsi.go.jp/xyz/dem1a_png/17/'+p.x+'/'+p.y+'.png';
 const r=await fetch(u,{signal:AbortSignal.timeout(22000),redirect:'error'});
 if(r.status!==200||!/^image\/png(?:;|$)/i.test(r.headers.get('content-type')??'')||Number(r.headers.get('content-length'))>180000||!r.body)throw Error('official terrain control unavailable');
 const reader=r.body.getReader(),chunks=[];let n=0;
 try{for(;;){const x=await reader.read();if(x.done)break;
  if((n+=x.value.length)>180000){await reader.cancel();throw Error('terrain control byte limit');}
  chunks.push(x.value);
 }}finally{reader.releaseLock();}
 const b=Buffer.concat(chunks);
 if(b.length<60||b.subarray(0,8).toString('hex')!=='89504e470d0a1a0a'||b.readUInt32BE(16)!==256||b.readUInt32BE(20)!==256)throw Error('invalid official terrain control');
 return b;
}
async function decode(input){
 const env={...process.env,PYTHONDONTWRITEBYTECODE:'1',OPENBLAS_NUM_THREADS:'1',OMP_NUM_THREADS:'1',GDAL_NUM_THREADS:'1'};
 const cmd=process.env.NIGHTRELAY_GEO_PYTHON;if(typeof cmd!=='string'||!cmd)throw Error('laser decoder unavailable');
 const {stdout}=await run(cmd,[py,input],{env,windowsHide:true,timeout:155000,maxBuffer:MAX_SCENE});
 return JSON.parse(stdout);
}
async function trim(dir,keep){
 const r=root(dir),dirs=[];
 for(const ent of await readdir(r,{withFileTypes:true})){
  if(ent.isSymbolicLink())continue;
  if(ent.isDirectory()&&ID.test(ent.name)){
   const f=resolve(r,ent.name);
   try{const entries=await readdir(f,{withFileTypes:true});
    if(entries.length!==2||entries.some(v=>!v.isFile()||v.isSymbolicLink()||!['receipt.json','surface.json'].includes(v.name)))continue;
    const [a,b]=await Promise.all([lstat(resolve(f,'receipt.json')),lstat(resolve(f,'surface.json'))]);
    if(a.size>8192||b.size>MAX_SCENE)continue;
    const receipt=JSON.parse(await data(resolve(f,'receipt.json'),8192));
    if(receipt.schema===1&&receipt.patch===ent.name&&receipt.license==='CC BY 4.0')dirs.push({name:ent.name,f,size:a.size+b.size,mtime:a.mtimeMs});
   }catch{}
  }else if(ent.isFile()&&/^17-\d{1,6}-\d{1,6}-(?:queued|retry)\.json$/.test(ent.name)){
   const f=resolve(r,ent.name);try{if(now()-(await lstat(f)).mtimeMs>MAX_AGE)await unlink(f);}catch{}
  }
 }
 let sum=0,count=0;
 for(const item of dirs.sort((a,b)=>(b.name===keep)-(a.name===keep)||b.mtime-a.mtime)){
  if((++count>56||(sum+=item.size)>MAX_OVERALL)&&item.name!==keep){
   await unlink(resolve(item.f,'receipt.json')).catch(()=>{});await unlink(resolve(item.f,'surface.json')).catch(()=>{});
   await rmdir(item.f).catch(()=>{});
  }
 }
}
export async function produceNagasakiLidar(dir,p,footprints,{discover=nagasakiLidarSources,ground=dem,processor=decode,clock=now}={}){
 if(!nagasakiTileBounds(p)||!ringsOk(footprints))return {status:'no lidar coverage for patch'};
 const r=await safeDir(root(dir));
 const defer=async(status,ms=5*3600e3,detail='')=>{
  await atomic(retryFile(dir,p),JSON.stringify({status,detail:String(detail).slice(0,260),until:clock()+ms}));
  return {status,detail};
 };
 let tmp,done=[];
 try{
  const ss=await discover(p,{reportFailure:true});
  if(!Array.isArray(ss)||!ss.length)return defer('no licensed laser survey in this patch',12*3600e3);
  const source=ss.slice(0,2); // already approved/catalog licensed and intersecting
  const b=await ground(p);
  if(!Buffer.isBuffer(b)||b.length>180000)throw Error('invalid or large local terrain control');
  tmp=await safeDir(resolve(r,'worker-'+process.pid));
  const input=resolve(tmp,'input.json'),control=resolve(tmp,'ground.png');
  await writeFile(control,b,{flag:'wx'});done.push(control);
  await writeFile(input,JSON.stringify({patch:p,footprints,sources:source}),{flag:'wx'});done.push(input);
  const q=await processor(input);
  if(q?.state!=='ready')return defer('laser 3D evidence not verified',3*3600e3,q?.detail??'');
  const evidence=Object.fromEntries(['roofFaces','wallFaces','buildings','measuredPoints','providerIds','bytes','requests','checks','validatedVerticalDeltaM','color'].map(k=>[k,q[k]]));
  if(!proof(evidence)||!q.providerIds.every(id=>source.some(a=>a.id===id))||!anchors(q.anchors)||!faces(q.faces,q.roofFaces,q.wallFaces))throw Error('invalid measured surface proof');
  const id=sha(Buffer.from(JSON.stringify([p,evidence,q.anchors,q.faces])));
  const scene={schema:1,id,method:METHOD,datum:DATUM,credit:geomCredit,groundAnchors:q.anchors,faces:q.faces,evidence};
  const payload=Buffer.from(JSON.stringify(scene));if(payload.length>MAX_SCENE)throw Error('derived mesh exceeds cache limit');
  const out=await safeDir(resolve(r,key(p)));
  await atomic(resolve(out,'surface.json'),payload);
  await atomic(resolve(out,'receipt.json'),JSON.stringify({schema:1,patch:key(p),id,license:'CC BY 4.0',sha256:sha(payload),evidence}));
  await unlink(retryFile(dir,p)).catch(()=>{});
  await trim(dir,key(p));return {status:'surveyed laser mesh ready',scene};
 }catch(e){return defer('laser loading deferred',2*3600e3,String(e.message));}
 finally{
  for(const f of done)await unlink(f).catch(()=>{});
  if(tmp)await rmdir(tmp).catch(()=>{});
 }
}
export async function drainLidar(dir,{clock=now,prepare=produceNagasakiLidar}={}){
 const r=await safeDir(root(dir)),l=resolve(r,'active.lock');let lock;
 try{lock=await open(l,'wx');}catch(e){
  if(e.code!=='EEXIST')throw e;
  try{const s=await lstat(l);
   if(!s.isFile()||s.isSymbolicLink()||clock()-s.mtimeMs<250000)return 0;
   const d=JSON.parse(await data(l,120));if(!iv(d.pid,1,2147483647))return 0;
   try{process.kill(d.pid,0);return 0;}catch(x){if(x.code!=='ESRCH')return 0;}
   await unlink(l);lock=await open(l,'wx');
  }catch{return 0;}
 }
 try{
  await lock.writeFile(JSON.stringify({pid:process.pid}));await lock.close();lock=null;
  const fs=await readdir(r);const jobs=[];
  for(const name of fs){
   if(!/^17-\d{1,6}-\d{1,6}-queued\.json$/.test(name))continue;
   const f=resolve(r,name);
   try{const q=JSON.parse(await data(f,350000));
    if(!nagasakiTileBounds(q.patch)||name!==key(q.patch)+fileEnd||!ringsOk(q.footprints))continue;
    if(!fv(q.at,clock()-95000,clock()+1000)){await unlink(f).catch(()=>{});continue;}
    jobs.push({q,f});
   }catch{}
  }
  // At most one local job per spawned worker; pause during fast exploration
  // instead of draining unseen neighborhoods in the background.
  jobs.sort((a,b)=>a.q.at-b.q.at);
  if(jobs.length){const {q,f}=jobs[0];await prepare(dir,q.patch,q.footprints);await unlink(f).catch(()=>{});}
  return jobs.length?1:0;
 }finally{if(lock)await lock.close().catch(()=>{});await unlink(l).catch(()=>{});}
}
if(process.argv[1]&&resolve(process.argv[1])===here&&process.argv[2]==='--worker'&&process.argv[3])
 await drainLidar(resolve(process.argv[3])).catch(()=>{process.exitCode=1;});

// Explicit local intake; never auto-download hundreds of megabytes during travel.
export async function importPrefectureArchive(dir,source,digest,sheet,p,demPath,hintsPath){
 if(!nagasakiTileBounds(p)||!/^01[A-Z]{2}[0-9]{4}$/.test(sheet??'')||!(/^[a-f0-9]{64}$/.test(digest??'')))
  throw Error('Invalid official survey identity');
 const python=process.env.NIGHTRELAY_GEO_PYTHON;
 if(!python)throw Error('Managed point-cloud decoder unavailable');
 const env={...process.env,PYTHONDONTWRITEBYTECODE:'1',OPENBLAS_NUM_THREADS:'1'};
 const audit=fileURLToPath(new URL('./nagasaki_las_audit.py',import.meta.url));
 const args=[audit,resolve(source),'--sha256',digest,'--sheet',sheet,'--tile',String(p.x),String(p.y),
  '--provider-epsg','6669','--dem',resolve(demPath),'--footprints',resolve(hintsPath),'--mesh'];
 const result=JSON.parse((await run(python,args,{env,windowsHide:true,timeout:155000,maxBuffer:4*MAX_SCENE})).stdout);
 if(result?.state!=='ready')return result;
 const q=result.surface,a=result.archive,g=a?.groundComparison;
 if(a?.archiveSHA256!==digest||a.sheet!==sheet||a.crs!==6669||a.patch?.x!==p.x||a.patch?.y!==p.y||a.patch?.z!==p.z||
    !iv(g?.points,180,1400000)||!fv(g?.medianM,-.75,.75)||!fv(g?.absP90M,0,2)||!fv(q?.validatedVerticalDeltaM,-.75,.75))
    throw Error('Archive ground or identity not confirmed');
 const evidence=Object.fromEntries(['roofFaces','wallFaces','buildings','measuredPoints','checks','validatedVerticalDeltaM','color'].map(k=>[k,q[k]]));
 evidence.archive={sheet,digest,ground:g,wallBuildingGroups:q.wallBuildingGroups,candidateWallBuildingGroups:q.candidateWallBuildingGroups};
 if(!proof(evidence)||!anchors(q.anchors)||!faces(q.faces,q.roofFaces,q.wallFaces))throw Error('Invalid official archive measured surface proof');
 const id=sha(JSON.stringify([p,evidence,q.anchors,q.faces])),scene={schema:1,id,method:ARCHIVE_METHOD,datum:DATUM,credit:archiveCredit,groundAnchors:q.anchors,faces:q.faces,evidence};
 const payload=Buffer.from(JSON.stringify(scene));
 if(payload.length>MAX_SCENE)throw Error('Derived archive mesh exceeds budget');
 const rootDir=await safeDir(root(dir)),out=await safeDir(resolve(rootDir,key(p)));
 const cur=await cachedNagasakiLidar(dir,p);
 if(cur&&cur.method===METHOD)throw Error('Retain the existing verified AIST layer; do not overwrite it');
 await atomic(resolve(out,'surface.json'),payload);
 await atomic(resolve(out,'receipt.json'),JSON.stringify({schema:1,patch:key(p),id,license:'CC BY 4.0',sha256:sha(payload),evidence}));
 return {state:'ready',archive:a,evidence};
}
if(process.argv[1]&&resolve(process.argv[1])===here&&process.argv[2]==='--import-official-las'){
 const [dir,source,hash,sheet,x,y,demPath,hintsPath]=process.argv.slice(3);
 try{console.log(JSON.stringify(await importPrefectureArchive(resolve(dir),source,hash,sheet,{z:17,x:Number(x),y:Number(y)},demPath,hintsPath)));}
 catch(e){console.error(String(e.message));process.exitCode=1;}
}
