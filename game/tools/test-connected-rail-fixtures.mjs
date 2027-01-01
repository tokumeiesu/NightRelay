import assert from 'node:assert/strict';
import {normalizeRoadFixtures,spatialPages} from './road-fixtures.mjs';
const edge=360/16384,Y=-.003;
const W=(i,props,pts)=>({id:'way/'+i,properties:props,geometry:{type:'LineString',coordinates:pts}});
const P=(i,props,pt)=>({id:'node/'+i,properties:props,geometry:{type:'Point',coordinates:pt}});
const C=edge-.00022;
const features=[
 ...Array.from({length:120},(_,i)=>W(600+i,{railway:'rail',gauge:'1435'},[[.014,-.008-i*.00002],[.016,-.008-i*.00002]])),
 W(399,{railway:'rail',gauge:'1067',electrified:'contact_line'},[[edge-.0014,Y],[C,Y],[edge+.0009,Y]]),
 W(844,{highway:'tertiary',width:'7',lanes:'2'},[[C,Y-.00040],[C,Y],[C,Y+.0004]]),
 P(194,{railway:'level_crossing','crossing:barrier':'full'},[C,Y]),
 P(195,{railway:'level_crossing','crossing:barrier':'full'},[.0151,-.012])
];
const a=normalizeRoadFixtures({z:14,x:8192,y:8192},{features}),b=normalizeRoadFixtures({z:14,x:8193,y:8192},{features});
assert.equal(a.normalizer,43);assert.equal(a.fixtures.filter(x=>x.kind==='level-crossing').length,1);
const rows=a.fixtures.filter(x=>x.id.startsWith('osm:w399:track'));
assert.ok(rows.some(x=>x.crossing));assert.ok(rows.filter(x=>!x.crossing).length>=2);
assert.ok(rows.filter(x=>x.crossing).every(x=>x.nearbyCrossings.includes('194')));
assert.ok(rows.every(x=>x.wire&&x.gaugeMM===1067));
const left=a.railNetwork.edges.filter(x=>x[0].startsWith('osm:w399:track')&&x[4]).flatMap(x=>x.slice(2,4));
const right=b.railNetwork.edges.filter(x=>x[0].startsWith('osm:w399:track')&&x[4]).flatMap(x=>x.slice(2,4));
assert.ok(left.some(x=>right.includes(x)));
assert.ok(a.railNetwork.edges.every(r=>a.fixtures.some(f=>f.id===r[0])));
console.log('PASS: rail continuity across adjoining cache tiles, shared level crossing, separate ballasted approaches, no isolated gates, fixed real gauge.');


const dense=normalizeRoadFixtures({z:14,x:8192,y:8192},{features:[...features,
 ...Array.from({length:1307},(_,i)=>P(4000+i,{highway:'traffic_signals'},[.011+i*1e-7,Y-.0012]))]});
const pages=spatialPages(dense);
const reconstructed=pages.flatMap(p=>{const data=JSON.parse(p.bytes);return data.kind==='fixtures'?data.rows:[]});
assert.deepEqual(reconstructed.map(r=>r.id).sort(),dense.fixtures.map(r=>r.id).sort());
assert.equal(reconstructed.filter(x=>x.kind==='signal').length,1307);
assert.ok(pages.every(p=>p.rows<=384));
assert.ok(reconstructed.some(r=>r.id==='osm:n5306'));
console.log('PASS: 1,307 signals plus rail in one tile survive round-trip in arbitrarily many spatial pages; no last-item drop.');
