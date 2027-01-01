import assert from 'node:assert/strict';
import {mkdtemp,rm} from 'node:fs/promises';
import {tmpdir} from 'node:os';
import {join} from 'node:path';
import {deflateSync} from 'node:zlib';
import {quickWindow} from './runtime-map.mjs';
import {tileAt} from './import-map.mjs';
import {decodeTerrain} from './terrain.mjs';
import {holeCandidates,corroborateHoles} from './terrain-holes.mjs';

function png(values,alpha=null,n=2){
 const crc=b=>{let c=0xffffffff;for(const x of b){c^=x;for(let i=0;i<8;i++)c=(c>>>1)^((c&1)?0xedb88320:0);}return(c^0xffffffff)>>>0;};
 const chunk=(type,bytes)=>{
  const key=Buffer.from(type),n=Buffer.alloc(4),c=Buffer.alloc(4);n.writeUInt32BE(bytes.length);c.writeUInt32BE(crc(Buffer.concat([key,bytes])));
  return Buffer.concat([n,key,bytes,c]);
 };
 const h=Buffer.alloc(13);h.writeUInt32BE(n,0);h.writeUInt32BE(n,4);h[8]=8;h[9]=alpha?6:2;
 const c=alpha?4:3, row=n*c+1,raw=Buffer.alloc(n*row);
 for(let i=0;i<n*n;i++){const offset=Math.floor(i/n)*row+1+(i%n)*c;raw.writeUIntBE(Math.round((values[i]+32768)*256),offset,3);if(alpha)raw.writeUInt8(alpha[i],offset+3);}
 return Buffer.concat([Buffer.from('89504e470d0a1a0a','hex'),chunk('IHDR',h),chunk('IDAT',deflateSync(raw)),chunk('IEND',Buffer.alloc(0))]);
}
assert.throws(()=>decodeTerrain(png([100,-2000,100,100],[255,0,255,255])),/Invalid elevation/);
assert.equal(decodeTerrain(png([100,100,100,100],[255,255,255,255])).heights[2000],100);
const dir=await mkdtemp(join(tmpdir(),'nr-terrain-gap-'));
try{
 const center=tileAt(0,0),{x,y}=center;
 const requests=[],exact=png([15,15,15,15]),parent=png([-20,-10,0,10]);
 let exactRecovered=false;
 const get=async(url,host)=>{
  if(host!=='s3.amazonaws.com')throw Error('unexpected source');
  requests.push(url);
  if(url.includes('/terrarium/13/')){
   assert(url.endsWith('/'+(x>>1)+'/'+(y>>1)+'.png'));
   await new Promise(r=>setTimeout(r,5));return parent;
  }
  if(!exactRecovered&&[y,y+1].some(j=>url.endsWith('/14/'+(x+1)+'/'+j+'.png')))throw Error('missing child');
  return exact;
 };
 const opts={getBytes:get,globalPhoto:false,initialDetail:false,vectorLoad:async()=>null};
 const degraded=await quickWindow(0,0,dir,opts);
 assert.equal(degraded.window.width,3,'missing child tiles must not shrink the whole map');
 const n=degraded.terrain.n,z=(a,b)=>degraded.terrain.heights[b*n+a];
 assert.equal(n,193);assert.equal(requests.filter(q=>q.includes('/terrarium/13/')).length,1);
 assert.match(degraded.terrain.source,/parent DEM z13/);
 assert.equal(z(128,96),15,'the child observation owns its boundary, not the coarser estimate');
 assert.equal(z(160,96),-7.5,'map parent geometry to the appropriate quadrant; negative terrain (water/bathymetry) is not used as a missing-data marker');
 assert.equal(z(160,128),-2.5,'two fallback children share a continuous seam at the correct parent position');
 requests.length=0;
 assert.deepEqual((await quickWindow(0,0,dir,opts)).terrain.heights,degraded.terrain.heights);
 assert(!requests.some(q=>q.includes('/terrarium/13/')),'warm parent is verified/reused');
 exactRecovered=true;requests.length=0;
 const recovered=await quickWindow(0,0,dir,opts);
 assert.equal(requests.filter(q=>q.includes('/terrarium/14/')).length,2);
 assert(!/parent DEM/.test(recovered.terrain.source));assert(recovered.terrain.heights.every(h=>h===15));
 const offline={...opts,getBytes:async()=>{throw Error('offline');}};
 await assert.rejects(()=>quickWindow(0,0,join(dir,'no-terrain'),offline),/Destination terrain unavailable/);
 console.log('PASS automatic region: a missing z14 child keeps 3×3 terrain using verified z13 parent; finest seam, negative elevations, offline reuse, no-data rejection and exact recovery');
 // A single corrupted depression, next to genuinely deep terrain with broad support.
 const fixtureN=65,cx=30,cy=30,k=cy*fixtureN+cx,depth=-2800;
 const coast=Array.from({length:fixtureN**2},(_,i)=>i%fixtureN<10?depth:5);
 coast[k]=-1300;const suspect=png(coast,null,fixtureN),good=png([5,5,5,5]);
 const inspectDir=join(dir,'mixed-depressions');
 const remapped=await quickWindow(0,0,inspectDir,{...opts,centerOnly:true,getBytes:async(url,host)=>{
   if(host!=='s3.amazonaws.com')throw Error('fixture');
   return url.includes('/terrarium/13/')?good:suspect;
 }});
 assert.equal(remapped.terrain.coverage.changed,1);
 assert.equal(remapped.terrain.heights[k],5);
 assert.equal(remapped.terrain.heights[0],depth);
 assert.equal(remapped.terrain.heights.filter(v=>v===depth).length,650);
 // A conflicting parent protects a genuine depression or an unverified anomaly.
 const grid={n:fixtureN,datum:'mean-sea-level',heights:coast};
 const candidates=holeCandidates(grid,30);assert.equal(candidates.length,1);assert.equal(candidates[0].i,k);
 for(const p of [{...grid,heights:Array(coast.length).fill(600)},{...grid,datum:'other'},null])assert.equal(corroborateHoles(grid,p,candidates).changed,0);
 const edge=Array.from({length:fixtureN**2},(_,i)=>i%fixtureN<31?-500:10);
 assert.equal(holeCandidates({...grid,heights:edge},30).length,0);
 console.log('PASS corroborated isolated DEM pits only: exact local and parent evidence, retains steep coast and deep source seabed, rejects unverified parent/datum');
}finally{await rm(dir,{recursive:true,force:true});}
