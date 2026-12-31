import assert from 'node:assert/strict';
import {providerCatalogue,validateProvider,normalizeProviderFeatures} from './agency-road-paint-sources.mjs';
import {loadAgencyRoadPaint,assembleAgencyRoadPaint} from './agency-road-paint.mjs';
const real=providerCatalogue[0],box=[-122.36,47.61,-122.33,47.64],line=[[-122.34931,47.61682],[-122.34831,47.61682]];
const mock={id:'metric-test',name:'Example city: synthetic test only',source:'https://data.example.com/paint',license:'https://data.example.com/license',
 bounds:box,host:'data.example.com',url:'https://data.example.com/query',where:"status='built'",
 fields:{id:'oid',pattern:'stroke',color:'hue',width:'size'},patterns:{SKIP:[1.5,1.0]},colors:{W:'white'},widths:{M:12},requiredValues:{status:['built']}};
const feature=(properties)=>({properties,geometry:{type:'LineString',coordinates:line}});
const road=(i,y=0)=>({id:'way/'+i,properties:{highway:'primary',width:'7'},geometry:{type:'LineString',coordinates:line.map(p=>[p[0],p[1]+y])}});
const response=[feature({oid:241,stroke:'SKIP',hue:'W',size:'M',status:'built'}),feature({oid:242,stroke:'SKIP',hue:'W',size:'M',status:'design'}),feature({oid:243,stroke:'UNKNOWN',hue:'W',size:'M',status:'built'})];
assert.deepEqual(normalizeProviderFeatures(mock,{features:response}).map(r=>[r.id,r.dashM,r.gapM,r.providerLabel]),[[241,1.5,1,'Example city: synthetic test only']]);
assert.throws(()=>validateProvider({...mock,url:'http://data.example.com/query'}));
assert.throws(()=>validateProvider({...mock,host:'wrong.example.com'}));
assert.throws(()=>validateProvider({...mock,patterns:{SKIP:[1e4,1]}}));
assert.throws(()=>validateProvider({...mock,license:''}));
const joined=await loadAgencyRoadPaint(box,async(url,host)=>{
 const q=new URL(url);assert.equal(q.hostname,host);
 if(host===real.host)throw Error('temporary test outage');
 assert.match(q.searchParams.get('outFields'),/status/);
 return Buffer.from(JSON.stringify({features:response}));
},[real,mock]);
assert.equal(joined.length,1);
const cat=assembleAgencyRoadPaint(box,joined,[road(1)]);
assert.ok(cat.length>10&&cat.every(x=>x.providerId==='metric-test'&&x.paintWidthCm===12&&x.sourceId===241));
assert.ok(cat.every(x=>x.licenseUrl===mock.license&&x.sourceUrl===mock.source));
console.log('PASS second field schema / metres / explicit built status / widths / provenance / blocked endpoints / partial provider failure');
