import {readFile,lstat} from 'node:fs/promises';
import {resolve} from 'node:path';
import {sha} from './import-map.mjs';
import {decodeTerrain} from './terrain.mjs';
import {wallEdges,narrowWallCandidate,connectObservedEave} from './observed-facade.mjs';

const F=Number.isFinite,C=(a,b,c)=>(b[0]-a[0])*(c[1]-a[1])-(b[1]-a[1])*(c[0]-a[0]);
const A=(a,b)=>Math.hypot(a[0]-b[0],a[1]-b[1]);
const inTri=(p,t)=>{const q=t.map((a,i)=>C(a,t[(i+1)%3],p));return q.every(x=>x>=-1e-10)||q.every(x=>x<=1e-10);};
const area=r=>Math.abs(r.reduce((v,a,i)=>v+a[0]*r[(i+1)%r.length][1]-a[1]*r[(i+1)%r.length][0],0))*.5;
function inside(p,r){
 let yes=false;for(let i=0,j=r.length-1;i<r.length;j=i++){
  const a=r[i],b=r[j];if((a[1]>p[1])!==(b[1]>p[1])&&p[0]<(b[0]-a[0])*(p[1]-a[1])/(b[1]-a[1])+a[0])yes=!yes;
 }
 return yes;
}
function edgeDist(p,a,b){
 const x=b[0]-a[0],y=b[1]-a[1],den=x*x+y*y;if(den<1e-12)return [Infinity,0];
 const t=((p[0]-a[0])*x+(p[1]-a[1])*y)/den,s=Math.max(0,Math.min(1,t));
 return [Math.hypot(p[0]-a[0]-x*s,p[1]-a[1]-y*s),t];
}
function normal(t,span){
 const [a,b,c]=t,q=[(b[0]-a[0])*span,(b[1]-a[1])*span,b[2]-a[2]],s=[(c[0]-a[0])*span,(c[1]-a[1])*span,c[2]-a[2]];
 const n=[q[1]*s[2]-q[2]*s[1],q[2]*s[0]-q[0]*s[2],q[0]*s[1]-q[1]*s[0]],v=Math.hypot(...n);
 return v>.02?n.map(x=>x*(n[2]<0?-1:1)/v):null;
}
const angular=(a,b)=>a.reduce((n,x,i)=>n+x*b[i],0);
function cellSampler(values,n,u,v,s){
 return p=>{
  const x=(p[0]-u)/s*(n-1),y=(p[1]-v)/s*(n-1);
  if(x<0||y<0||x>=n-1||y>=n-1)return NaN;
  const i=Math.floor(x),j=Math.floor(y),a=x-i,b=y-j,o=j*n+i;
  const q=[values[o],values[o+1],values[o+n],values[o+n+1]];if(!q.every(F))return NaN;
  return a+b<=1?q[0]+(q[1]-q[0])*a+(q[2]-q[0])*b:q[3]+(q[2]-q[3])*(1-a)+(q[1]-q[3])*(1-b);
 };
}
export async function roofGround(dir,p,t){
 for(const kind of ['dem5a_png','dem_png']){
  const f=resolve(dir,'gsi-dem-v1','14-'+t.x+'-'+t.y,kind+'.png');
  try{
   if((await lstat(f)).size>4*1024*1024)continue;
   const b=await readFile(f);if(sha(b)!==(await readFile(f+'.sha256','utf8')).trim())continue;
   const d=decodeTerrain(b,97,'gsi',[0,0,1,1],{allowGsiNoData:true});
   return {sample:cellSampler(d.heights,97,-(p.x%8),-(p.y%8),8),source:'GSI Japan '+(kind==='dem5a_png'?'DEM5A':'DEM10B')};
  }catch{}
 }
 // Same datum only; never read ellipsoid heights as orthometric metres.
 try{
  const f=resolve(dir,'region.json');if((await lstat(f)).size>32*1024*1024)return null;
  const d=JSON.parse(await readFile(f,'utf8')),n=d?.terrain?.n,w=d?.window?.width??1;
  if(![1,3,5].includes(w)||d.tile?.x!==t.x||d.tile?.y!==t.y||!['JGD-orthometric','regional-orthometric-transition'].includes(d.terrain?.datum)||
     !Number.isInteger(n)||n<2||n>321||d.terrain.heights?.length!==n*n)return null;
  return {source:d.terrain.datum,sample:cellSampler(d.terrain.heights,n,-(p.x%8)-4*(w-1),-(p.y%8)-4*(w-1),8*w)};
 }catch{return null;}
}

function edgeChooser(poly,span,a,b){
 const tol=1.18/span;
 for(let i=0;i<poly.length;i++){
  const p=poly[i],q=poly[(i+1)%poly.length],aa=edgeDist(a,p,q),bb=edgeDist(b,p,q);
  if(aa[0]<=tol&&bb[0]<=tol&&Math.abs(aa[1]-bb[1])*A(p,q)*span>.36&&aa[1]>=-.12&&aa[1]<=1.12&&bb[1]>=-.12&&bb[1]<=1.12)return i;
 }
 return -1;
}
function roofPaint(a,b){return [0,1,2].map(i=>Math.max(22,Math.min(216,Math.round((a[i+3]+b[i+3])*.42))));}
function normalizedHints(hints){
 const out=[];
 for(const q of hints){
  const r=q?.ring;if(!Array.isArray(r)||r.length<3||r.length>32||r.some(p=>p?.length!==2||!p.every(F))||area(r)<1e-7)continue;
  const lo=[0,1].map(k=>Math.min(...r.map(p=>p[k]))),hi=[0,1].map(k=>Math.max(...r.map(p=>p[k])));
  const rec={r,lo,hi,a:area(r)};
  const duplicate=out.findIndex(x=>{
   const a=Math.max(0,Math.min(x.hi[0],hi[0])-Math.max(x.lo[0],lo[0]))*Math.max(0,Math.min(x.hi[1],hi[1])-Math.max(x.lo[1],lo[1]));
   const i=(x.hi[0]-x.lo[0])*(x.hi[1]-x.lo[1]),j=(hi[0]-lo[0])*(hi[1]-lo[1]);return a/(i+j-a)>.78;
  });
  if(duplicate<0)out.push(rec);else if(r.length>out[duplicate].r.length)out[duplicate]=rec;
  if(out.length>=384)break;
 }
 return out;
}
export function semanticPhotoReview(scene,hints,ground,span,evidence=[],{budget=3072}={}){
 const zero={method:'roof-ground-topology-v1',visualOnly:true,samples:0,outlines:0,roofCandidates:0,roofFaces:0,observedWallFaces:0,inferredWallFaces:0,groundFaces:0,unknownFaces:0,
  unsupported:0,assemblies:0,fullyConnected:0,narrowWallCandidates:0,narrowWallProjected:0,narrowWallObservedTriangles:0,narrowWallTextures:0,narrowWallRgb:0,narrowWallInferred:0,narrowWallUnattached:0,roofFacadeIntegrated:0,roofFacadeCandidates:0,roofFacadeInferredCap:0,noRoofConnectivity:0,noExteriorGroundLink:0,incompletePerimeter:0,ridges:0,valleys:0,changes:0,appearanceSeams:0,imageBackedFolds:0,usedSources:[]};
 if(scene?.datum!=='JGD-orthometric-local-v1'||scene.visualOnly!==true||!scene.faces?.length)return {scene,stats:null};
 const stats={...zero,samples:scene.faces.length,groundSource:ground?.source??'no independently registered ground'},out=[],roles=[],inferred=[];
 const append=(face,kind)=>{if(out.length>=budget)return false;if(kind>=10)inferred.push(out.length);out.push(face);roles.push(kind);return true;};
 const finish=()=>{
  const steep=out.reduce((k,f)=>k+Number((normal(f.slice(0,3),span)?.[2]??1)<.42),0);
  return {scene:{...scene,faces:out,coverage:{...scene.coverage,steepFaces:steep},appearance:{...scene.appearance,faces:out.length},
      semanticReview:{method:stats.method,roles},reviewSurfaceEvidence:{...scene.reviewSurfaceEvidence,inferred}}, stats};
 };
 if(!ground||!(span>0)){stats.unsupported=scene.faces.length;stats.unknownFaces=scene.faces.length;return finish();}
 const owners=normalizedHints(hints);stats.outlines=owners.length;
 const sets=new Map(),sideFaces=new Map(),narrowCandidates=[],displayed=new Set();
 const allWallEdges=wallEdges(owners,span);
 const originalRgb=scene.appearance?.method==='depth-aligned-original-rgb-v1'&&scene.appearance?.faces===scene.faces.length;
 const bad=new Set(scene.reviewSurfaceEvidence?.inferred??[]);
 for(const [i,raw] of scene.faces.entries()){
  const t=raw?.slice(0,3);
  if(!t||t.length!==3||t.some(v=>!Array.isArray(v)||v.length<6||!v.every(F))){stats.unknownFaces++;continue;}
  const gaps=t.map(v=>v[2]-ground.sample(v)),lo=Math.min(...gaps),hi=Math.max(...gaps);
  const p=[0,1].map(k=>t.reduce((a,v)=>a+v[k]/3,0)),n=normal(t,span);
  if(!n||!F(lo)||bad.has(i)){stats.unknownFaces++;continue;}
  const thin=narrowWallCandidate(raw,n,p,gaps,allWallEdges,span,originalRgb);
  if(thin)narrowCandidates.push(thin);
  if(lo>=-1.6&&hi<=1.25&&n[2]>.48){stats.groundFaces++;continue;} // already represented by the terrain, never a roof
  if((lo<-1.2)||(hi>52)||t.some((a,j)=>A(a,t[(j+1)%3])*span>19)){stats.unknownFaces++;continue;}
  let id=-1,score=-1;
  for(const [k,b] of owners.entries()){
   if(p.some((v,j)=>v<b.lo[j]-.005||v>b.hi[j]+.005))continue;
   const v=t.filter(q=>inside(q,b.r)).length;
   const strikes=2*Number(inside(p,b.r))+v;
   if(strikes>score&&strikes){score=strikes;id=k;}
  }
  if(id<0){stats.unknownFaces++;continue;}
  if(n[2]>=.37&&lo>=1.30&&score>=4){
   const a=sets.get(id)??[];a.push({raw,t,n});sets.set(id,a);stats.roofCandidates++;
  }else if(n[2]<.48&&hi>=1.8&&hi-lo>=.45&&raw.length===4&&t.every(v=>v.length===8)){
   const order=[...t].sort((a,b)=>a[2]-b[2]),edge=edgeChooser(owners[id].r,span,order[0],order[2]);
   if(edge<0){stats.unknownFaces++;continue;}
   const a=sideFaces.get(id)??[];a.push({raw,t,n,edge,grounded:lo<=1.15});sideFaces.set(id,a);
  }else stats.unknownFaces++;
 }
 for(const [id,pool] of sets){
  if(pool.length<2){stats.noRoofConnectivity++;continue;}
  const b=owners[id],tol=.24/span,parent=pool.map((_,i)=>i),roots=new Map();
  const root=i=>{while(parent[i]!==i){parent[i]=parent[parent[i]];i=parent[i];}return i;};
  function vert(v){return [Math.round(v[0]/tol),Math.round(v[1]/tol),Math.round(v[2]/.42)].join('/');}
  const edges=new Map();
  for(const [i,q] of pool.entries())for(let j=0;j<3;j++){
   const a=q.t[j],c=q.t[(j+1)%3],va=vert(a),vb=vert(c);
   if(va===vb)continue;
   const k=[va,vb].sort().join('>');
   const prev=edges.get(k)??[];for(const other of prev)parent[root(i)]=root(other.i);
   prev.push({i,a,c,opp:q.t[(j+2)%3]});edges.set(k,prev);
  }
  for(const [i,q] of pool.entries()){const k=root(i),a=roots.get(k)??[];a.push(q);roots.set(k,a);}
  const probes=[];
  for(let y=0;y<9;y++)for(let x=0;x<9;x++){
   const p=[b.lo[0]+(b.hi[0]-b.lo[0])*(x+.5)/9,b.lo[1]+(b.hi[1]-b.lo[1])*(y+.5)/9];if(inside(p,b.r))probes.push(p);
  }
  const best=[...roots.values()].map(g=>({g,c:probes.filter(p=>g.some(f=>inTri(p,f.t))).length/Math.max(1,probes.length)})).sort((a,b)=>b.c-a.c)[0];
  if(!best||best.g.length<2||best.c<.25){stats.noRoofConnectivity++;continue;}
  const used=new Set(best.g),outer=[],potentialFold=[];
  for(const pair0 of edges.values()){
   const pair=pair0.filter(e=>used.has(pool[e.i]));if(!pair.length)continue;
   if(pair.length===1){
    const e=pair[0],side=edgeChooser(b.r,span,e.a,e.c);
    if(side>=0)outer.push({...e,side});
   }else if(pair.length===2){
    const [a,c]=pair,n1=pool[a.i].n,n2=pool[c.i].n;
    potentialFold.push({a,c,n1,n2,changed:angular(n1,n2)<.969});
   }
  }
  const walls=sideFaces.get(id)??[],okWalls=walls.filter(w=>w.grounded).slice(0,24);
  const grounded=[];
  for(const q of outer){
   // Only actual perimeter edges of a geometrically connected roof.
   const a=q.a,c=q.c,dz=[ground.sample(a),ground.sample(c)];
   if(!dz.every(F)||a[2]-dz[0]<1.45||c[2]-dz[1]<1.45||Math.max(a[2]-dz[0],c[2]-dz[1])>35)continue;
   if(okWalls.some(w=>w.edge===q.side))continue;
   grounded.push({...q,dz});
  }
  if(!grounded.length&&!okWalls.length){stats.noExteriorGroundLink++;continue;}
  const part=(grounded.reduce((m,w)=>m+A(w.a,w.c),0)+okWalls.reduce((m,w)=>m+Math.max(...w.t.map((a,i)=>A(a,w.t[(i+1)%3]))),0))/
    b.r.reduce((m,a,i)=>m+A(a,b.r[(i+1)%b.r.length]),0);
  // One narrow sliver on the far side doesn't ground an entire group.
  if(part<.27||new Set([...grounded.map(x=>x.side),...okWalls.map(x=>x.edge)]).size<2){stats.incompletePerimeter++;continue;}
  const wallLimit=Math.min(grounded.length,Math.floor((120-inferred.length)/2));
  if(wallLimit<1&&!okWalls.length||out.length+best.g.length+okWalls.length+wallLimit*2>budget)continue;
  for(const q of best.g)if(append(q.raw,1))stats.roofFaces++;
  for(const q of okWalls)if(append(q.raw,2)){stats.observedWallFaces++;displayed.add(q.raw);}
  const sideOrder=b.r.reduce((sum,a,i)=>sum+a[0]*b.r[(i+1)%b.r.length][1]-a[1]*b.r[(i+1)%b.r.length][0],0)>0?1:-1;
  for(const e of grounded.slice(0,wallLimit)){
   const dir=b.r[(e.side+1)%b.r.length],start=b.r[e.side];
   const reverse=(edgeDist(e.a,start,dir)[1]>edgeDist(e.c,start,dir)[1])===(sideOrder>0);
   const a=reverse?e.c:e.a,b1=reverse?e.a:e.c,col=roofPaint(a,b1);
   const at=[...a.slice(0,3),...col],bt=[...b1.slice(0,3),...col];
   const ag=[a[0],a[1],ground.sample(a),...col],bg=[b1[0],b1[1],ground.sample(b1),...col];
   append([at,bg,bt],12); // integer tag 10 + bitset of terrain endpoints (vertex 1)
   append([at,ag,bg],16); // vertices 1 and 2
   stats.inferredWallFaces+=2;
  }
  stats.assemblies++;
  if(best.c>=.72&&part>=.83&&wallLimit===grounded.length)stats.fullyConnected++;
  for(const {a,c,n1,n2,changed} of potentialFold){
   const t=[(a.a[0]+a.c[0])/2,(a.a[1]+a.c[1])/2];
   const len=A(a.a,a.c)*span;if(len<.55)continue;
   const nearby=evidence.flatMap(s=>s.role==='registered-photo'?[]:(s.lines??[])).find(s=>{
    if(s.role==='satellite-ortho'&&len<(s.gsd??10)*4)return false;
    const d=edgeDist(t,...s.points)[0]*span,ed=A(...s.points);
    if(ed<.001)return false;
    const align=Math.abs(((s.points[1][0]-s.points[0][0])*(a.c[0]-a.a[0])+(s.points[1][1]-s.points[0][1])*(a.c[1]-a.a[1]))/(ed*A(a.a,a.c)));
    return d<.7&&align>.90;
   });
   if(!changed){if(nearby)stats.appearanceSeams++;continue;}
   const z=(a.a[2]+a.c[2])/2, dd=a.opp[2]-z,ee=c.opp[2]-z;
   if(dd<-.20&&ee<-.20)stats.ridges++;else if(dd>.20&&ee>.20)stats.valleys++;else stats.changes++;
   if(nearby){stats.imageBackedFolds++;if(nearby.source&&!stats.usedSources.includes(nearby.source))stats.usedSources.push(nearby.source);}
  }
 }
 stats.narrowWallCandidates=narrowCandidates.length;
 const joinedBuildings=new Set(), emittedRoofs=new Set();
 for(const cand of narrowCandidates.sort((a,b)=>Number(b.hasAtlas)-Number(a.hasAtlas)||a.score-b.score)){
  if(displayed.has(cand.raw))continue;
  const pool=sets.get(cand.e.owner)??[];
  stats.roofFacadeCandidates+=pool.length;
  let link=null,roof=null;
  for(const r of pool){
   const next=connectObservedEave(r,cand,ground,span);
   if(next){link=next;roof=r;break;}
  }
  if(!link){stats.narrowWallUnattached++;continue;}
  if(inferred.length+link.support.length+link.cap.length>120||out.length+1+link.support.length+link.cap.length+link.observed.length>budget)continue;
  if(!emittedRoofs.has(roof.raw)){
   if(!out.includes(roof.raw)){append(roof.raw,1);stats.roofFaces++;}
   emittedRoofs.add(roof.raw);
  }
  for(const f of link.observed){append(f,2);stats.observedWallFaces++;stats.narrowWallObservedTriangles++;}
  displayed.add(cand.raw);stats.narrowWallProjected++;
  stats[cand.hasAtlas?'narrowWallTextures':'narrowWallRgb']++;
  for(const w of [...link.support,...link.cap]){append(w.tri,w.tag);stats.inferredWallFaces++;stats.narrowWallInferred++;}
  stats.roofFacadeInferredCap+=link.cap.length;
  joinedBuildings.add(cand.e.owner);
 }
 stats.roofFacadeIntegrated=joinedBuildings.size;
 stats.unsupported=Math.max(0,scene.faces.length-stats.roofFaces-stats.observedWallFaces-stats.groundFaces);
 return finish();
}

