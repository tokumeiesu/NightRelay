import assert from 'node:assert/strict';
import {mkdtemp,rm,writeFile} from 'node:fs/promises';
import {tmpdir} from 'node:os';
import {join,resolve} from 'node:path';
import {tileAt} from './import-map.mjs';
import {bounds} from './overture.mjs';
import {chooseOpenAerial,openAerialPatch} from './open-aerial.mjs';
import {nearPhoto} from './near-photo.mjs';

const world=await mkdtemp(join(tmpdir(),'nr-open-'));
const p=tileAt(27.651,85.472,17),box=bounds(p).map((x,i)=>x+(i<2?-1:1)*.008);
const item={id:'abcdef0123456789abcdef01',type:'Feature',bbox:box,collection:'openaerialmap',
 properties:{gsd:.27,license:'CC-BY-4.0',datetime:'2026-11-06T00:00:00Z',providers:[{name:'Fixture author',roles:['producer']}]},
 assets:{visual:{href:'https://oin-hotosm-prod.s3.us-east-1.amazonaws.com/stage/id/cog-test.tif',type:'image/tiff; application=geotiff; profile=cloud-optimized'}}};
const other={...item,id:'ffffff0123456789abcdef00',collection:'maxar-opendata'};
const bad={...item,id:'aaaaff0123456789abcdef00',assets:{visual:{...item.assets.visual,href:'https://oin-hotosm-prod.s3.us-east-1.amazonaws.com@127.0.0.1/data.tif'}}};
const small={...item,bbox:[box[0],box[1],box[0]+.000001,box[1]+.000001]};
const feature=(...args)=>({type:'FeatureCollection',features:args});
const jpg=Buffer.from('ffd8ffc0000b080100010001011100ffd9','hex');
let catalog=0,rasters=0;
async function getBytes(url,host,max){
 catalog++;
 assert.equal(host,'api.imagery.hotosm.org');
 assert.equal(new URL(url).searchParams.get('collections'),'openaerialmap');
 assert(max<=2*1024*1024);
 return Buffer.from(JSON.stringify(feature(other,bad,small,item)));
}
async function render(scene,box,temp){
 rasters++;
 assert.equal(scene.id,item.id);assert.equal(box.length,4);
 await Promise.all([0,1,2,3].map(i=>writeFile(join(temp,i+'.jpg'),jpg)));
}
try{
 const selected=chooseOpenAerial(feature(other,bad,small,item),p);
 assert.equal(selected.length,1);assert.equal(selected[0].name,'Fixture author');
 assert.deepEqual(chooseOpenAerial(feature({...item,properties:{...item.properties,license:'CC-BY-NC-4.0'}}),p),[]);
 assert.deepEqual(chooseOpenAerial(feature({...item,properties:{...item.properties,gsd:1.6}}),p),[]);
 const data=await nearPhoto(world,p,join(world,'native-like'),{getBytes,exportCache:async()=>false,
  openAerial:(d,p)=>openAerialPatch(d,p,{getBytes,render,offline:false})});
 assert(data.ready);assert.match(data.attribution,/Fixture author.*CC BY 4.0.*openaerialmap\/items/);
 assert.equal(catalog,1);assert.equal(rasters,1);
 const reused=await openAerialPatch(world,p,{getBytes,render,offline:true});
 assert.equal(reused.images.length,4);assert.equal(catalog,1);assert.equal(rasters,1);
 assert.equal(reused.attribution,data.attribution);
 const malicious={...item,assets:{visual:{...item.assets.visual,href:item.assets.visual.href.replace('/stage/','/stage/%2E%2e/')}}};
 assert.deepEqual(chooseOpenAerial(feature(malicious),p),[]);
 assert.equal(await openAerialPatch(world,{...p,y:p.y-20},{getBytes,render,offline:true}),null);
 const errorWorld=join(world,'error');let errors=0;
 for(let i=0;i<2;i++)assert.equal(await openAerialPatch(errorWorld,p,{offline:false,render,getBytes:async()=>{errors++;throw Error('429 fixture');}}),null);
 assert.equal(errors,1);
 console.log('PASS authorized OAM near photo, author/source credit, verified offline reuse, restricted URL/collection/licence, throttled error and missing coverage');
}finally{await rm(world,{recursive:true,force:true});}
