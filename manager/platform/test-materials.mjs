import assert from 'node:assert/strict';
import fs from 'node:fs';import os from 'node:os';import path from 'node:path';
import {materialPlan,materialArgs,generateMaterials} from './build.mjs';
import {uatArgs} from './targets.mjs';
const tmp=fs.mkdtempSync(path.join(os.tmpdir(),'nr-materials-'));
const e={root:path.join(tmp,'UE with spaces'),association:'5.9'};
const host='win32';const assets=['M_Surface','M_NRMappedFacade','M_Water','M_Facade','T_White','T_Facade','T_Asphalt','T_NRAggregate','M_NRAsphalt','M_Road','M_Marking','M_Walk','M_Bark','M_Leaf','M_Grass','M_WindowDetail','M_DoorDetail'];
try{
 process.env.NIGHTRELAY_PROGRESS_FILE=path.join(tmp,'progress.json');
 const editor=materialPlan(tmp,e,host).editor;fs.mkdirSync(path.dirname(editor),{recursive:true});fs.writeFileSync(editor,'mock');
 const args=materialArgs(materialPlan(tmp,e,host));assert(args.includes('-AllowCommandletRendering'));assert(args.includes('-culture=en'));assert(args.includes('-language=en'));assert(!args.includes('-nullrhi'));
 assert(uatArgs('windows','win32','x','y').includes('-cook'));
 const run=(name,mode)=>{
  const stage=path.join(tmp,name),log=path.join(stage,'test.log');fs.mkdirSync(stage);const calls=[];
  const executor=(exe,args,opts)=>{
   const progress=JSON.parse(fs.readFileSync(process.env.NIGHTRELAY_PROGRESS_FILE,'utf8'));assert.match(progress.phase,/Material generation/);assert.equal(progress.log,log);
   assert.equal(exe,editor);const defer=opts.env.NIGHTRELAY_DEFER_MATERIAL_COMPILE==='1';calls.push({defer,project:args[0]});
   assert.equal(args.includes('-nullrhi'),defer);assert.equal(args.includes('-AllowCommandletRendering'),!defer);
   const dir=path.join(path.dirname(args[0]),'Content','NightRelayGenerated');fs.mkdirSync(dir,{recursive:true});
   if(!defer&&mode==='retry'){fs.writeFileSync(path.join(dir,'M_Surface.uasset'),'partial');return {status:4294967295};}
   if(mode==='both-fail')return {status:1};
   if(mode==='graph-failure'){fs.writeFileSync(opts.env.NIGHTRELAY_MATERIAL_GRAPH_ERROR,'Material wiring failed A');return {status:4294967295};}
   for(const a of assets)if(!(mode==='missing-asset'&&a==='M_Facade'))fs.writeFileSync(path.join(dir,a+'.uasset'),'fixture '+a);
   if(mode!=='missing-marker')fs.writeFileSync(opts.env.NIGHTRELAY_MATERIAL_MARKER,defer?'deferred-to-cook':'rendering-enabled');
   return {status:0};
  };
  if(mode==='graph-failure'){assert.throws(()=>generateMaterials(stage,e,log,{execute:executor,host}),/Material graph compatibility: Material wiring failed A/);assert.equal(calls.length,1);assert(!fs.existsSync(path.join(stage,'Project','Content','NightRelayGenerated')));}
  else if(['both-fail','missing-asset','missing-marker'].includes(mode)){
   assert.throws(()=>generateMaterials(stage,e,log,{execute:executor,host}),/Both material generation attempts failed/);assert.equal(calls.length,2);assert(!fs.existsSync(path.join(stage,'Project','Content','NightRelayGenerated')));
  }else{
   assert.equal(generateMaterials(stage,e,log,{execute:executor,host}),mode==='retry'?'deferred-to-cook':'rendering-enabled');
   assert.equal(calls.length,mode==='retry'?2:1);
   for(const a of assets)assert.equal(fs.readFileSync(path.join(stage,'Project','Content','NightRelayGenerated',a+'.uasset'),'utf8'),'fixture '+a);
   if(mode==='retry'){assert.notEqual(calls[0].project,calls[1].project);assert.match(fs.readFileSync(log,'utf8'),/"signedStatus":-1/);assert.match(fs.readFileSync(log,'utf8'),/Cook must succeed/);}
  }
 };
 for(const mode of ['success','retry','both-fail','missing-asset','missing-marker','graph-failure']){run(mode,mode);console.log('PASS mock material generation: '+mode);}
 const source=new URL('../../game/Source/',import.meta.url);for(const name of ['NightRelay.Target.cs','NightRelayEditor.Target.cs'])assert.match(fs.readFileSync(new URL(name,source),'utf8'),/DefaultBuildSettings = BuildSettingsVersion.Latest;/);
 console.log('PASS target rules source setting (static, not UBT compile)');
}finally{delete process.env.NIGHTRELAY_PROGRESS_FILE;fs.rmSync(tmp,{recursive:true,force:true});}
