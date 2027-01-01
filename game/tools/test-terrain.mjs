import assert from 'node:assert/strict';
import {deflateSync} from 'node:zlib';
import {mkdtemp,readFile,writeFile,rm} from 'node:fs/promises';
import {tmpdir} from 'node:os';
import {join} from 'node:path';
import {decodeTerrain} from './terrain.mjs';
import {importRegion} from './import-map.mjs';
function crc32(b){let c=0xffffffff;for(const x of b){c^=x;for(let i=0;i<8;i++)c=(c>>>1)^((c&1)?0xedb88320:0);}return (c^0xffffffff)>>>0;}
function chunk(type,b){let t=Buffer.from(type),h=Buffer.alloc(4),c=Buffer.alloc(4);h.writeUInt32BE(b.length);c.writeUInt32BE(crc32(Buffer.concat([t,b])));return Buffer.concat([h,t,b,c]);}
let ih=Buffer.alloc(13);ih.writeUInt32BE(2,0);ih.writeUInt32BE(2,4);ih[8]=8;ih[9]=2;
// Unfiltered first row, Sub-filtered second row: -1.5, 10; 20, 40 m.
let raw=Buffer.from([0,127,254,128,128,10,0,1,128,20,0,0,20,0]);
let png=Buffer.concat([Buffer.from('89504e470d0a1a0a','hex'),chunk('IHDR',ih),chunk('IDAT',deflateSync(raw)),chunk('IEND',Buffer.alloc(0))]);
let d=decodeTerrain(png,3);assert.deepEqual(d.heights,[-1.5,4.25,10,9.25,17.125,25,20,30,40]);assert.throws(()=>decodeTerrain(png.subarray(0,-1)));assert.throws(()=>decodeTerrain(png,130));console.log('PASS Terrarium signed heights / fractional heights / PNG filtering / interpolation / size limits');
let bad=Buffer.from(png);bad[20]^=1;assert.throws(()=>decodeTerrain(bad));
const dir=await mkdtemp(join(tmpdir(),'nr-earth-'));
try{let hits=0;const getBytes=async url=>{hits++;if(url.endsWith('/planet'))return Buffer.from(JSON.stringify({tiles:['https://tiles.openfreemap.org/{z}/{x}/{y}.pbf']}));if(url.endsWith('.pbf'))return Buffer.alloc(0);if(url.endsWith('.png'))return png;throw Error(url)};
 let r=await importRegion(35.6595,139.7005,dir,{getBytes});assert(r.terrain);assert.equal(hits,3);assert.equal(JSON.parse(await readFile(join(dir,'region.json'),'utf8')).terrain.n,65);let saved=await readFile(join(dir,'region.json'));r=await importRegion(35.6595,139.7005,dir,{getBytes:async()=>{throw Error('Offline')}});assert(r.cached);assert.equal(hits,3);await assert.rejects(()=>importRegion(35.6595,139.7005,dir,{refresh:true,getBytes:async()=>{throw Error('Offline')}}));assert.deepEqual(await readFile(join(dir,'region.json')),saved);await importRegion(35.6595,139.7005,dir,{refresh:true,getBytes});assert.equal(hits,6);const cache=join(dir,'regions',`${r.tile.z}-${r.tile.x}-${r.tile.y}`,'region.json');await writeFile(cache,'corrupt');await assert.rejects(()=>importRegion(35.6595,139.7005,dir,{getBytes:async()=>{throw Error('Offline')}}));assert.deepEqual(await readFile(join(dir,'region.json')),saved);console.log('PASS explicit tile import (mock HTTP) / offline cache / refresh / corrupt-cache rejection / active data preservation');
}finally{await rm(dir,{recursive:true,force:true});}
