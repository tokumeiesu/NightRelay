"""Physical tile coordinates, bounded geometry and open-data interchange."""
from __future__ import annotations
import base64, hashlib, json, math, os, re, struct, time, zlib
from pathlib import Path
from functools import lru_cache
import numpy as np
from shapely import Polygon, LineString, Point, box, make_valid, union_all
from shapely.geometry import mapping, shape
from shapely.ops import transform
from pyproj import CRS, Transformer
import mapbox_earcut as earcut

SOURCES={s['id']:s for s in json.loads(Path(__file__).with_name('open-sources.json').read_text(encoding='utf8'))}
def dumps(obj):
    return json.dumps(obj,ensure_ascii=False,separators=(',',':'),allow_nan=False).encode()
def write(path,data):
    path=Path(path)
    path.parent.mkdir(parents=True,exist_ok=True)
    temp=path.with_name(path.name+'.'+os.urandom(8).hex()+'.part')
    with temp.open('xb') as f:
        f.write(data)
    os.replace(temp,path)
def numeric(val,default=None):
    try:
        x=float(str(val).strip().lower().removesuffix('m'))
        return x if math.isfinite(x) else default
    except (TypeError,ValueError):
        return default
def clean(x,n=128):
    return re.sub(r'[\x00-\x1f]', ' ',str(x or ''))[:n]
def parts(g,kind):
    if g.is_empty:return
    if g.geom_type==kind:
        yield g
    elif hasattr(g,'geoms'):
        for sub in g.geoms:yield from parts(sub,kind)
@lru_cache(64)
def transformer(crs,out='EPSG:4326'):
    return Transformer.from_crs(CRS.from_user_input(crs),out,always_xy=True)
def lod_number(value):
    v=re.search(r'(?:lod)?(\d(?:\.\d+)?)',str(value).lower())
    return min(4.,float(v[1])) if v else 0.
def mesh_face(rings):
    """Triangulate each roof, vertical face or slab in its own dominant plane.
    Holes are passed to constrained ear clipping, never filled with a fan."""
    rows=[];ends=[]
    for ring in rings:
        p=np.asarray(ring,dtype='f8')
        if p.ndim!=2 or p.shape[1]<3 or len(p)>12000 or not np.isfinite(p).all():return
        p=p[:,:3]
        if len(p)>1 and np.max(np.abs(p[0]-p[-1]))<1.e-6:p=p[:-1]
        if len(p)<3:
            if not rows:return
            continue
        rows.append(p);ends.append((ends[-1] if ends else 0)+len(p))
    if not rows:return
    a=rows[0]-rows[0][0]
    normal=np.cross(a,np.roll(a,-1,axis=0)).sum(0)
    if np.dot(normal,normal)<1.e-10:return
    pts=np.concatenate(rows)
    axis=int(np.argmax(np.abs(normal)))
    plane=np.ascontiguousarray(pts[:,[(axis+1)%3,(axis+2)%3]])
    tri=earcut.triangulate_float64(plane,np.asarray(ends,dtype='u4')).reshape(-1,3)
    if len(tri):return pts,tri if normal[axis]>=0 else tri[:,::-1]

def payload(v,t,centre,base,colours=None):
    # NRB1: XYZ int32 centimetres relative to outline mean, uint32 triples
    # followed by one sRGB colour per triangle. No paths in scene files.
    if not 3<=len(v)<=110000 or not 1<=len(t)<=90000:return
    d=(v-np.array([*centre,base]))*100
    if not np.isfinite(d).all() or np.max(np.abs(d))>320000:return
    if colours is None:colours=np.zeros((len(t),3),dtype='u1')
    blob=struct.pack('<4sII',b'NRB1',len(v),len(t))+np.rint(d).astype('<i4').tobytes()+np.asarray(t,dtype='<u4').tobytes()+np.asarray(colours,dtype='u1').reshape(len(t),3).tobytes()
    if len(blob)>3000000:return
    return struct.pack('<I',len(blob))+zlib.compress(blob,3)

def payload_v2(v,t,centre,base,colours=None,uv=None,tex_hash=None):
    # NRB2: magic "NRB2" + uint32 raw_size + uint32 comp_size + zlib(NRG2).
    # Keeps exact float32 UV0 and a content-addressed JPEG hash shared across buildings.
    if not 3<=len(v)<=110000 or not 1<=len(t)<=90000:return
    d=(v-np.array([*centre,base]))*100
    if not np.isfinite(d).all() or np.max(np.abs(d))>320000:return
    has_tex=1 if (uv is not None and tex_hash and len(tex_hash)==64 and len(uv)==len(v)) else 0
    if colours is None:colours=np.zeros((len(t),3),dtype='u1')
    hash_bytes=tex_hash.encode('ascii') if has_tex else bytes(64)
    chunks=[struct.pack('<4sIIB3s64s',b'NRG2',len(v),len(t),has_tex,b'\x00\x00\x00',hash_bytes),
            np.rint(d).astype('<i4').tobytes()]
    if has_tex:
        uv_f=np.asarray(uv,dtype='<f4').reshape(len(v),2)
        if not np.isfinite(uv_f).all():return
        chunks.append(uv_f.tobytes())
    chunks.append(np.asarray(t,dtype='<u4').tobytes())
    chunks.append(np.asarray(colours,dtype='u1').reshape(len(t),3).tobytes())
    blob=b''.join(chunks)
    if len(blob)>4000000:return
    comp=zlib.compress(blob,3)
    return struct.pack('<4sII',b'NRB2',len(blob),len(comp))+comp

class Tile:
    def __init__(self,root,x,y,lat=None,lon=None,seconds=34,offline=False):
        self.x,self.y=x,y
        self.root=Path(root)
        self.folder=self.root/'open-earth-v1'
        self.tag=f'14-{x}-{y}'
        self.path=self.folder/'tiles'/self.tag
        self.end=time.monotonic()+seconds
        self.offline=offline
        self.west,self.north=self.to_geo(-.5,-.5,1.)
        self.east,self.south=self.to_geo(.5,.5,1.)
        self.lon,self.lat=self.to_geo(0,0,1.)
        self.size=40075016.68557849*math.cos(math.radians(self.lat))/16384
        self.half=self.size/2
        self.bounds=(self.west,self.south,self.east,self.north)
        self.mask=box(-self.half,-self.half,self.half,self.half)
        self.focus=self.to_local(lon,lat) if lon is not None and lat is not None else (0.,0.)
        if abs(self.focus[0])>self.half or abs(self.focus[1])>self.half:self.focus=(0.,0.)
        self.buildings=[];self.roads=[];self.features=[];self.assets=[];self.relief=[];self.places=[]
        self.incomplete=False;self.indoor=[];self.catalog=[];self.credits={};self.report=[];self.meshes={};self.textures={};self.budget=104857600
        self.deadline=self.end;self.source=None;self.detail=0.;self.epoch=0;self.by_source={}
        self.progress={};self.geometric_error=None;self.ancestor=False
        # Archive structural survey parts outside the live game packet. They
        # must not compete with the budget for gameplay buildings/fixtures.
        self.structures=[];self.archive_bytes=24*1024*1024
        self.local_input=False;self.member_index=-1;self.reader_id=''
    def note(self,error):
        if len(self.report)<52:
            reason=re.sub(r'https?://\S+','',clean(str(error),150)).replace(str(self.root),'[world]')
            self.report.append([self.source,type(error).__name__,reason])
    def expired(self):
        return time.monotonic()>=min(self.deadline,self.end)
    def to_geo(self,x,y,size=None):
        size=size or self.size
        return ((self.x+.5+x/size)/16384*360-180,math.degrees(math.atan(math.sinh(math.pi*(1-2*(self.y+.5+y/size)/16384)))))
    def to_local(self,lon,lat,z=None):
        u=((lon+180.)/360.*16384-self.x-.5)
        u-=round(u/16384.)*16384.
        v=(1.-math.asinh(math.tan(math.radians(lat)))/math.pi)*8192-self.y-.5
        return (u*self.size,v*self.size) if z is None else (u*self.size,v*self.size,z)
    def project(self,arr,crs,options=None):
        p=np.asarray(arr,dtype='f8')
        if p.ndim!=2 or p.shape[1]<2 or not np.isfinite(p).all():raise ValueError('invalid coordinate')
        opt=options or {}
        q=np.zeros((len(p),3))
        q[:,:min(3,p.shape[1])]=p[:,:3]
        if opt.get('axis')=='yx':q[:,[0,1]]=q[:,[1,0]]
        if opt.get('axis')=='y-up':q=q[:,[0,2,1]]*[1,-1,1]
        q*=float(opt.get('scale',1))
        q[:,2]*=float(opt.get('scaleZ',1))
        if 'origin' in opt:
            origin=np.asarray(opt['origin'][:3],dtype='f8');q[:,:len(origin)]+=origin
        if str(crs).lower() in ('local','tile'):
            if str(crs).lower()=='local':q[:,1]*=-1
            return q
        lon,lat,z=transformer(str(crs)).transform(*q.T,errcheck=True)
        if not np.isfinite(lon).all() or not np.isfinite(lat).all() or np.any(np.abs(lat)>=89.):raise ValueError('outside Mercator')
        a=(np.asarray(lon)+180.)/360.*16384-self.x-.5
        b=(1.-np.arcsinh(np.tan(np.deg2rad(lat)))/np.pi)*8192-self.y-.5
        return np.stack(((a-np.round(a/16384.)*16384.)*self.size,b*self.size,z),axis=1)
    def intersects(self,b):
        if b is None or len(b)<4:return True
        hi=3 if len(b)==6 else 2
        return b[0]<=self.east and b[1]<=self.north and b[hi]>=self.west and b[hi+1]>=self.south
    def checkpoint(self,*label):
        return hashlib.sha256(dumps(label)).hexdigest()[:24]
    def cursor(self,kind,*args):
        if not self.local_input and not self.reader_id:return None
        return 'read-'+self.checkpoint(self.reader_id,self.member_index,kind,*args)
    def resume(self,key):
        if key is None:return 0
        pos=self.progress.get(key)
        return pos if isinstance(pos,int) and pos>0 else 0
    def advance(self,key,pos):
        if key is None:return
        if pos>0:self.progress[key]=int(pos)
        else:self.progress.pop(key,None)
    def begin(self,source,detail=0,year=0,credit=None):
        self.source=source;self.detail=lod_number(detail);self.epoch=int(numeric(year,0))
        self.label=clean(credit or SOURCES[source]['credit'],230)
    def mark(self):
        self.credits[self.source]=self.label
        self.by_source[self.source]=self.by_source.get(self.source,0)+1
    def info(self,lod=None):
        q=dict(openSource=self.source,openTier=SOURCES[self.source]['tier'],
               openLOD=self.detail if lod is None else float(lod),openYear=self.epoch)
        if self.geometric_error is not None:q['openError']=round(self.geometric_error,4)
        if self.ancestor:q['openAncestor']=True
        return q
    def flush_pending(self):
        for other,blob in self.meshes.items():
            dest=self.folder/'models'/other[:2]/(other+'.nrb')
            if not dest.is_file():write(dest,blob)
        self.meshes.clear()
        for tkey,tblob in self.textures.items():
            dest=self.folder/'models'/'tex'/tkey[:2]/(tkey+'.jpg')
            if not dest.is_file():write(dest,tblob)
        self.textures.clear()
    def package(self,v,t,centre,base,rgb=None,archive=False,uv=None,tri_tex=None,tex_list=None):
        # A fragment fits a single game thread upload. All pieces keep the
        # original origin and winding, and textured primitives share 1 texture per fragment.
        if len(t)>350000 or not len(t):return None
        cap=12500
        pieces={};hashes=[]
        allowance=self.archive_bytes if archive else self.budget
        if tri_tex is not None and tex_list is not None and uv is not None and len(tri_tex)==len(t) and len(uv)==len(v):
            arr_tx=np.asarray(tri_tex,dtype='i4')
            groups=[]
            for gid in sorted(set(int(x) for x in arr_tx.tolist())):
                mask=np.nonzero(arr_tx==gid)[0]
                th=tex_list[gid] if 0<=gid<len(tex_list) else None
                for off in range(0,len(mask),cap):
                    sel=mask[off:off+cap]
                    groups.append((t[sel],None if rgb is None else rgb[sel],th))
        else:
            groups=[(t[left:left+cap],None if rgb is None else rgb[left:left+cap],None) for left in range(0,len(t),cap)]
        for group,colours,th in groups:
            if th and uv is not None:
                idx,remap=np.unique(group.ravel(),return_inverse=True)
                packed=payload_v2(v[idx],remap.reshape(-1,3),centre,base,colours,uv[idx],th)
            elif len(groups)==1 and len(v)<=60000:
                packed=payload(v,group,centre,base,colours)
            else:
                idx,remap=np.unique(group.ravel(),return_inverse=True)
                packed=payload(v[idx],remap.reshape(-1,3),centre,base,colours)
            if not packed:return None
            key=hashlib.sha256(packed).hexdigest()
            if key not in self.meshes and key not in pieces:
                path=self.folder/'models'/key[:2]/(key+'.nrb')
                if not path.is_file():
                    allowance-=len(packed)
                    if allowance<0:
                        self.flush_pending()
                        self.budget=64<<20;self.archive_bytes=16<<20
                        allowance=(self.archive_bytes if archive else self.budget)-sum(map(len,pieces.values()))-len(packed)
                        if allowance<0:self.incomplete=True;return None
                    pieces[key]=packed
            hashes.append(key)
        if archive:self.archive_bytes=allowance
        else:self.budget=allowance
        self.meshes.update(pieces)
        meta=dict(openShape=hashes[0],openAnchor=np.round(centre,4).tolist(),
                  openAltitude=round(float(base),3),openFaceCount=len(t))
        if len(hashes)>1:
            meta['openFragments']=hashes[1:]
            meta['openPacket']=hashlib.sha256(''.join(hashes).encode('ascii')).hexdigest()
        return meta
    def building(self,poly,uid,attr,h=None,lod=None,mesh=None):
        if len(self.buildings)>22000 or poly.is_empty:return
        if not poly.is_valid:poly=make_valid(poly)
        if poly.geom_type!='Polygon':
            for i,g in enumerate(parts(poly,'Polygon')):self.building(g,str(uid)+'/'+str(i),attr,h,lod)
            return
        if poly.area<1.6 or poly.area>2200000:return
        c=poly.centroid
        if not -self.half<=c.x<self.half or not -self.half<=c.y<self.half:return
        for simpl in (.02,.10,.28,.6,1.2,2.5):
            g=poly.simplify(simpl,preserve_topology=True)
            if len(g.exterior.coords)<=225:break
        if len(g.exterior.coords)>257 or not g.is_valid:return
        ring=np.round(np.asarray(g.exterior.coords)[:-1,:2],3)
        if not np.isfinite(ring).all() or np.max(np.abs(ring))>4030:return
        if not g.exterior.is_ccw:ring=ring[::-1]
        if uid is None:uid=hashlib.sha1(g.wkb).hexdigest()[:20]
        rec=dict(id=self.source+':'+clean(uid,120),ring=ring.tolist(),**self.info(lod))
        h=numeric(h)
        if h and 1<=h<=1000:
            rec.update(height=round(h,3),observedHeight=round(h,3),heightProvenance='open:source-height')
        else:rec.update(cityFootprintEvidence='open-geodata-outline-v1')
        floors=numeric(attr.get('floors') or attr.get('building:levels') or attr.get('storeysAboveGround') or attr.get('nombre_d_etages'))
        if floors and 0<floors<=150:rec['floors']=int(floors)
        for key,names in {'buildingClass':['building','class','usage_1','function'],'roofShape':['roof:shape','roofShape'],'name':['name','nom','label']}.items():
            val=next((attr[k] for k in names if attr.get(k)),None)
            if val is not None:rec[key]=clean(val,86)
        if mesh:
            if len(mesh)==6:
                v,t,z,rgb,uv,tex_info=mesh
                tri_tex,tex_list=tex_info
                packed=self.package(v,t,ring.mean(0),z,rgb,False,uv,tri_tex,tex_list)
            else:
                v,t,z,rgb=mesh
                packed=self.package(v,t,ring.mean(0),z,rgb)
            if packed:rec.update(packed)
        self.buildings.append(rec);self.mark()
    def surface(self,poly,attrs,uid,role):
        if poly.is_empty or poly.area<2:return
        rect=poly.minimum_rotated_rectangle
        if rect.geom_type!='Polygon':return
        q=np.array(rect.exterior.coords)[:-1,:2]
        if np.linalg.norm(q[0]-q[1])>np.linalg.norm(q[1]-q[2]):q=np.roll(q,1,axis=0)
        width=np.linalg.norm(q[0]-q[1]);a=(q[0]+q[1])*.5;b=(q[2]+q[3])*.5
        # Do not infer driveable links through transport plazas, obstacles
        # or at-grade walkways encoded as Road furniture.
        if not 1.8<width<43 or not width*2.7<np.linalg.norm(a-b)<300:return
        kinds=' '.join(str(attrs.get(k,'')) for k in ('highway','class','function','tran:function','type'))
        if re.search(r'歩道|自転車|横断|車止め|歩行|pedestrian|cycleway|sidewalk|footpath',kinds,re.I):return
        cut=LineString([a,b]).intersection(poly)
        for n,run in enumerate(parts(cut,'LineString')):
            if run.length<width*1.4:continue
            self.line(run,dict(attrs,width=width,bridge=role=='bridges',tunnel=role=='tunnels',
                      railway='rail' if role=='rail' else '',surfaceDerived=True),str(uid)+'-'+str(n))
    def model(self,v,t,uid,attrs,role='buildings',lod=None,rgb=None,uv=None,tri_tex=None,tex_list=None):
        v=np.asarray(v,dtype='f8');t=np.asarray(t,dtype='i4')
        if v.ndim!=2 or v.shape[1]!=3 or t.ndim!=2 or t.shape[1]!=3 or not len(t) or len(t)>350000:return
        if not np.isfinite(v).all() or t.max()>=len(v) or t.min()<0:return
        low=v.min(0);high=v.max(0)
        if (low[:2]>=self.half).any() or (high[:2]<-self.half).any():return
        if role in ('roads','rail','tunnels','interiors') and len(self.structures)<8500 and self.archive_bytes>100:
            centre=(high[:2]+low[:2])*.5
            if -self.half<=centre[0]<self.half and -self.half<=centre[1]<self.half:
                packed=self.package(v,t,centre,low[2],rgb,True,uv,tri_tex,tex_list)
                if packed:
                    self.structures.append(dict(id=clean(uid),kind=role,geo=self.to_geo(*centre),**packed,**self.info(lod)))
                    self.mark()
        if role=='interiors':
            # Record horizontal slabs separately. A room is never an exterior
            # building. Interior samples survive in the per-tile cache.
            if len(self.indoor)>=6500 or self.expired():return
            mid=(high[:2]+low[:2])*.5
            if np.max(high[:2]-low[:2])>440. or not self.mask.covers(Point(*mid)):return
            pts=v[t];ab=np.cross(pts[:,1]-pts[:,0],pts[:,2]-pts[:,0])
            flat=(np.abs(ab[:,2])>.04)&(np.ptp(pts[:,:,2],axis=1)<.12)
            z=pts[flat,:,2].mean(1);weight=np.abs(ab[flat,2])*.5
            bands={}
            for a,b in zip(np.round(z,1),weight):bands[a]=bands.get(a,0.)+b
            slabs=[float(z) for z,w in sorted(bands.items()) if w>=1.65]
            if slabs:
                self.indoor.append(dict(xy=mid.round(2).tolist(),floors=slabs[:256],id=clean(uid),**self.info(lod)))
                self.mark()
            return
        if role=='terrain':
            from open_relief import triangles
            triangles(self,v,t)
            return
        if role in ('vegetation','water','land'):
            centre=(high+low)/2
            if role=='vegetation' and high[2]-low[2]>=1.5 and np.max(high[:2]-low[:2])<26.:
                self.feature(Point(*centre[:2]),{'natural':'tree','height':round(high[2]-low[2],1)})
            else:
                from shapely import MultiPoint
                poly=MultiPoint(v[:,:2]).convex_hull
                self.feature(poly,{'natural':{'vegetation':'wood','water':'water','land':'grassland'}[role]})
            return
        if role in ('roads','rail','bridges','furniture','mesh','tunnels'):
            centre=(high[:2]+low[:2])*.5
            if not self.mask.covers(Point(*centre)):return
            if role in ('roads','bridges','rail','tunnels'):
                from shapely import MultiPoint
                self.surface(MultiPoint(v[:,:2]).convex_hull,attrs,uid,role)
            if role in ('furniture','bridges','mesh') and len(self.assets)<2600:
                data=self.package(v,t,centre,low[2],rgb,False,uv,tri_tex,tex_list)
                if not data:return
                rec=dict(id=clean(uid),geo=self.to_geo(*centre),kind=role,span=(high-low).round(2).tolist(),
                     **data,**self.info(lod))
                if role=='bridges':
                    # Modal horizontal surface by triangle area. Store height
                    # above the mesh anchor, independent of geoid datum.
                    tri=v[t];cross=np.cross(tri[:,1]-tri[:,0],tri[:,2]-tri[:,0])
                    good=(np.abs(cross[:,2])>.01)&(np.abs(cross[:,2])>np.linalg.norm(cross[:,:2],axis=1)*3)
                    if good.any():
                        z=tri[good,:,2].mean(1)-low[2]
                        weight=np.abs(cross[good,2])
                        band=np.floor(z/.28).astype(int)
                        sel=band==np.bincount(band,weights=weight).argmax()
                        rec['deck']=round(float(np.average(z[sel],weights=weight[sel])),3)
                self.assets.append(rec)
                self.mark()
            return
        if high[2]-low[2]<1.:return
        pts=v[t]
        n=np.cross(pts[:,1]-pts[:,0],pts[:,2]-pts[:,0])
        good=np.abs(n[:,2])>.001
        if not good.any():return
        ground=good&(pts[:,:,2].max(1)<low[2]+.45)
        from shapely import polygons
        faces=pts[ground if ground.any() else good,:,:2]
        if len(faces)>22000:
            # Limit temporary GEOS topology work to the collision footprint.
            # Full façade triangles are retained by package().
            if len(faces)>80000:
                from shapely import MultiPoint
                footprint=MultiPoint(np.unique(faces.reshape((-1,2)).round(2),axis=0)).convex_hull
            else:
                strips=[union_all(polygons(faces[k:k+1600]),grid_size=.055) for k in range(0,len(faces),1600)]
                footprint=union_all(strips,grid_size=.055)
        else:footprint=union_all(polygons(faces),grid_size=.035)
        polys=sorted(parts(footprint,'Polygon'),key=lambda p:-p.area)
        if not polys:return
        if ground.any() and polys[0].area<.33*float(np.prod(high[:2]-low[:2])) and good.sum()<16000:
            union=union_all(polygons(pts[good,:,:2]),grid_size=.045)
            polys=sorted(parts(union,'Polygon'),key=lambda p:-p.area) or polys
        h=high[2]-low[2]
        if len(polys)>1 and polys[1].area>.12*polys[0].area:
            # Ungrouped mesh with several independent footprints: split by
            # containment, retaining the same feature attributes on each.
            from shapely import contains_xy
            mid=pts[:,:,:2].mean(1)
            for i,p in enumerate(polys[:500]):
                if p.area<2:continue
                keep=contains_xy(p.buffer(.12),mid[:,0],mid[:,1])
                if not keep.any():continue
                verts,remap=np.unique(t[keep].ravel(),return_inverse=True)
                vv=v[verts];z=vv[:,2].min()
                hh=vv[:,2].max()-z
                if hh>=1:
                    sub_uv=None if uv is None else uv[verts]
                    sub_tx=None if tri_tex is None else tri_tex[keep]
                    payload_arg=(vv,remap.reshape(-1,3),z,None if rgb is None else rgb[keep],sub_uv,(sub_tx,tex_list)) if (sub_uv is not None and sub_tx is not None and tex_list is not None) else (vv,remap.reshape(-1,3),z,None if rgb is None else rgb[keep])
                    self.building(p,f'{uid}.{i}',attrs,hh,lod,payload_arg)
        else:
            payload_arg=(v,t,low[2],rgb,uv,(tri_tex,tex_list)) if (uv is not None and tri_tex is not None and tex_list is not None) else (v,t,low[2],rgb)
            self.building(polys[0],uid,attrs,h,lod,payload_arg)
    def line(self,g,p,uid):
        rail=bool(p.get('railway'))
        # The traffic solver needs the original surveyed way, including
        # pedestrian ways that have no place in the drivable graph.
        if self.source=='osm':
            keys=('highway','railway','bridge','tunnel','layer','oneway','junction','name','ref','access','width','lanes',
                  'surface','service','footway','cycleway','path','crossing','tactile_paving','kerb','barrier','gauge',
                  'tram','embedded_rails','tracks','electrified','operator','road_marking','marking','incline','direction',
                  'maxspeed','traffic_sign','sidewalk','lit','motor_vehicle','foot','segregated','turn','placement','railway:track_ref')
            tags={k:clean(v,200) for k,v in p.items() if k in keys or k.startswith(('turn:','lanes:','sidewalk:','cycleway:',
                  'traffic_sign:','crossing:','oneway:','parking:','change:','railway:','bridge:','tunnel:','width:'))}
            self.feature(g,tags,uid)
            if rail:return
        pos_rel=p.get('position_par_rapport_au_sol')
        pos_num=numeric(pos_rel)
        is_bridge=p.get('bridge') in ('yes',True,1,'1') or p.get('nature_de_l_objet')=='Pont' or p.get('nature')=='Pont' or pos_rel=='En élévation' or (pos_num is not None and pos_num>0)
        is_tunnel=p.get('tunnel') in ('yes',True,1,'1') or p.get('nature')=='Tunnel' or pos_rel in ('Sous le sol','En souterrain') or (pos_num is not None and pos_num<0)
        if rail:
            self.feature(g,dict(railway=str(p.get('railway','rail')),bridge='yes' if is_bridge else 'no',
                tunnel='yes' if is_tunnel else 'no',name=clean(p.get('name'))))
            return
        way=clean(p.get('highway') or p.get('class') or p.get('classification') or p.get('nature') or 'unclassified').lower()
        way={'autoroute':'motorway','route à 2 chaussées':'trunk','route à 1 chaussée':'secondary',
             'local road':'residential','minor road':'residential','main road':'primary','a road':'primary','b road':'secondary'}.get(way,way)
        if way in ('path','pedestrian','track','footway','steps','cycleway','bridleway','chemin','sentier','piste cyclable'):return
        widths={'motorway':12,'trunk':10,'primary':9,'secondary':7.5,'tertiary':6.5,'residential':5.6,'service':3.8,'unclassified':5.5}
        if way not in widths:way='unclassified'
        w=numeric(p.get('width') or p.get('largeur'),widths[way])
        rec=dict(width=round(min(max(2.6,w),45.),2),segId=self.source+':'+clean(uid,93),**{'class':way},**self.info())
        if p.get('surfaceDerived'):rec['openSurface']=True
        if numeric(p.get('width') or p.get('largeur')):rec['measuredWidth']=True
        if numeric(p.get('layer')) is not None:rec['level']=int(max(-12,min(12,numeric(p.get('layer')))))
        for prop,src in [('bridge','bridge'),('tunnel','tunnel'),('oneWay','oneway')]:
            if p.get(src) in ('yes',True,1,'1','-1'):rec[prop]=True
        if is_bridge:rec['bridge']=True
        if is_tunnel and not is_bridge:rec['tunnel']=True
        lanes=int(numeric(p.get('lanes') or p.get('nombre_de_voies'),0))
        if 1<=lanes<=16:rec['lanes']=lanes
        if p.get('name'):rec['roadName']=clean(p['name'],100)
        for ln in parts(g.intersection(self.mask),'LineString'):
            pts=np.round(np.asarray(ln.simplify(.06).coords)[:,:2],3).tolist()
            if p.get('oneway')=='-1':pts.reverse()
            for a,b in zip(pts,pts[1:]):
                if len(self.roads)>=28000:return
                if math.dist(a,b)>.1:self.roads.append(dict(a=a,b=b,**rec));self.mark()
    def feature(self,geom,tags,uid=None):
        if len(self.features)>=11000 or not self.mask.intersects(geom):return
        geo=transform(lambda x,y,z=None:self.to_geo(x,y),geom.intersection(self.mask).simplify(.2))
        if geo.is_empty:return
        row=dict(type='Feature',geometry=mapping(geo),properties=tags,**self.info())
        if uid is not None and self.source=='osm':
            raw=str(uid).split('/')[-1].lstrip('nw')
            if raw.isdigit() and 0<int(raw)<9007199254740992:
                row['id']=('n' if geo.geom_type=='Point' else 'w')+raw
        self.features.append(row)
        self.mark()
    def vector(self,geom,props,uid,role=None,crs='EPSG:4326'):
        if geom is None or geom.is_empty:return
        if crs not in ('tile','local'):
            if crs!='EPSG:4326':geom=transform(transformer(str(crs)).transform,geom)
            if not self.intersects(geom.bounds):return
            geom=transform(self.to_local,geom)
        if not self.mask.intersects(geom):return
        p={str(k).lower():v for k,v in props.items() if v is not None}
        if p.get('building')=='no' or p.get('access')=='no' and p.get('highway'):return
        if self.source=='osm' and geom.geom_type=='Point' and any(k in p for k in
                ('traffic_sign','crossing','highway','railway','barrier','road_marking','traffic_signals')):
            self.feature(geom,{k:clean(v,160) for k,v in p.items() if len(k)<=60 and not k.startswith(('source','fixme','note','description','contact','addr'))},uid)
        if p.get('building') or role=='buildings':
            for i,poly in enumerate(parts(geom,'Polygon')):
                self.building(poly,f'{uid}-{i}',p,p.get('height') or p.get('hauteur') or p.get('height_roof') or p.get('measuredheight'),self.detail if self.source in ('plateau','paris-bati','ca-vancouver') else self.detail or 1.)
        elif p.get('highway') or p.get('railway') or role in ('roads','rail','bridges','tunnels'):
            if role=='rail':p.setdefault('railway','rail')
            if role=='bridges':p['bridge']='yes'
            if role=='tunnels':p['tunnel']='yes'
            for ln in parts(geom,'LineString'):self.line(ln,p,uid)
            if role in ('roads','rail','bridges','tunnels'):
                for polygon in parts(geom,'Polygon'):self.surface(polygon,p,uid,role)
        elif role=='places' or (p.get('amenity') or p.get('shop') or p.get('place')) and p.get('name'):
            if len(self.places)<3500:
                mid=geom.representative_point()
                self.places.append(dict(geo=self.to_geo(mid.x,mid.y),name=clean(p.get('name')),kind=clean(p.get('shop') or p.get('amenity') or p.get('place') or 'place'),**self.info()))
                self.mark()
        else:
            tags={k:clean(p[k]) for k in ['natural','landuse','leisure','landcover','surface','waterway','height','width','name','boundary','admin_level'] if p.get(k)}
            if role=='vegetation':tags.setdefault('natural','tree' if geom.geom_type=='Point' else 'wood')
            if role=='land' and not tags.get('landuse'):tags['landuse']='residential' if 'urban' in str(uid) else 'grass'
            if role=='water':tags.setdefault('natural','water')
            if role=='coast':tags['natural']='coastline'
            if role=='boundaries':tags['boundary']='administrative'
            if tags:self.feature(geom,tags)
