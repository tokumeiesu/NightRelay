import {prepareTunnelCorridor} from './tunnel-corridor.mjs';
import {examineRoadTunnels} from './tunnel-road-audit.mjs';
// Keep source terrain intact. Only bounded, local collision repairs on known roads.
// This is a coarse DEM artifact heuristic, not a reconstruction of surveyed road elevation.
const clamp=(v,a,b)=>Math.max(a,Math.min(b,v));
export const MAX_REPAIR_METERS=.35;
export const MAX_HIGH_OUTLIER_REPAIR_METERS=.60;
export function conditionGround(region){
 const {n,heights}=region.terrain,step=region.size/(n-1),half=region.size/2;
 if(!Number.isInteger(n)||n<3||!Number.isFinite(step)||step<=0||heights.length!==n*n||!heights.every(Number.isFinite))throw Error('Invalid source terrain');
 const raw=Float64Array.from(heights),out=Array.from(raw),visited=new Uint8Array(raw.length),protectedCells=new Uint8Array(raw.length);let visits=0,changed=0,highOutliers=0;const budget=1_500_000;
 // Conservative guard: preserve cells near measured building footprints and
 // grade-separated structures, even when a ground-level road crosses them.
 // Bounds are deliberately conservative; no building geometry is generated.
 let protectionComplete=true;
 const protect=(minX,minY,maxX,maxY)=>{
  if(![minX,minY,maxX,maxY].every(Number.isFinite)){protectionComplete=false;return;}
  const i0=Math.max(0,Math.ceil((minX+half)/step)),i1=Math.min(n-1,Math.floor((maxX+half)/step));
  const j0=Math.max(0,Math.ceil((minY+half)/step)),j1=Math.min(n-1,Math.floor((maxY+half)/step));
  for(let j=j0;j<=j1;j++)for(let i=i0;i<=i1;i++){if(++visits>budget){protectionComplete=false;return;}protectedCells[j*n+i]=1;}
 };
 for(const b of region.buildings??[]){if(!protectionComplete)break;const ring=b.ring;if(!Array.isArray(ring)||ring.length<3||ring.length>2000){protectionComplete=false;break;}let x0=Infinity,y0=Infinity,x1=-Infinity,y1=-Infinity;for(const p of ring){if(!Array.isArray(p)||p.length!==2||!p.every(Number.isFinite)){protectionComplete=false;break;}x0=Math.min(x0,p[0]);y0=Math.min(y0,p[1]);x1=Math.max(x1,p[0]);y1=Math.max(y1,p[1]);}if(protectionComplete)protect(x0-step*.5,y0-step*.5,x1+step*.5,y1+step*.5);}
 for(const r of region.roads??[]){if(!protectionComplete)break;if(!(r.bridge||r.tunnel||r.level||r.junction))continue;const a=r.a,b=r.b;if(!Array.isArray(a)||!Array.isArray(b)||a.length!==2||b.length!==2||!a.every(Number.isFinite)||!b.every(Number.isFinite)||!Number.isFinite(r.width)){protectionComplete=false;break;}const pad=clamp(r.width/2,1,12)+step*.5;protect(Math.min(a[0],b[0])-pad,Math.min(a[1],b[1])-pad,Math.max(a[0],b[0])+pad,Math.max(a[1],b[1])+pad);}

 for(const r of region.roads??[]){if(!protectionComplete||visits>=budget)break;if(r.bridge||r.tunnel||r.level||r.junction)continue;
  const [a,b]=[r.a,r.b];if(!Array.isArray(a)||!Array.isArray(b)||!a.every(Number.isFinite)||!b.every(Number.isFinite))continue;
  const dx=b[0]-a[0],dy=b[1]-a[1],len=Math.hypot(dx,dy);if(len<1||!Number.isFinite(r.width))continue;
  const radius=clamp(r.width/2,1,12);
  const i0=Math.max(1,Math.ceil((Math.min(a[0],b[0])-radius+half)/step)),i1=Math.min(n-2,Math.floor((Math.max(a[0],b[0])+radius+half)/step));
  const j0=Math.max(1,Math.ceil((Math.min(a[1],b[1])-radius+half)/step)),j1=Math.min(n-2,Math.floor((Math.max(a[1],b[1])+radius+half)/step));
  for(let j=j0;j<=j1&&visits<budget;j++)for(let i=i0;i<=i1&&visits<budget;i++){visits++;const k=j*n+i;if(visited[k]||protectedCells[k])continue;const x=i*step-half,y=j*step-half,t=clamp(((x-a[0])*dx+(y-a[1])*dy)/(len*len),0,1);if(Math.hypot(x-a[0]-t*dx,y-a[1]-t*dy)>radius)continue;visited[k]=1;
   const h=raw[k],neighbors=[raw[k-1],raw[k+1],raw[k-n],raw[k+n]];
   // Preserve slopes, ridges, cliffs and real grade changes; only isolated extrema.
   const flat=Math.max(...neighbors)-Math.min(...neighbors)<=.4;
   const axisX=(neighbors[0]+neighbors[1])/2,axisY=(neighbors[2]+neighbors[3])/2;
   // On a gentle planar grade, opposing pairs agree even when adjacent elevations differ.
   // Reject bends/ridges and steep slopes; the repair is a bounded residual, not road flattening.
   if(!flat&&(Math.abs(axisX-axisY)>.12||Math.abs(neighbors[1]-neighbors[0])>step*.24||Math.abs(neighbors[3]-neighbors[2])>step*.24))continue;
   const target=(axisX+axisY)/2,delta=target-h;
   const support=neighbors.concat([raw[k-n-1],raw[k-n+1],raw[k+n-1],raw[k+n+1]]);
   if(delta<-.70&&delta>=-1.45&&flat&&Math.max(...support)-Math.min(...support)<=.40&&h>Math.max(...support)+.7){
    out[k]=h-Math.min(MAX_HIGH_OUTLIER_REPAIR_METERS,-delta);++changed;++highOutliers;continue;
   }
   if(Math.abs(delta)<.12||Math.abs(delta)>.7||(flat&&!(h>Math.max(...neighbors)||h<Math.min(...neighbors))))continue;
   out[k]=h+clamp(delta,-MAX_REPAIR_METERS,MAX_REPAIR_METERS);changed++;
  }
 }
 const audit=examineRoadTunnels(region.roads),profiles=Array.isArray(region.tunnelProfiles)?region.tunnelProfiles.slice(0,16):[];
 const preparations=[];for(const chain of audit.awaitingProfiles??[]){
  const same=(a,b)=>Array.isArray(a)&&Array.isArray(b)&&Math.hypot(a[0]-b[0],a[1]-b[1])<1.5;
  const profile=profiles.find(p=>p?.portals?.length===2&&same(p.portals[0],chain.portals[0])&&same(p.portals[1],chain.portals[1]));
  if(profile)preparations.push(prepareTunnelCorridor(region,chain,profile));
 }
 return {...region,tunnelRoadAudit:{...audit,preparations,corridorsPrepared:preparations.filter(p=>p.prepared).length},terrain:{...region.terrain,heights:Array.from(raw),collisionHeights:out,conditioning:{version:3,changed,highOutliers,visits,maxCutFillMeters:MAX_HIGH_OUTLIER_REPAIR_METERS,outerBoundaryPreserved:true,sourceTerrainUnchanged:true,renderAndCollisionShareRepair:true,method:'ground-road-isolated-extrema',protectionComplete,protectedCells:protectedCells.reduce((sum,v)=>sum+v,0)}}};
}
