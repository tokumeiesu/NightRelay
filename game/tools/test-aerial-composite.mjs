import assert from 'node:assert/strict';
import {execFileSync} from 'node:child_process';
import {readFile,mkdtemp,mkdir,copyFile,rm} from 'node:fs/promises';
import {tmpdir} from 'node:os';
import {join} from 'node:path';
import {fileURLToPath} from 'node:url';
import {composite} from './world-composite.mjs';
import {tileCenter} from './window.mjs';
import {palette} from './surface-fit.mjs';
const root=await mkdtemp(join(tmpdir(),'nr-aerial-composite-'));
const t={z:14,x:14551,y:6449},p={z:17,x:t.x*8+4,y:t.y*8+4};
const span=40075016.68557849*Math.cos(tileCenter(t).lat*Math.PI/180)/2**17;
const py=process.env.NR_TEST_PYTHON||process.env.NIGHTRELAY_GEO_PYTHON||'python3';
process.env.NIGHTRELAY_GEO_PYTHON=py;process.env.NIGHTRELAY_WORLDCOVER='local';process.env.NIGHTRELAY_OFFLINE='1';
const fromUV=q=>q.map(x=>x*span);
const toGeo=([u,v])=>[(p.x+u)*360/131072-180,Math.atan(Math.sinh(Math.PI*(1-2*(p.y+v)/131072)))*180/Math.PI];
const fixtures=join(root,'fixture');
const python=fileURLToPath(new URL('./test-aerial-roofs.py',import.meta.url));
try{
 execFileSync(py,['-B',python,fixtures],{stdio:'inherit'});
 const data=JSON.parse(await readFile(join(fixtures,'fixture.json'),'utf8'));
 const roads=data.roads.map(([a,b,width])=>({a:fromUV(a),b:fromUV(b),width}));
 const rows=[{id:'mapped',ring:data.footprints[0].map(fromUV)},
   {id:'observed',ring:data.masks[1].map(fromUV),observedHeight:17,heightProvenance:'overture:height',facadeColor:'#efeeed'}];
 const water={schema:1,tile:t,polygons:data.water.map(row=>({rings:row.map(r=>r.map(toGeo))}))};
 const localPhotos=async(dir,p,out)=>{
   await mkdir(out,{recursive:true});
   await Promise.all([0,1,2,3].map(i=>copyFile(join(fixtures,i+'.jpg'),join(out,i+'.jpg'))));
   return {ready:true,attribution:'Optical fixture only'};
 };
 const run=(out,patch={})=>composite(root,p,join(root,out),{
   load:async()=>({source:'Vector fixture only',roads,buildings:rows}),
   loadNC:async()=>null,photo:localPhotos,base:async()=>{},capture:async()=>null,loadSurvey:async()=>null,
   loadWater:async()=>water,...patch
 });
 const a=await run('first');
 assert(a.ready&&a.image.grid===2);
 const expected=a.buildings.filter(b=>b.provenance==='aerial:roof-estimate');
 assert.equal(expected.length,2,JSON.stringify(a.buildings.map(b=>[b.id,b.provenance,b.center])));
 assert(expected.every(b=>b.visualOnly===true&&b.roofColor&&b.volumeEvidence==='optical-roof-candidate'&&b.facades===undefined));
 const mapped=a.buildings.find(b=>b.id==='mapped');
 assert(mapped?.provenance==='overture:roof-height-estimate'&&mapped.visualOnly&&mapped.layoutLevels>0);
 const measured=a.buildings.find(b=>b.id==='observed');assert.equal(measured.height,17);
 assert.equal(measured.facadeColor,'#efeeed');
 assert(a.source.includes('visual only'));assert(a.timing.analysisMs>=0);
 const b=await run('revisit');
 assert.deepEqual(a.buildings,b.buildings);
 const no=await run('no-image',{photo:async()=>({ready:false})});
 assert.equal(no.buildings.length,2);
 assert.equal(no.buildings.find(b=>b.id==='mapped').volumeEvidence,'mapped-footprint-height-prior');
 assert(no.finishAtlas);
 const bare=await run('photo-only',{load:async()=>null});
 assert(bare.ready&&bare.image.grid===2&&bare.finishAtlas);
 assert(bare.source.includes('Optical fixture only'));
 assert(bare.buildings.length>=2&&bare.buildings.every(b=>
   b.provenance==='aerial:roof-estimate'&&b.visualOnly&&b.layoutLevels>0&&b.finishSlots?.length===b.ring.length&&
   b.volumeEvidence==='optical-roof-candidate'&&!b.rpcWalls&&!b.facades));
 assert(bare.buildings.every(b=>b.center[1]<.36)); // no false parking stripes/road/water
 process.env.NIGHTRELAY_ESTIMATED_DETAIL='0';const conservative=await run('opt-out');
 assert.equal(conservative.buildings.length,1);
 assert.equal(palette('#f5f5f5'),'#a6a6a6');
 console.log('PASS actual raster decode to display payload: measured source intact, 3 visual estimates, independent photo-only coverage, conservative mapped/no-image fallback, provenance, opt-out and stable warm payload');
}finally{await rm(root,{recursive:true,force:true});}
