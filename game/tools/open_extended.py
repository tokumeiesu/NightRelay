"""Additional regional sources that need neither a user key nor a service account."""
from __future__ import annotations
import hashlib,json,math,re,time
from urllib.parse import urljoin,urlparse
from urllib.request import Request
from rasterio.warp import transform_bounds
from open_import import iter_vectors
from open_cache import exclusive,known

def aw3d30(tile,net):
    # JAXA Earth publishes COG/STAC separately from the sign-in download portal.
    index=net.json('https://data.earth.jaxa.jp/stac/cog/v1/catalog.json')
    variants=[]
    for item in index.get('links',[]):
        url=item['href']
        m=re.search(r'JAXA\.EORC_ALOS\.PRISM_AW3D30\.v(\d+)\.(\d+)_global/collection.json$',url)
        if m:variants.append((int(m[1]),int(m[2]),url))
    def child(url):
        return [urljoin(url,a['href']) for a in net.json(url)['links'] if a.get('rel')=='child']
    def component(v,pos,neg,digits):
        return (neg if v<0 else pos)+str(abs(v)).zfill(digits)+'.00'
    for _,_,url in sorted(variants,reverse=True):
        if tile.expired():return
        for date in sorted(child(url),reverse=True)[:1]:
            scales=child(date)
            if not scales:continue
            level=max(scales,key=lambda v:int(v.split('/')[-2]) if v.split('/')[-2].isdigit() else -1)
            bands=set(child(level))
            count=0
            for x in range(math.floor(tile.west),math.ceil(tile.east)):
                a,b=[component(v,'E','W',3) for v in (x,x+1)]
                band=urljoin(level,a+'-'+b+'/catalog.json')
                if band not in bands:continue
                items={urljoin(band,q['href']) for q in net.json(band)['links'] if q.get('rel')=='item'}
                for y in range(math.floor(tile.south),math.ceil(tile.north)):
                    c,d=[component(v,'N','S',2) for v in (y,y+1)]
                    page=urljoin(band,c+'-'+d+'.json')
                    if page not in items:continue
                    row=net.json(page)
                    if not tile.intersects(row.get('bbox')):continue
                    asset=row.get('assets',{}).get('DSM',{})
                    if not asset.get('href'):continue
                    res=urljoin(page,asset['href'])
                    net.take(res,dict(role='terrain',datum='EGM96',resolution=30),96<<20)
                    count+=1
            if count:return

def brandenburg(tile,net):
    if not tile.intersects([11.2,51.3,14.8,53.6]):return
    root='https://data.geobasis-bb.de/geobasis/daten/3d_gebaeude/'
    w,s,e,n=transform_bounds(4326,25833,*tile.bounds,densify_pts=9)
    grid=[(x,y) for x in range(math.floor(w/1000),math.ceil(e/1000)) for y in range(math.floor(s/1000),math.ceil(n/1000))]
    grid.sort(key=lambda xy:math.hypot(xy[0]+.5-(w+e)/2000,xy[1]+.5-(s+n)/2000))
    for x,y in grid:
        if tile.expired():return
        key=tile.checkpoint('brandenburg',x,y)
        if tile.progress.get(key):continue
        for lod in (2,1):
            tile.detail=lod
            try:
                url=f'{root}lod{lod}_gml/lod{lod}_33{x:03}-{y:04}.zip'
                net.take(url,dict(role='buildings',lod=lod,crs='EPSG:25833'),96<<20)
                if not tile.expired():tile.progress[key]=True
                break
            except FileNotFoundError:continue
            except Exception as exc:tile.note(exc);break

def singapore(tile,net):
    # Government open dataset. Cache by stable dataset ID. The expiring
    # public download link is never persisted or added to a catalogue.
    code='d_69ebf39de1ff03c805794a5dcc2c88c1'
    poll='https://api-open.data.gov.sg/v1/public/api/datasets/'+code+'/poll-download'
    token=hashlib.sha256(poll.encode()).hexdigest()
    file=net.files/tile.source/(token+'.geojson')
    limit=96<<20
    usable,fresh=known(file,limit,False)
    if not fresh and not tile.offline and net.remaining>0:
        file.parent.mkdir(parents=True,exist_ok=True)
        with exclusive(file):
            if not known(file,limit,False)[0]:
                net.hits+=1
                with net.opener.open(Request(poll),timeout=6.) as response:
                    url=json.loads(response.read(16384))['data']['url']
                u=urlparse(url)
                if (u.scheme!='https' or u.netloc!='s3.ap-southeast-1.amazonaws.com' or
                    u.path!='/blobs.data.gov.sg/'+code+'.geojson' or u.fragment or len(url)>4096):
                    raise ValueError('invalid public dataset location')
                net._transfer(url,file,limit,False,token)
    if not file.exists():return
    tile.catalog.append([tile.source,poll,1,'buildings'])
    tile.detail=1;tile.epoch=2014
    net.consume(file,lambda:iter_vectors(tile,file,dict(role='buildings',crs='EPSG:4326')))
