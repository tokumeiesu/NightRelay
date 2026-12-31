const valid=n=>Number.isInteger(n)&&n>=1&&n<=200;
const eps=1.45;
function shape(ring){
 if(!Array.isArray(ring)||ring.length<3||ring.length>256||ring.some(p=>!Array.isArray(p)||p.length!==2||!p.every(Number.isFinite)))return null;
 let lo=[Infinity,Infinity],hi=[-Infinity,-Infinity],q=[0,0],a=0;
 for(let k=0;k<ring.length;k++){
  const p=ring[k],r=ring[(k+1)%ring.length],c=p[0]*r[1]-p[1]*r[0];
  a+=c;q[0]+=(p[0]+r[0])*c;q[1]+=(p[1]+r[1])*c;
  for(let d=0;d<2;d++){lo[d]=Math.min(lo[d],p[d]);hi[d]=Math.max(hi[d],p[d]);}
 }
 if(Math.abs(a)<12||hi[0]-lo[0]>180||hi[1]-lo[1]>180)return null;
 return {ring,lo,hi,centroid:q.map(n=>n/(3*a)),area:Math.abs(a)/2};
}
function boundary(a,b){
 const sq=eps*eps;
 for(const p of a.ring){
  let inside=false;
  for(let i=0;i<b.ring.length;i++){
   const u=b.ring[i],v=b.ring[(i+1)%b.ring.length],x=v[0]-u[0],y=v[1]-u[1],d=x*x+y*y;
   if(d<=1e-9)continue;
   const t=Math.max(0,Math.min(1,((p[0]-u[0])*x+(p[1]-u[1])*y)/d));
   if((p[0]-u[0]-t*x)**2+(p[1]-u[1]-t*y)**2<=sq){inside=true;break}
  }
  if(!inside)return false;
 }
 return true;
}
export function inheritBuildingLevels(authority,alternate){
 const pool=new Map();
 for(const row of alternate??[]){
  if(!row||(!valid(row.floors)&&!row.roofShape&&!row.facadeMaterial&&!row.use&&!row.roofMaterial&&!row.roofColor&&!row.facadeColor)||typeof row.id!=='string'||!row.id||row.id.length>160||
     row.heightProvenance&&row.heightProvenance!=='overture:height'||row.minHeight>0||row.minFloor>0)continue;
  const b=shape(row.ring);if(!b)continue;
  const k=b.centroid.map(x=>Math.floor(x/12)).join(',');
  if(!pool.has(k))pool.set(k,[]);
  pool.get(k).push([row,b]);
 }
 const candidates=new Map(),claims=new Map();
 for(const row of authority){
  const b=shape(row.ring);if(!b)continue;
  const [x,y]=b.centroid.map(q=>Math.floor(q/12));
  const matches=[];
  for(let i=x-1;i<=x+1;i++)for(let j=y-1;j<=y+1;j++)for(const [meta,o] of pool.get(i+','+j)??[]){
   if(Math.hypot(...o.centroid.map((q,k)=>q-b.centroid[k]))>1.2||o.area/b.area<.80||o.area/b.area>1.25||
      [0,1].some(k=>Math.abs(o.lo[k]-b.lo[k])>eps||Math.abs(o.hi[k]-b.hi[k])>eps)||
      !boundary(b,o)||!boundary(o,b))continue;
   matches.push(meta);
   claims.set(meta.id,1+(claims.get(meta.id)??0));
  }
  if(matches.length===1)candidates.set(row,matches[0]);
 }
 return authority.map(row=>{
  const donor=candidates.get(row);
  if(!donor||claims.get(donor.id)!==1)return row;
  // Keep both the measured height and the exact municipal outline.
  // Borrow only the descriptive attributes of a unique same-building match.
  const fields=appAttributes(donor),details={};
  delete fields.mappedHeight;
  if(valid(fields.floors)&&!valid(row.floors)){
   details.floors=fields.floors;details.levelsProvenance='overture:num_floors';details.levelsSourceId=donor.id;
  }
  delete fields.floors;
  for(const [k,v] of Object.entries(fields))if(row[k]==null||row[k]===''){
   details[k]=v;details.appearanceSourceId=donor.id;details.appearanceProvenance='overture:same-outline-v1';
  }
  return Object.keys(details).length?{...row,...details}:row;
 });
}

const OPEN="openfreemap-odbl-outline-v1", OVERTURE="overture-licensed-outline-v1";
const MATERIALS=new Set(["brick","concrete","glass","wood","stone","metal","slate","tile","tiles","plaster","sandstone","limestone","steel"]);
const ROOFS=new Set(["flat","gabled","hipped","pyramidal","round","skillion","mansard","gambrel","saltbox","half_hipped"]);
const boundsOverlap=(a,b)=>[0,1].every(i=>a.lo[i]<b.hi[i]&&b.lo[i]<a.hi[i]);
const validColor=x=>typeof x==="string"&&/^#[0-9a-f]{6}$/i.test(x);
function appAttributes(d){
 const a={};
 if(typeof d.use==='string'&&/^[a-z][a-z0-9_ -]{0,46}$/i.test(d.use)&&
    !['building','unknown','yes'].includes(d.use.toLowerCase()))a.use=d.use;
 if(valid(d.floors))a.floors=d.floors;
 if(d.heightProvenance==="overture:height"&&Number.isFinite(d.observedHeight)&&d.observedHeight>=1&&d.observedHeight<=300)a.mappedHeight=d.observedHeight;
 for(const k of ["facadeColor","roofColor"])if(validColor(d[k]))a[k]=d[k];
 for(const k of ["facadeMaterial","roofMaterial"])if(MATERIALS.has(d[k]))a[k]=d[k];
 if(ROOFS.has(d.roofShape)){
  a.roofShape=d.roofShape;
  if(Number.isFinite(d.roofHeight)&&d.roofHeight>.1&&d.roofHeight<=35)a.roofHeight=d.roofHeight;
  if(["along","across"].includes(d.roofOrientation))a.roofOrientation=d.roofOrientation;
  if(Number.isFinite(d.roofDirection)&&d.roofDirection>=0&&d.roofDirection<=360)a.roofDirection=d.roofDirection;
 }
 return a;
}
// A same-footprint copy, never a geometry/photography replacement. Ambiguous
// neighboring footprints or building parts cannot lend their attributes.
export function mergeMappedAppearance(base, alternate, {legacyOpen=false,keepUnmatched=true}={}){
 if(!Array.isArray(base)||!Array.isArray(alternate))return base;
 if(alternate.some(b=>b?.heightProvenance==="plateau:measuredHeight"))return alternate;
 if(!base.some(b=>b?.cityFootprintEvidence===OPEN)&&!legacyOpen)return alternate.length?alternate:base;
 const pool=new Map(),claims=new Map(),used=new Set(),blocked=new Set();
 for(const d of alternate){
  if(!d||typeof d.id!=="string"||!d.id||d.id.length>160||d.minHeight>0||d.minFloor>0||
     !(d.cityFootprintEvidence===OVERTURE||d.heightProvenance==="overture:height"))continue;
  const s=shape(d.ring);if(!s)continue;
  const lo=s.lo.map(x=>Math.floor((x-eps)/12)),hi=s.hi.map(x=>Math.floor((x+eps)/12));
  for(let x=lo[0];x<=hi[0];++x)for(let y=lo[1];y<=hi[1];++y){
   const k=x+","+y;if(!pool.has(k))pool.set(k,[]);pool.get(k).push([d,s]);
  }
 }
 const pairs=base.map(b=>{
  const a=shape(b?.ring);if(!a)return [];
  const lo=a.lo.map(x=>Math.floor(x/12)),hi=a.hi.map(x=>Math.floor(x/12)),seen=new Set(),matches=[];
  for(let x=lo[0];x<=hi[0];++x)for(let y=lo[1];y<=hi[1];++y)for(const [d,s] of pool.get(x+","+y)??[]){
   if(seen.has(d.id))continue;seen.add(d.id);
   if(boundsOverlap(a,s))blocked.add(d.id);
   if(!b||b.heightProvenance||b.observedHeight!=null||b.minHeight>0||b.minFloor>0||(!legacyOpen&&b.cityFootprintEvidence!==OPEN))continue;
   if(Math.hypot(a.centroid[0]-s.centroid[0],a.centroid[1]-s.centroid[1])>eps||
      s.area/a.area<.82||s.area/a.area>1.22||[0,1].some(k=>Math.abs(s.lo[k]-a.lo[k])>eps||Math.abs(s.hi[k]-a.hi[k])>eps)||
      !boundary(a,s)||!boundary(s,a))continue;
   matches.push(d);claims.set(d.id,(claims.get(d.id)??0)+1);
  }
  return matches;
 });
 const rows=base.map((b,i)=>{
  const m=pairs[i];if(m.length!==1||claims.get(m[0].id)!==1)return b;
  const d=m[0],fields=appAttributes(d),supplement={};used.add(d.id);
  for(const [k,v] of Object.entries(fields))if(b[k]==null||b[k]==="")supplement[k]=v;
  if(!Object.keys(supplement).length)return b;
  return {...b,...supplement,cityFootprintEvidence:OPEN,appearanceSourceId:d.id,appearanceProvenance:"overture:same-outline-v1"};
 });
 if(keepUnmatched)for(const d of alternate)if(d?.id&&!blocked.has(d.id)&&!used.has(d.id)&&rows.length<10000)rows.push(d);
 return rows;
}
