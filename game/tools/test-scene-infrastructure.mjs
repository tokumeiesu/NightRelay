import {laneCount,sectionWidth} from './carriageways.mjs';
import assert from 'node:assert/strict';
import {sceneInfrastructure} from './scene-infrastructure.mjs';
import {trafficJurisdiction} from './traffic-lanes.mjs';
const P=(id,t,x,y)=>({id:'node/'+id,properties:t,geometry:{type:'Point',coordinates:[x,y]}});
const W=(id,t,a,b)=>({id:'way/'+id,properties:t,geometry:{type:'LineString',coordinates:[a,b]}});
const b=[13.35,52.47,13.46,52.56],a=[13.40,52.50],z=[13.401,52.50];
const lng=(p,x)=>[p[0],p[1]+x];
const moves=[
 W(1,{highway:'primary',width:'10',lanes:'4','lanes:forward':'2','lanes:backward':'2','destination:forward':'Alexanderplatz','destination:ref:forward':'B 2'},a,z),
 W(2,{railway:'light_rail',gauge:'1000',electrified:'contact_line'},lng(a,.000012),lng(z,.000012)),
 W(3,{railway:'tram',segregated:'yes',surface:'grass'},lng(a,.000023),lng(z,.000023)),
 W(4,{railway:'light_rail'},lng(a,.000090),lng(z,.000090)),
 W(5,{railway:'subway',tunnel:'yes',layer:'-1'},a,z),
 W(6,{railway:'subway',bridge:'yes',layer:'2'},a,z),
 W(7,{railway:'tram'},[13.4005,52.4999],[13.4005,52.5001]),
 P(1,{highway:'bus_stop',name:'Rotes Rathaus'},13.4003,52.50015),
 P(2,{railway:'tram_stop',name:'S+U Alexanderplatz'},13.4006,52.50005),
 P(3,{public_transport:'stop_position',tram:'yes',name:'S+U Alexanderplatz'},13.4006,52.50),
 P(4,{railway:'station',subway:'yes',location:'underground',name:'Underground'},13.4005,52.50005),
 W(9,{highway:'primary',destination:'Both ways unassigned'},a,z),
 W(11,{highway:'primary',lanes:'4',oneway:'true'},lng(a,.002),lng(z,.002)),
 W(10,{highway:'primary',width:'8',lanes:'2',lane_markings:'no'},lng(a,.001),lng(z,.001))];
function calc(profile){return sceneInfrastructure(b,moves,{grounds:[]},[],profile);}
const de=trafficJurisdiction([13.413,52.521]),jp=trafficJurisdiction([139.745,35.700]),gb=trafficJurisdiction([-.126,51.506]),us=trafficJurisdiction([-74.,40.729]);
assert.deepEqual([de,jp,gb,us],[{side:'right',code:'DE'},{side:'left',code:'JP'},{side:'left',code:'GB'},{side:'right',code:'US'}]);
const {fixtures,marks}=calc(de);
const rows=id=>fixtures.filter(r=>r.id.startsWith('osm:w'+id+':'));
assert.ok(rows(2).length>1&&rows(2).every(f=>f.kind==='tram-flush'&&f.embeddedEvidence==='inside-mapped-pavement'&&f.wire&&f.gaugeMM===1000));
for(const id of [3,4,6,7])assert.ok(rows(id).length>0&&rows(id).every(f=>f.kind==='railway'),String(id));
assert.equal(rows(5).length,0);assert.equal(rows(9).length,0);
assert.equal(fixtures.filter(x=>x.use?.startsWith('transit:')).length,2);
const sign=rows(1)[0];
assert.deepEqual([sign.label,sign.color,sign.side],['B 2 Alexanderplatz','yellow','right']);
const jpSign=calc(jp).fixtures.find(x=>x.use==='destination');
assert.deepEqual([jpSign.color,jpSign.side],['blue','left']);
assert.ok(marks.length>0&&marks.every(x=>!x.id.startsWith('osm:w10:')));
for(const profile of [de,jp,gb,us]){
 const test=calc(profile).marks;
 const twoWay=test.filter(x=>x.id.startsWith('osm:w1:'));
 const oneWay=test.filter(x=>x.id.startsWith('osm:w11:'));
 assert.ok(twoWay.some(x=>x.kind==='orange-opposing-lane-layout'));
 assert.ok(twoWay.some(x=>x.kind==='white-lane-layout'));
 assert.ok(twoWay.filter(x=>x.kind==='orange-opposing-lane-layout').every(x=>x.id.endsWith(':2')));
 assert.ok(oneWay.length>0&&oneWay.every(x=>x.kind==='white-lane-layout'));
}
console.log('PASS: global jurisdiction JP/DE/GB/US; LRT inside/adjacent, tram segregation/perpendicular; visible only railway; signed directions and traffic marks; true non-scheduled stops.');


const stale={highway:'primary',width:'5',lanes:'1','lanes:forward':'2','lanes:backward':'2','turn:lanes:forward':'through|through|right'};
assert.equal(laneCount(stale),5);
assert.equal(sectionWidth({class:'primary',mappedLanes:5,mappedWidth:5}),16.22);
for(const [profile,split] of [[de,3],[jp,2]]){
 const painted=sceneInfrastructure(b,[W(50,stale,a,z)],{grounds:[]},[],profile).marks;
 assert.equal(new Set(painted.map(x=>x.id.split(':').at(-1))).size,4);
 assert.ok(painted.some(x=>x.kind==='orange-opposing-lane-layout'));
 assert.ok(painted.filter(x=>x.kind==='orange-opposing-lane-layout').every(x=>x.id.endsWith(':'+split)));
 const guard=sceneInfrastructure(b,[W(51,{...stale,'turn:lanes:forward:conditional':'right @ (Mo)'},a,z)],{grounds:[]},[],profile).marks;
 assert.equal(guard.length,0);
}
console.log('PASS: shared carriageway width/count, 2+2+right and directional boundary in LHT/RHT.');

const fixtureWay=W(79,{highway:'primary',width:'12',lanes:'4','lanes:forward':'2','lanes:backward':'2'},a,z);
const paints=(geo)=>sceneInfrastructure(b,[fixtureWay],{grounds:[]},geo,de).marks;
const mapped=(geometry)=>({kind:'white-lane',shape:geometry});
assert.ok(paints([mapped([lng(a,.000027),lng(z,.000027)])]).some(row=>row.kind==='orange-opposing-lane-layout'));
assert.ok(!paints([mapped([a,z])]).some(row=>row.kind==='orange-opposing-lane-layout'));
assert.ok(paints([mapped([[13.4005,52.4999],[13.4005,52.5001]])]).some(row=>row.kind==='orange-opposing-lane-layout'));
