
import assert from 'node:assert/strict';
import {mkdtemp,readFile,writeFile,rm} from 'node:fs/promises';
import {tmpdir} from 'node:os';
import {resolve} from 'node:path';
import {sha} from './import-map.mjs';
import {acquisitionFromFeature,approvedAcquisition,chooseAngleAcquisitions,detectorURL,BANDS} from './sentinel-angle-intake.mjs';
import {prepareSatelliteAngles,cachedSatelliteAngles,angleComparison,blendWeights,viewSummary} from './sentinel-view.mjs';
const d='2026-10-02',t={z:14,x:14100,y:6607},time=()=>Date.parse('2026-12-17T08:00:00Z');
const make=(i,orbit,day=d)=>{
 const raw=day.replaceAll('-',''),id='S2A_52SEB_'+raw+'_'+i+'_L2A';
 return {id,properties:{datetime:day+'T02:18:34.215Z','s2:product_uri':'S2A_MSIL2A_'+raw+'T020000_N0513_R'+('00'+orbit).slice(-3)+'_T52SEB_'+raw+'T040000.SAFE'},
 assets:{granule_metadata:{type:'application/xml',roles:['metadata'],href:'https://sentinel-cogs.s3.us-west-2.amazonaws.com/sentinel-s2-l2a-cogs/52/S/EB/'+day.slice(0,4)+'/'+Number(day.slice(5,7))+'/'+id+'/granule_metadata.xml'},
 'red-jp2':{href:'s3://sentinel-s2-l2a/tiles/52/S/EB/'+day.slice(0,4)+'/'+Number(day.slice(5,7))+'/'+Number(day.slice(8))+'/'+i+'/R10m/B04.jp2'}}};
};
const id=(i,r)=>acquisitionFromFeature(make(i,r));
const a1=id(0,60),a2=id(1,103);
a1.captureTime='2026-10-02T02:08:23.400Z';
const dup=id(2,60);
assert(a1&&a2);assert.equal(detectorURL(a2,'B04'),'https://sentinel-s2-l2a.s3.eu-central-1.amazonaws.com/tiles/52/S/EB/2026/10/2/1/qi/DETFOO_B04.jp2');
assert(!approvedAcquisition({...a1,metadataURL:a1.metadataURL+'?anything'}));
assert(!approvedAcquisition({...a1,redJP2:a2.redJP2}));
assert(!approvedAcquisition({...a1,sensor:'S2B'}));
assert.throws(()=>detectorURL(a1,'B99'));
const fake=make(0,60);fake.properties['s2:product_uri']=make(0,60,'2026-10-03').properties['s2:product_uri'];
assert(!acquisitionFromFeature(fake));
const r=(a,cloud)=>({id:a.id,cloud,acquisition:a});
assert.deepEqual(chooseAngleAcquisitions([r(a1,4)],[r(dup,1),r(a2,10),r(a2,9)]).map(s=>s.orbit),[60,103]);
const reply=angle=>{
 const z=angle*Math.PI/180;
 return Array.from({length:9},()=>({detector:angle<0?2:12,enu:[Math.sin(z),0,Math.cos(z)]}));
};
const fakeRows=xs=>xs.map(s=>({...s,tileId:'S2A_OPER_MSI_L2A_TL_2APS_20261002T034854_A011041_T52SEB_N05.13',
  spacingM:5000,absoluteOrbit:11041,xmlSHA256:'a'.repeat(64),directions:Object.fromEntries(BANDS.map(b=>[b,reply(s.orbit===60?-8.44:10.22)]))}));
const f1=Buffer.from('<?xml version="1.0"?>\n<Level-2A_Tile_ID test="fixture"/>');
const f2=Buffer.alloc(2500);Buffer.from('0000000c6a5020200d0a870a','hex').copy(f2);
const initial=process.env.NIGHTRELAY_OFFLINE;delete process.env.NIGHTRELAY_OFFLINE;
const w=await mkdtemp(resolve(tmpdir(),'nr-angle-quality-'));
try{
 let calls=[];
 const report=await prepareSatelliteAngles(w,t,[a1,a2],{now:time,
   fetch:async(url,host,cap,deadline)=>{
    assert.equal(host,new URL(url).hostname);
    assert(deadline<=5500&&cap<=1600*1024);
    calls.push(url);
    return url.endsWith('.jp2')?f2:f1;
   },run:async request=>{
    const q=JSON.parse(await readFile(request,'utf8'));
    assert.deepEqual(q.tile,t);assert.equal(q.scenes.length,2);
    return fakeRows(q.scenes);
   }});
 assert.equal(calls.length,8);assert.equal(report.observations.length,2);
 const s=viewSummary(report);
 assert.equal(s.tracks,2);assert.equal(s.maxSeparationDeg,18.66);
 assert(s.orthoUncorrectedOffsetPxPer10m>.32&&s.orthoUncorrectedOffsetPxPer10m<.34);
 assert(!report.heightEvidence&&!report.cameraModel&&!s.geometry);
 assert(dateIndependentEdge(report));
 const weights=blendWeights(report);assert(weights[a1.id]>weights[a2.id]);
 const mixed=structuredClone(report);mixed.observations[0].directions.B02[0].detector=9;
 assert(!(a1.id in blendWeights(mixed)));
 assert.deepEqual(await cachedSatelliteAngles(w,t,{now:time}),report);
 const impossibleFetch=async()=>{throw Error('unexpected request');};
 assert.deepEqual(await prepareSatelliteAngles(w,t,[a1,a2],{now:time,fetch:impossibleFetch}),report);
 const p=resolve(w,'regions','14-14100-6607','satellite-view.commit.json');
 const hud=JSON.parse(await readFile(resolve(p,'..','satellite-view.hud.json'),'utf8'));
 assert.equal(hud.schema,1);assert.equal(hud.count,2);assert(!hud.geometry);
 const pack=JSON.parse(await readFile(p,'utf8'));
 pack.data.heightEvidence=true;pack.sha256=sha(Buffer.from(JSON.stringify(pack.data)));
 await writeFile(p,JSON.stringify(pack));assert.equal(await cachedSatelliteAngles(w,t,{now:time}),null);
 const empty=await prepareSatelliteAngles(resolve(w,'absent'),t,[],{now:time,fetch:impossibleFetch});
 assert.deepEqual(viewSummary(empty),{count:0,tracks:0,maxSeparationDeg:0,orthoUncorrectedOffsetPxPer10m:0,matchedAngleSamples:0,geometry:false});
 console.log('PASS bounded acquisition + detector masks, two real-angle families in fixture, color only, false depth rejection, no unnecessary refetch');
}finally{
 if(initial===undefined)delete process.env.NIGHTRELAY_OFFLINE;else process.env.NIGHTRELAY_OFFLINE=initial;
 await rm(w,{recursive:true,force:true});
}
function dateIndependentEdge(r){
 const x=r.observations;
 assert(x[0].date===x[1].date);
 const s=angleComparison(x);assert.equal(s.matchedAngleSamples,9);return true;
}
