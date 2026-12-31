import {createReadStream} from 'node:fs';
import {lstat,readFile} from 'node:fs/promises';
import {createHash} from 'node:crypto';
import {resolve} from 'node:path';
import {sha} from './import-map.mjs';

const BLOCKED=/google|gstatic|cesium\s*ion|bing|virtualearth|mosaic|orthophoto|orthorectified|blue[ _-]?marble|s2cloudless|eoxcloudless|swissimage|(?:^|[^a-z0-9])(?:l2a|l1c)(?:$|[^a-z0-9])/i;
const NAME=/^[a-z0-9_-]{1,80}\.tiff?$/i;
const SHORT=32768, SMALL=12*1024*1024, RAW=256*1024*1024;
const hex=/^[a-f0-9]{64}$/;
const epoch=v=>typeof v==='string'&&/^\d{4}-\d{2}-\d{2}$/.test(v)&&Number(v.slice(0,4))>=1&&Number.isFinite(Date.parse(v))&&new Date(v).toISOString().slice(0,10)===v;
const plain=s=>typeof s==='string'&&s.trim().length>0&&s.length<=96&&!/[\u0000-\u001f\u007f]/.test(s);
const status=(state,count=0,files=[])=>({state,count,files});
export async function inspectRPC(dir,p,{nc=process.env.NIGHTRELAY_NONCOMMERCIAL!=='0'}={}){
 const root=resolve(dir,'satellite-rpc'),name='17-'+p.x+'-'+p.y+'.json';
 const file=resolve(root,name);
 let raw,d,files=[];
 try{
  const specs=await lstat(file);
  if(!specs.isFile()||specs.size>SHORT||!(await lstat(root)).isDirectory())return status('manifest-invalid');
  raw=await readFile(file);d=JSON.parse(raw);
 }catch(e){return status(e.code==='ENOENT'?'not-registered':'manifest-invalid');}
 if(d?.schema!==1||d.patch?.z!==17||d.patch.x!==p.x||d.patch.y!==p.y||
    d.datum!=='WGS84-ellipsoid')return status('patch-or-datum-mismatch');
 if(d.rightsConfirmed!==true||d.derivativesAllowed!==true||d.registered!==true||
    !plain(d.source)||!plain(d.license)||BLOCKED.test(d.source+' '+d.license))return status('rights-or-registration');
 if(!nc&&(d.noncommercial!==false||/non.?commercial|\bNC\b/i.test(d.license)))return status('license-mode-blocked');
 const lo=d.minHeightM,hi=d.maxHeightM,step=d.stepM;
 if(![lo,hi,step].every(Number.isFinite)||lo< -500||hi>9000||step<.5||step>4||
    (hi-lo)/step<4||(hi-lo)/step>32)return status('invalid-height-search');
 if(!Array.isArray(d.views)||d.views.length<1||d.views.length>8)return status('need-1-to-8-views');
 if(Object.hasOwn(d,'groundEllipsoidM')&&(!Number.isFinite(d.groundEllipsoidM)||d.groundEllipsoidM<lo||d.groundEllipsoidM+3>hi))
  return status('invalid-ground-anchor',d.views.length);
 if(d.views.some(v=>!v||typeof v.file!=='string'||!NAME.test(v.file)||!hex.test(v.sha256)||
  (v.kind!==undefined&&v.kind!=='raw-geotiff')))return status('invalid-view-metadata',d.views.length);
 if((d.views.length>3||d.views.some(v=>Object.hasOwn(v,'captureDate')))&&
    !d.views.every(v=>epoch(v.captureDate)))
  return status('view-epoch-mismatch',d.views.length);
 const maskOK=v=>v.surfaceMask===undefined||(
   v.kind!=='raw-geotiff'&&v.surfaceMask?.domain==='rpc-native-rgb-v1'&&
   typeof v.surfaceMask.file==='string'&&NAME.test(v.surfaceMask.file)&&
   hex.test(v.surfaceMask.sha256)&&v.surfaceMask.imageSha256===v.sha256);
 if(!d.views.every(maskOK))return status('invalid-surface-mask-metadata',d.views.length);
 files=d.views.flatMap(v=>v.surfaceMask?[v.file,v.surfaceMask.file]:[v.file]);
 if(new Set(files.map(n=>n.toLowerCase())).size!==files.length||new Set(d.views.map(v=>v.sha256)).size!==d.views.length)
  return status('duplicate-view',d.views.length,files);
 // Verify before consulting the surface cache. Never fingerprint an external
 // symlink or read an unbounded file; raw archives stream rather than buffer.
 let total=0;
 for(const v of d.views.flatMap(v=>v.surfaceMask?[v,v.surfaceMask]:[v])){
  const path=resolve(root,v.file),limit=v.kind==='raw-geotiff'?RAW:SMALL;
  let spec;
  try{spec=await lstat(path);}catch{return status('view-missing',d.views.length,files);}
  if(!spec.isFile()||spec.size<1||spec.size>limit)return status('view-size-or-type',d.views.length,files);
  if((total+=spec.size)>768*1024*1024)return status('view-input-budget',d.views.length,files);
  try{
   const state=createHash('sha256');let used=0;
   for await(const bytes of createReadStream(path)){if((used+=bytes.length)>limit)throw Error('limit');state.update(bytes);}
   const end=await lstat(path);
   if(end.size!==spec.size||end.mtimeMs!==spec.mtimeMs||!end.isFile()||state.digest('hex')!==v.sha256)
    return status('view-hash-mismatch',d.views.length,files);
  }catch{return status('view-read-failed',d.views.length,files);}
 }
 return {...status('registered',d.views.length,files),views:sha(raw)};
}
