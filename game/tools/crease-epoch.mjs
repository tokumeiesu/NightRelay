/* Match only an older independently reconstructed face adjoining a current
 * observed edge. A changed roof overlapping an observed XY location cannot
 * be spliced in. No extrapolation, texture transfer or vertex snapping. */
const dot=(a,b)=>a.reduce((s,v,i)=>s+v*b[i],0), sub=(a,b)=>a.map((v,i)=>v-b[i]);
const cross=(a,b)=>[a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]];
const dist=(a,b)=>Math.hypot(...sub(a,b)), tol=.10;
function face(f,span){
 const pts=f.slice(0,3).map(([x,y,z])=>[x*span,y*span,z]);
 const n=cross(sub(pts[1],pts[0]),sub(pts[2],pts[0])),l=Math.hypot(...n);
 if(!Number.isFinite(l)||l<.09||Math.abs(n[2]/l)<.35)return null;
 const normal=n.map(v=>v*Math.sign(n[2])/l);
 return {pts,normal,f};
}
const side=(a,b,q)=>(b[0]-a[0])*(q[1]-a[1])-(b[1]-a[1])*(q[0]-a[0]);
function overlap(a,b){
 // Two convex triangles: a separating edge allows contact along a seam,
 // but an interior overlap at more than 5cm blocks outdated geometry.
 const sep=(v,w)=>v.some((x,i)=>{
  const y=v[(i+1)%3], p=v[(i+2)%3],sgn=Math.sign(side(x,y,p));
  return Math.max(...w.map(t=>sgn*side(x,y,t)))<=.05*Math.hypot(y[0]-x[0],y[1]-x[1]);
 });
 return !(sep(a,b)||sep(b,a));
}
const slots=([a,b])=>Array.from({length:b-a+1},(_,i)=>a+i);
function xyCells(pts){
 const range=k=>[Math.floor(Math.min(...pts.map(v=>v[k]))/2-.06),Math.floor(Math.max(...pts.map(v=>v[k]))/2+.06)];
 return slots(range(0)).flatMap(x=>slots(range(1)).map(y=>x+':'+y));
}
export function historicalFoldFaces(current, olderGroups, span, limit=96){
 const grid=new Map(), currentFaces=current.map(f=>face(f,span)).filter(Boolean);
 const observed=current.filter(f=>!face(f,span)).map(f=>f.slice(0,3).map(([x,y,z])=>[x*span,y*span,z])).filter(pts=>Math.abs(side(...pts))>.03);
 const add=(pts,bucket)=>{for(const k of xyCells(pts)){
  if(!grid.has(k))grid.set(k,{initial:new Set(),older:new Set()});grid.get(k)[bucket].add(pts);
 }};
 for(const pts of observed)add(pts,'initial');
 for(const v of currentFaces)add(v.pts,'initial');
 const points=new Map(currentFaces.map(v=>[v.pts,v.normal]));
 const result=[], counts={matched:0,conflicts:0,ridges:0,valleys:0};
 for(const group of olderGroups){
  for(let i=0;i<group.faces.length&&result.length<limit;i++){
   const old=face(group.faces[i],span);
   if(!old)continue;
   const near=new Set(), earlier=new Set();
   for(const k of xyCells(old.pts))for(const b of [grid.get(k)])if(b){
    for(const p of b.initial)near.add(p);for(const p of b.older)earlier.add(p);
   }
   const same=(p)=>old.pts.every(a=>p.some(b=>dist(a,b)<=tol))&&new Set(old.pts.map(a=>p.findIndex(b=>dist(a,b)<=tol))).size===3;
   if([...near].some(same)){counts.matched++;continue;}
   if([...near,...earlier].some(p=>overlap(old.pts,p))){counts.conflicts++;continue;}
   let hinges=0,kind=null;
   for(const p of near){
    if(!points.has(p))continue;
    const agree=dot(points.get(p),old.normal);
    if(agree<.55||agree>.997)continue;
    for(let j=0;j<3;j++){
     const a=p[j],b=p[(j+1)%3],c=p[(j+2)%3];
     if(dist(a,b)<.43||dist(a,b)>5)continue;
     const x=old.pts.findIndex(q=>dist(q,a)<=tol),y=old.pts.findIndex(q=>dist(q,b)<=tol);
     if(x<0||y<0||x===y)continue;
     const d=old.pts[3-x-y];
     if(side(a,b,c)*side(a,b,d)<-.025&&Math.abs(side(a,b,d))>.09){
      const edgeRise=b[2]-a[2], xy=sub(b,a), along=q=>((q[0]-a[0])*xy[0]+(q[1]-a[1])*xy[1])/(xy[0]**2+xy[1]**2);
      const relief=q=>q[2]-a[2]-edgeRise*along(q);
      const rc=relief(c),rd=relief(d);
      if(rc<-.12&&rd<-.12){hinges++;kind='ridges';}
      if(rc>.12&&rd>.12){hinges++;kind='valleys';}
     }
    }
   }
   if(hinges!==1)continue;
   counts[kind]++;result.push({group,index:i});add(old.pts,'older');
  }
 }
 return {faces:result,...counts};
}
