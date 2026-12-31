import assert from 'node:assert/strict';
import {sceneInfrastructure} from './scene-infrastructure.mjs';
import {turnPocket} from './turn-pocket-policy.mjs';
import {reservedSpan} from './reserved-span.mjs';
const l=[139.1,35.1],n=[139.101,35.1],r=[139.102,35.1],south=[139.101,35.099],north=[139.101,35.101];
const box=[139.09,35.09,139.11,35.11],base={highway:'primary',oneway:'no',lanes:'5','lanes:forward':'3','lanes:backward':'2','width:carriageway':'16'};
const way=(id,p,ids,t={highway:'secondary'})=>({id:'way/'+id,properties:t,nodeIds:ids,geometry:{type:'LineString',coordinates:p}});
const feature=(side,t={})=>[way(1,[l,n],['100','101'],{...base,...t}),way(2,[n,r],['101','102']),way(3,[n,side==='left'?south:north],['101','103'])];
const take=(side,f,before=[])=>sceneInfrastructure(box,f,{grounds:[]},before,{side,code:side==='left'?'JP':'US'}).marks.filter(x=>x.kind==='white-turn-approach');
for(const [side,direction,index,tag] of [['left','right',2,'through|through|right'],['right','left',0,'left|through|through']]){
 const generated=take(side,feature(side));assert.equal(generated.length,8);
 assert(generated.every(a=>a.direction===direction&&a.laneIndex===index&&a.sourceTag==='turn:lanes=inferred-existing-width'));
 const explicit=take(side,feature(side,{'turn:lanes:forward':tag}));assert.equal(explicit.length,8);
 assert(explicit.every(a=>a.sourceTag==='turn:lanes=dedicated'));
 assert.equal(take(side,feature(side,{'turn:lanes:forward':'through|through|through'})).length,0);
 assert.equal(take(side,feature(side,{'width:carriageway':'8'})).length,0);
 assert.equal(take(side,feature(side,{'turn:lanes:forward:conditional':tag+' @ (Mo)'})).length,0);
 const blocked={id:'relation/1',properties:{type:'restriction',restriction:'no_'+direction+'_turn'},
   members:[{role:'from',type:'way',ref:'1'},{role:'via',type:'node',ref:'101'},{role:'to',type:'way',ref:'3'}]};
 assert.equal(take(side,[...feature(side),blocked]).length,0);
 const elevated=feature(side); elevated[2].properties={highway:'secondary',bridge:'yes',layer:1};
 assert.equal(take(side,elevated).length,0);
 const disconnected=feature(side);disconnected[2].nodeIds=['110','103'];
 assert.equal(take(side,disconnected).length,0);
 const exclusiveTips=explicit.filter(x=>x.id.endsWith('13:1'));assert.equal(exclusiveTips.length,1);
 const pair=exclusiveTips[0].shape;assert(direction==='right'?pair[1][1]<pair[0][1]:pair[1][1]>pair[0][1]);
}
assert.equal(turnPocket({trafficSide:'left',inbound:3,opposite:2,width:16,lead:37,explicit:null,prohibited:false,topologyVerified:true,preferredBranch:true}),null);
console.log('PASS mirrored approach lane and paint, measured width guard, marked priority, forbidden/grade-separated/disconnected turn rejection');

for(const [side,tag] of [['left','through|through|right'],['right','left|through|through']]){
 const divided=feature(side,{oneway:'yes',lanes:'3','lanes:forward':'3','lanes:backward':undefined,'width:carriageway':'10',dual_carriageway:'yes','turn:lanes':tag});
 assert.equal(take(side,divided).length,8);
 delete divided[0].properties['turn:lanes'];
 assert.equal(take(side,divided).length,0);
}
console.log('PASS divided one-way carriageway explicit turn arrows; no inference without opposite lane evidence');
assert.deepEqual(reservedSpan(50,[12,19]),{near:20.5,far:46.5});
assert.equal(reservedSpan(50,[47]),null);
const unit=111195*Math.cos(n[1]*Math.PI/180);
const crossing={id:'known-crossing',kind:'crossing-zebra',shape:[[n[0]-19/unit,n[1]-.00008],[n[0]-19/unit,n[1]+.00008]]};
const stop={id:'known-stop',kind:'stop-line',shape:[[n[0]-12/unit,n[1]-.00006],[n[0]-12/unit,n[1]+.00006]]};
for(const side of ['left','right']){
 const scene=(extra=[])=>sceneInfrastructure(box,feature(side),{grounds:[]},extra,{side,code:side==='left'?'JP':'US'}).marks;
 const baseDiv=scene().filter(m=>m.kind==='white-turn-divider');
 const protectedDiv=scene([crossing,stop]).filter(m=>m.kind==='white-turn-divider');
 assert(baseDiv.length&&protectedDiv.length);
 const near=a=>Math.min(...a.flatMap(m=>m.shape.map(p=>(n[0]-p[0])*unit)));
 assert(near(baseDiv)>7.9&&near(baseDiv)<8.1);
 assert(near(protectedDiv)>=20.49);
 assert(protectedDiv.every(v=>v.shape.every(p=>Math.abs(p[1]-n[1])*111195<8)));
 const shifted=scene([crossing,stop]).filter(m=>m.kind==='white-turn-approach');
 assert(shifted.length&&near(shifted)>21);
}
console.log('PASS dedicated divider in existing width; same-direction marks retained and stand-off from real stop/crossing shapes');