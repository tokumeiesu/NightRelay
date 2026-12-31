// A runtime-only/source-doc update need not rerun UBT + Cook. Retain the
// original package and never copy the binary into another release directory.
import fs from 'node:fs';
import path from 'node:path';
import {createHash} from 'node:crypto';
import {buildIdentity} from './engine-registry.mjs';

const hex=/^[0-9a-f]{64}$/;
const hash=bytes=>createHash('sha256').update(bytes).digest('hex');
const skip=new Set(['project.godot','Main.tscn','tools','Binaries','Intermediate','Saved','DerivedDataCache']);
const stagingFiles=new Set(['manager/platform/targets.mjs','manager/platform/vehicle-assets.mjs',
 'manager/platform/character-assets.mjs']);
// 0.3.69 and earlier used a full source id. Accept only the exact known
// orchestration contract, and verify that receipt's original full-source tag.
export const compatibleLegacy='4fdaff23fa6dcbce9400c50e4efb9e1e6592e411247e05f59e61579b2fa18e6d';

function directory(p){const s=fs.lstatSync(p);return s.isDirectory()&&!s.isSymbolicLink();}
function json(p,limit){
 const s=fs.lstatSync(p);if(!s.isFile()||s.isSymbolicLink()||s.size<2||s.size>limit)throw Error('Invalid native-cache record');
 return JSON.parse(fs.readFileSync(p,'utf8'));
}
export function manifestAt(root,id){
 if(!hex.test(id))throw Error('Invalid source id');
 const dirs=['History','Versions',id].reduce((a,n)=>[...a,path.join(a.at(-1),n)],[root]);
 if(dirs.some(p=>!directory(p)))throw Error('Invalid version folder');
 const m=json(path.join(dirs.at(-1),'package.json'),4*1024*1024);
 if(m.schema!==1||m.id!==id||!m.files||Array.isArray(m.files)||
    !/^\d+\.\d+\.\d+(?:-[A-Za-z0-9-]+)?$/.test(m.version))throw Error('Invalid version record');
 const items=Object.entries(m.files).sort(([a],[b])=>a<b?-1:a>b?1:0);
 if(items.length>9998||items.some(([k,v])=>!k.split('/').every(x=>/^[0-9A-Za-z_.-]+$/.test(x)&&x!=='.'&&x!=='..')||!hex.test(v)))throw Error('Invalid native inventory');
 const files=Object.fromEntries(items);
 if(hash(JSON.stringify({version:m.version,files}))!==id)throw Error('Source inventory changed');
 return {files,version:m.version,id:m.id};
}
export function nativeTag(manifest,suffix,engine,target){
 // This filter mirrors stageProject. A new staging/packaging contract must
 // bump the explicit recipe version here before different artifacts coexist.
 const files=Object.entries(manifest.files).filter(([k])=>stagingFiles.has(k)||
   k.startsWith('game/')&&!k.split('/').some(part=>skip.has(part))).sort(([a],[b])=>a<b?-1:a>b?1:0);
 if(!files.some(([k])=>k==='game/NightRelay.uproject'))throw Error('Missing staged project');
 return buildIdentity('native-stage-v2-release-display:'+hash(JSON.stringify(files))+suffix,engine,target);
}
function validRecipe(receipt,e,target){
 return receipt.target===target&&receipt.engine===e.version&&receipt.engineFingerprint===e.fingerprint&&
   receipt.engineRoot===e.root&&hex.test(receipt.source);
}
function pathIn(cache,returned){
 if(!returned||typeof returned!=='string')throw Error('Packaged entry missing');
 const rel=path.relative(cache,returned);
 if(!rel||path.isAbsolute(rel)||rel.split(path.sep).some(x=>x==='..'))throw Error('Artifact outside release');
 // A replacement symlink under Releases is not a valid cached package.
 let p=cache;
 for(const entry of rel.split(path.sep)){
  p=path.join(p,entry);
  if(fs.lstatSync(p).isSymbolicLink())throw Error('Linked release entry');
 }
 return returned;
}
export function findReusableRelease({root,cache,tag,active,engine,target,suffix,digest,artifact,max=20,exactOnly=false}){
 const releases=path.join(root,'Releases');
 let broader=[];
 try{
  if(!directory(releases))return null;
  if(!exactOnly)broader=fs.readdirSync(releases,{withFileTypes:true}).filter(x=>x.isDirectory()&&
   x.name.includes('-'+target+'-')&&/^UE-\d+\.\d+\.\d+(?:-[A-Za-z0-9-]+)?-[a-z]+-[a-f0-9]{24}$/.test(x.name))
   .map(x=>path.join(releases,x.name)).filter(p=>p!==cache)
   .map(p=>{try{return [p,fs.statSync(path.join(p,'nightrelay-build.json')).mtimeMs]}catch{return [p,0]}});
  broader.sort((a,b)=>b[1]-a[1]);
 }catch{return null}
 for(const dir of [cache,...broader.slice(0,max).map(x=>x[0])]){
  try{
   if(!directory(dir))continue;
   const r=json(path.join(dir,'nightrelay-build.json'),1024*1024);
   if(!validRecipe(r,engine,target))continue;
   const exact=r.source===active.id&&r.tag===tag;
   if(exactOnly&&(!exact||r.nativeInput!==digest||r.transitAssets?.mode!=='generated'||
      !['rendering-enabled','verified-cache','deferred-to-cook'].includes(r.materialMode)))continue;
   if(!exact){
    const old=manifestAt(root,r.source);
    if(r.tag!==buildIdentity(old.id+suffix,engine,target)||nativeTag(old,suffix,engine,target)!==digest)continue;
    if(r.nativeInput!==digest&&old.files['manager/platform/build.mjs']!==compatibleLegacy)continue;
    // Do not carry a downgraded transit fallback or a failed material set into
    // another source version. A complete earlier artifact remains usable.
    if(r.transitAssets?.mode!=='generated'||!['rendering-enabled','verified-cache','deferred-to-cook'].includes(r.materialMode))continue;
   }
   const output=pathIn(dir,artifact(target,dir));
   return {output,cache:dir,source:r.source,reason:exact?'source':'identical-native-inputs',transitAssets:r.transitAssets};
  }catch{}
 }
 return null;
}

