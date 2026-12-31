import assert from 'node:assert/strict';
import {mkdtemp,mkdir,writeFile,readFile,rm} from 'node:fs/promises';
import {tmpdir} from 'node:os';import {join} from 'node:path';
import {tileAt,sha} from './import-map.mjs';
import {tileCenter,neighborhood,mergeWindow,clipRoad,triangulate,jpegSize,importWindow} from './window.mjs';
const c=tileAt(35.6595,139.7005),tiles=neighborhood(c),n=65;
const region=(t,i)=>({schema:1,tile:{z:t.z,x:t.x,y:t.y},...tileCenter(t),size:2000+(t.dy??0)*2,source:'fixture',roads:[{a:[-2000,0],b:[2000,0],width:8}],buildings:[{ring:[[0,0],[10,0],[10,8],[5,4],[0,8]],height:12}],terrain:{n,heights:Array(n*n).fill(i*10),datum:'mean-sea-level',source:'fixture'}});
let entries=tiles.map(region),m=mergeWindow(c,1,entries),g=m.terrain.n,H=m.terrain.heights;assert.equal(g,193);assert.equal(m.size,6000);assert.equal(H[32*g+64],5);assert.equal(H[64*g+64],20);assert.equal(H[64*g+128],30);assert.equal(H[96*g+96],40);assert.equal(m.roads.length,9);assert(Math.abs(m.roads[0].b[0]-m.roads[1].a[0])<1e-8);assert.equal(m.buildings[4].triangles.length,9);assert.equal(m.window.tiles[4].ix,1);
assert.throws(()=>mergeWindow(c,1,entries.slice(1)));assert.throws(()=>mergeWindow(c,1,entries.map((d,i)=>i===2?{...d,terrain:undefined}:d)));assert.equal(neighborhood({z:14,x:0,y:500})[0].x,16383);assert.deepEqual(clipRoad([-2,0],[2,0],1),[[-1,0],[1,0]]);assert.equal(clipRoad([-2,2],[2,2],1),null);
let poly=triangulate([[0,0],[5,0],[5,5],[3,2],[0,5]]);let area=0;for(let i=0;i<poly.triangles.length;i+=3){let [a,b,d]=poly.triangles.slice(i,i+3).map(j=>poly.ring[j]);area+=((b[0]-a[0])*(d[1]-a[1])-(b[1]-a[1])*(d[0]-a[0]))/2;}assert.equal(area,17.5);assert.equal(triangulate([[0,0],[1,1],[2,2]]),null);assert(triangulate([[0,0],[0,5],[5,5],[5,0]]));console.log('PASS 3x3 common lattice / edge + corner averaging / shared coordinates / antimeridian / clipping / concave polygon triangulation');
// Minimal synthetic JPEG header; not a decodable photograph.
const jpg=Buffer.from('ffd8ffc0000b080100010001011100ffd9','hex');assert.deepEqual(jpegSize(jpg),{w:256,h:256});assert.throws(()=>jpegSize(jpg.subarray(0,-1)));let bad=Buffer.from(jpg);bad[7]=0x20;assert.throws(()=>jpegSize(bad));
const dir=await mkdtemp(join(tmpdir(),'nr-window-'));try{for(let [i,t] of tiles.entries()){let folder=join(dir,'regions',`${t.z}-${t.x}-${t.y}`);await mkdir(folder,{recursive:true});let b=Buffer.from(JSON.stringify(region(t,i)));await writeFile(join(folder,'region.json'),b);await writeFile(join(folder,'region.json.sha256'),sha(b));await writeFile(join(folder,'photo.jpg'),jpg);await writeFile(join(folder,'photo.jpg.sha256'),sha(jpg));}let result=await importWindow(35.6595,139.7005,dir,{offline:true,photos:true,getBytes:()=>{throw Error('Network forbidden')}});assert.equal(result.tiles,9);assert.equal(result.photos,9);assert.equal(result.vectorBytes,0);let saved=await readFile(join(dir,'region.json'));let missing=tiles[0],p=join(dir,'regions',`${missing.z}-${missing.x}-${missing.y}`,'region.json');await writeFile(p,'broken');await assert.rejects(()=>importWindow(35.6595,139.7005,dir,{offline:true}));assert.deepEqual(await readFile(join(dir,'region.json')),saved);console.log('PASS offline window assembly / optional photos / corrupt tile rejected / active region preserved');}finally{await rm(dir,{recursive:true,force:true});}

 // Dense windows must preserve height-bearing neighbours even with a full center tile.
{
 const dense=tiles.map(region);
 const metadata=dense[4].buildings[0];
 const measured={...metadata,observedHeight:9,heightProvenance:'overture:height'};
 dense[4].buildings=[...Array(10000).fill(metadata),measured];
 for(let i=0;i<9;i++)if(i!==4)dense[i].buildings=Array(1500).fill(measured);
 for(const centerFirst of [true,false]){
  const {buildings}=mergeWindow(c,1,dense,{centerFirst});
  assert.equal(buildings.length,10000);
  assert(buildings.every(b=>b.observedHeight===9&&b.triangles.length===9));
  assert.equal(buildings.filter(b=>b.tileSection===4).length,1);
  assert.equal(new Set(buildings.map(b=>b.tileSection)).size,9);
 }
 console.log('PASS dense windows preserve source heights and all nine sections');
}
