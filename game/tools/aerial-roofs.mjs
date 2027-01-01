// Photos are licensed strictly by the existing XYZ provider. This module
// only promotes optical roof evidence to a visual, non-colliding hypothesis.
import {triangulate} from './window.mjs';
import {regionalWater} from './water-regional.mjs';
export const PHOTO_ESTIMATE='aerial:roof-estimate', MAPPED_ESTIMATE='overture:roof-height-estimate';
export const OPTICAL_LABEL='Photo or mapped outline / estimated height (visual only)';
const xy=q=>Array.isArray(q)&&q.length===2&&q.every(Number.isFinite);
const bounds=r=>[0,1].flatMap(k=>[Math.min(...r.map(q=>q[k])),Math.max(...r.map(q=>q[k]))]);
const overlap=(a,b)=>a[0]<b[1]&&a[1]>b[0]&&a[2]<b[3]&&a[3]>b[2];
const local=(p,span)=>q=>[q[0]/span+4-p.x%8,q[1]/span+4-p.y%8];
const inside=q=>xy(q)&&q.every(c=>c>=0&&c<=1);
const center=r=>r.reduce((a,q)=>[a[0]+q[0]/r.length,a[1]+q[1]/r.length],[0,0]);
const safeRing=r=>Array.isArray(r)&&r.length>=3&&r.length<=32&&r.every(xy);
const MAPPED_CAP=256,ALL_CAP=MAPPED_CAP+112;
const orient=(a,b,p)=>(b[0]-a[0])*(p[1]-a[1])-(b[1]-a[1])*(p[0]-a[0]);
function strictInside([x,y],ring){
 let inside=false;
 for(let i=0,j=ring.length-1;i<ring.length;j=i++){
  const a=ring[j],b=ring[i];
  if(Math.abs(orient(a,b,[x,y]))<1e-9&&x>=Math.min(a[0],b[0])-1e-8&&x<=Math.max(a[0],b[0])+1e-8&&
     y>=Math.min(a[1],b[1])-1e-8&&y<=Math.max(a[1],b[1])+1e-8)return false;
  if((a[1]>y)!==(b[1]>y)&&x<(b[0]-a[0])*(y-a[1])/(b[1]-a[1])+a[0])inside=!inside;
 }
 return inside;
}
function crosses(a,b,c,d){
 const p=orient(a,b,c),q=orient(a,b,d),r=orient(c,d,a),s=orient(c,d,b);
 return (p>1e-9&&q< -1e-9||q>1e-9&&p< -1e-9)&&
        (r>1e-9&&s< -1e-9||s>1e-9&&r< -1e-9);
}
function ringOverlap(a,b){
 // Shared walls alone do not overlap. Strict crossings or contained points
 // reject partial overlaps; triangle centres also reject identical outlines.
 if(a.some(p=>strictInside(p,b))||b.some(p=>strictInside(p,a)))return true;
 if(a.some((p,i)=>b.some((q,j)=>crosses(p,a[(i+1)%a.length],q,b[(j+1)%b.length]))))return true;
 const hull=triangulate(a.map(p=>p.map(c=>c*512)));
 return !!hull&&hull.triangles.some((ta,i)=>i%3===0&&
  strictInside(center([hull.ring[ta],hull.ring[hull.triangles[i+1]],hull.ring[hull.triangles[i+2]]]).map(v=>v/512),b));
}
const ownedRing=r=>r.every(q=>q.every(v=>Number.isFinite(v)&&v>=-.18&&v<=1.18))&&inside(center(r));
export function isolatedFootprints(p,span,rows,occupied,measuredRaw=[]){
 if(!(span>0))return [];
 const project=local(p,span),out=[];
 const blocker=occupied.filter(b=>safeRing(b?.ring)).map(b=>({box:bounds(b.ring),ring:b.ring}));
 for(const b of measuredRaw)if(b?.observedHeight>=1&&safeRing(b.ring)){
  const ring=b.ring.map(project),box=bounds(ring);
  if(overlap(box,[0,1,0,1]))blocker.push({box,ring});
 }
 // Unknown-height buildings cannot override a known height or an
 // intersection with any known volume from the regional or patch layer.
 for(const row of rows??[]){
  if(row?.observedHeight!=null||row?.heightProvenance||row?.floors>0||row?.minHeight>0||row?.minFloor>0||
     /ruin|construction|demolished|underground|roof.only/i.test(row?.use??'')||!safeRing(row?.ring))continue;
  const hull=triangulate(row.ring);if(!hull)continue;
  const poly={...hull,ring:hull.ring.map(project)};if(!ownedRing(poly.ring))continue;
  const box=bounds(poly.ring);
  if(blocker.some(q=>overlap(box,q.box)&&ringOverlap(poly.ring,q.ring)))continue;
  blocker.push({box,ring:poly.ring});
  out.push({...poly,center:center(poly.ring),id:typeof row.id==='string'?row.id.slice(0,160):undefined,
    facadeColor:row.facadeColor,roofColor:row.roofColor,use:row.use,
    footprintSource:row.footprintSource==='gsi:BldA'?row.footprintSource:undefined});
  if(out.length>=MAPPED_CAP)break;
 }
 return out;
}
export function materializeRoofHypotheses(rows,footprints){
 const out=[],used=new Set();
 if(!Array.isArray(rows))return out;
 for(const e of rows.slice(0,ALL_CAP)){
  const footprintOnly=e?.evidence==='mapped-footprint-height-prior';
  const mapped=footprintOnly||e?.evidence==='mapped-footprint-optical-roof';
  const lidar=mapped&&e?.heightEvidence==='relative-lidar-envelope';
  const single=mapped&&e?.heightEvidence==='single-rpc-outline-estimate';
  if(!e||(!mapped&&e.evidence!=='optical-roof-candidate')||!Number.isFinite(e.height)||
     e.height<(lidar?2.4:single?2.5:3.4)||e.height>(lidar?65:single?26:footprintOnly?9.8:8.4)||
     !footprintOnly&&!/^#[0-9a-f]{6}$/.test(e.tone))continue;
  const f=mapped&&Number.isInteger(e.sourceIndex)&&footprints[e.sourceIndex];
  if(mapped&&(!f||used.has(e.sourceIndex))||!mapped&&(!safeRing(e.ring)||!e.ring.every(inside)))continue;
  const hull=f?null:triangulate(e.ring.map(q=>q.map(v=>v*512)));
  const poly=f||(hull&&{...hull,ring:hull.ring.map(q=>q.map(v=>v/512))});
  if(!poly||!(mapped?ownedRing(poly.ring):poly.ring.every(inside)))continue;
  if(mapped)used.add(e.sourceIndex);
  const b={...poly,center:center(poly.ring),height:e.height,
    provenance:mapped?(poly.footprintSource==='gsi:BldA'?'gsi:roof-height-estimate':MAPPED_ESTIMATE):PHOTO_ESTIMATE,volumeEvidence:e.evidence,
    roofEvidence:e.evidence,visualOnly:true,roofColor:poly.roofColor||e.tone,
    heightEvidence:lidar||single?e.heightEvidence:undefined};
  out.push({building:b,fit:e.fit});
 }
 return out;
}
// Use exact provider rings where affordable. Complex regional shorelines
// are converted to a conservative patch raster, then compact row rectangles.
// A marked cell can contain land, but a provider water cell is never dropped.
const waterLow=-.20,waterHigh=1.20,waterSpan=waterHigh-waterLow;
const waterExtent=[waterLow,waterHigh,waterLow,waterHigh];
const clampWater=(v,l,h)=>Math.max(l,Math.min(h,v));
const boxRing=([l,r,t,b])=>[[l,t],[r,t],[r,b],[l,b],[l,t]];
const hullBounds=ring=>ring.reduce((b,[x,y])=>[Math.min(b[0],x),Math.max(b[1],x),Math.min(b[2],y),Math.max(b[3],y)],[Infinity,-Infinity,Infinity,-Infinity]);
function markWater(mask,n,polygon,budget){
 const shifted=v=>(v-waterLow)*n/waterSpan;
 const rows=Array.from({length:n},()=>[]);
 for(const r of polygon)for(let i=1;i<r.length;i++){
  const [a,b]=[r[i-1],r[i]],x0=shifted(a[0]),y0=shifted(a[1]),x1=shifted(b[0]),y1=shifted(b[1]);
  if(Math.max(y0,y1)<0||Math.min(y0,y1)>n)continue;
  // Interiors use even-odd crossing, preserving actual dry islands. Touch
  // every crossed boundary cell separately, including nearly horizontal edges.
  const start=Math.max(0,Math.floor(Math.min(y0,y1)-1e-7)),stop=Math.min(n-1,Math.floor(Math.max(y0,y1)+1e-7));
  if((budget.left-=stop-start+1)<0)return false;
  if(y0===y1){
   if(Math.max(x0,x1)<0||Math.min(x0,x1)>n)continue;
   for(let row=start;row<=stop;row++)mask.fill(1,row*n+clampWater(Math.floor(Math.min(x0,x1)-1e-7),0,n-1),row*n+clampWater(Math.floor(Math.max(x0,x1)+1e-7),0,n-1)+1);
  }else{
   for(let row=start;row<=stop;row++){
    const t=clampWater((row-y0)/(y1-y0),0,1),b=clampWater((row+1-y0)/(y1-y0),0,1);
    const x=x0+(x1-x0)*t,y=x0+(x1-x0)*b;
    if(Math.max(x,y)>=0&&Math.min(x,y)<=n)mask.fill(1,row*n+clampWater(Math.floor(Math.min(x,y)-1e-7),0,n-1),row*n+clampWater(Math.floor(Math.max(x,y)+1e-7),0,n-1)+1);
    if((y0>row+.5)!==(y1>row+.5))rows[row].push(x0+(x1-x0)*(row+.5-y0)/(y1-y0));
   }
  }
 }
 for(let row=0;row<n;row++){
  const cuts=rows[row].sort((a,b)=>a-b);
  if(cuts.length%2)return false;
  for(let i=0;i<cuts.length;i+=2){
   // Only centre samples; all partly touched cells hit an edge above.
   const l=clampWater(Math.ceil(cuts[i]-.5),0,n),r=clampWater(Math.ceil(cuts[i+1]-.5),0,n);
   if(r>l)mask.fill(1,row*n+l,row*n+r);
  }
 }
 return true;
}
function waterRectangles(mask,n,step){
 const result=[],previous=new Map();
 const wet=(x,y)=>{
  for(let j=y*step;j<(y+1)*step;j++)for(let i=x*step;i<(x+1)*step;i++)if(mask[j*n+i])return true;
  return false;
 };
 const side=n/step,norm=v=>waterLow+v*waterSpan/side;
 for(let y=0;y<side;y++){
  const current=new Set();
  for(let x=0;x<side;){
   if(!wet(x,y)){++x;continue;}
   const l=x;while(x<side&&wet(x,y))++x;
   const id=l+':'+x;current.add(id);
   if(!previous.has(id))previous.set(id,[norm(l),norm(x),norm(y),norm(y+1)]);
   else previous.get(id)[3]=norm(y+1);
  }
  for(const [id,rect] of previous)if(!current.has(id)){result.push(rect);previous.delete(id);}
  if(result.length>384)return null;
 }
 result.push(...previous.values());
 return result.length<=384?result:null;
}
export async function waterMasks(dir,p,t,loadWater=regionalWater){
 try{
  const doc=await loadWater(dir,t,{cli:''});
  if(doc?.schema!==1||doc.tile?.z!==14||doc.tile.x!==t.x||doc.tile.y!==t.y||!Array.isArray(doc.polygons))return {};
  const n=2**17,project=([lon,lat])=>{
   let x=(lon+180)*n/360-p.x;x-=Math.round(x/n)*n;
   const y=(1-Math.asinh(Math.tan(lat*Math.PI/180))/Math.PI)*n/2-p.y;return [x,y];
  },polygons=[],uncertainWater=[];let points=0;
  const ringOK=r=>Array.isArray(r)&&r.length>=4&&r.length<=16000&&r.every(a=>xy(a)&&Math.abs(a[0])<=180&&Math.abs(a[1])<85.052)&&r[0][0]===r.at(-1)[0]&&r[0][1]===r.at(-1)[1];
  function uncertain(b){
   if(!overlap(b,waterExtent))return;
   uncertainWater.push(b.map(v=>clampWater(v,waterLow,waterHigh)));
  }
  for(const row of doc.polygons){
   if(!Array.isArray(row?.rings)||!row.rings.length||!ringOK(row.rings[0]))continue;
   const outer=row.rings[0].map(project),range=hullBounds(outer);
   if(!overlap(range,waterExtent))continue;
   if(row.rings.length>128||row.rings.slice(1).some(r=>!ringOK(r))){uncertain(range);continue;}
   // Interior holes wholly outside this patch cannot clear or fragment water here.
   const holes=row.rings.slice(1).map(r=>r.map(project)).filter(r=>overlap(hullBounds(r),waterExtent));
   const rings=[outer,...holes];
   points+=rings.reduce((m,r)=>m+r.length,0);
   polygons.push({rings,range});
  }
  if(uncertainWater.length>384)return {maskOverflow:true};
  function out(rings){return {water:[...rings,...uncertainWater.map(r=>[boxRing(r)])],...(uncertainWater.length?{uncertainWater}:{})};}
  if(points<=18000&&polygons.length<=64)return out(polygons.map(q=>q.rings));
  const size=256,mask=new Uint8Array(size*size);
  const budget={left:1_500_000};
  for(const {rings,range} of polygons){
   if(budget.left<=0||!markWater(mask,size,rings,budget))uncertain(range);
   if(uncertainWater.length>384)return {maskOverflow:true};
  }
  // Coarsen only when many isolated cells defeat rectangle compression.
  // Every coarser cell is OR of finer cells, so the safety margin only grows.
  for(const step of [1,2,4,8,16]){
   const rectangles=waterRectangles(mask,size,step);
   if(rectangles)return out(rectangles.map(r=>[boxRing(r)]));
  }
  return {maskOverflow:true};
 }catch{return {}}
}
