// Independent four-child high-LOD request. No MSFS interception or Google unofficial endpoint.
import {isJapanPhoto} from './jp-photo-region.mjs';
import {mkdir,open,readFile,stat,unlink} from 'node:fs/promises';
import {resolve} from 'node:path';
import {fileURLToPath} from 'node:url';
import {get,atomic,sha} from './import-map.mjs';
import {jpegSize,tileCenter} from './window.mjs';
import {swiss,swissUrl,SWISS} from './regional-photo.mjs';
import {GSI,publishFrame,sharedTile} from './shared-photo.mjs';
import {readExternalPatch} from './detail.mjs';
import {exportMSFS} from './msfs-runtime.mjs';
import {setTimeout as delay} from 'node:timers/promises';
import {randomUUID} from 'node:crypto';
import {openAerialPatch} from './open-aerial.mjs';
import {NAIP_HOST,naipPatch} from './naip-photo.mjs';
const valid=t=>t.z===17&&[t.x,t.y].every(v=>Number.isInteger(v)&&v>=0&&v<2**17);
// Both the near-ground display and the composite can request the same four
// images. A per-patch lease coalesces work across their separate Node processes.
async function lease(dir,patch,timeoutMs=8500){
 const folder=resolve(dir,'near-photo-leases');
 await mkdir(folder,{recursive:true});
 const path=resolve(folder,'17-'+patch.x+'-'+patch.y+'.lock'),end=Date.now()+timeoutMs;
 const owner=JSON.stringify({pid:process.pid,token:randomUUID()});
 for(;;){
  try{
   const f=await open(path,'wx');
   try{await f.writeFile(owner);}finally{await f.close();}
   return async()=>{
    if(await readFile(path,'utf8').catch(()=>null)===owner)await unlink(path).catch(()=>{});
   };
  }catch(e){
   if(e.code!=='EEXIST')throw e;
   const current=await readFile(path,'utf8').catch(()=>null);
   let stopped=false;try{
    const p=JSON.parse(current);
    if(Number.isSafeInteger(p?.pid)&&p.pid>0&&p.pid!==process.pid)process.kill(p.pid,0);
   }catch(e){stopped=e.code==='ESRCH';}
   const mtime=await stat(path).then(s=>s.mtimeMs,()=>Date.now());
   if((stopped||Date.now()-mtime>90000)&&await readFile(path,'utf8').catch(()=>null)===current){
    await unlink(path).catch(()=>{});continue;
   }
   if(Date.now()>=end)return null;
   await delay(90);
  }
 }
}
// Pure disk path for a cached camera patch: no lease or network waiter.
export async function cachedNearPhoto(dir,parent,out){
 if(!valid(parent))throw Error('Invalid near photo coordinate');
 const children=await Promise.all([0,1,2,3].map(i=>sharedTile(dir,{z:18,x:parent.x*2+i%2,y:parent.y*2+(i>>1)})));
 const first=children[0];
 if(!first||children.some(c=>!c||c.id!==first.id||c.attribution!==first.attribution))
  return {ready:false,reason:'Canonical imagery incomplete',parent};
 if(out){
  await mkdir(out,{recursive:true});
  await Promise.all(children.map((c,i)=>atomic(resolve(out,i+'.jpg'),c.bytes)));
 }
 return {ready:true,parent,attribution:first.attribution,photoId:first.id};
}
export async function nearPhoto(dir,parent,out,{getBytes=(u,h,m)=>get(u,h,m,h===NAIP_HOST?9000:6000),exportCache=exportMSFS,openAerial=openAerialPatch,naip=naipPatch}={}){
 if(!valid(parent))throw Error('Invalid near photo coordinate');
 const root={z:14,x:Math.floor(parent.x/8),y:Math.floor(parent.y/8)};
 const patch=[parent.x%8,parent.y%8],external=resolve(dir,'external-xyz'),p=tileCenter(root),useSwiss=swiss(root);
 const region=useSwiss||(isJapanPhoto(p.lat,p.lon));
 const folder=resolve(dir,'regions','14-'+root.x+'-'+root.y),source=useSwiss?'swiss':'gsi';
 const local=async()=>{
  const files=await Promise.all(Array.from({length:4},async(_,i)=>{
   const x=patch[0]*2+i%2,y=patch[1]*2+Math.floor(i/2),file=resolve(folder,source+'-photo-hd18-'+x+'-'+y+'.jpg');
   try{
    if((await stat(file)).size>4*1024*1024)return {x,y,file};
    const b=await readFile(file),sz=jpegSize(b);
    if(sz.w===256&&sz.h===256&&sha(b)===(await readFile(file+'.sha256','utf8')).trim())return {x,y,file,b};
   }catch{}
   // A legacy map prefetch of this official tile can be reused, provided
   // its own byte hash and exact XYZ cell are valid.
   const base=resolve(dir,'map-atlas',(useSwiss?'swiss-':'')+'18-'+(root.x*16+x)+'-'+(root.y*16+y)+'.jpg');
   try{
    const st=await stat(base);if(st.isFile()&&st.size>0&&st.size<=4*1024*1024){
     const b=await readFile(base),sz=jpegSize(b);
     if(sz.w===256&&sz.h===256&&sha(b)===(await readFile(base+'.sha256','utf8')).trim())return {x,y,file,b};
    }
   }catch{}
   return {x,y,file};
  }));
  return files;
 };
 const selection=files=>({images:files.map(f=>f.b),attribution:useSwiss?SWISS:GSI});
 const previous=async()=>readExternalPatch(external,parent,jpegSize).catch(()=>null);
 const publish=async(found)=>{
  const frame=await publishFrame(dir,parent,found.images,found.attribution);
  if(out){await mkdir(out,{recursive:true});await Promise.all(found.images.map((b,i)=>atomic(resolve(out,i+'.jpg'),b)));}
  return {ready:true,parent,attribution:found.attribution,photoId:frame.id};
 };
 const signed=await previous();
 if(signed)return publish(signed);
 const cacheConfig=(await stat(resolve(dir,'msfs-source.json')).catch(()=>null))?.isFile();
 // A full, checked atlas can be reused without acquiring a write lock.
 if(region&&!cacheConfig&&exportCache===exportMSFS){
  const cached=await local();
  if(cached.every(f=>f.b))return publish(selection(cached));
 }
 const reuse=()=>cachedNearPhoto(dir,parent,out).catch(()=>null);
 const release=await lease(dir,parent);
 if(!release){const cache=await reuse();return cache?.ready?cache:{ready:false,reason:'Near imagery already being fetched',parent};}
 try{
  let found=await previous();
  if(!found)try{if(await exportCache(dir,root,{grid:16,patch,timeoutMs:3000}))found=await previous();}catch{}
  if(found)return await publish(found);
  const community=async()=>{try{return await openAerial(dir,parent,{getBytes});}catch{return null;}};
  if(!region){
   const candidate=await naip(dir,parent,{getBytes}).catch(()=>null)??await community();
   if(candidate)return await publish(candidate);
   const cache=await reuse();return cache?.ready?cache:{ready:false,reason:'No licensed high-resolution coverage',parent};
  }
  await mkdir(folder,{recursive:true});
  const files=await local();
  const settled=await Promise.allSettled(files.map(async f=>{
   if(f.b)return f.b;
   const child={z:18,x:root.x*16+f.x,y:root.y*16+f.y};
   const u=useSwiss?swissUrl(child):'https://cyberjapandata.gsi.go.jp/xyz/seamlessphoto/18/'+child.x+'/'+child.y+'.jpg';
   const b=await getBytes(u,useSwiss?'wmts.geo.admin.ch':'cyberjapandata.gsi.go.jp',4*1024*1024),sz=jpegSize(b);
   if(sz.w!==256||sz.h!==256)throw Error('Unexpected child dimensions');
   await atomic(f.file,b);await atomic(f.file+'.sha256',sha(b));return b;
  }));
  if(settled.some(s=>s.status==='rejected')){
   const candidate=await community();
   if(candidate)return await publish(candidate);
   const cache=await reuse();return cache?.ready?cache:{ready:false,reason:'One or more child images unavailable',parent};
  }
  return await publish({images:settled.map(s=>s.value),attribution:useSwiss?SWISS:GSI});
 }finally{await release();}
}
if(process.argv[1]&&resolve(process.argv[1])===fileURLToPath(import.meta.url)){
 const [x,y,id,mode]=process.argv.slice(2);if(!/^[a-f0-9]{32}$/i.test(id??'')||(mode!==undefined&&mode!=='--cache-only'))throw Error('Invalid request ID');const dir=resolve(process.env.NIGHTRELAY_WORLD_DIR??'world'),out=resolve(dir,'runtime',id+'.near');await mkdir(resolve(dir,'runtime'),{recursive:true});
 try{const r=await (mode==='--cache-only'?cachedNearPhoto:nearPhoto)(dir,{z:17,x:Number(x),y:Number(y)},out);await atomic(out+'.json',JSON.stringify(r));}catch(e){await atomic(out+'.json',JSON.stringify({ready:false,reason:String(e.message).slice(0,160)}));process.exitCode=1;}
}
