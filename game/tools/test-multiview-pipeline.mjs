
import assert from 'node:assert/strict';
import {mkdtemp,mkdir,writeFile,readFile,rm} from 'node:fs/promises';
import {resolve,join} from 'node:path';
import {fileURLToPath} from 'node:url';
import {execFileSync} from 'node:child_process';
import {tmpdir} from 'node:os';
import {photogrammetry,validatePhotogrammetry,positions} from './photogrammetry.mjs';
import {composite,verifiedRPCSurfacePrior} from './world-composite.mjs';
const root=await mkdtemp(join(tmpdir(),'nr-three-source-'));
const folder=resolve(root,'composite-capture'),p={z:17,x:65536,y:65536};
const py=resolve(process.env.NR_TEST_PYTHON||process.env.NIGHTRELAY_GEO_PYTHON||'/usr/bin/python3');
const before=process.env.NIGHTRELAY_GEO_PYTHON;
process.env.NIGHTRELAY_GEO_PYTHON=py;
const no=async()=>null;
try{
 await mkdir(folder);
 const script=fileURLToPath(new URL('./test-capture-mesh.py',import.meta.url));
 execFileSync(py,['-B','-c',`
import sys, pathlib, json, hashlib, cv2, importlib.util
p=pathlib.Path(sys.argv[1])
sys.path.insert(0,str(p.parent))
spec=importlib.util.spec_from_file_location('physical_fixture',p)
f=importlib.util.module_from_spec(spec)
spec.loader.exec_module(f)
d, pics, span=f.fixture(camera_origins=[[-.65,-8.2,6.2],[.65,-8.2,6.2],[3.3,-8.0,6.35],[3.7,-7.0,6.9]])
d.pop('mesh')
d.pop('left')
d.pop('right')
d.update({'views':d.pop('origins'), 'datum':'WGS84-ellipsoid','rightsConfirmed':True,'derivativesAllowed':True,'noncommercial':False,
    'source':'Four independent synthetic house captures','license':'Free test scene generated here'})
dest=pathlib.Path(sys.argv[2])
for i,image in enumerate(pics):
 name=f'frame-{i}.png'
 item=dest/name
 cv2.imwrite(str(item),image[:,:,::-1])
 d['views'][i].update(file=name,sha256=hashlib.sha256(item.read_bytes()).hexdigest(),captureDate='2025-10-01')
(dest/'all.json').write_text(json.dumps(d))
`,script,folder],{timeout:13000});
 const name=resolve(folder,'17-65536-65536.json');
 const full=JSON.parse(await readFile(resolve(folder,'all.json'),'utf8'));
 assert(validatePhotogrammetry(full,p));
 assert(!validatePhotogrammetry({...full,source:'Sen​tinel-2 L2A orthophoto mosaic'},p));
 assert(!validatePhotogrammetry({...full,views:[...full.views,full.views[0]]},p));
 const steps=[];
 const uniquePairs=(doc)=>new Set(positions(doc).map(r=>[r.i,r.j].sort().join('-')));
 assert.equal(uniquePairs({...full,views:full.views.slice(0,2)}).size,1);
 assert(uniquePairs(full).size>=4);
 for(const count of [2,3,4]){
  await writeFile(name,JSON.stringify({...full,views:full.views.slice(0,count)}));
  const area=await photogrammetry(root,p);
  assert(area?.scene?.faces.length>100,JSON.stringify({count,state:area.status}));
  if(count===2)assert(!area.scene.fusion);
  else{
   assert(area.scene.fusion?.confirmedFaces>10,JSON.stringify({count,info:area.stats,status:area.status}));
   assert(area.scene.fusion.confirmedWalls>0,JSON.stringify({count,info:area.stats,status:area.status}));
   assert(area.scene.fusion.movedVertices>0);
   assert.equal(area.scene.fusion.maxSources,count);
  }
  const a=quality(area.scene.faces);
  assert(a.roof.points>12&&a.wall.points>10&&a.ground.points>40);
  assert(a.roof.rmse<.16&&a.wall.rmse<.16&&a.ground.rmse<.22,JSON.stringify(a));
  steps.push({count,...a,faces:area.scene.faces.length,pairs:area.stats.pairs,confirmed:area.scene.fusion,atlases:area.atlases.length});
 }
 // The observation handoff is the actual runtime composite result, not a
 // separately created diagnostic mesh. Three-plus support must survive it.
 const frame=await composite(root,p,resolve(root,'render'),{photoFirst:true,load:no,loadNC:no,loadOutlines:no,photo:no,base:no,loadSurvey:no,capture:no,loadWater:no,
  photoMesh:(...args)=>photogrammetry(...args)});
 assert.equal(frame.photogrammetry?.fusion?.confirmedFaces,steps.at(-1).confirmed.confirmedFaces);
 assert(frame.photogrammetry.textures.length>=2);
 const estimate={provenance:'overture:floor-estimate',height:12,rpcRoof:{},rpcHouseHeight:{source:'rpc-local-roof-ground-3plus-v1',
    relativeM:12,roofCells:363,groundCells:185,heightStepM:.75}};
 assert(verifiedRPCSurfacePrior(estimate));
 assert(!verifiedRPCSurfacePrior({...estimate,rpcRoof:null}));
 assert(!verifiedRPCSurfacePrior({...estimate,provenance:'plateau:measuredHeight'}));
 assert(!verifiedRPCSurfacePrior({...estimate,height:6}));
 assert(!verifiedRPCSurfacePrior({...estimate,rpcHouseHeight:{...estimate.rpcHouseHeight,groundCells:3}}));
 console.log(JSON.stringify(steps));
 console.log('PASS actual multi-angle product path, physical roof, ground and vertical walls, no fictitious house or mesh from two-only evidence');
}finally{
 if(before===undefined)delete process.env.NIGHTRELAY_GEO_PYTHON;else process.env.NIGHTRELAY_GEO_PYTHON=before;
 await rm(root,{recursive:true,force:true});
}
function quality(faces){
 const span=40075016.68557849/131072;
 const xs=[...new Map(faces.flatMap(f=>f.slice(0,3)).map(v=>[JSON.stringify(v.slice(0,6)),v])).values()];
 const ground=xs.filter(v=>v[4]-v[3]>45&&v[4]-v[5]>45);
 const roof=xs.filter(v=>v[3]-v[4]>45&&v[4]-v[5]>45);
 const wall=xs.filter(v=>v[5]-v[4]>45&&v[4]-v[3]>24);
 const east=xs.filter(v=>v[3]-v[4]>30&&v[3]-v[4]<55&&v[4]-v[5]>100);
 const stat=(rows,truth)=>({points:rows.length,rmse:rows.length?Math.sqrt(rows.reduce((a,v)=>a+truth(v)**2,0)/rows.length):null});
 return {ground:stat(ground,v=>v[2]-40),roof:stat(roof,v=>v[2]-43.4),wall:stat(wall,v=>(.5-v[1])*span-1.2),east:stat(east,v=>(v[0]-.5)*span-2.5)};
}
