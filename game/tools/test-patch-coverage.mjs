import assert from 'node:assert/strict';
import {mkdtemp,mkdir,readFile,rm,writeFile} from 'node:fs/promises';
import {tmpdir} from 'node:os';
import {resolve} from 'node:path';
import {composite} from './world-composite.mjs';
import {sha} from './import-map.mjs';
import {tileCenter} from './window.mjs';
const tmp=await mkdtemp(resolve(tmpdir(),'nr-patch-coverage-'));
const env=process.env;
env.NIGHTRELAY_GEO_PYTHON=env.NR_TEST_PYTHON||env.NIGHTRELAY_GEO_PYTHON||'python3';
env.NIGHTRELAY_OFFLINE='1';env.NIGHTRELAY_WORLDCOVER='0';env.NIGHTRELAY_NONCOMMERCIAL='1';
const parent={z:14,x:14100,y:6607}, patch={z:17,x:parent.x*8+4,y:parent.y*8+4};
const span=40075016.68557849*Math.cos(tileCenter(parent).lat*Math.PI/180)/2**17;
const rect=(x,y,w=.035,h=.035)=>[[x,y],[x+w,y],[x+w,y+h],[x,y+h]];
const ring=(x,y,w,h)=>rect(x,y,w,h).map(p=>p.map(v=>v*span));
const vector={source:'Test vector provenance',roads:[],buildings:[
 {id:'known',ring:ring(.15,.25),heightProvenance:'overture:height',observedHeight:17},
 {id:'unknown-vector',ring:ring(.45,.25)},
]};
const outlines={source:'Test official footprint provenance',buildings:[
 {id:'duplicate-measured',ring:ring(.15,.25)},
 {id:'duplicate-outline',ring:ring(.45,.25)},
 {id:'official-gap',ring:ring(.66,.25)}
]};
const knownPlateau={id:'measured-partial',ring:ring(.815,.22),observedHeight:12,heightProvenance:'plateau:measuredHeight'};
const staging=resolve(tmp,'plateau-v1');
await mkdir(staging);
const bytes=Buffer.from(JSON.stringify({x:parent.x,y:parent.y,rows:[knownPlateau]}));
const f=resolve(staging,'14-'+parent.x+'-'+parent.y+'.json');
await writeFile(f,bytes);await writeFile(f+'.sha256',sha(bytes));
let calls=0;
const no=async()=>null;
const central=tileCenter(parent);
const l2=[...ring(.81,.42)].map(([mx,my])=>{
 const lon=central.lon+mx/span/131072*360;
 const cy=parent.y+.5+my/span/8;
 const lat=Math.atan(Math.sinh(Math.PI*(1-2*cy/16384)))*180/Math.PI;
 return [lon,lat];
});
l2.push(l2[0]);
const distinctGba={type:'FeatureCollection',features:[{type:'Feature',id:'height-model',
 properties:{height:8},geometry:{type:'Polygon',coordinates:[l2]}}]};
const run=async(mode,custom={})=>composite(tmp,patch,resolve(tmp,mode),{
 preferred:mode,load:async()=>vector,loadNC:async()=>distinctGba,loadOutlines:async(_dir,p,opts)=>{
  assert.equal(opts.allowNetwork,false);assert.deepEqual(p,patch);++calls;return outlines;
 },photo:no,base:no,loadSurvey:no,capture:no,loadWater:no,...custom});
try{
 for(const mode of ['auto','plateau','overture','gba']){
  const output=await run(mode);
  assert(output.ready&&output.source.includes(outlines.source),mode);
  const gap=output.buildings.find(b=>b.id==='official-gap');
  assert(gap?.visualOnly&&gap.provenance==='gsi:roof-height-estimate'&&
       gap.volumeEvidence==='mapped-footprint-height-prior',mode);
  assert(output.buildings.some(b=>b.id==='unknown-vector'));
  assert(!output.buildings.some(b=>['duplicate-measured','duplicate-outline'].includes(b.id)),mode);
  if(mode==='auto'||mode==='plateau')assert(output.buildings.some(b=>b.id==='measured-partial'&&b.height===12));
  if(mode==='gba')assert(output.buildings.some(b=>b.provenance==='gba:height')&&output.source.includes('GlobalBuildingAtlas'));
  else assert(output.buildings.some(b=>b.id==='known'&&b.height===17));
 }
 assert.equal(calls,4);
 assert.equal((await run('plateau',{loadOutlines:async()=>null})).buildings.some(b=>b.id==='official-gap'),false);
 env.NIGHTRELAY_ESTIMATED_DETAIL='0';
 assert.equal((await run('overture')).buildings.some(b=>b.id==='official-gap'),false);
 assert.equal(calls,4);
 console.log('PASS all four actual worker modes fill only uncovered footprints, retain measured source and credits, reject overlapping duplications and opt-out');
}finally{await rm(tmp,{recursive:true,force:true});}
