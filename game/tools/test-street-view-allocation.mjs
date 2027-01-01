
import {allocateStreetViews} from './street-view-allocation.mjs';
import assert from 'node:assert/strict';
function fixture(tx,ty){
 const uv=([x,y])=>[(x+tx)/100,(y+ty)/100],b=(x,y,w,h)=>({recoveredBuilding:true,height:8,ring:[[x,y],[x+w,y],[x+w,y+h],[x,y+h]].map(uv)});
 const image=(id,x,y)=>({id,uv:uv([x,y]),date:'2025-05-06T08:00:00Z',producer:'test camera'});
 const building=[b(10,10,8,8),b(65,65,8,8)];
 const old=[image('a',11,2),image('b',17,2),...Array.from({length:10},(_,i)=>image('old'+i,1+i,55))];
 const potential=[...old,image('c',66,57),image('d',72,57),image('back',99,99)];
 const first=allocateStreetViews(potential,building,100,old,14);
 assert.equal(first.protected.buildings,1);
 assert.ok(first.protected.walls>=1);
 assert.equal(first.planned.buildings,2);
 assert.ok(first.frames.some(f=>f.id==='c')&&first.frames.some(f=>f.id==='d'));
 assert.equal(first.frames.some(f=>f.id==='back'),false);
 const blocker={...b(60,60,15,2),recoveredBuilding:false};
 const occluded=allocateStreetViews(potential,[...building,blocker],100,old,14);
 assert.equal(occluded.planned.buildings,1);
 assert.equal(occluded.frames.some(f=>f.id==='c'||f.id==='d'),false);
 const incoherent=potential.map(f=>f.id==='d'?{...f,date:'2024-05-06T08:00:00Z'}:f);
 assert.equal(allocateStreetViews(incoherent,building,100,old,14).planned.buildings,1);
}
fixture(0,0);fixture(200,-130);
console.log('PASS common translated placement; unseen building priority; occlusion and camera independence');

