// Offline local representation of the composed building inventory. No
// remote material URIs and no conversion or transfer of aerial imagery.
import {heightField,writeTerrain,terrainManifest} from './open-tiles-ground.mjs';
import {mkdir,readFile,stat} from 'node:fs/promises';
import {resolve} from 'node:path';
import {inflateSync} from 'node:zlib';
import {randomUUID} from 'node:crypto';
import {readOpen,mergeOpen} from './open-earth.mjs';
import {plateau,fuse} from './plateau.mjs';
import {vectorTile} from './overture.mjs';
import {tileCenter,triangulate} from './window.mjs';
import {sha,atomic} from './import-map.mjs';

const rad=Math.PI/180,vector=(x,y,z)=>[x,y,z],finite=Number.isFinite;
const low=()=>[Infinity,Infinity,Infinity],high=()=>[-Infinity,-Infinity,-Infinity];
function grow(box,p){
 for(let i=0;i<3;i++){box.min[i]=Math.min(box.min[i],p[i]);box.max[i]=Math.max(box.max[i],p[i]);}
}
function bounds(box){
 const lo=box.min,hi=box.max,d=hi.map((v,i)=>Math.max(.05,(v-lo[i])*.5));
 return {box:[...hi.map((v,i)=>(v+lo[i])*.5),d[0],0,0,0,d[1],0,0,0,d[2]]};
}
function point(t,[x,y,z]){
 return [0,1,2].map(i=>t[i]*x+t[4+i]*y+t[8+i]*z+t[12+i]);
}
async function cachedBase(dir,t){
 const path=resolve(dir,'regions','14-'+t.x+'-'+t.y,'region.json');
 try{
  if((await stat(path)).size>32*1024*1024)return null;
  const data=await readFile(path);
  if(sha(data)!==(await readFile(path+'.sha256','utf8')).trim())return null;
  const q=JSON.parse(data);
  return q.tile?.z===14&&q.tile.x===t.x&&q.tile.y===t.y?q:null;
 }catch{return null;}
}
async function observed(dir,b){
 if(!/^[a-f0-9]{64}$/.test(b.openShape??'')||!b.openAnchor?.every(finite))return null;
 try{
  const key=b.openShape,file=resolve(dir,'open-earth-v1','models',key.slice(0,2),key+'.nrb');
  if((await stat(file)).size>3300000)return null;
  const bytes=await readFile(file);if(sha(bytes)!==key)return null;
  const raw=inflateSync(bytes.subarray(4),{maxOutputLength:3000000});
  const count=raw.readUInt32LE(4),n=raw.readUInt32LE(8);
  if(raw.toString('ascii',0,4)!=='NRB1'||raw.length!==bytes.readUInt32LE(0)||!n||n>90000||
     count>110000||count<3||raw.length!==12+count*12+n*15)return null;
  const tri=12+count*12,color=tri+n*12;
  for(let i=tri;i<color;i+=4)if(raw.readUInt32LE(i)>=count)return null;
  return {raw,n,tri,color};
 }catch{return null;}
}
async function readParts(dir,item){
 const parts=item.openFragments??[];
 if(!item.openShape||!Array.isArray(parts)||parts.length>27)return null;
 const result=[];let faces=0;
 for(const openShape of [item.openShape,...parts]){
  const mesh=await observed(dir,{openShape,openAnchor:item.openAnchor});
  if(!mesh||faces+mesh.n>350000)return null;
  faces+=mesh.n;result.push(mesh);
 }
 if(item.openFaceCount&&item.openFaceCount!==faces)return null;
 return result;
}
// GLB units are metres with Y up. Cesium rotates these into ENU on import.
// Every face owns its vertices so a roof crease never smooths into a wall.
const stride=32,cap=300000;
class Batch {
 constructor(){
  this.data=Buffer.allocUnsafe(stride*cap);this.reset();
 }
 reset(){this.names=[];this.n=0;this.box={min:low(),max:high()};}
 face(a,b,c,rgb){
  const x=b[0]-a[0],y=b[1]-a[1],z=b[2]-a[2],u=c[0]-a[0],v=c[1]-a[1],w=c[2]-a[2];
  const nx=y*w-z*v,ny=z*u-x*w,nz=x*v-y*u,L=Math.hypot(nx,ny,nz);
  if(!finite(L)||L<.0000001)return;
  if(!rgb||!(rgb[0]|rgb[1]|rgb[2]))rgb=Math.abs(ny)>.62*L?[137,139,141]:[205,198,182];
  for(const p of [a,b,c]){
   const offset=this.n++*stride;
   grow(this.box,p);
   for(let i=0;i<3;i++){
    this.data.writeFloatLE(p[i],offset+i*4);
    this.data[offset+24+i]=Math.round(255*(rgb[i]/255)**2.2);
   }
   this.data.writeFloatLE(nx/L,offset+12);this.data.writeFloatLE(ny/L,offset+16);this.data.writeFloatLE(nz/L,offset+20);
   this.data[offset+27]=255;this.data.writeUInt16LE(this.names.length,offset+28);this.data.writeUInt16LE(0,offset+30);
  }
 }
 model(b,origin,q){
  const [e,z,s]=origin, [cx,cy]=b.openAnchor;
  const before=this.n;
  if(q){
   const {raw,n,tri,color}=q;
   const p=i=>{
    const j=12+12*raw.readUInt32LE(tri+4*i);
    return vector(e+raw.readInt32LE(j)/100,z+raw.readInt32LE(j+8)/100,s+raw.readInt32LE(j+4)/100);
   };
   for(let i=0;i<n;i++)this.face(p(i*3),p(i*3+1),p(i*3+2),raw.subarray(color+i*3,color+i*3+3));
  }else{
   const poly=triangulate(b.ring);if(!poly)return;
   const h=Number(b.observedHeight||b.height||Math.max(1,b.floors||2)*3.05);
   if(!finite(h)||h<1||h>1050)return;
   const foot=poly.ring.map(([x,y])=>[e+x-cx,z,s+y-cy]),top=poly.ring.map(([x,y])=>[e+x-cx,z+h,s+y-cy]);
   const t=poly.triangles;
   for(let i=0;i<t.length;i+=3)this.face(top[t[i]],top[t[i+2]],top[t[i+1]]);
   for(let i=0;i<foot.length;i++){
    const j=(i+1)%foot.length;this.face(foot[i],top[j],foot[j]);this.face(foot[i],top[i],top[j]);
   }
  }
  if(this.n>before)this.names.push(String(b.id??b.name??'building-'+this.names.length).slice(0,156));
 }
 async emit(folder,tag,children,copyright){
  if(!this.n){this.reset();return;}
  const text=Buffer.from(this.names.join('')),offsets=Buffer.alloc(4*(this.names.length+1));
  let count=0;
  this.names.forEach((s,i)=>{count+=Buffer.byteLength(s);offsets.writeUInt32LE(count,4*i+4);});
  const positions=this.n*stride,binSize=positions+text.length+offsets.length;
  const schema={id:'NightRelaySurvey',classes:{feature:{properties:{id:{type:'STRING'}}}}};
  const doc={
   asset:{version:'2.0',generator:'Night Relay',copyright},scene:0,scenes:[{nodes:[0]}],
   nodes:[{mesh:0}],meshes:[{primitives:[{attributes:{POSITION:0,NORMAL:1,COLOR_0:2,_FEATURE_ID_0:3},mode:4,material:0,
    extensions:{EXT_mesh_features:{featureIds:[{featureCount:this.names.length,attribute:0,propertyTable:0}]}}}]}],
   extensionsUsed:['EXT_mesh_features','EXT_structural_metadata'],
   extensions:{EXT_structural_metadata:{schema,propertyTables:[{class:'feature',count:this.names.length,
     properties:{id:{values:2,stringOffsets:1,stringOffsetType:'UINT32'}}}]}},
   materials:[{pbrMetallicRoughness:{metallicFactor:0,roughnessFactor:.88},doubleSided:true}],
   buffers:[{byteLength:binSize}],
   bufferViews:[{buffer:0,byteOffset:0,byteLength:positions,byteStride:stride,target:34962},
     {buffer:0,byteOffset:positions,byteLength:offsets.length},{buffer:0,byteOffset:positions+offsets.length,byteLength:text.length}],
   accessors:[{bufferView:0,componentType:5126,type:'VEC3',count:this.n,...this.box},
    {bufferView:0,componentType:5126,type:'VEC3',byteOffset:12,count:this.n},
    {bufferView:0,componentType:5121,type:'VEC4',byteOffset:24,normalized:true,count:this.n},
    {bufferView:0,componentType:5123,type:'SCALAR',byteOffset:28,count:this.n}]
  };
  const json=Buffer.from(JSON.stringify(doc)),pad=n=>(n+3)&~3;
  const length=28+pad(json.length)+pad(binSize),header=Buffer.alloc(20),binary=Buffer.alloc(8);
  header.write('glTF');header.writeUInt32LE(2,4);header.writeUInt32LE(length,8);header.writeUInt32LE(pad(json.length),12);header.write('JSON',16);
  binary.writeUInt32LE(pad(binSize));binary.write('BIN\0',4);
  const leaf=tag+'-'+String(children.length).padStart(4,'0')+'.glb';
  await atomic(resolve(folder,leaf),Buffer.concat([header,json,Buffer.alloc(pad(json.length)-json.length,32),binary,
   this.data.subarray(0,positions),offsets,text,Buffer.alloc(pad(binSize)-binSize)],length));
  const {min:a,max:b}=this.box;
  const enu={min:[a[0],-b[2],a[1]],max:[b[0],-a[2],b[1]]};
  children.push({boundingVolume:bounds(enu),geometricError:0,content:{uri:leaf}});
  this.reset();
 }
}
async function surveyParts(dir,tile,atlas,size){
 const path=resolve(dir,'open-earth-v1','tiles','14-'+tile.x+'-'+tile.y,'structures.json');
 let structures=[];
 try{
  if((await stat(path)).size<=12*1024*1024){
   const old=JSON.parse(await readFile(path,'utf8'));
   if(old?.schema===1&&old.tile?.x===tile.x&&old.tile?.y===tile.y&&Array.isArray(old.structures))structures=old.structures;
  }
 }catch{}
 const unique=new Set(),out=[];
 for(const r of [...(atlas?.assets??[]),...structures]){
  if(!['roads','rail','tunnels','bridges','interiors','furniture'].includes(r.kind)||!r.geo?.every(finite)||r.geo.length!==2)continue;
  const [lon,lat]=r.geo;
  const u=(lon+180)/360*16384-tile.x-.5,v=(1-Math.asinh(Math.tan(lat*rad))/Math.PI)*8192-tile.y-.5;
  const p=r.openAnchor??[(u-Math.round(u/16384)*16384)*size,v*size];
  if(p.length!==2||!p.every(finite)||Math.max(...p.map(Math.abs))>.51*size)continue;
  const key=(r.openPacket??r.openShape)+' '+p.map(x=>x.toFixed(2)).join('_');
  if(unique.has(key))continue;
  unique.add(key);
  out.push({...r,id:[r.kind,r.openSource,r.id].join(':'),part:true,openAnchor:p});
 }
 return out;
}
function alignment(rows,grid,size){
 const levels=new Map(),output=new Map();
 for(const b of rows){
  if(!finite(b.openAltitude)||b.part&&!['furniture','roads'].includes(b.kind))continue;
  const [x,y]=b.openAnchor,z=grid.at(x/size+.5,y/size+.5);if(!finite(z))continue;
  const shift=z-b.openAltitude;
  if(Math.abs(shift)>220)continue;
  const key=b.openSource;
  if(!levels.has(key))levels.set(key,[]);
  levels.get(key).push(shift);
 }
 for(const [key,list] of levels){
  if(list.length<3)continue;
  list.sort((a,b)=>a-b);
  const m=list.length>>1,d=list[m],error=list.map(x=>Math.abs(x-d)).sort((a,b)=>a-b)[m];
  if(error<5)output.set(key,d);
 }
 return output;
}
function startPoint(tile,field,buildings,where){
 const f=(where.lon+180)*16384/360-tile.x,g=(1-Math.asinh(Math.tan(where.lat*rad))/Math.PI)*8192-tile.y;
 const ox=Math.max(.02,Math.min(.98,f-Math.round(f/16384)*16384)),oy=Math.max(.02,Math.min(.98,g));
 const boxes=[];
 for(const b of buildings){
  if(!b.ring?.length)continue;
  const box={min:low(),max:high()};for(const [x,y] of b.ring)grow(box,[x,y,0]);
  boxes.push(box);
 }
 const step=1/field.size;
 for(let r=0;r<=144;r+=4)for(let i=0;i<(r?20:1);i++){
  const u=ox+r*Math.cos(i*Math.PI/10)*step,v=oy+r*Math.sin(i*Math.PI/10)*step;
  if(u<.002||v<.002||u>.998||v>.998)continue;
  const h=field.at(u,v);if(!finite(h))continue;
  const nearby=[field.at(u-step,v),field.at(u+step,v),field.at(u,v-step),field.at(u,v+step)];
  if(nearby.some(x=>!finite(x)||Math.abs(x-h)>.39))continue;
  const x=(u-.5)*field.size,y=(v-.5)*field.size;
  if(boxes.some(b=>x>b.min[0]-1.4&&x<b.max[0]+1.4&&y>b.min[1]-1.4&&y<b.max[1]+1.4))continue;
  return {lon:(tile.x+u)*360/16384-180,lat:Math.atan(Math.sinh(Math.PI*(1-2*(tile.y+v)/16384)))/rad};
 }
 return null;
}
export async function exportTiles(dir,region,offset,progress,withGround=false,where={}){
 let landing;
 const root=resolve(dir,'open-earth-v1','exports',randomUUID());
 await mkdir(root,{recursive:true});
 const surfaces=[];
 const groups=[],box={min:low(),max:high()},credits=new Set(),batch=new Batch(),stats=[];
 for(const {tile:t} of region){
  const tag='14-'+t.x+'-'+t.y;
  await progress((stats.length+1)+' / '+region.length+' 区画　建物を 3D Tiles に変換');
  const [atlas,city,source,base]=await Promise.all([readOpen(dir,t),plateau(dir,t,false).catch(()=>[]),
     vectorTile(dir,t,{allowNetwork:false}).catch(()=>null),cachedBase(dir,t)]);
  const center=tileCenter(t);
  const result=mergeOpen(fuse(source??base,city??[],{tile:t,...center,patch:!!atlas}),atlas,center);
  const size=atlas?.size??base?.size??40075016.68557849*Math.cos(center.lat*rad)/16384;
  const field=await heightField(dir,t,atlas,base,size,offset),transform=field.frame.transform;
  const rows=result?.buildings?.slice()??[];
  const children=[],details={tile:t,models:0,outlines:0,parts:0,missingHeights:0};
  const sourceList=[result?.source,field.source,...(result?.openSources??[]).map(s=>[s.credit,s.license].filter(Boolean).join(' / '))].filter(Boolean);
  sourceList.forEach(s=>credits.add(s));
  const label=[...new Set(sourceList)].join(' | ');
  for(let i=0;i<rows.length;i++){
   const b=rows[i];if(!b.openAnchor)rows[i]={...b,openAnchor:b.ring.reduce((v,p)=>[v[0]+p[0]/b.ring.length,v[1]+p[1]/b.ring.length],[0,0])};
  }
  if(withGround){
   const surface=await writeTerrain(root,t,field,atlas,label,progress);
   if(surface){
    surfaces.push(surface);
    landing??=startPoint(t,field,rows,finite(where.lat)&&finite(where.lon)?where:center);
   }
   rows.push(...await surveyParts(dir,t,atlas,size));
  }
  const bands=alignment(rows,field,size);
  const cellOf=b=>Math.floor(b.openAnchor[0]/160)*128+Math.floor(b.openAnchor[1]/160);
  rows.sort((a,b)=>cellOf(a)-cellOf(b));let cell;
  for(const b of rows){
   const [x,y]=b.openAnchor,u=x/size+.5,v=y/size+.5;
   const h=field.at(u,v),measured=finite(b.openAltitude)?b.openAltitude+(bands.get(b.openSource)??offset):null;
   const fragments=await readParts(dir,b);
   if(b.part&&!fragments)continue;
   let z=h??measured??offset;
   if(finite(measured)&&b.part){
    if(h===null||Math.abs(h-measured)<=180)z=measured;
    else if(b.kind==='interiors')continue;
   }else if(finite(measured)&&fragments&&bands.has(b.openSource)&&Math.abs(h-measured)<2.5)z=measured;
   if(!b.part&&h===null&&!finite(measured))details.missingHeights++;
   let any=false;
   for(const mesh of fragments??[null]){
    const required=mesh?mesh.n*3:b.ring.length*9;
    if(batch.n&&(batch.n+required>cap||cell!==cellOf(b)||batch.names.length>=512))
     await batch.emit(root,tag,children,label);
    cell=cellOf(b);const count=batch.n;
    batch.model(b,field.frame.anchor(u,v,z),mesh);
    any||=batch.n>count;
   }
   if(any)details[b.part?'parts':fragments?'models':'outlines']++;
  }
  await batch.emit(root,tag,children,label);stats.push(details);
  if(!children.length)continue;
  const total={min:low(),max:high()};
  for(const child of children){
   const [x,y,z,w,,,,l,,,,h]=child.boundingVolume.box;
   for(const dx of [-w,w])for(const dy of [-l,l])for(const dz of [-h,h]){
    const p=[x+dx,y+dy,z+dz];grow(total,p);grow(box,point(transform,p));
   }
  }
  groups.push({boundingVolume:bounds(total),transform,geometricError:85,children});
 }
 const terrain=await terrainManifest(root,surfaces,credits,offset);
 if(!groups.length&&!terrain)throw Error('対象区画の資料がありません。先に地域データを取得してください。');
 if(!groups.length){
  const g=JSON.parse(await readFile(resolve(root,'terrain','tileset.json'),'utf8'));
  const [x,y,z,w,,,,l,,,,h]=g.root.boundingVolume.box;
  grow(box,[x-w,y-l,z-h]);grow(box,[x+w,y+l,z+h]);
 }
 const manifest={asset:{version:'1.1',gltfUpAxis:'Y'},geometricError:600,root:{boundingVolume:bounds(box),
   geometricError:450,refine:'ADD',children:groups},extras:{attribution:[...credits],ellipsoidOffset:offset,stats}};
 if(terrain){
  const ground=JSON.parse(await readFile(resolve(root,'terrain','tileset.json'),'utf8'));
  const children=[{boundingVolume:ground.root.boundingVolume,geometricError:ground.geometricError,content:{uri:'terrain/tileset.json'}}];
  if(groups.length){
   await atomic(resolve(root,'city.json'),Buffer.from(JSON.stringify(manifest)));
   children.push({boundingVolume:manifest.root.boundingVolume,geometricError:manifest.geometricError,content:{uri:'city.json'}});
  }
  const [x,y,z,w,,,,l,,,,h]=ground.root.boundingVolume.box;
  grow(box,[x-w,y-l,z-h]);grow(box,[x+w,y+l,z+h]);
  const combined={asset:manifest.asset,geometricError:2000,root:{boundingVolume:bounds(box),geometricError:1500,refine:'ADD',children},
    extras:{...manifest.extras,terrain:ground.extras.stats}};
  await atomic(resolve(root,'tileset.json'),Buffer.from(JSON.stringify(combined)));
  if(landing)await atomic(resolve(root,'.nr-view'),Buffer.from(JSON.stringify({
   version:1,...landing,cells:terrain.cells.map(t=>[t.x,t.y]),city:!!groups.length,
   credits:[...credits].join(' | ').slice(0,1536),heightOffset:offset})));
 }else await atomic(resolve(root,'tileset.json'),Buffer.from(JSON.stringify(manifest)));
 return {directory:root,tiles:region.length,completed:stats.filter(s=>s.models||s.outlines||s.parts||terrain?.cells.some(t=>t.x===s.tile.x&&t.y===s.tile.y)).length,
  terrain,preview:!!(terrain&&landing),parts:stats.reduce((n,e)=>n+e.parts,0),buildings:stats.reduce((n,e)=>n+e.models+e.outlines,0),
  estimatedGround:stats.reduce((n,e)=>n+e.missingHeights,0),heightOffset:offset};
}
