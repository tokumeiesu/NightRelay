// Local terrain and building batches use the same datum, anchor and ellipsoid.
// Geometry is stored in metres relative to a per-cell tangent plane. Never
// convert ECEF coordinates to Float32 before subtracting the cell origin.
import {stat,readFile,mkdir} from 'node:fs/promises';
import {resolve} from 'node:path';
import {atomic} from './import-map.mjs';
import {applyOpenGround} from './open-earth.mjs';
const finite=Number.isFinite,clamp=(x,a,b)=>Math.max(a,Math.min(b,x));
const deg=Math.PI/180,world=16384,ellipsoid=.0066943799901413165;
const latitude=y=>Math.atan(Math.sinh(Math.PI*(1-2*y/world)));
const longitude=x=>x*2*Math.PI/world-Math.PI;
export function georeference(tile){
 const a=latitude(tile.y+.5),o=longitude(tile.x+.5),s=Math.sin(a),c=Math.cos(a),p=Math.sin(o),q=Math.cos(o);
 const n=6378137/Math.sqrt(1-ellipsoid*s*s),cx=n*c*q,cy=n*c*p,cz=(1-ellipsoid)*n*s;
 const transform=[-p,q,0,0,-s*q,-s*p,c,0,c*q,c*p,s,0,cx,cy,cz,1];
 const row=v=>{
  const a=latitude(tile.y+v),sin=Math.sin(a),cos=Math.cos(a);
  return {sin,cos,n:6378137/Math.sqrt(1-ellipsoid*sin*sin)};
 };
 const column=u=>{const lon=longitude(tile.x+u);return {sin:Math.sin(lon),cos:Math.cos(lon)};};
 function position(x,y,z){
  const r=(y.n+z)*y.cos,dx=r*x.cos-cx,dy=r*x.sin-cy,dz=((1-ellipsoid)*y.n+z)*y.sin-cz;
  return [-p*dx+q*dy,c*q*dx+c*p*dy+s*dz,s*q*dx+s*p*dy-c*dz];
 }
 return {transform,row,column,position,anchor:(u,v,z)=>position(column(u),row(v),z),
  bounds:{south:latitude(tile.y+1)/deg,west:longitude(tile.x)/deg,north:latitude(tile.y)/deg,east:longitude(tile.x+1)/deg}};
}
function surface(data,u,v){
 if(!data||!Number.isInteger(data.n)||data.n<2||data.heights?.length!==data.n*data.n)return null;
 const n=data.n,x=clamp(u,0,1)*(n-1),y=clamp(v,0,1)*(n-1);
 const i=Math.min(n-2,Math.floor(x)),j=Math.min(n-2,Math.floor(y)),a=x-i,b=y-j;
 let h=0,w=0;
 for(let t=0;t<2;t++)for(let k=0;k<2;k++){
  const value=data.heights[(j+t)*n+i+k];
  if(!finite(value))continue;
  const f=(k?a:1-a)*(t?b:1-b);
  h+=value*f;w+=f;
 }
 return w>=.75?h/w:null;
}
export async function heightField(dir,tile,atlas,base,size,offset){
 const q=atlas?.terrain,ref=base?.terrain;
 const frame=georeference(tile),merged={terrain:ref};
 if(ref&&q)applyOpenGround(merged,atlas);
 const chosen=merged.openGround;
 const coarse=merged.terrain??q;
 const side=q?.side;
 let array,mask;
 if((!ref||chosen)&&Number.isInteger(side)&&side>=2&&side<=4097&&/^[a-f0-9]{64}$/.test(q?.token??'')){
  const filename=resolve(dir,'open-earth-v1','relief',q.token);
  try{
   if((await stat(filename+'.nrh')).size!==16+4*side*side)throw Error('DEM size');
   const data=await readFile(filename+'.nrh');
   if(data.toString('ascii',0,4)!=='NRH1'||data.readUInt32LE(4)!==side||data.readUInt32LE(8)!==tile.x||data.readUInt32LE(12)!==tile.y)throw Error('DEM header');
   if(chosen?.basePitch){
    if((await stat(filename+'.nri')).size!==side*side)throw Error('DEM owners');
    mask=await readFile(filename+'.nri');
   }
   array=new Float32Array(data.buffer,data.byteOffset+16,side*side);
  }catch{array=null;}
 }
 const n=Math.max(array?side:0,coarse?.n??0);
 function at(u,v){
  if(array){
   const x=clamp(u,0,1)*(side-1),y=clamp(v,0,1)*(side-1);
   const i=Math.min(side-2,Math.floor(x)),j=Math.min(side-2,Math.floor(y));
   let sum=0,weight=0;
   for(let b=0;b<=1;b++)for(let a=0;a<=1;a++){
    const k=(j+b)*side+i+a,h=array[k];
    if(!finite(h)||h< -12000||h>12000||mask&&!(chosen.surveyPitch[mask[k]-1]<=chosen.basePitch))continue;
    const f=(a?x-i:1-x+i)*(b?y-j:1-y+j);sum+=h*f;weight+=f;
   }
   if(weight>=.75)return sum/weight+(chosen?.offset??0)+offset;
  }
  const alt=surface(coarse,u,v);
  return alt===null?null:alt+offset;
 }
 return {n,at,frame,size,datum:ref?.datum??q?.datum??null,offset,source:merged.terrain?.source??q?.sources?.map(x=>x.source).join(' / ')};
}
const swatches=[[144,127,103],[80,108,60],[120,141,77],[193,177,138],[113,143,159],[154,150,142],[147,144,137],[225,228,226]];
const colors=swatches.map(row=>row.map(n=>Math.round(255*(n/255)**2.2)));
function classOf(tags){
 const value=[tags.natural,tags.landuse,tags.landcover,tags.surface,tags.leisure,tags.water].filter(Boolean).join(' ').toLowerCase();
 if(/glacier|ice_shelf|snow/.test(value))return 7;
 if(/water|river|reservoir|lake|basin|pond|canal/.test(value))return 4;
 if(/sand|beach|desert|dune/.test(value))return 3;
 if(/quarry|bare_rock|scree|stone|gravel/.test(value))return 6;
 if(/wood|forest|scrub|orchard/.test(value))return 1;
 if(/grass|meadow|park|farmland|garden|pitch|vineyard|heath/.test(value))return 2;
 if(/commercial|residential|industrial|retail|parking|concrete|asphalt|paved/.test(value))return 5;
 return 0;
}
// Scan convert OSM/agency polygons once per exported tile. Interior rings
// participate in the parity sweep; courtyards retain the underlying cover.
function coverAtlas(tile,atlas,n){
 const side=Math.min(1025,n),stride=side-1;
 const map=new Uint8Array(side*side),items=[];
 for(const f of atlas?.features??[]){
  const c=classOf(f.properties??{}),g=f.geometry;if(!c||!g)continue;
  const parts=g.type==='Polygon'?[g.coordinates]:g.type==='MultiPolygon'?g.coordinates:[];
  for(const rings of parts)items.push({rings,c});
 }
 items.sort((a,b)=>Number(a.c===4)-Number(b.c===4)||Number(b.c===5)-Number(a.c===5));
 for(const {rings,c} of items){
  const cross=new Map();
  for(const ring of rings){
   let prev;
   for(const [lon,lat] of ring){
    const dx=(lon+180)/360*world-tile.x;
    const x=(dx-world*Math.round(dx/world))*stride,y=((1-Math.asinh(Math.tan(lat*deg))/Math.PI)*world*.5-tile.y)*stride;
    if(!finite(x)||!finite(y)){prev=null;continue;}
    if(prev){
     const [u,v]=prev;
     const first=Math.max(0,Math.ceil(Math.min(v,y))),end=Math.min(side,Math.ceil(Math.max(v,y)));
     for(let j=first;j<end;j++){
      let a=cross.get(j);if(!a){a=[];cross.set(j,a);}
      a.push(u+(j-v)*(x-u)/(y-v));
     }
    }
    prev=[x,y];
   }
  }
  for(const [j,cols] of cross){
   cols.sort((a,b)=>a-b);
   for(let k=1;k<cols.length;k+=2){
    const s=Math.max(0,Math.ceil(cols[k-1])),e=Math.min(side,1+Math.floor(cols[k]));
    if(e>s)map.fill(c,j*side+s,j*side+e);
   }
  }
 }
 return (u,v)=>colors[map[Math.round(v*stride)*side+Math.round(u*stride)]];
}
const extent=()=>({min:[Infinity,Infinity,Infinity],max:[-Infinity,-Infinity,-Infinity]});
function include(bounds,p){for(let i=0;i<3;i++){bounds.min[i]=Math.min(bounds.min[i],p[i]);bounds.max[i]=Math.max(bounds.max[i],p[i]);}}
function box(bounds){
 const {min:a,max:b}=bounds;
 const h=a.map((x,i)=>Math.max(.04,.5*(b[i]-x))),c=a.map((x,i)=>.5*(x+b[i]));
 return {box:[c[0],-c[2],c[1],h[0],0,0,0,h[2],0,0,0,h[1]]};
}
function glb(vertices,indices,count,bounds,credit){
 const bytes=vertices.length+indices.length,align=n=>(n+3)&~3;
 const doc={asset:{version:'2.0',generator:'Night Relay',copyright:credit},scene:0,scenes:[{nodes:[0]}],nodes:[{mesh:0}],
  meshes:[{primitives:[{attributes:{POSITION:0,NORMAL:1,COLOR_0:2},indices:3,material:0}]}],
  materials:[{pbrMetallicRoughness:{metallicFactor:0,roughnessFactor:.98}}],
  buffers:[{byteLength:bytes}],bufferViews:[{buffer:0,byteLength:vertices.length,byteStride:28,target:34962},
    {buffer:0,byteOffset:vertices.length,byteLength:indices.length,target:34963}],
  accessors:[{bufferView:0,type:'VEC3',componentType:5126,count,...bounds},
   {bufferView:0,byteOffset:12,type:'VEC3',componentType:5126,count},
   {bufferView:0,byteOffset:24,type:'VEC4',componentType:5121,normalized:true,count},
   {bufferView:1,type:'SCALAR',componentType:5123,count:indices.length/2}]};
 const json=Buffer.from(JSON.stringify(doc)),end=20+align(json.length);
 const out=Buffer.alloc(end+8+align(bytes));
 out.write('glTF');out.writeUInt32LE(2,4);out.writeUInt32LE(out.length,8);out.writeUInt32LE(end-20,12);
 out.write('JSON',16);json.copy(out,20);out.fill(32,20+json.length,end);
 out.writeUInt32LE(align(bytes),end);out.write('BIN\0',end+4);
 vertices.copy(out,end+8);indices.copy(out,end+8+vertices.length);
 return out;
}
function section(grid,paint,x0,y0,x1,y1,step){
 const xs=[],ys=[],last=grid.n-1;
 for(let x=x0;x<x1;x+=step)xs.push(x/last);xs.push(x1/last);
 for(let y=y0;y<y1;y+=step)ys.push(y/last);ys.push(y1/last);
 const w=xs.length,h=ys.length;
 const cols=xs.map(grid.frame.column),rows=ys.map(grid.frame.row);
 const lookup=new Int32Array(w*h).fill(-1),coords=[],raw=[];
 const bounds=extent(),points=[];
 for(let j=0;j<h;j++)for(let i=0;i<w;i++){
  const z=grid.at(xs[i],ys[j]);if(!finite(z))continue;
  const k=j*w+i;
  lookup[k]=points.length;
  const p=grid.frame.position(cols[i],rows[j],z);
  points.push(p);coords.push([xs[i],ys[j]]);include(bounds,p);
 }
 function triangle(i,j,k){
  if(i<0||j<0||k<0)return;
  raw.push(i,j,k);
 }
 for(let j=0;j<h-1;j++)for(let i=0;i<w-1;i++){
  const pos=j*w+i,a=lookup[pos],b=lookup[pos+1],c=lookup[pos+w],d=lookup[pos+w+1];
  if(b<0||c<0||a>=0&&d>=0&&Math.abs(points[a][1]-points[d][1])<Math.abs(points[b][1]-points[c][1])){
   triangle(a,c,d);triangle(a,d,b);
  }else{triangle(a,c,b);triangle(b,c,d);}
 }
 if(!raw.length)return null;
 const normal=new Float32Array(3*points.length);
 for(let i=0;i<raw.length;i+=3){
  const a=points[raw[i]],b=points[raw[i+1]],c=points[raw[i+2]];
  const x=b[0]-a[0],y=b[1]-a[1],z=b[2]-a[2],u=c[0]-a[0],v=c[1]-a[1],w=c[2]-a[2];
  for(let j=i;j<i+3;j++){
   const k=raw[j]*3;normal[k]+=y*w-z*v;normal[k+1]+=z*u-x*w;normal[k+2]+=x*v-y*u;
  }
 }
 // Cover cracks between a parent and a neighbouring refined tile. Never
 // bridge a no-data gap, nor place a walkable cap over missing samples.
 const drop=clamp(grid.size*step/(grid.n-1)*.75,.4,9);
 const initial=points.length;
 const skirts=new Map();
 function down(i){
  if(skirts.has(i))return skirts.get(i);
  const p=points[i].slice();p[1]-=drop;
  const id=points.length;skirts.set(i,id);points.push(p);coords.push(coords[i]);include(bounds,p);
  return id;
 }
 function edge(a,b){
  if(a<0||b<0)return;
  triangle(a,b,down(a));triangle(b,down(b),down(a));
 }
 for(let j=1;j<h;j++){edge(lookup[j*w],lookup[(j-1)*w]);edge(lookup[j*w-1],lookup[(j+1)*w-1]);}
 for(let i=1;i<w;i++){edge(lookup[i-1],lookup[i]);edge(lookup[(h-1)*w+i],lookup[(h-1)*w+i-1]);}
 const count=points.length;
 if(count>=65536)throw Error('Oversize terrain section');
 const vertices=Buffer.alloc(28*count);
 for(let i=0;i<count;i++){
  const a=i*3,k=28*i,L=i<initial?Math.hypot(normal[a],normal[a+1],normal[a+2]):0;
  const [u,v]=coords[i],rgb=paint(u,v);
  for(let j=0;j<3;j++){
   vertices.writeFloatLE(points[i][j],k+4*j);
   vertices.writeFloatLE(L>1e-9?normal[a+j]/L:Number(j===1),k+12+4*j);
   vertices[k+24+j]=i<initial?rgb[j]:Math.round(rgb[j]*.7);
  }
  vertices[k+27]=255;
 }
 const indices=Buffer.allocUnsafe(2*raw.length);
 for(let i=0;i<raw.length;i++)indices.writeUInt16LE(raw[i],2*i);
 return {vertices,indices,count,bounds};
}
export async function writeTerrain(root,tile,field,atlas,credit,progress){
 if(!Number.isInteger(field.n)||field.n<2||field.n>4097)return null;
 const dir=resolve(root,'terrain'),last=field.n-1,tag='ground-'+tile.x+'-'+tile.y+'-';
 await mkdir(dir,{recursive:true});
 const paint=coverAtlas(tile,atlas,field.n);
 const stats={tile,n:field.n,datum:field.datum,source:field.source,parts:0,triangles:0};
 async function subdivide(x0,y0,x1,y1,step){
  const chunk=section(field,paint,x0,y0,x1,y1,step),node={refine:'REPLACE'},bounds=extent();
  if(chunk){
   const name=tag+(stats.parts++)+'.glb';
   const blob=glb(chunk.vertices,chunk.indices,chunk.count,chunk.bounds,credit);
   await atomic(resolve(dir,name),blob);node.content={uri:name};
   include(bounds,chunk.bounds.min);include(bounds,chunk.bounds.max);
   stats.triangles+=chunk.indices.length/6;
   if(stats.parts%96===0)await progress('詳細地形を保存　'+stats.parts+' ファイル　'+tile.x+' / '+tile.y);
  }
  if(step>1){
   const mx=Math.floor((x0+x1)*.5),my=Math.floor((y0+y1)*.5);
   const children=[];
   for(const [a,b] of [[x0,mx],[mx,x1]])for(const [c,d] of [[y0,my],[my,y1]]){
    const child=await subdivide(a,c,b,d,step/2);
    if(child){children.push(child.node);include(bounds,child.bounds.min);include(bounds,child.bounds.max);}
   }
   if(children.length)node.children=children;
  }
  if(!node.children&&!node.content)return null;
  node.geometricError=node.children?Math.max(.05,field.size*step/last):0;
  node.boundingVolume=box(bounds);
  return {node,bounds};
 }
 const tree=await subdivide(0,0,last,last,2**Math.max(0,Math.ceil(Math.log2(last/96))));
 if(!tree)return null;
 tree.node.transform=field.frame.transform;
 return {group:tree.node,stats};
}
export async function terrainManifest(root,tiles,credits,offset){
 if(!tiles.length)return null;
 const ecef=extent(),children=tiles.map(t=>t.group);
 for(const {group:g} of tiles){
  const m=g.transform,[x,y,z,w,,,,l,,,,h]=g.boundingVolume.box;
  for(const dx of [-w,w])for(const dy of [-l,l])for(const dz of [-h,h]){
   include(ecef,[0,1,2].map(i=>m[i]*(x+dx)+m[4+i]*(y+dy)+m[8+i]*(z+dz)+m[12+i]));
  }
 }
 const center=ecef.max.map((v,i)=>(v+ecef.min[i])*.5),h=ecef.max.map((v,i)=>.5*(v-ecef.min[i]));
 const stats=tiles.map(t=>t.stats);
 const manifest={asset:{version:'1.1',gltfUpAxis:'Y'},geometricError:1200,
  root:{boundingVolume:{box:[...center,h[0],0,0,0,h[1],0,0,0,h[2]]},geometricError:900,refine:'REPLACE',children},
  extras:{attribution:[...credits],ellipsoidOffset:offset,stats}};
 await atomic(resolve(root,'terrain','tileset.json'),Buffer.from(JSON.stringify(manifest)));
 return {tiles:tiles.length,parts:stats.reduce((n,s)=>n+s.parts,0),cells:stats.map(s=>s.tile)};
}
