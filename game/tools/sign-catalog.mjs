const exact = new Map(Object.entries({
  'GB:616':'no-entry','GB:601.1':'stop','GB:602':'yield','JP:330-A':'stop-jp','JP:330-B':'stop-jp-b','JP:329-A':'slow-jp-a','JP:329-B':'slow-jp-b','JP:406-2':'stop-line-sign-jp','JP:303':'no-entry',
  'NO_ENTRY':'no-entry','US:R5-1':'no-entry','DE:267':'no-entry','DE:206':'stop',
  'DE:205':'yield','YIELD':'yield','GIVE_WAY':'yield','US:R1-2':'yield','US:R1-1':'stop-us','STOP':'stop',
}));
const regulatory=new Map([['JP:323','km/h'],['GB:670','mph'],['DE:274','km/h'],['US:R2-1','mph']]);
export function normalizeSign(tags){
 const raw=String(tags.traffic_sign??'').trim().normalize('NFKC').replace(/[\u2212\u2010\u2011]/g,'-').toUpperCase().replace(/^JP:406の2$/,'JP:406-2');
 const ps=raw.match(/^([A-Z]{2}:[0-9A-Z.-]+)(?:\[([1-9]\d{0,2})(?:[ ]*(MPH|KM\/H))?\])?$/);
 const code=ps?.[1]??raw;
 if(exact.has(code)&&!ps?.[2])return {type:exact.get(code),code};
 if(code!=='MAXSPEED'&&!regulatory.has(code))return {type:'generic'};
 const limit=String(tags.maxspeed??'').trim().toLowerCase().match(/^([1-9]\d{0,2})(?: +(mph|km\/h))?$/);
 if((ps?.[2]&&limit?.[1]&&ps[2]!==limit[1]) || (ps?.[3]&&limit?.[2]&&ps[3].toLowerCase()!==limit[2]))return {type:'generic'};
 const speed=Number(ps?.[2]??limit?.[1]),unit=ps?.[3]?.toLowerCase()??limit?.[2]??regulatory.get(code)??'km/h';
 if(!Number.isInteger(speed)||speed<5||speed>160||regulatory.has(code)&&regulatory.get(code)!==unit)return {type:'generic'};
 return {type:code==='US:R2-1'?'speed-us':'speed-round',speed,unit,code};
}
