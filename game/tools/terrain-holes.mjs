// A real high-relief valley or deep seabed is not a coverage hole. Find broad
// local support around a tiny depression, then require a coarser observation
// from the same source/datum to independently agree with that support.
export const TERRAIN_COVERAGE_VERSION=1;
export function holeCandidates({n,heights},spacing){
 if(!Number.isFinite(spacing)||spacing<1||spacing>100||!Number.isInteger(n)||n<5||n>129||heights.length!==n*n)return [];
 const result=[],gap=Math.max(70,spacing*2.1),band=Math.max(12,spacing*.55);
 for(let y=1;y<n-1;y++)for(let x=1;x<n-1;x++){
  const i=y*n+x,z=heights[i];
  // Fast reject flat/sloped/ordinary cells before the robust neighborhood test.
  if(Math.max(heights[i-1],heights[i+1],heights[i-n],heights[i+n])-z<gap)continue;
  const values=[],sectors=[];
  for(let dy=-2;dy<=2;dy++)for(let dx=-2;dx<=2;dx++){
   if(!(dx||dy)||x+dx<0||y+dy<0||x+dx>=n||y+dy>=n)continue;
   values.push(heights[(y+dy)*n+x+dx]);
   if((!dy&&dx)||(!dx&&dy))sectors.push([dx?dx<0?0:1:dy<0?2:3,heights[(y+dy)*n+x+dx]]);
  }
  values.sort((a,b)=>a-b);
  const median=values[Math.floor(values.length/2)];
  if(median-z<gap||values[3]<median-gap||values.filter(h=>Math.abs(h-median)<=band).length<values.length*.73)continue;
  const directions=new Set(sectors.filter(([,h])=>Math.abs(h-median)<=band).map(([s])=>s));
  if(directions.size!==4)continue; // steep continuous edge is not a local hole
  result.push({i,median,gap,band});
 }
 return result;
}
export function corroborateHoles(terrain,parent,candidates){
 if(parent?.n!==terrain.n||parent.datum!==terrain.datum||!Array.isArray(parent.heights)||parent.heights.length!==terrain.heights.length)return {terrain,changed:0};
 const heights=terrain.heights.slice();let changed=0;
 for(const {i,median,gap,band} of candidates){
  const estimate=parent.heights[i];
  if(!Number.isFinite(estimate)||Math.abs(estimate-median)>band||estimate-heights[i]<gap)continue;
  heights[i]=estimate;++changed;
 }
 return {terrain:changed?{...terrain,heights}:terrain,changed};
}
