// Overture motor-vehicle rules, conservative handling of unknown scopes.
const heading=h=>h==='forward'||h==='backward';
const plain=o=>o&&typeof o==='object'&&!Array.isArray(o);
function applies(rule,h,lo,hi){
 if(!plain(rule))return null;
 if(rule.between!=null){const r=rule.between;if(!Array.isArray(r)||r.length!==2||!r.every(Number.isFinite)||r[0]<0||r[1]>1||r[0]>=r[1])return null;if(r[1]<=lo||r[0]>=hi)return false;}
 const w=rule.when??{};if(!plain(w))return null;
 if(w.heading!=null){if(!heading(w.heading))return null;if(w.heading!==h)return false;}
 // Unrecognized modes/conditional scopes must not be treated as a permission.
 if(w.mode!=null){if(!Array.isArray(w.mode)||!w.mode.length||w.mode.some(x=>typeof x!=='string'))return null;if(!w.mode.some(x=>['motor_vehicle','motorcar','vehicle'].includes(x)))return null;}
 if(Object.entries(w).some(([k,v])=>!['heading','mode'].includes(k)&&v!=null))return null;
 return true;
}
const list=x=>x==null?[]:Array.isArray(x)?x:null;
export function edgeRules(p,h,lo,hi,paceCap=20){
 let allowed=true,turns=[],speedKph=Math.max(0,Math.min(58,paceCap)),unresolved=false;
 // Overture normalizes one-way to access_restrictions. Also accept explicit
 // OSM-style importer tags; never treat an unknown/reversible value as two-way.
 const one=p.oneway??p.tags?.oneway;
 if(one!=null){
  const v=String(one).toLowerCase();
  if(['yes','1','true','-1','reverse'].includes(v)){
   const dir=v==='-1'||v==='reverse'?'backward':'forward';
   if(h!==dir)allowed=false;
  }else if(!['no','0','false'].includes(v))unresolved=true;
 }
 for(const k of ['road_flags','level_rules']){let v=list(p[k]);if(!v||v.length)unresolved=true;}
 const access=list(p.access_restrictions),prohibited=list(p.prohibited_transitions),speed=list(p.speed_limits);
 if(!access||!prohibited||!speed)unresolved=true;
 for(const r of access??[]){const a=applies(r,h,lo,hi);if(a===false)continue;if(a===null||!['allowed','denied'].includes(r.access_type)){unresolved=true;continue;}if(r.access_type==='denied')allowed=false;}
 for(const r of prohibited??[]){const a=applies(r,h,lo,hi);if(a===false)continue;const s=r?.sequence;if(a===null||!Array.isArray(s)||s.length!==1||!heading(r.final_heading)||typeof s[0]?.connector_id!=='string'||typeof s[0]?.segment_id!=='string'){unresolved=true;continue;}turns.push({connector:s[0].connector_id,segment:s[0].segment_id,heading:r.final_heading});}
 for(const r of speed??[]){const a=applies(r,h,lo,hi);if(a===false)continue;const v=r?.max_speed;const n=v?.value,u=v?.unit;if(a===null||r.min_speed!=null||r.is_max_speed_variable===true||!Number.isFinite(n)||n<=0||!['km/h','mph'].includes(u)){unresolved=true;continue;}speedKph=Math.min(speedKph,n*(u==='mph'?1.609344:1));}
 return {allowed:allowed&&!unresolved,denied:!allowed,unresolved,turns,speedKph};
}
export function canTransition(a,b){return !!a&&!!b&&a.to===b.from&&a.from!==b.to&&!(a.turns??[]).some(t=>t.connector===a.to&&t.segment===b.segment&&t.heading===b.heading);}
