import assert from 'node:assert/strict';
import {mkdtemp,mkdir,readFile,writeFile,rm} from 'node:fs/promises';
import {tmpdir} from 'node:os';
import {resolve} from 'node:path';
import {spawnSync} from 'node:child_process';
import {clockSearch,shadowBuildingHeights} from './shadow-height.mjs';
import {foldsFromSupportedPlanes} from './shadow-folds.mjs';
import {sha} from './import-map.mjs';
import {tileCenter} from './window.mjs';
const p={z:17,x:112808,y:52864},t={z:14,x:14101,y:6608},span=160,day='2025-04-27';
const py=process.env.NIGHTRELAY_CAPTURE_PYTHON;
assert.ok(py);
assert.equal(clockSearch('2025-04-31',tileCenter(p)),null);
const dayGrid=clockSearch(day,tileCenter(p));
const expected=dayGrid.grid.find(x=>x[0]===548);
const root=await mkdtemp(resolve(tmpdir(),'nr-timefold-'));
const local=resolve(root,'shadow-observations-v1'),image=resolve(local,'synthetic.jpg');
const marks=[{id:'A',ring:[[.26,.26]],height:8},{id:'B',ring:[[.70,.26]],height:9},{id:'C',ring:[[.26,.70]],height:10},{id:'D',ring:[[.70,.70]],height:12}]
 .map(a=>({...a,method:'surveyed-vertical-marker'}));
try{
 await mkdir(local);
 const s=spawnSync(py,['-c',`import json,math,sys
from PIL import Image,ImageDraw
r=json.loads(sys.argv[2]);a,e=map(math.radians,r['sun'])
d=(-math.sin(a),math.cos(a));i=Image.new('RGB',(800,800),(171,167,157));p=ImageDraw.Draw(i)
for f in r['marks']:
 x,y=f['ring'][0];h=f['height'];end=h/ math.tan(e) / 160
 p.line((x*800,y*800,(x+end*d[0])*800,(y+end*d[1])*800),fill=(35,34,31),width=7)
i.save(sys.argv[1],quality=99)`,image,JSON.stringify({marks,sun:expected.slice(1)})]);
 assert.equal(s.status,0,String(s.stderr));
 const file=resolve(local,'17-112808-52864');
 const frame={id:'clock-fixture',name:'synthetic.jpg',sha256:sha(await readFile(image)),singleAcquisition:true,captureDate:day,
   transform:[0,0,1],gsd:.22,kind:'aerial',registration:'single-exposure-ground-registered-v1',rightsConfirmed:true,derivativesAllowed:true,credit:'synthetic'};
 await writeFile(file+'.json',JSON.stringify([frame]));
 await writeFile(file+'-ground.json',JSON.stringify({transform:[0,0,1],meters:Array.from({length:9},()=>Array(9).fill(100))}));
 const good=await shadowBuildingHeights(root,p,t,span,[],[],'',null,marks);
 assert.equal(good.stats.clockVerified,1,JSON.stringify(good.stats));
 const clock=good.stats.clockDiagnostics[0];
 assert.ok(Math.abs(clock.minute-expected[0])<=6,JSON.stringify(clock));assert.equal(clock.heldOutPassed,1);
 const wrong=marks.map(a=>a.id==='C'?{...a,height:18}:a);
 assert.equal((await shadowBuildingHeights(root,p,t,span,[],[],'',null,wrong)).stats.clockVerified,0,'held-out altitude cannot be fitted into time');
 assert.equal((await shadowBuildingHeights(root,p,t,span,[],[],'',null,marks.slice(0,2))).stats.clockVerified,0,'need separate test marker');
 const ring=[[.2,.2],[.8,.2],[.8,.8],[.2,.8]];
 const a=[.5,.2],b=[.5,.8];
 const row={ring,heightEvidence:'cast-shadow-estimate',height:6,shadowHeight:{measurements:[{edge:3,height:6}]},roofMesh:{boundaryPartitionOnly:true,faces:[[ring[0],a,b],[ring[0],b,ring[3]],[a,ring[1],ring[2]],[a,ring[2],b]]}};
 const cloud=[];
 const z=x=>100+12*(.3-Math.abs(x-.5));
 for(let x=21;x<79;x+=4)for(let y=21;y<79;y+=4){
  const c=(x,y)=>[x/100,y/100,z(x/100),100,100,100];
  cloud.push([c(x,y),c(x+1,y),c(x,y+1)]);
 }
 const roof=foldsFromSupportedPlanes(row,{faces:cloud},30);
 assert.ok(roof,'two measured slopes should lift the split roof');assert.ok(Math.abs(roof.rise-3.6)<.04);assert.ok(Math.abs(roof.peakM-9.6)<.04);
 assert.deepEqual(roof.profiles[0].map(v=>Number(v[0].toFixed(3))),[0,.5,1]);
 assert.deepEqual(roof.faces[0][1],roof.faces[2][0],'identical shared ridge, no seam');
 const flat=cloud.map(f=>f.map(v=>[v[0],v[1],100,...v.slice(3)]));
 assert.equal(foldsFromSupportedPlanes(row,{faces:flat},30),null,'paint-only line must not ramp geometry');
 assert.equal(foldsFromSupportedPlanes(row,{faces:cloud,reviewSurfaceEvidence:{inferred:cloud.map((_,i)=>i)}},30),null);
 console.log('PASS date-only solar clock (blind holdout and invalid date), supported 2-slope roof / shared crease / eave profile, appearance-only and inferred-point rejection');
}finally{await rm(root,{recursive:true,force:true});}
