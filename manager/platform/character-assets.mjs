// Locally licensed UE content only. Preserve original /Game paths and never copy into source history.
import fs from 'node:fs';import path from 'node:path';import {createHash} from 'node:crypto';
const assetPath=/^\/Game\/[A-Za-z0-9_/]+\.[A-Za-z0-9_]+(?:_C)?$/;
function collect(root,mount='',found=new Map()){
 if(!root||!fs.existsSync(root)||fs.lstatSync(root).isSymbolicLink())return found;
 function scan(dir){for(const e of fs.readdirSync(dir,{withFileTypes:true})){if(e.isSymbolicLink())continue;const f=path.join(dir,e.name);if(e.isDirectory())scan(f);else if(e.isFile()&&/\.(uasset|ubulk|uexp|uptnl)$/i.test(e.name)){const rel=path.join(mount,path.relative(root,f));if(!/^[A-Za-z0-9_./\\-]+$/.test(rel))continue;const key=rel.replaceAll('\\','/').toLowerCase();if(!found.has(key))found.set(key,{f,rel});}}}scan(root);return found;
}
function result(found,mesh,anim,outfits=[]){const entries=[...found.values()].sort((a,b)=>a.rel.localeCompare(b.rel));const files=entries.map(e=>e.f),destinations=Object.fromEntries(entries.map(e=>[e.f,e.rel]));const hash=createHash('sha256');hash.update(JSON.stringify([mesh,anim,outfits]));for(const {f,rel} of entries){const s=fs.statSync(f);hash.update(rel+'\0'+s.size+'\0'+s.mtimeMs+'\n');}return {files,destinations,mesh,anim,outfits,fingerprint:hash.digest('hex')};}
function hasAsset(found,ref,anim=false){if(typeof ref!=='string'||!assetPath.test(ref))return false;const [pkg,obj]=ref.slice(6).split('.');const name=pkg.split('/').at(-1);return obj===(anim?name+'_C':name)&&found.has((pkg+'.uasset').toLowerCase());}
// User-supplied, already UE-cooked-compatible source assets (not raw FBX). Explicit approval and license required.
export function discoverLicensedCharacter(root){if(!root)return null;const base=path.join(root,'SDK','CharacterAssets'),config=path.join(base,'character.json'),content=path.join(base,'Content');if(!fs.existsSync(config))return null;let d;try{if(fs.statSync(config).size>16384)return null;d=JSON.parse(fs.readFileSync(config,'utf8'));}catch{return null;}
 if(d.schema!==1||d.approved!==true||typeof d.license!=='string'||!d.license.trim()||typeof d.attribution!=='string'||!d.attribution.trim())return null;const found=collect(content);if(!hasAsset(found,d.mesh)||!hasAsset(found,d.animationClass,true))return null;
 const outfits=Array.from({length:4},(_,i)=>hasAsset(found,d.outfits?.[i])?d.outfits[i]:'');const c=result(found,d.mesh,d.animationClass,outfits);c.fingerprint=createHash('sha256').update(c.fingerprint+'\0'+d.license+'\0'+d.attribution).digest('hex');c.attribution=d.attribution;c.license=d.license;return c;
}
export function discoverCharacter(engine,root){const licensed=discoverLicensedCharacter(root);if(licensed)return licensed;if(!engine)return null;
 for(const folder of ['TP_ThirdPersonBP','TP_ThirdPerson']){const content=path.join(engine,'Templates',folder,'Content'),base=path.join(content,'Characters'),found=new Map();collect(base,'Characters',found);
  for(const shared of ['Art','Materials','Mannequins','Animations','ControlRig','Input'])collect(path.join(content,shared),shared,found);
  const ini=path.join(content,'..','Config','TemplateDefs.ini');if(fs.existsSync(ini))for(const line of fs.readFileSync(ini,'utf8').split(/\r?\n/)){
    if(!/^\s*\+?SharedContentPacks\s*=/i.test(line))continue;const mount=line.match(/\bMountName\s*=\s*"?([A-Za-z0-9_]+)"?\s*[,)]/i)?.[1];const detail=line.match(/\bDetailLevels\s*=\s*\(\s*"?([A-Za-z0-9_]+)"?/i)?.[1];if(!mount||!detail||!['Characters','Mannequins','Animations','ControlRig','Input','Art','Materials'].includes(mount))continue;collect(path.join(engine,'Templates','TemplateResources',detail,mount,'Content'),mount,found);
  }
  const asset=n=>{const list=[...found.values()].filter(e=>path.basename(e.rel)===n+'.uasset');if(list.length!==1)return null;const rel=list[0].rel.replaceAll('\\','/').replace(/\.uasset$/,'');return /^[A-Za-z0-9_/]+$/.test(rel)?'/Game/'+rel+'.'+n:null;};
  for(const [m,a] of [['SKM_Manny','ABP_Manny'],['SKM_Quinn','ABP_Quinn'],['SK_Mannequin','ThirdPerson_AnimBP']]){const mesh=asset(m),anim=asset(a);if(mesh&&anim)return result(found,mesh,anim+'_C');}
 }return null;
}
export function stageCharacter(stage,c){if(!c)return false;const rel=f=>c.destinations?.[f]??path.relative(c.content,f);for(const f of c.files){const p=rel(f);if(p.startsWith('..')||path.isAbsolute(p))return false;const dest=path.join(stage,'Content',p);if(fs.existsSync(dest)&&!fs.readFileSync(dest).equals(fs.readFileSync(f)))return false;}
 const ini=path.join(stage,'Config','DefaultGame.ini');let text=fs.readFileSync(ini,'utf8');if(text.includes('\nMesh='+c.mesh+'\n')&&c.files.every(f=>fs.existsSync(path.join(stage,'Content',rel(f)))))return false;
 for(const f of c.files){const dest=path.join(stage,'Content',rel(f));fs.mkdirSync(path.dirname(dest),{recursive:true});if(!fs.existsSync(dest))fs.copyFileSync(f,dest);}
 const dirs=[...new Set(c.files.map(f=>rel(f).split(path.sep)[0]))].filter(d=>/^[a-zA-Z0-9_]+$/.test(d));
 const addLines=dirs.map(d=>'+DirectoriesToAlwaysCook=(Path="/Game/'+d+'")').filter(line=>!text.includes(line));
 if(addLines.length)text=text.replace('[/Script/UnrealEd.ProjectPackagingSettings]','[/Script/UnrealEd.ProjectPackagingSettings]\n'+addLines.join('\n'));
 if(!text.includes('\nMesh='+c.mesh+'\n'))text+='\n[NightRelay.Character]\nMesh='+c.mesh+'\nAnimationClass='+(c.anim??'')+'\n'+(c.outfits??[]).map((o,i)=>'Outfit'+i+'='+o).join('\n')+'\n';
 fs.writeFileSync(ini,text);return true;
}
