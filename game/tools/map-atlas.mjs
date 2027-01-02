// On-demand imagery. NASA GIBS is a low-resolution global fallback, not street imagery.
import {isJapanPhoto} from './jp-photo-region.mjs';
import {readFile,mkdir,stat,rm} from 'node:fs/promises';
import {resolve} from 'node:path';
import {fileURLToPath} from 'node:url';
import {get,sha,atomic,tileAt} from './import-map.mjs';
import {jpegSize,tileCenter} from './window.mjs';
import {sentinelTile} from './sentinel.mjs';
import {sentinelView} from './sentinel-view.mjs';
import {swiss,swissUrl} from './regional-photo.mjs';
import {exportMSFS} from './msfs-runtime.mjs';
import {readExternalPhoto} from './detail.mjs';
import {eoxUrl,ncEnabled} from './nc-data.mjs';
import {activeTemporalGround,nasaGround,NASA_GROUND_CREDIT} from './temporal-ground.mjs';
import {nearPhoto} from './near-photo.mjs';
import {GSI,sharedTile} from './shared-photo.mjs';
import {atlasTransport} from './atlas-transport.mjs';
import {atlasGeography} from './atlas-geography.mjs';
export const NASA=NASA_GROUND_CREDIT;
export {GSI};
const base='https://gibs.earthdata.nasa.gov/wms/';
export function globalUrl(){return base+'epsg4326/best/wms.cgi?SERVICE=WMS&VERSION=1.1.1&REQUEST=GetMap&LAYERS=BlueMarble_ShadedRelief_Bathymetry&STYLES=&SRS=EPSG:4326&BBOX=-180,-90,180,90&WIDTH=2048&HEIGHT=1024&FORMAT=image/jpeg';}
export function groundUrl(t){return nasaGround(t);}
export function japan(t){let p=tileCenter(t);return isJapanPhoto(p.lat,p.lon);}
export async function cachedJpeg(file,url,host,getBytes=get,dimensions){await mkdir(resolve(file,'..'),{recursive:true});let valid=b=>{let s=jpegSize(b);if(dimensions&&(s.w!==dimensions[0]||s.h!==dimensions[1]))throw Error('Unexpected image dimensions');};try{let s=await stat(file);if(s.size>8*1024*1024)throw Error('Size');let b=await readFile(file);if(sha(b)!==(await readFile(file+'.sha256','utf8')).trim())throw Error('SHA');valid(b);return false;}catch{let b=await getBytes(url,host,8*1024*1024);if(b.length>8*1024*1024)throw Error('Image budget');valid(b);await atomic(file,b);await atomic(file+'.sha256',sha(b));return true;}}
// Bounds are supplied by the projected viewport. The library default remains
// the original 3 x 3 neighborhood for offline callers and cache builders.
export async function atlas(lat,lon,z,dir,getBytes=get,viewport=null,control=null){
 const current=control?.current??(()=>true);
 const once=control?.once??((key,fn)=>fn());
 const ready=control?.ready??(()=>{});
 if(!Number.isFinite(lat)||Math.abs(lat)>89.9||!Number.isFinite(lon)||lon< -180||lon>=180||!Number.isInteger(z)||z<0||z>18)throw Error('Invalid atlas request');
 const folder=resolve(dir,'map-atlas'),warnings=[];
 let downloaded=0;
 const warn=e=>warnings.push(String(e?.message??e).slice(0,220));
 const priority=(score=0)=>control?.lane?control.lane((control.parent ? .45 : 0)+score):getBytes;
 const fetchImage=async(file,url,host,size=[256,256],score=0)=>{
  try{
   if(await cachedJpeg(resolve(folder,file),url,host,priority(score),size))downloaded++;
   return true;
  }catch(e){warn(e);return false;}
 };
 // A missing NASA overview must not block a cache hit at street scale.
 const globe=once('earth',()=>fetchImage('earth.jpg',globalUrl(),'gibs.earthdata.nasa.gov',[2048,1024],z<6?0:18)).then(ok=>{if(ok)ready('earth');});
 if(z>=(control?6:8)&&Math.abs(lat)<85){
  const c=tileAt(lat,lon,z),n=2**z;
  const bounded=v=>Number.isInteger(v)?Math.min(5,Math.max(0,v)):1;
  const [west,east,north,south]=[0,1,2,3].map(i=>bounded(viewport?.[i]));
  const owner={z:14,x:Math.floor(c.x/2**(z-14)),y:Math.floor(c.y/2**(z-14))};
  const temporal=z>=14?once('temporal-'+owner.x+'-'+owner.y,()=>activeTemporalGround(dir,owner)).then(()=>ready('14-'+owner.x+'-'+owner.y)).catch(warn):Promise.resolve();
  // One producer per shared four-child frame. Never issue a competing GET
  // for those children while the shared producer is committing its receipt.
  const shared=z===18?once('shared-'+(c.x>>1)+'-'+(c.y>>1),()=>nearPhoto(dir,{z:17,x:c.x>>1,y:c.y>>1},null,{getBytes:priority(0) })).catch(warn):Promise.resolve();
  let external=null;
  const missing=[],groups=new Map();
  const notifyParent=p=>{
   if(!current())return;
   for(let i=0;i<4;i++)ready('18-'+(p.x*2+i%2)+'-'+(p.y*2+(i>>1)));
  };
  async function tile({t,center,score}){
   const image=(file,url,host)=>fetchImage(file,url,host,[256,256],score);
   const key=t.z+'-'+t.x+'-'+t.y+'.jpg';
   if(t.z<8){
    if(ncEnabled()&&await image('eox-'+key,eoxUrl(t),'tiles.maps.eox.at'))return;
    if(current())await image('nasa-'+key,groundUrl(t),'gibs.earthdata.nasa.gov');
    return;
   }
   if(t.z===18){
    if((t.x>>1)===(c.x>>1)&&(t.y>>1)===(c.y>>1))await shared;
    if(await sharedTile(dir,t))return;
    if(control&&current()&&!swiss(t)&&!japan(t)&&((t.x>>1)!==(c.x>>1)||(t.y>>1)!==(c.y>>1))){
     const p={z:17,x:t.x>>1,y:t.y>>1},k=p.x+'-'+p.y;
     if(!groups.has(k))groups.set(k,{p,k,score});
    }
   }
   if(t.z>=16){
    if(center){
     external??=once('external-'+owner.x+'-'+owner.y+'-'+t.z,()=>exportMSFS(dir,owner,{grid:2**(t.z-14)})).catch(warn);
     await external;
    }
    const f=resolve(folder,'external-'+key);
    try{
     const e=await readExternalPhoto(resolve(dir,'external-xyz'),t,jpegSize);
     await atomic(f,e.bytes);await atomic(f+'.sha256',sha(e.bytes));await atomic(f+'.credit',e.attribution);return;
    }catch{
     await Promise.all(['.credit','','.sha256'].map(ext=>rm(f+ext,{force:true})));
    }
   }
   if(swiss(t)&&await image('swiss-'+key,swissUrl(t),'wmts.geo.admin.ch'))return;
   if(japan(t)&&await image(key,'https://cyberjapandata.gsi.go.jp/xyz/seamlessphoto/'+t.z+'/'+t.x+'/'+t.y+'.jpg','cyberjapandata.gsi.go.jp'))return;
   if(!current())return;
   if(!center&&!control)return;
   if(t.z<=14&&ncEnabled()){ 
    try{if(await image('eox-'+key,eoxUrl(t),'tiles.maps.eox.at'))return;}catch(e){warn(e);}
   }
   if(control&&t.z>=12&&t.z<=14){missing.push({t,score});return;}
   if(!control&&center&&t.z>=12)try{if(await sentinelTile(resolve(folder,'s2-'+key),t,{getBytes:priority(score+2)}))downloaded++;}catch(e){warn(e);}
  }
  const tasks=[];
  for(let dy=-north;dy<=south;dy++)for(let dx=-west;dx<=east;dx++){
   const t={z,x:(c.x+dx+n)%n,y:c.y+dy};
   if(t.y<0||t.y>=n)continue;
   const center=dx===0&&dy===0;
   if(!center&&z>=8&&z<16&&!swiss(t)&&!japan(t)&&!(control&&z<=14&&(z>=12||ncEnabled())))continue;
   tasks.push({t,center,score:dx*dx+dy*dy});
  }
  tasks.sort((a,b)=>a.score-b.score);
  let index=0;
  const pump=async()=>{
   while(index<tasks.length&&current()){
    const job=tasks[index++],{x,y}=job.t,key=z+'-'+x+'-'+y;
    try{
     await once('tile-'+key+((z>=16||z===15)&&job.center?'-focus':''),()=>tile(job));
     if(current())ready(key);
    }catch(e){warn(e);}
   }
  };
  await Promise.all([shared,temporal,...Array.from({length:Math.min(4,tasks.length)},pump)]);
  if(current()&&missing.length){
   const cells=missing.sort((a,b)=>a.score-b.score).map(q=>q.t);
   downloaded+=await sentinelView(folder,cells,{current,get:priority(1.9),ready,warn}).catch(e=>{warn(e);return 0;});
  }
  // Limit the number of high-resolution community / national acquisitions
  // while keeping the four children of each source frame together.
  if(current()&&groups.size){
   const nearby=[...groups.values()].sort((a,b)=>a.score-b.score).slice(0,12);
   async function fill(){
    while(current()&&nearby.length){
     const {p,k,score}=nearby.shift();
     try{
      const hit=await once('shared-'+k,()=>nearPhoto(dir,p,null,{getBytes:priority(2.5+score)}));
      if(hit?.ready)notifyParent(p);
     }catch(e){warn(e);}
    }
   }
   await Promise.all([fill(),fill()]);
  }
 }
 await globe;
 return {downloaded,warnings};
}
// One local stdin stream per open atlas. A view update replaces queued work.
// Neighbouring views adopt matching transfers before stale work is retired.
async function liveAtlas(dir){
 const {createInterface}=await import('node:readline');
 const lines=createInterface({input:process.stdin,crlfDelay:Infinity,terminal:false});
 const active=new Map(),network=atlasTransport(get);
 let revision=0,closed=false,idle,delayed;
 function once(key,fn){
  if(active.has(key))return active.get(key);
  const p=Promise.resolve().then(fn).finally(()=>active.delete(key));
  active.set(key,p);return p;
 }
 const stop=()=>{closed=true;clearTimeout(idle);clearTimeout(delayed);network.stop();lines.close();process.stdin.pause();};
 function arm(){clearTimeout(idle);idle=setTimeout(stop,55000);}
 function submit(values,token=''){
  const [lat,lon,z,...bounds]=values,seq=++revision;
  clearTimeout(delayed);arm();
  const lane=network.advance(),getBytes=lane(4);
  const suffix=token?' '+token:'';
  const current=()=>!closed&&revision===seq;
  // A refresh may overlap a tile whose queued HTTP call was cancelled by
  // the previous view. Keep byte downloads coalesced, but give each view
  // its own chance to run fallback selection and notify the renderer.
  const currentOnce=(key,fn)=>once(key.startsWith('tile-')||key==='earth'||key.startsWith('shared-')?'v'+seq+'/'+key:key,fn);
  const ready=key=>{if(current())process.stdout.write('T '+key+suffix+'\n');};
  const run=async()=>{
   if(!current())return;
   // At street scale keep a more widely available parent underneath the
   // current view, especially where z15+ comes only from a local provider.
   const tile=tileAt(Math.max(-84.99,Math.min(84.99,lat)),lon,z);
   const underlay=z>14;
   const low=z>=9&&z<=14?z-2:0;
   const jobs=[atlas(lat,lon,z,dir,getBytes,bounds,{current,once:currentOnce,ready,lane}),
      atlasGeography(dir,lat,lon,z,bounds,{current,once:currentOnce,ready,lane})];
   if(low&&Math.abs(lat)<85&&(japan(tile)||swiss(tile)||ncEnabled()||low<=7||low>=12)){
    // Paint an immediately reusable broad footprint, even after a rapid
    // five-step zoom. Lower-priority detail remains local to this viewport.
    const mid=tileAt(lat,lon,low);
    const coarse=bounds.map((n,i)=>{
     const f=i<2?(tile.x%4+.5)/4:(tile.y%4+.5)/4;
     return Math.min(2,Math.max(0,Math.ceil((n+.5)/4-(i%2?1-f:f))));
    });
    if(Number.isFinite(mid.y))jobs.push(atlas(lat,lon,low,dir,getBytes,coarse,{current,once:currentOnce,ready,lane,parent:true}));
   }
   if(underlay&&Math.abs(lat)<85){
    const span=2**(z-14),parent=bounds.map((n,i)=>{
     const cell=(i<2?tile.x:tile.y)%span;
     const margin=i%2?span-cell-1:cell;
     return Math.min(3,Math.max(0,Math.ceil((n-margin)/span)));
    });
    jobs.push(atlas(lat,lon,14,dir,getBytes,parent,{current,once:currentOnce,ready,lane,parent:true}));
   }
   await Promise.allSettled(jobs);
   if(current()){clearTimeout(idle);idle=setTimeout(stop,20000);process.stdout.write('D'+suffix+'\n');}
  };
  delayed=setTimeout(()=>run().catch(()=>{}),24);
 }
 lines.on('line',line=>{
  if(closed||line.length>132||!line.trim())return;
  const words=line.trim().split(/\s+/);
  const token=words[0]==='V'&&/^\d{1,10}$/.test(words[1])?words.splice(0,2)[1]:'';
  const a=words.map(Number);
  if(a.length!==7||!a.every(Number.isFinite)||Math.abs(a[0])>89.9||a[1]<-180||a[1]>=180||
     !Number.isInteger(a[2])||a[2]<0||a[2]>18||a.slice(3).some(v=>!Number.isInteger(v)||v<0||v>5))return;
  submit(a,token);
 });
 lines.once('close',()=>{if(!closed)stop();});
 process.stdout.on('error',stop);
 arm();
}
if(process.argv[1]&&resolve(process.argv[1])===fileURLToPath(import.meta.url)){
 const dir=resolve(process.env.NIGHTRELAY_WORLD_DIR??'world');
 if(process.argv[2]==='--stream'){
  liveAtlas(dir).catch(()=>{process.exitCode=1;});
 }else{
  const [lat,lon,z,...bounds]=process.argv.slice(2).map(Number);
  atlas(lat,lon,z,dir,get,bounds.length===4?bounds:null)
   .then(r=>console.log(JSON.stringify(r))).catch(e=>{console.error(e.message);process.exitCode=1;});
 }
}
