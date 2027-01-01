import assert from 'node:assert/strict';
import {fileURLToPath} from 'node:url';
import {execFileSync} from 'node:child_process';
import {mkdtemp,rm} from 'node:fs/promises';
import {join} from 'node:path';
import {tmpdir} from 'node:os';
import {composite} from './world-composite.mjs';
import {tileCenter} from './window.mjs';

const root=await mkdtemp(join(tmpdir(),'nr-actual-rpc-street-'));
const p={z:17,x:65536,y:65536},parent={z:14,x:8192,y:8192};
const span=40075016.68557849*Math.cos(tileCenter(parent).lat*Math.PI/180)/2**parent.z;
const row={id:'known building',observedHeight:14,heightProvenance:'overture:height',
 ring:[[.495,.35],[.68,.35],[.68,.66],[.495,.66]].map(v=>v.map(q=>(q/8-.5)*span))};
const data={buildings:[row],roads:[],source:'known footprint / CC0'};
const opts={load:async()=>data,photo:async()=>({ready:false}),base:async()=>{},loadSurvey:async()=>null,capture:async()=>null};
const python=process.env.NR_TEST_PYTHON??'python',saved={...process.env};
process.env.NIGHTRELAY_GEO_PYTHON=python;
process.env.NIGHTRELAY_WORLDCOVER='local';
process.env.NIGHTRELAY_ESTIMATED_DETAIL='1';
try{
 execFileSync(python,['-B',fileURLToPath(new URL('./test-rpc-street-objects.py',import.meta.url)),'--fixture',join(root,'satellite-rpc')]);
 const got=await composite(root,p,join(root,'generated'),opts);
 assert(got.ready&&got.street?.length===1,JSON.stringify(got).slice(0,200));
 assert.match(got.rpcCredit,/RPC stereo/);
 assert.equal(got.street[0].evidence,'rpc-raised-silhouette');
 assert.match(got.street[0].top,/^[01]+$/);
 assert.deepEqual((await composite(root,p,join(root,'reused'),opts)).street,got.street);
 const moved=await composite(root,p,join(root,'roads'),{...opts,load:async()=>({...data,
   roads:[{a:[(.30/8-.5)*span,(.44/8-.5)*span],b:[(.45/8-.5)*span,(.44/8-.5)*span],width:10}]})});
 assert(!moved.street?.length);
 process.env.NIGHTRELAY_ESTIMATED_DETAIL='0';
 assert(!(await composite(root,p,join(root,'strict'),opts)).street?.length);
 console.log('PASS Node runtime -> calibrated images -> raised silhouettes, cache/road/strict mode');
}finally{process.env=saved;await rm(root,{recursive:true,force:true})}
