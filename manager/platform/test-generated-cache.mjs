import fs from 'node:fs';import os from 'node:os';import path from 'node:path';import assert from 'node:assert/strict';
import {prepareGeneratedAssets,materialPlan,isMassBuildFailure} from './build.mjs';
import {generatedKey,restoreGenerated,storeGenerated} from './generated-cache.mjs';
const root=fs.mkdtempSync(path.join(os.tmpdir(),'nr-cache-'));
const engine={root:path.join(root,'UE'),version:'5.9.0',fingerprint:'fixture-ue',association:'5.9'};const host='win32';
const mats=['M_Surface','M_NRFinish','M_NRCityHardware','M_NRShopSurface','M_NRWindowGlass','M_NRMirror','M_NRPortrait','M_NRSignal','M_NREnamel','M_NRTransitGlass','M_NRWalkSurface','T_NRWalkSurface','M_NRUnderstory','M_NRPolyhouse','M_NRSolarGlass','T_NRSolarSurface','M_NRMappedFacade','M_NRCladding','M_NRGlazing','M_NRRoof','M_NRSign','M_NRStreetKit','M_NRMeshFence','T_NRSignAtlas','M_Water','M_Facade','T_White','T_Facade','T_Asphalt','T_NRAggregate','M_NRAsphalt','M_Road','M_Marking','M_Walk','M_Bark','M_Leaf','M_Grass','M_WindowDetail','M_DoorDetail'].map(n=>n+'.uasset');
const vehicles=['SM_TransitBus','SM_TransitRail','SM_TransitAircraft','SM_TransitBoat'].map(n=>n+'.uasset');
const nested=['Foliage/SM_NRForestBroadleaf/SM_NRForestBroadleaf/Materials/tree_small_02_branches.uasset','FoliageMaterialBases/M_Foliage_54bd2060f8fdb686.uasset','SM_NRForestBroadleaf.uasset'];
const log=path.join(root,'build.log'),cache=path.join(root,'Data','BuildCache','GeneratedAssets');
let materialCalls=0,transitCalls=0,failTransit=false,deferred=false;
const editor=materialPlan(root,engine,host).editor;fs.mkdirSync(path.dirname(editor),{recursive:true});fs.writeFileSync(editor,'editor');
function stage(name,material='script-m',transit='script-t'){
 const dir=path.join(root,name),scripts=path.join(dir,'Project','BuildAssets');fs.mkdirSync(scripts,{recursive:true});
 for(const [n,v] of [['generate.py',material],['transit_import.py',transit],['transit_geometry.py','geometry'],['architectural_materials.py','arch']])fs.writeFileSync(path.join(scripts,n),v);
 return dir;
}
function write(stage,group,names){const src=path.join(stage,group,'Content','NightRelayGenerated'),dest=path.join(stage,'Project','Content','NightRelayGenerated');fs.mkdirSync(src,{recursive:true});fs.mkdirSync(dest,{recursive:true});for(const n of names){const s=path.join(src,n),d=path.join(dest,n);fs.mkdirSync(path.dirname(s),{recursive:true});fs.mkdirSync(path.dirname(d),{recursive:true});fs.writeFileSync(s,n);fs.copyFileSync(s,d,fs.constants.COPYFILE_EXCL);}}
const opts={host,materials(s){materialCalls++;write(s,'MaterialProject',mats);return deferred?'deferred-to-cook':'rendering-enabled';},transit(s){transitCalls++;if(failTransit)return {mode:'runtime-fallback'};write(s,'TransitProject',[...vehicles,...nested]);return {mode:'generated'};}};
try{
 const a=prepareGeneratedAssets(root,stage('first'),engine,log,opts);assert.equal(a.materialMode,'rendering-enabled');assert.equal(materialCalls,1);assert.equal(transitCalls,1);
 const b=prepareGeneratedAssets(root,stage('second'),engine,log,opts);assert.equal(b.materialMode,'verified-cache');assert.equal(b.transitAssets.reused,true);assert.equal(materialCalls,1);assert.equal(transitCalls,1);
 for(const n of nested)assert(fs.existsSync(path.join(root,'second','Project','Content','NightRelayGenerated',n)),'missing restored nested asset '+n);
 console.log('PASS unchanged source: both editor invocations skipped + nested Foliage restored');
 const c=prepareGeneratedAssets(root,stage('changed-material','new-m'),engine,log,opts);assert.equal(c.materialMode,'rendering-enabled');assert.equal(c.transitAssets.reused,true);assert.equal(materialCalls,2);assert.equal(transitCalls,1);console.log('PASS independent script invalidation');
 const missStage=stage('changed-transit','new-m','new-t');
 const missDest=path.join(missStage,'Project','Content','NightRelayGenerated');
 write(missStage,'OldTransit',['SM_TransitBus.uasset',...nested]);
 const cm=prepareGeneratedAssets(root,missStage,engine,log,{...opts,transit(s){assert(!fs.existsSync(path.join(missDest,'Foliage')));assert(!fs.existsSync(path.join(missDest,'SM_NRForestBroadleaf.uasset')));transitCalls++;write(s,'TransitProject',[...vehicles,...nested]);return {mode:'generated'};}});
 assert.equal(cm.transitAssets.mode,'generated');console.log('PASS transit cache miss cleans stale SM_NR and Foliage before re-import');
 const transitEntry=fs.readFileSync(path.join(missDest,'.transit.cachekey'),'utf8').trim();assert(/^[a-f0-9]{64}$/.test(transitEntry));fs.writeFileSync(path.join(cache,transitEntry,'assets',nested[0]),'tampered');
 const d=prepareGeneratedAssets(root,stage('damaged','new-m','new-t'),engine,log,opts);assert.equal(d.materialMode,'verified-cache');assert.equal(d.transitAssets.reused,undefined);assert.equal(materialCalls,2);assert.equal(transitCalls,3);console.log('PASS corrupted nested asset rejected and regenerated');
 const e=prepareGeneratedAssets(root,stage('repaired','new-m','new-t'),engine,log,opts);assert.equal(e.transitAssets.reused,true);assert.equal(transitCalls,3);console.log('PASS regenerated nested entry published');
 deferred=true;failTransit=true;for(const n of ['failed-a','failed-b'])prepareGeneratedAssets(root,stage(n,'deferred','failed'),engine,log,opts);assert.equal(materialCalls,4);assert.equal(transitCalls,5);console.log('PASS deferred and failed output never cached');
 deferred=false;failTransit=false;const changed={...engine,fingerprint:'updated-ue'};prepareGeneratedAssets(root,stage('engine-update'),changed,log,opts);assert.equal(materialCalls,5);assert.equal(transitCalls,6);console.log('PASS engine fingerprint invalidation');
 const colKey=generatedKey('materials',engine,editor,[path.join(root,'first','Project','BuildAssets','generate.py')]);
 const colSrc=path.join(root,'col-src'),colDest=path.join(root,'col-dest'),colCache=path.join(root,'col-cache');
 fs.mkdirSync(colSrc,{recursive:true});fs.mkdirSync(colDest,{recursive:true});fs.writeFileSync(path.join(colSrc,'M_Surface.uasset'),'new');fs.writeFileSync(path.join(colDest,'M_Surface.uasset'),'existing');
 storeGenerated(colCache,colKey,colSrc,['M_Surface.uasset']);
 assert.throws(()=>restoreGenerated(colCache,colKey,colDest,['M_Surface.uasset']),/destination collision/);assert.equal(fs.readFileSync(path.join(colDest,'M_Surface.uasset'),'utf8'),'existing');console.log('PASS no overwrite on collision');
 assert(!isMassBuildFailure('C:\\Work\\NRGameMode.cpp(58,1): fatal error C1083: include "Engine/SkyAtmosphere.h"'));assert(isMassBuildFailure('C:\\Work\\Plugins\\NRMassTraffic\\Source\\NRMassTraffic\\Private\\NRMassTrafficSubsystem.cpp(42,1): error C2027: undefined type'));assert(isMassBuildFailure('C:\\Work\\NRGameMode.cpp(23,1): fatal error C1083: Cannot open include file: \'MassEntityTypes.h\''));assert(!isMassBuildFailure('LogPluginManager: Mounting Project plugin NRMassTraffic\nERROR: Cook failed'));assert(!isMassBuildFailure('AutomationTool exiting with ExitCode=6'));console.log('PASS Mass fallback only on specific diagnostic');
}finally{fs.rmSync(root,{recursive:true,force:true});}
