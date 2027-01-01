import {directionalLaneEvidence} from './carriageways.mjs';
import {inferBalancedOpposing} from './lane-policy.mjs';
import {continuousDeck} from './bridge-policy.mjs';
const easy=/^(trunk|primary|secondary|tertiary|unclassified|residential)$/;
const key=p=>p.slice(0,2).map(x=>Math.round(x*1e8)).join(':');
const gradeRoad=r=>r.l===0&&easy.test(r.t.highway)&&!r.t.junction&&!['yes','true','1'].includes(String(r.t.dual_carriageway));
const xy=(a,b,m)=>[(b[0]-a[0])*m[0],(b[1]-a[1])*m[1]];
function shapeSignature(r,end){
 const t=r.t;
 if(!easy.test(t.highway)||t.junction||t.lane_markings==='no'||t.motorroad==='yes'||
    ['yes','true','1'].includes(String(t.dual_carriageway))||Object.keys(t).some(k=>/^(lanes|turn:lanes|oneway).*:conditional$/.test(k))||
    t.oneway!=null&&!['no','false','0'].includes(String(t.oneway)))return null;
 const e=directionalLaneEvidence(t);if(e.centre)return null;
 const f=(e.forward&&e.backward)?e:inferBalancedOpposing(e.count,e.forward,e.backward,true,false);
 if(!f||f.forward+f.backward!==e.count)return null;
 const a=end===0?f.forward:f.backward,b=end===0?f.backward:f.forward;
 return a>0&&b>0?[a,b]:null;
}
const sharesRef=(a,b)=>{const x=String(a.ref??'').trim(),y=String(b.ref??'').trim();
 if(x||y)return x.length>0&&x===y;
 const n=String(a.name??'').trim();return n.length>0&&n===String(b.name??'').trim();};
export function bridgedOpposingRoads(roads,M){
 const index=new Map(),results=new Set();
 function entries(r,end){return {r,end,p:end?r.p.at(-1):r.p[0],out:end?r.p.at(-2):r.p[1]};}
 for(const r of roads){
  if(!gradeRoad(r))continue;
  for(const end of [0,1]){
   const v=entries(r,end),k=key(v.p);
   if(!index.has(k))index.set(k,[]);
   const rows=index.get(k);
   if(rows.length<4)rows.push(v);
  }
 }
 for(const r of roads){
  if(r.l<1||String(r.t.bridge??'no')==='no'||!easy.test(r.t.highway))continue;
  const sides=[0,1].map(end=>{
    const tip=entries(r,end),a=xy(tip.p,tip.out,M.m),al=Math.hypot(...a),s=shapeSignature(r,end);
    if(!s||al<1)return [];
    return (index.get(key(tip.p))??[]).map(item=>{
     const b=xy(item.p,item.out,M.m),bl=Math.hypot(...b),o=shapeSignature(item.r,item.end);
     return {sameReference:r.t.highway===item.r.t.highway&&sharesRef(r.t,item.r.t),
      headingDot:bl>=1?Math.min(1,-(a[0]*b[0]+a[1]*b[1])/(al*bl)):0,
      matchingDirections:!!o&&s[0]===o[1]&&s[1]===o[0],atSameEndpoint:key(item.p)===key(tip.p)};
    });
  });
  if(continuousDeck({verifiedBridge:true,grade:r.l,start:sides[0],end:sides[1]}))results.add(r.id);
 }
 return results;
}
