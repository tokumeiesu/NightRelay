// Data license and software license are separate. Noncommercial game mode only.
import {access,readdir} from 'node:fs/promises';
import {resolve} from 'node:path';
import {fileURLToPath} from 'node:url';
import {execFile} from 'node:child_process';
import {promisify} from 'node:util';
const run=promisify(execFile);
export const ncEnabled=()=>process.env.NIGHTRELAY_NONCOMMERCIAL==='1';
export const EOX='EOxCloudless https://cloudless.eox.at by EOX IT Services GmbH (Contains modified Copernicus Sentinel data 2024) | CC BY-NC-SA 4.0';
export const GBA='GlobalBuildingAtlas Part II (Zhu et al., 2025; doi:10.5194/essd-17-6647-2025) | CC BY-NC 4.0 | derived heights';
export function eoxUrl(t){if(!Number.isInteger(t.z)||t.z<0||t.z>14||![t.x,t.y].every(v=>Number.isInteger(v)&&v>=0&&v<2**t.z))throw Error('EOX tile out of range');return `https://tiles.maps.eox.at/wmts/1.0.0/s2cloudless-2024_3857/default/GoogleMapsCompatible/${t.z}/${t.y}/${t.x}.jpg`;}
export async function localNC(dir,t,kind,{python=process.env.NIGHTRELAY_GEO_PYTHON,invoke}={}){
 if(!ncEnabled()||(!python&&!invoke))return null;
 if(t.z!==14||!['gba','fabdem'].includes(kind))throw Error('Invalid NC source request');
 const folder=resolve(dir,'noncommercial',kind);
 try{await access(folder);if(!(await readdir(folder)).some(n=>kind==='gba'?n.endsWith('.sqlite'):/\.(tif|zip)$/i.test(n)))return null;}catch{return null;}
 let d=invoke?await invoke(kind,folder,t):JSON.parse((await run(python,[fileURLToPath(new URL('./nc-source.py',import.meta.url)),kind,folder,String(t.x),String(t.y)],{timeout:45000,maxBuffer:24*1024*1024,windowsHide:true})).stdout);
 if(kind==='fabdem'&&(d?.n!==65||d.datum!=='EGM2008'||d.heights?.length!==4225||!d.heights.every(h=>Number.isFinite(h)&&h>=-12000&&h<=10000)))throw Error('Invalid FABDEM grid');
 return d;
}

// Run once per region window; existing source caches and a retry marker prevent repeated downloads.
export async function fetchRegionalNC(dir,t,kind){
 if(!ncEnabled()||process.env.NIGHTRELAY_NC_AUTO==='0'||!process.env.NIGHTRELAY_GEO_PYTHON)return;
 await run(process.env.NIGHTRELAY_GEO_PYTHON,[fileURLToPath(new URL('./nc-fetch.py',import.meta.url)),resolve(dir,'noncommercial'),String(t.x),String(t.y),kind],{timeout:55000,maxBuffer:1024*1024,windowsHide:true});
}
