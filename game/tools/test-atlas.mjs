import assert from 'node:assert/strict';
import {mkdtemp,rm,writeFile,readFile} from 'node:fs/promises';
import {tmpdir} from 'node:os';
import {join} from 'node:path';
import {atlas,globalUrl,groundUrl,cachedJpeg} from './map-atlas.mjs';
import {bounds,convert,vectorTile} from './overture.mjs';
import {selectScene,sentinelTile,mercatorBounds} from './sentinel.mjs';
import {tileAt} from './import-map.mjs';
// Minimal JPEG frame fixture: tests header validation, not decoder output.
function jpg(w,h){const a=Buffer.from([255,216,255,192,0,8,8,0,0,0,0,3,255,217]);a.writeUInt16BE(h,7);a.writeUInt16BE(w,9);return a;}
const dir=await mkdtemp(join(tmpdir(),'nr-atlas-'));try{
const hits=[];const get=async(url,host)=>{hits.push([url,host]);return host==='gibs.earthdata.nasa.gov'?jpg(2048,1024):jpg(256,256);};
assert(globalUrl().includes('BBOX=-180,-90,180,90'));let r=await atlas(35.65,139.7,14,dir,get);assert.equal(r.downloaded,10);assert.equal(hits.length,10);hits.length=0;r=await atlas(35.65,139.7,14,dir,get);assert.equal(r.downloaded,0);assert.equal(hits.length,0);r=await atlas(40,-70,3,dir,get);assert.equal(r.downloaded,0);assert.equal(hits.length,0);
await writeFile(join(dir,'map-atlas','earth.jpg'),Buffer.from('bad'));await atlas(35.65,139.7,0,dir,get);assert.equal(hits.length,1);assert(groundUrl(tileAt(35,139)).includes('EPSG:3857'));await assert.rejects(()=>cachedJpeg(join(dir,'bad.jpg'),'x','x',async()=>jpg(512,512),[256,256]),/dimensions/);
const t=tileAt(35.65,139.7),[w,s,e,n]=bounds(t),x=(w+e)/2,y=(s+n)/2,fc=features=>({type:'FeatureCollection',features}),building=fc([{geometry:{type:'Polygon',coordinates:[[[x,y],[x+.0001,y],[x+.0001,y+.0001],[x,y+.0001],[x,y]]]},properties:{height:18}}]),road=fc([{geometry:{type:'LineString',coordinates:[[w-.001,y],[e+.001,y]]},properties:{subtype:'road',class:'primary'}},{geometry:{type:'LineString',coordinates:[[w,y],[e,y]]},properties:{subtype:'rail',class:'primary'}}]);
const v=convert(t,building,road);assert.equal(v.buildings.length,1);assert.equal(v.buildings[0].height,18);assert.equal(v.roads.length,1);assert(v.roads[0].width===10);let calls=0,query=async type=>{calls++;return type==='building'?building:road;};await vectorTile(dir,t,{query});assert.equal(calls,2);await vectorTile(dir,t,{query,allowNetwork:false});assert.equal(calls,2);assert.equal(await vectorTile(dir,{...t,x:t.x+1},{query,allowNetwork:false}),null);
let good={id:'fixture',bbox:[w-.1,s-.1,e+.1,n+.1],properties:{'eo:cloud_cover':5,datetime:'2026-01-01'},assets:{visual:{href:'https://sentinel-cogs.s3.us-west-2.amazonaws.com/example/TCI.tif'}}};let bad={...good,id:'bad',properties:{'eo:cloud_cover':0},assets:{visual:{href:'https://untrusted.example/TCI.tif'}}};assert.equal(selectScene(fc([bad,good]),bounds(t)).id,'fixture');assert.equal(selectScene(fc([bad]),bounds(t)),null);assert(mercatorBounds(t)[0]<mercatorBounds(t)[2]);let rendered=0,file=join(dir,'s2.jpg');assert(await sentinelTile(file,t,{getBytes:async()=>Buffer.from(JSON.stringify(fc([good]))),render:async(scene,bb,out)=>{rendered++;assert.equal(scene.id,'fixture');await writeFile(out,jpg(256,256));}}));assert(await sentinelTile(file,t,{getBytes:async()=>{throw Error('cache not used')}}));assert.equal(rendered,1);assert(JSON.parse(await readFile(file+'.source.json')).source.includes('Copernicus'));
console.log('PASS global atlas / local XYZ / no repeat download / corruption recovery / image bounds / Overture conversion, bounded center and cache / Sentinel scene selection, host restriction and cached output (fixtures)');
}finally{await rm(dir,{recursive:true,force:true});}
