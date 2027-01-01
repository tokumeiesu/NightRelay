// Last pass on admitted, visual-only envelopes. Do not feed inferred trim
// back to camera calibration, shadow matching, terrain or collision.
import {frontages} from './frontage.mjs';
import {reconstructRoof} from './composite-roof.mjs';

const cross=(a,b,c)=>(b[0]-a[0])*(c[1]-a[1])-(b[1]-a[1])*(c[0]-a[0]);
const area=r=>r.reduce((s,a,i)=>s+cross([0,0],a,r[(i+1)%r.length]),0)*.5;
const edge=(a,b)=>Math.hypot(a[0]-b[0],a[1]-b[1]);
const validTone=c=>typeof c==='string'&&/^#[\da-f]{6}$/i.test(c);
const tone=c=>[1,3,5].map(k=>parseInt(c.slice(k,k+2),16));
const plaster=['#ddd7ca','#cac8be','#c6bbac','#b7aa99','#bec5c8','#d8d9d7','#c8b3a5','#919798'];
const roofMaterialPalettes={
 metal:['#adacab','#c7c2b8','#9da7a8','#bdb5a7'],
 slate:['#c2bdb1','#b9bfbd','#c8c6be','#a6aab0'],
 tile:['#d6cab9','#c4b99f','#d2c4b2','#bbab9b'],
};
const wallMaterialPalettes={
 brick:['#ad856e','#b58b7b','#98756c','#bc9a8c'],
 wood:['#9f8c72','#b3a082','#957d64','#b4a491'],
 concrete:['#b9b6ab','#c2c1bc','#aeadab','#c2bab2'],
 stone:['#b7aa95','#a59b8a','#b9b1a2','#c7bca8'],
};
export function estimateHouseFinish(mapped,b,seed){
 if(validTone(mapped.facadeColor))return {color:mapped.facadeColor,proof:'mapped-facade-color'};
 const hint=mapped.roofMaterial==='tiles'?'tile':mapped.roofMaterial;
 const wall=wallMaterialPalettes[mapped.facadeMaterial], roof=roofMaterialPalettes[hint];
 const style=b.assetPlan?.[7];
 const harmonized=style===1?roofMaterialPalettes.tile:style===6?wallMaterialPalettes.wood:
   style===3?roofMaterialPalettes.metal:style===5?roofMaterialPalettes.slate:
   style===4?wallMaterialPalettes.concrete:null;
 const choices=wall??roof??harmonized??plaster;
 const index=(seed>>>4)%choices.length;
 const a=tone(choices[index]),c=tone(choices[(index+1+((seed>>>16)%Math.max(1,choices.length-1)))%choices.length]);
 const mix=.09+((seed>>>8)%77)*.01;
 const site=validTone(b.roofColor)&&b.roofImageEvidence?tone(b.roofColor):null;
 const out=a.map((v,i)=>{const lightness=((seed>>>24)%15)-7, grain=((seed>>>(i*5+3))&3)-1.5;const under=v+(c[i]-v)*mix+lightness+grain;return Math.round(site?.[i]!=null?under*.87+site[i]*.13:under).toString(16).padStart(2,'0');});
 return {color:'#'+out.join(''),proof:wall?'estimated-tone-from-mapped-wall-material':roof?'estimated-tone-from-mapped-roof-material':site?'estimated-tone-from-roof-image':'estimated-tone-from-outline'};
}
function clip(poly,fn){
 const result=[];
 for(let i=0;i<poly.length;i++){
  const a=poly[i],b=poly[(i+1)%poly.length],u=fn(a),v=fn(b);
  if(u>=-1e-10)result.push(a);
  if((u>1e-10&&v< -1e-10)||(v>1e-10&&u< -1e-10))
   result.push(a.map((x,j)=>x+(b[j]-x)*u/(u-v)));
 }
 return result;
}

// Pitched roofs on convex and single-reentrant plans (e.g. L-shaped
// houses). Each inward edge plane rises at a common pitch. The two planes
// adjacent to an inside corner meet in a valley, all other pairs in hips.
// Start with the real polygon triangulation, so the notch stays open.
export function foldedHip(ring,indices,rise){
 const n=ring.length,footprint=area(ring);
 if(n<4||n>10||!(rise>0&&footprint>0))return null;
 const planes=[],valleys=[];
 for(let i=0;i<n;i++){
  const a=ring[i],b=ring[(i+1)%n],c=ring[(i+n-1)%n],length=edge(a,b);
  if(length<1e-6||Math.abs(cross(c,a,b))<1e-6*length*edge(c,a))return null;
  planes.push(p=>cross(a,b,p)/length);
  if(cross(c,a,b)<0)valleys.push(i);
 }
 if(valleys.length>1)return null;
 const valley=valleys.length?[planes[(valleys[0]+n-1)%n],planes[valleys[0]]]:[];
 const outside=planes.filter(f=>!valley.includes(f));
 const z=p=>Math.min(...outside.map(f=>f(p)),valley.length?Math.max(...valley.map(f=>f(p))):Infinity);
 if(ring.some((p,i)=>Math.abs(z(p))>1e-8||Math.abs(z(p.map((v,j)=>(v+ring[(i+1)%n][j])*.5)))>1e-8))return null;
 const faces=[];
 let peak=0,covered=0;
 for(let t=0;t<indices.length;t+=3){
  const tri=indices.slice(t,t+3).map(i=>ring[i]);
  for(const side of valley.length?[0,1]:[0]){
   const half=valley.length?clip(tri,p=>valley[side](p)-valley[1-side](p)):tri;
   const active=valley.length?[...outside,valley[side]]:outside;
   for(const f of active){
    let cell=half;
    for(const g of active)if(f!==g&&cell.length>=3)cell=clip(cell,p=>g(p)-f(p));
    for(let i=1;i<cell.length-1;i++){
     const points=[cell[0],cell[i],cell[i+1]],a=Math.abs(cross(...points))*.5;
     if(a<1e-13)continue;
     const face=points.map(p=>[...p,z(p)]);
     if(face.some(p=>p[2]<-1e-8)||faces.length>=96)return null;
     covered+=a;peak=Math.max(peak,...face.map(p=>p[2]));faces.push(face);
    }
   }
  }
 }
 if(Math.abs(covered-footprint)>1e-6*footprint||peak<1e-6)return null;
 for(const f of faces)for(const v of f)v[2]=rise*Math.max(0,v[2]/peak);
 return {kind:valley.length?'valley-hip':'hipped',rise,faces,profiles:ring.map(()=>[[0,0],[1,0]])};
}

function roof(b,source,span,seed,levels){
 if(b.roofMesh||b.pyramid||b.ridgeMeasured||b.dynamicRoofEvidence||b.shadowFoldEvidence||
    b.observedRoofOnSite||b.surveyPlane||b.rpcRoof||b.streetFacade?.length||b.rpcWalls?.some(Boolean)||
    b.facades?.some(Boolean)||b.observedWallEdges?.length||
    !['provisional-unobserved-roof-shape','orthophoto-roof-color'].includes(b.roofEvidence))return;
 const mapped=source.roofShape;
 if(mapped&&!['gabled','hipped','skillion','pyramidal'].includes(mapped))return;
 const r=b.ring;
 const length=Math.max(...r.map((q,i)=>edge(q,r[(i+1)%r.length])))*span;
 const run=area(r)*span*span/length;
 if(run<2.6||!mapped&&(run>14||length>25||levels>3))return;
 const plan=b.assetPlan;
 if(!mapped&&plan?.[5]===0)return;
 const shape=mapped??[null,'gabled','hipped','pyramidal','skillion'][plan?.[5]]??
  (r.length>4||run>length*.82||seed%5===0?'hipped':'gabled');
 const available=b.height-levels*2.32;
 const supplied=Number.isFinite(source.roofHeight)&&source.roofHeight>0;
 const rise=supplied?source.roofHeight:Math.min(available,plan?.[6]||run*(.14+.018*(seed%6)),2.65);
 if(rise<.35||rise>b.height-levels*2.1||rise>4)return;
 let mesh;
 if(shape==='hipped'||shape==='pyramidal')mesh=foldedHip(r,b.triangles,rise);
 if(!mesh&&shape!=='pyramidal'){
  const kind=shape==='hipped'&&!mapped?'gabled':shape;
  const cue=kind==='gabled'&&!mapped&&b.roofPitchHint?.method==='roof-interior-tone-split-v1'?b.roofPitchHint:null;
  mesh=reconstructRoof(r,b.triangles,kind,rise,b.height,cue?.direction??source.roofDirection,source.roofOrientation,cue?.fraction);
 }
 if(!mesh||mesh.profiles.some(a=>a.length>8))return;
 return {...mesh,visualOnly:true,method:'outline-pitch-v1',shapeEvidence:mapped?'mapped':b.roofPitchHint?'estimated-from-roof-tone-split':'estimated',riseEvidence:supplied?'mapped':'estimated'};
}

export function decorateHouses(rows,masks,p,span,mappedProperties=new WeakMap()){
 const stats={method:'outline-house-v1',buildings:0,roofs:0,facades:0,entrances:0,protected:0};
 const plans=[];
 for(const b of rows){
  if(!b.recoveredBuilding||!b.visualOnly||b.observedRoofOnSite||b.surveyPlane||b.ridgeMeasured||
     b.heightEvidence==='relative-lidar-envelope'||b.height<2.45||b.height>14.5||b.ring.length>20)continue;
  const source=mappedProperties.get(b.ring)??{};
  const size=area(b.ring)*span*span;
  if(size<18||size>375||source.floors>4||
    /office|commercial|retail|business|warehouse|industrial|factory|garage|shed|church|school|hospital|public|religious|civic|parking|barn|farm|agricultur|hotel|temple|station|sports|service|hangar/i.test(source.use??''))continue;
  const clear=b.height-(b.roofMesh?.rise??0);
  const floors=Number.isInteger(source.floors)&&source.floors>0?source.floors:b.assetPlan?.[1]??Math.max(1,Math.round(clear/3.18));
  if(floors>4||clear/floors<2.1||clear/floors>5.8)continue;
  plans.push({b,source,use:source.use,id:typeof source.id==='string'?source.id:b.id,ring:b.ring,center:b.center,height:b.height,layoutLevels:floors,roofMesh:b.roofMesh});
 }
 frontages(plans,masks,p,span);
 for(const {b,source,frontages:edges,layoutLevels} of plans){
  const seed=b.assetPlan?Math.imul((b.assetPlan[8]+1),0x9e3779b1)>>>0:edges[0][1];
  const mesh=roof(b,source,span,seed,layoutLevels);
  if(mesh){b.roofMesh=mesh;stats.roofs++;}
  const protectedEdge=i=>b.observedWallEdges?.includes(i)||b.facades?.[i]||b.rpcWalls?.[i]||
   b.streetFacade?.some(e=>e.edge===i)||b.shadowWallBands?.some(e=>e.edge===i);
  const houseEdges=edges.map(([role,s,flags],i)=>{
   if(protectedEdge(i)){stats.protected++;return null;}
   if(role===3)return null;
   if(b.assetPlan){
    const [family,,front]=b.assetPlan;
    if(front>=0)flags=(flags&~8)|(front===i?8:0);
    if(i<24&&(b.assetPlan[9]&(1<<i)))flags&=~16;
    if(family===1&&role===4&&(layoutLevels<2||i!==front))role=i===front?1:0;
    if(family===2&&i===front&&layoutLevels>=2&&(flags&16))role=4;
   }
   stats.facades++;if(flags&8)stats.entrances++;
   return [role>4?1:role,s,flags];
  });
  if(!houseEdges.some(Boolean))continue;
  b.houseFloors=layoutLevels;b.houseEdges=houseEdges;{const finish=estimateHouseFinish(source,b,seed);b.housePaint=finish.color;b.housePaintEvidence=finish.proof;}
  b.houseEvidence='modelled-openings-on-mapped-outline-v1';
  stats.buildings++;
 }
 return stats;
}


