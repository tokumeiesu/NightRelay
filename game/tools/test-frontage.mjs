import assert from 'node:assert/strict';
import {frontages} from './frontage.mjs';
const p={z:17,x:116420,y:51588};
const house={id:'A',layoutLevels:3,center:[.1,.1],ring:[[.05,.05],[.15,.05],[.15,.15],[.05,.15]]};
const road={a:[0,2],b:[20,2]},adjacent={id:'B',ring:[[15.3,5],[23,5],[23,15],[15.3,15]]};
function classify(roads,buildings,row=house){
 const copy=structuredClone(row);
 frontages([copy],{roads,buildings},p,100);
 return copy.frontages;
}
const measured=classify([road],[adjacent]);
assert(measured[0][2]&8);
assert.equal(measured[1][0],3);
assert.equal(measured[1][2]&7,7);
assert.equal(measured.filter(a=>a[2]&8).length,1);
assert(!classify([{...road,tunnel:true}],[adjacent]).some(a=>a[2]&8));
assert(!classify([road],[{...adjacent,ring:[[0,3],[20,3],[20,4],[0,4]]}]).some(a=>a[2]&8));
assert.deepEqual(measured,classify([road],[adjacent]));
assert.notEqual(measured[0][1],classify([road],[adjacent],{...house,id:'C'})[0][1]);
assert.deepEqual(classify([],[],{...house,edgeTones:[['#445566','#876543']]})[0].slice(3),['#445566','#876543']);
assert.equal(classify([],[],{...house,use:'office'})[0][0],5);
assert.equal(classify([],[],{...house,use:'industrial'})[0][0],6);
assert.equal(classify([],[],{...house,edgeTones:[['invalid','#876543']]})[0][3],null);
console.log('PASS road frontage, occlusion, party wall, land use, stable identity, edge colors');

const lower=classify([], [{...adjacent,observedHeight:2.5}],{...house,height:12})[1];
assert.equal(lower[0],2);
assert.equal((lower[2]>>6)&63,1);
assert.equal(classify([], [{...adjacent,observedHeight:14}],{...house,height:12})[1][0],3);
