import assert from 'node:assert/strict';
import fs from 'node:fs';import os from 'node:os';import path from 'node:path';
import {generateTransitAssets,materialPlan} from './build.mjs';
const root=fs.mkdtempSync(path.join(os.tmpdir(),'nr-transit-'));
const e={root:path.join(root,'UE'),association:'5.9'},host='win32';
const names=['SM_TransitBus','SM_TransitRail','SM_TransitAircraft','SM_TransitBoat'];
try{
 for(const mode of ['success','native-ensure','missing-marker','missing-mesh','collision','spawn-error']){
  const stage=path.join(root,mode),log=path.join(stage,'ue.log'),dest=path.join(stage,'Project','Content','NightRelayGenerated');fs.mkdirSync(dest,{recursive:true});fs.writeFileSync(path.join(dest,'M_Surface.uasset'),'required');
  const result=generateTransitAssets(stage,e,log,{host,execute:(exe,args,opts)=>{
   assert.equal(exe,materialPlan(stage,e,host).editor);assert(args[0].includes('TransitProject'));assert(args.some(a=>a.endsWith('transit_import.py')));assert(args.includes('-AllowCommandletRendering'));
   const dir=path.join(path.dirname(args[0]),'Content','NightRelayGenerated');fs.mkdirSync(dir,{recursive:true});
   for(const name of names)if(!(mode==='missing-mesh'&&name===names[3]))fs.writeFileSync(path.join(dir,name+'.uasset'),name);
   if(mode==='collision')fs.writeFileSync(path.join(dir,'M_Surface.uasset'),'overwrite');
   if(mode!=='missing-marker')fs.writeFileSync(opts.env.NIGHTRELAY_TRANSIT_MARKER,'transit-assets-ok');
   if(mode==='spawn-error')return {status:null,error:new Error('failed to spawn')};
   return {status:mode==='native-ensure'?1:0};
  }});
  assert.equal(result.mode,mode==='success'?'generated':'runtime-fallback');
  assert.equal(fs.readFileSync(path.join(dest,'M_Surface.uasset'),'utf8'),'required');
  for(const name of names)assert.equal(fs.existsSync(path.join(dest,name+'.uasset')),mode==='success');
  if(mode!=='success')assert.match(fs.readFileSync(log,'utf8'),/WARNING: optional transit meshes unavailable/);
  console.log('PASS optional transit isolation: '+mode);
 }
 const gen=fs.readFileSync(new URL('../../game/BuildAssets/generate.py',import.meta.url),'utf8');assert(!gen.includes('import_transit('));
}finally{fs.rmSync(root,{recursive:true,force:true});}
