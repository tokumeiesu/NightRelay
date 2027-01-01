// Institut national de l'information géographique et forestière (IGN):
// BD ORTHO is a rectified mosaic. This feed supplies roof colour only;
// never camera geometry, wall colour, collision or stereo depth.
import {lstat,mkdir,readdir,readFile,unlink} from 'node:fs/promises';
import {resolve} from 'node:path';
import {get,atomic,sha} from './import-map.mjs';
import {jpegSize,tileCenter} from './window.mjs';
export const IGN_HOST='data.geopf.fr';
export const IGN_ORTHO='IGN France / BD ORTHO (Etalab Open Licence 2.0; roof colour) | https://www.data.gouv.fr/datasets/bd-ortho-r';
const n=2**17,MAX=512*1024,MIN=2048,AGE=30*86400000;
const pending=new Map();
export function ignRoofURL(p){
 if(p?.z!==17||![p.x,p.y].every(v=>Number.isInteger(v)&&v>=0&&v<n))return null;
 const {lat,lon}=tileCenter(p);
 // Coarse mainland/Corsica request guard, not a coverage polygon. The high
 // resolution BD ORTHO layer itself reports missing tiles outside coverage.
 if(lat<41.25||lat>51.25||lon< -5.25||lon>9.65)return null;
 return 'https://'+IGN_HOST+'/wmts?'+new URLSearchParams({SERVICE:'WMTS',VERSION:'1.0.0',REQUEST:'GetTile',
  LAYER:'HR.ORTHOIMAGERY.ORTHOPHOTOS',STYLE:'normal',FORMAT:'image/jpeg',TILEMATRIXSET:'PM',TILEMATRIX:'17',
  TILECOL:String(p.x),TILEROW:String(p.y)});
}
function validate(b){
 if(!Buffer.isBuffer(b)||b.length<MIN||b.length>MAX)throw Error('IGN raster byte size');
 const {w,h}=jpegSize(b);if(w!==256||h!==256)throw Error('IGN raster dimensions');
 return b;
}
async function cached(path){
 const [info,receipt]=await Promise.all([lstat(path),lstat(path+'.sha256')]);
 if(!info.isFile()||info.size<MIN||info.size>MAX||!receipt.isFile()||receipt.size>72)throw Error('IGN cache entry');
 const [b,h]=await Promise.all([readFile(path),readFile(path+'.sha256','ascii')]);
 if(sha(b)!==h.trim())throw Error('IGN cache checksum');
 return {bytes:validate(b),attribution:IGN_ORTHO,stamp:info.mtimeMs};
}
async function trim(folder,keep){
 const files=(await readdir(folder)).filter(v=>/^17-\d{1,6}-\d{1,6}\.jpg$/.test(v));
 if(files.length<=96)return;
 const rows=await Promise.all(files.map(async v=>{
  const file=resolve(folder,v),st=await lstat(file).catch(()=>null);
  return st?.isFile()?{file,at:st.mtimeMs}:null;
 }));
 await Promise.all(rows.filter(a=>a&&a.file!==keep).sort((a,b)=>b.at-a.at).slice(88)
  .flatMap(a=>[unlink(a.file).catch(()=>{}),unlink(a.file+'.sha256').catch(()=>{})]));
}
export async function ignRoofTile(dir,p,{getBytes=(u,h,m)=>get(u,h,m,8500),
 offline=process.env.NIGHTRELAY_OFFLINE==='1',now=Date.now()}={}){
 const u=ignRoofURL(p);if(!u)return null;
 const folder=resolve(dir,'ign-roof-ortho-v1'),path=resolve(folder,'17-'+p.x+'-'+p.y+'.jpg');
 const old=await cached(path).catch(()=>null);
 if(old&&(offline||now-old.stamp<AGE))return old;
 if(offline)return null;
 if(pending.has(path))return pending.get(path);
 const task=(async()=>{
  try{
   const bytes=validate(await getBytes(u,IGN_HOST,MAX));
   try{await mkdir(folder,{recursive:true});await atomic(path,bytes);await atomic(path+'.sha256',sha(bytes));await trim(folder,path);}
   catch{} // exact provider response still legitimate when an optional cache is read-only
   return {bytes,attribution:IGN_ORTHO};
  }catch{return old;}
 })();
 pending.set(path,task);
 try{return await task;}finally{pending.delete(path);}
}
