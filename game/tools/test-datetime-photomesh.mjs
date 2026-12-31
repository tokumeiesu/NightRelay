import assert from 'node:assert/strict';
import {mergeEpochEvidence} from './datetime-photomesh.mjs';

const xyz=[[.34,.20,25],[.37,.20,25],[.34,.24,25]];
const colors=[[113,121,142],[125,131,149],[144,149,170]];
const uv=[[.20,.30],[.32,.30],[.20,.46]];
const primary=xyz.map((v,i)=>[...v,...colors[i]]);
const older=xyz.map(([u,v,h],i)=>[u+.0003,v-.0002,h+.047,...colors[i].map(c=>c+3),...uv[i]]);
const old=[older[1],older[2],older[0],1]; // preserve winding, permute corners
const a=JSON.stringify(primary),b=JSON.stringify(old);
assert.deepEqual(mergeEpochEvidence([primary],[old],100),[{primaryIndex:0,olderIndex:0,order:[2,0,1]}]);
assert.equal(JSON.stringify(primary),a);
assert.equal(JSON.stringify(old),b);

const other=(mutate)=>{const x=structuredClone(old);mutate(x);return x;};
const none=(p=primary,o=old)=>assert.deepEqual(mergeEpochEvidence([p],[o],100),[]);
none(primary,other(r=>{r[0][2]+=.4;})); // roof or structure changed
none(primary,other(r=>{r[0][2]+=.19;})); // three vertices are required within .18m
none(primary,other(r=>{r[0][3]+=20;}));  // replaced color
none(primary,other(r=>{r[0][3]-=13;r[1][3]+=12;})); // changed gradient despite per-point envelope
none(primary,[old[1],old[0],old[2],1]); // opposing face, not just nearby coordinates
none(primary,other(r=>{r[0][0]+=.03;r[0][1]+=.04;})); // alternate diagonal of neighbouring quad
none(primary,other(r=>{r[1][6]=r[0][6];r[1][7]=r[0][7];})); // collapsed UV
none(primary,other(r=>{r[0][6]=Infinity;})); // forged unbounded texture coordinates
none(primary,old.slice(0,3));              // no older texture witness
none(old,old);                             // never replace a primary texture
assert.deepEqual(mergeEpochEvidence([primary],[old,old],100),[]);       // ambiguous historical
assert.deepEqual(mergeEpochEvidence([primary,primary],[old],100),[]);   // ambiguous modern
assert.deepEqual(mergeEpochEvidence([primary],Array(3073).fill(old),100),[]); // strict budget
assert.deepEqual(mergeEpochEvidence([primary],[old],0),[]);
console.log('PASS independent date matching: same signed face, three coincident corners, current RGB/geometry unchanged; rejected changed edges, roof, ambiguous/alternate diagonals and invalid textures');
