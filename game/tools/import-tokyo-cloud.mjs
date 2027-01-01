import {open,stat,rename,mkdir} from 'node:fs/promises';
import {resolve} from 'node:path';
import {tileAt} from './import-map.mjs';
const root='https://gic-tokyo.s3.ap-northeast-1.amazonaws.com/2024/dig/';
const [accept,lat,lon]=process.argv.slice(2);
if(accept!=='--accept-tokyo-terms')throw Error('Review https://gic-tokyo.s3.ap-northeast-1.amazonaws.com/2023/dig/doc/license.pdf first');
const t=tileAt(Number(lat),Number(lon),17),dir=resolve(process.env.NIGHTRELAY_WORLD_DIR,'lidar-tokyo');
await mkdir(dir,{recursive:true});
const index=await fetch(root+'Vectortile/23ku/lp/17/'+t.x+'/'+t.y+'.pbf',{signal:AbortSignal.timeout(15000)});
if(!index.ok)throw Error('No local index');
const ids=new Set(Buffer.from(await index.arrayBuffer()).toString().match(/09[A-Z]{2}[0-9]{4}\.zip/g));
for(const id of [...ids].slice(0,4).reverse()){
 const url=root+'lp/'+id,dest=resolve(dir,id),size=Number((await fetch(url,{method:'HEAD'})).headers.get('content-length'));
 if(!size||size>180000000||(await stat(resolve(dir,id+'.las.zip')).catch(()=>null))?.size===size||(await stat(dest).catch(()=>null))?.size===size)continue;
 const tmp=dest+'.part',file=await open(tmp,'w');
 let offset=0;
 async function download(){
  while(offset<size){
   const start=offset,end=Math.min(size,offset+=2097152)-1;
   for(let i=0;i<3;i++)try{
    const r=await fetch(url,{headers:{Range:'bytes='+start+'-'+end},signal:AbortSignal.timeout(20000)});
    if(r.status!==206||r.headers.get('content-range')!=='bytes '+start+'-'+end+'/'+size)throw Error('range');
    const bytes=Buffer.from(await r.arrayBuffer());
    if(bytes.length!==end-start+1||(await file.write(bytes,0,bytes.length,start)).bytesWritten!==bytes.length)throw Error('truncated');
    break;
   }catch(e){if(i===2)throw e}
  }
 }
 const results=await Promise.allSettled(Array.from({length:4},download));await file.close();
 if(results.some(q=>q.status==='rejected')){console.warn('Incomplete',id);continue}
 await rename(tmp,dest);console.log('Loaded',id,size);
}
