"""Small MVT geometry reader for 2D PLATEAU fallback levels (no web viewer)."""
from __future__ import annotations
import struct,gzip,io,math,hashlib
from shapely import Point,LineString,Polygon
from shapely.validation import make_valid

def integer(buf,i):
    n=0
    for shift in range(0,70,7):
        b=buf[i];i+=1;n|=(b&127)<<shift
        if b<128:return n,i
    raise ValueError('oversized vector coordinate')
def zig(x):return (x>>1)^-(x&1)
def fields(blob):
    p=0
    while p<len(blob):
        k,p=integer(blob,p);kind=k&7
        if kind==0:item,p=integer(blob,p)
        else:
            if kind==2:n,p=integer(blob,p)
            elif kind in (1,5):n=8 if kind==1 else 4
            else:raise ValueError('invalid tile wire type')
            if p+n>len(blob):raise ValueError('short vector tile')
            item=blob[p:p+n];p+=n
        yield k>>3,item
def values(blob):
    p=0
    while p<len(blob):
        n,p=integer(blob,p);yield n
def value(blob):
    for k,v in fields(blob):
        if k==1:return v.decode('utf8','replace')[:256]
        if k in (2,3):return struct.unpack('<f' if k==2 else '<d',v)[0]
        if k in (4,5):return v
        if k==6:return zig(v)
        if k==7:return bool(v)
def paths(blob,point):
    parts=[];x=y=0;it=iter(values(blob));count=0
    for n in it:
        op,length=n&7,n>>3
        if op==7:continue
        count+=length
        if op not in (1,2) or count>170000:raise ValueError('excessive vector geometry')
        for _ in range(length):
            x+=zig(next(it));y+=zig(next(it))
            if op==1:parts.append([])
            parts[-1].append(point(x,y))
    return parts
def shapes(code,parts):
    if code==1:
        for p in parts:
            for xy in p:yield Point(xy)
    if code==2:
        for p in parts:
            if len(p)>1:yield LineString(p)
    if code==3:
        outer=None;holes=[]
        for p in parts:
            if len(p)<3:continue
            area=sum(a[0]*b[1]-b[0]*a[1] for a,b in zip(p,p[1:]+p[:1]))
            if area>0 or outer is None:
                if outer:yield make_valid(Polygon(outer,holes))
                outer=p;holes=[]
            else:holes.append(p)
        if outer:yield make_valid(Polygon(outer,holes))
def read(tile,blob,x,y,z,role):
    if blob[:2]==b'\x1f\x8b':
        with gzip.GzipFile(fileobj=io.BytesIO(blob)) as data:blob=data.read(16<<20)
    for item,layer in fields(blob):
        if item!=3:continue
        info=list(fields(layer));keys=[q.decode('utf8','replace') for i,q in info if i==3]
        vals=[value(q) for i,q in info if i==4]
        extent=next((q for i,q in info if i==5),4096)
        layer_id=next((q.decode('utf8','replace') for i,q in info if i==1),'')
        if not 0<extent<1<<24:continue
        scale=2.**(14-z)
        def point(u,v):return (((x+u/extent)*scale-tile.x-.5)*tile.size,((y+v/extent)*scale-tile.y-.5)*tile.size)
        for num,(i,item) in enumerate(info):
            if i!=2:continue
            if tile.expired():return
            feat=dict(fields(item))
            if 4 not in feat:continue
            tags=iter(values(feat.get(2,b'')))
            props={keys[a]:vals[b] for a,b in zip(tags,tags) if a<len(keys) and b<len(vals)}
            uid=props.get('gml_id') or props.get('gml:id') or f'{layer_id}.{z}.{x}.{y}.{feat.get(1,num)}'
            if props.get('gml:name'):props['name']=props['gml:name']
            for obj in shapes(feat.get(3),paths(feat[4],point)):
                if not obj.intersects(tile.mask):continue
                if role in ('roads','bridges','rail','tunnels') and obj.geom_type=='Polygon':
                    tile.surface(obj,props,uid,role)
                elif role in ('land','vegetation') and obj.geom_type=='Polygon':
                    code=' '.join(str(v) for v in props.values())
                    if any(k in code for k in ('砂浜','砂丘','砂地')):props['natural']='sand'
                    elif any(k in code for k in ('森林','山林','樹林','林地')):props['natural']='wood'
                    elif any(k in code for k in ('住宅','業務','商業','工業')):props['landuse']='residential'
                    elif any(k in code for k in ('草地','牧場','草原','公園')):props['natural']='grassland'
                    elif role=='land':continue
                    tile.vector(obj,props,uid,'vegetation' if role=='vegetation' else None,'tile')
                else:tile.vector(obj,props,uid,role,'tile')
def acquire(tile,net,template,role):
    # The catalogue may publish a TileJSON endpoint rather than a raw
    # template. Resolve relative paths via the normal allow-listed reader.
    from urllib.parse import urljoin
    floor,ceiling=14,16
    if '{z}' not in template:
        doc=net.json(template,limit=2<<20)
        items=doc.get('tiles')
        if not isinstance(items,list) or not items or not isinstance(items[0],str):return
        template=urljoin(template,items[0])
        ceiling=min(16,max(0,int(doc.get('maxzoom',16))))
        floor=max(0,min(ceiling,max(14,int(doc.get('minzoom',0)))))
    if not all(k in template for k in ('{x}','{y}','{z}')):return
    for z in range(ceiling,floor-1,-1):
        n=1<<max(0,z-14);shift=max(0,14-z)
        jobs=[]
        for a in range(n):
            for b in range(n):
                q=math.dist(tile.focus,((a+.5)*tile.size/n-tile.half,(b+.5)*tile.size/n-tile.half))
                jobs.append((q,(tile.x>>shift)*n+a,(tile.y>>shift)*n+b))
        start=tile.by_source.get(tile.source,0);fail=0;hits=0
        for _,x,y in sorted(jobs):
            if tile.expired():tile.incomplete=True;return
            url=template.replace('{x}',str(x)).replace('{y}',str(y)).replace('{z}',str(z))
            token=tile.checkpoint('mvt',url,role)
            if tile.progress.get(token):
                hits+=int(tile.progress[token]==2);continue
            try:
                before=tile.by_source.get(tile.source,0)
                read(tile,net(url,6<<20),x,y,z,role)
                if tile.expired():tile.incomplete=True;return
                tile.progress[token]=2 if tile.by_source.get(tile.source,0)>before else 1
            except FileNotFoundError:
                tile.progress[token]=1
            except Exception as exc:
                tile.note(exc);fail+=1
                if fail>=3:break
        if hits or tile.by_source.get(tile.source,0)>start:break
