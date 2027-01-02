// Genuine Z17 aerial samplers, never a camera pose or a full-resolution UV.
import {isJapanPhoto} from './jp-photo-region.mjs';
import {lstat,mkdir,readFile} from 'node:fs/promises';
import {resolve} from 'node:path';
import {atomic,get,sha} from './import-map.mjs';
import {jpegSize,tileCenter} from './window.mjs';
import {swiss,swissUrl,SWISS} from './regional-photo.mjs';
import {GSI} from './shared-photo.mjs';
import {readExternalPhoto} from './detail.mjs';
import {IGN_HOST,ignRoofTile} from './ign-photo.mjs';
import {openAerialPatch} from './open-aerial.mjs';

export const ROOF_ONLY='z17-aerial-base-tint';
export const ROOF_PARTIAL='partial-z18-aerial-base-tint';
const MAX=4*1024*1024;
const tile=p=>p?.z===17&&[p.x,p.y].every(v=>Number.isInteger(v)&&v>=0&&v<2**17);
const plain=s=>typeof s==='string'&&s.length>0&&s.length<=500&&!/[\u0000-\u001f]/.test(s);
function check(b){
 if(!Buffer.isBuffer(b)||!b.length||b.length>MAX)throw Error('Invalid roof image bytes');
 const d=jpegSize(b);if(d.w!==256||d.h!==256)throw Error('Invalid roof image dimensions');
 return b;
}
async function cached(path){
 const [info,stamp]=await Promise.all([lstat(path),lstat(path+'.sha256')]);
 if(!info.isFile()||info.size<1||info.size>MAX||!stamp.isFile()||stamp.size>72)throw Error('Invalid roof cache entry');
 const b=check(await readFile(path)),h=(await readFile(path+'.sha256','ascii')).trim();
 if(sha(b)!==h)throw Error('Invalid roof cache checksum');
 return b;
}
function region(p){
 const z=tileCenter(p),ch=swiss(p);
 return {ch,jp:isJapanPhoto(z.lat,z.lon),credit:ch?SWISS:GSI+' | https://maps.gsi.go.jp/development/ichiran.html'};
}
async function pieces(dir,p,out){
 // Accept an individual valid Z18 cell at its exact known location. No
 // invalid quadrant is filled or treated as independent camera evidence.
 const parent={x:p.x>>3,y:p.y>>3},r=region(p);
 const rows=await Promise.all([0,1,2,3].map(async i=>{
  const dw=i%2,dh=i>>1,t={z:18,x:p.x*2+dw,y:p.y*2+dh};
  try{
   const e=await readExternalPhoto(resolve(dir,'external-xyz'),t,jpegSize);
   if(plain(e.attribution))return {i,b:check(e.bytes),credit:e.attribution};
  }catch{}
  if(!r.ch&&!r.jp)return null;
  const name=(r.ch?'swiss-':'')+'18-'+t.x+'-'+t.y+'.jpg';
  const rel=(r.ch?'swiss':'gsi')+'-photo-hd18-'+((p.x%8)*2+dw)+'-'+((p.y%8)*2+dh)+'.jpg';
  for(const path of [resolve(dir,'map-atlas',name),resolve(dir,'regions','14-'+parent.x+'-'+parent.y,rel)])try{
   return {i,b:await cached(path),credit:r.credit};
  }catch{}
  return null;
 }));
 // Avoid a seam between unrelated signed images that could look like a roof edge.
 const sources=new Map();
 for(const q of rows.filter(Boolean)){
  if(!sources.has(q.credit))sources.set(q.credit,[]);
  sources.get(q.credit).push(q);
 }
 const choice=[...sources.entries()].sort((a,b)=>b[1].length-a[1].length)[0];
 if(!choice)return null;
 const [credit,present]=choice;
 await Promise.all(present.map(q=>atomic(resolve(out,'roof-evidence-'+q.i+'.jpg'),q.b)));
 return {roofOnlyProvenance:ROOF_PARTIAL,roofOnlyParts:present.map(q=>({index:q.i,sha256:sha(q.b)})),roofOnlyAttribution:credit};
}
export async function recoveryPhoto(dir,p,out,{getBytes=(u,h,m)=>get(u,h,m,h===IGN_HOST?8500:4500),globalOrthophoto=openAerialPatch}={}){
 if(!tile(p))throw Error('Invalid roof tile');
 await mkdir(out,{recursive:true});
 let b,credit;
 try{
  const trusted=await readExternalPhoto(resolve(dir,'external-xyz'),p,jpegSize);
  if(!plain(trusted.attribution))throw Error('Unusable provider credit');
  b=check(trusted.bytes);credit=trusted.attribution;
 }catch{}
 if(!b){
  // Same licensed catalogue worldwide. Accept complete native quadrants only as roof appearance.
  const global=await globalOrthophoto(dir,p,{getBytes,partial:true}).catch(()=>null);
  if(plain(global?.attribution)&&global?.parts?.length){
   await Promise.all(global.parts.map(q=>atomic(resolve(out,'roof-evidence-'+q.index+'.jpg'),q.bytes)));
   return {roofOnlyProvenance:ROOF_PARTIAL,roofOnlyParts:global.parts.map(q=>({index:q.index,sha256:sha(q.bytes)})),
    roofOnlyAttribution:global.attribution,roofSourceRole:'open-orthophoto-observed-roof-only'};
  }
  const {ch,jp,credit:localCredit}=region(p);
  if(!ch&&!jp){
   const known=await pieces(dir,p,out);
   if(known)return known; // authoritative external Z18 stays first
   const ign=await ignRoofTile(dir,p,{getBytes});
   if(!ign)return null;
   await atomic(resolve(out,'roof-evidence.jpg'),ign.bytes);
   return {roofOnlyProvenance:ROOF_ONLY,roofOnlySha256:sha(ign.bytes),roofOnlyAttribution:ign.attribution};
  }
  const name=(ch?'swiss-':'')+'17-'+p.x+'-'+p.y+'.jpg', folder=resolve(dir,'map-atlas'),file=resolve(folder,name);
  credit=localCredit;
  try{b=await cached(file);}catch{
   if(process.env.NIGHTRELAY_OFFLINE==='1')return pieces(dir,p,out);
   const host=ch?'wmts.geo.admin.ch':'cyberjapandata.gsi.go.jp';
   const url=ch?swissUrl(p):'https://'+host+'/xyz/seamlessphoto/17/'+p.x+'/'+p.y+'.jpg';
   try{
    b=check(await getBytes(url,host,MAX));
    await mkdir(folder,{recursive:true});
    await atomic(file,b);await atomic(file+'.sha256',sha(b));
   }catch{return pieces(dir,p,out);}
  }
 }
 const digest=sha(b);
 await atomic(resolve(out,'roof-evidence.jpg'),b);
 const part=await pieces(dir,p,out).catch(()=>null);
 const credits=part?[...new Set([credit,part.roofOnlyAttribution])].join(' | '):'';
 if(part&&credits.length<=500)return {...part,roofOnlySha256:digest,roofOnlyAttribution:credits};
 return {roofOnlyProvenance:ROOF_ONLY,roofOnlySha256:digest,roofOnlyAttribution:credit};
}
