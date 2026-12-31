import assert from 'node:assert/strict';
import {waterMasks} from './aerial-roofs.mjs';
const p={z:17,x:112807,y:52863},t={z:14,x:p.x>>3,y:p.y>>3};
function convert(p,x,y){
 const n=2**17;return [((p.x+x)/n*360+360)%360-180,Math.atan(Math.sinh(Math.PI*(1-2*(p.y+y)/n)))*180/Math.PI];
}
function rect(p,l,r,t,b,k=1){
 const v=[[l,t],[r,t],[r,b],[l,b]],a=[];
 for(let s=0;s<4;s++)for(let i=0;i<k;i++){
  const [x,y]=v[s],[u,w]=v[(s+1)%4],f=i/k;
  a.push(convert(p,x+(u-x)*f,y+(w-y)*f));
 }
 return [...a,a[0]];
}
function shapeHit(p,r){
 let got=false;
 for(let i=0,j=r.length-1;i<r.length;j=i++){
  if((r[i][1]>p[1])!==(r[j][1]>p[1])&&p[0]<(r[j][0]-r[i][0])*(p[1]-r[i][1])/(r[j][1]-r[i][1])+r[i][0])got=!got;
 }
 return got;
}
const wet=(state,x,y)=>state.water.some(([r,...holes])=>shapeHit([x,y],r)&&!holes.some(h=>shapeHit([x,y],h)));
const provider=(polygons,tile=t)=>async(_dir,requested,{cli})=>{
 assert.deepEqual(requested,tile);assert.equal(cli,'');return {schema:1,tile,polygons};
};
const read=(polygons)=>waterMasks('/not-used',p,t,provider(polygons));
const coast=[{rings:[rect(p,-3,.49,-2,3,2750),rect(p,.18,.37,.30,.66)]},{rings:[rect(p,.83,3,-3,2,2750)]}];
const start=performance.now(),fixed=await read(coast);
assert((coast[0].rings[0].length+coast[1].rings[0].length)>18000,'legacy budget regression');
assert(!fixed.maskOverflow&&fixed.water.length>0&&fixed.water.length<=384);
assert(wet(fixed,.09,.5)&&wet(fixed,.48,.5)&&wet(fixed,.92,.5)&&wet(fixed,-.15,.55),'near shore and outside-drawable collar stay excluded');
assert(!wet(fixed,.25,.5)&&!wet(fixed,.68,.5),'verified dry island and roof area remain usable');
for(let y=.015;y<1;y+=.031)for(let x=.015;x<1;x+=.031){
 const expected=x<.49&&!(x>.18&&x<.37&&y>.30&&y<.66)||x>.83;
 if(expected)assert(wet(fixed,x,y),'the compressed mask must never clear a verified water sample');
}
const pools=Array.from({length:90},(_,i)=>{
 const x=.04+i%10*.085,y=.05+Math.floor(i/10)*.071;
 return {x,y,rings:[rect(p,x-.001,x+.001,y-.001,y+.001)]};
});
const filtered=await read([...pools,{rings:[rect(p,2,3,-.9,.4,3800)]}]);
assert(!filtered.maskOverflow&&pools.every(({x,y})=>wet(filtered,x,y)));
assert(!wet(filtered,.94,.88),'many tiny exclusions do not blank a patch');
const malformed=rect(p,.54,.62,.22,.45);
const localized=await read([{rings:[malformed,rect(p,.56,.59,.28,.4).slice(0,-1)]}]);
assert.equal(localized.uncertainWater.length,1);
assert(wet(localized,.57,.33)&&!wet(localized,.3,.6),'invalid hole keeps its source bounds closed, not the rest of the patch');
const dateLine={z:17,x:0,y:52863},datet={z:14,x:0,y:dateLine.y>>3};
const cross=await waterMasks('/not-used',dateLine,datet,provider([{rings:[rect(dateLine,-.3,.28,.2,.8)]}],datet));
assert(wet(cross,.24,.5)&&!wet(cross,.5,.5),'exact dateline longitude wrap');
console.log('PASS coast + dry island + 90 tiny pools + localized invalid hole + dateline; complex mask rectangles=%d, local duration=%dms',fixed.water.length,Math.round(performance.now()-start));
