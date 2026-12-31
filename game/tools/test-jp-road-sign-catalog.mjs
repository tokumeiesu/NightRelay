import assert from 'node:assert/strict';
import {normalizeSign} from './sign-catalog.mjs';
import {bbox,normalizeRoadFixtures} from './road-fixtures.mjs';
import {tileAt} from './import-map.mjs';
const t=tileAt(35.70,139.74), b=bbox(t);
const at=(u,v)=>[b[0]+(b[2]-b[0])*u,b[1]+(b[3]-b[1])*v];
const sign=(i,code,direction)=>({id:'node/'+i,geometry:{type:'Point',coordinates:at(.48+i*.001,.52)},properties:{traffic_sign:code,...(direction===undefined?{}:{direction})}});
const rows=[
 sign(1,'ＪＰ：３２９－Ａ','180'),
 sign(2,'JP:329-B','180'),
 sign(3,'JP:330-A','90'),
 sign(4,'JP:330-B','90'),
 sign(5,'JP:406の2','270'),
 sign(6,'JP:329','0'),
 sign(7,'JP:329-B[30]','0'),
 sign(8,'JP:329-A')
];
const expected=['slow-jp-a','slow-jp-b','stop-jp','stop-jp-b','stop-line-sign-jp','generic','generic','slow-jp-a'];
assert.deepEqual(rows.map(f=>normalizeSign(f.properties).type),expected);
const norm=normalizeRoadFixtures(t,{features:rows});
assert.equal(norm.fixtures.length,rows.length);
assert.equal(norm.marks.length,0,'A posted sign does not fabricate a road surface stop-line');
assert.equal(norm.fixtures[7].bearing,undefined,'Unknown direction is never invented');
const paint={id:'way/10',geometry:{type:'LineString',coordinates:[at(.5,.5),at(.502,.5)]},properties:{road_marking:'stop_line'}};
const only=normalizeRoadFixtures(t,{features:[paint]});
assert.equal(only.fixtures.length,0);
assert.equal(only.marks.length,1,'The mapped pavement stop line remains independent');
console.log('PASS Japan 329 A/B, 330 A/B, 406-2, verified directions, rejected ambiguous suffixes, independent pavement path');
