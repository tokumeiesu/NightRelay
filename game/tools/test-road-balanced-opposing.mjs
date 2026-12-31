import assert from 'node:assert/strict';
import {inferBalancedOpposing} from './lane-policy.mjs';
import {carriagewayAttributes,mappedCarriagewayWidth,sectionWidth} from './carriageways.mjs';
import {sceneInfrastructure} from './scene-infrastructure.mjs';
import {trafficJurisdiction} from './traffic-lanes.mjs';
for (const total of [2,4,6,8]) assert.deepEqual(inferBalancedOpposing(total,0,0,true,false),{forward:total/2,backward:total/2});
for (const args of [[5,0,0,true,false],[4,2,0,true,false],[4,0,0,false,false],[4,0,0,true,true],[4,0,0,true,undefined],['4',0,0,true,false]])
 assert.equal(inferBalancedOpposing(...args),null);
const t={highway:'primary',lanes:'4',width:'6','width:carriageway':'14 m'};
assert.equal(mappedCarriagewayWidth(t),14);
assert.equal(sectionWidth({class:'primary',...carriagewayAttributes({tags:t},.5)}),14);
assert.equal(mappedCarriagewayWidth({...t,'width:carriageway':'unknown'}),6);
const a=[13.40,52.50],z=[13.401,52.50], box=[13.35,52.47,13.46,52.56];
const jp={code:'JP',side:'left',source:'fixture'},de={code:'DE',side:'right',source:'fixture'};
function marks(tags,profile){return sceneInfrastructure(box,[{id:'way/101',properties:tags,geometry:{type:'LineString',coordinates:[a,z]}}],{grounds:[]},[],profile).marks}
for(const profile of [jp,de]){
 const m=marks(t,profile);
 assert.deepEqual([...new Set(m.map(x=>x.id.split(':').at(-1)))].sort(),['1','2','3']);
 assert.ok(m.filter(x=>x.kind==='orange-opposing-lane-layout').length>0);
 assert.ok(m.filter(x=>x.kind==='orange-opposing-lane-layout').every(x=>x.id.endsWith(':2')));
 assert.ok(marks({...t,oneway:'yes'},profile).every(x=>x.kind!=='orange-opposing-lane-layout'));
 assert.equal(marks({...t,dual_carriageway:'yes'},profile).length,0);
 assert.equal(marks({...t,lanes:'5'},profile).length,0);
 assert.equal(marks({...t,'lanes:both_ways':'1'},profile).length,0);
 assert.equal(marks({...t,'oneway:conditional':'yes @ (Mo)'},profile).length,0);
}
console.log('PASS: balanced only with two-way evidence; shared width and no false opposing marking');
for(const profile of [jp,de]){
 const test=marks({highway:'trunk',lanes:'4'},profile);
 assert.deepEqual([...new Set(test.map(x=>x.id.split(':').at(-1)))].sort(),['1','2','3']);
 assert.ok(test.some(x=>x.kind==='orange-opposing-lane-layout'));
 assert.equal(marks({highway:'trunk',lanes:'4',motorroad:'yes'},profile).length,0);
 assert.ok(marks({highway:'motorway',lanes:'4'},profile).every(x=>x.kind!=='orange-opposing-lane-layout'));
}
