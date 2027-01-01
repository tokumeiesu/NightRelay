import assert from 'node:assert/strict';
import {mkdtemp,rm,readFile,writeFile} from 'node:fs/promises';
import {tmpdir} from 'node:os';
import {join} from 'node:path';
import {bounds} from './overture.mjs';
import {chooseOpenAerial,openAerialPatch} from './open-aerial.mjs';
import {recoveryPhoto,ROOF_PARTIAL} from './recovery-photo.mjs';
import {sha} from './import-map.mjs';
const p={z:17,x:72011,y:67154},child=bounds({z:18,x:p.x*2,y:p.y*2});
const src={type:'Feature',collection:'openaerialmap',id:'abcdef0123456789abcdef01',bbox:child,
 properties:{gsd:.20,license:'CC-BY-4.0'},assets:{visual:{type:'image/tiff;profile=cloud-optimized',href:'https://oin-hotosm-prod.s3.us-east-1.amazonaws.com/stub/cog.tif'}}};
const doc={type:'FeatureCollection',features:[src]};
assert.equal(chooseOpenAerial(doc,p).length,0);
assert.equal(chooseOpenAerial(doc,p,{partial:true})[0].quad,1);
assert.equal(chooseOpenAerial({...doc,features:[{...src,properties:{...src.properties,license:'unverified'}}]},p,{partial:true}).length,0);
const fakeJpg=Buffer.from('ffd8ffc0000b080100010001011100ffd9','hex');
const world=await mkdtemp(join(tmpdir(),'world-roof-test-'));let calls=0,rasters=0;
const getBytes=async()=>{calls++;return Buffer.from(JSON.stringify(doc));};
const render=async(_r,_box,temp,opt)=>{assert.equal(opt.partial,true);rasters++;await writeFile(join(temp,'0.jpg'),fakeJpg);};
try {
 const folder=join(world,'native-evidence');
 const result=await recoveryPhoto(world,p,folder,{getBytes,globalOrthophoto:(dir,p,args)=>openAerialPatch(dir,p,{...args,render,offline:false})});
 assert.equal(result.roofSourceRole,'open-orthophoto-observed-roof-only');
 assert.equal(result.roofOnlyProvenance,ROOF_PARTIAL);assert.deepEqual(result.roofOnlyParts,[{index:0,sha256:sha(fakeJpg)}]);
 assert.equal(calls,1);assert.equal(rasters,1);
 await assert.rejects(()=>readFile(join(folder,'roof-evidence-1.jpg')));
 assert.equal(await openAerialPatch(world,p,{getBytes,render,offline:true}),null);
 assert.equal((await openAerialPatch(world,p,{getBytes,render,offline:true,partial:true})).parts.length,1);
 console.log('PASS worldwide CC BY partial roof input; missing, unlicensed and unobserved pixels not fabricated');
}finally{await rm(world,{recursive:true,force:true});}
