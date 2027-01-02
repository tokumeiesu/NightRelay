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
        for code_key in ('wardCode','ward_code','cityCode','city_code'):
            ident=str(row.get(code_key) or '').zfill(5)
            if ident.isdigit() and len(ident)==5 and ident!='00000':ids.add(ident)
        files=row.get('files') or {};epoch=int(numeric(row.get('year'),0))
        for k,parts in files.items():
            if k not in ROLES or not isinstance(parts,list):continue
            for rec in parts:
                if not isinstance(rec,dict):continue
                url=rec.get('url') or ''
                code=str(rec.get('code',''))
                distance=min((d for c,d in codes.items() if code.startswith(c) or c.startswith(code)),default=.1)
                lv=min(4,max([int(lod_number(rec.get('maxLod') or rec.get('maxLOD') or rec.get('lod')))]+[i for i in range(1,5) if numeric(rec.get('lod'+str(i)),0)>0]))
                local_lods[k]=max(lv,local_lods.get(k,0))
                size=int(numeric(rec.get('fileSize'),0))
                if not url.startswith('https://') or size>min(net.ceiling,384<<20):continue
                jobs.append((k,lv,epoch,distance,size,url,'gml',False))
    def yes(value):
        return value is True or str(value).strip().lower() in ('1','true','yes','あり')
    def index():
        cat=net.json(BASE+'plateau-datasets',limit=50<<20)
        dataset=cat.get('datasets',[]) if isinstance(cat,dict) else cat
        for row in dataset:
            if not isinstance(row,dict):continue
            k=str(row.get('type_en') or '').lower().strip()
            if k not in ROLES:continue
            city=str(row.get('city_code') or '').zfill(5);ward=str(row.get('ward_code') or '').zfill(5)
            if city not in ids and ward not in ids:continue
            typ=re.sub(r'[\s_-]+','',str(row.get('format') or '').lower())
            main=row.get('composite_url')
            raw=row.get('url')
            # A catalogue maximum is not evidence of the LOD of another file.
            # Exact-LOD URLs can provide the missing metadata for older rows.
            lv=int(lod_number(row.get('lod')))
            if not lv:
                matched=re.search(r'(?:^|[-_/])lod([0-4])(?:\D|$)',str(main or raw or ''),re.I)
                lv=int(matched[1]) if matched else 0
            epoch=int(numeric(row.get('year'),0))
            indoor=yes(row.get('interior')) or '-interior-' in str(main)
            if indoor:
                if k!='bldg':continue
                k='indoors'
            for link in dict.fromkeys(q for q in (main,raw) if isinstance(q,str) and q.startswith('https://')):
                path=urlparse(link).path.lower()
                if typ=='3dtiles' and path.endswith('.json'):
                    jobs.append((k,lv,epoch,0. if link==main else .02,0,link,'tiles',yes(row.get('texture'))))
                elif typ=='mvt' and k not in ('indoors','dem') and ('{z}' in link or path.endswith('.json')):
                    jobs.append((k,lv,epoch,0. if link==main else .02,0,link,'mvt',False))
    if ids:attempt(tile,index)
    # Exact LOD discovery runs even if the public mesh index returned only
    # LOD1. A mixed maxlod response must never be labelled LOD4 as a whole.
    # A prefecture index is small; the external tileset BV selects the ward.
    prefectures=sorted({code[:2] for code in ids if 1<=int(code[:2])<=47}) or ['all']
    for k in ROLES:
        have={row[1] for row in jobs if row[0]==k and row[6]=='tiles'}
        known=any(row[0]==k for row in jobs)
        if k!='bldg' and ids and not known and k not in local_lods and k not in ('tran','dem','rwy','brid','tun'):continue
        top=4 if k=='bldg' else min(4,max([local_lods.get(k,0),*have]) or (2 if k in ('tran','dem','rwy','brid','tun') else 1))
        for lv in range(top,0,-1):
            for area in prefectures:
                url=f'{BASE}3dtiles/{area}-{k}-lod{lv}-latest/tileset.json'
                jobs.append((k,lv,0,.3,0,url,'tiles',False))
    # Indoor CityGML 3.0 uses a separate composite. Older LOD4 GML may
    # also contain rooms and is retained alongside the exterior.
    for area in prefectures:
        for lv in (4,3):
            jobs.append(('indoors',lv,0,.3,0,f'{BASE}3dtiles/{area}-bldg-lod{lv}-interior-latest/tileset.json','tiles',False))
    def priority(item):
        k,lv,year,d,size,url,fmt,texture=item
        fallback=int(d==.3 and fmt=='tiles')
        # For buildings try genuine LOD4 before lower local levels.
        # For every other role prefer municipal coverage and fill gaps later.
        band=(-lv,fallback) if k in ('bldg','indoors') else (fallback,-lv)
        return (*band,-year,{'tiles':0,'gml':1,'mvt':2}[fmt],-int(texture),d,size,url)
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
        if tile.progress.get(token):continue
        # A cached archive remains useful after the network allowance was
        # spent. The fetcher enforces the byte cap on actual transfers only.
        issues=len(tile.report)
        incomplete=tile.incomplete;tile.incomplete=False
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
            elif not tile.incomplete and all(msg[1] in ('FileNotFoundError','OversizedArchiveError') for msg in tile.report[issues:]):
                tile.progress[token]=True
        finally:
            tile.incomplete=tile.incomplete or incomplete
            tile.deadline=end
