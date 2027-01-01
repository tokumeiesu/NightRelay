// Bounded decoder for OSM XML exports from the pinned GeoDesk tool. There is
// no DTD/entity evaluation; tagged and anonymous nodes both carry identity
// in this export when the source bundle offers --waynode-ids.
const unescapeXML=s=>s.replace(/&(amp|lt|gt|quot|apos|#\d{1,7}|#x[0-9a-fA-F]{1,6});/g,(_,k)=>{
 const named={amp:'&',lt:'<',gt:'>',quot:'"',apos:"'"};
 if(k in named)return named[k];
 const n=k[1]==='x'?parseInt(k.slice(2),16):Number(k.slice(1));
 return n>0&&n<=0x10ffff&&!(n>=0xd800&&n<=0xdfff)?String.fromCodePoint(n):'';
});
const attrs=s=>Object.fromEntries([...s.matchAll(/([a-z_A-Z][\w:-]*)\s*=\s*("([^"]*)"|'([^']*)')/g)].map(m=>[m[1],unescapeXML(m[3]??m[4])]));
const identity=s=>/^-?\d{1,16}$/.test(s??'');
const point=(lon,lat)=>Number.isFinite(lon)&&Number.isFinite(lat)&&Math.abs(lon)<=180&&Math.abs(lat)<=85.052;
export function decodeRoadXML(xml){
 if(typeof xml!=='string'||xml.length>7*1024*1024||/<!DOCTYPE|<!ENTITY/i.test(xml)||!/<osm(?:\s|>)/i.test(xml))throw Error('not bounded OSM XML');
 const nodes=new Map(),features=[],raw=[];
 for(const m of xml.matchAll(/<(node|way|relation)\b([^<>]*?)(?:\/>|>([\s\S]*?)<\/\1>)/g)){
  const [_,type,s,body='']=m,a=attrs(s);if(!identity(a.id))continue;
  const properties=Object.create(null);
  for(const v of body.matchAll(/<tag\b([^<>]*?)\/>/g)){const p=attrs(v[1]);if(typeof p.k==='string'&&p.k.length<100&&typeof p.v==='string'&&p.v.length<500)properties[p.k]=p.v;}
  if(type==='node'){
   const lon=Number(a.lon),lat=Number(a.lat);if(!point(lon,lat))continue;
   nodes.set(a.id,[lon,lat]);
   if(Object.keys(properties).length&&Number(a.id)>0)features.push({id:'node/'+a.id,properties,geometry:{type:'Point',coordinates:[lon,lat]}});
  }else if(type==='way'){
   const items=[];for(const v of body.matchAll(/<nd\b([^<>]*?)\/>/g)){const p=attrs(v[1]);items.push(p);}
   raw.push({id:a.id,items,properties});
  }else if(properties.type==='restriction'){
   const members=[];for(const v of body.matchAll(/<member\b([^<>]*?)\/>/g)){const p=attrs(v[1]);if(identity(p.ref))members.push(p);}
   if(members.length)features.push({id:'relation/'+a.id,properties,members,geometry:null});
  }
 }
 for(const {id,items,properties} of raw){
  if(!items.length||items.length>8000||!Object.keys(properties).length)continue;
  const q=items.map(n=>nodes.get(n.ref)??(point(Number(n.lon),Number(n.lat))?[Number(n.lon),Number(n.lat)]:null));
  if(q.some(x=>x===null))continue;
  const center=items[0].ref&&items[0].ref===items.at(-1).ref;
  const area=q.length>=4&&center&&(properties.area==='yes'||properties.access==='private'||properties.landuse==='grass'||['shrubbery','scrub','grassland'].includes(properties.natural)||properties.waterway==='riverbank'||['rest_area','services'].includes(properties.highway)||['parking','parking_space'].includes(properties.amenity)||['wood','water'].includes(properties.natural)||['forest','farmland','paddy','greenhouse_horticulture'].includes(properties.landuse)||(properties.building&&properties.building!=='no')||(properties.power==='generator'&&properties['generator:source']==='solar')||(properties.power==='plant'&&properties['plant:source']==='solar'));
  features.push({id:'way/'+id,properties,nodeIds:items.map(p=>identity(p.ref)?p.ref:null),geometry:{type:area?'Polygon':'LineString',coordinates:area?[q]:q}});
 }
 if(features.length>14000)throw Error('road XML feature budget');
 return {type:'FeatureCollection',features};
}


