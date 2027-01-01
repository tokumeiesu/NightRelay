// Content-addressed, independently verified UE generated asset cache.
// Only successful editor outputs enter it; it never substitutes for UBT or Cook.
import fs from 'node:fs';
import path from 'node:path';
import {createHash,randomUUID} from 'node:crypto';
const hash=b=>createHash('sha256').update(b).digest('hex');
const keyPattern=/^[a-f0-9]{64}$/;
const safeDir=n=>/^[A-Za-z0-9_][A-Za-z0-9_.-]*$/.test(n)&&n!=='.'&&n!=='..';
const safeFile=n=>/^[A-Za-z0-9_][A-Za-z0-9_.-]*\.(uasset|uexp|ubulk|uptnl)$/.test(n);
const safeRel=rel=>{const parts=rel.split('/');return parts.length>=1&&parts.length<=8&&parts.slice(0,-1).every(safeDir)&&safeFile(parts.at(-1));};
function toNative(rel){if(!safeRel(rel))throw Error('Unsafe generated asset path: '+rel);return path.join(...rel.split('/'));}
function inventory(dir){
 if(!fs.lstatSync(dir).isDirectory())throw Error('Not a real asset directory');
 const entries=[];
 const walk=(cur,base)=>{
  for(const n of fs.readdirSync(cur).sort()){
   const p=path.join(cur,n),s=fs.lstatSync(p),rel=base?base+'/'+n:n;
   if(s.isSymbolicLink())throw Error('Unexpected symlink in generated assets: '+rel);
   if(s.isDirectory()){
    if(!safeDir(n)||rel.split('/').length>=8)throw Error('Unexpected generated asset directory: '+rel);
    walk(p,rel);
   }else{
    if(!safeFile(n)||!s.isFile()||!s.size)throw Error('Unexpected generated asset: '+rel);
    entries.push([rel,hash(fs.readFileSync(p))]);
   }
  }
 };
 walk(dir,'');
 if(!entries.length)throw Error('Empty generated asset set');
 entries.sort(([a],[b])=>a<b?-1:a>b?1:0);
 return Object.fromEntries(entries);
}
export function generatedKey(group,engine,editor,files,runnerRecipe=null){
 if(!['materials','transit'].includes(group)||!engine.fingerprint)throw Error('Invalid generated cache key inputs');
 const s=fs.statSync(editor); // install repair/replacement invalidates the key too
 const inputs=files.map(p=>[path.basename(p),hash(fs.readFileSync(p))]);
 if(runnerRecipe){
  if(!keyPattern.test(runnerRecipe)||inputs.some(p=>p[0]==='build.mjs'))throw Error('Invalid generator recipe');
  inputs.push(['build.mjs',runnerRecipe]);
 }
 return hash(JSON.stringify(['nr-generated-v2',group,engine.root,engine.version,engine.fingerprint,process.platform,process.arch,s.size,s.mtimeMs,inputs]));
}
function entry(root,key){if(!keyPattern.test(key))throw Error('Invalid generated cache key');return path.join(root,key);}
export function restoreGenerated(root,key,dest,required){
 const dir=entry(root,key),assets=path.join(dir,'assets');let files;
 try{
  if(!fs.lstatSync(dir).isDirectory()||!fs.lstatSync(path.join(dir,'receipt.json')).isFile())return false;
  const r=JSON.parse(fs.readFileSync(path.join(dir,'receipt.json'),'utf8'));
  files=inventory(assets);
  if(r.key!==key||JSON.stringify(r.files)!==JSON.stringify(files)||!required.every(n=>Object.hasOwn(files,n)))return false;
 }catch{return false;}
 const names=Object.keys(files);fs.mkdirSync(dest,{recursive:true});
 for(const n of names)if(fs.existsSync(path.join(dest,toNative(n))))throw Error('Generated cache destination collision: '+n);
 // Stage copies first, check their bytes again, then publish without overwriting.
 const temp=fs.mkdtempSync(path.join(path.dirname(dest),'.nr-assets-'));const copied=[];
 try{
  for(const n of names){const rel=toNative(n),dst=path.join(temp,rel);fs.mkdirSync(path.dirname(dst),{recursive:true});fs.copyFileSync(path.join(assets,rel),dst,fs.constants.COPYFILE_EXCL);}
  if(JSON.stringify(inventory(temp))!==JSON.stringify(files))return false;
  for(const n of names){const rel=toNative(n),dst=path.join(dest,rel);fs.mkdirSync(path.dirname(dst),{recursive:true});fs.copyFileSync(path.join(temp,rel),dst,fs.constants.COPYFILE_EXCL);copied.push(rel);}
  return true;
 }catch(err){for(const rel of copied)fs.rmSync(path.join(dest,rel),{force:true});throw err;}
 finally{fs.rmSync(temp,{recursive:true,force:true});}
}
export function storeGenerated(root,key,source,required){
 const dir=entry(root,key),files=inventory(source);
 if(!required.every(n=>Object.hasOwn(files,n)))throw Error('Missing required generated asset');
 fs.mkdirSync(root,{recursive:true});const temp=fs.mkdtempSync(path.join(root,'.pending-'));
 try{
  const assets=path.join(temp,'assets');fs.mkdirSync(assets);
  for(const n of Object.keys(files)){const rel=toNative(n),dst=path.join(assets,rel);fs.mkdirSync(path.dirname(dst),{recursive:true});fs.copyFileSync(path.join(source,rel),dst,fs.constants.COPYFILE_EXCL);}
  if(JSON.stringify(inventory(assets))!==JSON.stringify(files))throw Error('Generated cache copy verification failed');
  fs.writeFileSync(path.join(temp,'receipt.json'),JSON.stringify({key,files}));
  // Publish atomically. A damaged old cache can be quarantined, never trusted.
  if(fs.existsSync(dir)){
   try{const r=JSON.parse(fs.readFileSync(path.join(dir,'receipt.json'),'utf8'));if(r.key===key&&JSON.stringify(inventory(path.join(dir,'assets')))===JSON.stringify(r.files)&&required.every(n=>Object.hasOwn(r.files,n)))return;}catch{}
   fs.renameSync(dir,dir+'.invalid-'+randomUUID());
  }
  try{fs.renameSync(temp,dir);}catch(e){if(!fs.existsSync(dir))throw e;}
 }finally{fs.rmSync(temp,{recursive:true,force:true});}
}
