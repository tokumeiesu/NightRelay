// Durable warm start for a checked photometric house composite. Generation,
// environment flags and input receipts bind it to the same source patch.
import {lstat,readFile,mkdir,readdir,unlink} from 'node:fs/promises';
import {resolve} from 'node:path';
import {atomic,sha} from './import-map.mjs';
const folder='house-composite-v1',maxFile=4*1024*1024,maxBundle=16*1024*1024,maxEntries=32;
const age=24*60*60*1000;
const pattern=/^[\w-]+\.(?:jpe?g|png|json)$/i;
const realFile=async p=>{const s=await lstat(p);if(!s.isFile()||s.isSymbolicLink()||s.size<1||s.size>maxFile)throw Error('Invalid source');return readFile(p);};
const goodText=r=>r?.schema===1&&r.ready===true&&typeof r.source==='string'&&r.source.length>0&&r.source.length<=500&&Array.isArray(r.buildings);
const houseCount=r=>r.buildings.filter(b=>b?.houseEvidence==='modelled-openings-on-mapped-outline-v1'&&Array.isArray(b.houseEdges)&&b.houseEdges.some(Array.isArray)).length;
function validPatch(p){return p?.z===17&&[p.x,p.y].every(v=>Number.isInteger(v)&&v>=0&&v<131072);}
function ownPatch(a,b){return validPatch(a)&&a.x===b.x&&a.y===b.y;}
function cachePath(dir,p,recipe){if(!validPatch(p)||typeof recipe!=='string'||recipe.length>128)throw Error('Bad patch');return resolve(dir,folder,'17-'+p.x+'-'+p.y+'-'+sha(Buffer.from(recipe)).slice(0,20)+'.json');}
export async function houseStamp(dir,p){
 const t='14-'+Math.floor(p.x/8)+'-'+Math.floor(p.y/8),z='17-'+p.x+'-'+p.y,files=[
  'overture-vectors-v3/'+t+'.json','plateau-v1/'+t+'.json','regions/'+t+'/region.json','regions/'+t+'/photo.jpg.sha256',
  'building-recovery-v1/'+z+'.json','photogrammetry-v2/'+z+'/receipt.json','measured-lidar-v1/'+z+'/receipt.json',
  'composite-capture/'+z+'.json','composite-capture/providers.json','composite-surveys/'+z+'.json','map-atlas/'+z+'.jpg.sha256'
 ];
 const stats=await Promise.all(files.map(f=>lstat(resolve(dir,f)).then(s=>[f,s.size,s.mtimeMs],()=>[f,0,0])));
 return sha(Buffer.from(JSON.stringify(stats)));
}
export async function readHouseComposite(dir,p,recipe,out){
 const file=cachePath(dir,p,recipe),s=await lstat(file).catch(()=>null);
 if(!s?.isFile()||s.isSymbolicLink()||s.size<1||s.size>maxBundle||Date.now()-s.mtimeMs>age)return null;
 try{
  const v=JSON.parse(await readFile(file,'utf8'));
  if(v?.stamp!==await houseStamp(dir,p)||!goodText(v?.result)||!ownPatch(v.result.patch,p)||!houseCount(v.result)||
   !Array.isArray(v.assets)||v.assets.length>24||typeof v.digest!=='string')return null;
  if(sha(Buffer.from(JSON.stringify(v.result)))!==v.digest)return null;
  const seen=new Set(),checked=v.assets.map(a=>{
   if(!pattern.test(a.name)||seen.has(a.name)||typeof a.bytes!=='string'||a.bytes.length>maxFile*2)throw Error('Invalid patch asset');
   seen.add(a.name);const b=Buffer.from(a.bytes,'base64');if(!b.length||b.length>maxFile||sha(b)!==a.sha256)throw Error('Patch asset mismatch');
   return [a.name,b];
  });
  if(!checked.some(([name])=>/^roof-evidence(?:-\d)?\.jpg$/.test(name))&&!checked.some(([name])=>name==='0.jpg'||name==='base.jpg'))return null;
  await mkdir(out,{recursive:true});await Promise.all(checked.map(([name,b])=>atomic(resolve(out,name),b)));
  return {...v.result,houseWarmCache:true};
 }catch{return null;}
}
export async function keepHouseComposite(dir,p,recipe,out,result){
 if(!goodText(result)||!ownPatch(result.patch,p)||!houseCount(result))return false;
 let names;try{names=(await readdir(out)).sort();}catch{return false;}
 if(names.length>24||names.some(n=>!pattern.test(n))||!names.some(n=>/^roof-evidence(?:-\d)?\.jpg$/.test(n)||n==='0.jpg'||n==='base.jpg'))return false;
 const assets=[];let bytes=0;
 for(const name of names){const b=await realFile(resolve(out,name));bytes+=b.length;if(bytes>10*1024*1024)return false;assets.push({name,sha256:sha(b),bytes:b.toString('base64')});}
 const payload=Buffer.from(JSON.stringify({stamp:await houseStamp(dir,p),result,digest:sha(Buffer.from(JSON.stringify(result))),assets}));if(payload.length>maxBundle)return false;
 const dest=cachePath(dir,p,recipe),parent=resolve(dir,folder);await mkdir(parent,{recursive:true});
 // Bound only our own generated cache. Never touch source imagery, world,
 // or another cache generation. A concurrent reader can simply regenerate.
 const entries=(await readdir(parent)).filter(f=>/^17-\d+-\d+-[a-f0-9]{20}\.json$/.test(f));
 if(entries.length>=maxEntries){
  const old=(await Promise.all(entries.map(async f=>[f,(await lstat(resolve(parent,f)).catch(()=>null))?.mtimeMs??Infinity]))).sort((a,b)=>a[1]-b[1]);
  for(const [name] of old.slice(0,old.length-maxEntries+1))await unlink(resolve(parent,name)).catch(()=>{});
 }
 await atomic(dest,payload);return true;
}
