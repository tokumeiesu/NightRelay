import assert from 'node:assert/strict';
import {readFile,rm,mkdtemp,writeFile,mkdir} from 'node:fs/promises';
import {tmpdir} from 'node:os';
import {resolve} from 'node:path';
import {execFileSync} from 'node:child_process';
import {fileURLToPath,pathToFileURL} from 'node:url';
import {photogrammetry,activePhotogrammetry,processPhotoQueue,validatePhotogrammetry} from './photogrammetry.mjs';
import {composite} from './world-composite.mjs';
const root=await mkdtemp(resolve(tmpdir(),'nr-provider-fusion-')),folder=resolve(root,'composite-capture'),p={z:17,x:65536,y:65536};
const py=resolve(process.env.NR_TEST_PYTHON??'/usr/bin/python3');
const mixed=process.argv.includes('--mixed-size'),baseline=process.argv.slice(2).find(s=>s!=='--mixed-size');
const oldPy=process.env.NIGHTRELAY_GEO_PYTHON,oldOffline=process.env.NIGHTRELAY_OFFLINE;
process.env.NIGHTRELAY_GEO_PYTHON=py;delete process.env.NIGHTRELAY_OFFLINE;
const fixture=fileURLToPath(new URL('./test-cross-epoch-photo-fixture.py',import.meta.url));
const file=resolve(folder,'17-65536-65536.json'),no=async()=>null;
try{
 execFileSync(py,['-B',fixture,folder,'coordinates'],{timeout:30000});
 let fixtureD=JSON.parse(await readFile(file,'utf8'));
 if(mixed){
  // The crop and optional instrument *sampling* simulation change true
  // source pixel grids before ingestion, not the stereo geometry.
  execFileSync(py,['-B','-c',`
from pathlib import Path
from PIL import Image
from hashlib import sha256
import json,sys
p=Path(sys.argv[1]);d=json.loads(p.read_bytes())
for i,l,t,r,b,keep in ((1,35,24,34,20,1.),(2,14,45,30,35,.96)):
    v=d['views'][i]
    f=p.parent/v['file']
    with Image.open(f) as source:
        w,h=source.size
        img=source.crop((l,t,w-r,h-b))
        ew,eh=img.size
        nw,nh=round(ew*keep),round(eh*keep)
        if (nw,nh)!=(ew,eh):
            img=img.resize((nw,nh),Image.Resampling.BOX)
        img.save(p.parent/('different-'+v['file']))
    v['file']='different-'+v['file']
    v['chipSize']=[nw,nh]
    sx,sy=nw/ew,nh/eh
    v['K'][0][0]*=sx;v['K'][1][1]*=sy
    v['K'][0][2]=(v['K'][0][2]-l+.5)*sx-.5
    v['K'][1][2]=(v['K'][1][2]-t+.5)*sy-.5
    v['sha256']=sha256((p.parent/v['file']).read_bytes()).hexdigest()
p.write_text(json.dumps(d))
`,file],{timeout:12000});
  fixtureD=JSON.parse(await readFile(file,'utf8'));
 }
 const mock=new Map(),calls=[];
 const make=(host,name,v)=>{
  const base='https://'+host, reg={source:name,license:'Author permits derivative example fixture',rightsConfirmed:true,derivativesAllowed:true,noncommercial:false,
   approvedHost:host,template:base+'/{z}/{x}/{y}.json',photogrammetry:true,coverage:[[p.x,p.y,p.x,p.y]]};
  if(v){
   const {file,...camera}=v;
   mock.set(base+'/'+file,readFile(resolve(folder,file)));
   mock.set(base+'/17/65536/65536.json',Promise.resolve(Buffer.from(JSON.stringify({...fixtureD,source:name,license:reg.license,
    sourceURL:base+'/credits',imageSize:camera.chipSize??fixtureD.imageSize,views:[{...camera,approvedHost:host,url:base+'/'+file}]}))));
  }
  return reg;
 };
 const current={...fixtureD,source:'Local 2026 exposure',views:[fixtureD.views[0]]};
 assert(!validatePhotogrammetry(current,p));
 assert(validatePhotogrammetry(current,p,{allowSingle:true}));
 await writeFile(file,JSON.stringify(current));
 const regs=[make('missing.example.org','Unavailable remote flight'),
    make('survey-a.example.org','Open flight A 2023',fixtureD.views[1]),
    make('survey-b.example.org','Open flight B 2018',fixtureD.views[2])];
 const registrate=async providers=>await writeFile(resolve(folder,'providers.json'),JSON.stringify({schema:1,providers}));
 const fetch=async (url,host,cap)=>{
   calls.push([url,host,cap]); assert(new URL(url).hostname===host);
   if(!mock.has(url))throw Error('source unavailable');
   return mock.get(url);
 };
 await registrate(regs.slice(0,2));
 const single=await photogrammetry(root,p,{fetch});
 assert(!single.scene,'two independent dates with only two views must not publish a mesh');
 assert.equal(single.status,'not enough independent calibrated views');
 await registrate(regs);
 let oldScene=null;
 if(baseline){
  const before=await import(pathToFileURL(resolve(baseline)).href);
  const out=await before.photogrammetry(root,p,{fetch});
  if(mixed)assert(!out.scene,'0.3.97 is expected to miss the separate native grids');
  else assert(out.scene?.faces.length>30,'control source should have rendered in 0.3.97');
  oldScene=out.scene??null;console.log('Prior',out.status,oldScene?.faces.length??0);
 }

 // Same dispatch, layout and cache readers as the product worker, with
 // controlled descriptors and all real Python/OpenCV reconstruction.
 let launches=0;
 assert.equal((await activePhotogrammetry(root,p,{launch:()=>launches++})).pending,true);
 assert.equal(launches,1);
 const debug=process.env.NR_PROVIDER_TEST_DEBUG==='1'?{run:async args=>{
    try{
        execFileSync(py,['-B',fileURLToPath(new URL('./capture-reconstruct.py',import.meta.url)),...args],{timeout:14500});
        const a=JSON.parse(await readFile(args[3]));console.log('pair',a.stats,a.captureMesh?.triangles?.length);
    }catch(e){console.log('pair rejected:',e.stderr?.toString().split('\n').filter(Boolean).at(-1));throw e;}
 }}:{};
 assert.equal(await processPhotoQueue(root,{run:(dir,q)=>photogrammetry(dir,q,{fetch,...debug})}),1);
 const published=await composite(root,p,resolve(root,'visible'),{photoFirst:true,load:no,loadNC:no,loadOutlines:no,loadWater:no,
    photo:no,base:no,loadSurvey:no,capture:no});
 const out=published.photogrammetry;
 assert(out?.temporal?.faces>=20,JSON.stringify({status:published.photogrammetryStatus,proof:out?.temporal}));
 assert.deepEqual(out.temporal.dates,['2018-08-15','2023-06-10','2026-01-02']);
 assert.equal(out.temporal.views,3);
 assert.equal(out.captureDate,'2026-01-02');
 assert.match(out.credit,/Local 2026 exposure/);assert.match(out.credit,/Open flight A 2023/);assert.match(out.credit,/Open flight B 2018/);
 assert.doesNotMatch(out.credit,/Unavailable remote flight/);
 const span=40075016.68557849/131072;
 const expected=[[-22,-5,-20,-6,55],[8,22,-14,0,59],[-14,-4,8,17,53.5],[11,17,10,16,52.8]];
 const roofMetrics=scene=>{const roofs=[];
 for(const [x0,x1,y0,y1,truth] of expected){
  const unique=new Map();
  for(const f of scene.faces)for(const v of f.slice(0,3)){
   const x=(v[0]-.5)*span,y=(v[1]-.5)*span;
   if(x>x0+1.0&&x<x1-1.0&&y>y0+1.0&&y<y1-1.0)unique.set(v.slice(0,3).join(','),v[2]-truth);
  }
  const sample=[...unique.values()];
  if(sample.length>=3)roofs.push({m:truth,sample:sample.length,
    rmse:Math.sqrt(sample.reduce((s,e)=>s+e*e,0)/sample.length),good:sample.filter(d=>Math.abs(d)<.28).length});
 }
 return roofs;};
 const roofs=roofMetrics(out);
 const strong=roofs.filter(q=>q.rmse<.27&&q.good>=3);
 assert(strong.length>0,JSON.stringify({roofs,faces:out.faces.length,mixed}));
 console.log(JSON.stringify({mixedSize:mixed,beforeFaces:oldScene?.faces.length??0,beforeRoofTruth:oldScene?roofMetrics(oldScene):[],afterFaces:out.faces.length,
   confirmedCrossYearFaces:out.temporal.faces,roofTruth:strong,dates:out.temporal.dates}));

 // When a regional supplier declares coverage but has no usable originals,
 // the public built-in path is still consulted rather than hidden by a miss.
 const missingRoot=resolve(root,'miss');await mkdir(resolve(missingRoot,'composite-capture'),{recursive:true});
 await writeFile(resolve(missingRoot,'composite-capture','providers.json'),JSON.stringify({schema:1,providers:[regs[0]]}));
 let builtIn=0;
 const fallback=await photogrammetry(missingRoot,p,{fetch,builtInProvider:async ()=>{
  builtIn++;return {status:'fixture fallback checked'};
 }});
 assert.equal(builtIn,1);
 assert.equal(fallback.status,'fixture fallback checked');
 console.log('PASS independent provider fragments, three capture years, per-source credit and verified gameplay scene; offline provider does not hide built-in fallback');
}finally{
 if(oldPy===undefined)delete process.env.NIGHTRELAY_GEO_PYTHON;else process.env.NIGHTRELAY_GEO_PYTHON=oldPy;
 if(oldOffline===undefined)delete process.env.NIGHTRELAY_OFFLINE;else process.env.NIGHTRELAY_OFFLINE=oldOffline;
 await rm(root,{recursive:true,force:true});
}
