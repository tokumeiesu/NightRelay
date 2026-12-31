import assert from 'node:assert/strict';
import {tileAt} from './import-map.mjs';
import {highwayCorridors} from './highway-access.mjs';
import {normalizeRoadFixtures} from './road-fixtures.mjs';
import {decodeRoadXML} from './road-osm-xml.mjs';
const t=tileAt(35.7034,139.744),x=139.744,y=35.7034;
const q=(e,n=0)=>[x+e*.00001,y+n*.00001];
const way=(id,loc,tags,refs)=>({id:'way/'+id,geometry:{type:'LineString',coordinates:loc},properties:tags,nodeIds:refs});
const n=(id,coord,z)=>({id:'node/'+id,geometry:{type:'Point',coordinates:coord},properties:z});
const data=[
 way(1,[q(-30),q(-15),q(15),q(40)],{highway:'motorway',oneway:'yes',lanes:'2',ref:'R'},['1','2','6','7']),
 way(2,[q(-15),q(-10,6),q(-5,10)],{highway:'motorway_link',oneway:'yes'},['2','3','4']),
 way(3,[q(-5,10),q(3,12),q(8,10)],{highway:'service',oneway:'yes'},['4','20','5']),
 way(4,[q(8,10),q(11,3),q(15)],{highway:'motorway_link',oneway:'yes'},['5','21','6']),
 n(30,q(3,12),{highway:'rest_area',name:'QA only'}),
 n(21,q(11,3),{barrier:'toll_booth','payment:electronic_toll_collection':'yes','payment:cash':'no','payment:credit_cards':'no'}),
 way(10,[q(3,1),q(15,1)],{road_marking:'lane_divider',stroke:'dashed',colour:'white'}),
 way(11,[q(3,2),q(15,2)],{road_marking:'edge_line',stroke:'solid',colour:'white'}),
];
const a=highwayCorridors(t,data);
assert.equal(a.grounds[0].enters[0].terminal,'osm:w1');
assert.equal(a.grounds[0].returns[0].terminal,'osm:w1');
assert.equal(a.tolls[0].payment,'electronic-only');
assert.equal(a.tolls[0].grade,0);
assert.equal(a.laneCounts[0].lanes,2);
const rev=data.map((r,i)=>i===1?{...r,properties:{...r.properties,oneway:'-1'}}:r);
assert.equal(highwayCorridors(t,rev).grounds[0].enters.length,0);
const prohibited={properties:{type:'restriction',restriction:'no_right_turn'},members:[{type:'way',role:'from',ref:'1'},{type:'way',role:'to',ref:'2'},{type:'node',role:'via',ref:'2'}]};
assert.equal(highwayCorridors(t,[...data,prohibited]).grounds[0].enters.length,0);
const flat=data.map(({nodeIds,...r},i)=>i===1?{...r,properties:{...r.properties,layer:'1',bridge:'yes'}}:r);
assert.equal(highwayCorridors(t,flat).grounds[0].enters.length,0);
const noPayment=data.map((r,i)=>i===5?{...r,properties:{barrier:'toll_booth'}}:r);
assert.equal(highwayCorridors(t,noPayment).tolls[0].payment,'unknown');
// A mapped POI centre is not permission to route a player into a lot.
assert.equal(a.grounds[0].visits.length,0);
const park=data.map((r,i)=>i===2?{...r,properties:{...r.properties,service:'parking_aisle'}}:i===4?
 {id:'way/30',properties:{highway:'rest_area',name:'Fixture parking'},geometry:{type:'Polygon',coordinates:[[q(-6,8),q(9,8),q(9,14),q(-6,14),q(-6,8)]]}}:r);
const visit=highwayCorridors(t,park).grounds[0].visits[0];
assert(visit,'a mapped entrance, aisle and return sharing actual nodes produce a visit');
assert.deepEqual(visit.geometry[visit.bay],[...visit.stop,0]);
assert.equal(visit.sourceWay,'3');
const conditional=park.map((r,i)=>i===2?{...r,properties:{...r.properties,'motorcar:conditional':'no @ (22:00-06:00)'}}:r);
assert.equal(highwayCorridors(t,conditional).grounds[0].visits.length,0);
const snap=normalizeRoadFixtures(t,{features:data});
assert(snap.marks.some(m=>m.kind==='white-lane-dashed')&&snap.marks.some(m=>m.kind==='white-edge-solid'));
assert(snap.fixtures.some(f=>f.kind==='guide-entry')&&snap.fixtures.some(f=>f.kind==='guide-return'));
const decoded=decodeRoadXML('<osm version="0.6"><node id="1" lat="35.7" lon="139.7"/><node id="2" lat="35.71" lon="139.71"/><way id="4"><nd ref="1"/><nd ref="2"/><tag k="highway" v="service"/><tag k="name" v="A &amp; B"/></way></osm>');
assert.deepEqual(decoded.features[0].nodeIds,['1','2']);
assert.equal(decoded.features[0].properties.name,'A & B');
assert.throws(()=>decodeRoadXML('<!DOCTYPE osm [<!ENTITY e "bad">]><osm></osm>'));
console.log('PASS explicit broken paint + paired PA route + ETC evidence; unknown payment, wrong-way, forbidden turn, grade ambiguity and external XML entities do not fabricate access');

