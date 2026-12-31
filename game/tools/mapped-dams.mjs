// OSM waterway structures. Never turn an entire reservoir perimeter into a wall.
// Preserve both banks, the grade of a crest road and each island in the wet area.
const valid=p=>Array.isArray(p)&&Number.isFinite(p[0])&&Math.abs(p[0])<=180&&Number.isFinite(p[1])&&Math.abs(p[1])<85.052;
function metres(s,lo,hi){
 const m=String(s??'').trim().match(/^(-?\d+(?:[.,]\d+)?)\s*(m|ft|')?$/i);
 if(!m)return null;
 const x=+m[1].replace(',','.')*(m[2]&&m[2].toLowerCase()!=='m' ? .3048 : 1);
 return x>=lo&&x<=hi?x:null;
}
function longAxis(ring,sx,sy){
 const [x,y]=ring[0],xy=ring.slice(0,-1).map(p=>[(p[0]-x)*sx,(p[1]-y)*sy]);
 if(xy.length<3)return;
 const mean=k=>xy.reduce((s,p)=>s+p[k],0)/xy.length;
 const cx=mean(0),cy=mean(1);
 let xx=0,yy=0,xySum=0;
 for(const [a,b] of xy){xx+=(a-cx)**2;yy+=(b-cy)**2;xySum+=(a-cx)*(b-cy);}
 const angle=.5*Math.atan2(2*xySum,xx-yy),c=Math.cos(angle),s=Math.sin(angle);
 const pts=xy.map(([a,b])=>[a*c+b*s,b*c-a*s]);
 const u=pts.map(p=>p[0]),lo=Math.min(...u),hi=Math.max(...u);
 if(hi-lo<3)return;
 const axis=[],widths=[],n=Math.max(2,Math.min(180,Math.ceil((hi-lo)/12)));
 for(let k=0;k<=n;k++){
  const a=lo+(hi-lo)*k/n,h=Math.min(hi-.01,Math.max(lo+.01,a)),v=[];
  for(let i=0,j=pts.length-1;i<pts.length;j=i++){
   const [a0,b0]=pts[j],[a1,b1]=pts[i];if((a0>h)!==(a1>h))v.push(b0+(b1-b0)*(h-a0)/(a1-a0));
  }
  if(v.length<2)continue;
  v.sort((l,r)=>l-r);
  let w=0,b=0;for(let i=1;i<v.length;i+=2)if(v[i]-v[i-1]>w){w=v[i]-v[i-1];b=(v[i]+v[i-1])*.5;}
  if(w<=0)continue;
  widths.push(w);axis.push([x+(a*c-b*s)/sx,y+(a*s+b*c)/sy]);
 }
 widths.sort((l,r)=>l-r);return {axis,width:widths[widths.length>>1]};
}
export function mappedDams(doc,box,clip,round){
 const sx=111319.49*Math.cos((box[1]+box[3])*Math.PI/360),sy=111319.49;
 const seen=new Set(),barriers=[],pool=[],interior=box.map((v,i)=>v+(i<2?2e-8:-2e-8));
 let effort=0;
 for(const group of [doc.features,doc.streetContext,doc.landscapeFeatures]){
  if(!Array.isArray(group))continue;
  for(const f of group){
   const t=f?.properties,g=f?.geometry,q=g?.coordinates;
   if(!t||!Array.isArray(q)||!q.length||q[0]==null||t.disused==='yes'||t.abandoned==='yes'||t.construction||t.location==='underground')continue;
   const weir=t.waterway==='weir',dam=t.waterway==='dam'||t.man_made==='dam';
   const reservoir=t.water==='reservoir'||t.landuse==='reservoir';
   if(!dam&&!weir&&!reservoir)continue;
   const key=String(f.id??t.id??JSON.stringify(q[0]).slice(0,60)).replace(/[^a-zA-Z0-9.-]/g,'').slice(0,56);
   const id='hydro:'+key+':'+(dam?'dam':weir?'weir':'pool');if(seen.has(id))continue;seen.add(id);
   const polygons=g.type==='Polygon'?[q]:g.type==='MultiPolygon'?q:[];
   if(dam||weir){
    const paths=g.type==='LineString'?[q]:g.type==='MultiLineString'?q:polygons.map(a=>a?.[0]);
    let part=0;
    for(const path of paths){
     if(!Array.isArray(path)||path.length<2||path.length>12000||!path.every(valid))continue;
     const closed=path.length>=4&&path[0][0]===path.at(-1)[0]&&path[0][1]===path.at(-1)[1];
     const body=closed&&t.area!=='no'?longAxis(path,sx,sy):null;
     const axis=body?.axis??(closed?[]:path);
     const widthM=metres(t['width:crest']??t.width,.5,80)??(Math.min(body?.width||0,weir?6:12)||(weir?2.3:6));
     const heightM=metres(t.height??t['dam:height'],.25,340);
     const crestM=metres(t.ele,-425,8200);
     const finish=['earth_fill','embankment','earth','rockfill','earthfill'].includes(t['dam:type']??t.dam)?'earth':weir?'weir':'concrete';
     let shape=[];
     const send=()=>{if(shape.length>=2&&barriers.length<384)barriers.push({kind:'street-context',id:id+':'+part++,use:weir?'weir':'dam',shape,widthM,heightM,crestM,finish});shape=[];};
     for(let j=1;j<axis.length;j++){
      const span=clip(axis[j-1],axis[j],interior);
      if(!span){send();continue;}
      const [a,b]=span;
      if(shape.length>=30||shape.length&&(a[0]!==shape.at(-1)[0]||a[1]!==shape.at(-1)[1]))send();
      if(!shape.length)shape.push(a);shape.push(b);
     }
     send();
    }
    continue;
   }
   // Scan each basin including holes into narrow, bounded fragments for
   // the near-field river pass. Regional water tiles take precedence.
   for(const poly of polygons){
    if(pool.length>=600||!Array.isArray(poly)||!poly.length||poly.length>512)break;
    const size=poly.reduce((n,r)=>n+(r?.length||0),0);
    if(size>32000||!poly.every(r=>Array.isArray(r)&&r.length>=4&&r.every(valid)))continue;
    const steps=Math.max(1,Math.ceil((box[3]-box[1])*sy/14)),dy=(box[3]-box[1])/steps;
    const rows=Array.from({length:steps},()=>[]);
    for(const ring of poly)for(let j=1;j<ring.length&&effort<180000;j++){
     const [a,b]=ring[j-1],[c,d]=ring[j];if(b===d||Math.abs(c-a)>180)continue;
     const first=Math.max(0,Math.ceil((Math.min(b,d)-box[1])/dy-.5)),end=Math.min(steps,Math.ceil((Math.max(b,d)-box[1])/dy-.5));
     for(let i=first;i<end;i++){rows[i].push(a+(c-a)*(box[1]+(i+.5)*dy-b)/(d-b));effort++;}
    }
    if(effort>=180000)break;
    for(let i=0;i<steps&&pool.length<600;i++){
     const hits=rows[i].sort((a,b)=>a-b),y=box[1]+(i+.5)*dy;
     for(let j=1;j<hits.length&&pool.length<600;j+=2){
      const a=Math.max(hits[j-1],interior[0]),b=Math.min(hits[j],interior[2]);
      if((b-a)*sx<1)continue;
      pool.push({kind:'street-context',id:id+':'+pool.length,use:'reservoir',shape:[round([a,y]),round([b,y])],widthM:dy*sy,crestM:metres(t.ele,-425,8200)});
     }
    }
   }
  }
 }
 return barriers.concat(pool);
}
