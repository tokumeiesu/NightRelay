import assert from 'node:assert/strict';import fs from 'node:fs';import os from 'node:os';import path from 'node:path';import {discoverVehicle} from './vehicle-assets.mjs';import {stageProject} from './build.mjs';import {fileURLToPath} from 'node:url';
const root=fs.mkdtempSync(path.join(os.tmpdir(),'nrvehicle-'));const prev=process.env.NIGHTRELAY_CHAOS;try{delete process.env.NIGHTRELAY_CHAOS;assert.equal(discoverVehicle(root),null);const content=path.join(root,'Templates','TP_VehicleBP','Content'),bp=path.join(content,'VehicleTemplate','Blueprints','SportsCar_Pawn.uasset');fs.mkdirSync(path.dirname(bp),{recursive:true});fs.writeFileSync(bp,'fixture');const v=discoverVehicle(root);assert.equal(v.classPath,'/Game/VehicleTemplate/Blueprints/SportsCar_Pawn.SportsCar_Pawn_C');const source=path.resolve(path.dirname(fileURLToPath(import.meta.url)),'../..'),stage=path.join(root,'stage');const p=stageProject(source,stage,{association:'5.9',root});assert(JSON.parse(fs.readFileSync(p)).Plugins.find(x=>x.Name==='ChaosVehiclesPlugin').Enabled);assert(fs.existsSync(path.join(stage,'Content','VehicleTemplate','Blueprints','SportsCar_Pawn.uasset')));assert(fs.readFileSync(path.join(stage,'Config','DefaultGame.ini'),'utf8').includes(v.classPath));
const ini=path.join(content,'..','Config','TemplateDefs.ini');
fs.mkdirSync(path.dirname(ini),{recursive:true});
fs.writeFileSync(ini,'SharedContentPacks=(MountName="Vehicles",DetailLevels=("Standard"))\nSharedContentPacks=(MountName="Input",DetailLevels=("High"))\n;SharedContentPacks=(MountName="Input",DetailLevels=("Low"))\n');
const packs=path.join(root,'Templates','TemplateResources');
for(const [level,mount,asset] of [['Standard','Vehicles','SportsCar/SKM_SportsCar'],['High','Input','Touch/UI_Thumbstick'],['Low','Input','Touch/Unused']]){
    const file=path.join(packs,level,mount,'Content',asset+'.uasset');
    fs.mkdirSync(path.dirname(file),{recursive:true});
    fs.writeFileSync(file,level);
}
const shared=path.join(root,'shared');
stageProject(source,shared,{association:'5.9',root});
const cooked=fs.readFileSync(path.join(shared,'Config','DefaultGame.ini'),'utf8');
for(const dir of ['Vehicles','Input'])assert.ok(cooked.includes('+DirectoriesToAlwaysCook=(Path="/Game/'+dir+'")'));
assert.equal(fs.readFileSync(path.join(shared,'Content/Vehicles/SportsCar/SKM_SportsCar.uasset'),'utf8'),'Standard');
assert.equal(fs.readFileSync(path.join(shared,'Content/Input/Touch/UI_Thumbstick.uasset'),'utf8'),'High');
assert.equal(fs.existsSync(path.join(shared,'Content/Input/Touch/Unused.uasset')),false);
const first=discoverVehicle(root).fingerprint;
assert.notEqual(first,v.fingerprint);
fs.appendFileSync(path.join(packs,'High/Input/Content/Touch/UI_Thumbstick.uasset'),'changed');
assert.notEqual(discoverVehicle(root).fingerprint,first);
process.env.NIGHTRELAY_CHAOS='0';const p2=stageProject(source,path.join(root,'disabled'),{association:'5.9',root});assert(!JSON.parse(fs.readFileSync(p2)).Plugins.find(x=>x.Name==='ChaosVehiclesPlugin').Enabled);console.log('PASS template discovery / staged cook configuration / opt-out');}finally{if(prev===undefined)delete process.env.NIGHTRELAY_CHAOS;else process.env.NIGHTRELAY_CHAOS=prev;fs.rmSync(root,{recursive:true,force:true});}
