import assert from 'node:assert/strict';
import {deflateSync} from 'node:zlib';
import {mkdtemp,readFile,writeFile,rm,mkdir} from 'node:fs/promises';
import {tmpdir} from 'node:os';
import {join} from 'node:path';
import {execFileSync} from 'node:child_process';
import {decodeTerrain} from './terrain.mjs';
import {importRegion,tileAt,sha} from './import-map.mjs';
import {runtimeWindow,quickWindow,prefetchFringe} from './runtime-map.mjs';
import {sceneSection} from './live-enrichment.mjs';
import {livePhoto} from './live-photo.mjs';
import {tileCenter} from './window.mjs';
function crc32(b){let c=0xffffffff;for(const x of b){c^=x;for(let i=0;i<8;i++)c=(c>>>1)^((c&1)?0xedb88320:0);}return (c^0xffffffff)>>>0;}
function chunk(type,b){let t=Buffer.from(type),h=Buffer.alloc(4),c=Buffer.alloc(4);h.writeUInt32BE(b.length);c.writeUInt32BE(crc32(Buffer.concat([t,b])));return Buffer.concat([h,t,b,c]);}
let ih=Buffer.alloc(13);ih.writeUInt32BE(2,0);ih.writeUInt32BE(2,4);ih[8]=8;ih[9]=2;
// Unfiltered first row, Sub-filtered second row: -1.5, 10; 20, 40 m.
let raw=Buffer.from([0,127,254,128,128,10,0,1,128,20,0,0,20,0]);
let png=Buffer.concat([Buffer.from('89504e470d0a1a0a','hex'),chunk('IHDR',ih),chunk('IDAT',deflateSync(raw)),chunk('IEND',Buffer.alloc(0))]);
const dir=await mkdtemp(join(tmpdir(),'nr-runtime-'));
try{
 const hits=[];const getBytes=async(url,host)=>{hits.push({url,host});if(host==='s3.amazonaws.com')return png;throw Error('No imagery fixture');};
 let result=await runtimeWindow(35.65,139.7,dir,{getBytes});assert.equal(result.terrain.n,193);assert.equal(result.window.tiles.length,9);assert.equal(hits.filter(h=>h.host==='s3.amazonaws.com').length,9);assert(!hits.some(h=>h.host==='tiles.openfreemap.org'));assert(result.terrain.source.includes('Mapzen'));
 hits.length=0;result=await runtimeWindow(35.65,139.7,dir,{getBytes});assert.equal(hits.filter(h=>h.host==='s3.amazonaws.com').length,0);
 hits.length=0;const t=tileAt(35.65,139.7);let moved=await runtimeWindow(35.65,139.7+360/16384,dir,{getBytes});assert.equal(moved.tile.x,t.x+1);assert.equal(hits.filter(h=>h.host==='s3.amazonaws.com').length,3);
 let partial=await runtimeWindow(0,0,dir,{getBytes:async(url,host)=>{if(host==='s3.amazonaws.com'&&url.endsWith('/8192/8192.png'))return png;throw Error('missing');}});assert.equal(partial.terrain.n,65);assert(partial.runtimeWarnings.length>0);
 await assert.rejects(()=>runtimeWindow(20,0,dir,{getBytes:async()=>{throw Error('offline')}}),/Destination terrain unavailable/);
 const explicit=[];await runtimeWindow(1,1,dir,{explicitDetail:true,getBytes:async(url,host)=>{explicit.push(host);if(url.endsWith('/planet'))return Buffer.from(JSON.stringify({tiles:['https://tiles.openfreemap.org/{z}/{x}/{y}.pbf']}));if(url.endsWith('.pbf'))return Buffer.alloc(0);if(url.endsWith('.png'))return png;throw Error('missing');}});assert.equal(explicit.filter(h=>h==='tiles.openfreemap.org').length,2);
 const queryCalls=[];const vectorQuery=async(type,bbox)=>{queryCalls.push([type,bbox]);return {type:'FeatureCollection',features:[]};};
 let vector=await runtimeWindow(35.65,139.7,dir,{getBytes,vectorQuery,vectorBudget:3,globalPhoto:false});assert.equal(queryCalls.length,6);assert.equal(vector.window.tiles.length,9);assert.equal(vector.terrain.conditioning.version,3);
 queryCalls.length=0;await runtimeWindow(35.65,139.7,dir,{getBytes,vectorQuery,vectorBudget:3,globalPhoto:false});assert.equal(queryCalls.length,6); // next three missing areas; cached empty regions count as valid
 // 0.3.34: foreground only uses cached vectors, all 9 imagery tiles, same-XYZ atlas reuse.
 const quickDir=join(dir,'quick');await mkdir(join(quickDir,'map-atlas'),{recursive:true});
 const jpg=Buffer.from('ffd8ffc0000b080100010001011100ffd9','hex'),atlasFile=join(quickDir,'map-atlas',`14-${t.x}-${t.y}.jpg`);
 await writeFile(atlasFile,jpg);await writeFile(atlasFile+'.sha256',sha(jpg));
 // Fast warp must request one center tile, and a GSI-only region must not depend on Terrarium.
 const coldCalls=[];const fast=await quickWindow(35.65,139.7,join(dir,'fast-warp'),{centerOnly:true,initialDetail:false,vectorLoad:async()=>null,getBytes:async(u,h)=>{coldCalls.push(u);if(u.includes('dem5a_png')){const rawGSI=Buffer.from([0,0,10,0,0,10,0,0,0,10,0,0,10,0]);const img=Buffer.concat([Buffer.from('89504e470d0a1a0a','hex'),chunk('IHDR',ih),chunk('IDAT',deflateSync(rawGSI)),chunk('IEND',Buffer.alloc(0))]);return img;}if(u.includes('seamlessphoto/14/'))return jpg;throw Error('unexpected foreground provider');}});
 assert.equal(fast.window.width,1);assert.equal(fast.terrain.datum,'JGD-orthometric');assert.equal(fast.terrain.n,97);assert.equal(coldCalls.length,2);assert(!coldCalls.some(u=>u.includes('terrarium')||u.includes('/16/')));
 const stalePath=join(dir,'fast-warp','region.json');await writeFile(stalePath,JSON.stringify({...fast,terrain:{...fast.terrain,datum:'EGM2008',source:'ETOPO 2022',heights:Array(fast.terrain.n**2).fill(999)}}));
 const freshFast=await quickWindow(35.65,139.7,join(dir,'fast-warp'),{centerOnly:true,initialDetail:false,vectorLoad:async()=>null,getBytes:async()=>{throw Error('all data cached');}});
 assert.equal(freshFast.terrain.datum,'JGD-orthometric');assert(!freshFast.terrain.heights.includes(999));
 console.log('PASS fast warp one tile / GSI-only ground / no foreground detail / stale ETOPO not reused');
 const calls=[],progress=[];let vectorCache=0;
 const quick=await quickWindow(35.65,139.7,quickDir,{getBytes:async(u,h)=>{calls.push([u,h]);if(h==='s3.amazonaws.com')return png;if(h==='cyberjapandata.gsi.go.jp')return jpg;throw Error('unexpected provider');},vectorLoad:async(d,q,o)=>{assert.equal(o.allowNetwork,false);vectorCache++;return null;},onProgress:x=>progress.push(x.done)});
 assert.equal(quick.window.tiles.filter(x=>x.photo).length,9);assert.equal(quick.sceneStage,'terrain-imagery');assert.equal(vectorCache,9);assert.deepEqual(progress,[1,2,3,4,5,6,7,8,9]);assert.equal(calls.filter(c=>c[0].includes('/seamlessphoto/14/')).length,8);assert.equal(calls.filter(c=>c[0].includes('/seamlessphoto/16/')).length,16);assert.equal(quick.window.tiles.find(x=>x.x===t.x&&x.y===t.y).photoDetail,true);
 assert.deepEqual(await readFile(join(quickDir,'regions',`14-${t.x}-${t.y}`,'photo.jpg')),jpg);
 // Real cache writers and readers, simulated providers. The next 3x3 window shares six tiles.
 const prefCalls=[];const prefGet=async(u,h)=>{prefCalls.push([u,h]);if(h==='s3.amazonaws.com')return png;if(h==='cyberjapandata.gsi.go.jp')return jpg;throw Error('unexpected provider');};
 const pref=await prefetchFringe(35.65,139.7,quickDir,1,0,{getBytes:prefGet});assert.equal(pref.ready,3);assert.equal(pref.photos,3);assert.equal(prefCalls.filter(c=>c[1]==='s3.amazonaws.com').length,3);assert.equal(prefCalls.filter(c=>c[0].includes('/seamlessphoto/14/')).length,3);assert.equal(prefCalls.filter(c=>c[0].includes('/seamlessphoto/16/')).length,48);
 prefCalls.length=0;const next=tileCenter({...t,x:t.x+1});const warmed=await quickWindow(next.lat,next.lon,quickDir,{getBytes:prefGet,vectorLoad:async()=>null});assert.equal(warmed.window.tiles.length,9);assert.equal(warmed.window.tiles.filter(x=>x.photo).length,9);assert.equal(prefCalls.filter(c=>c[1]==='s3.amazonaws.com'||c[0].includes('/seamlessphoto/14/')).length,0);
 console.log('PASS prefetch warms three fringe tiles; next full window needs zero Terrarium/base photo network requests (mock providers)');
 // Cold MSFS cache is exported directly on the normal map path, before regional detail download.
 const msfsDir=join(dir,'cold-msfs'),cache=join(msfsDir,'cache'),provider=join(msfsDir,'provider.json');await mkdir(cache,{recursive:true});
 await writeFile(provider,JSON.stringify({allowGameUse:true,license:'fixture only',attribution:'MSFS cold cache fixture',keyTemplate:'https://example.invalid/{z}/{x}/{y}.jpg'}));
 await writeFile(join(msfsDir,'msfs-source.json'),JSON.stringify({allowGameUse:true,cache,provider}));
 const python=process.env.NR_TEST_PYTHON||'python3',previousPython=process.env.NIGHTRELAY_GEO_PYTHON;
 execFileSync(python,['-B','-c',`import sqlite3,sys\nc=sqlite3.connect(sys.argv[1]);c.execute('CREATE TABLE Cache (key TEXT,raw INTEGER,expire_time REAL,mode INTEGER,filename TEXT,value BLOB)')\nx,y=map(int,sys.argv[2:]);b=bytes.fromhex('ffd8ffc0000b080100010001011100ffd9')\nfor yy in range(y*16,y*16+16):\n for xx in range(x*16,x*16+16):c.execute('INSERT INTO Cache VALUES (?,1,NULL,1,NULL,?)',(f'https://example.invalid/18/{xx}/{yy}.jpg',b))\nc.commit();c.close()`,join(cache,'cache.db'),String(t.x),String(t.y)]);
 process.env.NIGHTRELAY_GEO_PYTHON=python;
 try{const requests=[];const cold=await quickWindow(35.65,139.7,msfsDir,{getBytes:async(u,h)=>{requests.push(u);if(h==='s3.amazonaws.com')return png;if(h==='cyberjapandata.gsi.go.jp')return jpg;throw Error('fixture');},vectorLoad:async()=>null});const chosen=cold.window.tiles.find(q=>q.x===t.x&&q.y===t.y);assert.equal(chosen.photoDetailGrid,16);assert.equal(chosen.photoAttribution,'MSFS cold cache fixture');assert(!requests.some(u=>u.includes('/seamlessphoto/16/')));const recover=await livePhoto(msfsDir,t,{grid:0,getBytes:async()=>{throw Error('must prefer local cache');}});assert.equal(recover.grid,16);assert.equal(recover.ready,true);}finally{if(previousPython===undefined)delete process.env.NIGHTRELAY_GEO_PYTHON;else process.env.NIGHTRELAY_GEO_PYTHON=previousPython;}
 console.log('PASS 0.3.43 cold MSFS database -> normal center z18 and missing-photo recovery without regional detail download');
 const noImg=await quickWindow(0,0,join(dir,'missing-image'),{getBytes:async(u,h)=>{if(h==='s3.amazonaws.com')return png;throw Error('no photo');},vectorLoad:async()=>null});assert.equal(noImg.terrain.n,193);assert.equal(noImg.window.tiles.filter(x=>x.photo).length,0);
 const recovered=await livePhoto(join(dir,'missing-image'),tileAt(0,0),{grid:0,getBytes:async(u,h)=>{if(h==='gibs.earthdata.nasa.gov')return jpg;throw Error('primary unavailable');}});assert.equal(recovered.ready,true);assert.equal(recovered.file,'global-photo.jpg');
 const staged=await livePhoto(join(dir,'staged'),t,{grid:4,getBytes:async u=>{assert.match(u,/seamlessphoto\/16\//);return jpg;}});assert.equal(staged.ready,true);assert.equal(staged.grid,4);
 const measured={ring:[[-10,-10],[10,-10],[10,10],[-10,10]],observedHeight:25,heightProvenance:'overture:height'};
 const scene=await sceneSection(dir,t,3,4,{load:async(d,q)=>{assert.equal(q.x,t.x);assert.equal(q.y,t.y);return {source:'fixture',roads:[{a:[0,0],b:[20,0],width:6}],buildings:[measured,{ring:measured.ring,height:6}]};}});
 assert.equal(scene.ready,true);assert.equal(scene.buildings.length,1);assert.equal(scene.buildings[0].observedHeight,25);assert.equal(scene.buildings[0].triangles.length,6);assert.equal(scene.roads[0].tileSection,4);assert.deepEqual(scene.roads[0].a,[0,0]);
 const east=await sceneSection(dir,t,3,5,{load:async()=>({roads:[{a:[0,0],b:[20,0],width:6}],buildings:[]})});assert(east.roads[0].a[0]>1000);assert.equal(east.roads[0].tileSection,5);assert.equal((await sceneSection(dir,t,3,4,{load:async()=>null})).ready,false);await assert.rejects(()=>sceneSection(dir,t,3,9));
 console.log('PASS 0.3.34 quick window / 9 images / verified atlas reuse / missing image retry / progressive z16 / source-height scene coordinates');
 console.log('PASS bounded automatic neighbor vectors / cached empty areas / source-preserving collision repair integration');
 console.log('PASS runtime window / cache / automatic movement / no automatic OFM / partial window / explicit center detail / failed destination');
}finally{await rm(dir,{recursive:true,force:true});}
