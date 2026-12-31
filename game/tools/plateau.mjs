// PLATEAU municipal LOD1, converted on demand in the scene worker only.
import {resolve} from 'node:path';
import {fileURLToPath} from 'node:url';
import {readFile,stat,mkdir,open,unlink,rename} from 'node:fs/promises';
import {execFile} from 'node:child_process';
import {promisify} from 'node:util';
import {atomic,sha} from './import-map.mjs';
import {tileCenter,triangulate} from './window.mjs';
const catalog='https://api.plateauview.mlit.go.jp/datacatalog/3dtiles/all-bldg-lod1-latest/tileset.json';
export const credit='Project PLATEAU / MLIT Japan | LOD1, measuredHeight (processed) | https://www.mlit.go.jp/plateau/';
const key=(dir,t)=>resolve(dir,'plateau-v1','14-'+t.x+'-'+t.y+'.json');
const eligible=t=>t.z===14&&t.x>=13700&&t.x<=15000&&t.y>=5800&&t.y<=7150;
async function checked(path){
 if((await stat(path)).size>16*1024*1024)throw Error('cache size');
 const b=await readFile(path);
 if(sha(b)!==(await readFile(path+'.sha256','utf8')).trim())throw Error('cache hash');
 return JSON.parse(b);
}
async function save(path,value){
 const b=Buffer.from(JSON.stringify(value));
 if(b.length>16*1024*1024)throw Error('cache size');
 await atomic(path,b);await atomic(path+'.sha256',sha(b));
}
async function fetchBytes(url,signal){
 const u=new URL(url);
 if(url!==catalog&&u.origin!=='https://assets.cms.plateau.reearth.io')throw Error('PLATEAU origin');
 const r=await fetch(u,{redirect:'error',signal:AbortSignal.any([signal,AbortSignal.timeout(15000)])});
 if(!r.ok)throw Error('PLATEAU '+r.status);
 let bytes=0,parts=[];
 for await(const b of r.body){if((bytes+=b.length)>16*1024*1024)throw Error('size');parts.push(b)}
 return Buffer.concat(parts);
}
async function parallel(list,fn){
 const q=list.slice(),out=[];
 await Promise.all(Array.from({length:4},async()=>{while(q.length){try{out.push(await fn(q.shift()))}catch{}}}));
 return out;
}
export async function plateau(dir,t,network=false){
 if(!eligible(t))return [];
 const path=key(dir,t),folder=resolve(dir,'plateau-v1');
 let old=[];
 try{const v=await checked(path);if(v.x===t.x&&v.y===t.y&&Array.isArray(v.rows)){
  old=v.rows;if(!network||v.attributes===2&&Date.now()-v.time<(v.complete?7*86400000:3600000))return old;
 }}catch{}
 const python=process.env.NIGHTRELAY_GEO_PYTHON;
 if(!network||!python)return old;
 await mkdir(folder,{recursive:true});
 const shared=resolve(dir,'open-earth-v1','downloads','plateau');
 await mkdir(shared,{recursive:true});
 try{
  const signal=AbortSignal.timeout(55000);
  async function manifest(url){
   const file=resolve(folder,sha(Buffer.from(url))+'.json');
   try{if(Date.now()-(await stat(file)).mtimeMs<86400000)return await checked(file)}catch{}
   const a=JSON.parse(await fetchBytes(url,signal));if(!a.root)throw Error('manifest');
   await save(file,a);return a;
  }
  const {lon,lat}=tileCenter(t),cx=lon*Math.PI/180,cy=lat*Math.PI/180;
  const dx=Math.PI/16384,dy=dx*Math.cos(cy)*1.002;
  function distance(n){
   const r=n?.boundingVolume?.region;
   if(!Array.isArray(r)||r.length!==6||!r.every(Number.isFinite))return Infinity;
   const [w,s,e,h]=r;
   if(w>cx+dx||e<cx-dx||s>cy+dy||h<cy-dy)return Infinity;
   return Math.hypot(((w+e)/2-cx)/dx,((s+h)/2-cy)/dy);
  }
  const cities=(await manifest(catalog)).root.children.filter(n=>isFinite(distance(n))).sort((a,b)=>distance(a)-distance(b)).slice(0,10);
  const layers=await parallel(cities,async n=>{
   const url=n.content.uri,root=(await manifest(url)).root,tiles=[];
   function visit(node){
    if(node.transform||!isFinite(distance(node)))return;
    if(node.children?.length){node.children.forEach(visit);return}
    const uri=node.content?.uri;
    if(uri?.endsWith('.b3dm'))tiles.push({url:new URL(uri,url).href,d:distance(node.content)});
   }
   visit(root);return tiles;
  });
  const all=layers.flat().filter(x=>isFinite(x.d)).sort((a,b)=>a.d-b.d||a.url.localeCompare(b.url));
  const files=await parallel(all.slice(0,48),async ({url})=>{
   // Also used by open_remote.py. Keep this data across adjacent tiles and game updates.
   const f=resolve(shared,sha(Buffer.from(url))+'.b3dm'),claim=f+'.claim';
   async function cached(){
    try{const s=await stat(f);if(!s.isFile()||s.size<28||s.size>33554432)return false;
      const h=await open(f,'r'),b=Buffer.alloc(12);try{await h.read(b,0,12,0)}finally{await h.close()}
      return (b.toString('ascii',0,4)==='b3dm'&&b.readUInt32LE(8)===s.size)||(b[0]===31&&b[1]===139);
    }catch{return false;}
   }
   if(await cached())return f;
   try{if(Date.now()-(await stat(claim)).mtimeMs>21630000)await rename(claim,claim+Date.now());}catch{}
   const owner=await open(claim,'wx');
   try{
    if(await cached())return f;
    const b=await fetchBytes(url,signal);
    if(b.length<28||b.toString('ascii',0,4)!=='b3dm'||b.readUInt32LE(8)!==b.length)throw Error('PLATEAU envelope');
    await atomic(f,b);return f;
   }finally{await owner.close();await unlink(claim).catch(()=>{});}
  });
  if(!files.length)return old;
  const {stdout}=await promisify(execFile)(python,['-B',fileURLToPath(new URL('./plateau.py',import.meta.url)),String(t.x),String(t.y),...files.sort()],{timeout:40000,maxBuffer:16*1024*1024,windowsHide:true});
  const chunks=stdout.trim().split(/\r?\n/).map(s=>JSON.parse(s)).filter(Array.isArray);
  const unique=new Map();
  for(const [id,h,ring,floors] of chunks.flat()){
   if(!id||id.length>160||unique.has(id)||!triangulate(ring))continue;
   unique.set(id,{id,ring,floors:Number.isInteger(floors)&&floors>0?floors:undefined,height:h,observedHeight:h,heightProvenance:'plateau:measuredHeight'});
  }
  let rows=[...unique.values()];
  if(!rows.length)return old;
  const complete=layers.length===cities.length&&chunks.length===all.length;
  if(!complete&&old.length){
   const ids=new Set(rows.map(b=>b.id));
   rows.push(...old.filter(b=>!ids.has(b.id)));
  }
  await save(path,{x:t.x,y:t.y,rows,attributes:2,time:Date.now(),complete});return rows;
 }catch(e){console.warn('PLATEAU: '+e.message.slice(0,180));return old}
}

// Conservative duplicate rejection. A second source can fill empty space but
// cannot introduce an intersecting extrusion over an authoritative footprint.
import {inheritBuildingLevels} from './building-levels.mjs';
export function fuse(d,rows,focus={}){
 if(!rows.length)return d;
 const index=new Map(),buildings=[];
 function box(b){
  const xs=b.ring.map(q=>q[0]),ys=b.ring.map(q=>q[1]);
  return [Math.min(...xs),Math.min(...ys),Math.max(...xs),Math.max(...ys)];
 }
 function cells([l,t,r,b]){
  const keys=[];
  for(let i=Math.floor(l/32);i<=Math.floor(r/32);i++)
   for(let j=Math.floor(t/32);j<=Math.floor(b/32);j++)keys.push(i+','+j);
  return keys;
 }
 for(const b of inheritBuildingLevels(rows,d?.buildings)){
  const a=box(b);
  if(!a.every(v=>Number.isFinite(v)&&Math.abs(v)<4096))continue;
  buildings.push(b);
  for(const k of cells(a)){if(!index.has(k))index.set(k,[]);index.get(k).push(a)}
 }
 for(const b of d?.buildings??[]){
  if((b.heightProvenance!=='overture:height'||!b.observedHeight)&&b.cityFootprintEvidence!=='overture-licensed-outline-v1'||b.minHeight>0||b.minFloor>0)continue;
  const a=box(b);
  if(!a.every(v=>Number.isFinite(v)&&Math.abs(v)<4096))continue;
  if(!cells(a).some(k=>index.get(k)?.some(r=>a[0]<r[2]&&a[2]>r[0]&&a[1]<r[3]&&a[3]>r[1])))buildings.push(b);
 }
 // Spread the regional cap across the tile, independent of municipal file order.
 if(buildings.length>10000&&!focus.patch){
  // Keep an unthinned foreground; use fair sampling only for the skyline.
  let reserve=0;
  if(focus.tile&&Number.isFinite(focus.lat)&&Number.isFinite(focus.lon)){
   nearFirst(buildings,focus.tile,focus.lat,focus.lon);
   reserve=4000;
  }
  const counts=new Map(),rank=new Map();
  for(const b of buildings.slice(0,reserve))rank.set(b,-1);
  for(const b of buildings.slice(reserve)){
   const [x,y]=b.ring[0],key=Math.floor(x/100)+','+Math.floor(y/100);
   const i=counts.get(key)??0;rank.set(b,i);counts.set(key,i+1);
  }
  buildings.sort((a,b)=>Number(Boolean(b.observedHeight))-Number(Boolean(a.observedHeight))||rank.get(a)-rank.get(b));buildings.length=10000;
 }
 return {...d,roads:d?.roads??[],buildings,source:[credit,d?.source].filter(Boolean).join(' | '),plateau:true};
}

// Minimize time to first street at a warp destination. All positions use the
// same regional metre scale as mergeWindow and sceneSection.
export function nearFirst(buildings,c,lat,lon){
 if(!Number.isFinite(lat)||!Number.isFinite(lon)||Math.abs(lat)>85)return;
 const scale=40075016.68557849*Math.cos(tileCenter(c).lat*Math.PI/180)/16384;
 const east=((lon+180)/360*16384-c.x-.5)*scale;
 const south=((1-Math.asinh(Math.tan(lat*Math.PI/180))/Math.PI)*8192-c.y-.5)*scale;
 const distance=new Map();
 for(const b of buildings){
  const [x,y]=b.ring[0];
  distance.set(b,b.observedHeight?(x-east)**2+(y-south)**2:Infinity);
 }
 buildings.sort((a,b)=>distance.get(a)-distance.get(b));
}
