import assert from 'node:assert/strict';
import {mkdtemp,rm,writeFile,readFile} from 'node:fs/promises';
import {execFileSync} from 'node:child_process';
import {tmpdir} from 'node:os';
import {join} from 'node:path';
import {fileURLToPath} from 'node:url';
import {tileCenter} from './window.mjs';
// Go through the same Node scene preparation and Python image worker as the
// packaged game, including provenance, cache and actual texture artifact.
import {composite} from './world-composite.mjs';
import {sha} from './import-map.mjs';
const root=await mkdtemp(join(tmpdir(),'nr-single-camera-'));
const py=process.env.NR_TEST_PYTHON||'python3';
process.env.NIGHTRELAY_GEO_PYTHON=py;
process.env.NIGHTRELAY_WORLDCOVER='local';
process.env.NIGHTRELAY_OFFLINE='1';
const p={x:65536,y:65536,z:17};
const t={x:8192,y:8192,z:14};
const span=40075016.68557849*Math.cos(tileCenter(t).lat*Math.PI/180)/131072;
const ring=[[.36,.35],[.60,.35],[.60,.66],[.36,.66]];
// The fixture's unusually large block has no floors or numeric height.
const features=[{id:'independent-outline',ring:ring.map(q=>q.map(v=>(v-4)*span))}];
const simulate=(tag,extra={})=>composite(root,p,join(root,tag),{
 load:async()=>({source:'Independent footprint fixture CC0',buildings:features,roads:[]}),
 photo:async()=>({ready:false}),base:async()=>{},loadNC:async()=>null,
 loadSurvey:async()=>null,capture:async()=>null,loadWater:async()=>null,...extra
});
try{
 const rpc=join(root,'satellite-rpc');
 execFileSync(py,['-B',fileURLToPath(new URL('./test-rpc-single.py',import.meta.url)),'--fixture',rpc]);
 const first=await simulate('first');
 assert(first.ready&&first.rpcAtlas&&first.rpcWalls&&first.rpcRoofs&&first.stereoSamples===0,JSON.stringify(first).slice(0,1600));
 const body=first.buildings.find(b=>b.id==='independent-outline');
 assert.equal(body?.heightEvidence,'single-rpc-outline-estimate');
 assert.equal(body?.volumeEvidence,'mapped-footprint-height-prior');
 assert.equal(body?.visualOnly,true);
 assert(Math.abs(body.height-14)<1);
 assert(body.rpcWalls[3]&&!body.rpcWalls[1]&&!body.rpcWalls[2]&&body.rpcRoof&&body.rpcWalls[3].viewMask===1);
 assert.equal(body.rpcWalls[3].groundEllipsoidM,4.);
 assert(body.finishSlots[1]!==null&&body.finishSlots[2]!==null&&body.finishSlots[3]===null);
 assert(first.rpcCredit.includes('RPC single-view (ground-tied)'));
 const reused=await simulate('second');
 assert.equal(reused.timing.fitCache,true);
 assert.deepEqual(first.buildings,reused.buildings);
 assert.equal(sha(await readFile(join(root,'first','rpc-faces.png'))),sha(await readFile(join(root,'second','rpc-faces.png'))));
 const fixturePath=fileURLToPath(new URL('./test-rpc-single.py',import.meta.url));
 execFileSync(py,['-B',fixturePath,'--fixture',rpc,'ok']);
 const classified=await simulate('classified');
 assert(classified.rpcSemanticTexels>=3000&&classified.rpcWalls&&classified.rpcRoofs);
 assert.equal(classified.timing.fitCache,false);
 const classifiedAgain=await simulate('classified-warm');
 assert.equal(classifiedAgain.timing.fitCache,true);
 assert.equal(classifiedAgain.rpcSemanticTexels,classified.rpcSemanticTexels);
 execFileSync(py,['-B',fixturePath,'--fixture',rpc,'wall-veto']);
 const veto=await simulate('veto-wall');
 assert.equal(veto.rpcWalls,0);
 assert.equal(veto.rpcRoofs,1);
 assert(veto.buildings[0].finishSlots.every(Number.isInteger));
 await writeFile(join(rpc,'view0.tif'),'touched fixture');
 const failed=await simulate('corrupted');
 assert.equal(failed.rpcInput.state,'view-hash-mismatch');
 assert(!failed.rpcAtlas&&failed.buildings[0].heightEvidence===undefined);
 assert(failed.buildings[0].height<10&&failed.buildings[0].finishSlots.every(x=>x!==null));
 console.log('PASS registered one-photo no-height source -> proven relative height and original visible face atlases; hidden walls use estimates, classification veto, tamper no false texture, warm hashes');
}finally{await rm(root,{recursive:true,force:true})}
