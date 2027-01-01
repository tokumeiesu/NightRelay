import assert from 'node:assert/strict';
import {mkdtemp,readFile,writeFile,rm} from 'node:fs/promises';
import {join} from 'node:path';import {tmpdir} from 'node:os';
import {prefetchFringe} from './runtime-map.mjs';
import {tileAt} from './import-map.mjs';import {neighborhood,tileCenter} from './window.mjs';
const dir=await mkdtemp(join(tmpdir(),'nr-prefetch-'));
try{
 const active=join(dir,'region.json');await writeFile(active,'unchanged');
 for(const lon of [139.7,179.999,-179.999])for(const [dx,dy] of [[1,0],[-1,0],[0,1],[0,-1]]){
  const seen=[],c=tileAt(35.65,lon),prior=new Set(neighborhood(c,1).map(t=>`${t.x}/${t.y}`));let inFlight=0;
  const task=async(t,kind)=>{assert.equal(++inFlight,1);await Promise.resolve();seen.push([`${t.x}/${t.y}`,kind]);inFlight--;};
  const r=await prefetchFringe(35.65,lon,dir,dx,dy,{terrainLoad:async(d,t)=>task(t,'terrain'),highLoad:async(d,t)=>task(t,'high'),photoLoad:async(d,t,img)=>{await task(t,'photo');img.photo=true;}});
  assert.deepEqual([r.ready,r.photos,r.total],[3,3,3]);assert.equal(seen.length,9);const ids=new Set(seen.map(x=>x[0]));assert.equal(ids.size,3);for(const id of ids)assert(!prior.has(id));
 }
 let n=0;const r=await prefetchFringe(35.65,139.7,dir,1,0,{terrainLoad:async()=>{if(n++===0)throw Error('offline');},highLoad:async()=>null,photoLoad:async(d,t,img)=>{img.photo=true;}});assert.equal(r.ready,2);assert.equal(r.photos,2);assert.equal(r.warnings.length,1);
 let collisionRequests=0,otherRequests=0;
 const fast=await prefetchFringe(35.65,139.7,dir,1,0,{driveOnly:true,
  terrainLoad:async()=>{collisionRequests++;},highLoad:async()=>{otherRequests++;},
  photoLoad:async()=>{otherRequests++;},warmDetail:true});
 assert.deepEqual([fast.ready,fast.total,fast.photos,collisionRequests,otherRequests],[3,3,0,3,0]);
 await assert.rejects(prefetchFringe(35,139,dir,1,1),/direction/);
 assert.equal(await readFile(active,'utf8'),'unchanged');console.log('PASS 12 cardinal/dateline fringes, serial requests, partial failure, no region activation');
}finally{await rm(dir,{recursive:true,force:true});}
