// Current visible tile only. Complete higher-resolution set is published by loadDetail.
import {isJapanPhoto} from './jp-photo-region.mjs';
import {mkdir} from 'node:fs/promises';
import {resolve} from 'node:path';
import {fileURLToPath} from 'node:url';
import {tileAt,get,atomic} from './import-map.mjs';
import {tileCenter,jpegSize} from './window.mjs';
import {swiss} from './regional-photo.mjs';
import {loadDetail,importExternalDetail} from './detail.mjs';
import {exportMSFS} from './msfs-runtime.mjs';
import {basePhoto} from './runtime-map.mjs';
export async function livePhoto(dir,t,{getBytes=(u,h,m)=>get(u,h,m,6000),grid=16}={}){
 if(![0,4,8,16].includes(grid))throw Error('Invalid photo detail grid');
 const minimum=grid||4;
 if(t.z!==14)return {ready:false,reason:'unsupported tile'};
 const c=tileCenter(t);
 const folder=resolve(dir,'regions',`${t.z}-${t.x}-${t.y}`);await mkdir(folder,{recursive:true});
 for(const level of [16,8,4].filter(x=>x>=minimum)){try{const attribution=await importExternalDetail(resolve(dir,'external-xyz'),folder,t,jpegSize,{grid:level});return {ready:true,attribution,tile:t,grid:level};}catch{}}
 for(const level of [16,8,4].filter(x=>x>=minimum)){try{if(!await exportMSFS(dir,t,{grid:level}))continue;const attribution=await importExternalDetail(resolve(dir,'external-xyz'),folder,t,jpegSize,{grid:level});return {ready:true,attribution,tile:t,grid:level};}catch{}}
 if(grid===0){const d={};await basePhoto(dir,t,d,{getBytes});if(d.photo)return {ready:true,tile:t,grid,attribution:d.photoAttribution,file:d.photoFile,temporalHash:d.photoTemporalHash};}
 if(grid===0)return {ready:false,tile:t,grid,reason:'base imagery unavailable'};
 if(!(swiss(t)||(isJapanPhoto(c.lat,c.lon))))return {ready:false,reason:'unsupported provider'};
 try{const attribution=await loadDetail(folder,t,{grid,getBytes,jpegSize});return {ready:true,attribution,tile:t,grid};}
 catch(e){return {ready:false,reason:String(e.message).slice(0,160),tile:t};}
}
if(process.argv[1]&&resolve(process.argv[1])===fileURLToPath(import.meta.url)){
 const [lat,lon,id,grid="16"]=process.argv.slice(2);if(!/^[a-f0-9]{32}$/i.test(id??''))throw Error('Invalid photo request');const dir=resolve(process.env.NIGHTRELAY_WORLD_DIR??'world');
 const t=tileAt(Number(lat),Number(lon));await mkdir(resolve(dir,'runtime'),{recursive:true});await atomic(resolve(dir,'runtime',id+'.photo.json'),JSON.stringify(await livePhoto(dir,t,{grid:Number(grid)})));
}
