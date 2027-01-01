import {roadParts} from './city-rules.mjs';
// Explicit single-tile import; uses the existing NightRelay MVT decoder.
import {VectorTile,Pbf} from './vector.mjs';
import {mkdir,writeFile,rename,readFile} from 'node:fs/promises';
import {resolve,dirname} from 'node:path';
import {fileURLToPath} from 'node:url';
import {createHash,randomUUID} from 'node:crypto';
import {decodeTerrain} from './terrain.mjs';
const root=resolve(dirname(fileURLToPath(import.meta.url)),'..');
const widths={motorway:12,trunk:11,primary:10,secondary:9,tertiary:8,minor:6,service:4.3,track:4};
export function tileAt(lat,lon,z=14){if(!Number.isFinite(lat)||!Number.isFinite(lon)||Math.abs(lat)>85||lon < -180||lon>=180)throw Error('Invalid coordinates');let n=2**z;return {z,x:Math.floor((lon+180)/360*n),y:Math.floor((1-Math.asinh(Math.tan(lat*Math.PI/180))/Math.PI)/2*n)}}
export function decode(bytes,t){let {z,x,y}=t,n=2**z,lat=Math.atan(Math.sinh(Math.PI*(1-2*(y+.5)/n)))*180/Math.PI,lon=(x+.5)/n*360-180,size=40075016.68557849*Math.cos(lat*Math.PI/180)/n;
let layers=new VectorTile(new Pbf(bytes)).layers, roads=[],buildings=[],land=[];
for(let name of ['transportation','building','landcover','landuse']){let layer=layers[name];if(!layer)continue;for(let i=0;i<layer.length;i++){let f=layer.feature(i),p=f.properties;for(let path of f.loadGeometry()){if(path.length<2)continue;let pts=path.map(q=>[(q.x/layer.extent-.5)*size,(q.y/layer.extent-.5)*size]);if(name==='transportation'&&f.type===2&&widths[p.class]){for(let part of roadParts(pts,{width:p.width,lanes:p.lanes,oneway:p.oneway,tags:p,road_flags:p.brunnel==='bridge'?['is_bridge']:p.brunnel==='tunnel'?['is_tunnel']:[],level_rules:Number.isFinite(Number(p.layer))?[{value:Number(p.layer)}]:[]})){if(Math.hypot(part.a[0]-part.b[0],part.a[1]-part.b[1])>.065)roads.push({...part,...(Number(p.ramp)===1?{ramp:true}:{}),width:widths[p.class],class:p.class});}}else if((name==='landcover'||name==='landuse')&&f.type===3&&pts.length>=4&&land.length<1000){let cls=p.class??p.subclass;if(['wood','forest','grass','meadow','park','scrub'].includes(cls))land.push({ring:pts,tree:['wood','forest'].includes(cls)});}else if(name==='building'&&f.type===3&&pts.length>=4){if(pts[0][0]===pts.at(-1)[0]&&pts[0][1]===pts.at(-1)[1])pts.pop();let area=pts.reduce((s,a,j)=>{let b=pts[(j+1)%pts.length];return s+a[0]*b[1]-a[1]*b[0]},0);if(area<=0)continue;let cx=pts.reduce((s,a)=>s+a[0],0)/pts.length,cz=pts.reduce((s,a)=>s+a[1],0)/pts.length;if(Math.abs(cx)>size/2||Math.abs(cz)>size/2)continue;if(Number(p.render_min_height)>0)continue;buildings.push({ring:pts,height:Math.min(300,Math.max(3,Number(p.render_height)||6)),cityFootprintEvidence:"openfreemap-odbl-outline-v1"});}}}}
return {schema:1,source:'OpenFreeMap / OpenMapTiles / OpenStreetMap (ODbL)',tile:t,lat,lon,size,roads,buildings,land};}
export async function get(url,host,max=12*1024*1024,timeout=30000,scope=null){if(new URL(url).protocol!=='https:'||new URL(url).hostname!==host)throw Error('Unexpected host');let r=await fetch(url,{headers:{'User-Agent':'NightRelayNative/0.3.7 (on-demand map rendering)'},signal:scope?AbortSignal.any([scope,AbortSignal.timeout(timeout)]):AbortSignal.timeout(timeout),redirect:'error'});if(!r.ok)throw Error('HTTP '+r.status);let out=[],len=0;for await(let chunk of r.body){len+=chunk.length;if(len>max)throw Error('Response exceeds limit');out.push(chunk)}return Buffer.concat(out)}
export const sha=b=>createHash('sha256').update(b).digest('hex');
export async function atomic(file,bytes){let tmp=file+'.'+randomUUID()+'.tmp';await writeFile(tmp,bytes,{flag:'wx'});await rename(tmp,file);}
export async function importRegion(lat,lon,dir,{refresh=false,getBytes=get,activate=true,offline=false}={}){
 let t=tileAt(lat,lon),cache=resolve(dir,'regions',`${t.z}-${t.x}-${t.y}`),file=resolve(cache,'region.json');await mkdir(cache,{recursive:true});
 if(!refresh){try{let b=await readFile(file),hash=(await readFile(file+'.sha256','utf8')).trim();if(sha(b)!==hash)throw Error('Cache hash mismatch');let d=JSON.parse(b);if(d.schema!==1||!d.terrain||d.tile.z!==t.z||d.tile.x!==t.x||d.tile.y!==t.y)throw Error('Cache version mismatch');if(activate)await atomic(resolve(dir,'region.json'),b);return {cached:true,roads:d.roads.length,buildings:d.buildings.length,terrain:true,tile:t};}catch(e){console.warn('Cache not usable:',e.message);}}
 if(offline)throw Error('Offline tile unavailable: '+`${t.z}-${t.x}-${t.y}`);
 let info=JSON.parse(await getBytes('https://tiles.openfreemap.org/planet','tiles.openfreemap.org',1024*1024));let url=info.tiles[0].replace('{z}',t.z).replace('{x}',t.x).replace('{y}',t.y);let bytes=await getBytes(url,'tiles.openfreemap.org');let data=decode(bytes,t);data.sha256=sha(bytes);
 // One explicit DEM tile. No bulk downloads or predictive requests.
 try{let png=await getBytes(`https://terrain.reearth.land/terrarium/elevation/${t.z}/${t.x}/${t.y}.png`,'terrain.reearth.land',4*1024*1024);data.terrain=decodeTerrain(png);data.terrain.sha256=sha(png);}catch(e){console.warn('Elevation unavailable; flat preview:',e.message);}
 if(!data.roads.length&&!data.buildings.length&&!data.terrain)throw Error('No usable region data');
 let b=Buffer.from(JSON.stringify(data));await atomic(file,b);await atomic(file+'.sha256',sha(b));if(activate)await atomic(resolve(dir,'region.json'),b);return {cached:false,roads:data.roads.length,buildings:data.buildings.length,terrain:!!data.terrain,tile:t};
}
async function main(){let [a,b,flag,refresh]=process.argv.slice(2);if(flag!=='--accept')throw Error('Usage: node tools/import-map.mjs LAT LON --accept [--refresh]');let dir=process.env.NIGHTRELAY_WORLD_DIR?resolve(process.env.NIGHTRELAY_WORLD_DIR):resolve(root,'world');console.log(JSON.stringify(await importRegion(Number(a),Number(b),dir,{refresh:refresh==='--refresh'})));}
if(process.argv[1]&&resolve(process.argv[1])===fileURLToPath(import.meta.url))main().catch(e=>{console.error(e.message);process.exitCode=1});
