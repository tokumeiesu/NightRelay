import assert from 'node:assert/strict';
import {mkdtemp,readFile,writeFile,rm,stat} from 'node:fs/promises';
import {execFileSync} from 'node:child_process';
import {tmpdir} from 'node:os';
import {join} from 'node:path';
import {fileURLToPath} from 'node:url';
import {composite} from './world-composite.mjs';
import {decorate} from './surface-fit.mjs';
import {tileCenter} from './window.mjs';
import {sha} from './import-map.mjs';

const python=process.env.NR_TEST_PYTHON??'python';
const env={...process.env};
process.env.NIGHTRELAY_GEO_PYTHON=python;
process.env.NIGHTRELAY_WORLDCOVER='local';
process.env.NIGHTRELAY_ESTIMATED_DETAIL='1';
const root=await mkdtemp(join(tmpdir(),'nr-rpc-appearance-'));
const p={z:17,x:65536,y:65536},parent={z:14,x:8192,y:8192};
const span=40075016.68557849*Math.cos(tileCenter(parent).lat*Math.PI/180)/2**parent.z;
const rows=[{id:'model',observedHeight:14,heightProvenance:'overture:height',
 ring:[[.36,.35],[.60,.35],[.60,.66],[.36,.66]].map(v=>v.map(q=>(q/8-.5)*span))}];
const photo=async()=>({ready:false}),base=async()=>{},loadSurvey=async()=>null,capture=loadSurvey;
const opts={load:async()=>({buildings:rows,source:'Fixture reference footprint / CC0'}),photo,base,loadSurvey,capture};
try{
 const forest=join(root,'satellite-rpc');
 execFileSync(python,['-B',fileURLToPath(new URL('./test-rpc-faces.py',import.meta.url)),'--fixture',forest]);
 const out=join(root,'out'),out2=join(root,'reused');
 const got=await composite(root,p,out,opts);
 assert(got.ready,JSON.stringify(got).slice(0,200));
 assert(got.rpcAtlas&&got.rpcWalls>=1&&got.rpcRoofs===1,JSON.stringify(got.buildings[0]).slice(0,800));
 assert(got.stereoSamples>3500);
 assert.match(got.rpcCredit,/synthetic facade assignment fixture.*RPC stereo/);
 const b=got.buildings[0];
 assert.equal(b.height,14);
 assert.equal(b.rpcRoofEvidence,'rpc-visible-face-reprojected');
 assert.equal(b.rpcWallEvidence,'rpc-visible-face-reprojected');
 assert(!b.roofMesh); // no estimated parapet under the matched flat roof atlas
 assert(b.rpcWalls[3].viewMask&1);
 assert.equal(b.rpcWalls[1].views,1); // the third camera alone sees the east wall
 assert.equal(b.rpcWalls[1].viewMask,4);
 assert.equal(b.rpcWalls[1].textureReference,3);
 assert.equal(b.rpcWalls[1].exposureAdjustedViews,0);
 assert((b.rpcRoof.viewMask&(1<<(b.rpcRoof.textureReference-1)))!==0);
 assert.equal(b.rpcRoof.viewMask&b.rpcRoof.exposureAdjustedViews,b.rpcRoof.exposureAdjustedViews);
 const png=await readFile(join(out,'rpc-faces.png'));assert.equal(png.toString('hex',0,8),'89504e470d0a1a0a');
 assert.equal(png.readUInt32BE(16),1024);assert.equal(png.readUInt32BE(20),1024);
 const cache=join(root,'surface-cache-v3','65536-65536.json');
 const before=await stat(cache);
 const again=await composite(root,p,out2,opts);
 assert.deepEqual({...again,timing:null},{...got,timing:null});
 assert.equal(again.timing.fitCache,true);
 assert.equal((await stat(cache)).mtimeMs,before.mtimeMs);
 assert.equal(sha(await readFile(join(out2,'rpc-faces.png'))),sha(png));
 await writeFile(cache+'.png','corrupt');
 const repair=await composite(root,p,join(root,'repaired'),opts);
 assert.deepEqual({...repair,timing:null},{...got,timing:null});
 assert.equal(repair.timing.fitCache,false);
 assert.equal(sha(await readFile(cache+'.png')),sha(png));
 const registered=async()=>({credit:'Synthetic reference photograph',surfaces:[],
  facades:[{buildingId:'model',a:[.36,.66],b:[.36,.35],base:4,top:18,
   uv:[[0,0],[1,0],[1,1],[0,1]]}]});
 const testGrid=Array(63).fill(0);
 testGrid[21]=.8;
 const attached={...b.rpcWalls[3],depthGrid:testGrid,depthMask:'000000000080',depthViews:3,
  depthEvidence:'paired-rpc-facade-disparity'};
 const basePhysical={ring:b.ring,triangles:b.triangles,height:b.height};
 const eligible={...basePhysical};decorate(eligible,{rpcWalls:[null,null,null,attached]});
 assert.deepEqual(eligible.rpcWalls[3].depthGrid,testGrid);
 const corrupted={...basePhysical};decorate(corrupted,{rpcWalls:[null,null,null,{...attached,depthGrid:[.1,...testGrid.slice(1)]}]});
 assert(corrupted.rpcWalls[3]&&!Object.hasOwn(corrupted.rpcWalls[3],'depthGrid'));
 assert.equal(corrupted.rpcWalls[3].slot,attached.slot);
 const aligned={...basePhysical};
 const roof={...b.rpcRoof,views:2,viewMask:3,textureReference:1,exposureAdjustedViews:0,textureRegistrationPx:[null,[-.5,.5]]};
 decorate(aligned,{rpcRoof:roof});
 assert.deepEqual(aligned.rpcRoof.textureRegistrationPx,[null,[-.5,.5]]);
 const inflated={...basePhysical};decorate(inflated,{rpcRoof:{...roof,views:3}});
 assert(!inflated.rpcRoof,'two mask bits must not claim three photographic views');
 for(const textureRegistrationPx of [[[-.5,.5],null],[null,[1,1]],[null,[.25,0]],[null,[0,0]]]){
  const bad={...basePhysical};
  decorate(bad,{rpcRoof:{...roof,textureRegistrationPx}});
  assert(!bad.rpcRoof);
 }
 const priority=await composite(root,p,join(root,'registered'),{...opts,loadSurvey:registered});
 assert(priority.buildings[0].facades[3]);assert(!priority.buildings[0].rpcWalls?.[3]);
 // A measured exterior surface prevents using inferred roof imagery.
 const withRoof=async()=>({credit:'Measured roof LOD',facades:[],
  surfaces:[{kind:'roof',faces:[[[.36,.35,18],[.6,.35,18],[.6,.66,18]]]}]});
 const blocked=await composite(root,p,join(root,'surveyed-roof'),{...opts,loadSurvey:withRoof});
 assert(!blocked.buildings[0].rpcRoof);
 assert(blocked.surfaces.some(s=>s.kind==='roof'));
 // An opt-out for synthetic details must not disable registered photographs.
 process.env.NIGHTRELAY_ESTIMATED_DETAIL='0';
 const strict=await composite(root,p,join(root,'strict'),opts);
 assert(strict.rpcAtlas&&strict.rpcWalls>0&&!strict.buildings[0].layoutLevels);
 assert(strict.buildings[0].rpcWalls.every(w=>!w||(!w.depthGrid&&w.relief===0)));
 process.env.NIGHTRELAY_ESTIMATED_DETAIL='1';
 await writeFile(join(forest,'view0.tif'),'tampered');
 const fallback=await composite(root,p,join(root,'tampered'),opts);
 assert(fallback.ready&&!fallback.rpcAtlas);
 assert.equal(fallback.rpcInput.state,'view-hash-mismatch');
 assert(fallback.buildings[0].roofMesh); // falls back to its former visual estimate
 const verifyNegative=(mode)=>execFileSync(python,['-B',fileURLToPath(new URL('./test-rpc-faces.py',import.meta.url)),mode,forest]);
 verifyNegative('--fixture-duplicate');
 const rejected=await composite(root,p,join(root,'neg1'),opts);
 assert(rejected.ready&&!rejected.rpcAtlas);
 assert.equal(rejected.rpcStatus,'rejected:duplicate image');
 const failureCache=await stat(cache);
 await new Promise(r=>setTimeout(r,36));
 const fallbackAgain=await composite(root,p,join(root,'neg2'),opts);
 assert.deepEqual({...fallbackAgain,timing:null},{...rejected,timing:null});
 assert.equal(fallbackAgain.timing.fitCache,true);
 assert.equal((await stat(cache)).mtimeMs,failureCache.mtimeMs);
 verifyNegative('--fixture');
 const acceptedAgain=await composite(root,p,join(root,'neg3'),opts);
 assert(acceptedAgain.rpcAtlas&&acceptedAgain.rpcStatus==='supported');
 console.log('PASS deterministic RPC rejection cached; changed registered inputs re-evaluated');

 verifyNegative('--fixture-eight');
 const eight=await composite(root,p,join(root,'eight-registered'),opts);
 assert(eight.rpcAtlas&&eight.rpcWalls>=2&&eight.rpcRoofs===1);
 assert.equal(eight.rpcInput.count,8);
 assert.equal(eight.rpcGeometryEvidence.viewCount,8);
 assert.equal(eight.rpcGeometryEvidence.usedViews,8);
 assert(eight.rpcGeometryEvidence.threePlusCells>13000);
 const photographicFaces=[eight.buildings[0].rpcRoof,...eight.buildings[0].rpcWalls.filter(Boolean)];
 assert(photographicFaces.some(face=>face.viewMask&128),'last camera survives Node atlas-binding validation');
 verifyNegative('--fixture-weak');
 const weak=await composite(root,p,join(root,'weak-four-registered'),opts);
 assert.equal(weak.rpcGeometryEvidence.usedViews,4);
 assert(weak.rpcGeometryEvidence.weakGeometryCells>12000);
 assert(weak.rpcAtlas&&weak.rpcRoofs===1);
 verifyNegative('--fixture-epochs');
 const temporal=await composite(root,p,join(root,'three-epochs'),opts);
 assert.equal(temporal.rpcInput.count,3);
 assert.equal(temporal.rpcGeometryEvidence.epochCount,3);
 assert.equal(temporal.rpcGeometryEvidence.latestEpochCells,0);
 assert(temporal.rpcGeometryEvidence.crossEpochCells>6000);
 assert.deepEqual(temporal.rpcGeometryEvidence.textureViewIds,[3]);
 assert(temporal.rpcAtlas&&temporal.rpcRoofs===1);
 assert.equal(temporal.buildings[0].rpcRoof.viewMask,1,'only latest image is used for roof paint');
 console.log('PASS three capture years reach scene geometry, latest-only color survives atlas validation');
 console.log('PASS eight registered RPC images including eighth camera texture bits; four weak-baseline images independently contribute height');


 console.log('PASS Node scene -> native RPC -> face assignment, cache restore/tamper, registered facade + roof priority and safe fallback');
}finally{
 process.env=env;
 await rm(root,{recursive:true,force:true});
}

