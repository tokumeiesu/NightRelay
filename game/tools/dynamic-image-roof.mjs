// Runtime roof panels clipped to the observed building outline. Overhead
// photo ridges are observations in XY, not a height survey.
const dot=(a,b)=>a[0]*b[0]+a[1]*b[1],sub=(a,b)=>[a[0]-b[0],a[1]-b[1]];
const mix=(a,b,t)=>[a[0]+(b[0]-a[0])*t,a[1]+(b[1]-a[1])*t];
const cross=(a,b,p)=>{const d=sub(b,a),q=sub(p,a);return d[0]*q[1]-d[1]*q[0]};
const len=(a,b)=>Math.hypot(...sub(a,b)),clamp=(x,a,b)=>Math.max(a,Math.min(b,x));
function fraction(a,b,p){const d=sub(b,a);return dot(sub(p,a),d)/Math.max(1e-18,dot(d,d));}
function nearest(a,b,p){return mix(a,b,clamp(fraction(a,b,p),0,1));}
function boundaryDistance(poly,p){return Math.min(...poly.map((a,i)=>len(p,nearest(a,poly[(i+1)%poly.length],p))));}
function inside(poly,p){
 if(boundaryDistance(poly,p)<1.e-8)return true;
 let ok=false;
 for(let i=0,j=poly.length-1;i<poly.length;j=i++){
  const a=poly[i],b=poly[j];
  if((a[1]>p[1])!==(b[1]>p[1])&&p[0]<(b[0]-a[0])*(p[1]-a[1])/(b[1]-a[1])+a[0])ok=!ok;
 }
 return ok;
}
const goodTri=t=>Math.abs(cross(...t))>1.e-11;
function insert(tris,p){
 return tris.flatMap(t=>{
  if(t.some(a=>len(a,p)<1.e-8))return [t];
  const signs=t.map((a,i)=>cross(a,t[(i+1)%3],p));
  if(signs.some(k=>k>1.e-10)&&signs.some(k=>k< -1.e-10))return [t];
  const q=t.map((a,i)=>[a,t[(i+1)%3],p]).filter(goodTri);
  return q.length>=2?q:[t];
 });
}
function constrain(tris,a,b){
 return tris.flatMap(t=>{
  const v=t.map(p=>cross(a,b,p));
  if(!v.some(k=>k>1.e-10)||!v.some(k=>k< -1.e-10))return [t];
  const l=[],r=[];
  for(let i=0;i<3;i++){
   const j=(i+1)%3,h=v[i],n=v[j];
   if(Math.abs(h)<1.e-10){const q=fraction(a,b,t[i]);if(q< -1.e-6||q>1+1.e-6)return [t];}
   if(h>=-1.e-10)l.push(t[i]);
   if(h<=1.e-10)r.push(t[i]);
   if(h*n< -1.e-20){
    const p=mix(t[i],t[j],h/(h-n)),pos=fraction(a,b,p);
    if(pos< -1.e-6||pos>1+1.e-6)return [t];
    l.push(p);r.push(p);
   }
  }
  const q=[l,r].flatMap(x=>x.slice(2).map((p,i)=>[x[0],x[i+1],p])).filter(goodTri);
  return q.length>=2?q:[t];
 });
}

export function dynamicImageRoof(row,sources,span){
 if(!row?.recoveredBuilding||!row.visualOnly||!row.roofImageEvidence||row.observedRoofOnSite||
   /lidar|calibrated|surveyed/i.test(row.roofEvidence??'')||!Array.isArray(row.ring)||!Array.isArray(row.triangles)||
   !Number.isFinite(span)||span<=0||!Number.isFinite(row.height)||row.height<2.6||row.height>18)return null;
 const ring=row.ring,n=ring.length;
 if(n<3||n>32||row.triangles.length%3)return null;
 const sourceArea=Math.abs(ring.reduce((s,p,i)=>s+cross([0,0],p,ring[(i+1)%n]),0))/2;
 if(sourceArea*span*span<14||sourceArea*span*span>920)return null;
 function measures(a,b){
  const L=len(a,b);if(L<.001)return null;
  const u=sub(b,a).map(x=>x/L),v=[-u[1],u[0]];
  const x=ring.map(p=>dot(sub(p,a),u)),y=ring.map(p=>dot(sub(p,a),v));
  const left=-Math.min(...y),right=Math.max(...y),along=Math.max(...x)-Math.min(...x);
  const runs=[.18,.32,.5,.68,.82].map(t=>{
   const q=mix(a,b,t),hits=[];
   for(let i=0;i<n;i++){
    const x=ring[i],y=ring[(i+1)%n],Ax=dot(sub(x,q),u),Ay=dot(sub(y,q),u);
    if(Ax*Ay<0)hits.push(dot(sub(mix(x,y,Ax/(Ax-Ay)),q),v));
   }
   if(!hits.some(k=>k<0)||!hits.some(k=>k>0))return null;
   return [-Math.max(...hits.filter(k=>k<0)),Math.min(...hits.filter(k=>k>0))];
  }).filter(Boolean).filter(([l,r])=>Math.min(l,r)/Math.max(l,r)>.53);
  return {L,u,v,left,right,along,central:runs.length,run:runs.length?Math.min(...runs.map(k=>Math.min(...k))):Math.min(left,right)};
 }
 const input=sources.flatMap(source=>(source.lines??[]).map(k=>({...k,role:source.role,gsd:source.gsd,source:source.source})));
 const supported=[];
 for(const j of input){
  if(j.kind!=='appearance'||!['aerial-ortho','satellite-ortho'].includes(j.role)||!Number.isFinite(j.gsd)||!j.source||j.score<13)continue;
  if(!j.points?.every(p=>p?.length===2&&p.every(Number.isFinite)))continue;
  const [a,b]=j.points,m=measures(a,b);if(!m)continue;
  if(m.L*span<Math.max(2.1,8*j.gsd)||Math.min(m.left,m.right)*span<Math.max(.42,3*j.gsd))continue;
  if([.04,.20,.37,.50,.63,.80,.96].some(t=>!inside(ring,mix(a,b,t))))continue;
  supported.push({...j,a,b,...m});
 }
 const leading=supported.filter(j=>
   j.central>=2 && j.L/j.along>.44 &&
   ring.some((q,i)=>{const p=ring[(i+1)%n],l=len(p,q);return l*span>2.5&&Math.abs(dot(sub(p,q),j.u)/l)>.93;}));
 const principal=leading.sort((a,b)=>b.L-a.L||b.score-a.score)[0];if(!principal)return null;
 const crease=[{a:principal.a,b:principal.b,kind:'ridge',top:1,source:principal}];
 const direction=ring.reduce((s,p,i)=>s+cross([0,0],p,ring[(i+1)%n]),0)>=0?1:-1;
 const recesses=ring.filter((p,i)=>cross(ring[(i+n-1)%n],p,ring[(i+1)%n])*direction< -1.e-10);
 for(const j of supported.sort((a,b)=>b.L-a.L)){
  if(j===principal||crease.length>=4||Math.abs(dot(j.u,principal.u))>.84)continue;
  const da=len(j.a,nearest(principal.a,principal.b,j.a)),db=len(j.b,nearest(principal.a,principal.b,j.b));
  const [near,far]=da<db?[j.a,j.b]:[j.b,j.a];
  const mid=nearest(principal.a,principal.b,near);
  if(len(mid,near)*span>Math.min(.72,Math.max(.26,j.gsd*2))||len(mid,far)*span<2.1)continue;
  const v=recesses.reduce((a,p)=>!a||len(p,far)<len(a,far)?p:a,null);
  const valley=!!v&&len(v,far)*span<Math.min(.65,Math.max(.25,j.gsd*1.6));
  const tip=valley?v:far;
  if(!valley&&boundaryDistance(ring,tip)*span<.35)continue;
  if([.15,.35,.55,.75,.9].some(q=>!inside(ring,mix(mid,tip,q))))continue;
  if(crease.slice(1).some(l=>len(l.b,tip)*span<1.0))continue;
  crease.push({a:mid,b:tip,kind:valley?'valley':'ridge-branch',top:valley?0:1,source:j});
 }
 // Preserve existing survey/shape evidence; only replace an earlier optical
 // hypothesis if the photographs support a genuinely compound ridge graph.
 if(crease.length===1&&row.roofMesh?.rise>0)return null;
 const run=principal.run*span;
 const rise=clamp(run*.44,.42,Math.min(3.40,row.height*.42,row.height-.7));
 const h=p=>Math.max(0,...crease.map(j=>{
  const q=fraction(j.a,j.b,p);
  return q>=-1.e-6&&q<=1+1.e-6&&len(nearest(j.a,j.b,p),p)<1.e-8 ? rise*(1-clamp(q,0,1)*(1-j.top)):0.;
 }));
 let triangles=row.triangles.reduce((m,k,i)=>{if(i%3===0)m.push(row.triangles.slice(i,i+3).map(j=>ring[j]));return m},[]);
 if(triangles.some(t=>t.some(p=>!p)))return null;
 for(const j of crease){triangles=insert(triangles,j.a);triangles=insert(triangles,j.b);}
 for(const j of crease)triangles=constrain(triangles,j.a,j.b);
 if(triangles.length>192||triangles.length<3)return null;
 const made=triangles.map(t=>t.map(p=>[...p,h(p)]));
 const total=triangles.reduce((s,t)=>s+Math.abs(cross(...t))/2,0);
 if(Math.abs(total-sourceArea)>Math.max(sourceArea*1e-6,1.e-9)||!made.some(f=>f.some(x=>x[2]>.35))||
   !made.some(f=>f.some(x=>x[2]===0)&&f.some(x=>x[2]>.35)))return null;
 // Require a mesh edge all along the observed crease, not just raised dots.
 for(const j of crease)for(const t of [.15,.40,.65,.85]){
  const p=mix(j.a,j.b,t);
  if(!triangles.some(f=>f.some((a,i)=>{
   const b=f[(i+1)%3];return len(p,nearest(a,b,p))<1.e-8&&len(a,nearest(j.a,j.b,a))<1.e-8&&len(b,nearest(j.a,j.b,b))<1.e-8;
  })))return null;
 }
 const profiles=ring.map((a,i)=>{
  const b=ring[(i+1)%n],cuts=[0,1];
  for(const t of triangles)for(const p of t){const v=fraction(a,b,p);if(v>1e-8&&v<1-1e-8&&len(nearest(a,b,p),p)<1e-8)cuts.push(v);}
  return cuts.sort((a,b)=>a-b).filter((q,i,v)=>i===0||q-v[i-1]>1e-8).map(q=>[q,h(mix(a,b,q))]);
 });
 return {mesh:{kind:crease.length>1?'dynamic-compound-image-roof':'dynamic-ridge-image-roof',rise,faces:made,profiles,
              inferredSlope:true,creases:crease.map(j=>({kind:j.kind,points:[j.a,j.b]}))},
         credits:[...new Set(crease.map(j=>j.source.source))],roles:[...new Set(crease.map(j=>j.source.role))]};
}
