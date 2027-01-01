// OpenAerialMap's expressly CC BY collection only, not every collection
// available at the same hostname. No archive crawls and no account or key.
import {mkdir,readFile,stat,open,unlink,mkdtemp,rm} from 'node:fs/promises';
import {resolve} from 'node:path';
import {execFile} from 'node:child_process';
import {promisify} from 'node:util';
import {fileURLToPath} from 'node:url';
import {bounds} from './overture.mjs';
import {mercatorBounds} from './sentinel.mjs';
import {get,atomic,sha} from './import-map.mjs';
import {jpegSize} from './window.mjs';

const HOST='api.imagery.hotosm.org';
const COLLECTION='openaerialmap',LICENSE='CC-BY-4.0';
const ASSET_HOST=new Set(['oin-hotosm-prod.s3.us-east-1.amazonaws.com','oin-hotosm-temp.s3.us-east-1.amazonaws.com']);
const run=promisify(execFile), id=/^[a-z0-9-]{12,96}$/i;
const limit=2*1024*1024;
const childFiles=['0.jpg','1.jpg','2.jpg','3.jpg'];

function validAsset(href){
 try{if(typeof href!=='string'||/%(2f|5c|2e)|\\|\.\./i.test(href))return false;const u=new URL(href);return u.protocol==='https:'&&u.port===''&&ASSET_HOST.has(u.hostname)&&
  !u.username&&!u.password&&!u.search&&!u.hash&&/^\/[a-z0-9_./%(-]+\.tiff?$/i.test(u.pathname)&&
  !/%(2f|5c|2e)/i.test(u.pathname)&&!u.pathname.includes('..');}catch{return false;}
}
const place=s=>typeof s==='string'?s.replace(/[\u0000-\u001f\u007f]/g,' ').trim().slice(0,106):'';
const covered=(outer,b)=>Array.isArray(outer)&&outer.length===4&&outer.every(Number.isFinite)&&
 outer[0]<=b[0]&&outer[1]<=b[1]&&outer[2]>=b[2]&&outer[3]>=b[3];
export function chooseOpenAerial(doc,patch,{partial=false}={}){
 if(doc?.type!=='FeatureCollection'||!Array.isArray(doc.features)||doc.features.length>18)return [];
 const b=bounds(patch),out=[];
 const quadrants=childFiles.map((_,i)=>bounds({z:18,x:patch.x*2+i%2,y:patch.y*2+(i>>1)}));
 for(const f of doc.features){
  const p=f?.properties,v=f?.assets?.visual;
  if(f?.collection!==COLLECTION||!id.test(f.id??'')||p?.license!==LICENSE||
    (typeof v?.type!=='string'||!v.type.includes('profile=cloud-optimized'))||!validAsset(v.href)||
    (!covered(f.bbox,b)&&!partial)||!Number.isFinite(p.gsd)||p.gsd<.005||p.gsd>.74)continue;
  const quad=quadrants.filter(c=>covered(f.bbox,c)).length;
  if(!quad)continue;
  const date=new Date(p.datetime??p.end_datetime??p.start_datetime??'').getTime();
  const names=[...(Array.isArray(f.providers)?f.providers:[]),...(Array.isArray(p.providers)?p.providers:[])].filter(q=>q?.roles?.includes('producer')||q?.roles?.includes('licensor'))
   .map(q=>place(q.name)).filter(Boolean);
  out.push({id:f.id,quad,gsd:p.gsd,href:v.href,date:Number.isFinite(date)&&date>0?date:0,name:place(names[0]??p.provider??p['oam:producer_name']??p['oam:producer']??'')});
 }
 // Only the best two complete local uncropped candidates can be rendered.
 return out.sort((a,b)=>(partial?b.quad-a.quad:0)||b.date-a.date||a.gsd-b.gsd||a.id.localeCompare(b.id)).slice(0,partial?4:2);
}
function credits(s){
 return (s.name?s.name+' / ':'')+'OpenAerialMap / Open Imagery Network contributors | CC BY 4.0 | reprojected crop | https://api.imagery.hotosm.org/stac/collections/openaerialmap/items/'+s.id;
}
const nearKey=t=>'17-'+t.x+'-'+t.y;
async function checked(f,max=4*1024*1024){
 const s=await stat(f);if(!s.isFile()||s.size<1||s.size>max)throw Error('cache length');
 const b=await readFile(f);if(sha(b)!==(await readFile(f+'.sha256','utf8')).trim())throw Error('cache SHA');
 return b;
}
async function save(f,b){await atomic(f,b);await atomic(f+'.sha256',sha(b));}
function filesOk(images){return images.every(b=>{const d=jpegSize(b);return d.w===256&&d.h===256;});}
export async function openAerialPatch(dir,patch,{getBytes=(u,h,m)=>get(u,h,m,3000),render,
 python=process.env.NIGHTRELAY_GEO_PYTHON,now=Date.now,offline=process.env.NIGHTRELAY_OFFLINE==='1',partial=false}={}){
 if(!Number.isInteger(patch.x)||!Number.isInteger(patch.y)||patch.z!==17||patch.x<0||patch.y<0||
    patch.x>=131072||patch.y>=131072||process.env.NIGHTRELAY_OPEN_AERIAL==='0')return null;
 const parent={z:14,x:Math.floor(patch.x/8),y:Math.floor(patch.y/8)};
 const root=resolve(dir,'open-aerial-v1'),folder=resolve(root,nearKey(patch)+(partial?'-roof':'')),meta=resolve(folder,'source.json');
 try{
  const data=JSON.parse(await checked(meta,16384));
  if(!id.test(data.id??'')||!validAsset(data.href)||data.license!==LICENSE||data.tile!==nearKey(patch)||data.attribution!==credits(data))throw Error('cache metadata');
  if(partial){
   const indices=data.indices;if(!Array.isArray(indices)||!indices.length||indices.length>4||new Set(indices).size!==indices.length||indices.some(i=>!Number.isInteger(i)||i<0||i>=4))throw Error('invalid roof indices');
   const parts=await Promise.all(indices.map(async index=>({index,bytes:await checked(resolve(folder,childFiles[index]))})));
   if(!filesOk(parts.map(q=>q.bytes)))throw Error('cache dimensions');return {parts,attribution:data.attribution,sourceId:data.id};
  }
  const images=await Promise.all(childFiles.map(n=>checked(resolve(folder,n))));
  if(!filesOk(images))throw Error('cache dimensions');
  return {images,attribution:data.attribution};
 }catch{}
 if(offline||!render&&!python)return null;
 await mkdir(root,{recursive:true});
 const prefix='14-'+parent.x+'-'+parent.y,query=resolve(root,prefix+'.catalog.json'),next=resolve(root,prefix+'.retry.json');
 let doc;
 try{
  const s=await stat(query);if(now()-s.mtimeMs>48*3600000)throw Error('refresh');
  doc=JSON.parse(await checked(query,limit));
 }catch{}
 if(!doc){
  // A single request per z14, even when the near and composite workers land
  // on opposite sides of a patch boundary. Don't retry empty/error catalogs.
  try{const retry=JSON.parse(await checked(next,512));if(retry.until>now())return null;}catch{}
  const lock=resolve(root,prefix+'.lock');
  let handle;try{handle=await open(lock,'wx');}
  catch{
   try{if(now()-(await stat(lock)).mtimeMs>20000)await unlink(lock);}catch{}
   return null;
  }
  try{
   const q=new URLSearchParams({collections:COLLECTION,bbox:bounds(parent).join(','),limit:'12'});
   const b=await getBytes('https://'+HOST+'/stac/search?'+q,HOST,limit);
   doc=JSON.parse(b);if(doc?.type!=='FeatureCollection'||!Array.isArray(doc.features)||doc.features.length>18)throw Error('catalog');
   await save(query,b);
  }catch{
   await save(next,Buffer.from(JSON.stringify({until:now()+6*3600000}))).catch(()=>{});
   return null;
  }finally{await handle.close();await unlink(lock).catch(()=>{});}
 }
 // No coverage needs no render/network request. Prevent repeated failing
 // crops on non-rectangular or sparse imagers for six hours per patch.
 const miss=resolve(root,nearKey(patch)+(partial?'-roof':'')+'.retry.json');
 try{const r=JSON.parse(await checked(miss,512));if(r.until>now())return null;}catch{}
 const candidates=chooseOpenAerial(doc,patch,{partial});
 if(!candidates.length)return null;
 const temp=await mkdtemp(resolve(root,'.oam-'));
 try{
  for(const scene of candidates){
   try{
    if(render)await render(scene,mercatorBounds(patch),temp,{partial});
    else await run(python,['-B',fileURLToPath(new URL('./open-aerial-raster.py',import.meta.url)),scene.href,
     ...mercatorBounds(patch).map(String),temp,...(partial?['--roof-parts']:[])],{timeout:8500,maxBuffer:16384,windowsHide:true});
    if(partial){
     const parts=await Promise.all(childFiles.map(async(n,index)=>({index,bytes:await readFile(resolve(temp,n)).catch(()=>null)})));
     const available=parts.filter(q=>q.bytes);
     if(!available.length||!filesOk(available.map(q=>q.bytes)))throw Error('No complete photo quadrants');
     await mkdir(folder,{recursive:true});
     await Promise.all(available.map(q=>save(resolve(folder,childFiles[q.index]),q.bytes)));
     const attribution=credits(scene);
     await save(meta,Buffer.from(JSON.stringify({...scene,tile:nearKey(patch),license:LICENSE,attribution,indices:available.map(q=>q.index)})));
     return {parts:available,attribution,sourceId:scene.id};
    }
    const images=await Promise.all(childFiles.map(n=>readFile(resolve(temp,n))));
    if(!filesOk(images))throw Error('image dimensions');
    await mkdir(folder,{recursive:true});
    await Promise.all(childFiles.map((n,i)=>save(resolve(folder,n),images[i])));
    const attribution=credits(scene);
    await save(meta,Buffer.from(JSON.stringify({...scene,tile:nearKey(patch),license:LICENSE,attribution})));
    return {images,attribution};
   }catch{for(const n of childFiles)await unlink(resolve(temp,n)).catch(()=>{});}
  }
 }finally{await rm(temp,{recursive:true,force:true});}
 await save(miss,Buffer.from(JSON.stringify({until:now()+6*3600000}))).catch(()=>{});
 return null;
}
