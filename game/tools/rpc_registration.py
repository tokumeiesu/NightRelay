"""Subpixel RPC texture registration without changing any modeled surface.

Only real RGB samples on the same visible face may be compared or used. The
chosen reference is never moved. All hypotheses use the same held-out points.
"""
import itertools
import numpy as np

OFFSETS=tuple((x,y) for x,y in itertools.product((-1.,-.5,0.,.5,1.),repeat=2) if x*x+y*y<=1.05)
LIMIT=32


def _gray(rgb):
    return rgb[...,0]*.299+rgb[...,1]*.587+rgb[...,2]*.114


def _known(mask):
    return mask[1:-1,1:-1]&mask[1:-1,:-2]&mask[1:-1,2:]&mask[:-2,1:-1]&mask[2:,1:-1]


def _gradient(g):
    return np.stack((g[1:-1,2:]-g[1:-1,:-2],g[2:,1:-1]-g[:-2,1:-1]),axis=-1)


def _diverse(g):
    return len(g)>=25 and np.linalg.eigvalsh(g.T@g/max(1,len(g)))[0]>=18.


def _native_count(positions):
    xy=np.rint(positions).astype('i8')
    return np.unique((xy[:,1]<<12)|xy[:,0]).size


def _merit(a,b,mask):
    p,q=a[mask],b[mask]
    t=np.linalg.norm(p)*np.linalg.norm(q)
    return float(np.sum(p*q)/t) if t>1. else -1.


def _fit(a,mask,proposals):
    """Offsets are comparison samples on a small, fixed, same-pixel grid."""
    domain=mask.copy()
    base=None
    grids=[]
    for shift,rgb,ok in proposals:
        domain&=ok
        g=_gradient(_gray(rgb))
        if shift==(0.,0.):base=g
        grids.append((shift,g))
    if base is None:return None
    common=_known(domain)
    ya,xa=np.indices(common.shape)
    # Entire small areas are held out, not pixelwise interpolation neighbors.
    train=common&((xa//4+ya//4)%2==0)
    valid=common&~train
    if common.sum()<max(82,.20*common.size) or min(train.sum(),valid.sum())<40:return None
    g=_gradient(_gray(a))
    if not _diverse(g[train]) or not _diverse(g[valid]):return None
    initial=_merit(g,base,train);old_check=_merit(g,base,valid)
    if min(initial,old_check)<.43:return None
    results=sorted(((_merit(g,w,train),s,w) for s,w in grids),key=lambda q:q[0],reverse=True)
    score,shift,w=results[0]
    if shift==(0.,0.) or score<.82 or score-initial<max(.025,.22*(1-initial)):return None
    competing=[v for v,s,_ in results if (s[0]-shift[0])**2+(s[1]-shift[1])**2>=.43]
    if competing and score-max(competing)<.012:return None
    check=_merit(g,w,valid)
    if check<.82 or check-old_check<max(.021,.22*(1-old_check)):return None
    strong=0
    for yy,xx in itertools.product(range(2),repeat=2):
        r=valid&(ya*2//common.shape[0]==yy)&(xa*2//common.shape[1]==xx)
        if r.sum()>=13 and np.linalg.norm(g[r])>24:
            b,c=_merit(g,base,r),_merit(g,w,r)
            if c<b-.025:return None
            if c>b+.016:strong+=1
    if strong<3:return None
    return shift


def align(cameras,xyz,face,pulls,reference):
    """Bounded native sensor shifts; never copy over the original occlusion mask."""
    reference-=1
    anchor=next((p for p in pulls if p[4]==reference),None)
    if anchor is None or len(pulls)<2:
        return pulls,[None]*len(cameras)
    a,seen,anchor_pixels,_,_,_,_=anchor
    ix=np.s_[1::2,1::2]
    q=xyz[ix]; owner=face[ix] if isinstance(face,np.ndarray) else face
    registered=[None]*len(cameras)
    adjusted=[]
    for p in pulls:
        b,ok,pixels,inc,number,strength,single=p
        if number==reference or (seen&ok).sum()<max(120,.31*seen.sum()):
            adjusted.append(p);continue
        anchor_mask=seen[ix]&ok[ix]
        # The same projected native point repeated by atlas interpolation is
        # not an independent landmark. Reject very small faces in the image.
        pos=pixels[ix]
        if min(_native_count(pos[anchor_mask]),_native_count(anchor_pixels[ix][anchor_mask]))<72:
            adjusted.append(p);continue
        spectrum=_gradient(_gray(a[ix]))
        if not _diverse(spectrum[_known(anchor_mask)]):
            adjusted.append(p);continue
        proposals=[]
        cam=cameras[number]
        for shift in OFFSETS:
            if shift==(0.,0.):proposals.append((shift,b[ix],ok[ix]));continue
            color,allowed=cam.observe(q,owner,pos+shift,2.4)
            proposals.append((shift,color,allowed))
        best=_fit(a[ix],anchor_mask,proposals)
        if best is None:
            adjusted.append(p);continue
        moved=pixels+best
        observed,still_visible=cam.observe(xyz,face,moved,2.4)
        still_visible&=ok
        if still_visible.sum()<.91*ok.sum():
            adjusted.append(p);continue
        adjusted.append((observed,still_visible,moved,inc,number,strength,single))
        registered[number]=list(best)
    return adjusted,registered

