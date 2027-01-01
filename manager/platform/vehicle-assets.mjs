// Use locally installed Epic template content, never redistribute it in source updates.
import fs from 'node:fs';import path from 'node:path';import {createHash} from 'node:crypto';
const names=['SportsCar_Pawn','BP_VehicleAdvSportsCar','BP_VehiclePawn','VehicleAdvPawn'];
// TemplateDefs declares mounted resources outside the vehicle template's own Content.
// Only include the two base packs used by the car; variant and commented packs are optional.
function sharedFiles(engineRoot,content,files){
    const ini=path.join(content,'..','Config','TemplateDefs.ini');
    const destinations={};
    if(!fs.existsSync(ini))return destinations;
    const used=new Set(files.map(f=>path.relative(content,f).toLowerCase()));
    for(const line of fs.readFileSync(ini,'utf8').split(/\r?\n/)){
        if(!/^\s*\+?SharedContentPacks\s*=/i.test(line))continue;
        const mount=line.match(/\bMountName\s*=\s*"?(Vehicles|Input)"?\s*[,)]/i)?.[1];
        const detail=line.match(/\bDetailLevels\s*=\s*\(\s*"?([A-Za-z0-9_]+)"?/i)?.[1];
        if(!mount||!detail)continue;
        const base=path.join(engineRoot,'Templates','TemplateResources',detail,mount,'Content');
        if(!fs.existsSync(base))continue;
        function scan(dir){
            if(fs.lstatSync(dir).isSymbolicLink())throw Error('Shared vehicle content symlink not allowed');
            for(const e of fs.readdirSync(dir,{withFileTypes:true})){
                const f=path.join(dir,e.name);
                if(e.isDirectory())scan(f);
                else if(e.isFile()&&/\.(uasset|umap|ubulk|uexp|uptnl)$/i.test(e.name)){
                    const rel=path.join(mount,path.relative(base,f));
                    if(used.has(rel.toLowerCase()))continue;
                    used.add(rel.toLowerCase());
                    destinations[f]=rel;
                    files.push(f);
                }
            }
        }
        scan(base);
    }
    return destinations;
}
function relativeAsset(v,f){return v.destinations?.[f]??path.relative(v.content,f);}
function discoverCar(engineRoot){
    if(!engineRoot)return null;
    for(const folder of ['TP_VehicleBP','TP_VehicleAdvBP']){
        const content=path.join(engineRoot,'Templates',folder,'Content');
        if(!fs.existsSync(content))continue;
        const files=[];
        function scan(dir){
            for(const e of fs.readdirSync(dir,{withFileTypes:true})){
                const p=path.join(dir,e.name);
                if(e.isDirectory())scan(p);
                else if(e.isFile()&&/\.(uasset|umap|ubulk|uexp|uptnl)$/i.test(e.name))files.push(p);
            }
        }
        scan(content);
        const file=names.map(n=>files.find(f=>path.basename(f)===n+'.uasset')).find(Boolean);
        if(!file)continue;
        const rel=path.relative(content,file).replaceAll('\\','/').replace(/\.uasset$/,'');
        if(!/^[a-zA-Z0-9_/]+$/.test(rel))continue;
        const destinations=sharedFiles(engineRoot,content,files);
        const hash=createHash('sha256');
        for(const f of files.sort()){
            const s=fs.statSync(f);
            hash.update((destinations[f]??path.relative(content,f))+'\0'+s.size+'\0'+s.mtimeMs+'\n');
        }
        return {folder,content,files,destinations,classPath:'/Game/'+rel+'.'+path.basename(rel)+'_C',fingerprint:hash.digest('hex')};
    }
    return null;
}
function stageOne(stage,v,key){
 if(!v)return;
 for(const f of v.files){
  const rel=relativeAsset(v,f);
  if(rel.startsWith('..')||path.isAbsolute(rel))throw Error('Invalid vehicle asset path');
  const dest=path.join(stage,'Content',rel);
  if(fs.existsSync(dest)){
   try{
    const ds=fs.statSync(dest),ss=fs.statSync(f);
    if(ds.isFile()&&ds.size===ss.size&&fs.readFileSync(dest).equals(fs.readFileSync(f)))continue;
   }catch{}
  }
  fs.mkdirSync(path.dirname(dest),{recursive:true});
  fs.copyFileSync(f,dest);
 }
 const ini=path.join(stage,'Config','DefaultGame.ini');
 const orig=fs.readFileSync(ini,'utf8');
 let text=orig.replace(new RegExp('^'+key+'=.*$','m'),key+'='+v.classPath);
 const dirs=[...new Set(v.files.map(f=>relativeAsset(v,f).split(path.sep)[0]).filter(d=>/^[a-zA-Z0-9_]+$/.test(d)))];
 const addLines=dirs.map(d=>'+DirectoriesToAlwaysCook=(Path="/Game/'+d+'")').filter(line=>!text.includes(line));
 if(addLines.length)text=text.replace('[/Script/UnrealEd.ProjectPackagingSettings]','[/Script/UnrealEd.ProjectPackagingSettings]\n'+addLines.join('\n'));
 if(text!==orig)fs.writeFileSync(ini,text);
}

// Optional locally installed licensed bus content. Preserve its original /Game paths.
export function discoverBus(root){if(!root)return null;const content=path.join(root,'SDK','VehicleAssets','Bus','Content');if(!fs.existsSync(content))return null;const files=[];function scan(dir){for(const e of fs.readdirSync(dir,{withFileTypes:true})){const p=path.join(dir,e.name);if(e.isSymbolicLink())throw Error('Bus content symlink not allowed');if(e.isDirectory())scan(p);else if(e.isFile()&&/\.(uasset|ubulk|uexp|uptnl)$/i.test(e.name))files.push(p);}}scan(content);const candidates=files.filter(f=>['BP_NRBus','BP_BusPawn','Bus_Pawn'].includes(path.basename(f,'.uasset'))&&f.endsWith('.uasset'));if(candidates.length!==1)return null;const rel=path.relative(content,candidates[0]).replaceAll('\\','/').replace(/\.uasset$/,'');if(!/^[a-zA-Z0-9_/]+$/.test(rel))return null;const hash=createHash('sha256');for(const f of files.sort()){const s=fs.statSync(f);hash.update(path.relative(content,f)+'\0'+s.size+'\0'+s.mtimeMs+'\n');}return {folder:'LocalBus',content,files,classPath:'/Game/'+rel+'.'+path.basename(rel)+'_C',fingerprint:hash.digest('hex')};}
export function discoverVehicle(engineRoot,root){const car=discoverCar(engineRoot),bus=discoverBus(root);if(!bus)return car;const carPaths=new Set((car?.files??[]).map(f=>relativeAsset(car,f).toLowerCase()));if(bus.files.some(f=>carPaths.has(path.relative(bus.content,f).toLowerCase())))return car;return {...(car??bus),car,bus,fingerprint:createHash('sha256').update((car?.fingerprint??'')+':'+bus.fingerprint).digest('hex')};}
export function stageVehicle(stage,v){if(!v)return;if(v.bus){stageOne(stage,v.car,'PawnClass');stageOne(stage,v.bus,'BusPawnClass');}else stageOne(stage,v,'PawnClass');}
