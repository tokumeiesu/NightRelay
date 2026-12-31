
const finite=Number.isFinite;
const distance=(a,b)=>Math.hypot(a[0]-b[0],a[1]-b[1]);
const decimal=p=>Array.isArray(p)&&p.length===2&&p.every(finite);
function terrain(region,p){
 const t=region.terrain,n=t.n,u=(p[0]/region.size+.5)*(n-1),v=(p[1]/region.size+.5)*(n-1);
 if(Math.min(u,v)<0||Math.max(u,v)>=n-1)return NaN;
 const x=Math.floor(u),y=Math.floor(v),a=u-x,b=v-y,i=y*n+x;
 const h=t.heights;
 return a+b<=1?h[i]+a*(h[i+1]-h[i])+b*(h[i+n]-h[i]):h[i+n+1]+(1-a)*(h[i+n]-h[i+n+1])+(1-b)*(h[i+1]-h[i+n+1]);
}
function project(p,a,b){
 const d=[b[0]-a[0],b[1]-a[1]],l=distance(a,b);
 const f=Math.max(0,Math.min(1,((p[0]-a[0])*d[0]+(p[1]-a[1])*d[1])/(l*l)));
 return {fraction:f,gap:distance(p,a.map((v,i)=>v+f*d[i]))};
}
export function prepareTunnelCorridor(region,chain,profile){
 const fail=reason=>({prepared:false,openForDriving:false,reason});
 if(!chain?.trace||!profile?.source||typeof profile.source!=='string'||profile.datum!==region.terrain.datum||!profile.datum||
    profile.source.length>180||!/^(CC BY [34]\.0|CC0 1\.0|Public Domain)$/.test(profile.license??''))return fail('unusable-profile-provenance-or-datum');
 const lines=chain.trace,rows=profile.stations;
 if(!Array.isArray(rows)||rows.length<3||rows.length>256||lines.length>256)return fail('insufficient-or-excess-stations');
 let used=0,previous=-Infinity;const segments=lines.map((r,i)=>{const start=used,len=distance(r.a,r.b);used+=len;return {...r,start,len};});
 const ordered=[];
 for(const [i,s] of rows.entries()){
  if(!decimal(s?.xy)||!finite(s.floor)||!finite(s.clearance)||s.clearance<2.6||s.clearance>12||!finite(s.width)||s.width<2.8||s.width>28)
    return fail('invalid-survey-section');
  let nearest;
  for(const r of segments){const g=project(s.xy,r.a,r.b);if(!nearest||g.gap<nearest.gap)nearest={...g,at:r.start+g.fraction*r.len,roadWidth:r.width};}
  if(!nearest||nearest.gap>1.4||nearest.at<=previous||Math.abs(s.width-nearest.roadWidth)>Math.max(2,nearest.roadWidth*.32))return fail('station-does-not-match-mapped-trace');
  if(i>0){const d=nearest.at-previous;if(d>14||d<.6||Math.abs(s.floor-rows[i-1].floor)/d>.16)return fail('profile-gap-or-incompatible-road-grade');}
  if(nearest.at>7&&nearest.at<used-7){const ground=terrain(region,s.xy);
    if(!finite(ground)||ground<s.floor+s.clearance+.35)return fail('overburden-conflict');}
  previous=nearest.at;ordered.push({...s,at:nearest.at});
 }
 if(ordered[0].at>1||used-ordered.at(-1).at>1)return fail('incomplete-portal-profile');
 if(!profile.verifiedApproachLips)for(const s of [ordered[0],ordered.at(-1)]){
  const ground=terrain(region,s.xy);if(!finite(ground)||Math.abs(ground-s.floor)>1.5)return fail('portal-road-terrain-mismatch');
 }
  const cuts=[],aprons=[];
 // Only a bounded, straight-mouth cut, with the full portal width covered again beyond it.
 for(const list of [ordered,[...ordered].reverse()]){
  const a=list[0],b=list[1],L=distance(a.xy,b.xy),dir=b.xy.map((v,i)=>(v-a.xy[i])/L);
  if(!finite(L)||L<1.6||(!profile.verifiedApproachLips&&Math.abs(terrain(region,a.xy)-a.floor)>.48))return fail("unmatched-mouth-entry-elevation");
  const side=[-dir[1],dir[0]],half=a.width*.5;
  function gradeAt(x){let j=1;while(j<list.length-1&&Math.abs(list[j].at-a.at)<x)j++;const lo=list[j-1],hi=list[j];
   const span=Math.abs(hi.at-lo.at),f=Math.min(1,Math.max(0,(x-Math.abs(lo.at-a.at))/span));
   return {z:lo.floor+f*(hi.floor-lo.floor),c:lo.clearance+f*(hi.clearance-lo.clearance),xy:lo.xy.map((v,i)=>v+(hi.xy[i]-v)*f)};
  }
  function covered(x){const v=gradeAt(x),actual=v.xy;
   const P=a.xy.map((p,i)=>p+dir[i]*x);if(distance(P,actual)>.40)return false;
   return [-half,0,half].every(y=>terrain(region,actual.map((p,i)=>p+side[i]*y))>=v.z+v.c+.24);
  }
  let length=0.;for(let x=1.5;x<=12&&x+2<used*.45;x+=.25){if([0,.5,1.,1.5,2.].every(d=>covered(x+d))){length=x;break;}}
  if(!length)return fail("verified-mouth-cover-transition-missing");
  for(const bld of region.buildings??[]){if(!Array.isArray(bld?.ring))continue;
   let u0=Infinity,u1=-Infinity,v0=Infinity,v1=-Infinity;
   for(const p of bld.ring){if(!decimal(p))return fail("invalid-building-protection-footprint");const d=p.map((x,i)=>x-a.xy[i]),u=d[0]*dir[0]+d[1]*dir[1],v=d[0]*side[0]+d[1]*side[1];
    u0=Math.min(u0,u);u1=Math.max(u1,u);v0=Math.min(v0,v);v1=Math.max(v1,v);}
   if(u0<length+.4&&u1>-.4&&v0<half+.3&&v1>-half-.3)return fail("mouth-intersects-building");
  }
  if(profile.verifiedApproachLips){
   // Grade-match a bounded game apron, not a height shift to the recorded bore.
   const lip=3.3,q=a.xy.map((p,i)=>p-dir[i]*lip),g=terrain(region,q);
   if(!finite(g)||Math.abs(g-a.floor)>lip*.145)return fail("real-approach-apron-grade-unresolved");
   const Supports=[-half*.52,0,half*.52].map(t=>terrain(region,q.map((p,i)=>p+t*side[i])));
   if(Supports.some(v=>!finite(v)||Math.abs(v-g)>.36))return fail("real-approach-crossfall-unresolved");
   const corners=[1,-1].map(sign=>{const v=q.map((p,i)=>p+side[i]*half*sign);const H=terrain(region,v);return [...v,H];});
   if(corners.some(v=>!finite(v[2])||Math.abs(v[2]-g)>.60))return fail("real-approach-edge-unresolved");
   aprons.push(corners);cuts.push({origin:q,direction:dir,length:length+lip,half});
  }else cuts.push({origin:a.xy,direction:dir,length,half});
 }
 const sections=ordered.map((s,i)=>{
  const a=ordered[Math.max(0,i-1)].xy,b=ordered[Math.min(ordered.length-1,i+1)].xy,d=distance(a,b),w=s.width*.5;
  const lateral=[-(b[1]-a[1])/d*w,(b[0]-a[0])/d*w];
  return [1,-1].flatMap(sign=>[s.floor,s.floor+s.clearance].map(z=>[s.xy[0]+sign*lateral[0],s.xy[1]+sign*lateral[1],z]));
 });
 const floor=[],lining=[];
 for(let i=1;i<sections.length;i++){
  const a=sections[i-1],b=sections[i];
  floor.push([a[0],b[0],b[2]],[a[0],b[2],a[2]]);
  for(const [l,r] of [[0,1],[1,3],[3,2]])lining.push([a[l],a[r],b[r]],[a[l],b[r],b[l]]);
 }
 if(aprons.length===2){
   const A=aprons[0],B=aprons[1],L=sections[0],R=sections.at(-1);
   floor.unshift([A[0],L[0],L[2]],[A[0],L[2],A[1]]);
   floor.push([R[0],B[1],B[0]],[R[0],B[0],R[2]]);
 }
 // These are closed side/ceiling surfaces, not an Unreal collision receipt.
 // Terrain around portals is unchanged until the runtime can cut and ray-test it.
 return {prepared:true,openForDriving:false,reason:'native-mouth-candidates-unverified-drive',source:profile.source,datum:profile.datum,
  floor,lining,cuts,portals:[sections[0],sections.at(-1)]};
}

