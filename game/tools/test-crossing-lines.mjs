import assert from 'node:assert/strict';
import {bbox, normalizeRoadFixtures} from './road-fixtures.mjs';
const t={z:14,x:14006,y:6953}, b=bbox(t);
const ll=(x,y)=>[b[0]+x*.00001,b[1]+y*.00001];
const way=(i,y,tags)=>({id:'way/'+i,properties:{highway:'footway',footway:'crossing',...tags},geometry:{type:'LineString',coordinates:[ll(50,y),ll(56,y)]}});
const node=(i,y,tags)=>({id:'node/'+i,properties:{highway:'crossing',...tags},geometry:{type:'Point',coordinates:ll(53,y)}});
const features=[way(1,50,{'crossing:markings':'lines'}),way(2,60,{}),node(3,60,{'crossing:markings':'lines'}),
way(4,70,{'crossing:markings':'no',crossing_ref:'zebra'}),node(5,70,{'crossing:markings':'zebra'}),
way(6,80,{'crossing:markings':'lines',layer:'1'}),way(7,90,{crossing_ref:'zebra'}),
way(8,100,{'crossing:markings':'yes'}),node(9,110,{'crossing:markings':'lines'}),
{...way(10,120,{'crossing:markings':'lines'}),geometry:{type:'LineString',coordinates:[ll(50,120),ll(53,122),ll(56,120)]}},
node(11,130,{traffic_sign:'JP:406-2',direction:'90'}),
way(12,140,{}),node(13,140,{'crossing:markings':'lines'}),node(14,140,{'crossing:markings':'zebra'}),
way(15,150,{'crossing:markings':'lines','crossing:markings:colour':'yellow'})];
features.push(
 way(20,200,{road_marking:'stop_line',stroke:'solid',direction:'forward'}),
 way(21,210,{road_marking:'solid_stop_line',direction:'backward'}),
 way(22,220,{road_marking:'stop_line',stroke:'sharks_teeth'}),
 way(23,230,{road_marking:'stop_line',layer:'-1'}),
 way(24,240,{road_marking:'stop_line',stroke:'solid',direction:'bad-source'}),
 node(25,250,{highway:'stop',direction:'forward'}),
 node(26,260,{traffic_sign:'JP:406-2',direction:'90'}));
const page=normalizeRoadFixtures(t,{features});
assert.deepEqual(page.marks.map(x=>x.id+':'+x.kind).sort(),['osm:w1:mark:crossing-lines','osm:w20:mark:stop-line','osm:w21:mark:stop-line','osm:w24:mark:stop-line','osm:w2:mark:crossing-lines','osm:w7:mark:crossing-zebra']);
assert.deepEqual(page.marks.find(x=>x.id==='osm:w1:mark').shape,[ll(50,50),ll(56,50)].map(q=>q.map(v=>Number(v.toFixed(8)))));
assert.equal(page.fixtures.find(x=>x.id==='osm:n11').type,'stop-line-sign-jp');
assert.deepEqual(page.marks.filter(m=>m.kind==='stop-line').map(m=>m.sourceDirection),['forward','backward',undefined]);
assert.deepEqual(page.marks.find(m=>m.id==='osm:w21:mark').shape,[ll(50,210),ll(56,210)].map(q=>q.map(v=>Number(v.toFixed(8)))));
console.log('PASS stop lines from mapped geometry only; have source direction when valid, not generated from 406-2 or stop node.');
console.log('PASS direct way, unique node+way corroboration, unmarked/unknown/node-only/layer/bent rejection; zebra and sign independent.');

