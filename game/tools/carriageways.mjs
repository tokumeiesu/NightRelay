// Cross-sections use metres. A mapped width takes precedence when plausible;
// an unclassified alley is not a collapsed motorway and must stay narrow.
const classes=new Map(Object.entries({
 motorway:[7.1,3.45],trunk:[6.5,3.30],primary:[5.8,3.12],secondary:[5.6,3.05],
 tertiary:[5.1,2.89],residential:[4.1,2.65],minor:[4.1,2.65],
 unclassified:[4.1,2.65],living_street:[3.4,2.65],service:[3.2,2.6]
}));
export function measuredWidth(value){
 if(typeof value==='number')return Number.isFinite(value)?value:NaN;
 if(typeof value!=='string'||value.length>30)return NaN;
 const s=value.trim().toLowerCase().replace(',','.');
 const metric=/^(\d{1,2}(?:\.\d+)?)\s*(?:m|metres?|meters?)?$/.exec(s);
 if(metric)return Number(metric[1]);
 const imperial=/^(\d{1,3}(?:\.\d+)?)\s*(?:'|ft|feet)(?:\s*(\d{1,2})\s*(?:"|in))?$/.exec(s);
 if(imperial&&Number(imperial[2]??0)<12)return Math.round((Number(imperial[1])*12+Number(imperial[2]??0))*25.4)/1000;
 return NaN;
}
export function mappedCarriagewayWidth(tags={}){
 const w=measuredWidth(tags['width:carriageway']);
 return w>=2.2&&w<=30?w:measuredWidth(tags.width);
}
const metres=measuredWidth;
const lanes=v=>(typeof v==='number'||typeof v==='string')&&Number.isInteger(+v)&&+v>=1&&+v<=9?+v:0;
// One turn field is one existing lane, never one extra lane per manoeuvre.
// Empty fields are unmarked slots; conditional release cannot widen geometry.
function turnSlots(value){
 if(typeof value!=='string'||value.length>180)return 0;
 const parts=value.toLowerCase().split('|').map(v=>v.trim());
 const known=/^(left|slight_left|sharp_left|through|right|slight_right|sharp_right|reverse|merge_to_left|merge_to_right|none)$/;
 if(!lanes(parts.length)||!parts.some(Boolean)||!parts.every(p=>!p||p.split(';').every(v=>known.test(v.trim()))))return 0;
 return parts.length;
}
export function directionalLaneEvidence(tags={},oneway=tags?.oneway){
 const total=lanes(tags.lanes);
 const forward=Math.max(lanes(tags['lanes:forward']),turnSlots(tags['turn:lanes:forward']));
 const backward=Math.max(lanes(tags['lanes:backward']),turnSlots(tags['turn:lanes:backward']));
 const one=['yes','1','-1','true'].includes(String(oneway))||
     (oneway==null&&['roundabout','circular'].includes(tags.junction));
 if(one){
  const directed=String(oneway)==='-1'?backward:forward;
  return {count:Math.max(total,directed,turnSlots(tags['turn:lanes'])),forward:0,backward:0,centre:0};
 }
 const centre=Math.max(lanes(tags['lanes:both_ways']),turnSlots(tags['turn:lanes:both_ways']));
 // A partial directional observation is not a count of the entire way.
 const observed=forward&&backward?lanes(forward+backward+centre):0;
 return {count:Math.max(total,observed),forward,backward,centre};
}
export function laneCount(tags,oneway=tags?.oneway){
 return tags?directionalLaneEvidence(tags,oneway).count:0;
}
// In source-way order, left then right. -1 means explicitly absent, -2
// means mapped present (unknown width), 0 means no observation on this side.
export function shoulderProfile(tags){
 if(!tags||typeof tags!=='object')return;
 const both=String(tags.shoulder??'').toLowerCase();
 const profile=['left','right'].map(side=>{
  const spec=String(tags['shoulder:'+side]??tags['shoulder:both']??'').toLowerCase();
  if(['no','none','separate'].includes(spec))return -1;
  const width=metres(tags['shoulder:'+side+':width']??tags['shoulder:width:'+side]??tags['shoulder:both:width']??tags['shoulder:width']);
  const present=['yes','paved','unpaved','hard','designated'].includes(spec);
  if(!present&&!spec&&(both==='no'||both==='none'||both===(side==='left'?'right':'left'))&&
     tags['shoulder:'+side+':width']==null&&tags['shoulder:width:'+side]==null)return -1;
  if(width>=.1&&width<=5.)return Math.round(width*100)/100;
  return present||['yes','both',side].includes(both)?-2:0;
 });
 return profile.some(Boolean)?profile:undefined;
}
// Widths in metres in source order. -1 is a positive exclusion, -2 a
// mapped sidewalk with an unknown width. "separate" can still need infill
// when the associated footway was clipped at the edge of a map tile.
export function footwayProfile(tags){
 if(!tags||typeof tags!=='object')return;
 const both=String(tags.sidewalk??'').toLowerCase();
 const values=['left','right'].map(side=>{
  const use=String(tags['sidewalk:'+side]??tags['sidewalk:both']??'').toLowerCase();
  if(tags.foot==='no'||['no','none'].includes(use))return -1;
  const width=metres(tags['sidewalk:'+side+':width']??tags['sidewalk:both:width']??tags['sidewalk:width']);
  if(width>=.8&&width<=8)return Math.round(width*100)/100;
  if(['yes','designated','separate'].includes(use))return -2;
  if(['no','none',side==='left'?'right':'left'].includes(both))return -1;
  return ['yes','both','separate',side].includes(both)?-2:0;
 });
 return values.some(Boolean)?values:undefined;
}
export function carriagewayAttributes(props,mid){
 const scope=r=>!r.between||(Array.isArray(r.between)&&r.between[0]<=mid&&r.between[1]>=mid);
 const matching=list=>Array.isArray(list)?list.find(r=>r&&typeof r==='object'&&scope(r)):null;
 const w=matching(props.width_rules),count=matching(props.lane_rules);
 const width=metres(w?.value??w?.width??mappedCarriagewayWidth({...props.tags,...props}));
 const direction=props.oneway??props.tags?.oneway;
 const n=lanes(count?.lanes??count?.value)||laneCount({...props.tags,...props},direction);
 const shoulders=shoulderProfile(props.tags)??shoulderProfile(props);
 const walks=footwayProfile(props.tags)??footwayProfile(props);
 const oneWay=['yes','1','-1','true'].includes(String(direction))||
     (direction==null&&['roundabout','circular'].includes(props.junction??props.tags?.junction));
 return {...(width>=2.2&&width<=30?{mappedWidth:width}:{}),...(n?{mappedLanes:n}:{}),...(oneWay?{oneway:true}:{}),...(shoulders?{shoulders}:{}),...(walks?{walks}:{})};
}
export function sectionWidth(r){
 const kind=String(r.class??'').replace(/_link$/,'');
 const profile=classes.get(kind);
 if(!profile||r.structure==='footbridge'||r.tunnel||r.tunnelGroup)return r.width;
 const count=lanes(r.deckLanes)||lanes(r.mappedLanes)||lanes(r.lanes);
 const fast=kind==='motorway'||kind==='trunk';
 if(r.widthEvidence==='survey'&&Number.isFinite(r.width)&&r.width>=1&&r.width<=30)return r.width;
 const explicit=metres(r.mappedWidth);
 const minLane=fast?2.75:2.35;
 if(explicit>=2.2&&explicit<=30&&(!count||explicit>=count*minLane)&&(!fast||explicit>=3.1))return explicit;
 const narrow=r.ramp||r.oneway||count===1||kind!==r.class;
 const fallback=narrow?(fast?4.35:3.45):profile[0];
 const floor=count?Math.min(30,count*profile[1]+(fast?1.24:r.class==='service'?.25:.62)):fallback;
 const valid=Number.isFinite(r.width)&&r.width>=1&&r.width<=30;
 if(count&&r.widthEvidence!=='survey')return Math.round(Math.min(30,Math.max(floor,valid&&r.widthEvidence==='mapped'?r.width:0))*100)/100;
 return valid&&r.width>=floor?r.width:floor;
}
export function normalizeWidth(row){
 const cls=String(row.class??'').replace(/_link$/,'');
 if(cls!==row.class&&classes.has(cls))row={...row,class:cls,ramp:true};
 const width=sectionWidth(row);
 if(width===row.width)return row;
 return {...row,width,widthEvidence:width===row.mappedWidth?'mapped':'estimated-from-class-and-lanes'};
}
