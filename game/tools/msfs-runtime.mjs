// Separate GPL program over a file/process boundary; no imports of GPL code into UE.
import {readFile,stat,mkdir} from 'node:fs/promises';
import {resolve} from 'node:path';
import {fileURLToPath} from 'node:url';
import {execFile} from 'node:child_process';
import {promisify} from 'node:util';
import {createHash} from 'node:crypto';
const run=promisify(execFile);
export async function exportMSFS(dir,t,{python=process.env.NIGHTRELAY_GEO_PYTHON,invoke,grid=4,timeoutMs=15000,patch=null}={}){
 if(![4,8,16].includes(grid)||t.z!==14||![t.x,t.y].every(v=>Number.isInteger(v)&&v>=0&&v<16384)||(!python&&!invoke))return false;
 if(patch!==null&&(!Array.isArray(patch)||patch.length!==2||grid!==16||!patch.every(v=>Number.isInteger(v)&&v>=0&&v<8)))return false;
 const conf=resolve(dir,'msfs-source.json');let c;try{if((await stat(conf)).size>32768)return false;c=JSON.parse(await readFile(conf,'utf8'));}catch{return false;}
 if(c.allowGameUse!==true||typeof c.cache!=='string'||typeof c.provider!=='string'||!c.cache||!c.provider)return false;
 let p;try{if((await stat(c.provider)).size>32768)return false;p=JSON.parse(await readFile(c.provider,'utf8'));if(p.allowGameUse!==true||!p.license||!p.attribution||!p.keyTemplate)return false;}catch{return false;}
 // Commercial downstream mode never reuses an MSFS pack unless explicitly marked commercial-safe.
 if(process.env.NIGHTRELAY_NONCOMMERCIAL==='0')return false;
 const hash=createHash('sha256').update(JSON.stringify(patch?[c.cache,c.provider,p,grid,patch]:[c.cache,c.provider,p,grid])).digest('hex').slice(0,16);
 const dest=resolve(dir,'external-xyz',`msfs-${t.x}-${t.y}-${hash}`);
 try{await stat(resolve(dest,'manifest.json'));return true;}catch{}
 const n=16384,lat=Math.atan(Math.sinh(Math.PI*(1-2*(t.y+.5)/n)))*180/Math.PI,lon=(t.x+.5)/n*360-180;
 await mkdir(resolve(dir,'external-xyz'),{recursive:true});
 const args=[fileURLToPath(new URL('./msfs-exporter/export_region.py',import.meta.url)),c.cache,c.provider,dest,String(lat),String(lon),String(grid)];if(patch)args.push('--patch',...patch.map(String));
 try{if(invoke)await invoke(args);else await run(python,args,{timeout:Math.max(250,Math.min(15000,timeoutMs)),windowsHide:true,maxBuffer:128*1024,env:{...process.env,PYTHONDONTWRITEBYTECODE:'1'}});return true;}catch{return false;}
}
