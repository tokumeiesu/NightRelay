// One compact evidence plane per z14 tile. North is up, x increases
// eastward. Pixels describe sources, never navigable/collision geometry.
import {deflateSync} from 'node:zlib';

export const Cover=Object.freeze({unclassified:0,grass:1,brush:2,wood:3,soil:4,sand:5,gravel:6,
  talus:7,rock:8,snow:9,blocked:10,concrete:11,urban:12,water:13,dune:14});
const side=512;
const asMetres=(v,hi)=>{
  const text=String(v??'').trim().replace(/\s*m$/i,'');
  if(!/^\d+(?:\.\d+)?$/.test(text))return 0;
  const n=Number(text);return n>0&&n<=hi?n:0;
};
function habitat(p){
  if(p.natural==='water'||p.waterway==='riverbank'||p.landcover==='water'||p.landuse==='reservoir')return Cover.water;
  if(p.natural==='desert'||p.natural==='dune'||p.landcover==='dune'||p.landcover==='desert'||p.terrain==='desert')return Cover.dune;
  if(p.natural==='sand'||p.natural==='beach'||p.surface==='sand'||p.landcover==='sand')return Cover.sand;
  if(p.building&&p.building!=='no'||p.highway||p.amenity==='parking'||
    ['asphalt','concrete','paving_stones','sett','paved','concrete:plates'].includes(p.surface))return Cover.concrete;
  if(p.natural==='glacier'||p.natural==='snowfield'||p.landcover==='snow'||p.surface==='snow')return Cover.snow;
  if(p.natural==='bare_rock'||p.surface==='rock')return Cover.rock;
  if(p.natural==='scree'||p.natural==='fell')return Cover.talus;
  if(p.natural==='shingle'||['gravel','pebblestone','fine_gravel'].includes(p.surface))return Cover.gravel;
  if(['earth','ground','mud','dirt'].includes(p.surface)||p.landcover==='bare_ground'||p.landuse==='construction')return Cover.soil;
  if(['farm','farmland','farmyard','allotments','paddy','orchard','vineyard'].includes(p.landuse))return Cover.soil;
  if(p.natural==='wood'||p.landuse==='forest'||['forest','trees','wood','tree_canopy'].includes(p.landcover))return Cover.wood;
  if(['scrub','heath','shrubbery'].includes(p.natural)||['bushes','scrub'].includes(p.landcover))return Cover.brush;
  if(p.natural==='grassland'||p.landcover==='grass'||p.surface==='grass'||['grass','meadow','pasture','ranch','recreation_ground','village_green'].includes(p.landuse)||
      ['garden','park','dog_park','golf_course'].includes(p.leisure))return Cover.grass;
  if(['residential','commercial','industrial','retail','depot','railway','garages','port'].includes(p.landuse)||
      ['urban','built_up','artificial'].includes(p.landcover))return Cover.urban;
  return 0;
}
// Even/odd fill across all rings, including islands. Only the part within
// the publication tile is touched, even for a cross-border glacier.
// Region-scale urban land use is a fallback. A garden, a dune and an
// actual paved footprint all carry more specific evidence.
const priority=[0,2,3,4,5,7,6,7,7,8,9,10,1,11,7];
function paint(mask,rings,type){
  const rows=new Map();
  for(const ring of rings){
    for(let j=0;j<ring.length;j++){
      let [ax,ay]=ring[j], [bx,by]=ring[(j+1)%ring.length];
      if(ay>by){[ax,bx]=[bx,ax];[ay,by]=[by,ay];}
      const lo=Math.max(0,Math.ceil(ay-.5)),hi=Math.min(side,Math.ceil(by-.5));
      if(lo>=hi)continue;
      for(let y=lo;y<hi;y++){
        if(!rows.has(y))rows.set(y,[]);
        rows.get(y).push(ax+(y+.5-ay)*(bx-ax)/(by-ay));
      }
    }
  }
  for(const [y,xs] of rows){
    xs.sort((a,b)=>a-b);
    for(let j=1;j<xs.length;j+=2){
      const end=y*side+Math.min(side,Math.ceil(xs[j]-.5));
      for(let i=y*side+Math.max(0,Math.ceil(xs[j-1]-.5));i<end;i++)if(priority[type]>priority[mask[i]])mask[i]=type;
    }
  }
}
export function landform({features,span,half,transform,inverse,clean,within,safe}){
  const mask=Buffer.alloc(side*side),events=[],visited=new Set();
  const px=q=>{const [x,y]=transform(q);return [(.5+x/span)*side,(.5-y/span)*side];};
  let vertices=0;
  for(const f of features){
    const g=f?.geometry,p=f?.properties??{};
    if(!g||p.bridge==='yes'||p.tunnel==='yes'||Number(p.layer)>0||Number(p.layer)<0)continue;
    const falls=p.waterway==='waterfall'||p.natural==='waterfall';
    const cliff=p.natural==='cliff';
    const kind=habitat(p);
    if(!kind&&!falls&&!cliff)continue;
    const q=g.coordinates;
    if(falls||cliff){
      let geometry;
      if(g.type==='Point'&&clean(q))geometry=[q];
      else if(g.type==='LineString'&&Array.isArray(q)&&q.length>1&&q.length<=8192&&q.every(clean))geometry=q;
      if(!geometry)continue;
      const segment=geometry.map(transform);
      const samples=cliff?Math.min(4096,segment.length-1):1;
      const height=asMetres(p.height??p['waterfall:height'],420);
      const width=asMetres(p.width,500);
      for(let i=0;i<samples&&events.length<1024;i++){
        const a=segment[i],b=segment[cliff?i+1:segment.length-1];
        const len=Math.hypot(b[0]-a[0],b[1]-a[1]);
        if(!Number.isFinite(len)||len>9200||cliff&&len<1.)continue;
        const angle=len>.1?Math.atan2(b[0]-a[0],b[1]-a[1])*180/Math.PI:361;
        const count=cliff?Math.ceil(len/13):1;
        for(let j=0;j<count&&events.length<1024;j++){
          const u=(j+.5)/count,x=a[0]+(b[0]-a[0])*u,y=a[1]+(b[1]-a[1])*u;
          if(!within(x,y)||!safe(x,y,1.1))continue;
          const id=[falls?1:2,Math.floor(x/2),Math.floor(y/2)].join();
          if(visited.has(id))continue;
          visited.add(id);
          events.push([falls?1:2,...inverse(x,y),height,cliff?len/count:width,angle]);
        }
      }
      continue;
    }
    const polygons=g.type==='Polygon'?[q]:g.type==='MultiPolygon'?q:[];
    if(!Array.isArray(polygons))continue;
    for(const rings of polygons){
      if(!Array.isArray(rings)||!rings.length||rings.length>256||
          rings.some(r=>!Array.isArray(r)||r.length<4||r.length>48000||!r.every(clean)))continue;
      vertices+=rings.reduce((sum,r)=>sum+r.length,0);
      if(vertices>600000)break;
      paint(mask,rings.map(r=>r.map(px)),kind);
    }
  }
  // Keep every mapped traffic corridor clear even when a polygon overlaps it.
  for(let i=0;i<mask.length;i++){
    if(mask[i]===Cover.water||mask[i]===Cover.concrete)continue;
    const x=((i%side+.5)/side)*span-half,y=half-((Math.floor(i/side)+.5)/side)*span;
    if(!safe(x,y,Math.min(2.5,.55*span/side)))mask[i]=Cover.blocked;
  }
  return {v:1,side,bytes:deflateSync(mask,{level:5}).toString('base64'),events};
}
