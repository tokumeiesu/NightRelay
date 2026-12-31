import {readFile,readdir} from 'node:fs/promises';
import {fileURLToPath} from 'node:url';
import {resolve} from 'node:path';
import {inflateSync} from 'node:zlib';
import {conditionGround} from './ground-rules.mjs';
const catalog=fileURLToPath(new URL('./tunnel-registry/',import.meta.url));
const finite=Number.isFinite;
const xy=p=>Array.isArray(p)&&p.length===2&&p.every(finite);
export function localTunnelXY(g,lat,lon){
 if(!xy(g?.origin)||!xy(g.east)||!xy(g.north)||![lat,lon].every(finite))return null;
 const [a,c]=g.east,[b,d]=g.north,det=a*d-b*c;if(det<1e-11||det>8e-10)return null;
 const X=lon-g.origin[0],Y=lat-g.origin[1];
 return [(d*X-b*Y)/det,-(-c*X+a*Y)/det];
}
function dist(p,a,b){
 if(!xy(p)||!xy(a)||!xy(b))return Infinity;
 const x=b[0]-a[0],y=b[1]-a[1],L=x*x+y*y;if(L<.01)return Infinity;
 const t=Math.min(1,Math.max(0,((p[0]-a[0])*x+(p[1]-a[1])*y)/L));
 return Math.hypot(p[0]-a[0]-x*t,p[1]-a[1]-y*t);
}
export async function registeredTunnelRegion(lat,lon,{directory=catalog}={}){
 if(!Number.isFinite(lat)||!Number.isFinite(lon))return null;
 const names=(await readdir(directory).catch(()=>[])).filter(x=>/^[a-z0-9-]{4,65}\.nrtd$/i.test(x)).sort().slice(0,64);
 const matches=[];
 for(const n of names)try{
  const bytes=await readFile(resolve(directory,n));if(bytes.length>900_000)continue;
  const r=JSON.parse(inflateSync(bytes,{maxOutputLength:2_500_000}));const g=r.measuredLocalGeo,t=r.terrain,e=r.registeredTunnelEvidence;
  if(!e||!Array.isArray(e.qaRoute)||e.qaRoute.length<4||e.qaRoute.length>240||e.minClearDistanceToOtherAxisM<8||t?.datum!=='NN2000'||r.size!==288||t.n!==289)continue;
  if(typeof e.proof?.licence!=='string'||!Array.isArray(r.tunnelProfiles)||r.tunnelProfiles.length!==1||r.tunnelProfiles[0].license!=='CC BY 4.0')continue;
  const p=localTunnelXY(g,lat,lon);if(!p||Math.max(Math.abs(p[0]),Math.abs(p[1]))>116)continue;
  const nearest=Math.min(...e.qaRoute.slice(1).map((b,i)=>dist(p,e.qaRoute[i],b)));if(nearest>31)continue;
  matches.push({r,nearest});
 }catch{}
 if(!matches.length)return null;
 matches.sort((a,b)=>a.nearest-b.nearest);
 if(matches.length>1&&matches[1].nearest-matches[0].nearest<6)return null;
 const {r}=matches[0],enc=r.terrain.heightEncoding;
 if(enc.scale!==.01||enc.count!==289*289||!finite(enc.offset)||typeof enc.zlib_u16le!=='string'||enc.zlib_u16le.length>350_000)return null;
 const raw=inflateSync(Buffer.from(enc.zlib_u16le,'base64'),{maxOutputLength:enc.count*2});
 if(raw.length!==enc.count*2)return null;
 r.terrain.heights=Array.from({length:enc.count},(_,i)=>enc.offset+.01*raw.readUInt16LE(i*2));
 delete r.terrain.heightEncoding;
 r.sceneStage='registered-tunnel-terrain';
 r.runtimeWarnings=['NLOD 2.0 NVDB road-axis coordinates and Kartverket CC BY 4.0 DTM; OSM contributors ODbL directed bore match. Lane envelope / headroom in game are estimates.'];
 const x=conditionGround(r);
 if(x.tunnelRoadAudit?.corridorsPrepared!==1)return null;
 return x;
}

