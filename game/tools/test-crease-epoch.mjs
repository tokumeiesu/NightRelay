import assert from 'node:assert/strict';
import {historicalFoldFaces} from './crease-epoch.mjs';
import {combineDatedPhotogrammetry} from './photogrammetry.mjs';
const mk=(...v)=>v.map(([x,y,z])=>[(x+20)/100,(y+20)/100,z,87,99,127]);
const current=mk([0,0,6],[0,1,6],[-1,0,5.5]);
const ridge=mk([0,1,6],[0,0,6],[1,0,5.5]);
const valley=mk([0,1,6],[0,0,6],[1,0,6.35]);
const changed=mk([0,0,8],[0,1,8],[-1,0,7.5]);
const detached=mk([0,2,6],[0,4,6],[1,2,5.5]);
const vertical=mk([0,1,6],[0,0,6],[0,0,2]);
const group={faces:[current,changed,detached,vertical,ridge]};
assert.deepEqual(historicalFoldFaces([current],[group],100),{faces:[{group,index:4}],matched:1,conflicts:1,ridges:1,valleys:0});
assert.equal(historicalFoldFaces([mk([0,0,6],[0,1,6],[-1,0,6.28])],[{faces:[valley]}],100).valleys,1);
assert.equal(historicalFoldFaces([current],[group],100,0).faces.length,0);
const {faces,contributing}=combineDatedPhotogrammetry([{faces:[current],captureDate:'2025-01-01',historyFold:true,cameras:[0,1]},
 {faces:[ridge],captureDate:'2010-01-01',historyFold:true,cameras:[2,3]}],{z:17,x:65536,y:65536});
assert.equal(faces.length,2);
assert.equal(contributing.size,4);
console.log('PASS: agreeing evidence, distinct folded side, valley, conflict, gap, wall, budget, dated compositor');
