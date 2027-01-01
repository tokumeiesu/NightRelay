import {get} from './import-map.mjs';
import {providerCatalogue,validateProvider,providerFields,normalizeProviderFeatures} from './agency-road-paint-sources.mjs';
export const agencyCredit='Public agency road-paint records (dash phases reconstructed)';
const pt=p=>Array.isArray(p)&&p.length>=2&&Number.isFinite(p[0])&&Number.isFinite(p[1])&&Math.abs(p[0])<=180&&Math.abs(p[1])<=85;
const clamp=(n,a,b)=>Math.max(a,Math.min(b,n));
const dist=(a,b)=>Math.hypot(a[0]-b[0],a[1]-b[1]);
const mix=(a,b,t)=>[a[0]+t*(b[0]-a[0]),a[1]+t*(b[1]-a[1])];
const overlap=(a,b)=>a[0]<b[2]&&a[2]>b[0]&&a[1]<b[3]&&a[3]>b[1];
export async function loadAgencyRoadPaint(box,getBytes=get,catalogue=providerCatalogue){
 const providers=catalogue.map(validateProvider).filter(p=>overlap(p.bounds,box));if(!providers.length)return null;
 const jobs=await Promise.allSettled(providers.map(async p=>{
  const query=new URL(p.url);
  for(const [k,v] of Object.entries({f:'geojson',where:p.where,geometry:box.join(','),geometryType:'esriGeometryEnvelope',
   inSR:4326,outSR:4326,outFields:providerFields(p),returnGeometry:'true',returnZ:'false',orderByFields:p.fields.id,resultRecordCount:2000}))query.searchParams.set(k,v);
  return normalizeProviderFeatures(p,JSON.parse(await getBytes(query.href,p.host,1024*1024,5000)));
 }));
 if(jobs.every(r=>r.status==='rejected'))throw jobs[0].reason;
 return jobs.flatMap(r=>r.status==='fulfilled'?r.value:[]);
}
export function assembleAgencyRoadPaint(box,input,network,osmMarks=[]){
 if(!Array.isArray(network)||!input)return [];
 const docs=Array.isArray(input)?input:normalizeProviderFeatures(providerCatalogue[0],input);
 if(docs.length>4000)return [];
 // Use mapped road layers and tangent, never project a missing or ambiguous location to pavement.
 const scale=111319.49,C=scale*Math.cos((box[1]+box[3])*Math.PI/360),xy=p=>[(p[0]-box[0])*C,(p[1]-box[1])*scale];
 const ll=p=>[(box[0]+p[0]/C),(box[1]+p[1]/scale)].map(v=>Math.round(v*1e8)/1e8);
 const W=(box[2]-box[0])*C,H=(box[3]-box[1])*scale;
 const cells=new Map(),protectedOSM=new Map(), markClaims=new Map();
 const k=(x,y)=>Math.floor(x/32)+':'+Math.floor(y/32);
 function index(map,a,b,e,pad){
  const lo=[Math.min(a[0],b[0])-pad,Math.min(a[1],b[1])-pad],hi=[Math.max(a[0],b[0])+pad,Math.max(a[1],b[1])+pad];
  if(!overlap([...lo,...hi],[0,0,W,H]))return;
  for(let y=lo[1];y<=hi[1]+32;y+=32)for(let x=lo[0];x<=hi[0]+32;x+=32){const s=k(x,y);if(!map.has(s))map.set(s,[]);map.get(s).push(e);}
 }
 const val=(p,a,b)=>{
  const dx=b[0]-a[0],dy=b[1]-a[1],l=dx*dx+dy*dy;
  if(l<.04)return Infinity;
  const u=clamp(((p[0]-a[0])*dx+(p[1]-a[1])*dy)/l,0,1);
  return Math.hypot(p[0]-a[0]-u*dx,p[1]-a[1]-u*dy);
 };
 for(const f of network){
  const tag=f?.properties,g=f?.geometry,path=g?.coordinates,id=f.id;
  if(g?.type!=='LineString'||!Array.isArray(path)||path.length>2500||!tag||!path.every(pt))continue;
  if(!/^(motorway|trunk|primary|secondary|tertiary|unclassified|residential|service|living_street)(_link)?$/.test(tag.highway??''))continue;
  const separated=(tag.bridge&&tag.bridge!=='no')||(tag.tunnel&&tag.tunnel!=='no')||Number(tag.layer)||tag.location==='underground';
  const width=Number(String(tag.width??'').replace(/ m$/,'')), max=Number.isFinite(width)&&width>=3&&width<=30?width*.5+1:(tag.highway==='service'?3.7:6.0);
  for(let i=1;i<path.length;i++){const a=xy(path[i-1]),b=xy(path[i]);if(dist(a,b)>1500)continue;
   index(cells,a,b,{a,b,separated,max,id},12);
  }
 }
 for(const e of osmMarks){if(e.kind?.endsWith('dashed')&&e.shape?.length===2&&e.shape.every(pt)){const a=xy(e.shape[0]),b=xy(e.shape[1]);index(protectedOSM,a,b,{a,b},1.2);}}
 const pointsIn=p=>p[0]>-.001&&p[0]<W+.001&&p[1]>-.001&&p[1]<H+.001;
 function admission(p,a,b){
  const axis=dist(a,b),nearest=(cells.get(k(...p))??[]).map(e=>({...e,d:val(p,e.a,e.b)})).filter(e=>e.d<=e.max).sort((u,v)=>u.d-v.d);
  if(nearest.some(e=>e.separated))return false;
  const e=nearest.find(e=>Math.abs(((b[0]-a[0])*(e.b[0]-e.a[0])+(b[1]-a[1])*(e.b[1]-e.a[1]))/(axis*dist(e.a,e.b)))>=.94);
  return e&&!nearest.some(other=>other.id!==e.id&&Math.abs(other.d-e.d)<.8);
 }
 function crop(a,b){
  let lo=0,hi=1;for(let i=0;i<2;i++){const d=b[i]-a[i],lim=i===0?W:H;if(Math.abs(d)<1e-8){if(a[i]<0||a[i]>(lim))return;continue;}const u=-a[i]/d,v=(lim-a[i])/d;lo=Math.max(lo,Math.min(u,v));hi=Math.min(hi,Math.max(u,v));}if(hi>lo)return [lo,hi];
 }
 const out=[];
 for(const f of docs){
  const {id,style,color:c,width,edit,dashM:dash,gapM:gap,providerId,providerLabel,sourceUrl,licenseUrl}=f;
  if(!['white','yellow'].includes(c)||!Number.isSafeInteger(id)||!Number.isFinite(dash)||!Number.isFinite(gap)||dash<.1||gap<.1)continue;
  const g=f.geometry, runs=g?.type==='LineString'?[g.coordinates]:g?.type==='MultiLineString'?g.coordinates:[];
  if(!Array.isArray(runs)||runs.length>40)continue;
  const step=dash+gap;
  for(const [run,list] of runs.entries()){
   if(!Array.isArray(list)||list.length<2||list.length>2500||!list.every(pt))continue;
   const path=list.map(xy);let chain=0;
   for(let j=1;j<path.length;j++){
    const a=path[j-1],b=path[j],L=dist(a,b),base=chain;chain+=L;
    if(L<.03||L>1500)continue;
    const range=crop(a,b);if(!range)continue;
    for(let d=Math.floor((base+L*range[0])/step);d*step<base+L*range[1];d++){
     const lo=Math.max(range[0],(d*step-base)/L),hi=Math.min(range[1],(d*step+dash-base)/L);
     if((hi-lo)*L<.10)continue;
     const U=mix(a,b,lo),V=mix(a,b,hi),M=mix(U,V,.5),seen=(protectedOSM.get(k(...M))??[]);
     if(!pointsIn(M)||seen.some(e=>val(M,e.a,e.b)<.5)||![U,M,V].every(p=>admission(p,a,b)))continue;
     if((markClaims.get(k(...M))??[]).some(e=>val(M,e.a,e.b)<.19&&val(U,e.a,e.b)<.19&&val(V,e.a,e.b)<.19))continue;
     index(markClaims,U,V,{a:U,b:V},.21);
     out.push({id:providerId+':'+id+':'+run+':'+j+':'+d,kind:'agency-'+c+'-dash-fragment',sourceTag:'agency=public-road-paint;style=published-dash-pattern',
      shape:[ll(U),ll(V)],...(width?{paintWidthCm:width}:{}),styleEvidence:style,sourceId:id,providerId,providerLabel,sourceUrl,licenseUrl,
      ...(Number.isFinite(edit)?{sourceEdit:edit}:{})});
    }
   }
  }
 }
 return out;
}
