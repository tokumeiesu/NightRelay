// Convert image-cut planar patches into independent, supported tilted roof
// regions. The shadow only sets the relative datum; plane slopes need XYZ observations.
const cross=(a,b,c)=>(b[0]-a[0])*(c[1]-a[1])-(b[1]-a[1])*(c[0]-a[0]);
const inside=(p,t)=>{const v=t.map((a,i)=>cross(a,t[(i+1)%3],p));return v.every(x=>x>=-1e-9)||v.every(x=>x<=1e-9);};
const key=p=>p.slice(0,2).map(x=>x.toFixed(7)).join('/');
const finite=Number.isFinite;
function affine(samples,anchor){
 // Least squares in locally-centred metres avoids normal-equation blow-up.
 let X=0,Y=0,D=0,Q=0,R=0,H=0,C=0,U=0,V=0;
 for(const q of samples){const x=q[0]-anchor[0],y=q[1]-anchor[1],z=q[2];X+=x;Y+=y;H+=z;D+=x*x;Q+=x*y;R+=y*y;U+=x*z;V+=y*z;C++;}
 D-=X*X/C;Q-=X*Y/C;R-=Y*Y/C;U-=X*H/C;V-=Y*H/C;
 const det=D*R-Q*Q;if(det<.04||Math.min(D,R)<.35)return null;
 const a=(U*R-V*Q)/det,b=(V*D-U*Q)/det;
 return {a,b,z:q=>H/C+a*(q[0]-anchor[0]-X/C)+b*(q[1]-anchor[1]-Y/C)};
}
export function foldsFromSupportedPlanes(row,scene,span){
 if(row?.roofMesh?.boundaryPartitionOnly!==true||row.heightEvidence!=='cast-shadow-estimate'||
    !Array.isArray(row.ring)||!(span>0)||!Array.isArray(scene?.faces))return null;
 const F=row.roofMesh.faces;if(F.length<2||F.length>180)return null;
 const blocked=new Set(scene.reviewSurfaceEvidence?.inferred??[]);
 const roofPoints=new Map();
 for(const [i,f] of scene.faces.entries()){
  if(blocked.has(i)||!Array.isArray(f)||f.length<3)continue;
  const tri=f.slice(0,3);
  if(tri.some(v=>!v?.slice(0,3).every(finite)))continue;
  // Real roof fits cannot be driven by nearly vertical walls or giant triangles.
  const area=Math.abs(cross(...tri))*span*span/2;
  const l=Math.max(...tri.map((a,j)=>Math.hypot(a[0]-tri[(j+1)%3][0],a[1]-tri[(j+1)%3][1])*span));
  const height=Math.max(...tri.map(v=>v[2]))-Math.min(...tri.map(v=>v[2]));
  if(area<.02||l>13||height>l*.88)continue;
  for(const v of tri)roofPoints.set(key(v),v);
 }
 if(roofPoints.size<14)return null;
 const planes=[];
 for(const tri of F){
  const a=tri[0],z=[...roofPoints.values()].filter(p=>inside(p,tri)).slice(0,70).map(p=>[p[0]*span,p[1]*span,p[2]]);
  if(z.length<6)return null; // leave unobserved roof pieces alone rather than raise a guess
  const w=z.sort((a,b)=>a[0]-b[0]||a[1]-b[1]);
  const train=w.filter((_,i)=>i%4!==3), verify=w.filter((_,i)=>i%4===3);
  if(train.length<4||!verify.length)return null;
  const plane=affine(train,[a[0]*span,a[1]*span]);
  if(!plane||Math.hypot(plane.a,plane.b)>1.15||
      verify.some(p=>Math.abs(plane.z(p)-p[2])>.8)||train.some(p=>Math.abs(plane.z(p)-p[2])>.95))return null;
  planes.push(plane);
 }
 if(!planes.some((p,i)=>planes.slice(i+1).some(q=>Math.hypot(p.a-q.a,p.b-q.b)>.17)))return null; // pure appearance cut
 const verts=new Map();
 for(const [i,tri] of F.entries())for(const v of tri){
  const k=key(v),list=verts.get(k)??[];list.push(planes[i].z([v[0]*span,v[1]*span]));
  verts.set(k,list);
 }
 if([...verts.values()].some(a=>Math.max(...a)-Math.min(...a)>.65))return null; // no floating seam
 const z=new Map([...verts].map(([k,v])=>[k,v.reduce((a,b)=>a+b)/v.length]));
 const low=Math.min(...z.values()),high=Math.max(...z.values()),rise=high-low;
 // Using the independently matched eave as the origin: roof truss height is relative,
 // not a replacement for a measured survey/elevation frame.
 if(rise<.24||rise>7.5||row.height+rise>160)return null;
 const faces=F.map(t=>t.map(v=>[v[0],v[1],z.get(key(v))-low]));
 const pieces=[...new Map(F.flat().map(v=>[key(v),v])).values()];
 const profiles=row.ring.map((a,i)=>{
  const b=row.ring[(i+1)%row.ring.length],dx=b[0]-a[0],dy=b[1]-a[1],ls=dx*dx+dy*dy;
  if(ls<1e-10)return [];
  return pieces.flatMap(p=>{
   const u=((p[0]-a[0])*dx+(p[1]-a[1])*dy)/ls;
   return u>=-1e-6&&u<=1+1e-6&&Math.abs(cross(a,b,p))/Math.sqrt(ls)<2e-7?[[Math.max(0,Math.min(1,u)),z.get(key(p))-low]]:[];
  }).sort((a,b)=>a[0]-b[0]);
 });
 if(profiles.some(q=>q.length<2||q.length>32||q[0][0]>1e-6||q.at(-1)[0]<1-1e-6||q.some((v,i)=>i&&v[0]-q[i-1][0]<1e-7)))return null;
 const anchors=(row.shadowHeight?.measurements??[]).flatMap(m=>{
  if(!Number.isInteger(m?.edge)||!profiles[m.edge]||!finite(m.height))return [];
  const profile=profiles[m.edge];let after=profile.findIndex(p=>p[0]>=.5);
  if(after<=0)return [];
  const a=profile[after-1],b=profile[after];
  const local=a[1]+(b[1]-a[1])*(.5-a[0])/(b[0]-a[0]);
  return [m.height-local];
 }).sort((a,b)=>a-b);
 if(!anchors.length||anchors.at(-1)-anchors[0]>Math.max(1,.22*row.height))return null;
 const floor=anchors[Math.floor((anchors.length-1)/2)],peakM=floor+rise;
 if(floor<1.5||peakM>160)return null;
 return {rise,faces,profiles,boundaryPartitionOnly:false,planeCount:planes.length,peakM};
}
