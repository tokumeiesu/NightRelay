import assert from 'node:assert/strict';
import {readFile,rm,mkdtemp} from 'node:fs/promises';
import {tmpdir} from 'node:os';
import {resolve} from 'node:path';
import {execFileSync} from 'node:child_process';
import {fileURLToPath} from 'node:url';
import {photogrammetry,positions,validatePhotogrammetry} from './photogrammetry.mjs';
import {composite} from './world-composite.mjs';
const root=await mkdtemp(resolve(tmpdir(),'nr-temporal-surface-')),p={z:17,x:65536,y:65536};
const py=resolve(process.env.NR_TEST_PYTHON??process.env.NIGHTRELAY_GEO_PYTHON??'/usr/bin/python3'),before=process.env.NIGHTRELAY_GEO_PYTHON;
process.env.NIGHTRELAY_GEO_PYTHON=py;
const fixture=fileURLToPath(new URL('./test-cross-epoch-photo-fixture.py',import.meta.url)),no=async()=>null;
function meshIn(faces,x1,x2,y1,y2,z1,z2){
 const span=40075016.68557849/131072;
 return faces.filter(t=>t.slice(0,3).every(a=>(a[0]-.5)*span>x1&&(a[0]-.5)*span<x2&&
   (a[1]-.5)*span>y1&&(a[1]-.5)*span<y2&&a[2]>z1&&a[2]<z2));
}
try{
 const outputs=[];
 for(const entry of ['coordinates','moved','two-only']){
    const area=resolve(root,entry),f=resolve(area,'composite-capture');
    execFileSync(py,['-B',fixture,f,entry],{timeout:20000});
    const d=JSON.parse(await readFile(resolve(f,'17-65536-65536.json'),'utf8'));
    if(entry==='two-only'){
     assert(!validatePhotogrammetry(d,p),'two cross-epoch photos alone cannot publish coordinates');
     const r=await photogrammetry(area,p);assert(!r.scene);
     continue;
    }
    assert(validatePhotogrammetry(d,p));assert(positions(d).every(x=>x.temporal&&(x.date==='2026-01-02'||x.witnessOnly===true)));
    assert(!validatePhotogrammetry({...d,source:'NASA Blue Marble shaded relief mosaic'},p));
    assert(!validatePhotogrammetry({...d,anchorAuthority:'estimated'},p));
    const r=await photogrammetry(area,p);
    assert(r.scene?.temporal?.faces>15,JSON.stringify({entry,status:r.status,stats:r.stats}));
    assert.deepEqual(r.scene.temporal.dates,['2018-08-15','2023-06-10','2026-01-02']);
    assert.equal(r.scene.temporal.views,3);
    assert.equal(r.scene.captureDate,'2026-01-02');
    const rgba=meshIn(r.scene.faces,-22,-5,-20,-6,54,56);
    const moved=meshIn(r.scene.faces,8,22,-14,0,58,60);
    assert(rgba.length>=4,'repainted roof still has corresponding coordinates');
    if(entry==='moved')assert.equal(moved.length,0,'a roof at a different 3D position cannot be merged');
    else assert(moved.length>=2,'known second roof must actually be represented');
    const result=await composite(area,p,resolve(area,'visible'),{photoFirst:true,load:no,loadNC:no,loadOutlines:no,loadWater:no,photo:no,
      base:no,loadSurvey:no,capture:no,photoMesh:()=>photogrammetry(area,p,{readOnly:true})});
    assert.equal(result.photogrammetry.temporal.faces,r.scene.temporal.faces);
    outputs.push({entry,temporal:r.scene.temporal.faces,repaintedRoof:rgba.length,secondRoof:moved.length,views:r.scene.coverage.views});
 }
 console.log(JSON.stringify(outputs));
 console.log('PASS three distinct capture years through the real worker and game handoff; match by 3D coordinates, retain newest color, reject unsupported changed position');
}finally{
 if(before===undefined)delete process.env.NIGHTRELAY_GEO_PYTHON;else process.env.NIGHTRELAY_GEO_PYTHON=before;
 await rm(root,{recursive:true,force:true});
}
