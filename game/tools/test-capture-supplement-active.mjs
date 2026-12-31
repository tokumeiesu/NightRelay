import assert from 'node:assert/strict';
import {readFile,mkdir,mkdtemp,writeFile,rm} from 'node:fs/promises';
import {resolve} from 'node:path';
import {tmpdir} from 'node:os';
import {execFileSync} from 'node:child_process';
import {fileURLToPath} from 'node:url';
import {photogrammetry,activePhotogrammetry,processPhotoQueue,validatePhotogrammetry} from './photogrammetry.mjs';
const py=resolve(process.env.NR_TEST_PYTHON??'/usr/bin/python3'),savedPy=process.env.NIGHTRELAY_GEO_PYTHON,savedOffline=process.env.NIGHTRELAY_OFFLINE;
const opts={benchmark:false};
const root=await mkdtemp(resolve(tmpdir(),'nr-supplement-runtime-')),folder=resolve(root,'composite-capture'),p={z:17,x:65536,y:65536};
const file=resolve(folder,'17-65536-65536.json'),fixture=fileURLToPath(new URL('./test-cross-epoch-photo-fixture.py',import.meta.url));
const absent=async()=>({status:'no calibrated coverage'}),olderSource='Verified supplementary original flight';
const host='approved-originals.example.org';
delete process.env.NIGHTRELAY_OFFLINE;process.env.NIGHTRELAY_GEO_PYTHON=py;
try{
 execFileSync(py,['-B',fixture,folder,'coordinates'],{timeout:15000});
 const initial=JSON.parse(await readFile(file,'utf8'));
 const base={...initial,source:'Independent reference control survey',views:[initial.views[0],{...initial.views[1],captureDate:'2026-01-02'}]};
 assert(validatePhotogrammetry(base,p));await writeFile(file,JSON.stringify(base));
 let ready=false, verifiedDuringAquisition=false,requested=0, launched=0, result;
 const {groundAnchors,anchorAuthority,...shape}=initial;
 const supplement={...shape,source:olderSource,views:[initial.views[2]]};
 assert(!validatePhotogrammetry(supplement,p,opts));
 assert(validatePhotogrammetry(supplement,p,{allowSingle:true}));
 const builtin=async(_world,_p,{readOnly,validate})=>{
  if(readOnly&&!ready)return {status:'original aerial catalog pending',pending:true};
  if(!readOnly){
   requested++;
   const baseline=await photogrammetry(root,p,{readOnly:true,builtInProvider:absent});
   verifiedDuringAquisition=Boolean(baseline.scene?.faces.length);
   ready=true;
  }
  const coordinated={...supplement,groundAnchors,anchorAuthority,views:[initial.views[2],{...initial.views[1],captureDate:initial.views[2].captureDate}]};
  assert(validate(coordinated,p));
  return {raw:Buffer.from(JSON.stringify(coordinated)),folder,status:'built-in survey ready'};
 };
 const start=await activePhotogrammetry(root,p,{builtInProvider:builtin,launch:()=>++launched});
 assert(start.pending);assert.equal(launched,1);
 assert.equal(await processPhotoQueue(root,{run:async(d,t)=>result=await photogrammetry(d,t,{builtInProvider:builtin})}),1);
 assert.equal(requested,1);assert(verifiedDuringAquisition);
 assert(result.scene?.faces.length>20,result.status);
 assert(result.scene.coverage.views>=3&&result.scene.temporal?.faces>0,JSON.stringify({coverage:result.scene.coverage,t:result.scene.temporal}));
 assert.match(result.scene.credit,/Verified supplementary original flight/);
 const before=await activePhotogrammetry(root,p,{builtInProvider:builtin,launch:()=>assert.fail('already completed')});
 assert.equal(before.scene.id,result.scene.id);
 console.log('Public addition while prior usable:',JSON.stringify({faces:result.scene.faces.length,coverage:result.scene.coverage,temporal:result.scene.temporal}));

 // A second ordinary provider can contribute a dated original without storing
 // its own survey copy; the final job inherits and verifies actual controls.
 const standalone=resolve(root,'supplier'),registered=resolve(standalone,'composite-capture');
 await mkdir(registered,{recursive:true});
 for(const v of base.views)await writeFile(resolve(registered,v.file),await readFile(resolve(folder,v.file)));
 await writeFile(resolve(registered,'17-65536-65536.json'),JSON.stringify(base));
 const url='https://'+host;
 await writeFile(resolve(registered,'providers.json'),JSON.stringify({schema:1,providers:[{
  source:supplement.source,license:supplement.license,rightsConfirmed:true,derivativesAllowed:true,noncommercial:false,
  approvedHost:host,template:url+'/{z}/{x}/{y}.json',photogrammetry:true,coverage:[[p.x,p.y,p.x,p.y]]
 }]}));
 const {file:photo,...camera}=initial.views[2];
 const remote={...supplement,sourceURL:url+'/credit',views:[{...camera,url:url+'/'+photo,approvedHost:host}]};
 const fetch=async(u)=>u.endsWith('.json')?Buffer.from(JSON.stringify(remote)):readFile(resolve(folder,photo));
 const merged=await photogrammetry(standalone,p,{fetch,builtInProvider:absent});
 assert(merged.scene?.temporal?.faces>0,JSON.stringify({status:merged.status,temporal:merged.scene?.temporal,credit:merged.scene?.credit}));
 assert.deepEqual(merged.scene.groundAnchors,groundAnchors);
 const missingControls={...base,groundAnchors:undefined,anchorAuthority:undefined};
 await writeFile(resolve(registered,'17-65536-65536.json'),JSON.stringify(missingControls));
 const unsafe=await photogrammetry(standalone,p,{fetch,builtInProvider:absent});
 assert(!unsafe.scene);assert.equal(unsafe.status,'not enough independent calibrated views');
 console.log('Anchor-less authorized supplier contribution:',JSON.stringify({faces:merged.scene.faces.length,temporal:merged.scene.temporal}));
}finally{
 if(savedPy===undefined)delete process.env.NIGHTRELAY_GEO_PYTHON;else process.env.NIGHTRELAY_GEO_PYTHON=savedPy;
 if(savedOffline===undefined)delete process.env.NIGHTRELAY_OFFLINE;else process.env.NIGHTRELAY_OFFLINE=savedOffline;
 await rm(root,{recursive:true,force:true});
}
