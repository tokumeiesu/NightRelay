// Bounded tunnel entry audit. Topology alone cannot create a road or a
// terrain opening; do not confuse positive preparation with passability.
const point=p=>Array.isArray(p)&&p.length===2&&p.every(Number.isFinite);
const dist=(a,b)=>Math.hypot(b[0]-a[0],b[1]-a[1]);
const key=p=>p.map(v=>Math.round(v*8)).join('/');
const fit=(a,b,c)=>{const u=[b[0]-a[0],b[1]-a[1]],v=[c[0]-b[0],c[1]-b[1]];
 return (u[0]*v[0]+u[1]*v[1]) / Math.max(.01,Math.hypot(...u)*Math.hypot(...v));};
export function examineRoadTunnels(roads){
 const summary={method:'mapped-tunnel-portals-and-collision-readiness-v1',mappedSegments:0,unverifiedUnderground:0,
  candidates:0,twoApproaches:0,missingApproach:0,ambiguous:0,awaitingMeasuredClearance:0,openForDriving:0};
 if(!Array.isArray(roads)||roads.length>50000)return summary;
 const tunnel=[],groups=new Map(),surface=new Map(),accepted=[];
 for(const r of roads){
  if(!point(r?.a)||!point(r?.b)||dist(r.a,r.b)<.3||!Number.isFinite(r.width)||r.width<2.6||r.width>32)continue;
  if(r.tunnel){
   if(r.tunnelEvidence!=='mapped-tunnel-flag'){summary.unverifiedUnderground++;continue;}
   const j=tunnel.length;tunnel.push(r);
   for(const p of [r.a,r.b]){const k=key(p);if(!groups.has(k))groups.set(k,[]);groups.get(k).push(j);}
  }else if(!r.bridge&&!r.level&&!r.junction)for(const p of [r.a,r.b]){
   const k=key(p);if(!surface.has(k))surface.set(k,[]);surface.get(k).push(r);
  }
 }
 summary.mappedSegments=tunnel.length;
 const done=new Set();
 for(let i=0;i<tunnel.length;i++){
  if(done.has(i))continue;
  const todo=[i],vertices=new Map();let branches=false,path=0;const ids=[];
  while(todo.length){
   const j=todo.pop();if(done.has(j))continue;
   done.add(j);ids.push(j);const r=tunnel[j];path+=dist(r.a,r.b);
   for(const p of [r.a,r.b]){
    const k=key(p),q=groups.get(k);vertices.set(k,{p,degree:q.length,ref:r});
    if(q.length>2)branches=true;
    for(const f of q)if(!done.has(f))todo.push(f);
   }
  }
  ++summary.candidates;
  const ends=[...vertices.values()].filter(v=>v.degree===1);
  if(branches||ends.length!==2||path<8.){++summary.ambiguous;continue;}
  const approaching=ends.every(e=>{
   const inner=key(e.ref.a)===key(e.p)?e.ref.b:e.ref.a;
   return (surface.get(key(e.p))??[]).some(q=>{
    const other=key(q.a)===key(e.p)?q.b:q.a;
    return dist(other,e.p)>1.5&&fit(other,e.p,inner)>.65;
   });
  });
  if(!approaching){++summary.missingApproach;continue;}
  ++summary.twoApproaches;
  ++summary.awaitingMeasuredClearance;
    const trace=[];let at=ends[0].p,last=-1;
  for(let i=0;i<ids.length;i++){const choices=groups.get(key(at));const j=choices.find(n=>n!==last);if(j===undefined)break;
   const r=tunnel[j],b=key(at)===key(r.a)?r.b:r.a;trace.push({a:at,b,width:r.width});at=b;last=j;
  }
  if(accepted.length<32)accepted.push({portals:ends.map(e=>e.p),lengthM:Math.round(path*10)/10,trace:trace.length===ids.length&&trace.length<=256?trace:null,
                                      required:['portal-elevation','underpass-floor-and-clearance','both-portal-terrain-cuts','native-driving-collision']});
 }
 return {...summary,awaitingProfiles:accepted};
}
