"""Reconstruct unclassified raised silhouettes from approved RPC stereo.

Each top cell is an independent height/RGB observation. Closing its sides is
a visual estimate. An actual building/road/ground mask always takes priority.
"""
import numpy as np

N=128
MAX_PARTS=16
MAX_CELLS=64
EVIDENCE='rpc-raised-silhouette'
def footprint_mask(blocked):
    return blocked.reshape(N,4,N,4).any(axis=(1,3))

def _components(a):
    pending=a.copy()
    for y,x in zip(*np.nonzero(pending)):
        if not pending[y,x]:continue
        todo=[(y,x)];pending[y,x]=False;part=[]
        while todo:
            j,i=todo.pop();part.append((j,i))
            for v,u in ((j+1,i),(j-1,i),(j,i+1),(j,i-1)):
                if 0<=v<N and 0<=u<N and pending[v,u]:
                    pending[v,u]=False
                    todo.append((v,u))
        yield part

def _ground(part,z,allowed,raised,pitch,step):
    jj,ii=np.array(part).T
    lim=(slice(max(0,jj.min()-9),min(N,jj.max()+10)),slice(max(0,ii.min()-9),min(N,ii.max()+10)))
    a,b=np.mgrid[lim[0].start:lim[0].stop,lim[1].start:lim[1].stop]
    center_x=float(np.mean(ii));center_y=float(np.mean(jj))
    xx=(b-center_x)*pitch;yy=(a-center_y)*pitch
    strip=allowed[lim]&~raised[lim]
    if strip.sum()<16:return None
    vals=z[lim]
    # Fit the confirmed low road/yard neighbourhood, not the object itself.
    q=float(np.median(vals[strip]))
    lo=strip&(abs(vals-q)<max(1.4,step*1.2))
    X=np.dstack((xx,yy,np.ones(xx.shape)))
    for _ in range(2):
        if lo.sum()<16:return None
        eq,_,rank,_=np.linalg.lstsq(X[lo],vals[lo],rcond=None)
        if rank!=3 or np.hypot(*eq[:2])>.25:return None
        err=abs(vals-X@eq)
        lo=strip&(err<=max(.55,step*.85))
    if lo.sum()<max(16,.60*strip.sum()):return None
    hits=[(lo&(xx*xs>pitch*.9)&(yy*ys>pitch*.9)).sum()
          for xs,ys in ((-1,-1),(-1,1),(1,-1),(1,1))]
    if sum(v>=3 for v in hits)<3:return None
    return lambda x,y:eq[0]*(x-center_x)*pitch+eq[1]*(y-center_y)*pitch+eq[2]

def _object(part,z,rgb,ground):
    cell=set(part)
    corners={}
    for j,i in part:
        value=(float(z[j,i]),rgb[j,i].astype(float))
        for y,x in ((j,i),(j,i+1),(j+1,i+1),(j+1,i)):
            corners.setdefault((y,x),[]).append(value)
    vertices=[];surface=[];shade=[];depth=[];tops={};sides={}
    center_y,center_x=np.mean(np.array(part)+.5,axis=0)
    def point(y,x,bottom=False):
        cache=sides if bottom else tops
        key=y,x
        if key in cache:return cache[key]
        values=corners[key]
        absolute=float(np.mean([a for a,_ in values]))
        base=ground(x-.5,y-.5)
        h=absolute-base
        # These samples are at native pixel corners. Side closure is
        # approximate and only top RGB is designated observed.
        col=np.mean([c for _,c in values],axis=0)*(.74 if bottom else 1.)
        cache[key]=len(vertices)
        # Connect the visual silhouette to its local ground without claiming
        # the photograph measured that lower side. Only the upper portion is
        # used as an occlusion guard in the other camera views.
        dx,dy=(center_x+.86*(x-center_x),center_y+.86*(y-center_y)) if bottom else (x,y)
        vertices.append([round(dx/N,7),round(dy/N,7),0. if bottom else round(h,2),*map(int,np.rint(col))])
        shade.append(not bottom)
        depth.append((dx/N,dy/N,base+(max(.45,.33*h) if bottom else h)))
        return cache[key]
    for j,i in sorted(part):
        path=[(j,i),(j,i+1),(j+1,i+1),(j+1,i)]
        ids=[point(*q) for q in path]
        a,b,c,d=ids
        surface.extend((a,c,b,a,d,c))  # clockwise UE roof
        for p,nxt,near in zip(path,path[1:]+path[:1],((j-1,i),(j,i+1),(j+1,i),(j,i-1))):
            if near in cell:continue
            a,b=point(*p),point(*nxt)
            c,d=point(*nxt,True),point(*p,True)
            surface.extend((d,b,c,d,a,b)) # outward closure, never collidable
    if len(vertices)>128 or len(surface)>756:return None,None
    if any(not (0.<=q[2]<=10.) for q in vertices):return None,None
    data={'v':vertices,'i':surface,'top':''.join('1' if q else '0' for q in shade),
          'samples':len(part),'evidence':EVIDENCE}
    return data,np.array(depth)[np.array(surface,int).reshape(-1,3)]

def recover(elevation,rgb,blocked,cloud,span,step):
    """Return independent observations, occluders and a no-duplicate-crown mask."""
    if (elevation is None or rgb is None or blocked is None or not (20<=span<=320) or
        not (.5<=step<=1.5) or elevation.shape!=(512,512) or rgb.shape!=(512,512,3)):
        return [],[],blocked
    pitch=span/N
    z=elevation[::4,::4]
    rgb=rgb[::4,::4]
    illegal=footprint_mask(blocked)
    observed=np.isfinite(z)
    # A few missing values or one low pixel cannot set a new ground base.
    local=np.where(observed&~illegal,z,np.inf)
    windows=np.lib.stride_tricks.sliding_window_view(np.pad(local,8,constant_values=np.inf),(17,17))
    local_floor=np.partition(windows.reshape(N,N,289),11,axis=-1)[...,11]
    raised=observed&~illegal&(z-local_floor>=max(1.25,1.1*step))&(z-local_floor<=9.)
    raised[:3]=raised[-3:]=False
    raised[:,:3]=raised[:,-3:]=False
    li=(np.isfinite(cloud[:,:,0]) if cloud is not None else np.zeros((512,512),bool))
    measured=li.reshape(N,4,N,4).sum(axis=(1,3))>=4
    objects=[];occluders=[];kept=set()
    found=[a for a in _components(raised) if 4<=len(a)<=MAX_CELLS]
    found.sort(key=lambda v:(-len(v),min(v)))
    for part in found[:56]:
        if len(objects)>=MAX_PARTS:break
        j,i=np.asarray(part).T
        # Candidate must have real area and cannot be clipped by a building,
        # marked road, measured surface, or a neighbouring patch boundary.
        if min(np.ptp(j),np.ptp(i))<1 or max(np.ptp(j),np.ptp(i))>9:continue
        if len(part)*pitch*pitch<2.2 or max(np.ptp(j)+1,np.ptp(i)+1)*pitch>20.:continue
        area=np.s_[j.min()-1:j.max()+2,i.min()-1:i.max()+2]
        if illegal[area].any() or measured[j,i].any() or (rgb[j,i].mean(1)<9).mean()>.15:continue
        ground=_ground(part,z,observed&~illegal,raised,pitch,step)
        if ground is None:continue
        high=z[j,i]-ground(i,j)
        if np.quantile(high,.1)<max(1.1,step*.95) or high.max()>9. or np.ptp(high)>4.2:continue
        data,occ=_object(part,z,rgb,ground)
        if data:
            objects.append(data)
            occluders.append(occ)
            kept.update(part)
    if not objects:return [],[],blocked
    # Do not place a second inferred crown on the same observed geometry.
    duplicate=blocked.copy()
    for j,i in kept:
        duplicate[max(0,j*4-3):min(512,j*4+7),max(0,i*4-3):min(512,i*4+7)]=True
    return objects,occluders,duplicate

