// Bounded local adaptation of playable terrain. GSI provides true land
// elevations only where covered; missing coastal cells do not mean zero.
// Coarse terrain remains the continuous scene outside the measured surface;
// keep the join visibly/physically continuous and label the mixed reference.
const detail=97, step=detail-1, maxCut=8;
const lerp=(a,b,t)=>a+(b-a)*t;
function surface(g,x,y){
 const n=g.n,i=Math.min(n-2,Math.floor(x)),j=Math.min(n-2,Math.floor(y)),u=x-i,v=y-j,k=j*n+i,a=g.heights;
 return u+v<=1?a[k]+(a[k+1]-a[k])*u+(a[k+n]-a[k])*v:
  a[k+n+1]+(a[k+n]-a[k+n+1])*(1-u)+(a[k+1]-a[k+n+1])*(1-v);
}
export function refineCoastalTerrain(region,entries){
 const terrain=region.terrain,w=region.window?.width;
 if(![1,3].includes(w)||terrain.datum!=='mean-sea-level'||!/Mapzen/i.test(terrain.source)||terrain.n!==1+w*64)return region;
 const local=entries.filter(e=>e.surveyTerrain?.datum==='JGD-orthometric'&&e.surveyTerrain.n===detail&&e.surveyTerrain.heights?.length===detail*detail);
 if(!local.length)return region;
 const n=1+w*step,total=n*n,base=new Float64Array(total),sum=new Float64Array(total),hits=new Uint8Array(total),supported=new Uint8Array(total);
 for(let y=0;y<n;y++)for(let x=0;x<n;x++)base[y*n+x]=surface(terrain,x*2/3,y*2/3);
 for(const e of local){
  const ix=e.tile.dx+Math.floor(w/2),iy=e.tile.dy+Math.floor(w/2);
  if(!Number.isInteger(ix)||!Number.isInteger(iy)||ix<0||ix>=w||iy<0||iy>=w)continue;
  for(let y=0;y<detail;y++)for(let x=0;x<detail;x++){
   const k=(iy*step+y)*n+ix*step+x,h=e.surveyTerrain.heights[y*detail+x];
   if(!Number.isFinite(h)||Math.abs(h-base[k])>maxCut)continue;
   sum[k]+=h;hits[k]++;
  }
 }
 for(let k=0;k<total;k++)supported[k]=Number(hits[k]>0);
 let changed=0,measured=0,maxCorrection=0;
 for(let y=1;y<n-1;y++)for(let x=1;x<n-1;x++){
  const k=y*n+x;if(!supported[k])continue;
  const allNear=[k-1,k+1,k-n,k+n,k-n-1,k-n+1,k+n-1,k+n+1].every(k=>supported[k]);
  const h=lerp(base[k],sum[k]/hits[k],allNear?1:.5),d=Math.abs(h-base[k]);
  if(d>1e-6){base[k]=h;changed++;measured+=Number(allNear);maxCorrection=Math.max(d,maxCorrection);}
 }
 if(!changed)return region;
 return {...region,window:{...region.window,tileGrid:detail},terrain:{...terrain,n,heights:Array.from(base),
  datum:'regional-orthometric-transition',source:terrain.source+' | '+[...new Set(local.map(e=>e.surveyTerrain.source))].join(' | '),
  localRefinement:{version:1,changed,measured,maxCorrectionM:maxCorrection,method:'covered land / blended edges / unchanged outside'}}};
}
