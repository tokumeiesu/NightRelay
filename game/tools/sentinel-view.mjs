// Draw a whole visible footprint from as few acquisition dates as possible.
// The Python worker opens each remote COG once and reuses GDAL's block cache.
import {execFile} from 'node:child_process';
import {promisify} from 'node:util';
import {resolve} from 'node:path';
import {fileURLToPath} from 'node:url';
import {mkdir,readFile,mkdtemp,rm,stat} from 'node:fs/promises';
import {atomic,sha} from './import-map.mjs';
import {jpegSize} from './window.mjs';
import {bounds} from './overture.mjs';
import {SENTINEL,selectScene,searchUrl,sentinelTile} from './sentinel.mjs';

const run=promisify(execFile), worker=fileURLToPath(new URL('./sentinel-raster.py',import.meta.url));
const id=q=>[q.z,q.x,q.y].join('-');
const jpg=(folder,t)=>resolve(folder,'s2-'+id(t)+'.jpg');
const searches=new Map();
let pending=Promise.resolve();
async function cached(file){
 try{
  const s=await stat(file);
  if(s.size<100||s.size>4194304)return false;
  const b=await readFile(file),sz=jpegSize(b);
  return sz.w===256&&sz.h===256&&sha(b)===(await readFile(file+'.sha256','utf8')).trim();
 }catch{return false;}
}
async function search(t,get){
 const url=searchUrl(t);
 const hit=searches.get(url);
 if(hit?.expires>Date.now())return hit.doc;
 const doc=JSON.parse(await get(url,'earth-search.aws.element84.com',8*1024*1024,8200));
 if(doc?.type!=='FeatureCollection'||!Array.isArray(doc.features))throw Error('Invalid search response');
 if(searches.size>=16)searches.delete(searches.keys().next().value);
 searches.set(url,{doc,expires:Date.now()+(doc.features.length?600000:20000)});
 return doc;
}
async function runGroup(group,scene,folder,python,current,ready){
 const tmp=await mkdtemp(resolve(folder,'.view-'));
 const cancel=new AbortController(),watch=setInterval(()=>{if(!current())cancel.abort();},600);
 const p=scene.properties,asset=scene.assets.visual.href;
 try{
  const coord=group.map(t=>t.x+','+t.y).join(';');
  await run(python,[worker,'--tiles',asset,String(group[0].z),coord,tmp],{
   windowsHide:true,maxBuffer:128*1024,timeout:33500,signal:cancel.signal
  });
  let count=0;
  for(const t of group){
   if(!current())break;
   try{
    const path=resolve(tmp,t.x+'-'+t.y+'.jpg'),s=await stat(path);
    if(s.size<100||s.size>4194304)continue;
    const b=await readFile(path),sz=jpegSize(b);
    if(sz.w!==256||sz.h!==256)continue;
    const file=jpg(folder,t),digest=sha(b);
    await atomic(file,b);await atomic(file+'.sha256',digest);
    await atomic(file+'.source.json',JSON.stringify({source:SENTINEL,id:scene.id,date:p.datetime,
     singleAcquisition:true,sha256:digest,sunAzimuth:p['view:sun_azimuth']??p['s2:mean_solar_azimuth'],
     sunElevation:p['view:sun_elevation']??(Number.isFinite(p['s2:mean_solar_zenith'])?90-p['s2:mean_solar_zenith']:undefined),asset}));
    count++;ready(id(t));
   }catch{/* A partially covered tile keeps its existing parent. */}
  }
  return count;
 }finally{clearInterval(watch);await rm(tmp,{recursive:true,force:true});}
}
export async function sentinelView(folder,tiles,{current,get,ready,warn}){
 if(!tiles.length||!current()||process.env.NIGHTRELAY_OFFLINE==='1')return 0;
 const python=process.env.NIGHTRELAY_GEO_PYTHON;
 const work=async()=>{
  if(!current())return 0;
  await mkdir(folder,{recursive:true});
  const want=[];
  for(const t of tiles){
   if(!current())return 0;
   if(await cached(jpg(folder,t)))ready(id(t));else want.push(t);
  }
  let count=0;
  if(!python){
   if(!process.env.NIGHTRELAY_GDALWARP||!process.env.NIGHTRELAY_GDALTRANSLATE)return 0;
   for(const t of want.slice(0,9)){
    if(!current())break;
    try{if(await sentinelTile(jpg(folder,t),t,{getBytes:get})){count++;ready(id(t));}}catch(e){warn(e);}
   }
   return count;
  }
  // One scene may stop in the middle of the view (UTM zone or swath edge).
  // Search again from the nearest remaining cell, not across the date line.
  for(let pass=0;want.length&&current()&&pass<5;++pass){
   const first=want.shift();
   try{
    const doc=await search(first,get);
    if(!current())break;
    const scene=selectScene(doc,bounds(first));
    if(!scene)continue;
    const group=[first],one={type:'FeatureCollection',features:[scene]};
    for(let i=0;i<want.length&&group.length<36;){
     const t=want[i];
     if(selectScene(one,bounds(t))){group.push(t);want.splice(i,1);}else i++;
    }
    count+=await runGroup(group,scene,folder,python,current,ready);
   }catch(e){if(current())warn(e);}
  }
  return count;
 };
 // Bound both raster memory and the number of native workers during a zoom.
 const task=pending.then(work,work);
 pending=task.catch(()=>{});
 return task;
}
