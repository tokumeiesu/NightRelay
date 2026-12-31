import assert from 'node:assert/strict';
import {mkdtemp,rm,readFile,writeFile} from 'node:fs/promises';
import {tmpdir} from 'node:os';
import {resolve} from 'node:path';
import {sha} from './import-map.mjs';
import {discoverSwissCapture,swissMetadata,SWISS_CAPTURE_COLLECTION,SWISS_CAPTURE_HOST} from './swiss-capture.mjs';
import {swissPrepared} from './swiss-capture-runtime.mjs';
const patch={z:17,x:68244,y:46134},mirror='https://'+SWISS_CAPTURE_HOST;
const ring=[[7.43,46.93],[7.45,46.93],[7.45,46.95],[7.43,46.95],[7.43,46.93]];
function frame(no,e,{day='1999-04-06',omega='0.35',campaign='1999001',shaMismatch=false,nonRaw=false,wrongHost=false,rotation='0'}={}){
 const id='lubis-luftbilder_farbe_000-105-'+no;
 const folder=mirror+'/'+SWISS_CAPTURE_COLLECTION+'/'+id+'/';
 const date=day.split('-').reverse().join('.');
 const csv=Buffer.from('\uFEFFCOLLECTION_ID;FEATURE_ID;SERIES;IMAGE_UUID;INVENTORY_NUMBER;OLD_EBKEY;PLACE;YEAR;ACQUIRED;CAMERA;FILM_TYPE;DIMENSION;ROTATION;FOCAL_LENGTH;OMEGA;PHI;KAPPA;E;N;Z;FILENAME;ORTHOFILENAME;CALIBRATION\r\n'+
   [SWISS_CAPTURE_COLLECTION,id.split('_').at(-1),'KSL','fakeguid','1',campaign+'0107148','BERN',day.slice(0,4),date,
   'RC30-Nr.5090 Platte-Nr.30','colored','23 x 23',rotation,'303.15',omega,'-0.066','198.2',e,1198567,2054,id+'_2056.tif',
   id+'_op_2056.tif','lubis-luftbilder_farbe-calibration_083.pdf'].join(';')+'\r\n');
 const a=(n,t,h)=>({href:folder+n,title:t,'checksum:multihash':'1220'+h});
 const image=a(id+'_2056.tif',nonRaw?'Orthophoto':'Aerial Image',sha(Buffer.from(id)));
 if(wrongHost)image.href=image.href.replace(SWISS_CAPTURE_HOST,'external.example');
 const item={id,collection:SWISS_CAPTURE_COLLECTION,type:'Feature',geometry:{type:'Polygon',coordinates:[ring]},
  properties:{datetime:day+'T00:00:00Z'},assets:{
   [id+'_2056.tif']:image,
   [id+'.csv']:a(id+'.csv','Metadata',shaMismatch?'0'.repeat(64):sha(csv)),
   [id+'_op_2056.tif']:a(id+'_op_2056.tif','Orthophoto','2'.repeat(64)),
   'lubis-luftbilder_farbe-calibration_083.pdf':a('lubis-luftbilder_farbe-calibration_083.pdf','Calibration','3'.repeat(64))
   }};
 return {item,csv};
}
const good=[frame('257',2599540),frame('258',2599958),frame('259',2600355),frame('256',2600140)];
const bad=[frame('260',2599430,{omega:'N/A'}),frame('261',2599490,{shaMismatch:true}),
 frame('262',2599640,{nonRaw:true}),frame('263',2599750,{wrongHost:true}),
 frame('264',2599850,{campaign:'1999002'}),frame('265',2599851,{day:'1999-04-09'})];
function readPose(f){
 const id=f.item.id,assets=f.item.assets,md=assets[id+'.csv'];
 return swissMetadata(f.csv,{id,date:f.item.properties.datetime.slice(0,10),
  metadataSHA:md['checksum:multihash'].slice(4),
  orthoURL:assets[id+'_op_2056.tif'].href,
  calibrationURL:assets['lubis-luftbilder_farbe-calibration_083.pdf'].href});
}
assert.equal(readPose(good[0]).kappa,198.2);
assert.equal(readPose(bad[0]),null); // numeric exterior attitude is indispensable
assert.equal(readPose(bad[1]),null);
assert.equal(readPose(frame('266',2599760,{rotation:'293'})),null); // exact documented pose metadata asset hash
const entries=[...good,...bad],root=await mkdtemp(resolve(tmpdir(),'nr-swiss-'));
let requests=0;
const fetch=async(u,h,n)=>{
 requests++;
 assert.equal(h,SWISS_CAPTURE_HOST);assert.equal(new URL(u).hostname,SWISS_CAPTURE_HOST);
 if(new URL(u).pathname.endsWith('/items')){
  const dat=new URL(u).searchParams.get('datetime');
  assert.ok(dat);assert.equal(new URL(u).searchParams.get('limit'),'36');assert.ok(n<=400*1024);
  return Buffer.from(JSON.stringify({type:'FeatureCollection',features:!dat.startsWith('1998')?[]:entries.map(v=>v.item)}));
 }
 assert.ok(u.endsWith('.csv')&&n<=8192);
 return entries.find(f=>u.includes(f.item.id+'/')).csv;
};
try{
 assert.equal((await discoverSwissCapture(root,{z:17,x:112807,y:52863},{fetch})).state,'not eligible');
 assert.equal((await discoverSwissCapture(root,patch,{fetch,readOnly:true,offline:true})).state,'no calibrated coverage');
 assert.equal((await discoverSwissCapture(root,patch,{fetch,readOnly:true,offline:false})).state,'Swiss capture discovery pending');
 assert.equal(requests,0);
 const r=await discoverSwissCapture(root,patch,{fetch,offline:false});
 assert.equal(r.state,'captures ready');
 assert.ok(r.groups.length>0&&r.groups.length<=3);
 const expected=good.map(q=>q.item.id).sort();
 assert.deepEqual(r.groups[0].frames.map(f=>f.id).sort(),expected);
 for(const f of r.groups[0].frames){
  assert.match(f.photoURL,/_2056\.tif$/);
  assert.doesNotMatch(f.photoURL,/_op_/);
  assert.equal(f.pose.camera,'RC30-Nr.5090 Platte-Nr.30');
  assert.notEqual(f.photoURL,f.orthoURL);
 }
 assert.ok(requests<=15);
 const n=requests,out=await discoverSwissCapture(root,patch,{fetch,readOnly:true,offline:true});
 assert.equal(out.state,'captures ready');assert.equal(out.cached,true);
 assert.deepEqual(out.groups,r.groups);assert.equal(requests,n);
 const olderSource=[frame('269',2599550,{day:'1998-04-06'}),frame('270',2599900,{day:'1998-04-06'})];
 const olderRows=olderSource.map(f=>{
  const id=f.item.id,a=f.item.assets,md=a[id+'.csv'];
  return {id,date:'1998-04-06',metadataSHA:md['checksum:multihash'].slice(4),metadataURL:md.href};
 });
 const offline=process.env.NIGHTRELAY_OFFLINE;
 delete process.env.NIGHTRELAY_OFFLINE;
 try{
  const source=[...entries,...olderSource];
  const multi=await swissPrepared(root,patch,{
   discover:async()=>({state:'captures ready',groups:[r.groups[0],{date:'1998-04-06',frames:olderRows}]}),
   fetch:async u=>source.find(f=>u.includes(f.item.id+'/')).csv,
   execute:async (f,dir)=>{
    const q=JSON.parse(await readFile(f));
    assert.equal(q.frames.length,6);
    assert.equal(q.frames.filter(v=>v.date===q.date).length,4);
    assert.equal(q.alternateDate,'1998-04-06');
    const views=[];
    for(const [i,row] of q.frames.entries()){
     const file='view-'+i+'.jpg',bits=Buffer.from(row.id);
     await writeFile(resolve(dir,file),bits);
     views.push({file,sha256:sha(bits),captureDate:row.date});
    }
    await writeFile(resolve(dir,'descriptor.json'),JSON.stringify({framing:'image-crop-v1',views}));
   },
  });
  assert.match(multi.status,/6 source exposures/);
  assert.equal(JSON.parse(multi.raw).views.at(-1).file,'view-5.jpg');
 }finally{if(offline===undefined)delete process.env.NIGHTRELAY_OFFLINE;else process.env.NIGHTRELAY_OFFLINE=offline;}
 console.log('PASS genuine-photo STAC selection, overlap, checked pose, same-flight grouping, no orthophoto or paid frames, bounded requests, and offline reuse');
}finally{await rm(root,{recursive:true,force:true});}

