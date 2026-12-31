import assert from 'node:assert/strict';
import {execFileSync} from 'node:child_process';
import {fileURLToPath} from 'node:url';
import {mkdtemp,writeFile,readFile,rm,stat} from 'node:fs/promises';
import {tmpdir} from 'node:os';
import {join} from 'node:path';
import {sha,tileAt} from './import-map.mjs';
import {tileCenter} from './window.mjs';
import {atlas} from './map-atlas.mjs';
import {nearPhoto,cachedNearPhoto} from './near-photo.mjs';
import {sharedTile,publishFrame} from './shared-photo.mjs';
import {composite} from './world-composite.mjs';

function jpeg(w,h,mark){
 const a=Buffer.from([255,216,255,192,0,8,8,0,0,0,0,3,255,217]);
 a.writeUInt16BE(h,7);a.writeUInt16BE(w,9);a[11]=mark;return a;
}
const root=await mkdtemp(join(tmpdir(),'nr-shared-photo-'));
const env=process.env.NIGHTRELAY_GEO_PYTHON;
try{
 delete process.env.NIGHTRELAY_GEO_PYTHON;
 const lat=32.84280,lon=129.83555,c=tileAt(lat,lon,18),p={z:17,x:c.x>>1,y:c.y>>1};
 const t={z:14,x:p.x>>3,y:p.y>>3};
 const getRoad=async()=>null;
 const trace=[];
 const get=async(url,host)=>{
   trace.push(url);
   if(host==='gibs.earthdata.nasa.gov')return jpeg(2048,1024,0);
   const m=url.match(/\/18\/(\d+)\/(\d+)\.jpg$/);
   assert(m&&host==='cyberjapandata.gsi.go.jp');
   return jpeg(256,256,(parseInt(m[1])+parseInt(m[2]))%127);
 };
 await atlas(lat,lon,18,root,get);
 const frames=join(root,'map-atlas','shared-17-'+p.x+'-'+p.y+'.json');
 const meta=JSON.parse(await readFile(frames,'utf8'));
 const downloaded=trace.length;
 const ground=await nearPhoto(root,p,join(root,'ground'),{getBytes:()=>{throw Error('unexpected repeat imagery')}});
 assert(ground.ready&&ground.photoId===meta.id);
 assert.equal(trace.length,downloaded);
 const span=40075016.68557849*Math.cos(tileCenter(t).lat*Math.PI/180)/131072;
 const ring=[[.3,.3],[.4,.3],[.4,.41],[.3,.41]].map(q=>q.map((v,i)=>(v-4+(i===0?p.x%8:p.y%8))*span));
 const roofs=await composite(root,p,join(root,'roof'),{load:async()=>({source:'Fixture measured roof',roads:[],buildings:[
   {id:'fixture',ring,observedHeight:8,heightProvenance:'overture:height'}]}),loadNC:getRoad,loadSurvey:getRoad,capture:getRoad});
 assert(roofs.ready&&roofs.buildings.length===1&&roofs.image.photoId===ground.photoId);
 const before=(await stat(frames)).mtimeMs;
 const saved=await cachedNearPhoto(root,p,join(root,'strictly-local'));
 assert(saved.ready&&saved.photoId===meta.id);
 const runCached=id=>{
  execFileSync(process.execPath,[fileURLToPath(new URL('./near-photo.mjs',import.meta.url)),
   String(p.x),String(p.y),id,'--cache-only'],{env:{...process.env,NIGHTRELAY_WORLD_DIR:root},timeout:1500});
  return readFile(join(root,'runtime',id+'.near.json'),'utf8').then(JSON.parse);
 };
 const cold=await runCached('1'.repeat(32));
 assert(cold.ready&&cold.photoId===meta.id);
 for(let i=0;i<4;i++){
   const child={z:18,x:p.x*2+i%2,y:p.y*2+Math.floor(i/2)};
   const d=await sharedTile(root,child),g=await readFile(join(root,'ground',i+'.jpg')),r=await readFile(join(root,'roof',i+'.jpg'));
   assert.equal(d.id,meta.id);assert(d.bytes.equals(g)&&g.equals(r));assert.equal(meta.sha256[i],sha(g));
 }
 assert.equal((await stat(frames)).mtimeMs,before);
 const offset=c.x%2+(c.y%2)*2;
 await writeFile(join(root,'map-atlas','shared-18-'+c.x+'-'+c.y+'-'+meta.sha256[offset]+'.jpg'),jpeg(256,256,0));
 assert.equal(await sharedTile(root,c),null);
 const corrupted=await runCached('2'.repeat(32));
 assert(!corrupted.ready&&corrupted.reason==='Canonical imagery incomplete');
 await assert.rejects(()=>stat(join(root,'runtime','2'.repeat(32)+'.near','0.jpg')));
 await nearPhoto(root,p,null);assert.equal((await sharedTile(root,c)).id,meta.id);
 const images=await Promise.all([0,1,2,3].map(i=>readFile(join(root,'ground',i+'.jpg'))));
 await assert.rejects(()=>publishFrame(root,{...p,x:-1},images,'bad'));
 await assert.rejects(()=>publishFrame(root,p,images.slice(0,3),'bad'));
 const policy=process.env.NIGHTRELAY_NONCOMMERCIAL;
 process.env.NIGHTRELAY_NONCOMMERCIAL=policy==='0'?'1':'0';
 try{assert.equal(await sharedTile(root,c),null);}
 finally{if(policy===undefined)delete process.env.NIGHTRELAY_NONCOMMERCIAL;else process.env.NIGHTRELAY_NONCOMMERCIAL=policy;}
 console.log('PASS exact four imagery JPEG hashes reused by selected map, near ground and roof worker; no extra provider access, malformed/partial/corrupt or wrong policy rejected');
}finally{
 if(env!==undefined)process.env.NIGHTRELAY_GEO_PYTHON=env;
 await rm(root,{recursive:true,force:true});
}
