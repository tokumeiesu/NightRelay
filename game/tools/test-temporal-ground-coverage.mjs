import assert from 'node:assert/strict';
import {mkdtemp,readFile,rm,writeFile} from 'node:fs/promises';
import {resolve} from 'node:path';
import {tmpdir} from 'node:os';
import {execFile} from 'node:child_process';
import {promisify} from 'node:util';
import {fileURLToPath} from 'node:url';
import {activeTemporalGround,processTemporalQueue,temporalGround,cachedTemporalGround} from './temporal-ground.mjs';
import {basePhoto} from './runtime-map.mjs';
import {livePhoto} from './live-photo.mjs';
import {tileAt} from './import-map.mjs';
const py=process.env.NR_TEST_PYTHON||process.env.NIGHTRELAY_GEO_PYTHON;
if(!py)throw Error('Set NR_TEST_PYTHON to the Rasterio/NumPy/Pillow environment');
const python=promisify(execFile), script=fileURLToPath(new URL('./test-temporal-ground-raster-coverage.py',import.meta.url));
const world=await mkdtemp(resolve(tmpdir(),'nr-world-ground-'));
const envKeys=['NIGHTRELAY_NONCOMMERCIAL','NIGHTRELAY_GEO_PYTHON','NIGHTRELAY_OFFLINE'];
const env=Object.fromEntries(envKeys.map(k=>[k,process.env[k]]));
const nothing=async()=>{throw Error('unexpected online read');};
const discover=dates=>async()=>({scenes:dates.map(date=>({date,visualURL:'visual-'+date,sclURL:'scl-'+date})),angles:[]});
const run=async(req,out,scenario)=>JSON.parse((await python(py,['-B',script,req,out,scenario])).stdout||'null');
const now=()=>Date.parse('2026-12-17T08:00Z');
const tiles=[tileAt(-23.54,-46.64),tileAt(1.28,103.85),tileAt(9.04,38.76)];
try{
 process.env.NIGHTRELAY_GEO_PYTHON=py;delete process.env.NIGHTRELAY_OFFLINE;process.env.NIGHTRELAY_NONCOMMERCIAL='1';
 const ctx=resolve(world,'context.json');await writeFile(ctx,'{}');await run(ctx,world,'generate-context');
 const eox=await readFile(resolve(world,'eox.jpg')),nasa=await readFile(resolve(world,'nasa.jpg'));
 const hosts=[];
 const fetch=async(url,host)=>{
  assert.equal(new URL(url).hostname,host);
  hosts.push(host);
  if(host==='tiles.maps.eox.at')return eox;
  if(host==='gibs.earthdata.nasa.gov'){assert(new URL(url).searchParams.get('BBOX').split(',').length===4);return nasa;}
  throw Error('unexpected context');
 };
 const done=[];
 for(const [i,t] of tiles.entries()){
  if(i===2)process.env.NIGHTRELAY_NONCOMMERCIAL='0';
  let launched=0;
  assert.equal(await activeTemporalGround(world,t,{now,launch:()=>++launched}),null);
  assert.equal(launched,1);
  assert.equal(await processTemporalQueue(world,{now,prepare:async(dir,cell)=>{
   const report=await temporalGround(dir,cell,{now,discover:discover(i===1?['2024-05-01','2026-11-02']:['2026-11-02']),fetch,
    prepareAngles:async()=>null,render:(...args)=>run(...args,'fixture')});
   assert.equal(report.state,'ready',JSON.stringify(report));
   done.push(report);
  }}),1);
  const tile={};await basePhoto(world,t,tile,{getBytes:nothing});
  assert.equal(tile.photoFile,'temporal-photo.jpg');
  assert.equal(tile.photoTemporalHash,done[i].sha256);
  const live=await livePhoto(world,t,{grid:0,getBytes:nothing});
  assert.equal(live.file,tile.photoFile);
  assert.equal(live.temporalHash,tile.photoTemporalHash);
 }
 const [one,many,permitted]=done;
 assert.equal(one.observationMode,'single-year-context');
 assert.equal(one.olderFilled,0);
 assert(one.clear>18000&&one.clear<20000&&one.eoxPixels>30000&&one.nasaPixels>10000);
 assert.equal(one.clear+one.eoxPixels+one.nasaPixels,65536);
 assert.match(one.credit,/EOxCloudless.*NASA GIBS/);
 assert.equal(many.observationMode,'multiple-years');
 assert(many.olderFilled>30000&&many.olderFilled<32000);
 assert.equal(many.clear+many.olderFilled+many.eoxPixels+many.nasaPixels,65536);
 assert.deepEqual(hosts,['tiles.maps.eox.at','gibs.earthdata.nasa.gov','tiles.maps.eox.at','gibs.earthdata.nasa.gov','gibs.earthdata.nasa.gov']);
 assert.equal(permitted.eoxIncluded,false);
 assert(!permitted.credit.includes('EOx'));
 assert.equal(await cachedTemporalGround(world,tiles[0],{now}),null);
 const failed=await temporalGround(world,tileAt(40.7,-74.0),{now,discover:discover(['2026-11-02']),fetch:nothing,
   prepareAngles:async()=>null,render:(...args)=>run(...args,'grid-mismatch')});
 assert.match(failed.state,/temporal imagery unavailable/);
 console.log('PASS synthesized native COG windows -> actual raster fusion -> queued generation -> SHA -> base and live game map delivery');
 console.log('RGB coverage complete, aerial observations only:',done.map(r=>[r.clear,r.olderFilled,r.eoxPixels,r.nasaPixels]));
 console.log('PASS low coverage rejection, no duplicate cloud fill count, EOx cache gated when operator disables noncommercial imagery');
}finally{
 for(const k of envKeys){if(env[k]===undefined)delete process.env[k];else process.env[k]=env[k];}
 await rm(world,{recursive:true,force:true});
}
