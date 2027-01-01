import assert from 'node:assert/strict';
import {bbox,normalizeRoadFixtures} from './road-fixtures.mjs';
const tile={z:14,x:14101,y:6609},b=bbox(tile),p=[(b[0]+b[2])/2,(b[1]+b[3])/2];
const xyz=(x,y)=>[p[0]+x/94000,p[1]+y/111319];
const make=(id,properties,geometry)=>({id:'way/'+id,properties,geometry});
const cross=(extra={})=>make(1,{highway:'footway',footway:'crossing','crossing:markings':'zebra',...extra},{type:'LineString',coordinates:[xyz(0,0),xyz(0,9)]});
const gore=make(2,{road_marking:'gore_chevron',colour:'white'},{type:'Polygon',coordinates:[[xyz(0,0),xyz(16,-3),xyz(16,3),xyz(0,0)]]});
const marks=(...features)=>normalizeRoadFixtures(tile,{features}).marks;
const z=marks(cross())[0];assert.equal(z.paintProfile,'JP-201');assert.equal(z.crosswalkWidthM,4);assert.equal(z.widthBasis,'standard-default');
const measured=marks(cross({width:'3.5m'}))[0];assert.equal(measured.crosswalkWidthM,3.5);assert.equal(measured.widthBasis,'mapped');
assert(!marks(cross({'crossing:markings':'no'})).some(x=>x.kind==='crossing-zebra'));
assert(!marks(cross({'crossing:markings':'lines'})).some(x=>x.paintProfile));
const g=marks(gore);assert(g.some(x=>x.kind==='white-gore-outline'));assert(g.some(x=>x.kind==='white-gore-hatch'&&x.paintProfile==='JP-107'));
assert(!marks({...gore,properties:{'area:highway':'traffic_island'}}).length);
console.log('PASS JP zebra/default and mapped walking width, separate marked-lines and unmarked, and JP gore border without fabricating an island');

