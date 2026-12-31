import {sceneBytes} from './scene-envelope.mjs';
import {assetRows,mergeOpenWindow,uniqueFacades} from './open-earth.mjs';
import {connectRoads} from './road-structures.mjs';
import {planArchitecture} from './architecture.mjs';
import {sceneDetailGeneration} from './scene-cache-upgrade.mjs';
import {conditionGround} from './ground-rules.mjs';
import {planCity,clippedRoad} from './city-rules.mjs';
// Bounded explicit 1x1 or 3x3 import. All geometry shares the central tile's
// projected metre scale and a common height lattice. No automatic network prefetch.
import {tileAt,importRegion,get,sha,atomic} from './import-map.mjs';
import {readFile,mkdir} from 'node:fs/promises';
import {resolve} from 'node:path';
import {loadDetail,importExternalDetail} from './detail.mjs';
import {fileURLToPath} from 'node:url';
const key=t=>`${t.z}-${t.x}-${t.y}`;
const wrap=(x,n)=>(x%n+n)%n;
export function tileCenter(t){let n=2**t.z;return {lat:Math.atan(Math.sinh(Math.PI*(1-2*(t.y+.5)/n)))*180/Math.PI,lon:(t.x+.5)/n*360-180};}
export function neighborhood(c,r=1){if(![0,1,2].includes(r)||c.z!==14||c.y-r<0||c.y+r>=2**c.z)throw Error('Unsupported window');let out=[];for(let dy=-r;dy<=r;dy++)for(let dx=-r;dx<=r;dx++)out.push({z:c.z,x:wrap(c.x+dx,2**c.z),y:c.y+dy,dx,dy});return out;}
// Liang-Barsky clipping: no overlap of buffered vector segments outside their tile.
export function clipRoad(a,b,half){let lo=0,hi=1,d=[b[0]-a[0],b[1]-a[1]];for(let [p,q] of [[-d[0],a[0]+half],[d[0],half-a[0]],[-d[1],a[1]+half],[d[1],half-a[1]]]){if(p===0){if(q<0)return null;}else{let t=q/p;if(p<0)lo=Math.max(lo,t);else hi=Math.min(hi,t);if(lo>=hi)return null;}}return [a.map((v,i)=>v+d[i]*lo),a.map((v,i)=>v+d[i]*hi)];}
const cross=(a,b,c)=>(b[0]-a[0])*(c[1]-a[1])-(b[1]-a[1])*(c[0]-a[0]);
// Ear clipping for simple outer rings. Reject invalid/self-intersecting outlines;
// legacy renderer can fall back to a box. No guessed filling of interior courtyards.
export function triangulate(input){if(!Array.isArray(input)||input.length<3||input.length>256||input.some(p=>!Array.isArray(p)||p.length!==2||!p.every(Number.isFinite)))return null;let ring=[];for(let p of input)if(!ring.length||Math.hypot(p[0]-ring.at(-1)[0],p[1]-ring.at(-1)[1])>.001)ring.push(p);if(ring.length>2&&Math.hypot(ring[0][0]-ring.at(-1)[0],ring[0][1]-ring.at(-1)[1])<.001)ring.pop();let changed=true;while(changed&&ring.length>3){changed=false;for(let i=0;i<ring.length;i++){let a=ring[(i+ring.length-1)%ring.length],b=ring[i],c=ring[(i+1)%ring.length];if(Math.abs(cross(a,b,c))<1e-6){ring.splice(i,1);changed=true;break;}}}let area=ring.reduce((s,a,i)=>{let b=ring[(i+1)%ring.length];return s+a[0]*b[1]-a[1]*b[0]},0);if(ring.length<3||Math.abs(area)<.01)return null;if(area<0)ring.reverse();// Reject non-adjacent edge intersections (including non-adjacent touches).
for(let i=0;i<ring.length;i++)for(let j=i+2;j<ring.length;j++){if(i===0&&j===ring.length-1)continue;let a=ring[i],b=ring[(i+1)%ring.length],c=ring[j],d=ring[(j+1)%ring.length];if(Math.max(a[0],b[0])+1e-8<Math.min(c[0],d[0])||Math.max(c[0],d[0])+1e-8<Math.min(a[0],b[0])||Math.max(a[1],b[1])+1e-8<Math.min(c[1],d[1])||Math.max(c[1],d[1])+1e-8<Math.min(a[1],b[1]))continue;if(cross(a,b,c)*cross(a,b,d)<=0&&cross(c,d,a)*cross(c,d,b)<=0)return null;}let idx=ring.map((_,i)=>i),tris=[];while(idx.length>3){let found=false;for(let j=0;j<idx.length;j++){let i=idx[(j+idx.length-1)%idx.length],k=idx[j],l=idx[(j+1)%idx.length],a=ring[i],b=ring[k],c=ring[l];if(cross(a,b,c)<=1e-6)continue;if(idx.some(m=>m!==i&&m!==k&&m!==l&&cross(a,b,ring[m])>=-1e-6&&cross(b,c,ring[m])>=-1e-6&&cross(c,a,ring[m])>=-1e-6))continue;tris.push(i,k,l);idx.splice(j,1);found=true;break;}if(!found)return null;}if(cross(...idx.map(i=>ring[i]))<=1e-6)return null;tris.push(...idx);return {ring,triangles:tris};}
// Match regional renderer eligibility. Keep unmapped footprints as lower-priority metadata.
export function hasSourceVolume(b){
 return (b.heightProvenance==='open:source-height'||b.heightProvenance==='plateau:measuredHeight'||b.heightProvenance==='overture:height'||b.heightProvenance==='gba:height')&&
  Number.isFinite(b.observedHeight)&&b.observedHeight>=1&&b.observedHeight<=1000&&
  !(b.minHeight>0||b.minFloor>0)&&Array.isArray(b.ring)&&b.ring.length>=3&&b.ring.length<=256;
}
function buildingBudget(entries,center){
 const selected=new Map(entries.map(e=>[e,[]])),seen=new Map(entries.map(e=>[e,new Set()]));
 let left=10000;
 function distribute(group,measured,maxTake=left){
  const queues=group.map(e=>({e,rows:e.buildings.filter(b=>hasSourceVolume(b)===measured)}));const prefix=measured?0:10000000;
  for(let i=0;left&&maxTake>0&&queues.some(v=>i<v.rows.length);i++){

   for(const {e,rows} of queues){
    if(!left||maxTake<=0)break;
    if(i<rows.length&&!seen.get(e).has(prefix+i)){selected.get(e).push(rows[i]);seen.get(e).add(prefix+i);left--;maxTake--;}
   }

  }
 }
 distribute([center],true,2400);
 if(left)distribute(entries,true,Math.max(0,left-900));
 if(left)distribute(entries,false);
 if(left)distribute(entries,true);
 return selected;
}
// When the centre-first budget fills up, a tunnel can lose its last link
// or its far bridge. Reserve source rows at the mapped joints in the shared
// metre frame before passing the same 20,000-row budget to connectRoads.
function tunnelPriority(entries,tiles,size){
 const cells=new Set(),cell=([x,y])=>Math.floor(x/3)+','+Math.floor(y/3);
 const mapped=r=>r.tunnel&&r.tunnelEvidence==='mapped-tunnel-flag'&&!r.underConstruction;
 for(const t of tiles){
  const d=entries.find(v=>v.tile.x===t.x&&v.tile.y===t.y&&v.tile.z===t.z);
  if(!d?.roads||!Number.isFinite(d.size)||d.size<10)continue;
  for(const road of d.roads){
   if(!mapped(road))continue;
   const ends=clipRoad(road.a,road.b,d.size/2);
   if(!ends)continue;
   for(const [x,y] of ends){
    const a=(x/d.size+t.dx)*size,b=(y/d.size+t.dy)*size;
    for(let i=-1;i<=1;i++)for(let j=-1;j<=1;j++)cells.add(cell([a+i*3,b+j*3]));
   }
  }
 }
 return (r,a,b)=>mapped(r)||(!r.tunnel&&cells.size>0&&(cells.has(cell(a))||cells.has(cell(b))));
}
export function mergeWindow(c,r,entries,{centerFirst=false}={}){let expected=neighborhood(c,r),w=2*r+1;if(entries.length!==expected.length)throw Error('Incomplete window');let center=entries.find(e=>e.tile.x===c.x&&e.tile.y===c.y);let size=center?.size,n=center?.terrain?.n;if(!Number.isFinite(size)||size<10||size>10000||![65,97].includes(n)||w*(n-1)+1>321)throw Error('Missing center terrain');let grid=w*(n-1)+1,heights=new Float64Array(grid*grid),counts=new Uint8Array(grid*grid),tiers=new Uint8Array(grid*grid),roads=[],buildings=[],tiles=[],plants=[],openAssets=[],openSources=new Map();
 const budget=buildingBudget(entries,center);
 const crowded=entries.reduce((n,d)=>n+(d?.roads?.length??0),0)>20000;
 const needed=crowded?tunnelPriority(entries,expected,size):null;
 const protectedRows=new Set();
 let replaceAt=19999;
 for(let t of (centerFirst||crowded)?[...expected].sort((a,b)=>Math.hypot(a.dx,a.dy)-Math.hypot(b.dx,b.dy)):expected){let d=entries.find(v=>v.tile.x===t.x&&v.tile.y===t.y&&v.tile.z===t.z);if(!d||d.schema!==1||!Number.isFinite(d.size)||d.size<10||!d.terrain||d.terrain.n!==n||d.terrain.datum!==center.terrain.datum||d.terrain.heights.length!==n*n||d.terrain.heights.some(h=>!Number.isFinite(h)||h< -12000||h>10000))throw Error('Missing/invalid terrain '+key(t));let ix=t.dx+r,iy=t.dy+r;for(let y=0;y<n;y++)for(let x=0;x<n;x++){let i=(iy*(n-1)+y)*grid+ix*(n-1)+x;const tier=d.terrain.coarse===true?1:2;
 if(tier<tiers[i])continue;
 if(tier>tiers[i]){heights[i]=0;counts[i]=0;tiers[i]=tier;}
 heights[i]+=d.terrain.heights[y*n+x];counts[i]++;}let point=p=>[(p[0]/d.size+t.dx)*size,(p[1]/d.size+t.dy)*size];for(const road of d.roads){
  const cl=clipRoad(road.a,road.b,d.size/2);
  if(!cl)continue;
  const a=point(cl[0]),b=point(cl[1]),priority=needed?.(road,a,b);
  const atCapacity=roads.length===20000;
  if(atCapacity){
   if(!priority)continue;
   while(replaceAt>=0&&(protectedRows.has(replaceAt)||roads[replaceAt].bridge||roads[replaceAt].structure))replaceAt--;
   if(replaceAt<0)continue;
  }
  const index=atCapacity?replaceAt--:roads.length;
  if(priority)protectedRows.add(index);
  roads[index]={...road,...(Number.isFinite(road.riseA)&&Number.isFinite(road.riseB)?clippedRoad(road,cl):{}),a,b,tileSection:iy*w+ix};
 }for(let b of budget.get(d)){let ring=b.ring.map(point),poly=triangulate(ring);buildings.push({...b,ring,...(poly??{}),...(b.openAnchor?{openAnchor:point(b.openAnchor),openScale:size/d.size}:{}),tileSection:iy*w+ix});}
 for(const row of d.openSources??[])openSources.set([row.id,row.credit,row.license].join('|'),row);
 if(d.openAssets?.length)openAssets.push(...assetRows(d.openAssets,t,size,w));
 tiles.push({openDetail:d.openDetail,openGround:d.openGround,openRevision:d.openRevision,openCity:d.openCity,openRoad:d.openRoad,z:t.z,x:t.x,y:t.y,ix,iy,photo:d.photo??false,photoDetail:d.photoDetail??false,photoDetailGrid:[8,16].includes(d.photoDetailGrid)?d.photoDetailGrid:4,photoGlobal:d.photoGlobal??false,photoSentinel:d.photoSentinel??false,photoEOX:d.photoEOX??false,photoSwiss:d.photoSwiss??false,photoTemporal:d.photoTemporal??false,photoTemporalHash:d.photoTemporalHash??"",photoAttribution:d.photoAttribution??"",photoBaseAttribution:d.photoBaseAttribution??d.photoAttribution??""});}
 for(let i=0;i<heights.length;i++){if(!counts[i])throw Error('Missing lattice vertex');heights[i]/=counts[i];}
 // Runtime bores use the final heights of both approaches across all tiles.
 // Keep the surveyed mouth positions, including a portal on a bridge end.
 uniqueFacades(buildings);
 const connected=connectRoads(roads,{tiles,size,width:w,buildings,retainTubes:true});
 planArchitecture(buildings,connected,{tile:c,span:size,width:w});
 return {schema:1,source:center.source,tile:c,lat:center.lat,lon:center.lon,size:size*w,roads:connected,sceneDetailGeneration,buildings,plants,openAssets:openAssets.slice(0,3500),openSources:[...openSources.values()],terrain:{n:grid,heights:[...heights],datum:center.terrain.datum,source:center.terrain.source},window:{width:w,tileGrid:n,tiles}};}
// JPEG dimensions from SOF; cap pixels before the engine decoder runs.
export function jpegSize(b){if(b.length<4||b.length>4*1024*1024||b[0]!==255||b[1]!==216||b.at(-2)!==255||b.at(-1)!==217)throw Error('Invalid JPEG');for(let i=2;i+4<=b.length;){if(b[i++]!==255)break;while(b[i]===255)i++;let m=b[i++];if(m===0xda||m===0xd9)break;if(m===0x01||(m>=0xd0&&m<=0xd7))continue;let len=b.readUInt16BE(i);if(len<2||i+len>b.length)break;if([0xc0,0xc1,0xc2].includes(m)&&len>=8){let h=b.readUInt16BE(i+3),w=b.readUInt16BE(i+5);if(w<1||h<1||w>2048||h>2048)throw Error('JPEG dimension limit');return {w,h};}i+=len;}throw Error('JPEG frame missing');}
export async function importWindow(lat,lon,dir,{radius=1,refresh=false,offline=false,photos=false,detail=false,external=null,getBytes=get}={}){if(refresh&&offline)throw Error('Conflicting options');if(radius===2&&!offline)throw Error('5x5 uses saved tiles only');if(detail&&!photos)throw Error('Detail requires photos');if(external&&!detail)throw Error('External import requires detail');let c=tileAt(lat,lon),tiles=neighborhood(c,radius),entries=[],used=0;await mkdir(dir,{recursive:true});let bounded=async(url,host,max=12*1024*1024)=>{let lim=host==='tiles.openfreemap.org'?Math.min(max,50_000_000-used):max;if(lim<=0)throw Error('OpenFreeMap 50MB budget');let b=await getBytes(url,host,lim);if(b.length>lim)throw Error('Response limit');if(host==='tiles.openfreemap.org')used+=b.length;return b;};
 for(let t of tiles){let pos=tileCenter(t);await importRegion(pos.lat,pos.lon,dir,{refresh,offline,activate:false,getBytes:bounded});let folder=resolve(dir,'regions',key(t));let b=await readFile(resolve(folder,'region.json'));if(sha(b)!==(await readFile(resolve(folder,'region.json.sha256'),'utf8')).trim())throw Error('Tile hash mismatch');let d=JSON.parse(b);d.photo=false;d.photoDetail=false;if(photos){let p=resolve(folder,'photo.jpg');try{let image;try{if(refresh)throw Error('refresh');image=await readFile(p);if(sha(image)!==(await readFile(p+'.sha256','utf8')).trim())throw Error('Photo hash mismatch');jpegSize(image);}catch(e){if(offline)throw e;image=await bounded(`https://cyberjapandata.gsi.go.jp/xyz/seamlessphoto/${t.z}/${t.x}/${t.y}.jpg`,'cyberjapandata.gsi.go.jp',4*1024*1024);jpegSize(image);await atomic(p,image);await atomic(p+'.sha256',sha(image));}d.photo=true;}catch(e){console.warn('Photo unavailable '+key(t)+': '+e.message);}}if(detail&&t.dx===0&&t.dy===0){try{const attrib=external?await importExternalDetail(external,folder,t,jpegSize):await loadDetail(folder,t,{offline,refresh,getBytes:bounded,jpegSize});d.photoDetail=true;d.photo=true;d.photoAttribution=attrib;}catch(e){console.warn('Detailed imagery unavailable: '+e.message);}}entries.push(d);}
 await mergeOpenWindow(dir,entries,lat,lon);let merged=conditionGround(planCity(mergeWindow(c,radius,entries))),b=sceneBytes(merged);await atomic(resolve(dir,'region.json'),b);return {tile:c,tiles:entries.length,grid:merged.terrain.n,roads:merged.roads.length,buildings:merged.buildings.length,photos:merged.window.tiles.filter(t=>t.photo).length,detailPhotos:merged.window.tiles.filter(t=>t.photoDetail).length,plants:merged.plants.length,vectorBytes:used};}
if(process.argv[1]&&resolve(process.argv[1])===fileURLToPath(import.meta.url)){let [a,b,...flags]=process.argv.slice(2);if(!flags.includes('--accept')||flags.some(x=>!['--accept','--refresh','--offline','--photos','--single','--detail','--wide'].includes(x)&&!x.startsWith('--external=')))throw Error('Usage LAT LON --accept [--single|--wide] [--photos] [--detail] [--refresh|--offline]');if(flags.includes('--offline')&&flags.includes('--refresh'))throw Error('Conflicting options');importWindow(Number(a),Number(b),resolve(process.env.NIGHTRELAY_WORLD_DIR??'world'),{radius:flags.includes('--single')?0:flags.includes('--wide')?2:1,refresh:flags.includes('--refresh'),offline:flags.includes('--offline'),photos:flags.includes('--photos'),detail:flags.includes('--detail'),external:flags.find(x=>x.startsWith('--external='))?.slice(11)??null}).then(r=>console.log(JSON.stringify(r))).catch(e=>{console.error(e.stack);process.exitCode=1;});}
