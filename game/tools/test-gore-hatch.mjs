import assert from 'node:assert/strict';
import {goreHatch} from './gore-hatch.mjs';
import {bbox,normalizeRoadFixtures} from './road-fixtures.mjs';
const t={z:14,x:14098,y:6619},box=bbox(t),p=[(box[0]+box[2])/2,(box[1]+box[3])/2];
const m=[111319.49*Math.cos(p[1]*Math.PI/180),111319.49];
const w=(x,y)=>[p[0]+x/m[0],p[1]+y/m[1]];
const ring=[w(0,0),w(18,-4),w(18,4),w(0,0)];
const h=goreHatch(ring,m);assert(h.length>=6);
for(const [a,b] of h)for(const q of [a,b]){
 const x=(q[0]-p[0])*m[0],y=(q[1]-p[1])*m[1];
 assert(x>=0&&x<=18&&Math.abs(y)<=x*4/18);
}
assert.equal(goreHatch(ring.slice(0,-1),m).length,0);
assert.equal(goreHatch([w(0,0),w(18,-4),w(10,0),w(18,4),w(0,0)],m).length,0);
const get=(properties,coordinates=[ring])=>normalizeRoadFixtures(t,{features:[{id:'way/717',properties,geometry:{type:'Polygon',coordinates}}]}).marks.filter(x=>x.kind==='white-gore-hatch');
assert.equal(get({road_marking:'gore_chevron'}).length,h.length);
for(const tags of [{road_marking:'gore_chevron',bridge:'yes'},{road_marking:'gore_chevron',layer:'1'},{road_marking:'gore_chevron',colour:'yellow'},{'area:highway':'traffic_island'},{road_marking:'gore_chevron',disused:'yes'}])assert.equal(get(tags).length,0);
const crosses=[w(0,0),w(18,-4),[box[2]+.0001,p[1]],w(0,0)];
assert.equal(get({road_marking:'gore_chevron'},[crosses]).length,0);
assert.equal(get({road_marking:'gore_chevron'},[ring,ring]).length,0);
console.log('PASS mapped gore hatch / convex containment / ground-only / tile, hole and raised-island guards');

