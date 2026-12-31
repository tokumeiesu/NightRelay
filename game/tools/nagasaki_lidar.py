
"""Local small measured roofs/wall fragments; never extrude a footprint."""
import io
import json
import sys
import threading
from concurrent.futures import ThreadPoolExecutor
import math
import re
import time
from urllib.parse import urlparse
from urllib.request import Request,build_opener,HTTPRedirectHandler
import numpy as np

HOSTS={'gsvrg.ipri.aist.go.jp','gsrt.digiarc.aist.go.jp'}
PATH=re.compile(r'/3ddb-pds/copc/[1-9][0-9]{2,8}\.copc\.laz')
N=2**17
MAX_REPLY=20*1024*1024

class NoRedirect(HTTPRedirectHandler):
    def redirect_request(self,*args,**kw):return None

class COPCRange(io.RawIOBase):
    """Only exact HTTP 206 responses, with a hard transfer and request budget."""
    chunk=192*1024
    def __init__(self,url,remaining=MAX_REPLY,opener=None):
        super().__init__()
        u=urlparse(url)
        if u.scheme!='https' or u.hostname not in HOSTS or u.username or u.password or u.port or u.query or u.fragment or not PATH.fullmatch(u.path):
            raise ValueError('unapproved measured point-cloud URL')
        self.url=url; self.budget=remaining;self.total=0;self.requests=0;self.offset=0;self.size=None
        self.deadline=time.monotonic()+125.; self.opener=opener; self.cache={}
        self._lock=threading.Lock();self.reserved=0
    def seekable(self):return True
    def readable(self):return True
    def seek(self,offset,whence=0):
        if whence==2 and self.size is None:self._get(0,self.chunk)
        p=offset+(self.offset if whence==1 else self.size if whence==2 else 0)
        if not 0<=p<=2_500_000_000:raise OSError('COPC seek bounds')
        self.offset=p;return p
    def tell(self):return self.offset
    def _get(self,start,count):
        if self.size is not None:count=min(count,self.size-start)
        if count<=0:return b''
        if (start,count) in self.cache:return self.cache[start,count]
        with self._lock:
            if count>6*1024*1024 or self.reserved+count>self.budget or self.requests>=42 or time.monotonic()>self.deadline:
                raise OSError('COPC bounded transfers exhausted')
            self.requests+=1;self.reserved+=count
        req=Request(self.url,headers={'Range':f'bytes={start}-{start+count-1}','Accept-Encoding':'identity',
            'User-Agent':'NightRelay/0.3.92 measured local view'})
        with (self.opener or build_opener(NoRedirect())).open(req,timeout=33.) as res:
            h=re.fullmatch(r'bytes ([0-9]+)-([0-9]+)/([0-9]+)',res.headers.get('Content-Range',''))
            if res.status!=206 or not h or res.geturl()!=self.url or res.headers.get('Content-Encoding','identity')!='identity':
                raise OSError('provider did not honor exact point-cloud range')
            a,b,s=map(int,h.groups());end=min(start+count,s)
            if a!=start or b!=end-1 or b<a or not 0<s<=2_500_000_000 or self.size is not None and self.size!=s:
                raise OSError('bad COPC Content-Range')
            with self._lock:self.size=s
            data=res.read(end-a+1)
            if len(data)!=end-a:raise OSError('truncated COPC range')
            with self._lock:self.total+=len(data)
        self.cache[start,count]=data
        if count!=len(data):self.cache[start,len(data)]=data
        return data
    def read(self,n=-1):
        if n<0:raise OSError('whole COPC transfer is not allowed')
        start=self.offset
        if n==0 or self.size is not None and start>=self.size:return b''
        if n<=self.chunk//3:
            block=start//self.chunk*self.chunk
            b=self._get(block,self.chunk);loc=start-block
            result=b[loc:loc+n]
            if len(result)<n and (self.size is None or start+len(result)<self.size):
                result+=self._get(start+len(result),n-len(result))
        else:result=self._get(start,n)
        self.offset+=len(result)
        return result
    def readinto(self,b):
        t=self.read(len(b));b[:len(t)]=t;return len(t)

def tile_grid(p):
    if p.get('z')!=17 or any(type(p.get(k)) is not int or not 0<=p[k]<N for k in ('x','y')):
        raise ValueError('invalid measured patch')
    def lon(a):return (a/N-.5)*360.
    def lat(a):return math.degrees(math.atan(math.sinh(math.pi*(1-2*a/N))))
    xs,ys=np.meshgrid([lon(p['x']-.009),lon(p['x']+1.009)],[lat(p['y']-.009),lat(p['y']+1.009)])
    span=40075016.68557849*math.cos(math.radians(lat(p['y']+.5)))/N
    if not 180<span<320:raise ValueError('unsupported roof spatial scale')
    return xs.ravel(),ys.ravel(),span

def uv(lon,lat,p):
    x=(np.asarray(lon)/360.+.5)*N-p['x']
    y=(1.-np.arcsinh(np.tan(np.radians(lat)))/math.pi)*.5*N-p['y']
    return np.column_stack([x,y])

def from_copc(src,p,budget=MAX_REPLY):
    from laspy import CopcReader
    from laspy.copc import Bounds
    from rasterio.crs import CRS
    from rasterio.warp import transform
    lon,lat,span=tile_grid(p)
    stream=COPCRange(src['url'],budget)
    class ScopedReader(CopcReader):
        # The stock HTTP reader instantiates unrestricted streams during
        # parallel requests. Keep every read on our range-verified stream.
        # The bounded adapter remains pinned by COPC regression tests.
        def _fetch_all_chunks(self,groups):
            spans=[];table=[];point_count=0
            for group in groups:
                spans.append((group[0].offset,sum(n.byte_size for n in group)))
                for n in group:
                    if n.byte_size<=0 or n.point_count<=0:raise ValueError('invalid COPC node')
                    table.append((n.point_count,n.byte_size));point_count+=n.point_count
            if point_count>1_100_000 or any(size>6*1024*1024 for _,size in spans) or sum(size for _,size in spans)>budget-stream.reserved or len(spans)>36:
                raise ValueError('point-cloud level exceeds local budget')
            with ThreadPoolExecutor(max_workers=4) as pool:
                data=bytearray()
                for block in pool.map(lambda range_pair:stream._get(*range_pair),spans):
                    data.extend(block)
            if len(data)!=sum(s for _,s in spans):raise ValueError('incomplete compressed point-cloud groups')
            return data,point_count,table
    with ScopedReader(stream,http_num_threads=1) as reader:
        wkt=next((x.string for x in reader.header.vlrs if getattr(x,'record_id',0)==2112 and hasattr(x,'string')),None)
        if isinstance(wkt,str) and len(wkt)<20000:
            crs=CRS.from_wkt(wkt)
        elif src.get('epsg')==6669:
            crs=CRS.from_epsg(6669)
        else:
            raise ValueError('point cloud has no approved coordinate reference')
        if crs.is_geographic:
            if crs.to_epsg() not in (4326,4612,6668,4979):raise ValueError('unsupported geographic cloud')
        elif crs.to_epsg() not in (6669,32652,3857):raise ValueError('unsupported projected cloud')
        ax,ay=transform('EPSG:4326',crs,lon,lat)
        lo=np.maximum([min(ax),min(ay)],reader.header.mins[:2]);hi=np.minimum([max(ax),max(ay)],reader.header.maxs[:2])
        if np.any(lo>=hi):raise ValueError("no cloud points in patch bounds")
        points=reader.query(bounds=Bounds(lo,hi),resolution=2.60 if not crs.is_geographic else .000024)
        if len(points)<64 or len(points)>1_100_000:raise ValueError('unexpected patch point count')
        coords=uv(*transform(crs,'EPSG:4326',np.asarray(points.x),np.asarray(points.y)),p)
        c=np.asarray(points.classification).astype('i4')
        dims=set(points.point_format.dimension_names)
        safe=~np.asarray(points.withheld).astype(bool) if 'withheld' in dims else np.ones(len(points),bool)
        if {'red','green','blue'}<=dims:
            color=np.column_stack([points.red,points.green,points.blue]).astype('u2')
            if np.percentile(color.max(axis=1),95)>255:color=color>>8
            color=np.minimum(color,255).astype('u1')
        else:color=np.zeros((len(points),3),'u1')
        z=np.asarray(points.z).astype('f8')
        safe&=(coords>=0.).all(1)&(coords<=1.).all(1)&np.isfinite(z)&(z>=-200)&(z<=1400)
        return coords[safe],z[safe],c[safe],color[safe],stream.total,stream.requests

def decode_dem(file):
    from PIL import Image
    with Image.open(file) as im:
        if im.size!=(256,256) or im.format!='PNG':raise ValueError('must be the aligned GSI DEM')
        p=np.asarray(im.convert('RGB')).astype('i4')
    d=(p[:,:,0]<<16)+(p[:,:,1]<<8)+p[:,:,2]
    return np.where(d==8388608,np.nan,np.where(d>8388608,d-16777216,d)*.01)

def sample_grid(img,xy):
    row,col=(xy[:,::-1]*256-.5).T
    rr,cc=np.clip(np.floor(row),0,254).astype(int),np.clip(np.floor(col),0,254).astype(int)
    y,x=np.clip(row-rr,0,1),np.clip(col-cc,0,1)
    return img[rr,cc]*(1-y)*(1-x)+img[rr+1,cc]*y*(1-x)+img[rr,cc+1]*(1-y)*x+img[rr+1,cc+1]*y*x

def footprint(points,ring):
    x,y=points.T;inside=np.zeros(len(x),bool)
    for a,b in zip(ring,np.roll(ring,1,axis=0)):
        if abs(b[1]-a[1])<1.e-10:continue
        inside^=((y<a[1])!=(y<b[1]))&(x<(b[0]-a[0])*(y-a[1])/(b[1]-a[1])+a[0])
    return inside

def _offset(coords,diff,cls,rings,span):
    valid=np.isfinite(diff)
    # Keep unobstructed cells clear of buildings even when LAS class 2 is
    # unavailable. An independently acquired DEM must agree at separated places.
    x,y=coords.T
    for r in rings:
        m=1.15/span;lo=r.min(axis=0)-m;hi=r.max(axis=0)+m
        q=(x>=lo[0])&(x<=hi[0])&(y>=lo[1])&(y<=hi[1])
        if np.any(q):valid[q]&=~footprint(coords[q],np.array([[lo[0],lo[1]],[hi[0],lo[1]],[hi[0],hi[1]],[lo[0],hi[1]]]))
    if (valid&(cls==2)).sum()>=150:valid&=cls==2
    else:valid&=np.isin(cls,[0,1,2])
    if valid.sum()<150:raise ValueError('not enough independent ground checks')
    a=diff[valid]; k=np.flatnonzero(valid)
    hist,b=np.histogram(a,bins=np.arange(-75,75.01,.25));q=int(np.argmax(hist))
    center=(b[q]+b[q+1])*.5
    if hist[q]<35 or abs(center)>65:raise ValueError('unmatched measured vertical reference')
    good=np.abs(a-center)<.7
    if good.sum()<95:raise ValueError('unmatched ground sample density')
    offset=float(np.median(a[good]))
    spread=coords[k[good]]
    if np.min(np.ptp(spread,axis=0))<.29:raise ValueError('ground anchors do not span both dimensions')
    anchors=[];anchorIDs=[]
    for j in range(4):
        for i in range(4):
            sel=k[good][(spread[:,0]>=i/4)&(spread[:,0]<(i+1)/4)&(spread[:,1]>=j/4)&(spread[:,1]<(j+1)/4)]
            if len(sel)<12:continue
            # Choose a measured point close to the robust geodetic tie.
            d=np.abs(diff[sel]-offset)+np.linalg.norm(coords[sel]-np.array([(i+.5)/4,(j+.5)/4]),axis=1)*.33
            anchorIDs.append(int(sel[np.argmin(d)]))
    if len(anchorIDs)<4:raise ValueError('too few reliable ground anchor sectors')
    if len(anchorIDs)>12:anchorIDs=[anchorIDs[j] for j in np.linspace(0,len(anchorIDs)-1,12).astype(int)]
    if np.min(np.ptp(coords[anchorIDs],axis=0))<.28:raise ValueError('independent ground ties too concentrated')
    return offset,anchorIDs

def _face(points,colors,ids,span,roof):
    pts=points[ids].copy();color=colors[ids].copy()
    d=np.roll(pts,1,axis=0)-pts;d[:,:2]*=span
    edge=np.linalg.norm(d,axis=1)
    normal=np.cross(d[0],d[1]);a=np.linalg.norm(normal)
    if a<.024 or np.any(edge<.10) or np.any(edge>(2.8 if roof else 2.4)):
        return None
    nz=normal[2]/a
    if roof and abs(nz)<.48 or not roof and abs(nz)>.30:return None
    if roof and nz>0: pts=pts[[0,2,1]];color=color[[0,2,1]]
    return [[round(float(x),8),round(float(y),8),round(float(z),3),*map(int,c)] for (x,y,z),c in zip(pts,color)]

def _mesh_roof(idx,points,colors,span):
    size=1.02;P=points[idx]
    grid=np.floor(P[:,:2]*span/size).astype('i4')
    nodes={}
    for i,j in enumerate(grid):
        nodes.setdefault(tuple(j),[]).append(i)
    chosen={}
    for k,ids in nodes.items():
        z=P[ids,2]
        # Actual return high in locally coherent roof-surface cluster.
        front=np.percentile(z,66)
        q=int(np.argmin(np.abs(z-front)))
        chosen[k]=int(idx[ids[q]])
    faces=[]
    for (x,y),a in chosen.items():
        b=chosen.get((x+1,y));c=chosen.get((x,y+1));d=chosen.get((x+1,y+1))
        for ids in ([a,b,c],[b,d,c]):
            if None not in ids:
                tri=_face(points,colors,ids,span,True)
                if tri:faces.append(tri)
    return faces

def _mesh_wall(points,color,coords,heights,ring,cls,span):
    # No virtual side plane. Each triangle must have actual vertices on a
    # measured steep patch distributed at three or more heights along a facade.
    sides=[]
    for a,b in zip(ring,np.roll(ring,1,axis=0)):
        faces=[]
        v=(b-a)*span;length=np.linalg.norm(v)
        if length<2.1 or length>48:continue
        direction=v/length;local=(coords-a)*span
        along=(local*direction).sum(1)
        near=np.abs(local[:,0]*direction[1]-local[:,1]*direction[0])<.35
        available=np.flatnonzero(near&(along>.1)&(along<length-.1)&(heights>.75)&(heights<38)&np.isin(cls,[1,6]))
        if len(available)<32 or np.ptp(heights[available])<2.1:continue
        levels=np.floor(heights[available]/.75).astype(int)
        counts=np.unique(levels,return_counts=True)[1]
        if np.count_nonzero(counts>=4)<4: continue
        u=np.floor(along[available]/.85).astype(int)
        mesh={}
        for i,(x,z) in enumerate(zip(u,levels)):
            mesh.setdefault((x,z),int(available[i]))
        for (x,z),i in mesh.items():
            b0=mesh.get((x+1,z));c0=mesh.get((x,z+1));d0=mesh.get((x+1,z+1))
            for ids in ([i,b0,c0],[b0,d0,c0]):
                if None not in ids:
                    tri=_face(points,color,ids,span,False)
                    if tri:faces.append(tri)
        if faces:sides.append(faces)
    return [side[i] for i in range(max(map(len,sides),default=0)) for side in sides if i<len(side)]

def fair_wall_budget(groups, limit=380):
    # Keep at least one measured face from each building when budget permits.
    # Interleave exterior edges within that owner before advancing to dense walls.
    distributed=[[] for _ in groups]
    indices=[0]*len(groups)
    remaining=limit
    while remaining>0:
        taken=0
        for i,g in enumerate(groups):
            if remaining<=0: break
            if indices[i]>=len(g): continue
            distributed[i].append(g[indices[i]])
            indices[i]+=1;remaining-=1;taken+=1
        if not taken: break
    return distributed


def reconstruct(p,coords,z,cls,rgb,dem,footprints,photo=None):
    _,_,span=tile_grid(p)
    demz=sample_grid(dem,coords)
    points=np.column_stack([coords,z])
    rings=[]
    for box in footprints[:450]:
        r=np.asarray(box,dtype='f8')
        if r.ndim==2 and r.shape[1]==2 and 3<=len(r)<=40 and np.isfinite(r).all() and (r>=-.3).all() and (r<=1.3).all():
            rings.append(r)
    if not rings:raise ValueError('no independent mapped roof footprints')
    offset,anchorIDs=_offset(coords,z-demz,cls,rings,span)
    heights=z-demz-offset
    good=np.isfinite(heights)&(heights>=1.8)&(heights<=38.)&np.isin(cls,[0,1,6])
    roof=[];wall_by_building=[];buildings=0;eligible=np.count_nonzero(good)
    if eligible<20:raise ValueError('no supported above-ground returns')
    con=coords[good];ids=np.flatnonzero(good)
    wallOK=cls==6
    if not np.any(wallOK):wallOK=cls==1
    # Exact measured point RGB when supplied; optional GSI overhead colors only
    # in a separate roof-color array. They are never projected onto walls.
    rgb=np.asarray(rgb,dtype='u1');has_color=np.count_nonzero(rgb.max(1)>5)>=150
    color=rgb.copy() if has_color else np.full((len(z),3),[129,128,126],'u1')
    roofColor=color
    colorNote='provider RGB' if has_color else 'neutral measured surface'
    if not has_color and photo is not None:
        ru=np.clip((coords[:,0]*photo.shape[1]).astype(int),0,photo.shape[1]-1)
        rv=np.clip((coords[:,1]*photo.shape[0]).astype(int),0,photo.shape[0]-1)
        roofColor=photo[rv,ru]
        colorNote='orthophoto roof color only'
    wallIDs=np.flatnonzero(wallOK&np.isfinite(heights)&(heights>.75)&(heights<38))
    for r in rings:
        lo,hi=r.min(axis=0),r.max(axis=0)
        area=.5*abs(np.dot(r[:,0],np.roll(r[:,1],1))-np.dot(r[:,1],np.roll(r[:,0],1)))*span**2
        if not 11<=area<=18000:continue
        region=((con>=lo)&(con<=hi)).all(1)
        m=ids[region]
        if len(m)>=14:
            m=m[footprint(coords[m],r)]
        if len(m)<15:continue
        new=_mesh_roof(m,points,roofColor,span)
        if len(new)<3:continue
        buildings+=1
        roof.append(new)
        narrow=wallIDs[((coords[wallIDs]>=lo-.005)&(coords[wallIDs]<=hi+.005)).all(1)]
        if len(narrow)>=32:wall_by_building.append(_mesh_wall(points[narrow],color[narrow],coords[narrow],heights[narrow],r,cls[narrow],span))
    if not roof:raise ValueError('measured surfaces lack enough neighboring evidence')
    awarded=fair_wall_budget(wall_by_building); wall=[f for each in awarded for f in each]
    flat=[]
    limit=3000-len(wall)
    for j in range(max(map(len,roof))):
        for group in roof:
            if j<len(group) and len(flat)<limit:flat.append(group[j])
        if len(flat)>=limit:break
    return dict(faces=flat+wall,roofFaces=len(flat),wallFaces=len(wall),buildings=buildings,wallBuildingGroups=sum(bool(g) for g in awarded),candidateWallBuildingGroups=sum(bool(g) for g in wall_by_building),
        measuredPoints=len(z),angles='no-camera',color=colorNote,checks=len(anchorIDs),
        anchors=[[round(float(coords[i,0]),8),round(float(coords[i,1]),8),round(float(z[i]),3)] for i in anchorIDs],
        validatedVerticalDeltaM=round(offset,3))

def main(manifest):
    from pathlib import Path
    cfg=Path(manifest)
    if not 30<cfg.stat().st_size<=350_000:raise ValueError('invalid local job length')
    d=json.loads(cfg.read_text('utf-8'))
    p=d['patch'];tile_grid(p)
    srcs=d['sources'];footprints=d['footprints']
    if not isinstance(srcs,list) or not 1<=len(srcs)<=2 or not isinstance(footprints,list) or not 1<=len(footprints)<=400:
        raise ValueError('invalid local job sources')
    dem=decode_dem(cfg.with_name('ground.png'))
    reads=[];failures=[]
    # Divide the per-patch ceiling before any remote work.
    budget=MAX_REPLY//len(srcs)
    def process(s):
        try:return s['id'],from_copc(s,p,budget),''
        except Exception as exc:return s.get('id'),None,(''.join(x for x in str(exc) if x.isprintable()))[:125]
    with ThreadPoolExecutor(max_workers=min(2,len(srcs))) as pool:
        for id,res,err in pool.map(process,srcs):
            if res is not None:reads.append((id,res))
            else:failures.append(str(id)+': '+err)
    if not reads:return dict(state='unavailable',detail='; '.join(failures)[:260])
    vals=[r for _,r in reads]
    def fit(items):
        args=[np.concatenate([r[i] for _,r in items]) for i in range(4)]
        return reconstruct(p,*args,dem,footprints)
    try:out=fit(reads)
    except ValueError as exc:
        if len(reads)<2:return dict(state='unavailable',detail=str(exc),rawPoints=sum(len(v[1]) for v in vals),bytes=sum(v[4] for v in vals))
        valid=[]
        for part in reads:
            try:valid.append((fit([part]),part[0]))
            except ValueError:continue
        if not valid:return dict(state='unavailable',detail=str(exc),rawPoints=sum(len(v[1]) for v in vals),bytes=sum(v[4] for v in vals))
        out,id=max(valid,key=lambda v:v[0]['roofFaces'])
        reads=[(i,r) for i,r in reads if i==id]
    return dict(state='ready',**out,providerIds=[id for id,_ in reads],bytes=sum(v[4] for v in vals),
        requests=sum(v[5] for v in vals),failedSources=failures)

if __name__=='__main__':
    try:
        if len(sys.argv)!=2:raise ValueError('expected local job manifest')
        print(json.dumps(main(sys.argv[1]),separators=(',',':'),allow_nan=False))
    except Exception as exc:
        print(json.dumps(dict(state='unavailable',detail=str(exc).splitlines()[0][:160])))
