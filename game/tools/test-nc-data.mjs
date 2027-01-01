import assert from 'node:assert/strict';
import {mkdtemp,mkdir,writeFile,rm} from 'node:fs/promises';
import {tmpdir} from 'node:os';import {join} from 'node:path';
import {eoxUrl,ncEnabled,EOX} from './nc-data.mjs';import {atlas} from './map-atlas.mjs';import {runtimeWindow} from './runtime-map.mjs';import {tileAt} from './import-map.mjs';import {bounds} from './overture.mjs';
const dir=await mkdtemp(join(tmpdir(),'nr-nc-')),old=process.env.NIGHTRELAY_NONCOMMERCIAL;
const jpg=(w,h)=>{let a=Buffer.from([255,216,255,192,0,8,8,0,0,0,0,3,255,217]);a.writeUInt16BE(h,7);a.writeUInt16BE(w,9);return a;};
try{process.env.NIGHTRELAY_NONCOMMERCIAL='1';assert(ncEnabled());assert(eoxUrl({z:14,x:12,y:34}).endsWith('/14/34/12.jpg'));assert.throws(()=>eoxUrl({z:15,x:1,y:1}));
 for(let k of ['gba','fabdem']){let f=join(dir,'noncommercial',k);await mkdir(f,{recursive:true});await writeFile(join(f,k==='gba'?'fixture.sqlite':'fixture.tif'),'fixture');}
 const hits=[];const getBytes=async(url,host)=>{hits.push(host);if(host==='tiles.maps.eox.at')return jpg(256,256);if(host==='gibs.earthdata.nasa.gov')return jpg(2048,1024);throw Error('offline fixture');};
 const t=tileAt(40,-70);const ncInvoke=async(kind,folder,t)=>{if(kind==='fabdem')return {n:65,heights:Array(4225).fill(11),datum:'EGM2008',source:'FABDEM fixture'};let [w,s,e,n]=bounds(t),a=(w+e)/2,b=(s+n)/2;return {type:'FeatureCollection',features:[{geometry:{type:'Polygon',coordinates:[[[a,b],[a+.0001,b],[a+.0001,b+.0001],[a,b+.0001],[a,b]]]},properties:{height:12}}]};};
 const r=await runtimeWindow(40,-70,dir,{getBytes,ncInvoke});assert.equal(r.terrain.datum,'EGM2008');assert(r.usesNoncommercial);assert(r.buildings.some(b=>b.heightProvenance==='gba:height'));assert(r.window.tiles.some(t=>t.photoEOX&&t.photoAttribution===EOX));assert.equal(hits.filter(h=>h==='s3.amazonaws.com').length,0);assert.equal(hits.filter(h=>h==='tiles.maps.eox.at').length,1);
 hits.length=0;await runtimeWindow(40,-70,dir,{getBytes,ncInvoke});assert.equal(hits.filter(h=>h==='tiles.maps.eox.at').length,0);
 await atlas(40,-70,10,dir,getBytes);assert(hits.includes('tiles.maps.eox.at'));
 // Partial FABDEM coverage must not silently mix vertical datums or fabricate a destination.
 await assert.rejects(()=>runtimeWindow(40,-70,dir,{getBytes,ncInvoke:async(k,f,t)=>k==='fabdem'&&t.dx===1?null:ncInvoke(k,f,t)}),/Destination terrain unavailable/);
 process.env.NIGHTRELAY_NONCOMMERCIAL='0';hits.length=0;assert(!ncEnabled());await atlas(40,-70,10,dir,getBytes);assert(!hits.includes('tiles.maps.eox.at'));await assert.rejects(()=>runtimeWindow(40,-70,dir,{getBytes,ncInvoke}),/Destination terrain unavailable/);
 console.log('PASS EOX WMTS / cache / NC opt-out / full-window FABDEM offline / GBA runtime source provenance / partial coverage rejection');
}finally{if(old===undefined)delete process.env.NIGHTRELAY_NONCOMMERCIAL;else process.env.NIGHTRELAY_NONCOMMERCIAL=old;await rm(dir,{recursive:true,force:true});}
