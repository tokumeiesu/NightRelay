// Cheap, deterministic checks against the staged source and selected installed SDK.
// This is not a replacement for UHT/UBT/MSVC or actual editor/game compilation.
import fs from 'node:fs';
import path from 'node:path';
const regular=p=>{try{return fs.statSync(p).isFile();}catch{return false;}};
const directory=p=>{try{return fs.statSync(p).isDirectory();}catch{return false;}};
const listCpp=dir=>fs.readdirSync(dir,{withFileTypes:true}).flatMap(e=>{const p=path.join(dir,e.name);return e.isDirectory()?listCpp(p):e.isFile()&&/\.(cpp|h|inl)$/.test(e.name)?[p]:[];});
// Target the regressed GameMode member definitions rather than rejecting
// ordinary free functions. Preserve line offsets when masking C++ trivia.
const gameModeInl=new Set(['NRRoadPaintRuntime.inl','NRRoadFixturesRuntime.inl']);
function maskCpp(source){
 const trivia=/R"([^ ()\\\t\r\n]{0,16})\([\s\S]*?\)\1"|\/\*[\s\S]*?(?:\*\/|$)|\/\/[^\r\n]*|"(?:\\[\s\S]|[^"\\])*"|'(?:\\[\s\S]|[^'\\\r\n])*'/g;
 return source.replace(trivia,t=>t.replace(/[^\r\n]/g,' '));
}
function gameModeMemberShadows(source){
 const code=maskCpp(source), conflicts=[];
 const definition=/^[\t ]*[\w:<>,*&\t ]*\bANRGameMode::[A-Za-z_]\w*\s*\([^;{}]*?\)\s*(?:(?:const|noexcept|override|final)\s*)*\{/gm;
 for(let match;(match=definition.exec(code));){
  let end=definition.lastIndex,depth=1;
  while(end<code.length&&depth){if(code[end]==='{')++depth;else if(code[end]==='}')--depth;++end;}
  const local=/\b(?:auto|double|float|int32|int64|AActor|TObjectPtr\s*<\s*AActor\s*>)\s*(?:[*&]\s*)*(Owner|CenterLon)\s*(?=[=;{])/g;
  const body=code.slice(definition.lastIndex,end);
  for(const found of body.matchAll(local)){
   const line=code.slice(0,definition.lastIndex+found.index).split('\n').length;
   const member=found[1]==='Owner'?'AActor::Owner':'ANRGameMode::CenterLon';
   conflicts.push({line,message:'Local '+found[1]+' shadows '+member+' (C4458). Rename the local without changing UE warning policy.'});
  }
  definition.lastIndex=end;
 }
 return conflicts;
}
// Restrict mandatory path checks to Engine module paths used by our own runtime module.
// Other modules, generated headers and plugin-specific include roots are UBT's job.
export function checkCompileSource(project,engineRoot){
 const dir=path.join(project,'Source','NightRelay'),sdk=path.join(engineRoot,'Engine','Source','Runtime');
 const rules=path.join(dir,'NightRelay.Build.cs'),declared=regular(rules)?fs.readFileSync(rules,'utf8'):'';
 const modules=['Engine',...['UMG','Slate','SlateCore'].filter(n=>declared.includes('"'+n+'"'))];
 const roots=modules.flatMap(m=>['Classes','Public'].map(n=>path.join(sdk,m,n))).filter(directory);
 const errors=[],warnings=[],headers=new Set();
 if(!roots.length)warnings.push('Installed Engine public header directories unavailable for static inspection; UBT remains authoritative.');
 const push=(file,line,message)=>errors.push(`${path.relative(project,file).replaceAll('\\','/')}:${line}: ${message}`);
 for(const file of listCpp(dir)){
  const source=fs.readFileSync(file,'utf8'),lines=source.split(/\r?\n/);
  if(gameModeInl.has(path.basename(file)))for(const item of gameModeMemberShadows(source))push(file,item.line,item.message);
  const waterStart=source.indexOf('void ANRGameMode::UpdateWaterVisual()'),waterEnd=source.indexOf('void ANRGameMode::PollWater()',waterStart);
  if(waterStart>=0&&waterEnd>waterStart){const water=source.slice(waterStart,waterEnd);if(/\bdouble\s+Schema\s*=\s*0\s*,\s*X\s*=\s*0\s*,\s*Y\s*=\s*0/.test(water)&&/for\s*\(\s*int32\s+[XY]\s*=/.test(water))push(file,source.slice(0,waterStart).split(/\r?\n/).length,'Bathymetry grid loop shadows JSON tile coordinates (C4456).');}
  if(file.endsWith('NRCharacter.cpp')&&/\b(?:auto|USkeletalMesh)\s*\*\s*Mesh\s*=/.test(source.slice(source.indexOf('void ANRCharacter::ApplyOutfit('))))push(file,1,'Outfit local Mesh shadows ACharacter::Mesh (C4458).');
  for(let i=0;i<lines.length;i++){
   const l=lines[i],inc=l.match(/^\s*#\s*include\s*"((?:Engine|Components|GameFramework)\/[^"\r\n]+\.h)"/);
   if(inc&&roots.length){const name=inc[1];headers.add(name);if(!roots.some(r=>regular(path.join(r,name)))&&!regular(path.join(path.dirname(file),name)))push(file,i+1,`missing public Engine header: ${name}`);}
   // Known Actor member collisions. Match declarations, not enum/type references or FFacility::Role.
   if(/NRCharacter\.(?:cpp|h)$/.test(file)&&/\bNRFacility::Role\s+Role\b/.test(l))push(file,i+1,'Service parameter Role shadows AActor::Role (C4458).');
   if(file.endsWith('NRGameMode.cpp')&&/\b(?:const\s+)?(?:auto|NRFacility::Role)\s+Role\s*=/.test(l))push(file,i+1,'Service local Role shadows AActor::Role (C4458).');
   if(file.endsWith('NRLoadedMesh.h')&&/for\s*\(\s*int32\s+C\s*=/.test(l)&&/UVSnapshot->RGB/.test(l))push(file,i+1,'RGB channel loop shadows triangle parameter C (C4457).');
   if(file.endsWith('NRGameMode.cpp')){
    if(/\bauto\s*\*\s*Tiles\s*=.*SpawnActor<ACesium3DTileset>/.test(l))push(file,i+1,'Cesium local Tiles shadows global tile count (C4459).');
    if(/UTF8_TO_TCHAR\([^;]*\?/.test(l))push(file,i+1,'Evaluate ternary URL separately before UTF8_TO_TCHAR to avoid macro expansion precedence.');
    if(/\bSun\s*->\s*GetComponent\s*\(/.test(l))push(file,i+1,'Directional light: use runtime GetLightComponent() and typed Cast, not GetComponent().');
    if(/\?\s*PC->GetPawn\(\)\s*:\s*nullptr/.test(l))push(file,i+1,'Explicit APawn* conversion required for TObjectPtr/nullptr conditional.');
    if(/#\s*include\s*"Engine\/SkyAtmosphere\.h"/.test(l))push(file,i+1,'SkyAtmosphere actor is declared in Components/SkyAtmosphereComponent.h.');
   }
  }
 }
 // API member existence is a textual SDK check only; visibility/linkage is checked by UBT.
 if(roots.length){const rel='Components/DirectionalLightComponent.h';const f=roots.map(r=>path.join(r,rel)).find(regular);if(f&&!/\bSetAtmosphereSunLight\s*\(/.test(fs.readFileSync(f,'utf8')))warnings.push(`${rel}: expected SetAtmosphereSunLight declaration not found; verify SDK API before enabling atmospheric sun.`);}
 return {errors,warnings,checkedHeaders:headers.size};
}
// Extract actionable failures only from the failing stage, not previous optional asset jobs.
export function compilerDiagnostics(text,limit=12){
 const lines=text.split(/\r?\n/),items=[],seen=new Set();
 for(const l of lines){
  const m=l.match(/^\s*(.*?\.(?:cpp|h|inl|cs))\((\d+)(?:,\d+)?\)\s*:\s*(?:fatal\s+)?error\s+(C\d+|CS\d+)\s*:\s*(.*)$/i);
  const linker=l.match(/^\s*(.*?)\s*:\s*(?:fatal\s+)?error\s+(LNK\d+)\s*:\s*(.*)$/i);
  const uht=l.match(/^\s*(.*?\.(?:h|cpp))\((\d+)\)\s*:\s*Error\s*:\s*(.*)$/i);
  let x;if(m)x={file:m[1].split(/[\\/]/).pop(),line:Number(m[2]),code:m[3],message:m[4].trim()};
  else if(linker)x={file:linker[1].split(/[\\/]/).pop(),line:null,code:linker[2],message:linker[3].trim()};
  else if(uht)x={file:uht[1].split(/[\\/]/).pop(),line:Number(uht[2]),code:'UHT',message:uht[3].trim()};else continue;
  const key=JSON.stringify([x.file,x.line,x.code,x.message]);if(seen.has(key))continue;seen.add(key);items.push(x);
 }
 const hints={C4459:'Rename locals shadowing global declarations.',C2561:'Return the declared value on every active branch.',C1083:'Check public header path and module dependency against the installed UE SDK.',C2039:'Check actual runtime API and editor-only guards in the installed UE SDK.',C3861:'Function not visible at this call site. Check its declaration, namespace and include order.',C2065:'Identifier not declared in this scope. Check the first error, include order and conditional compilation.',C3536:'May be cascading from an earlier declaration/API failure.',C4456:'Rename nested local/loop variables; keep compiler warnings enabled.',C4457:'Rename locals shadowing parameters.',C4458:'Rename locals shadowing inherited members.',C3535:'Use an explicit pointer type for UE smart-pointer conversions.',C2440:'Check actual return type and explicit conversions.'};
 return {count:items.length,items:items.slice(0,limit).map(x=>({...x,hint:/GetEnvironmentVariableW|UpdateResourceW|DrawTextW/.test(x.message)?'Windows SDK macro alias leaked through third-party headers; sanitize UE member names at include boundaries.':hints[x.code]??null}))};
}
