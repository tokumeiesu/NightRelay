import {execFile} from 'node:child_process';
import {promisify} from 'node:util';
import {fileURLToPath} from 'node:url';
import {resolve} from 'node:path';
import {sha,atomic} from './import-map.mjs';
import {writeFile,unlink,access,stat,readFile,readdir,mkdir} from 'node:fs/promises';
import {reconstructRoof,estimatedParapet} from './composite-roof.mjs';
import {tileCenter} from './window.mjs';
import {materializeRoofHypotheses} from './aerial-roofs.mjs';
import {inspectRPC} from './rpc-input.mjs';

export function palette(tone){
 const c=tone.slice(1).match(/../g).map(v=>parseInt(v,16));
 const avg=(c[0]+c[1]+c[2])/3;
 return '#'+c.map(v=>Math.round(Math.max(66,Math.min(180,92+avg*.30+(v-avg)*.46))).toString(16).padStart(2,'0')).join('');
}
export function decorate(b,e={},allowEstimates=true,span=0){
 const validSingle=s=>{
  const single=Number.isFinite(s.groundEllipsoidM)&&s.groundEllipsoidM>=-500&&s.groundEllipsoidM<=9000&&s.views===1&&s.viewMask===1;
  if(s.groundMethod!==undefined&&!['roof-consensus','registered'].includes(s.groundMethod))return false;
  return single||s.groundEllipsoidM===undefined&&s.groundMethod===undefined;
 };
 const validatedCoverage=s=>Number.isFinite(s.coverage)&&s.coverage<=1&&
  (s.rectification===undefined?s.projectiveStretch===undefined&&s.coverage>=.48:
   s.rectification==='calibrated-partial-v1'&&s.coverage>=.28&&Number.isFinite(s.projectiveStretch)&&
   s.projectiveStretch>=1&&s.projectiveStretch<=7.5&&s.mask!=='0000000000000000');
 const validRegistration=s=>s.textureRegistrationPx===undefined||
  (s.textureReference>0&&Array.isArray(s.textureRegistrationPx)&&
   s.textureRegistrationPx.length>=2&&s.textureRegistrationPx.length<=8&&s.textureRegistrationPx.some(v=>v!==null)&&
   s.textureRegistrationPx.every((v,i)=>v===null||
    (i+1!==s.textureReference&&(s.viewMask&(1<<i))!==0&&
     Array.isArray(v)&&v.length===2&&v.every(t=>[-1,-.5,0,.5,1].includes(t))&&
     v[0]**2+v[1]**2>0&&v[0]**2+v[1]**2<=1.05)));
 const bitCount=n=>n.toString(2).replaceAll('0','').length;
 const viewBits=n=>Number.isInteger(n)&&n>=1&&n<=255;
 const eligible=s=>s&&validSingle(s)&&validRegistration(s)&&Number.isInteger(s.slot)&&s.slot>=0&&s.slot<128&&
  validatedCoverage(s)&&Number.isFinite(s.roughnessHint)&&s.roughnessHint>=.70&&s.roughnessHint<=.94&&/^[0-9a-f]{16}$/.test(s.mask)&&Number.isInteger(s.views)&&s.views>=1&&s.views<=8&&viewBits(s.viewMask)&&s.views<=bitCount(s.viewMask)&&
  ((s.textureReference===undefined&&s.exposureAdjustedViews===undefined)||
   (Number.isInteger(s.textureReference)&&s.textureReference>=0&&s.textureReference<=8&&Number.isInteger(s.exposureAdjustedViews)&&
    s.exposureAdjustedViews>=0&&s.exposureAdjustedViews<=255&&
    (s.exposureAdjustedViews&s.viewMask)===s.exposureAdjustedViews&&
    (s.textureReference===0 ? s.exposureAdjustedViews===0 :
     ((s.viewMask&(1<<(s.textureReference-1)))!==0&&
      (s.exposureAdjustedViews&(1<<(s.textureReference-1)))===0))));
 const house=e.rpcHouseHeight;
 // Only affect the photometric floor-prior record. Surveyed heights and
 // anything without a native atlas face keep the old canonical dimensions.
 if(allowEstimates&&b.provenance==='overture:floor-estimate'&&house?.source==='rpc-local-roof-ground-3plus-v1'&&
    Number.isFinite(house.relativeM)&&house.relativeM>=3&&house.relativeM<=85&&
    Number.isFinite(house.heightStepM)&&house.heightStepM>=.49&&house.heightStepM<=1.25&&
    Number.isInteger(house.roofCells)&&house.roofCells>=8&&house.roofCells<=3100&&
    Number.isInteger(house.groundCells)&&house.groundCells>=12&&house.groundCells<=3100&&
    (eligible(e.rpcRoof)&&Array.isArray(e.rpcRoof.bounds)&&e.rpcRoof.bounds.length===4&&e.rpcRoof.bounds.every(Number.isFinite)||
     Array.isArray(e.rpcWalls)&&e.rpcWalls.length===b.ring.length&&e.rpcWalls.some(q=>q!==null)&&
     e.rpcWalls.every((q,i)=>q===null||(!b.facades?.[i]&&eligible(q)&&Number.isFinite(q.relief)&&Math.abs(q.relief)<=.8)))){

  b.height=house.relativeM;b.rpcHouseHeight=house;
 }
 if(!b.roofMesh&&!b.pyramid&&e.kind&&(e.method==='lidar-fit'||allowEstimates)){
  const mesh=reconstructRoof(b.ring,b.triangles,e.kind,e.rise,b.height,e.direction,undefined,e.ridgeFraction);
  if(mesh){b.roofMesh=mesh;b.roofEvidence=e.method;
   if(e.method==='aerial-ridge-estimate'&&['optical-continuous-ridge','optical-ridge-and-hips'].includes(e.roofShapeEvidence)){
    b.roofShapeEvidence=e.roofShapeEvidence;b.roofRiseEvidence='modelled-from-footprint';
   }
  }
 }
 if(allowEstimates&&!b.roofMesh&&!b.pyramid&&!e.rpcRoof&&!e.roofObjects?.length&&b.height>=7&&span&&
    !e.opticalRoofChecked){
  const mesh=estimatedParapet(b.ring,span);
  if(mesh){b.roofMesh=mesh;b.roofEvidence='parapet-estimate'}
 }
 if(!b.roofColor&&e.tone)b.roofColor=e.tone;
 // Colour-registration evidence is entirely separate from geometry or RPC.
 if(allowEstimates&&e.orthoRoofEvidence==='orthophoto-roof-perimeter-v1'&&
    Array.isArray(e.orthoRoofOffset)&&e.orthoRoofOffset.length===2&&
    e.orthoRoofOffset.every(x=>Number.isFinite(x)&&Math.abs(x)<=.026)&&
    Number.isInteger(e.orthoRoofEdgeCount)&&e.orthoRoofEdgeCount>=4&&e.orthoRoofEdgeCount<=12&&
    Number.isFinite(e.orthoRoofShiftM)&&e.orthoRoofShiftM>=.72&&e.orthoRoofShiftM<=4&&
    Math.abs(Math.hypot(...e.orthoRoofOffset)*span-e.orthoRoofShiftM)<.04){
  Object.assign(b,{orthoRoofEvidence:e.orthoRoofEvidence,orthoRoofOffset:e.orthoRoofOffset,
   orthoRoofEdgeCount:e.orthoRoofEdgeCount,orthoRoofShiftM:e.orthoRoofShiftM});
 }
 if(!b.facadeColor&&allowEstimates&&e.tone){b.facadeColor=palette(e.tone);b.paletteEvidence='aerial-estimate'}
 if(e.edgeColors?.length===b.ring.length)b.edgeColors=e.edgeColors;
 if(e.edgeTones?.length===b.ring.length)b.edgeTones=e.edgeTones;
 if(allowEstimates&&e.finishSlots?.length===b.ring.length&&e.finishSlots.every(v=>v===null||(Number.isInteger(v)&&v>=0&&v<2048))){
  b.finishSlots=e.finishSlots;b.finishEvidence='modelled-material';
  if(e.finishTones?.length===b.ring.length&&e.finishTones.every(v=>v===null||/^#[0-9a-f]{6}$/.test(v)))
   b.finishTones=e.finishTones;
 }
 if(allowEstimates&&e.roofObjects?.length&&!b.pyramid&&(!b.roofMesh||b.roofEvidence==='parapet-estimate')){
  b.roofObjects=e.roofObjects.slice(0,6);
  b.roofObjectEvidence=e.roofObjectEvidence==='rpc-stereo-relative-protrusions'?
    e.roofObjectEvidence:'laser-relative-protrusions';
 }
 if(e.stereoSamples)b.stereoSamples=e.stereoSamples;
 if(e.rpcWalls?.length===b.ring.length&&e.rpcWalls.every((s,i)=>s===null||
  (!b.facades?.[i]&&eligible(s)&&Number.isFinite(s.relief)&&Math.abs(s.relief)<=.8))){
  b.rpcWalls=e.rpcWalls.map(s=>{
   if(s?.rectification){const {depthGrid,depthMask,depthViews,depthEvidence,...projected}=s;return {...projected,relief:0};}
   if(!s?.depthGrid)return s&&!allowEstimates?{...s,relief:0}:s;
   const good=Array.isArray(s.depthGrid)&&s.depthGrid.length===63&&
    s.depthGrid.every((n,i)=>Number.isFinite(n)&&Math.abs(n)<=1.2&&
     ((i<9||i>=54||i%9===0||i%9===8)?n===0:true))&&
    s.depthGrid.some(n=>Math.abs(n)>=.23)&&/^[0-9a-f]{12}$/.test(s.depthMask)&&
    s.depthMask!=='000000000000'&&viewBits(s.depthViews)&&bitCount(s.depthViews)===2&&
    (s.viewMask&s.depthViews)===s.depthViews&&s.depthEvidence==='paired-rpc-facade-disparity';
   if(good&&allowEstimates)return s;
   const {depthGrid,depthMask,depthViews,depthEvidence,...rest}=s;
   return allowEstimates?rest:{...rest,relief:0};
  });
  b.rpcWallEvidence='rpc-visible-face-reprojected';
 }
 if(eligible(e.rpcRoof)&&Array.isArray(e.rpcRoof.bounds)&&e.rpcRoof.bounds.length===4&&
   e.rpcRoof.bounds.every(Number.isFinite)){
  b.rpcRoof=e.rpcRoof;b.rpcRoofEvidence='rpc-visible-face-reprojected';
 }
 if(!allowEstimates)return;
 const h=b.height-(b.roofMesh?.rise||b.pyramid||0);
 const good=n=>Number.isInteger(n)&&n>0&&n<=120&&h/n>=2.05&&h/n<=7.9;
 const fromSource=good(b.floors),levels=fromSource?b.floors:Math.min(120,Math.round(h/3.35));
 if(good(levels)){
  b.layoutLevels=levels;b.layoutEvidence=fromSource?'source-floors-estimated-openings':'estimated-from-height';
 }
}
// The mask includes buildings not selected for visual replacement, including cross-patch neighbors.
export function exclusionMasks(d,p,span,buildings){
 const masks=buildings.map(b=>b.ring),roads=[];
 if(!(span>0))return {masks,roads,maskOverflow:true};
 const local=q=>[q[0]/span+4-p.x%8,q[1]/span+4-p.y%8];
 const pair=q=>Array.isArray(q)&&q.length===2&&q.every(Number.isFinite);
 const nearby=ring=>[0,1].every(k=>ring.some(a=>a[k]>=-.12)&&ring.some(a=>a[k]<=1.12));
 let maskOverflow=false,vertices=masks.reduce((s,r)=>s+r.length,0);
 for(const {ring} of d?.buildings??[]){
  if(!Array.isArray(ring)||ring.length<3||ring.length>256||!ring.every(pair))continue;
  const points=ring.map(local);if(!nearby(points))continue;
  if(masks.length>=1800||(vertices+=points.length)>28000){maskOverflow=true;break}
  masks.push(points);
 }
 for(const r of d?.roads??[]){
  if(!r||!pair(r.a)||!pair(r.b)||r.tunnel||r.bridge||r.level<0)continue;
  const pts=[local(r.a),local(r.b)];if(!nearby(pts))continue;
  if(roads.length>=2000){maskOverflow=true;break}
  roads.push([...pts,Number.isFinite(r.width)?Math.max(2,Math.min(60,r.width)):6]);
 }
 return {masks,roads,maskOverflow};
}
async function stamps(dir,filter){
 const names=(await readdir(dir).catch(()=>[])).filter(filter).sort();
 const rows=[];
 // Do not open thousands of files in parallel in a global survey collection.
 for(let i=0;i<names.length;i+=24){
  rows.push(...await Promise.all(names.slice(i,i+24).map(async n=>{
   const st=await stat(resolve(dir,n));return [n,st.size,st.mtimeMs];
  })));
 }
 return rows;
}
export async function fitSurfaces(dir,p,out,buildings,image,source,extras={},d=null,parentSpan=0,roofProtected=false,streetProtected=false,optical=null,evidencePolicy='legacy'){
 const python=process.env.NIGHTRELAY_GEO_PYTHON,req=resolve(out,'fit.json'),grid=resolve(dir,'cloud-grid');
 const estimate=process.env.NIGHTRELAY_ESTIMATED_DETAIL!=='0';
 const span=40075016.68557849*Math.cos(tileCenter(p).lat*Math.PI/180)/131072;
 const cover=estimate&&image.grid!==2&&!!d&&process.env.NIGHTRELAY_WORLDCOVER!=='0';
 const onlineCover=cover&&process.env.NIGHTRELAY_WORLDCOVER!=='local'&&process.env.NIGHTRELAY_OFFLINE!=='1';
 const nc=process.env.NIGHTRELAY_NONCOMMERCIAL!=='0';
 let rows=[];
 const inspection=await inspectRPC(dir,p,{nc});
 extras.rpcInput={state:inspection.state,count:inspection.count,files:inspection.files};
 if(inspection.views&&!python)extras.rpcInput.state='raster-runtime-missing';
 if(python){
  try{
   const rpc=inspection.views?{views:inspection.views}:{};
   if(!image.grid&&!cover&&!rpc.views&&!optical?.footprints.length&&!await access(grid).then(()=>true,()=>false)){
    buildings.forEach(b=>decorate(b,{},estimate,span));return source;
   }
   const masks=estimate||rpc.views?exclusionMasks(d,p,parentSpan||span,buildings):{};
   const payload=JSON.stringify({x:p.x,y:p.y,span,photo:image.grid===2,base:image.grid===1,evidencePolicy,
    ...(optical?{optical:true,photoOnly:optical.photoOnly,water:optical.water,mappedOnlyHeights:true,
       activeOptics:true,footprints:optical.footprints.map(b=>b.ring),mapped:optical.footprints.map(b=>({
        triangles:b.triangles,roofColor:b.roofColor,facadeColor:b.facadeColor,use:b.use,
        registered:(b.facades??[]).flatMap((q,i)=>q?[i]:[])
       }))}:{}),
    estimate,cover,onlineCover,nc,roofProtected:!!roofProtected,geometryProtected:roofProtected,streetContext:Array.isArray(d?.buildings)&&Array.isArray(d?.roads),streetProtected,...masks,maskOverflow:!!(optical?.maskOverflow||masks.maskOverflow),...rpc,rows:buildings.map(b=>({
     ring:b.ring,height:b.height,facadeColor:b.facadeColor,roofColor:b.roofColor,use:b.use,
     floors:b.floors,flat:!b.pyramid&&!b.roofMesh,heightInferred:b.provenance==='overture:floor-estimate',
     anchorHeightEvidence:['plateau:measuredHeight','overture:height','gba:height'].includes(b.provenance)?b.provenance:undefined,
     ...(rpc.views?{triangles:b.triangles,roofMesh:b.roofMesh,pyramid:b.pyramid}:{}),
     registered:(b.facades??[]).flatMap((q,i)=>q?[i]:[])
    }))});
   const files=image.grid===2?['0.jpg','1.jpg','2.jpg','3.jpg']:image.grid===1?['base.jpg']:[];
   const photos=await Promise.all(files.map(async name=>sha(await readFile(resolve(out,name)))));
   const clouds=await stamps(grid,n=>/\.(json|npy)$/.test(n));
   const land=cover?await stamps(resolve(dir,'worldcover-v200'),n=>/_Map\.tif$/.test(n)):[];
   const modules=['./rpc_anchor.py','./rpc_semantics.py','./rpc_single.py','./rpc_chip.py','./rpc_consensus.py','./rpc_house.py','./rpc-input.mjs','./aerial_roofs.py','./ortho_roof_registration.py','./aerial-roofs.mjs','./surface-fit.py','./scene_features.py','./satellite_rpc.py','./rpc_faces.py','./rpc_roof_detail.py','./rpc_wall_detail.py','./rpc_street_objects.py','./rpc_texture.py','./rpc_registration.py','./surface-fit.mjs'];
   const deps=await Promise.all(modules.map(async n=>sha(await readFile(new URL(n,import.meta.url)))));
   const key=sha(Buffer.from(JSON.stringify([payload,photos,clouds,land,deps])));
   const folder=resolve(dir,'surface-cache-v3'),file=resolve(folder,p.x+'-'+p.y+'.json');
   const atlasFile=file+'.jpg',dest=resolve(out,'finish.jpg');
   const rpcFile=file+'.png',rpcDest=resolve(out,'rpc-faces.png');
   let fit;
   try{
    if((await stat(file)).size>2*1024*1024)throw Error('size');
    const c=JSON.parse(await readFile(file,'utf8'));
    if(c.key===key&&c.hash===sha(Buffer.from(JSON.stringify(c.fit)))){
     if(c.fit.atlas){
      if((await stat(atlasFile)).size>4*1024*1024)throw Error('atlas size');
      const bytes=await readFile(atlasFile);
      if(sha(bytes)!==c.fit.atlasHash)throw Error('texture cache');
      await atomic(dest,bytes);
     }
     if(c.fit.rpcWalls||c.fit.rpcRoofs){
      if((await stat(rpcFile)).size>4*1024*1024)throw Error('RPC atlas size');
      const bytes=await readFile(rpcFile);
      if(sha(bytes)!==c.fit.rpcHash)throw Error('RPC atlas SHA-256');
      await atomic(rpcDest,bytes);
     }
     fit=c.fit;extras.fitCache=true;
    }
   }catch{}
   if(!fit){
    await writeFile(req,payload);
    const script=fileURLToPath(new URL('./surface-fit.py',import.meta.url));
    const {stdout,stderr}=await promisify(execFile)(python,['-B',script,req,grid],
      {timeout:rpc.views?36000:16000,maxBuffer:2*1024*1024,windowsHide:true});
    fit=JSON.parse(stdout);
    if(!fit.complete&&stderr)console.warn('Partial surface fit: '+stderr.slice(-120));
    if(fit.complete)try{
     await mkdir(folder,{recursive:true});
     if(fit.atlas){
      const bytes=await readFile(dest);fit.atlasHash=sha(bytes);await atomic(atlasFile,bytes);
     }
     if(fit.rpcWalls||fit.rpcRoofs){
      const bytes=await readFile(rpcDest);fit.rpcHash=sha(bytes);await atomic(rpcFile,bytes);
     }
     await atomic(file,JSON.stringify({key,hash:sha(Buffer.from(JSON.stringify(fit))),fit}));
    }catch{}
   }
   const rpcCredit=(fit.credits??[]).find(c=>typeof c==='string'&&
    (c.endsWith(' / RPC stereo (estimated)')||c.endsWith(' / RPC single-view (ground-tied)')));
   const used=fit.rows.some(q=>q.method==='lidar-fit'||q.edgeColors||q.roofObjects)||
    fit.hypotheses?.some(q=>q.heightEvidence==='relative-lidar-envelope'||q.fit?.method==='lidar-fit')||
    fit.canopy.some(q=>q[7]==='height'||q[7]==='cover');
   const credits=used?[...new Set(fit.credits)].filter(c=>c!==rpcCredit):[];
   const attribution=[source,...credits].filter(Boolean).join(' | ');
   if(rpc.views&&typeof fit.rpcStatus==='string'&&fit.rpcStatus.length<=120){
    extras.rpcInput.state=fit.rpcStatus;
    extras.rpcStatus=fit.rpcStatus;
   }
   if(attribution.length>500&&rpc.views)extras.rpcInput.state='source-attribution-limit';
   if(fit.rows.length===buildings.length&&attribution.length<=500&&(evidencePolicy!=='photo-first-v1'||fit.evidencePolicy===evidencePolicy)){
    const candidates=optical?materializeRoofHypotheses(fit.hypotheses,optical.footprints):[];
    rows=fit.rows;
    source=attribution;
    // Verified, observed face images are independent of the synthetic-detail
    // opt-out. Keep their credit separate to avoid dropping concise bindings.
    extras.stereoSamples=fit.stereoSamples||0;
    const evidence=fit.rpcGeometryEvidence;
    if(evidence&&typeof evidence.captureEpochVerified==='boolean'&&[evidence.viewCount,evidence.usedViews].every(x=>Number.isInteger(x)&&x>=2&&x<=8)&&
       evidence.usedViews<=evidence.viewCount&&[evidence.twoViewCells,evidence.threePlusCells].every(x=>Number.isInteger(x)&&x>=0&&x<=16384)&&
       evidence.twoViewCells+evidence.threePlusCells===extras.stereoSamples&&
       (evidence.weakGeometryCells===undefined||
        Number.isInteger(evidence.weakGeometryCells)&&evidence.weakGeometryCells>=0&&
        evidence.weakGeometryCells<=evidence.threePlusCells)&&
       (evidence.epochCount===undefined||
        Number.isInteger(evidence.epochCount)&&evidence.epochCount>=0&&evidence.epochCount<=evidence.viewCount&&
        [evidence.latestEpochCells,evidence.crossEpochCells].every(n=>Number.isInteger(n)&&n>=0)&&
        evidence.latestEpochCells+evidence.crossEpochCells===extras.stereoSamples&&
        evidence.crossEpochCells<=evidence.threePlusCells&&(evidence.epochCount>=2||evidence.crossEpochCells===0)&&
        Array.isArray(evidence.textureViewIds)&&evidence.textureViewIds.length>=1&&
        evidence.textureViewIds.length<=evidence.viewCount&&
        evidence.textureViewIds.every((n,i,a)=>Number.isInteger(n)&&n>(a[i-1]??0)&&n<=evidence.viewCount)))
     extras.rpcGeometryEvidence=evidence;
    if(rpcCredit&&rpcCredit.length<=256){
     extras.rpcCredit=rpcCredit;
     extras.rpcWalls=fit.rpcWalls||0;extras.rpcRoofs=fit.rpcRoofs||0;
     if(extras.rpcWalls||extras.rpcRoofs)extras.rpcAtlas=true;
     if(Number.isInteger(fit.semanticTexels)&&fit.semanticTexels>0&&fit.semanticTexels<=128*60*60)
      extras.rpcSemanticTexels=fit.semanticTexels;
     if(Number.isInteger(fit.rectWalls)&&fit.rectWalls>=0&&fit.rectWalls<=128)extras.rpcRectWalls=fit.rectWalls;
     if(Number.isInteger(fit.rectRoofs)&&fit.rectRoofs>=0&&fit.rectRoofs<=128)extras.rpcRectRoofs=fit.rectRoofs;
     if(Number.isInteger(fit.anchorSupport)&&fit.anchorSupport>=2&&fit.anchorSupport<=35)extras.rpcGroundAnchorCount=fit.anchorSupport;
    }else if(rpc.views&&(fit.rpcWalls||fit.rpcRoofs)){
     extras.rpcInput.state='attribution-rejected';
     for(const row of [...rows,...candidates.map(v=>v.fit)].filter(Boolean)){delete row.rpcWalls;delete row.rpcRoof;}
    }
    if(candidates.length)extras.hypotheses=candidates.map(({building,fit})=>{
     decorate(building,fit??{tone:building.roofColor},true,span);
     return building;
    });
    if(estimate){
     extras.canopy=fit.canopy.slice(0,192);
     if(Array.isArray(fit.street)&&fit.street.length){
      const unit=n=>Number.isFinite(n)&&n>0&&n<1;
      extras.street=fit.street.filter(q=>q?.evidence==='rpc-raised-silhouette'&&
        Number.isInteger(q.samples)&&q.samples>=4&&q.samples<=64&&Array.isArray(q.v)&&q.v.length>=6&&q.v.length<=128&&
        /^[01]{6,128}$/.test(q.top)&&q.top.length===q.v.length&&
        q.v.every((v,i)=>Array.isArray(v)&&v.length===6&&unit(v[0])&&unit(v[1])&&
         Number.isFinite(v[2])&&v[2]>=0&&v[2]<=10&&((q.top[i]==='1')===(v[2]>0))&&
         v.slice(3).every(c=>Number.isInteger(c)&&c>=0&&c<=255))&&
        Array.isArray(q.i)&&q.i.length>=9&&q.i.length<=756&&q.i.length%3===0&&
        q.i.every(i=>Number.isInteger(i)&&i>=0&&i<q.v.length)).slice(0,16);
     }
     extras.heightCrowns=extras.canopy.filter(q=>q[7]==='height').length;
     extras.coverCrowns=extras.canopy.filter(q=>q[7]==='cover').length;
     extras.finishAtlas=!!fit.atlas;
    }
   }
  }catch(e){if(inspection.views)extras.rpcInput.state='analysis-failed';console.warn('Surface fitting unavailable: '+e.message.slice(0,120))}
  finally{await unlink(req).catch(()=>{})}
 }
 buildings.forEach((b,i)=>{
  decorate(b,rows[i],estimate,span);
  if(evidencePolicy==='photo-first-v1'){
   delete b.finishSlots;delete b.finishTones;delete b.finishEvidence;delete b.layoutLevels;
   delete b.layoutEvidence;delete b.edgeTones;delete b.edgeColors;delete b.paletteEvidence;
   if(!['lidar-fit','rpc-estimate'].includes(b.roofEvidence)){delete b.roofMesh;delete b.roofEvidence;b.pyramid=0;}
  }
 });
 return source;
}
