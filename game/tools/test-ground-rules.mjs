import assert from 'node:assert/strict';import {conditionGround,MAX_REPAIR_METERS} from './ground-rules.mjs';
const n=65,size=64,heights=Array(n*n).fill(0),k=32*n+32,off=40*n+40;heights[k]=.6;heights[off]=.6;heights[0]=.6;heights[k+5]=2;
const r={size,terrain:{n,heights},roads:[{a:[-20,0],b:[20,0],width:4}],buildings:[{ring:[[7,7],[10,7],[10,10]]}]};const original=JSON.stringify(r),a=conditionGround(r);
assert.deepEqual(a,conditionGround(r));assert.equal(JSON.stringify(r),original);assert.deepEqual(a.terrain.heights,heights);assert.equal(a.terrain.conditioning.version,3);assert.equal(a.terrain.conditioning.changed,1);assert(Math.abs(a.terrain.collisionHeights[k]-.25)<1e-9);for(let i=0;i<heights.length;i++){assert(Math.abs(a.terrain.collisionHeights[i]-heights[i])<=MAX_REPAIR_METERS+1e-9);if(i!==k)assert.equal(a.terrain.collisionHeights[i],heights[i]);}
for(const flag of ['bridge','tunnel','level'])assert.deepEqual(conditionGround({...r,roads:[{...r.roads[0],[flag]:true}]}).terrain.collisionHeights,heights);
assert.deepEqual(conditionGround({...r,roads:[]}).terrain.collisionHeights,heights);const slope=Array.from({length:n*n},(_,i)=>i%n*.25);assert.deepEqual(conditionGround({...r,terrain:{n,heights:slope}}).terrain.collisionHeights,slope);
console.log('PASS raw visual DEM unchanged / bounded road-only isolated extrema collision / steep grade / bridge / tunnel / outer edge / source data preserved');

const buildingGuard=conditionGround({...r,buildings:[{ring:[[-1,-1],[1,-1],[1,1],[-1,1]]}]});assert.equal(buildingGuard.terrain.collisionHeights[k],heights[k]);
const crossingGuard=conditionGround({...r,roads:[...r.roads,{a:[0,-10],b:[0,10],width:4,bridge:true}]});assert.equal(crossingGuard.terrain.collisionHeights[k],heights[k]);
const invalidGuard=conditionGround({...r,buildings:[{ring:[]} ]});assert.equal(invalidGuard.terrain.conditioning.protectionComplete,false);assert.deepEqual(invalidGuard.terrain.collisionHeights,heights);
console.log('PASS preserve observed building footprints / grade-separated crossing / incomplete protection fails closed');
