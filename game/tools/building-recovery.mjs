// Conservative, visual-only completion of surveyed/mapped building footprints.
import {lstat,readFile,readdir,writeFile,mkdir,unlink} from 'node:fs/promises';
import {resolve} from 'node:path';
import {fileURLToPath} from 'node:url';
import {execFile} from 'node:child_process';
import {promisify} from 'node:util';
import {sha,atomic} from './import-map.mjs';
import {tileCenter,triangulate} from './window.mjs';
import {reconstructRoof} from './composite-roof.mjs';
import {facadeBindings} from './composite-survey.mjs';
import {waterMasks} from './aerial-roofs.mjs';
import {ROOF_ONLY,ROOF_PARTIAL} from './recovery-photo.mjs';
const decode=promisify(execFile),worker=fileURLToPath(new URL('./building-recovery.py',import.meta.url));
const CAP=384;
const finite=Number.isFinite,point=q=>Array.isArray(q)&&q.length===2&&q.every(finite);
const ringOK=q=>Array.isArray(q)&&q.length>=3&&q.length<=32&&q.every(point);
const center=r=>r.reduce((a,b)=>[a[0]+b[0]/r.length,a[1]+b[1]/r.length],[0,0]);
const box=r=>[0,1].flatMap(k=>[Math.min(...r.map(q=>q[k])),Math.max(...r.map(q=>q[k]))]);
const area=r=>Math.abs(r.reduce((s,q,i)=>{const n=r[(i+1)%r.length];return s+q[0]*n[1]-q[1]*n[0];},0))*.5;
const estimated = new Set(['photo-footprint-estimate','mapped-floor-estimate','mapped-height-attribute','relative-lidar-envelope']);
const hex=x=>typeof x==='string'&&/^#[a-f0-9]{6}$/.test(x);
function inside([x,y],p){
 let ok=false;for(let i=0,j=p.length-1;i<p.length;j=i++){
  const a=p[i],b=p[j]; if((a[1]>y)!==(b[1]>y)&&x<(b[0]-a[0])*(y-a[1])/(b[1]-a[1])+a[0])ok=!ok;
 }return ok;
}
function equivalent(a,b){
 const l=Math.max(a.box[0],b.box[0]),r=Math.min(a.box[1],b.box[1]);
 const t=Math.max(a.box[2],b.box[2]),s=Math.min(a.box[3],b.box[3]);
 if(r<=l||s<=t||(r-l)*(s-t)<.32*Math.min(a.area,b.area))return false;
 // Compare actual polygon overlap, not bounding boxes of adjacent L-shapes.
 let hit=0,total=0;const q=a.area<b.area?a:b,o=q===a?b:a;
 for(let i=0;i<7;i++)for(let j=0;j<7;j++){
  const v=[q.box[0]+(i+.5)*(q.box[1]-q.box[0])/7,q.box[2]+(j+.5)*(q.box[3]-q.box[2])/7];
  if(inside(v,q.ring)){total++;if(inside(v,o.ring))hit++;}
 }
 return total>=4&&hit/total>.52;
}
function projectRows(rows,p,span,mappedProperties){
 const seen=new Set(),result=[];
 const xy=q=>[q[0]/span+4-p.x%8,q[1]/span+4-p.y%8];
 for(const r of (rows??[]).slice(0,10000)){
  if(!ringOK(r?.ring)||r.minHeight>0||r.minFloor>0||/ruin|construction|demolished|underground|roof.only/i.test(r.use??''))continue;
  const t=triangulate(r.ring); if(!t)continue;
  const ring=t.ring.map(xy),middle=center(ring);
  if(middle.some(v=>v<0||v>=1)||ring.some(q=>q.some(v=>v<-.18||v>1.18)))continue;
  const a=area(ring);if(a*span*span<5||a*span*span>9000)continue;
  const key=ring.map(q=>q.map(v=>Math.round(v*10000)).join(',')).sort().join('/');
  if(seen.has(key))continue;seen.add(key);
  const mapped=['plateau:measuredHeight','overture:height','gba:height'].includes(r.heightProvenance)&&
    finite(r.observedHeight)&&r.observedHeight>=2.2&&r.observedHeight<=95?r.observedHeight:null;
  const floors=Number.isInteger(r.floors)&&r.floors>=1&&r.floors<=22?r.floors:null;
  const rank=(mapped?(r.heightProvenance==='plateau:measuredHeight'?9:r.heightProvenance==='overture:height'?8:7):0)+ +(r.footprintSource==='gsi:BldA')*2+ +Boolean(floors);
  // Keep the source object off the raster worker input and out of its cache key.
  mappedProperties?.set(ring,r);
  result.push({id:typeof r.id==='string'?r.id.slice(0,160):undefined,ring,triangles:t.triangles,center:middle,
    area:a,box:box(ring),rank,mapped,floors});
 }
 // Collapse duplicates between official outlines and building labels before
 // choosing near coverage. Doors and adjacent distinct outlines do not overlap.
 const winners=[];
 for(const row of result.sort((a,b)=>b.rank-a.rank)){
  if(winners.some(q=>equivalent(q,row)))continue;winners.push(row);
  if(winners.length>=CAP)break;
 }
 return winners;
}
function laserInput(scene){
 if(!scene||!Array.isArray(scene.faces)||!Array.isArray(scene.groundAnchors)||scene.groundAnchors.length<4)return null;
 const kind=['aist-prefecture-lidar-surface-v1','nagasaki-official-las-surface-v1'].includes(scene.method)?'surveyed':
   scene.method==='calibrated-multiview'?'calibrated':null;
 if(!kind)return null;
 const anchors=scene.groundAnchors.slice(0,12).filter(a=>Array.isArray(a)&&a.length===3&&a.every(finite)&&Math.abs(a[0])<=2&&Math.abs(a[1])<=2&&Math.abs(a[2])<=10000);
 if(anchors.length<4)return null;
 const hasOriginalColour=kind==='calibrated'?
  scene.appearance?.method==='depth-aligned-original-rgb-v1'&&scene.appearance?.faces===scene.faces.length:
  scene.evidence?.color==='provider RGB'||scene.evidence?.color==='orthophoto roof color only';
 const faces=[];
 for(const [i,t] of scene.faces.slice(0,3072).entries()){
  if(!Array.isArray(t)||t.length<3||t.slice(0,3).some(q=>!Array.isArray(q)||q.length<3))continue;
  const v=t.slice(0,3).map(q=>q.slice(0,3));
  if(v.length!==3||v.some(q=>q.length!==3||!q.every(finite)))continue;
  const layer=kind==='surveyed'?(i<(scene.evidence?.roofFaces??0)?1:2):0;
  const c=t.slice(0,3).map(q=>q.slice(3,6));
  const useRGB=hasOriginalColour&&!(scene.evidence?.color==='orthophoto roof color only'&&layer===2)&&
    c.every(q=>q.length===3&&q.every(n=>Number.isInteger(n)&&n>=0&&n<=255));
  faces.push([layer,useRGB?v.map((q,j)=>[...q,...c[j]]):v]);
 }
 return faces.length?{kind,faces,anchors}:null;
}
const trim=async (folder,keep)=>{
 const names=(await readdir(folder)).filter(n=>/^17-\d{1,6}-\d{1,6}\.json$/.test(n));
 if(names.length<=96)return;
 const files=await Promise.all(names.map(async n=>{try{const f=resolve(folder,n),s=await lstat(f);return s.isFile()&&!s.isSymbolicLink()?{f,t:s.mtimeMs}:null;}catch{return null;}}));
 for(const f of files.filter(q=>q&&q.f!==keep).sort((a,b)=>b.t-a.t).slice(88))await unlink(f.f).catch(()=>{});
};
export function recoveryRuntimes(env=process.env){
 return [...new Set([env.NIGHTRELAY_ROOF_PYTHON,env.NIGHTRELAY_GEO_PYTHON,env.NIGHTRELAY_CAPTURE_PYTHON]
  .filter(p=>typeof p==='string'&&p.trim()))].slice(0,2);
}
function rasterFailure(e){
 if(e?.killed||e?.signal||e?.code==='ETIMEDOUT')return ['rasterAnalysisTimedOut','worker-timeout'];
 if(e?.code==='ENOENT'||/ModuleNotFoundError|ImportError|DLL load failed|cannot import name/i.test(String(e?.stderr??'')))
  return ['rasterRuntimeUnavailable','runtime-dependency'];
 return ['rasterAnalysisFailed','worker-error'];
}
function validAnswer(d,n){return d&&Array.isArray(d.rows)&&d.rows.length<=n&&d.unresolvedReasons&&typeof d.unresolvedReasons==='object';}
const intersectsBox=(a,b)=>a[0]<b[1]&&a[1]>b[0]&&a[2]<b[3]&&a[3]>b[2];
export async function recoverBuildings(dir,p,out,{rows=[],existing=[],roads=[],image={},scene=null,observed=null,loadWater,mappedProperties}={}){
 const span=40075016.68557849*Math.cos(tileCenter(p).lat*Math.PI/180)/131072;
 const parent={z:14,x:p.x>>3,y:p.y>>3},pending=projectRows(rows,p,span,mappedProperties);
 const zero={eligible:pending.length,observed:0,recovered:0,unresolved:pending.length,completedWalls:0,estimatedRoofs:0,
   unresolvedReasons:{inputUnavailable:pending.length}};
 if(!pending.length)return {rows:[],stats:zero};
 const bounds=existing.filter(b=>ringOK(b.ring)).map(b=>({ring:b.ring,area:area(b.ring),box:box(b.ring),has:b.facades?.some(Boolean)||b.rpcWalls?.some(Boolean)||b.rpcRoof}));
 // Map road coordinates to this patch; intersections are checked by
 // real width. Only add concise geometry that crosses a local search halo.
 const local=q=>[q[0]/span+4-p.x%8,q[1]/span+4-p.y%8];
 const ways=[];for(const r of roads.slice(0,4800)){
  const a=r.a??r[0],b=r.b??r[1],w=r.width??r[2]??6;
  if(!point(a)||!point(b)||!finite(w)||w<=0||w>80||r.bridge||r.tunnel||r.level<0)continue;
  const u=local(a),v=local(b);
  if(u.some((c,i)=>Math.max(c,v[i])<-.05||Math.min(c,v[i])>1.05))continue;
  ways.push([u,v,w]);if(ways.length>=128)break;
 }
 const water=await waterMasks(dir,p,parent,loadWater);
 const model=laserInput(scene);
 const full=image.grid===2&&typeof image.photoId==='string'&&/^[a-f0-9]{64}$/.test(image.photoId);
 const digest=x=>typeof x==='string'&&/^[a-f0-9]{64}$/.test(x);
 const roofOnly=!full&&image.roofOnlyProvenance===ROOF_ONLY&&digest(image.roofOnlySha256);
 const parts=!full&&image.roofOnlyProvenance===ROOF_PARTIAL&&Array.isArray(image.roofOnlyParts)&&
  image.roofOnlyParts.length>=1&&image.roofOnlyParts.length<=4&&image.roofOnlyParts.every((q,i,a)=>
   Number.isInteger(q?.index)&&q.index>=0&&q.index<4&&digest(q.sha256)&&a.findIndex(v=>v?.index===q.index)===i)?
    image.roofOnlyParts.map(q=>({index:q.index,sha256:q.sha256})):null;
 const alternate=parts&&digest(image.roofOnlySha256)?image.roofOnlySha256:null;
 const photo=full?'z18':roofOnly?'z17':parts?'partial-z18':null;
 const evidence=full?'canonical-z18':roofOnly?ROOF_ONLY:alternate?'z17-and-partial-z18':parts?ROOF_PARTIAL:model?'metric-local-surface':'no-building-image';
 const empty=(reason,workerStatus)=>({rows:[],stats:{...zero,imageEvidence:evidence,...(workerStatus?{workerStatus}:{}),unresolvedReasons:{[reason]:pending.length}}});
 if(water.maskOverflow)return empty('exclusionBudget');
 // A valid mapped footprint can still be rendered as a visual-only estimate.
 const uncertain=Array.isArray(water.uncertainWater)?water.uncertainWater.filter(b=>Array.isArray(b)&&b.length===4&&b.every(finite)):[];
 const skip=pending.map(b=>bounds.some(x=>x.has&&equivalent(b,x)));
 const blocked=uncertain.length?pending.map((b,i)=>!skip[i]&&uncertain.some(x=>intersectsBox(b.box,x))):null;
 const input=JSON.stringify({span,patch:p,photo,photoId:full?image.photoId:roofOnly?image.roofOnlySha256:null,parts,alternate,ways,water:water.water??[],known:pending,
   skip,blocked,model,worldOpenRoof:image.roofSourceRole==='open-orthophoto-observed-roof-only'&&parts!==null});
 const folder=resolve(dir,'building-recovery-v1'),cache=resolve(folder,'17-'+p.x+'-'+p.y+'.json');
 const logic=(await Promise.all([worker,...['aerial-roofs.mjs','aerial_roofs.py','ortho_roof_registration.py','scene_features.py'].map(f=>fileURLToPath(new URL(f,import.meta.url)))].map(async f=>sha(await readFile(f))))).join(':');
 const tag=sha(Buffer.from(input+logic));
 let answer,workerStatus='cached';
 try{
  const s=await lstat(cache);
  if(!s.isFile()||s.isSymbolicLink()||s.size>480000)throw Error('geometry cache size');
  const d=JSON.parse(await readFile(cache,'utf8'));
  if(d.tag===tag&&d.hash===sha(Buffer.from(JSON.stringify(d.answer)))&&validAnswer(d.answer,pending.length))answer=d.answer;
 }catch{}
 if(!answer){
  const runtimes=recoveryRuntimes();
  if(!runtimes.length)return empty('rasterRuntimeUnavailable','no-runtime');
  const path=resolve(out,'building-recovery-input.json');
  let failure=['rasterAnalysisFailed','worker-error'];
  try{
   await mkdir(out,{recursive:true});
   await writeFile(path,input);
   for(const [i,python] of runtimes.entries()){
    try{
     const {stdout}=await decode(python,['-B',worker,path],{timeout:16000,maxBuffer:480000,windowsHide:true,
      env:{...process.env,OPENBLAS_NUM_THREADS:'1',OMP_NUM_THREADS:'1',PYTHONDONTWRITEBYTECODE:'1',PYTHONIOENCODING:'utf-8'}});
     let candidate;try{candidate=JSON.parse(stdout);}catch{}
     if(!validAnswer(candidate,pending.length)){failure=['invalidRasterResult','invalid-result'];continue;}
     answer=candidate;workerStatus=i===0?'primary':'alternate';break;
    }catch(e){failure=rasterFailure(e);}
   }
  }catch(e){failure=rasterFailure(e);}
  finally{await unlink(path).catch(()=>{});}
  if(!answer)return empty(...failure);
  // A cache directory can be locked, read-only or full on Windows. A fully
  // validated worker result is still good enough to publish this frame.
  try{
   await mkdir(folder,{recursive:true});
   await atomic(cache,JSON.stringify({tag,hash:sha(Buffer.from(JSON.stringify(answer))),answer}));
   if((p.x+3*p.y)%13===0)await trim(folder,cache);
  }catch{}
 }
 const accepted=[],seen=new Set();let obs=0,completedWalls=0,estimatedRoofs=0,multipleRoofSamples=0;
 const rich=new Set();let globalRidgeInferences=0,missingGlobalRoofShape=0,noGroundedHeight=0,measuredRidgeCandidates=0,measuredRidgeFits=0;
 for(const q of answer.rows){
  if(!Number.isInteger(q?.index)||q.index<0||q.index>=pending.length||seen.has(q.index))continue;
  seen.add(q.index);const b=pending[q.index];
  if(q.observed===true){obs++;rich.add(q.index);if(q.ridge)measuredRidgeCandidates++;}
  if(!estimated.has(q.heightEvidence)||!finite(q.height)||q.height<2.15||q.height>95||!hex(q.tone)||!hex(q.wall)||
    typeof q.roofImageEvidence!=='boolean'||!(q.roofImageEvidence&&photo||q.heightEvidence==='relative-lidar-envelope'))continue;
  if(q.observed===true&&q.heightEvidence!=='relative-lidar-envelope')continue;
  const e=Array.isArray(q.observedWallEdges)?q.observedWallEdges.filter((x,i,a)=>Number.isInteger(x)&&x>=0&&x<b.ring.length&&a.indexOf(x)===i):[];
  const measuredRidge=q.observed===true&&q.roofImageEvidence&&full&&q.ridgeMeasured?.method==='measured-shape-photo-ridge-v1'&&
    Number.isInteger(q.ridgeMeasured.samples)&&q.ridgeMeasured.samples>=9&&q.ridgeMeasured.samples<=160&&
    finite(q.ridgeMeasured.residualM)&&q.ridgeMeasured.residualM>=0&&q.ridgeMeasured.residualM<=1.35&&
    finite(q.ridgeMeasured.peakM)&&Math.abs(q.ridgeMeasured.peakM-q.height)<=2&&
    finite(q.ridgeMeasured.rise)&&q.ridgeMeasured.rise>=.38&&q.ridgeMeasured.rise<=4&&q.ridgeMeasured.rise<q.height-1.5;
  const rise=q.observed?(measuredRidge?q.ridgeMeasured.rise:null):q.ridge?.rise;
  let roofMesh=q.ridge&&finite(rise)?reconstructRoof(b.ring,b.triangles,q.ridge.kind,rise,measuredRidge?q.ridgeMeasured.peakM:q.height,q.ridge.direction,undefined,q.ridge.ridgeFraction):undefined;
  const plane=q.surveyPlane, hs=plane?.heights;
  let surveyPlane=false;
  if(!roofMesh&&model?.kind==='surveyed'&&q.observed&&Array.isArray(hs)&&hs.length===b.ring.length&&
     hs.every(h=>finite(h)&&h>=1.75&&h<=98)&&plane.method==='locally-surveyed-roof-plane-v1'&&
     Number.isInteger(plane.samples)&&plane.samples>=10&&plane.samples<=360&&finite(plane.residualM)&&plane.residualM>=0&&plane.residualM<=.35&&
     finite(plane.coverage)&&plane.coverage>=.45&&plane.coverage<=1.1){
    const base=Math.min(...hs),peak=Math.max(...hs),dh=peak-base;
    if(dh>=.24&&dh<=5&&Math.abs(peak-q.height)<2.75){
      const z=hs.map(h=>h-base);
      const faces=[];
      for(let i=0;i<b.triangles.length;i+=3)faces.push(b.triangles.slice(i,i+3).map(k=>[...b.ring[k],z[k]]));
      roofMesh={rise:dh,faces,profiles:z.map((h,i)=>[[0,h],[1,z[(i+1)%z.length]]])};
      surveyPlane={method:plane.method,peakM:peak,rise:dh,samples:plane.samples,residualM:plane.residualM,coverage:plane.coverage};
    }
  }
  const bindings=observed?.facades?.length?facadeBindings(b,observed.facades):[];
  if(q.observed===true&&e.length>=b.ring.length&&!q.roofImageEvidence)continue;
  const facadeColor=q.wall,roofColor=q.tone;
  const body={ring:b.ring,triangles:b.triangles,center:b.center,height:q.height,provenance:'nightrelay:building-recovery',visualOnly:true,
    recoveredBuilding:true,volumeEvidence:q.heightEvidence==='relative-lidar-envelope'?'mapped-footprint-relative-lidar':'mapped-footprint-optical-roof',
    heightEvidence:q.heightEvidence,roofEvidence:q.observed?(model?.kind==='calibrated'?'calibrated-roof-fit':'lidar-fit'):roofMesh?'orthophoto-roof-ridge':'orthophoto-roof-color',
    roofImageEvidence:q.roofImageEvidence,roofTextureEligible:full&&q.roofTextureEligible===true,
    ...(alternate&&q.roofSamples===2?{roofColorSampleCount:2}:{}),observedRoofOnSite:q.observed===true,observedWallEdges:e,roofColor,facadeColor,
    ...(bindings.some(Boolean)?{facades:bindings}:{}),...(roofMesh?{roofMesh}:{})};
  if(surveyPlane)body.surveyPlane=surveyPlane;
  if(model?.kind==='surveyed'&&q.observed&&Array.isArray(q.surveyWallColours)&&q.surveyWallColours.length===b.ring.length)
   body.surveyWallColours=q.surveyWallColours.map(v=>hex(v)?v:null);
  if(roofMesh&&measuredRidge){body.ridgeMeasured=q.ridgeMeasured;measuredRidgeFits++;}
  if(q.roofImageEvidence&&q.perimeter?.orthoRoofEvidence==='orthophoto-roof-perimeter-v1'&&
     point(q.perimeter.orthoRoofOffset)&&q.perimeter.orthoRoofOffset.every(v=>Math.abs(v)<=.026)&&
     finite(q.perimeter.orthoRoofShiftM)&&q.perimeter.orthoRoofShiftM>=.70&&q.perimeter.orthoRoofShiftM<=4.02&&
     Number.isInteger(q.perimeter.orthoRoofEdgeCount)&&q.perimeter.orthoRoofEdgeCount>=4&&q.perimeter.orthoRoofEdgeCount<=12)
   Object.assign(body,q.perimeter);
  const grounded=q.roofImageEvidence||q.observed&&q.surfaceColorEvidence===true;
  const independentHeight=q.heightEvidence!=='photo-footprint-estimate';
  const imageRidgeOnly=q.worldOpenRoof===true&&!q.observed&&body.roofEvidence==='orthophoto-roof-ridge'&&
      roofMesh?.rise>=.40&&roofMesh.rise<=4.&&roofMesh.rise<=q.height-1.5&&body.roofTextureEligible===false;
  if(image.roofSourceRole==='open-orthophoto-observed-roof-only'&&!q.observed&&!roofMesh){
   ++missingGlobalRoofShape;continue; // the visible roof can provide colour, not a generic box
  }
  if(!grounded||!independentHeight&&!body.orthoRoofEvidence&&!imageRidgeOnly){
   if(!q.observed)noGroundedHeight++;
   continue;
  }
  if(imageRidgeOnly){
   ++globalRidgeInferences;
   body.roofFootprintEvidence='open-orthophoto-ridge-with-checked-image-halo';
   body.facadeAppearance='inferred-opaque-colour-not-observed';
  }
  body.groundedWallEvidence=q.roofImageEvidence?'terrain-outline-height-roof-photo-v1':'terrain-outline-height-surface-rgb-v1';
  if(body.roofColorSampleCount===2)multipleRoofSamples++;
  accepted.push(body);completedWalls+=b.ring.length-e.length;estimatedRoofs+=q.observed===true?0:1;
  rich.add(q.index);
 }
 // Each footprint gets at most one body. A better result is always kept in its entirety.
 const admit=new Set(accepted.map(b=>b.ring));
 const optRows=new Map(answer.rows.map(row=>[row?.index,row]));
 let provisional=0,provisionalWithObservedTone=0;
 const idx=new Set(Array.isArray(answer.clearFootprints)?answer.clearFootprints.filter(i=>Number.isInteger(i)&&i>=0&&i<pending.length):[]);
 for(const i of idx){
  const b=pending[i],q=optRows.get(i);
  if(skip[i]||admit.has(b.ring)||q?.observed===true||bounds.some(x=>equivalent(b,x))) continue;
  const known=b.mapped??(b.floors?b.floors*3:null);
  const height=known??3.1; // provisional shelter-scale ceiling only; not a measured height
  const tone=q?.roofImageEvidence&&hex(q.tone)?q.tone:null;
  accepted.push({ring:b.ring,triangles:b.triangles,center:b.center,height,provenance:'nightrelay:building-recovery',visualOnly:true,recoveredBuilding:true,
   volumeEvidence:'mapped-footprint-provisional-envelope-v1',heightEvidence:b.mapped?'mapped-height-attribute':b.floors?'mapped-floor-estimate':'provisional-default-height',
   roofEvidence:'provisional-unobserved-roof-shape',roofImageEvidence:!!tone,roofTextureEligible:full&&q?.roofTextureEligible===true,
   roofColor:tone??'#74716a',facadeColor:'#7b756c',facadeAppearance:'unknown-opaque-provisional',
   observedWallEdges:[],groundedWallEvidence:'terrain-outline-provisional-v1',
   ...(b.id?{id:b.id}:{})});
  if(tone)provisionalWithObservedTone++;
  provisional++;completedWalls+=b.ring.length;estimatedRoofs++;rich.add(i);
 }
 const photoRows=new Map(answer.rows.filter(q=>Array.isArray(q?.roofPixelSamples)).map(q=>[pending[q.index]?.ring,q.roofPixelSamples]));
 for(const b of accepted){
  if(!b.roofImageEvidence||b.observedRoofOnSite)continue;
  const taps=(photoRows.get(b.ring)??[]).slice(0,25).filter(v=>Array.isArray(v)&&v.length===3&&
      finite(v[0])&&finite(v[1])&&hex(v[2])&&inside(v,b.ring));
  if(taps.length>=5)b.roofPixelSamples=taps;
 }
 const separateRoofColor=accepted.filter(b=>b.roofPixelSamples).length;
 const recovered=accepted.length,unresolvedReasons={};
 for(const k of ['waterConflict','roadConflict','invalidOutline','exclusionBudget','candidateAnalysisFailed']){
   const n=answer.unresolvedReasons?.[k];if(Number.isInteger(n)&&n>=0&&n<=pending.length)unresolvedReasons[k]=n;
 }
 return {rows:accepted,stats:{eligible:pending.length,observed:obs,recovered,unresolved:pending.length-rich.size,completedWalls,estimatedRoofs,provisional,provisionalWithObservedTone,separateRoofColor,roofEvidenceExclusions:0,roofShapeUnavailable:missingGlobalRoofShape,roofHeightUncertain:noGroundedHeight,multipleRoofSamples,measuredRidgeCandidates,measuredRidgeFits,globalRidgeInferences,imageEvidence:evidence,workerStatus,unresolvedReasons}};
}
