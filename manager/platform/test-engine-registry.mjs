import assert from 'node:assert/strict';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import {inspectEngine,engineInfo,discoverEngines,saveSelection,buildIdentity,windowsBuildReadiness} from './engine-registry.mjs';
const temp=fs.mkdtempSync(path.join(os.tmpdir(),'nr-registry-'));
const root=path.join(temp,'Night Relay');
const options={host:'win32',env:{}};
function fixture(dir,major,minor,patch=0,change=1){
 const build=path.join(dir,'Engine','Build');fs.mkdirSync(path.join(build,'BatchFiles'),{recursive:true});
 fs.writeFileSync(path.join(build,'Build.version'),JSON.stringify({MajorVersion:major,MinorVersion:minor,PatchVersion:patch,Changelist:change}));
 fs.writeFileSync(path.join(build,'BatchFiles','RunUAT.bat'),'fixture');return dir;
}
try{
 const sdk=path.join(root,'SDK','UE');
 const a=fixture(path.join(sdk,' UE_5.9'),5,9,1),b=fixture(path.join(sdk,'UE_5.8'),5,8),c=fixture(path.join(sdk,'UE_7.0'),7,0);
 fs.mkdirSync(path.join(sdk,'UE_incomplete'));
 const legacy=fixture(path.join(root,'SDK','UE_5.7'),5,7);
 const external=fixture(path.join(temp,'External Engine'),5,9,2);
 const pdata=path.join(temp,'ProgramData');const manifest=path.join(pdata,'Epic','UnrealEngineLauncher');fs.mkdirSync(manifest,{recursive:true});
 fs.writeFileSync(path.join(manifest,'LauncherInstalled.dat'),'\uFEFF'+JSON.stringify({InstallationList:[{AppName:'UE_5.9',InstallLocation:external},{AppName:'Other',InstallLocation:'ignored'}]}));
 let catalog=discoverEngines(root,{...options,env:{ProgramData:pdata},extraRoots:[a]});
 assert.equal(catalog.engines.length,5);assert.equal(catalog.engines[0].version,'7.0.0');assert.equal(catalog.engines[0].supported,false);assert.equal(catalog.selected.root,b);assert.equal(catalog.recommended.root,b);assert(catalog.engines.find(e=>e.root===a).sources.includes('SDK/UE'));assert(catalog.engines.some(e=>e.root===legacy));
 console.log('PASS nested SDK/UE discovery / space in folder name / legacy SDK / Launcher manifest / de-duplication');
 assert.equal(inspectEngine(c,'win32').version,'7.0.0');assert.throws(()=>engineInfo(c,'win32'),/not yet enabled/);assert.throws(()=>saveSelection(root,c,options),/not yet enabled/);
 assert.equal(saveSelection(root,b,options).root,b);catalog=discoverEngines(root,options);assert.equal(catalog.selected.root,b);
 assert.equal(saveSelection(root,a,options).root,a);assert.equal(discoverEngines(root,options).selected.root,a);
 assert.equal(discoverEngines(root,{...options,env:{NIGHTRELAY_UE_ROOT:b}}).selected.root,b);assert.throws(()=>saveSelection(root,a,{...options,env:{NIGHTRELAY_UE_ROOT:b}}),/overrides/);
 fs.writeFileSync(path.join(root,'Data','UE-root.txt'),path.join(temp,'missing'));catalog=discoverEngines(root,options);assert.equal(catalog.selected,null);assert(catalog.errors.some(e=>e.source==='saved'));
 fs.writeFileSync(path.join(root,'Data','UE-root.txt'),c);assert.equal(discoverEngines(root,options).selected,null);saveSelection(root,b,options);
 console.log('PASS saved engine / explicit override / future-engine gate / missing selection recovery / rollback');
 let i=engineInfo(a,'win32'),j=engineInfo(b,'win32');const key=buildIdentity('source',i,'windows');assert.notEqual(key,buildIdentity('source',j,'windows'));assert.notEqual(key,buildIdentity('other',i,'windows'));assert.notEqual(key,buildIdentity('source',i,'android'));
 fixture(a,5,9,1,2);assert.notEqual(key,buildIdentity('source',engineInfo(a,'win32'),'windows'));
 const before=engineInfo(a,'win32');fs.writeFileSync(before.uat,'changed UAT');assert.notEqual(buildIdentity('source',before,'windows'),buildIdentity('source',engineInfo(a,'win32'),'windows'));
 console.log('PASS build identity / engine patch metadata and UAT fingerprint / target separation');
 // Complete and incomplete SDKs, binary-ready candidate, explicit local mode and old-engine removal.
 const file=(dir,name,contents='fixture')=>{const p=path.join(dir,name);fs.mkdirSync(path.dirname(p),{recursive:true});fs.writeFileSync(p,contents);return p;};
 assert.equal(windowsBuildReadiness(engineInfo(b,'win32')).ready,false);
 const complete=dir=>{file(dir,'Engine/Binaries/Win64/UnrealEditor-Cmd.exe');file(dir,'Engine/Binaries/DotNET/UnrealBuildTool/UnrealBuildTool.dll');};
 complete(b);complete(a);complete(legacy);assert.equal(windowsBuildReadiness(engineInfo(b,'win32')).ready,true);
 fs.rmSync(path.join(root,'Data','UE-root.txt'));
 assert.equal(discoverEngines(root,options).selected.root,b);
 const plugin=path.join(legacy,'Engine/Plugins/Marketplace/CesiumForUnreal');
 file(plugin,'CesiumForUnreal.uplugin',JSON.stringify({EngineVersion:'5.7.0',VersionName:'2.32.0',Modules:[{Name:'CesiumRuntime'}]}));
 file(plugin,'Binaries/Win64/UnrealEditor-CesiumRuntime.dll');file(plugin,'Source/CesiumRuntime/Public/Cesium3DTileset.h');
 assert.equal(discoverEngines(root,options).selected.root,b); // generic mode prefers recommended UE without plugin
 file(root,'Data/World/earth-preview.json','{"enabled":true,"lat":35,"lon":139}');assert.equal(discoverEngines(root,options).selected.root,legacy); // explicit preview prefers verified plugin
 file(root,'Data/World/earth-preview.json','{"enabled":false}');assert.equal(discoverEngines(root,options).selected.root,b);
 fs.rmSync(path.join(root,'Data/World/earth-preview.json'));saveSelection(root,b,options);
 fs.rmSync(a,{recursive:true});assert.equal(discoverEngines(root,options).selected.root,b);
 const identity=buildIdentity('src',engineInfo(b,'win32'),'windows');file(b,'Engine/Binaries/DotNET/UnrealBuildTool/UnrealBuildTool.dll','updated');assert.notEqual(identity,buildIdentity('src',engineInfo(b,'win32'),'windows'));
 console.log('PASS measured-world ranking / complete SDK preference / installed binary preference / explicit local / switch then remove old engine / UBT identity');

}finally{fs.rmSync(temp,{recursive:true,force:true})}
