// Same licensed, byte-verified XYZ frame for map, near terrain and roof projection.
// Commit a four-child frame only after writing every immutable member.
import {lstat,mkdir,readFile} from 'node:fs/promises';
import {resolve} from 'node:path';
import {atomic,sha} from './import-map.mjs';
import {jpegSize} from './window.mjs';
export const GSI='GSI Japan aerial imagery / GRUS (c) Axelspace';
const hex=/^[a-f0-9]{64}$/;
const fit=(p,z)=>p?.z===z&&[p.x,p.y].every(v=>Number.isInteger(v)&&v>=0&&v<2**z);
const plain=s=>typeof s==='string'&&s.trim()===s&&s.length>0&&s.length<=500&&!/[\r\n\u0000-\u001f]/.test(s);
const limit=4*1024*1024;
const parentTag=p=>'17-'+p.x+'-'+p.y;
export const ncMode=()=>process.env.NIGHTRELAY_NONCOMMERCIAL!=='0';
const root=dir=>resolve(dir,'map-atlas');
const frameFile=(dir,p)=>resolve(root(dir),'shared-'+parentTag(p)+'.json');
function childName(p,i,h){
 return 'shared-18-'+(p.x*2+i%2)+'-'+(p.y*2+Math.floor(i/2))+'-'+h+'.jpg';
}
function make(p,hashes,credit,nc){
 const fields={schema:1,parent:{z:17,x:p.x,y:p.y},sha256:hashes,attribution:credit,noncommercialMode:nc};
 return {...fields,id:sha(Buffer.from(JSON.stringify(fields)))};
}
async function bytes(f,max){
 const info=await lstat(f);
 if(!info.isFile()||info.size<1||info.size>max)throw Error('shared photo file size or type');
 const b=await readFile(f);if(b.length>max)throw Error('shared photo file limit');return b;
}
function validJpeg(b){
 if(!Buffer.isBuffer(b)||b.length>limit)throw Error('photo size');
 const f=jpegSize(b);if(f.w!==256||f.h!==256)throw Error('photo shape');
 return b;
}
async function getFrame(dir,p){
 if(!fit(p,17))throw Error('shared photo location');
 const f=JSON.parse(await bytes(frameFile(dir,p),4096));
 if(f.schema!==1||f.parent?.z!==17||f.parent.x!==p.x||f.parent.y!==p.y||f.noncommercialMode!==ncMode()||
    !Array.isArray(f.sha256)||f.sha256.length!==4||!f.sha256.every(h=>hex.test(h))||!plain(f.attribution)||
    f.id!==make(p,f.sha256,f.attribution,f.noncommercialMode).id)throw Error('shared photo frame metadata');
 return f;
}
export async function publishFrame(dir,p,images,credit){
 if(!fit(p,17)||!Array.isArray(images)||images.length!==4||!plain(credit))throw Error('invalid source frame');
 const hashes=images.map(b=>sha(validJpeg(b))),row=make(p,hashes,credit,ncMode());
 const base=root(dir);await mkdir(base,{recursive:true});
 await Promise.all(hashes.map(async(h,i)=>{
  const f=resolve(base,childName(p,i,h));
  try{if(sha(validJpeg(await bytes(f,limit)))===h)return;}catch{}
  await atomic(f,images[i]);
 }));
 if((await getFrame(dir,p).catch(()=>null))?.id!==row.id)await atomic(frameFile(dir,p),JSON.stringify(row));
 return row;
}
export async function sharedTile(dir,t){
 if(!fit(t,18))return null;
 const p={z:17,x:Math.floor(t.x/2),y:Math.floor(t.y/2)};
 try{
  const r=await getFrame(dir,p),i=(t.x%2)+(t.y%2)*2,h=r.sha256[i];
  const image=validJpeg(await bytes(resolve(root(dir),childName(p,i,h)),limit));
  if(sha(image)!==h)throw Error('shared photo child hash');
  return {bytes:image,attribution:r.attribution,id:r.id};
 }catch{return null;}
}
