import assert from 'node:assert/strict';
import {decorateHouses} from './house-assets.mjs';
import {triangulate} from './window.mjs';

const p={z:17,x:116420,y:51588},span=100;
const lot=[[10,10],[22,10],[22,18],[10,18]];
const wing=[[10,10],[22,10],[22,16],[16,16],[16,24],[10,24]];
const plan=(points,extra={},mapped={},nearby=[])=>{
 const {ring,triangles}=triangulate(points.map(q=>q.map(v=>v/span)));
 const b={ring,triangles,center:[.16,.14],height:7,roofEvidence:'provisional-unobserved-roof-shape',
  recoveredBuilding:true,visualOnly:true,roofImageEvidence:true,roofColor:'#768397',...extra};
 const source={id:'origin',ring:points,floors:2,use:'house',...mapped};
 const scene={roads:[{a:[0,6],b:[34,6]}],buildings:[source,...nearby]};
 const stats=decorateHouses([b],scene,p,span,new WeakMap([[ring,source]]));
 return {b,stats};
};
const shape=plan(lot,{}, {roofShape:'gabled',roofHeight:1.6,facadeColor:'#baa9aa'});
assert.equal(shape.b.houseFloors,2);
assert.equal(shape.b.housePaint,'#baa9aa');
assert.equal(shape.b.roofMesh.rise,1.6);
assert.equal(shape.b.roofMesh.kind,'gabled');
assert.equal(shape.b.roofMesh.shapeEvidence,'mapped');
assert.equal(shape.stats.entrances,1);
assert.ok(shape.b.houseEdges[0][2]&8);
assert.deepEqual(shape,plan(lot,{}, {roofShape:'gabled',roofHeight:1.6,facadeColor:'#baa9aa'}));
const adjacent={id:'neighbour',ring:[[22.2,10],[29,10],[29,18],[22.2,18]]};
assert.equal(plan(lot,{}, {},[adjacent]).b.houseEdges[1],null);
const photo={kind:'measured',rise:.7};
const existing=plan(lot,{roofMesh:photo,streetFacade:[{edge:0}],rpcWalls:[null,{}],shadowWallBands:[{edge:2}]});
assert.equal(existing.b.roofMesh,photo);
assert.equal(existing.stats.protected,3);
assert.deepEqual(existing.b.houseEdges.slice(0,3),[null,null,null]);
assert.equal(existing.stats.entrances,0);
assert.equal(plan(lot,{observedRoofOnSite:true}).stats.buildings,0);
assert.equal(plan(lot,{}, {use:'warehouse'}).stats.buildings,0);
assert.equal(plan(lot,{}, {roofShape:'flat'}).stats.roofs,0);
assert.equal(plan(lot,{height:3.1},{floors:1}).b.roofMesh.rise<=.8,true);

for(let angle=0;angle<360;angle+=5){
 const c=Math.cos(angle*Math.PI/180),s=Math.sin(angle*Math.PI/180);
 const r=wing.map(([x,y])=>[50+x*c-y*s,50+x*s+y*c]);
 const {b}=plan(r);
 const roof=b.roofMesh;
 assert.equal(roof.kind,'valley-hip');
 let area=0,peak=0;
 for(const f of roof.faces){
  const [[x,y],[u,v],[i,j]]=f;
  area+=Math.abs((u-x)*(j-y)-(v-y)*(i-x))*.5*span*span;
  for(const [a,b,z] of f){
   const x=(a*span-50)*c+(b*span-50)*s,y=(b*span-50)*c-(a*span-50)*s;
   assert(x<=16.00001||y<=16.00001,'no roof over the courtyard');
   assert(z>=0&&z<=roof.rise);
   peak=Math.max(peak,z);
  }
 }
 assert(Math.abs(area-120)<1e-6);
 assert.equal(peak,roof.rise);
}
console.log('PASS 72 rotated valley roofs, real ring area, mapped heights, entrance orientation, adjacent buildings, photo priority');
