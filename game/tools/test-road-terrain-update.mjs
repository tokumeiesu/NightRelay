import assert from 'node:assert/strict';
import {bbox,normalizeRoadFixtures} from './road-fixtures.mjs';
import {tileAt} from './import-map.mjs';
import {conditionGround} from './ground-rules.mjs';
import {examineRoadTunnels} from './tunnel-road-audit.mjs';
import {roadParts} from './city-rules.mjs';
const t=tileAt(35.73,139.75),b=bbox(t);
const line=(i,y,tags)=>({id:'way/'+i,properties:tags,geometry:{type:'LineString',coordinates:[[b[0]+.5*(b[2]-b[0]), b[1]+y*(b[3]-b[1])],[b[0]+.51*(b[2]-b[0]),b[1]+y*(b[3]-b[1])]]}});
const fi=normalizeRoadFixtures(t,{features:[line(34,.4,{barrier:'kerb',height:'16 cm'}),line(35,.45,{barrier:'kerb',kerb:'flush'}),line(36,.48,{road_marking:'edge_line',stroke:'solid',colour:'white'}),line(37,.49,{road_marking:'lane_divider',stroke:'solid',colour:'yellow'}),line(38,.55,{highway:'stop'})]});
assert.ok(fi.fixtures.length>=2&&fi.fixtures.every(x=>x.kind==="curb"&&x.heightM===.16));
assert.ok(fi.marks.some(q=>q.kind==='white-edge-solid'&&q.sourceTag.includes('colour=white'))&&fi.marks.some(q=>q.kind==='yellow-lane-solid'&&q.sourceTag.includes('colour=yellow')));
const n=65,size=64,heights=Array(n*n).fill(0),c=32*n+32;heights[c]=1.15;
const roads=[{a:[-18,0],b:[18,0],width:6}],reg={size,terrain:{n,heights},roads};
const sm=conditionGround(reg);
assert.equal(sm.terrain.heights[c],1.15);assert.ok(Math.abs(sm.terrain.collisionHeights[c]-.55)<1e-9);
assert.equal(sm.terrain.conditioning.highOutliers,1);assert.equal(sm.terrain.conditioning.renderAndCollisionShareRepair,true);
assert.equal(conditionGround({...reg,roads:[{...roads[0],bridge:true}]}).terrain.collisionHeights[c],1.15);
assert.equal(conditionGround({...reg,roads:[{...roads[0],tunnel:true}]}).terrain.collisionHeights[c],1.15);
let u=roadParts([[0,0],[10,0],[20,0]],{road_flags:['is_tunnel']}).map(x=>({...x,width:6}));
let l=[...u,{a:[-8,0],b:[0,0],width:6},{a:[20,0],b:[29,0],width:6}];
let f=examineRoadTunnels(l);assert.equal(f.twoApproaches,1);assert.equal(f.openForDriving,0);assert.equal(f.awaitingMeasuredClearance,1);
assert.equal(examineRoadTunnels(l.slice(0,-1)).missingApproach,1);
assert.equal(examineRoadTunnels([{...u[0],tunnelEvidence:undefined}]).unverifiedUnderground,1);
assert.equal(examineRoadTunnels([...l,{...u[0],a:[10,0],b:[14,7]}]).ambiguous,1);
console.log('PASS mapped curb / explicit white lines / road bump with source DEM preserved / genuine tunnel portals not falsely opened');


