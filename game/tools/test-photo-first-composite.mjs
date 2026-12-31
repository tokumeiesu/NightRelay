import assert from 'node:assert/strict';
import {mkdtemp,writeFile,readFile,mkdir,rm} from 'node:fs/promises';
import {resolve} from 'node:path';
import {tmpdir} from 'node:os';
import {execFileSync} from 'node:child_process';
import {fileURLToPath} from 'node:url';
import {composite} from './world-composite.mjs';
import {sha} from './import-map.mjs';
const root=await mkdtemp(resolve(tmpdir(),'nr-photo-first-')),p={z:17,x:65536,y:65536};
const width=40075016.68557849/131072;
const xy=(u,v)=>[(u-4)*width,(v-4)*width];
const square=(u,v)=>[[u,v],[u+.08,v],[u+.08,v+.08],[u,v+.08]].map(a=>xy(...a));
const rows=[{id:'height',heightProvenance:'overture:height',observedHeight:22,ring:square(.3,.3)},{id:'counted-floors',floors:4,ring:square(.55,.4)},{id:'outline',ring:square(.7,.52)}];
const source={schema:1,appearanceVersion:4,roads:[],buildings:rows,source:'Synthetic outline/height feed (no observed facade)'};
const f=resolve(root,'overture-vectors-v3','14-8192-8192.json');
const no=async()=>null;
process.env.NIGHTRELAY_OFFLINE='1';process.env.NIGHTRELAY_NAIP='0';process.env.NIGHTRELAY_OPEN_AERIAL='0';
process.env.NIGHTRELAY_ESTIMATED_DETAIL='1';process.env.NIGHTRELAY_NONCOMMERCIAL='0';
try{
 await mkdir(resolve(f,'..'),{recursive:true});
 const raw=Buffer.from(JSON.stringify(source));
 await writeFile(f,raw);await writeFile(f+'.sha256',sha(raw));
 const id='a'.repeat(32),path=resolve(root,'runtime',id+'.composite.json');
 execFileSync(process.execPath,[fileURLToPath(new URL('./world-composite.mjs',import.meta.url)),String(p.x),String(p.y),id,'auto'],
 {env:{...process.env,NIGHTRELAY_WORLD_DIR:root},timeout:12000});
 const produced=JSON.parse(await readFile(path,'utf8'));
 assert.equal(produced.scenePolicy,'photo-first-v1');
 assert.equal(produced.volumeFallback,'ground-with-unrendered-outlines');
 assert.equal(produced.photogrammetryStatus,'no calibrated coverage');
 assert.equal(produced.buildings.length,0);
 assert.equal(produced.footprintHints.length,3);
 assert.equal(produced.footprintCredit,source.source);
 assert(produced.footprintHints.every(h=>Object.keys(h).join()==='ring'));
 assert(!produced.photogrammetry&&!produced.finishAtlas);
 // Existing explicitly registered face images are retained as a partial
 // render input; their known building height does not authorize other walls.
 const endpoints=[[.3,.3],[.38,.3]];
 const survey={surfaces:[],credit:'Synthetic registered photo',facades:[{buildingId:'height',
   a:endpoints[0],b:endpoints[1],base:100,top:122,uv:[[.1,.1],[.9,.1],[.9,.9],[.1,.9]]}]};
 const fixture=await composite(root,p,resolve(root,'registered'),{
  photoFirst:true,load:async()=>source,loadNC:no,loadOutlines:no,loadWater:no,photo:no,base:no,
  loadSurvey:async()=>survey,capture:no,photoMesh:no
 });
 assert.equal(fixture.buildings.length,1);
 assert.equal(fixture.buildings[0].facades.filter(Boolean).length,1);
 assert(!fixture.buildings[0].layoutLevels&&!fixture.buildings[0].roofMesh);
 assert.equal(fixture.surveyCredit,survey.credit);
 assert.equal(fixture.footprintHints.length,3);
 console.log('PASS production CLI: independent height, levels and footprint are hints, not buildings; registered photo remains a face only');
}finally{await rm(root,{recursive:true,force:true});}
