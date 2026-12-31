import assert from 'node:assert/strict';
import {mkdtemp,readFile,writeFile,mkdir,rm,copyFile,stat} from 'node:fs/promises';
import {execFileSync} from 'node:child_process';
import {tmpdir} from 'node:os';
import {join} from 'node:path';
import {composite} from './world-composite.mjs';
import {tileCenter,jpegSize} from './window.mjs';
import {exclusionMasks} from './surface-fit.mjs';
import {sha} from './import-map.mjs';

const python=process.env.NR_TEST_PYTHON??process.env.NIGHTRELAY_GEO_PYTHON??'python';
const saved={...process.env};
process.env.NIGHTRELAY_GEO_PYTHON=python;
process.env.NIGHTRELAY_WORLDCOVER='local';
process.env.NIGHTRELAY_ESTIMATED_DETAIL='1';
const p={z:17,x:65540,y:65540},t={z:14,x:8192,y:8192};
const span=40075016.68557849*Math.cos(tileCenter(t).lat*Math.PI/180)/131072;
const ring=[[.2,.2],[.4,.2],[.4,.4],[.2,.4]].map(([x,y])=>[x*span,y*span]);
const data={source:'Test buildings',buildings:[{id:'one',observedHeight:12,heightProvenance:'overture:height',ring}],
 roads:[{a:[0,.68*span],b:[span,.68*span],width:18},{a:[0,26],b:[span,26],bridge:true}]};
const m=exclusionMasks(data,p,span,[]);
assert.equal(m.roads.length,1);
assert(Math.abs(m.roads[0][1][1]-.68)<1e-5);
assert(!m.maskOverflow);
assert(exclusionMasks({...data,buildings:Array(1801).fill(data.buildings[0])},p,span,[]).maskOverflow);
const root=await mkdtemp(join(tmpdir(),'nr-detail-'));
try{
 execFileSync(python,['-B','-c',[
  'import sys,rasterio,numpy as np,warnings',
  'warnings.filterwarnings("ignore")',
  'rng=np.random.default_rng(4)',
  'a=np.full((3,256,256),85,dtype=np.uint8)',
  'y,x=np.mgrid[0:256,0:256]',
  'mask=((x%49-24)**2+(y%39-20)**2)<14**2',
  'a[:,mask]=np.array([37,108,51])[:,None]+rng.integers(-28,30,(1,mask.sum()))',
  'with rasterio.open(sys.argv[1],"w",driver="JPEG",count=3,dtype="uint8",height=256,width=256,quality=99) as f:f.write(a)'
 ].join('\n'),join(root,'tile.jpg')]);
 async function build(name){
  const out=join(root,name);
  return composite(root,p,out,{
   preferred:'overture',load:async()=>data,loadSurvey:async()=>null,capture:async()=>null,
   photo:async(_,__,path)=>{for(let i=0;i<4;i++)await copyFile(join(root,'tile.jpg'),join(path,i+'.jpg'));
    return {ready:true,attribution:'Synthetic image'};},
   base:async()=>{throw Error('unexpected parent')}
  });
 }
 const first=await build('first');
 assert.equal(first.buildings.length,1);
 assert.deepEqual(first.buildings[0].finishSlots,[0,1,2,3]);
 assert(first.finishAtlas&&first.canopy.length&&first.canopy.length<=192);
 for(const [u,v] of first.canopy){
  assert(!(u>=.2&&u<=.4&&v>=.2&&v<=.4));
  assert(Math.abs(v-.68)*span>=9);
 }
 const img=await readFile(join(root,'first','finish.jpg'));
 assert.equal(jpegSize(img).w,1024);
 const cache=join(root,'surface-cache-v3',p.x+'-'+p.y+'.json');
 const when=(await stat(cache)).mtimeMs;
 const again=await build('again');
 assert.deepEqual({...again,timing:null},{...first,timing:null});
 assert.equal(again.timing.fitCache,true);
 assert.equal((await stat(cache)).mtimeMs,when);
 assert.equal(sha(img),sha(await readFile(join(root,'again','finish.jpg'))));
 await writeFile(cache+'.jpg','bad atlas');
 const repaired=await build('repaired');
 assert.deepEqual({...repaired,timing:null},{...first,timing:null});
 assert.equal(repaired.timing.fitCache,false);
 assert.equal(sha(img),sha(await readFile(cache+'.jpg')));
 process.env.NIGHTRELAY_ESTIMATED_DETAIL='0';
 const strict=await build('strict');
 assert(!strict.finishAtlas&&!strict.canopy&&!strict.buildings[0].finishSlots&&!strict.buildings[0].layoutLevels);
 await assert.rejects(stat(join(root,'strict','finish.jpg')));
 process.env.NIGHTRELAY_ESTIMATED_DETAIL='1';
 delete process.env.NIGHTRELAY_GEO_PYTHON;
 const fallback=await build('no-python');
 assert(fallback.ready&&!fallback.finishAtlas&&fallback.buildings.length===1);
 console.log('PASS composite -> Python -> JPEG -> cache hit, atlas repair, masks, strict mode, no Python');
}finally{
 for(const k of Object.keys(process.env))if(!(k in saved))delete process.env[k];
 Object.assign(process.env,saved);
 await rm(root,{recursive:true,force:true});
}
