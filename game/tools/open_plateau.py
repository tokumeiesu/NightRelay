"""Municipal and feature-specific PLATEAU selection using the public catalog.
Source formats are alternative representations of each object. The finest
available representation is decided after decoding, per footprint / segment.
"""
from __future__ import annotations
import math,re,time
from urllib.parse import urlparse,urlencode
from open_tile import lod_number,numeric
from open_models import tileset
BASE='https://api.plateauview.mlit.go.jp/datacatalog/'
ROLES={'bldg':'buildings','brid':'bridges','tran':'roads','rwy':'rail','frn':'furniture',
       'dem':'terrain','tun':'tunnels','veg':'vegetation','wtr':'water','luse':'land','cons':'furniture'}

def meshes(tile):
    # Third mesh is 30 seconds of latitude and 45 seconds of longitude.
    # A non-strict query also finds the second-mesh DEM/linework.
    out={}
    lon,lat=tile.to_geo(*tile.focus)
    for v in range(math.floor(tile.south*120),math.ceil(tile.north*120)):
        for u in range(math.floor((tile.west-100)*80),math.ceil((tile.east-100)*80)):
            code=f'{v//80:02}{u//80:02}{v//10%8}{u//10%8}{v%10}{u%10}'
            out[code]=math.hypot((v+.5)/120-lat,(u+.5)/80+100-lon)
    return dict(sorted(out.items(),key=lambda p:p[1]))

def cities(root):
    if isinstance(root,list):
        for row in root:yield from cities(row)
    elif isinstance(root,dict):
        if 'files' in root:yield root
        else:
            for key,val in root.items():
                if isinstance(val,(dict,list)):yield from cities(val)

def acquire(tile,net,attempt):
    codes=meshes(tile)
    query=BASE+'citygml/m:'+','.join(codes)+'?types='+','.join(ROLES)
    local=attempt(tile,lambda:net.json(query,limit=10<<20))
    ids=set();jobs=[];local_lods={};scheduled=set()
    for row in cities(local):
        ident=str(row.get('cityCode','')).zfill(5)
        if ident.isdigit() and len(ident)==5 and ident!='00000':ids.add(ident)
        files=row.get('files') or {};epoch=int(numeric(row.get('year'),0))
        for k,parts in files.items():
            if k not in ROLES or not isinstance(parts,list):continue
            for rec in parts:
                if not isinstance(rec,dict):continue
                url=rec.get('url') or ''
                code=str(rec.get('code',''))
                distance=min((d for c,d in codes.items() if code.startswith(c) or c.startswith(code)),default=.1)
                lv=max([int(numeric(rec.get('maxLod'),0))]+[i for i in range(1,5) if numeric(rec.get('lod'+str(i)),0)>0])
                local_lods[k]=max(lv,local_lods.get(k,0))
                size=int(numeric(rec.get('fileSize'),0))
                if not url.startswith('https://') or size>min(net.ceiling,384<<20):continue
                jobs.append((k,lv,epoch,distance,size,url,'gml',False))
    def index():
        cat=net.json(BASE+'plateau-datasets',limit=50<<20)
        for row in cat.get('datasets',[]):
            if not isinstance(row,dict):continue
            k=row.get('type_en','')
            if k not in ROLES:continue
            city=str(row.get('city_code') or '').zfill(5);ward=str(row.get('ward_code') or '').zfill(5)
            if city not in ids and ward not in ids:continue
            typ=str(row.get('format','')).lower()
            url=row.get('url') or row.get('composite_url') or ''
            if not url.startswith('https://'):continue
            lv=int(lod_number(row.get('lod'))) or local_lods.get(k,1)
            epoch=int(numeric(row.get('year'),0))
            # Indoor city tiles are a separate channel. They must not
            # suppress the outside walls when the two overlap.
            if row.get('interior') is True:k='indoors'
            if typ=='3d tiles':jobs.append((k,lv,epoch,0.,0,url,'tiles',bool(row.get('texture'))))
            elif typ=='mvt' and k not in ('indoors','bldg','dem') and '{z}' in url:
                jobs.append((k,lv,epoch,0.,0,url,'mvt',False))
    if ids:attempt(tile,index)
    for k in ROLES:
        have={row[1] for row in jobs if row[0]==k and row[6]=='tiles'}
        if ids and not any(row[0]==k for row in jobs) and k not in local_lods:continue
        top_local=max(have) if have else 0
        for lv in range(min(4,max([local_lods.get(k,0),*have]) or (4 if k=='bldg' else 3)),0,-1):
            if lv in have:continue
            if k=='bldg' and top_local>=lv:continue
            if ids and k!='bldg' and (have or any(row[0]==k for row in jobs)):continue
            url=f'{BASE}3dtiles/all-{k}-lod{lv}-latest/tileset.json'
            jobs.append((k,lv,0,.3,0,url,'tiles',False))
    # First usable row of each channel gets time before filling its holes.
    # Always try municipal/local entries before nationwide all-*-latest fallbacks.
    def priority(item):
        k,lv,year,d,size,url,fmt,texture=item
        is_fallback=int('/all-' in url and '-latest/' in url)
        return (is_fallback,-lv,-year,{'tiles':0,'gml':1,'mvt':2}[fmt],-int(texture),d,size,url)
    queue={}
    for item in sorted(jobs,key=priority):
        if item[5] in scheduled:continue
        scheduled.add(item[5]);queue.setdefault(item[0],[]).append(item)
    pending=[]
    for i in range(max((len(v) for v in queue.values()),default=0)):
        for k in ('bldg','brid','tran','rwy','dem','tun','veg','luse','frn','cons','wtr','indoors'):
            rows=queue.get(k,[])
            if len(rows)>i:pending.append(rows[i])
    end=tile.deadline
    for i,(k,lv,epoch,distance,size,url,fmt,texture) in enumerate(pending):
        if tile.expired():break
        role='interiors' if k=='indoors' else ROLES[k]
        tile.epoch=epoch;tile.detail=lv
        token=tile.checkpoint('municipality',url,epoch,lv,role)
        if fmt!='tiles' and tile.progress.get(token):continue
        # A cached archive remains useful after the network allowance was
        # spent. The fetcher enforces the byte cap on actual transfers only.
        issues=len(tile.report)
        start=time.monotonic()
        left=end-start
        tile.deadline=end if left<3. or i+1==len(pending) else min(end,start+max(4.0 if k=='bldg' else 2.7,left*(.50 if k=='bldg' else .24)))
        tile.catalog.append(['plateau',url[:1024],lv,role,epoch])
        try:
            if fmt=='tiles':
                attempt(tile,lambda:tileset(tile,url,net,role,lv,48 if net.ceiling>160<<20 else 18 if k=='bldg' else 6))
            elif fmt=='gml':
                opts=dict(role=role,lod=lv,year=epoch)
                attempt(tile,lambda:net.take(url,opts,min(net.ceiling,384<<20),'.gml'))
            else:
                from open_mvt import acquire as vector
                attempt(tile,lambda:vector(tile,net,url,role))
            if tile.expired():tile.incomplete=True
            elif fmt!='tiles' and len(tile.report)==issues:tile.progress[token]=True
        finally:tile.deadline=end
