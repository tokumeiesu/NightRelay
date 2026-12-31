import assert from 'node:assert/strict';
import {mkdtemp,readFile,writeFile,rm} from 'node:fs/promises';
import {tmpdir} from 'node:os';
import {join} from 'node:path';
import {gzipSync} from 'node:zlib';
import {Pbf,VectorTile} from './vector.mjs';
import {decodeGsiBuildingFootprints,gsiBuildingFootprints,gsiBuildingTileId,readGsiBuildingTile,GSI_BUILDINGS_ARCHIVE} from './gsi-building-footprints.mjs';

const pm={z:16,x:56403,y:26431},p={x:112807,y:52863,z:17};
const rect=(a,b,c,d)=>[[a,b],[c,b],[c,d],[a,d]];
const shape=rect(2240,2200,2400,2350),second=rect(2450,2220,2550,2350),outOfPatch=rect(1200,1400,1450,1450),courtyard=[rect(2600,2250,2900,2450),rect(2670,2310,2760,2400).reverse()];
const zig=x=>x<0?-2*x-1:x*2;
function feature(rings,id,code,pbf){
 let px=0,py=0,g=[];
 for(const r of rings){
  for(let i=0;i<r.length;i++){if(i<2)g.push(i===0?9:((r.length-1)<<3)|2);
   const [x,y]=r[i];g.push(zig(x-px),zig(y-py));px=x;py=y;}
  g.push(15);
 }
 pbf.writeVarintField(1,id);pbf.writePackedVarint(2,[0,code]);pbf.writeVarintField(3,3);pbf.writePackedVarint(4,g);
}
function tile(){
 const pbf=new Pbf();
 pbf.writeMessage(3,(_,w)=>{
  w.writeVarintField(15,2);w.writeStringField(1,'BldA');w.writeVarintField(5,4096);
  w.writeStringField(3,'vt_code');
  w.writeMessage(4,(_,v)=>v.writeVarintField(4,3101));
  w.writeMessage(4,(_,v)=>v.writeVarintField(4,5200));
  for(const [i,r] of [[shape],[second],[shape],[outOfPatch],courtyard,[rect(3000,2250,3100,2400)]].entries())
   w.writeMessage(2,(_,v)=>feature(r,i+1,Number(i===5),v));
 },null);
 return Buffer.from(pbf.finish());
}
function varints(nums){
 const a=[];
 for(let n of nums){while(n>127){a.push((n%128)|128);n=Math.floor(n/128);}a.push(n);}
 return Buffer.from(a);
}
const data=tile(),id=gsiBuildingTileId(pm.z,pm.x,pm.y),stored=gzipSync(data);
assert.deepEqual([0,1,2,3,4].map((_,i)=>i?gsiBuildingTileId(1,...[[0,0],[0,1],[1,1],[1,0]][i-1]):gsiBuildingTileId(0,0,0)),[0,1,2,3,4]);
const leaf=gzipSync(varints([1,id,1,stored.length,1])),root=gzipSync(varints([1,id,0,leaf.length,1]));
const full=Buffer.alloc(25000),start=16450,entry=17050;
full.write('PMTiles');full[7]=3;[127,root.length,0,0,start,leaf.length,entry,stored.length].forEach((n,i)=>full.writeBigUInt64LE(BigInt(n),8+i*8));
full.set([2,2,1,4,16],97);root.copy(full,127);leaf.copy(full,start);stored.copy(full,entry);
assert.equal(new VectorTile(new Pbf(data)).layers.BldA.length,6);
const rows=decodeGsiBuildingFootprints(data,p);
assert.equal(rows.length,2);assert(rows.every(r=>r.ring.length===4&&r.observedHeight===undefined&&r.floors===undefined&&r.heightProvenance===undefined));
assert.equal(decodeGsiBuildingFootprints(data,{...p,x:p.x-1,y:p.y-1}).length,1);

let calls=[];
const good=async(url,off,n)=>{
 assert.equal(url,GSI_BUILDINGS_ARCHIVE);calls.push([off,n]);
 return {bytes:full.subarray(off,off+n),contentRange:'bytes '+off+'-'+(off+n-1)+'/'+full.length,etag:'"fixture-etag"'};
};
assert((await readGsiBuildingTile(pm,{getBytes:good})).bytes.equals(data));
assert.equal(calls.length,3);
await assert.rejects(()=>readGsiBuildingTile(pm,{getBytes:async(u,o,n)=>({...await good(u,o,n),...(o?{etag:'"altered"'}:{})})}),/changed/);
await assert.rejects(()=>readGsiBuildingTile(pm,{getBytes:async(u,o,n)=>({...await good(u,o,n),...(o?{contentRange:'bytes 0-5/800'}:{})})}),/range incorrect/);
const tmp=await mkdtemp(join(tmpdir(),'nrgsi382-'));
try{
 const saved=process.env.NIGHTRELAY_OFFLINE;
 delete process.env.NIGHTRELAY_OFFLINE;
 calls=[];
 const answers=await Promise.all([gsiBuildingFootprints(tmp,p,{getBytes:good}),gsiBuildingFootprints(tmp,{...p,x:p.x-1,y:p.y-1},{getBytes:good})]);
 assert.equal(calls.length,3);assert.deepEqual(answers.map(q=>q.coverage),[2,1]);assert(answers[0].source.includes('Geospatial Information Authority of Japan'));
 calls=[];const cached=await gsiBuildingFootprints(tmp,p,{getBytes:good,allowNetwork:false});assert.deepEqual(cached,answers[0]);assert.equal(calls.length,0);
 process.env.NIGHTRELAY_OFFLINE='1';
 assert.equal((await gsiBuildingFootprints(tmp,p,{getBytes:good})).coverage,2);assert.equal(calls.length,0);
 const file=join(tmp,'gsi-buildings-pm-v1','16-56403-26431.pbf');
 assert((await readFile(file)).equals(data));await writeFile(file,'tampered');
 assert.equal(await gsiBuildingFootprints(tmp,p,{getBytes:good,allowNetwork:false}),null);
 assert.equal(await gsiBuildingFootprints(tmp,{z:17,x:0,y:0},{getBytes:good}),null);assert.equal(calls.length,0);
 if(saved===undefined)delete process.env.NIGHTRELAY_OFFLINE;else process.env.NIGHTRELAY_OFFLINE=saved;
}finally{await rm(tmp,{recursive:true,force:true});}

console.log('PASS official GSI range selection, ETag and byte limits, bounded/authentic map footprints only, geometry ownership, courtyard exclusion, verified warm cache and offline no-network');
