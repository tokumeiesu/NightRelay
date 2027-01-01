import assert from 'node:assert/strict';
import {connectRoads} from './road-structures.mjs';
import {convert} from './overture.mjs';
import {tileCenter} from './window.mjs';

const tile={x:14553,y:6451,z:14,ix:0,iy:0};
const opts={tiles:[tile],size:2000,width:1};
const road=(a,b,extra={})=>({a,b,width:6,class:'primary',tileSection:0,...extra});
const bridge={bridge:true,level:1};
const bore={tunnel:true,level:-1,tunnelEvidence:'mapped-tunnel-flag'};
const run=roads=>connectRoads(roads,opts);
const near=(a,b)=>assert(Math.abs(a-b)<.002, a+' != '+b);
const ends=(r,field)=>[r[field+'A'],r[field+'B']];
const count=(rows,key)=>rows.flatMap(r=>ends(r,key)).filter(Boolean).length;

{
 const src=[road([0,0],[15,0]),road([15,10],[15,0]),road([15,10],[15,20]),road([15,10],[35,10])];
 const [a,b,c,d]=run(src);
 assert.deepEqual(a.joinB,[-3,3]);assert.deepEqual(b.joinB,[3,-3]);
 near(a.chainB,b.chainB);near(Math.abs(b.chainB-b.chainA),10);
 assert(b.junctionA&&c.junctionA&&d.junctionA);
 assert.equal(src[0].joinB,undefined);
}
{
 const rows=run([road([-120,0],[0,0],bridge),road([120,0],[.012,0],bridge),
  road([0,-140],[0,0],{...bridge,level:2}),road([0,0],[0,140],{...bridge,level:2})]);
 const seam=rows.filter(r=>[r.a,r.b].some(p=>!p[0]&&!p[1]));
 assert.equal(seam.length,4);
 for(const r of seam)near(r.a[0]===0&&r.a[1]===0?r.riseA:r.riseB,5.9*r.level);
 assert.equal(count(rows,'portal'),4);
 assert(rows.some(x=>x.pier&&x.structure==='bridge'));
}
{
 const rows=run([road([0,0],[200,0],bridge),road([60,-50],[60,50])]);
 for(const r of rows.filter(r=>r.pier))assert(Math.abs(r.a[0]+(r.b[0]-r.a[0])*r.pier-60)>4.5);
 const stairs=run([road([0,0],[12,0],{...bridge,class:'steps'}),road([12,0],[40,0],{...bridge,class:'footway'}),road([40,0],[52,0],{...bridge,class:'steps'})]);
 assert(stairs.every(r=>r.structure==='footbridge'&&r.bridge));
 assert(stairs.some(r=>r.class==='steps'&&r.riseB>5&&r.riseA===0));
 assert.equal(count(stairs,'portal'),2);
}
{
 const src=[road([-100,0],[0,0]),road([10,0],[.02,0],bore),road([10,0],[40,0],bore),road([120,0],[40,0])];
 const rows=run([...src,road([16,-40],[16,40])]);
 const tunnel=rows.filter(r=>r.structure==='tunnel');
 assert(tunnel.length>2&&tunnel.every(r=>r.tunnel&&!r.bridge&&r.tunnelGroup.startsWith('14/14553/6451/')));
 assert.equal(new Set(tunnel.map(r=>r.tunnelGroup)).size,1);
 assert.equal(count(tunnel,'portal'),2);assert.equal(count(tunnel,'mouth'),2);
 assert.equal(tunnel.filter(r=>!r.covered).length,2);
 assert(tunnel.filter(r=>r.covered).every(r=>r.riseA===-6&&r.riseB===-6));
 // No inferred opening if evidence, ground contacts, clearance or atomic section is missing.
 for(const unsafe of [
  src.slice(1),[...src,road([-15,-40],[-15,40])],[...src,road([10,0],[10,20])],
  src.map((r,i)=>i===2?{...r,tileSection:1}:r),
  src.map(r=>({...r,tunnelEvidence:undefined})),
  src.map(r=>({...r,a:[r.a[0],999],b:[r.b[0],999]}))
 ])assert(!run(unsafe).some(r=>r.structure==='tunnel'));
}
{
 const p=tileCenter(tile),empty={type:'FeatureCollection',features:[]};
 const feature=(category,flags)=>({geometry:{type:'LineString',coordinates:[[p.lon,p.lat],[p.lon+.001,p.lat]]},
  properties:{subtype:'road',class:category,road_flags:flags}});
 const data=convert(tile,empty,{...empty,features:[feature('footway',[]),feature('steps',['is_bridge']),feature('path',['is_bridge','is_under_construction'])]});
 assert(data.roads.length&&data.roads.every(r=>r.class==='steps'&&r.bridgeEvidence));
}
{
 // Fill the native budget before subdivision. The central tube must still
 // arrive with two mouths and its complete pair of ground approaches.
 const src=[road([-100,0],[0,0]),road([0,0],[40,0],bore),road([40,0],[120,0])].map(r=>({...r,tileSection:4}));
 for(let i=0;i<19997;i++){
  const x=1100+i%140*10,y=Math.floor(i/140)*9-700;
  src.push(road([x,y],[x+9,y],{tileSection:5}));
 }
 const out=connectRoads(src,{tiles:[{...tile,ix:1,iy:1},{...tile,ix:2,iy:1,x:tile.x+1}],width:3,size:2000});
 assert.equal(out.length,20000);
 const tunnel=out.filter(r=>r.structure==='tunnel');
 assert.equal(count(tunnel,'portal'),2);assert.equal(count(tunnel,'mouth'),2);
}
console.log('PASS streamed road joints, layer separation, pier clearance, stairs, mapped tunnel approaches and safe rejection');
