import assert from 'node:assert/strict';
import fs from 'node:fs';import os from 'node:os';import path from 'node:path';
import {checkCompileSource,compilerDiagnostics} from './compile-preflight.mjs';
const tmp=fs.mkdtempSync(path.join(os.tmpdir(),'nr-compiler-'));
try{
 const project=path.join(tmp,'Project'),engine=path.join(tmp,'UE'),src=path.join(project,'Source','NightRelay');
 fs.mkdirSync(src,{recursive:true});
 const sdk=path.join(engine,'Engine','Source','Runtime','Engine');
 const put=(p,v='')=>{fs.mkdirSync(path.dirname(p),{recursive:true});fs.writeFileSync(p,v);};
 const gm=path.join(src,'NRGameMode.cpp');
 put(gm,'#include "Components/SkyAtmosphereComponent.h"\n#include "Engine/DirectionalLight.h"\n#include "NRGameMode.generated.h"\n#include "Cesium3DTileset.h"\nSun->GetLightComponent();\n');
 put(path.join(sdk,'Classes','Engine','DirectionalLight.h'));put(path.join(sdk,'Public','Components','SkyAtmosphereComponent.h'));
 put(path.join(sdk,'Classes','Components','DirectionalLightComponent.h'),'void SetAtmosphereSunLight(bool);');
 let r=checkCompileSource(project,engine);assert.deepEqual(r,{errors:[],warnings:[],checkedHeaders:2});
 fs.appendFileSync(gm,'#include "Engine/SkyAtmosphere.h"\nSun->GetComponent();\nauto* P=PC?PC->GetPawn():nullptr;\n');r=checkCompileSource(project,engine);assert.equal(r.errors.length,4);assert.match(r.errors.join('\n'),/missing public Engine header/);assert.match(r.errors.join('\n'),/typed Cast/);assert.match(r.errors.join('\n'),/TObjectPtr/);
 r=checkCompileSource(project,path.join(tmp,'no-sdk'));assert.equal(r.warnings.length,1);assert.equal(r.errors.length,3);
 put(gm,'#include "Components/DirectionalLightComponent.h"\n');put(path.join(sdk,'Classes','Components','DirectionalLightComponent.h'),'// SDK API changed');assert.equal(checkCompileSource(project,engine).warnings.length,1);
 const first='C:\\Build\\Project\\NRGameMode.cpp(104,247): error C2039: GetComponent';
 const diagnostic=compilerDiagnostics([first,first,'x.cpp(9,1): warning C4456: shadow','x.cpp(12,1): error C4456: Y','x.cpp(12,8): error C4456: X','x.h(6): Error: UHT message','Foo.obj : error LNK2019: unresolved','x.cpp(7,1): fatal error C1083: missing'].join('\r\n'));
 assert.equal(diagnostic.count,6);assert.equal(diagnostic.items[0].file,'NRGameMode.cpp');assert.equal(diagnostic.items[0].line,104);assert.equal(diagnostic.items[0].code,'C2039');assert.match(diagnostic.items[0].hint,/runtime API/);assert.equal(diagnostic.items[3].code,'UHT');assert.equal(diagnostic.items[4].code,'LNK2019');assert.equal(compilerDiagnostics(first+'\n'+first,0).count,1);assert.equal(compilerDiagnostics(first+'\n'+first,0).items.length,0);assert.equal(compilerDiagnostics('Warning: no compile errors').count,0);
 put(gm,'auto* Tiles=GetWorld()->SpawnActor<ACesium3DTileset>();\nTerrain->SetUrl(UTF8_TO_TCHAR(Japan?A:B));\n');
 assert.equal(checkCompileSource(project,engine).errors.length,2);
 assert.match(compilerDiagnostics('NRGameMode.cpp(90,47): error C2039: GetEnvironmentVariableW').items[0].hint,/macro alias/);
 // Reproduce the real 0.3.60 MSVC failures without rejecting legitimate field/enum references.
 put(gm,'const auto Role=Best->Role==TEXT("medical")?NRFacility::Role::Medical:NRFacility::Role::Retail;');
 put(path.join(src,'NRCharacter.cpp'),'bool ANRCharacter::UseVirtualService(NRFacility::Wallet& Wallet,NRFacility::Role Role,double Now,double Distance){return Wallet.Trade(Role,Inventory,Now,Distance,true);}');
 put(path.join(src,'NRCharacter.h'),'bool UseVirtualService(NRFacility::Wallet& Wallet,NRFacility::Role Role,double Now,double Distance);');
 put(path.join(src,'NRLoadedMesh.h'),'for(int32 C=0;C<3;++C)UVSnapshot->RGB[I*3+C]=0;');
 r=checkCompileSource(project,engine);assert.equal(r.errors.length,4);assert.equal(r.errors.filter(x=>x.includes('C4458')).length,3);assert.match(r.errors.join('\n'),/C4457/);
 put(gm,'const auto ServiceRole=Best->Role==TEXT("medical")?NRFacility::Role::Medical:NRFacility::Role::Retail;');
 put(path.join(src,'NRCharacter.cpp'),'bool ANRCharacter::UseVirtualService(NRFacility::Wallet& Wallet,NRFacility::Role ServiceRole,double Now,double Distance){return Wallet.Trade(ServiceRole,Inventory,Now,Distance,true);}');
 put(path.join(src,'NRCharacter.h'),'bool UseVirtualService(NRFacility::Wallet& Wallet,NRFacility::Role ServiceRole,double Now,double Distance);');
 put(path.join(src,'NRLoadedMesh.h'),'for(int32 Channel=0;Channel<3;++Channel)UVSnapshot->RGB[I*3+Channel]=0;');
 assert.deepEqual(checkCompileSource(project,engine).errors,[]);
 // Regression of the real .100 member scopes; unrelated declarations and
 // brace-like comments/literals must not become build-blocking diagnostics.
 const paint=path.join(src,'NRRoadPaintRuntime.inl'),fixtures=path.join(src,'NRRoadFixturesRuntime.inl');
 put(paint,['// auto* Owner=nullptr;',
 'void ANRGameMode::ClearRoadPaint(){',
 ' if(auto* Paint=RoadPaintSurface.Get())if(auto* Owner=Paint->GetOwner())Owner->Destroy();',
 '}',
 'void StandaloneProbe(){ auto* Owner = Probe(); double CenterLon=0.; }',
 'void ANRGameMode::UpdateRoadPaint(const FVector& Player,',
 ' FIntPoint Tile)',
 '{',
 ' const auto Notes = R"x(auto* Owner=nullptr;',
 ' {} const double CenterLon=0.)x";',
 ' /* comment closes fake block } and says auto* Owner=nullptr; */',
 ' if(auto* Paint=RoadPaintSurface.Get())if(auto* Owner=Paint->GetOwner())Owner->Destroy();',
 ' this->Owner=nullptr;',
 '}'].join('\n'));
 put(fixtures,['void ANRGameMode::TickMappedRoadFixtures(APawn* Pawn){',
 ' if(true){auto Start=[&](){const double CenterLon=0.;return CenterLon;};}',
 ' auto* Owner=SomeComponent->GetOwner();','}'].join('\n'));
 r=checkCompileSource(project,engine);
 assert.equal(r.errors.length,4);
 assert.deepEqual(r.errors.map(e=>e.match(/:(\d+):/)[1]).sort((a,b)=>a-b),['2','3','3','12']);
 assert.equal(r.errors.filter(x=>x.includes('shadows AActor::Owner')).length,3);
 assert.match(r.errors.join('\n'),/ANRGameMode::CenterLon/);
 put(paint,fs.readFileSync(paint,'utf8').replaceAll('auto* Owner=Paint','auto* PaintActor=Paint').replaceAll(')Owner->Destroy()',')PaintActor->Destroy()'));
 put(fixtures,fs.readFileSync(fixtures,'utf8').replaceAll('CenterLon','FixtureTileLon').replace('auto* Owner','auto* FixtureActor'));
 assert.deepEqual(checkCompileSource(project,engine).errors,[]);
 const undeclared=compilerDiagnostics(['NRGameMode.cpp(57,3): error C3861: NearPhoto not found','NRRoadFixturesRuntime.inl(75,4): error C2065: local undeclared'].join('\n'));
 assert.match(undeclared.items[0].hint,/not visible.*declaration.*include order/);
 assert.match(undeclared.items[1].hint,/not declared.*first error/);
 console.log('PASS installed Engine header checks, known source guards, unavailable SDK, API declaration warning, compiler error extraction/deduplication and bounded display');
}finally{fs.rmSync(tmp,{recursive:true,force:true});}
