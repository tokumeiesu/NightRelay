"""Near-patch, source-attributed RPC wall/roof reprojection.

XYZ is patch-local east, south, WGS84 ellipsoid metres. The heights only
register pixels to the reference building. They never move the building's
physics or replace a registered facade/roof.
"""
from contextlib import ExitStack
from pathlib import Path
import itertools
import math
import time
import numpy as np
import rasterio
from rasterio.features import rasterize
from rasterio.transform import RPCTransformer
from shapely import Polygon
from shapely.ops import triangulate
from satellite_rpc import _sample
from rpc_wall_detail import localized
from rpc_texture import combine
from rpc_registration import align as align_texture, LIMIT as ALIGN_LIMIT
from rpc_single import align_height, restrained_stretch, stretch_quality
from rpc_semantics import ROOF, WALL, eligible as semantic_ok, confirmed as semantic_confirmed

SIDE = 1024
TILE = 64
PIX = TILE-4
MAX_FACES = 128
MAX_OBJECTS = 512
MAX_TRI = 8000
ZGRID = 768
FRACTION = (np.arange(PIX)+.5)/PIX
U,V = np.meshgrid(FRACTION,1-FRACTION)
OFFSETS = (-.8,-.4,0.,.4,.8)

def roof_mesh(row, fit):
    """Same roof surface and edge order used by the client. z is relative to eaves."""
    ring=np.array(row['ring'],float); h=row['height']
    if row.get('roofMesh'):
        q=row['roofMesh']
        return q['rise'],np.array(q['faces'],float),[np.array(p) for p in q['profiles']]
    if row.get('pyramid',0)>0:
        rise=row['pyramid']; center=np.mean(ring,axis=0)
        faces=[[[*a,0.],[*b,0.],[*center,rise]] for a,b in zip(ring,np.roll(ring,-1,axis=0))]
        return rise,np.array(faces),[np.array([[0.,0.],[1.,0.]])]*len(ring)
    tri=ring[np.array(row['triangles'],int).reshape(-1,3)]
    # Do not project an aerial-only guessed ridge. RPC fit can be safely
    # registered only against the exact mesh later produced by decorate().
    kind=fit.get('kind')
    if kind and fit.get('method') in ('rpc-estimate','lidar-fit'):
        rise=fit['rise']; ang=math.radians(fit['direction'])
        ax=np.array([math.sin(ang),-math.cos(ang)])
        ay=np.array([-ax[1],ax[0]])
        l,r=np.min(ring@ax),np.max(ring@ax); b,t=np.min(ring@ay),np.max(ring@ay)
        if min(r-l,t-b)>1e-6:
            planes=[lambda p:(p@ay-b)/(t-b)] if kind=='skillion' else [
                lambda p:2*(p@ay-b)/(t-b),lambda p:2*(t-p@ay)/(t-b)]
            if kind=='hipped':
                run=min(r-l,t-b)/2
                planes += [lambda p:(p@ax-l)/run,lambda p:(r-p@ax)/run]
            def at(p):return float(np.clip(min(f(p) for f in planes),0,1))*rise
            def clip(poly,fun):
                out=[]
                for a,c in zip(poly,np.roll(poly,-1,axis=0)):
                    d,e=fun(a),fun(c)
                    if d>=-1e-9:out.append(a)
                    if (d>1e-9 and e< -1e-9) or (d< -1e-9 and e>1e-9):
                        out.append(a+(c-a)*(d/(d-e)))
                return np.array(out)
            faces=[]
            for parent in tri:
                for i,f in enumerate(planes):
                    poly=parent
                    for j,g in enumerate(planes):
                        if i!=j and len(poly)>=3:poly=clip(poly,lambda p:g(p)-f(p))
                    for m in range(1,len(poly)-1):
                        a,c,d=poly[[0,m,m+1]]
                        if abs(det(c-a,d-a))>1e-18:
                            faces.append([(*v,at(v)) for v in (a,c,d)])
            if not faces or len(faces)>256:return None
            prof=[]
            for a,c in zip(ring,np.roll(ring,-1,axis=0)):
                ts={0.,1.}
                for f,g in itertools.combinations(planes,2):
                    d,e=f(a)-g(a),f(c)-g(c)
                    if d*e<0:
                        t0=d/(d-e)
                        if 1e-9<t0<1-1e-9:ts.add(t0)
                prof.append(np.array([(s,at(a+s*(c-a))) for s in sorted(ts)]))
            return rise,np.asarray(faces),prof
    if kind:
        return None # A different roof may replace the flat one. Do not misassign.
    return 0.,np.dstack((tri,np.zeros(tri.shape[:2]))),[np.array([[0.,0.],[1.,0.]])]*len(ring)

def det(a,b):
    return a[...,0]*b[...,1]-a[...,1]*b[...,0]

def roof_z(faces, xy, owners=None):
    z=np.full(xy.shape[:-1],np.nan)
    idmap=np.full(xy.shape[:-1],-2,'i4') if owners is not None else None
    for j,(a,b,c) in enumerate(faces):
        ba,ca=b[:2]-a[:2],c[:2]-a[:2]; d=det(ba,ca)
        if abs(d)<1e-12:continue
        p=xy-a[:2]; u=det(p,ca)/d; v=det(ba,p)/d
        take=(u>=-1e-8)&(v>=-1e-8)&(u+v<=1.+1e-8)
        z[take]=a[2]+u[take]*(b[2]-a[2])+v[take]*(c[2]-a[2])
        if idmap is not None:idmap[take]=owners[j]
    return z if idmap is None else (z,idmap)

def ring_key(ring):
    return tuple(sorted((round(a,6),round(b,6)) for a,b in ring))

def wall_points(a,b,profile,base,eave,s=U,t=V):
    xy=a+s[...,None]*(b-a)
    z=base+t*(eave+np.interp(s,profile[:,0],profile[:,1])-base)
    return np.concatenate((xy,z[...,None]),axis=-1)

def walls(ring,profiles,base,eave):
    for a,b,profile in zip(ring,np.roll(ring,-1,axis=0),profiles):
        u=profile[:,0]; xy=a+u[:,None]*(b-a)
        bot=np.column_stack((xy,np.full(len(u),base)))
        top=np.column_stack((xy,eave+profile[:,1]))
        yield np.asarray([[bot[i],bot[i+1],top[i+1]] for i in range(len(u)-1)]+
                         [[bot[i],top[i+1],top[i]] for i in range(len(u)-1)])

def project(pr,req,xyz):
    a=np.asarray(xyz,float)
    lon=(req['x']+a[...,0])*360/131072-180
    lat=np.degrees(np.arctan(np.sinh(np.pi*(1-2*(req['y']+a[...,1])/131072))))
    r,c=pr.rowcol(lon.ravel(),lat.ravel(),zs=a[...,2].ravel(),op=np.positive)
    return (np.array([c,r],dtype=float).T-.5).reshape((*a.shape[:-1],2))

def raster(pts,z,owner,Z,I):
    """Higher points along a down-looking RPC ray are foreground."""
    if not np.isfinite(pts).all():return
    a,b,c=pts; d=det(b-a,c-a)
    if abs(d)<.005:return
    ll=np.maximum(0,np.ceil(pts.min(0))).astype(int)
    hh=np.minimum([Z.shape[1]-1,Z.shape[0]-1],np.floor(pts.max(0))).astype(int)
    if np.any(hh<ll):return
    ys,xs=np.ogrid[ll[1]:hh[1]+1,ll[0]:hh[0]+1]
    x,y=xs-a[0],ys-a[1]
    u=(x*(c[1]-a[1])-y*(c[0]-a[0]))/d
    v=((b[0]-a[0])*y-(b[1]-a[1])*x)/d
    val=z[0]+u*(z[1]-z[0])+v*(z[2]-z[0])
    win=np.s_[ll[1]:hh[1]+1,ll[0]:hh[0]+1]
    rout,zid=Z[win],I[win]
    close=(u>=-1e-6)&(v>=-1e-6)&(u+v<=1.000001)
    inside=close&(val>rout+1e-4)
    # Tie across separate faces is ambiguous, never transfer a colour across it.
    tie=close&(abs(val-rout)<=1e-4)&(zid!=owner)
    zid[tie]=-1
    rout[inside]=val[inside]
    zid[inside]=owner

def scene(req,fits,elevation,levels,foreground=(),single=None):
    low,high=levels[0],levels[-1]; step=levels[1]-low; span=req['span']
    N=128; ez=elevation[::4,::4]
    remaining_align=32
    y,x=np.mgrid[:N,:N]
    xy=(np.stack((x,y),-1)+.5)/N
    meshes=[]; semantics=[]; face_id=0
    keys=set(); exclusions=[]
    def add(tri, ident=-1):
        if len(tri):meshes.append((tri,ident))
    for j,(row,fit) in enumerate(zip(req['rows'],fits)):
        ring=np.asarray(row['ring'],float)
        polygon=Polygon(ring); keys.add(ring_key(ring))
        if not polygon.is_valid or polygon.area*span**2<6.:continue
        exclusions.append(polygon)
        if req.get('evidencePolicy')=='photo-first-v1' and row.get('heightInferred'):
            # A footprint with a nominal/floor-based height is an occlusion
            # search prior only. Good-looking pixels, or a single outline
            # match, do not grant it a visual shell.
            add_blocker(polygon,low,high,add)
            continue
        anchor=None
        if single is not None:
            anchor,pr,rgb,mask,labels,area=single
            if area is not None:
                origin,radius=area
                if np.max(np.linalg.norm(ring-origin[None,:],axis=1))*span>radius:
                    add_blocker(polygon,low,high,add)
                    continue
            if row.get('heightInferred'):
                got=None
                if (row.get('mappedFootprint') and not row.get('roofMesh') and
                        not row.get('pyramid') and remaining_align>0):
                    remaining_align-=1
                    got=align_height(ring,span,anchor,high,pr,rgb,mask,
                        lambda camera,xy:project(camera,req,xy),_sample,labels)
                if got is None:
                    add_blocker(polygon,low,high,add)
                    continue
                fit['inferredHeight']=got
                # Keep the roof in the same shape both when registering the
                # source pixels and in the renderer (no optical simulated ridge).
                for field in ('kind','rise','direction','method','roofObjects','roofObjectEvidence'):
                    fit.pop(field,None)
                row={**row,'height':got}
        matched_geometry=roof_mesh(row,fit)
        geometry=matched_geometry or roof_mesh(row,{})
        if geometry is None:
            add_blocker(polygon,low,high,add)
            continue
        rise,roof,profiles=geometry
        roof=roof.copy(); h=row['height']
        x0,y0,x1,y1=polygon.bounds
        box=np.array([x0,y0,x1,y1])
        # Crop the search to the footprint. The nominal budget assumes many small roofs.
        lo=np.maximum(0,np.floor(box[:2]*N).astype(int)-5)
        hi=np.minimum(N,np.ceil(box[2:]*N).astype(int)+5)
        ix=np.s_[lo[1]:hi[1],lo[0]:hi[0]]
        xys=xy[ix]; heights=ez[ix]
        projected=roof_z(roof,xys)
        interior=projected+h-rise
        usable=np.isfinite(interior)&np.isfinite(heights)
        surface=len(heights[usable])
        base=float(np.median((heights-interior)[usable])) if surface else low
        residual=np.abs((heights-interior)[usable]-base)
        registered=surface>=8 and surface>.42*np.isfinite(interior).sum() and np.quantile(residual,.75)<=max(.9,step*.85)
        if registered:
            registered=low-2<=base and base+h<=high+2
        dx=(xys[...,0]>=x0-.08)&(xys[...,0]<=x1+.08)&(xys[...,1]>=y0-.08)&(xys[...,1]<=y1+.08)
        ground=heights[dx&~np.isfinite(interior)&np.isfinite(heights)]
        ground_ties=abs(ground-base)<=max(1.45,step*.8)
        walls_supported=registered and ground_ties.sum()>=8 and ground_ties.mean()>.24 if ground.size else False
        if anchor is not None:
            # Ground ellipsoid tie is independently validated against the
            # renderer's foundation; no values from the game's DEM are mixed in.
            registered=low<=anchor and anchor+h<=high+.25
            walls_supported=registered
            base=anchor
        if not registered:
            # An unregistered neighbor still occludes. Never invent an image on it.
            add_blocker(polygon,low,high,add)
            continue
        eave=base+h-rise
        roof[:,:,2]+=eave
        # Give each distinct roof plane an identity, merging only truly coplanar
        # triangles. A ridge cannot borrow the opposing slope's image pixels.
        owners=[]
        planes={}
        for k,(a,b,c) in enumerate(roof):
            n=np.cross(b-a,c-a)
            if abs(n[2])<1.e-12:
                owners.append(-1); continue
            n=n/n[2]
            key=tuple(np.round([n[0],n[1],float(a@n)],4))
            if key not in planes:
                face_id+=1; planes[key]=face_id
            face=planes[key]
            owners.append(face);add(roof[k:k+1],face)
        part_evidence=fit.get('roofObjectEvidence')=='rpc-stereo-relative-protrusions'
        if part_evidence and rise==0.:
            # These observed obstructions get a separate solid. Roof texels
            # behind them must not accidentally use a raised object's colour.
            for xmid,ymid,w,d,hpart,*_ in fit['roofObjects']:
                dx,dy=w/(2*span),d/(2*span)
                add_blocker(Polygon([(xmid-dx,ymid-dy),(xmid+dx,ymid-dy),
                    (xmid+dx,ymid+dy),(xmid-dx,ymid+dy)]),eave,eave+hpart,add)
        if (not req.get('roofProtected') and
            (not fit.get('roofObjects') or part_evidence) and matched_geometry is not None):
            sem={'row':j,'edge':-1,'owners':owners,'roof':roof,'box':box,'base':base}
            semantics.append(sem)
        for k,tri in enumerate(walls(ring,profiles,base,eave)):
            face_id+=1; add(tri,face_id)
            a,b=ring[k],ring[(k+1)%len(ring)]
            if walls_supported and matched_geometry is not None and k not in row.get('registered',[]) and (np.linalg.norm(a-b)*span)>=3. and h-rise>=2.5:
                semantics.append({'row':j,'edge':k,'id':face_id,'a':a,'b':b,
                    'base':base,'eave':eave,'profile':profiles[k]})
    for ar in req.get('masks',[]):
        if ring_key(ar) in keys:continue
        keys.add(ring_key(ar))
        if len(keys)>MAX_OBJECTS:
            raise ValueError('occlusion geometry budget')
        p=Polygon(ar)
        if p.is_valid and p.area>=1e-6:
            exclusions.append(p)
            add_blocker(p,low,high,add)
    if not semantics or not meshes:return None
    # Independent multi-view silhouettes occlude but do not supply texture
    # to a building face. Bound the additional raster work per patch.
    if sum(len(t) for t,_ in meshes)+sum(len(t) for t in foreground)<=MAX_TRI:
        for tri in foreground:add(tri,-1)
    if sum(len(t) for t,_ in meshes)>MAX_TRI:
        raise ValueError('occlusion triangle budget')
    if exclusions:
        geom=[(p,1) for p in exclusions]
        # Conservative convex masks drop stereo posts inside buildings, so measured
        # roof samples do not obscure their own modeled surfaces.
        blocked=rasterize(geom,out_shape=(N,N),transform=rasterio.Affine.scale(1/N),fill=0,dtype='uint8')
    else:blocked=np.zeros_like(ez)
    good=np.isfinite(ez)&(blocked==0)
    return meshes,semantics,np.column_stack((xy[good],ez[good]))

def add_blocker(p,low,high,add):
    ring=np.array(p.exterior.coords[:-1])
    if len(ring)>32:
        ring=np.array(p.convex_hull.exterior.coords[:-1]); p=Polygon(ring)
        if len(ring)>32:
            ring=np.array(p.envelope.exterior.coords[:-1]); p=Polygon(ring)
    faces=[np.column_stack((np.array(t.exterior.coords)[:3],np.full(3,high))) for t in triangulate(p)
           if p.covers(t)]
    add(np.asarray(faces))
    for t in walls(ring,[np.array([[0,0],[1,0]])]*len(ring),low,high):add(t)

class View:
    def __init__(self,tr,rgb,mask,req,geometries,posts,level,semantics=None,bounded=False):
        self.tr,self.rgb,self.mask,self.req=tr,rgb,mask,req
        self.semantics=semantics
        self.semantic_label=None
        self.bounded=bounded
        self.scale=min(1.,ZGRID/max(mask.shape))
        h,w=np.ceil(np.asarray(mask.shape)*self.scale).astype(int)
        self.z=np.full((h,w),-np.inf,'f4'); self.ids=np.full((h,w),-1,'i4')
        self.level=level
        def screen(p):return (p+.5)*self.scale-.5
        geometry=np.concatenate([t for t,_ in geometries])
        im=screen(self.project(geometry))
        im=np.where(np.isfinite(im),im,-1.e7)
        mn=np.clip(np.min(im,1),0,[w,h]);mx=np.clip(np.max(im,1),0,[w,h])
        if np.prod(np.ceil(mx-mn)+1,axis=1).sum()>8_000_000:
            raise ValueError('occlusion pixel budget')
        pos=0
        for triangles,identity in geometries:
            for k,t in enumerate(triangles):raster(im[pos+k],t[:,2],identity,self.z,self.ids)
            pos+=len(triangles)
        if len(posts):
            xy=screen(self.project(posts))
            dz=posts[:,2]-.65 # tolerance for noisy ground posts / near foundations
            valid=np.isfinite(xy).all(1)
            xx,yy=np.rint(xy[valid]).astype(int).T; dz=dz[valid]
            # Small splats detect unmodelled foreground, not a new surface.
            for dx,dy in itertools.product((-1,0,1),repeat=2):
                x,y=xx+dx,yy+dy
                ok=(x>=0)&(x<w)&(y>=0)&(y<h)
                oz=self.z[y[ok],x[ok]]; a=dz[ok]>oz
                self.ids[y[ok][a],x[ok][a]]=-1
                np.maximum.at(self.z,(y[ok],x[ok]),dz[ok])
    def project(self,xyz):
        return project(self.tr,self.req,xyz)
    def ray(self,xyz):
        # Differential camera-ray direction, in the local metric basis.
        q=np.array(xyz); e=1/self.req['span']
        pos=self.project(q+[[0,0,0],[e,0,0],[0,e,0],[0,0,1]])
        a,b,c=pos[1:]-pos[0]
        jac=np.column_stack((a,b))
        if not np.isfinite(pos).all() or abs(np.linalg.det(jac))<.05:return None
        return np.r_[-np.linalg.solve(jac,c),1.]
    def incidence(self,xyz,n):
        ray=self.ray(xyz)
        return 0. if ray is None else float(ray@n/np.linalg.norm(ray))
    def pull(self,xyz,face,tol=1.):
        finite=np.isfinite(xyz).all(-1)
        q=np.where(finite[...,None],xyz,(.5,.5,self.level))
        px=self.project(q)
        c,ok=self.observe(xyz,face,px,tol)
        return c,ok,px
    def observe(self,q,face,px,tol):
        ok=np.isfinite(px).all(-1)&np.isfinite(q).all(-1)
        if getattr(self,'bounded',False):
            ok&=restrained_stretch(q,px,self.req['span'])
        px=np.where(ok[...,None],px,-100.)
        x,y=px.transpose(2,0,1)
        c,v=_sample(self.rgb,self.mask,(x,y)); ok&=v
        h,w=self.ids.shape
        sx,sy=(x+.5)*self.scale-.5,(y+.5)*self.scale-.5
        ix,iy=np.floor(sx).astype(int),np.floor(sy).astype(int)
        ok&=(ix>=0)&(iy>=0)&(ix+1<w)&(iy+1<h)
        ix,iy=np.clip(ix,0,w-2),np.clip(iy,0,h-2)
        for dx,dy in ((0,0),(1,0),(0,1),(1,1)):
            ok&=(self.ids[iy+dy,ix+dx]==face)&(np.abs(self.z[iy+dy,ix+dx]-q[...,2])<=tol)
        labels=getattr(self,'semantics',None)
        if labels is not None:
            xx=np.floor(x).astype('i4');yy=np.floor(y).astype('i4')
            for dx,dy in ((0,0),(1,0),(0,1),(1,1)):
                ok&=semantic_ok(labels,self.semantic_label,xx+dx,yy+dy)
        return c,ok


    def _texture_footprint(self,cell,span,hat,owner):
        # RGB and the bounded visibility grid are often different
        # resolutions. Map native-pixel supports rather than just their
        # query center. Rounding outward makes a tie conservative.
        margin=.75
        lo=np.floor((cell+.5-margin)*self.scale-.5).astype('i4')
        hi=np.ceil((cell+.5+span+margin)*self.scale-.5).astype('i4')
        width=np.array(self.ids.shape[::-1],'i4')
        safe=np.all((lo>=0)&(hi<width),axis=1)
        lo=np.clip(lo,0,width-1);hi=np.clip(hi,0,width-1)
        sx,sy=np.max(hi-lo,axis=0)+1
        for j,i in itertools.product(range(sy),range(sx)):
            iy=np.minimum(lo[:,1]+j,hi[:,1])
            ix=np.minimum(lo[:,0]+i,hi[:,0])
            safe&=(self.ids[iy,ix]==owner)&(np.abs(self.z[iy,ix]-hat)<=2.4)
        return safe

    def texture_pulls(self,xyz,face,pull):
        """Prevent native bilinear RGB footprints from taking another surface."""
        rgb,ok,px,inc,number,strength,single=pull
        at=np.nonzero(ok)
        if not len(at[0]):return pull
        p=px[at];cells=np.floor(p).astype('i4')
        heights=xyz[at][:,2]
        ids=face[at] if isinstance(face,np.ndarray) else face
        clean=self._texture_footprint(cells,1,heights,ids)
        if clean.all():return pull
        edge=~clean; cells=cells[edge]
        heights=heights[edge]
        if isinstance(ids,np.ndarray):ids=ids[edge]
        fraction=p[edge]-cells
        remaining=np.zeros(len(cells))
        value=np.zeros((len(cells),3))
        for x,y in itertools.product(range(2),repeat=2):
            tap=cells+[x,y]
            allowed=self._texture_footprint(tap,0,heights,ids)
            ax,ay=fraction.T
            mass=(ax if x else 1-ax)*(ay if y else 1-ay)*allowed
            remaining+=mass
            # observe() has already validated all four native image taps.
            value+=self.rgb[tap[:,1],tap[:,0]]*mass[:,None]
        # Keep a limited, well-supported sliver of the same observed
        # face. A strongly contaminated sample has to use another view
        # or report the point as unobserved.
        keep=remaining>=.55
        out=rgb.copy();valid=ok.copy()
        drop=tuple(a[edge][~keep] for a in at)
        take=tuple(a[edge][keep] for a in at)
        valid[drop]=False
        out[take]=value[keep]/remaining[keep,None]
        return out,valid,px,inc,number,strength,single


def texture_inputs(cams,xyz,face,pulls):
    return [cams[p[4]].texture_pulls(xyz,face,p) for p in pulls]


def source_pixels(points):
    # Visible coordinates are in 128..2048 px chips. Equal 1-D integer keys
    # preserve the native uniqueness check without sorting structured rows.
    x,y=np.rint(points).astype(np.int64).T
    return np.unique((y<<12)|x).size

def matches(views,xyz,face,incidence,inside,independent=None):
    """Photometric residual for geometry search; never write this RGB to the atlas."""
    pulls=[]
    area=int(inside.sum())
    for number,(view,cos) in enumerate(zip(views,incidence)):
        if cos<.20:continue
        rgb,ok,px=view.pull(xyz,face,2.4)
        ok&=inside
        if ok.sum()<.21*area:continue
        # Projected footprint must carry native image information at useful
        # incidence and resolution, even for a one-view-only assignment.
        pts=px[ok]
        small=float(np.linalg.eigvalsh(np.cov(pts.T))[0])
        pixels=source_pixels(pts)
        if small<1.4 or pixels<18:continue
        exposed=rgb.mean(-1)
        good=(exposed>9)&(exposed<248)
        strength=(.45+cos)*min(1.,math.sqrt(small)/8)*(.6+.4*ok.mean())
        single=cos>=.30 and small>=2.8 and pixels>=32 and (good&ok).sum()>.82*ok.sum()
        pulls.append((rgb,ok,px,cos,number,strength,single))
    best=np.full(inside.shape,1.e6); rgb=np.zeros((*inside.shape,3))
    chosen=np.zeros(inside.shape,'u1')
    for i,(a,aa,px,wa,va,_,_) in enumerate(pulls):
        for b,bb,py,wb,vb,_,_ in pulls[:i]:
            if independent is not None and not independent[va,vb]:continue
            both=aa&bb&inside
            if both.sum()<.30*area:continue
            if min(source_pixels(px[both]),source_pixels(py[both]))<18:continue
            shift=float(np.clip(np.median((a[both]-b[both]).mean(1)),-18,18))
            delta=np.max(abs(a-b-shift),axis=-1)
            fuse=both&(delta<29)
            better=fuse&(delta<best)
            best[better]=delta[better]
            rgb[better]=((a[better]-shift/2)*wa+(b[better]+shift/2)*wb)/(wa+wb)
            chosen[better]=(1<<va)|(1<<vb)
    paired=chosen>0
    quality=float(np.median(best[paired])) if paired.any() else 1.e6
    # Keep any third corroborating source too. The closest pair seeds robust
    # selection; a third is never allowed to pull two agreeing sources away.
    for c,ok,_,cos,number,_,_ in pulls:
        overlap=paired&ok&((chosen&(1<<number))==0)
        if independent is not None:
            prohibited=sum(1<<i for i,eligible in enumerate(independent[number]) if not eligible)
            overlap&=(chosen&prohibited)==0
        if overlap.sum()<.26*area:continue
        shift=float(np.clip(np.median((c[overlap]-rgb[overlap]).mean(1)),-15,15))
        corroborates=overlap&(np.max(abs(c-rgb-shift),axis=-1)<21)
        weight=min(.8,cos)
        rgb[corroborates]=(2.*rgb[corroborates]+weight*(c[corroborates]-shift))/(2.+weight)
        chosen[corroborates]|=1<<number
    # A single well-established view can be the only view of a face or
    # patch of a face. If overlapping views contradict one another without
    # a resolution/incidence winner, leave that texel unobserved.
    for c,ok,_,_,number,strength,single in sorted(pulls,key=lambda q:q[-2],reverse=True):
        if not single:continue
        wins=ok&(chosen==0)
        for other_rgb,other,_,_,v,score,qualified in pulls:
            if v!=number and qualified and score*1.40>=strength:
                if independent is not None and not independent[number,v]:
                    wins&=~other|(np.max(abs(c-other_rgb),axis=-1)<=12.)
                else:
                    wins&=~other
        rgb[wins]=c[wins]
        chosen[wins]=1<<number
    valid=chosen>0
    if not pulls:return None
    return np.clip(rgb,0,255),valid,best,quality,chosen,paired,pulls

def partial_rectification(cams,xyz,identity,facing,inside,span):
    # Calibrated projection on an existing, registered wall, never a
    # texture guessed from a nearby face. Weak candidates don't replace
    # stronger ones or relax the exact z-buffer/semantic/tap requirements.
    options=[]
    for number,(view,inc) in enumerate(zip(cams,facing)):
        if inc<.14:continue
        # Retain the exact same native four-tap visibility check; only its
        # separate sampling anisotropy rule is locally widened below.
        prev=view.bounded
        try:
            view.bounded=False
            rgb,ok,px=view.pull(xyz,identity,2.4)
        finally:
            view.bounded=prev
        minor,ratio,good=stretch_quality(xyz,px,span)
        light=rgb.mean(-1)
        ok&=inside&good&(minor>=.30)&(ratio<=7.5)&(light>8.)&(light<249.)
        if ok.sum()<.28*inside.sum():continue
        pts=px[ok]
        if source_pixels(pts)<20 or float(np.linalg.eigvalsh(np.cov(pts.T))[0])<.92:continue
        pull=view.texture_pulls(xyz,identity,(rgb,ok,px,inc,number,1.,True))
        if pull[1].sum()<.28*inside.sum() or source_pixels(px[pull[1]])<20:continue
        quality=float((minor[pull[1]].mean()**.4)*math.sqrt(inc)*pull[1].mean())
        options.append((quality,pull,ratio))
    if not options:return None
    # Use one reference camera per partial face. Do not splice disjoint or
    # temporally conflicting weak photographs, even if both passed visibility.
    options.sort(key=lambda q:-q[0])
    _,(rgb,valid,px,_,number,_,_),ratio=options[0]
    for _,(other,seen,*_),_ in options[1:]:
        common=seen&valid
        if common.sum()>=.24*inside.sum():
            delta=(rgb[common]-other[common])
            bias=np.clip(np.median(delta.mean(1)),-16.,16.)
            if np.median(np.max(abs(delta-bias),axis=1))>37:return None
    return rgb,valid,valid.astype('u1')*(1<<number),px,number,round(max(1.,float(ratio[valid].max())),3)


def relief_gain(a,b):
    # Require a clear improvement on the *same* texels, texture variation,
    # and contiguous support. A flat colour cannot prove a dent or protrusion.
    core=(U>.17)&(U<.83)&(V>.17)&(V<.83)
    common=a[5]&b[5]&core
    if common.sum()<.73*core.sum():return -1.
    if np.std(a[0][common].mean(1))<11:return -1.
    delta=(a[2]-b[2])[common]
    if np.mean(delta>.7)<.64:return -1.
    return float(np.median(delta))

def mask64(valid,inside):
    out=0
    for y in range(8):
        for x in range(8):
            a=np.s_[y*PIX//8:(y+1)*PIX//8,x*PIX//8:(x+1)*PIX//8]
            if np.count_nonzero(valid[a])>=max(1,np.count_nonzero(inside[a])*.6):
                out|=1<<(y*8+x)
    return f'{out:016x}'

def pack_pixels(rgb,valid,fallback):
    # Unknown pixels keep the preexisting fallback tint and conventional
    # roughness. No "photo" copies from an opposite side or nearby building.
    buf=np.broadcast_to(fallback,(PIX,PIX,3)).astype(float).copy()
    buf[valid]=rgb[valid]
    grey=rgb.mean(-1)
    pairx=valid[:,1:]&valid[:,:-1]; pairy=valid[1:,:]&valid[:-1,:]
    v=np.r_[np.abs(np.diff(grey,axis=1))[pairx],np.abs(np.diff(grey,axis=0))[pairy]]
    cue=float(np.clip(.70+np.percentile(v,70)/70,.70,.94)) if len(v) else .88
    rough=np.full(valid.shape,.88);rough[valid]=cue
    rgba=np.dstack((np.clip(buf,0,255),rough*255)).astype('u1')
    return np.pad(rgba,((2,2),(2,2),(0,0)),mode='edge'),round(cue,3)

def rgbhex(value,default):
    if not isinstance(value,str) or len(value)!=7 or value[0]!='#':return default
    try:return tuple(bytes.fromhex(value[1:]))
    except ValueError:return default

def bind(req,fits,elevation,cameras,folder,foreground=()):
    """Output photo-derived pixels and an explicit support mask per assigned face."""
    if req.get('maskOverflow') or not req['rows'] or cameras is None:return 0,0
    views,levels=cameras[:2]
    mono=cameras[2] if len(cameras)==3 else None
    single=mono.get('ground') if mono is not None else None
    if mono is not None:
        if len(views)!=1 or type(single) not in (int,float) or not math.isfinite(single):return 0,0
        area=None
        if 'center' in mono or 'radiusM' in mono:
            c=np.asarray(mono.get('center'),dtype=float);r=mono.get('radiusM')
            if c.shape!=(2,) or not np.isfinite(c).all() or type(r) not in (int,float) or not 10<=r<=500:return 0,0
            area=c,r
        rpc,rgb,mask=views[0][:3]
        with RPCTransformer(rpc) as tr:
            sc=scene(req,fits,elevation,levels,foreground,(single,tr,rgb,mask,views[0][3] if len(views[0])>3 else None,area))
    else:
        sc=scene(req,fits,elevation,levels,foreground)
    if not sc:return 0,0
    geometry,sides,posts=sc
    atlas=np.zeros((SIDE,SIDE,4),'u1')
    count=wall_count=roof_count=0
    depth_budget=18;depth_spent=0.;align_budget=ALIGN_LIMIT;rect_budget=256
    started=time.monotonic()
    with ExitStack() as es:
        cams=[View(es.enter_context(RPCTransformer(v[0])),v[1],v[2],req,geometry,posts,levels[0],
                   semantics=v[3] if len(v)>3 else None,bounded=single is not None) for v in views]
        # Roofs and walls share a fixed memory budget but use separate semantic bindings.
        # Prefer all strong roof/wall bindings before spending spare slots
        # and time on partial faces in a dense city patch.
        deferred=[]
        for f,late in itertools.chain(((q,False) for q in sides),((q,True) for q in deferred)):
            if count>=MAX_FACES:break
            if time.monotonic()-started-depth_spent>8:
                # Keep the verified atlas already bound before the quota.
                # A dense set of candidate walls must not erase it.
                break
            i=f['row']; j=f['edge']; row=req['rows'][i]; r=fits[i]
            if j<0:
                box=f['box']; uv=box[:2]+np.stack((U,1-V),-1)*(box[2:]-box[:2])
                z,identity=roof_z(f['roof'],uv,f['owners'])
                xyz=np.dstack((uv,z)); inside=np.isfinite(z)
                facing=[1.]*len(cams); d=0.
                if inside.sum()<.15*inside.size:continue
            else:
                a,b=f['a'],f['b']; edge=b-a
                if abs(np.linalg.norm(edge))<1.e-8:continue
                normal=np.r_[edge[1],-edge[0],0.]/np.linalg.norm(edge)
                # ensure outward winding even when a valid source has reversed its ring
                ring=np.asarray(row['ring'])
                if np.sum(det(ring,np.roll(ring,-1,0)))<0:normal=-normal
                xyz=wall_points(a,b,f['profile'],f['base'],f['eave'])
                facing=[c.incidence(xyz[PIX//2,PIX//2],normal) for c in cams]
                if max(facing,default=0.)<.14:continue
                inside=np.ones(U.shape,dtype=bool);d=0.;identity=f['id']
            for cam in cams:cam.semantic_label=ROOF if j<0 else WALL
            # Independent geometry confirmation and independent texture
            # telemetry use the same local angle floor as the height sweep.
            # Near-duplicate exposures can still safely supply colour in a
            # gap, but cannot certify each other's depth or inflate counts.
            independent=None
            if len(cams)>1 and all(isinstance(camera,View) for camera in cams):
                point=xyz[PIX//2,PIX//2]
                rays=[c.ray(point) for c in cams]
                threshold=.80*req['span']/(128.*(levels[-1]-levels[0]))
                independent=np.asarray([[a is not None and b is not None and
                    np.linalg.norm(a-b)>=threshold for b in rays] for a in rays])
            best=None if late else matches(cams,xyz,identity,facing,inside,independent)
            if best is None and j<0:continue
            flat_best=best;photo_xyz=xyz
            detail={}
            if (best is not None and depth_budget>0 and depth_spent<1.4 and j>=0 and row['height']>=6. and np.linalg.norm(edge)*req['span']>=7. and
                len(f['profile'])==2 and abs(f['profile'][0,1]-f['profile'][1,1])<.001 and
                sum(t>=.3 for t in facing)>=2 and not r.get('edgeColors')):
                depth_budget-=1
                tick=time.monotonic()
                estimate=localized(cams,xyz,identity,facing,normal,req['span'],U,V,independent)
                depth_spent+=time.monotonic()-tick
                if estimate is not None:
                    proposed,moved=estimate
                    fused=matches(cams,moved,identity,facing,inside,independent)
                    if fused is not None and fused[1].sum()>=.92*best[1].sum():
                        used=int(np.bitwise_or.reduce(fused[4].ravel()))
                        if (used&proposed['depthViews'])==proposed['depthViews']:
                            detail,best,photo_xyz=proposed,fused,moved
            if best is not None and not detail and j>=0 and row['height']>=5 and np.linalg.norm(edge)*req['span']>=5 and 2.5<best[3]<1.e5 and not r.get('edgeColors'):
                # Fit a smooth, bounded panel only when co-visible texture agrees
                # substantially better than the reference plane.
                h=(4*U*(1-U)*4*V*(1-V))[...,None]*normal
                gain=0.
                flat=best
                for off in OFFSETS:
                    if off==0.:continue
                    moved=xyz+off*h/[req['span'],req['span'],1]
                    try_result=matches(cams,moved,f['id'],facing,inside)
                    if try_result is not None:
                        g=relief_gain(flat,try_result)
                        if g>max(1.6,gain+.35) and try_result[3]<flat[3]*.75:
                            best,d,gain,photo_xyz=try_result,off,g,moved
            texture=texture_inputs(cams,photo_xyz,identity,best[6]) if best is not None else []
            rgb,valid,view_used,paired,ref,adjusted=combine(texture,inside,independent=independent)
            used=int(np.bitwise_or.reduce(view_used.ravel()))
            if detail and (used & detail['depthViews'])!=detail['depthViews']:
                detail,d={},0.
                best,photo_xyz=flat_best,xyz
                texture=texture_inputs(cams,photo_xyz,identity,best[6])
                rgb,valid,view_used,paired,ref,adjusted=combine(texture,inside,independent=independent)
            registration=None
            if align_budget>0 and ref and len(texture)>1:
                align_budget-=1
                revised,shifts=align_texture(cams,photo_xyz,identity,texture,ref)
                if any(s is not None for s in shifts):
                    revised=[cams[p[4]].texture_pulls(photo_xyz,identity,p) if shifts[p[4]] is not None else p for p in revised]
                    rr,vv,uu,pp,rf,aa=combine(revised,inside,ref,independent)
                    used=int(np.bitwise_or.reduce(uu.ravel()))
                    shifts=[s if used&(1<<i) else None for i,s in enumerate(shifts)]
                    if (rf==ref and vv.sum()>=.98*valid.sum() and pp.sum()>=.97*paired.sum() and
                            any(s is not None for s in shifts) and
                            (not detail or used&detail['depthViews']==detail['depthViews'])):
                        rgb,valid,view_used,paired,ref,adjusted=rr,vv,uu,pp,rf,aa
                        registration=shifts
            rectified=None
            if valid.sum()<.48*inside.sum():
                if j<0 or rect_budget<=0:continue
                if not late:
                    if len(deferred)<rect_budget:deferred.append(f)
                    continue
                rect_budget-=1
                rectified=partial_rectification(cams,xyz,identity,facing,inside,req['span'])
                if rectified is None:continue
                rgb,valid,view_used,rect_px,rect_index,ratio=rectified
                ref=rect_index+1; adjusted=0
                paired=np.zeros_like(valid)
                detail,d,registration={},0.,None
            tint=rgbhex(row.get('roofColor') or r.get('tone'),(119,117,113)) if j<0 else rgbhex(
                (r.get('edgeColors') or [None]*len(row['ring']))[j] or row.get('facadeColor'),(143,139,130))
            block,cue=pack_pixels(rgb,valid,tint)
            # The reported support is same-texel corroboration, not the
            # union over disjoint image regions across the whole facade.
            seen_count=np.zeros(view_used.shape,'u1')
            for k in range(len(cams)): seen_count+=(view_used&(1<<k))!=0
            entry={'slot':count,'coverage':round(valid.sum()/inside.sum(),3),
                   'mask':mask64(valid,inside),'roughnessHint':cue,'views':int(seen_count.max()),
                   'viewMask':int(np.bitwise_or.reduce(view_used.ravel())),
                   'viewMasks':[mask64((view_used&(1<<q))!=0,inside) for q in range(len(cams))],
                   'pairCoverage':round(paired.sum()/inside.sum(),3),
                   'textureReference':ref,'exposureAdjustedViews':adjusted}
            if rectified is not None:
                entry.update(rectification='calibrated-partial-v1',projectiveStretch=ratio)
            if single is not None:
                entry['groundEllipsoidM']=single
                if mono.get('groundMethod')=='roof-consensus':
                    entry['groundMethod']='roof-consensus'
                # In single-camera mode no subpixel registration shifts the
                # queried pixels. Report corroborating accepted texels only.
                if cams[0].semantics is not None:
                    pp=rect_px if rectified is not None else best[6][0][2]
                    xx,yy=np.floor(pp).astype('i4').transpose(2,0,1)
                    trusted=valid.copy()
                    for dx,dy in ((0,0),(1,0),(0,1),(1,1)):
                        trusted&=semantic_confirmed(cams[0].semantics,cams[0].semantic_label,xx+dx,yy+dy)
                    entry['semanticPixels']=int(trusted.sum())
            if registration is not None:entry['textureRegistrationPx']=registration
            x=count%(SIDE//TILE)*TILE;y=count//(SIDE//TILE)*TILE
            atlas[y:y+TILE,x:x+TILE]=block
            count+=1
            if j<0:
                entry['bounds']=[round(float(p),8) for p in f['box']]
                r['rpcRoof']=entry;roof_count+=1
            else:
                entry.update(detail);entry['relief']=d
                r.setdefault('rpcWalls',[None]*len(row['ring']))[j]=entry;wall_count+=1
    if count:
        with rasterio.open(Path(folder)/'rpc-faces.png','w',driver='PNG',width=SIDE,
                           height=SIDE,count=4,dtype='uint8',zlevel=6) as ds:
            ds.colorinterp=(rasterio.enums.ColorInterp.red,rasterio.enums.ColorInterp.green,
                            rasterio.enums.ColorInterp.blue,rasterio.enums.ColorInterp.alpha)
            ds.write(atlas.transpose(2,0,1))
    return wall_count,roof_count

