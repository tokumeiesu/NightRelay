// Advisory catalogue only. Never counted as a calibrated or registered view.
import {open,mkdir,readFile,stat,unlink} from 'node:fs/promises';
import {resolve} from 'node:path';
import {spawn} from 'node:child_process';
import {fileURLToPath} from 'node:url';
import {atomic} from './import-map.mjs';
import {tileCenter} from './window.mjs';
import {discoverSpotArchive} from './spot-archive.mjs';
const myself=fileURLToPath(import.meta.url),cooldown=5*60_000,stale=24*60*60_000;
const tile=p=>p?.z===17&&[p.x,p.y].every(x=>Number.isInteger(x)&&x>=0&&x<131072);
const folder=dir=>resolve(dir,'spot-catalog-v1');
const ready=(x,p)=>x&&x.schema===1&&x.x===p.x&&x.y===p.y&&x.saved>Date.now()-stale&&x.saved<=Date.now()&&
 ['catalog-only','no catalog scenes','catalog-unavailable','offline'].includes(x.result?.status)&&
 x.result?.registeredViews===0&&Number.isInteger(x.result?.available)&&x.result.available>=0&&x.result.available<=100;
export async function spotCatalogue(dir,p,{launch=(d,t)=>spawn(process.execPath,[myself,d,String(t.x),String(t.y)],{stdio:'ignore',windowsHide:true,detached:true})}={}){
 if(!tile(p))return null;
 const base=folder(dir),receipt=resolve(base,'last.json'),attempt=resolve(base,'attempt');
 try{
  if((await stat(receipt)).size<=12288){
   const out=JSON.parse(await readFile(receipt,'utf8'));
   if(ready(out,p))return {...out.result,registeredViews:0};
  }
 }catch{}
 if(process.env.NIGHTRELAY_OFFLINE==='1'||process.env.NIGHTRELAY_SPOT_CATALOG==='0')return null;
 try{
  await mkdir(base,{recursive:true});
  try{if(Date.now()-(await stat(attempt)).mtimeMs>cooldown)await unlink(attempt);}catch{}
  const guard=await open(attempt,'wx');await guard.close();
  const processHandle=launch(dir,p);processHandle?.on?.('error',()=>{});processHandle?.unref?.();
 }catch{}
 return null;
}
async function run(dir,p){
 if(!tile(p)||process.env.NIGHTRELAY_OFFLINE==='1'||process.env.NIGHTRELAY_SPOT_CATALOG==='0')return;
 const {lat,lon}=tileCenter(p),r=await discoverSpotArchive(lat,lon);
 const safe={schema:1,x:p.x,y:p.y,saved:Date.now(),result:{...r,registeredViews:0,available:r?.available??0}};
 if(ready(safe,p))await atomic(resolve(folder(dir),'last.json'),JSON.stringify(safe));
}
if(process.argv[1]&&resolve(process.argv[1])===myself&&process.argv.length===5)
 await run(resolve(process.argv[2]),{z:17,x:Number(process.argv[3]),y:Number(process.argv[4])}).catch(()=>{});
