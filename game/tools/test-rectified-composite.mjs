import assert from 'node:assert/strict';
import {execFileSync} from 'node:child_process';
import {mkdtemp,readFile,rm,writeFile} from 'node:fs/promises';
import {tmpdir} from 'node:os';
import {join} from 'node:path';
import {fileURLToPath} from 'node:url';
import {tileCenter} from './window.mjs';
import {composite} from './world-composite.mjs';
import {decorate} from './surface-fit.mjs';

const py=process.env.NR_TEST_PYTHON??'python3';
process.env.NIGHTRELAY_GEO_PYTHON=py;
process.env.NIGHTRELAY_OFFLINE='1';process.env.NIGHTRELAY_WORLDCOVER='local';
const tmp=await mkdtemp(join(tmpdir(),'nr-partial-wall-'));
const p={x:65536,y:65536,z:17},parent={x:8192,y:8192,z:14};
const span=40075016.68557849*Math.cos(tileCenter(parent).lat*Math.PI/180)/131072;
const fixture=fileURLToPath(new URL('./test-rpc-rectification.py',import.meta.url));
const simulation=async (mode)=>{
 const world=join(tmp,mode),input=join(world,'satellite-rpc');
 execFileSync(py,['-B',fixture,'--fixture',input,mode]);
 const raw=JSON.parse(await readFile(join(input,'rows.json'),'utf8'));
 const rows=raw.map((b,i)=>({id:'map'+i,ring:b.ring.map(q=>q.map(v=>(v-4)*span)),
   observedHeight:b.height,heightProvenance:'plateau:measuredHeight'}));
 // Existing reference geometry is loaded through the ordinary Overture/PLATEAU
 // composite data path. It is not a new fake 3D mesh made for the photograph.
 const load=async(_dir,_tile)=>({source:'Independent geometry (fixture, CC0)',buildings:rows.map(q=>({...q,heightProvenance:'overture:height'})),roads:[]});
 const opts={load,photo:async()=>({ready:false}),loadNC:async()=>null,base:async()=>{},loadSurvey:async()=>null,capture:async()=>null};
 return {world,input,rows,opts};
};
try{
 const {world,rows,opts}=await simulation('dense');
 const got=await composite(world,p,join(world,'out'),opts);
 assert(got.rpcAtlas&&got.rpcWalls===16&&got.rpcRoofs===8&&got.rpcRectWalls===8,JSON.stringify(got).slice(0,2400));
 for(const b of got.buildings){
   const source=rows.find(q=>q.id===b.id),special=b.rpcWalls.find(q=>q?.rectification);
   assert(b.rpcWalls.filter(Boolean).length===2&&b.rpcRoof);
   assert(b.finishSlots[b.rpcWalls.indexOf(special)]>=0);
   assert.equal(special.relief,0);
   assert.equal(special.rectification,'calibrated-partial-v1');
   assert(special.coverage<.76&&special.coverage>=.28&&special.projectiveStretch<=7.5);
   assert.equal(b.height,source.observedHeight);
   assert(!b.visualOnly);
   const warped={ring:b.ring};
   decorate(warped,{rpcWalls:b.rpcWalls.map(x=>x?.rectification?{...x,projectiveStretch:11}:x)});
   assert(!warped.rpcWalls);
 }
 const again=await composite(world,p,join(world,'again'),opts);
 assert(again.timing.fitCache&&again.rpcRectWalls===8);
 assert.deepEqual(again.buildings,got.buildings);
 const noGround=await simulation('anchor');
 const nearby=await composite(noGround.world,p,join(noGround.world,'out'),noGround.opts);
 assert(nearby.rpcAtlas&&nearby.rpcGroundAnchorCount===3&&nearby.rpcInput.state==='single-view-roof-consensus',JSON.stringify({...nearby,buildings:nearby.buildings.map(b=>[b.id,b.height,b.rpcWalls,b.rpcRoof])}).slice(0,3000));
 const anchored=nearby.buildings.flatMap(b=>[...b.rpcWalls??[],b.rpcRoof]).filter(Boolean);
 assert(anchored.length>=3&&anchored.every(v=>v.groundMethod==='roof-consensus'&&Math.abs(v.groundEllipsoidM-4)<=.75));
 const mixed=await composite(noGround.world,p,join(noGround.world,'wrong'),{...noGround.opts,load:async(...args)=>{
   const raw=await noGround.opts.load(...args);
   return {...raw,buildings:raw.buildings.map((b,i)=>i?b:{...b,observedHeight:25})};
 }});
 assert(!mixed.rpcAtlas&&mixed.rpcInput.state==='single-view-no-ground-consensus');
 console.log('PASS native composite entry: 8 more sane rectified walls on existing source heights (warm hashes), independent local automatic anchor, wrong anchor never paints');
}finally{await rm(tmp,{recursive:true,force:true})}
