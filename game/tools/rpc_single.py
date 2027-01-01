"""Conservative metric roof alignment for a single calibrated oblique photo.

The world footprint is an independent prior; high contrast alone is not
evidence. Test a bounded set of roof heights against the image perimeter;
reject nadir/slight obliquity, weak support, and multimodal/edge minima.
No result here is a surveyed height, and there is no uncalibrated image path.
"""
import numpy as np
from rpc_semantics import ROOF, eligible as semantic_ok


def align_height(ring, span, base, top, pr, rgb, mask, project, sample, semantics=None):
    heights = np.arange(2.5, min(26., top-base)+.0001, .5)
    if len(heights) < 9:
        return None
    ring = np.asarray(ring, dtype=float)
    if len(ring) < 4 or len(ring) > 16:
        return None
    edge = np.roll(ring, -1, axis=0)-ring
    lengths = np.linalg.norm(edge, axis=1)
    if np.count_nonzero(lengths*span >= 3) < 4:
        return None
    count = 15
    fractions = np.linspace(.18,.82,count)
    planes = ring[:,None,:]+edge[:,None,:]*fractions[None,:,None]
    nz = len(heights)
    def coord(rows):
        return project(pr,np.concatenate((
            np.broadcast_to(rows,(nz,*rows.shape)),
            np.broadcast_to(base+heights[:,None,None,None],(nz,len(rows),count,1))
        ),axis=-1))
    good = np.isfinite(planes).all()
    if not good:
        return None
    mids=coord(planes)
    edges0=coord(np.broadcast_to(ring[:,None,:],planes.shape))
    edges1=coord(np.broadcast_to(np.roll(ring,-1,axis=0)[:,None,:],planes.shape))
    turn=edges1-edges0
    length=np.linalg.norm(turn,axis=-1)
    outward=np.stack((turn[...,1],-turn[...,0]),axis=-1)/np.maximum(.001,length[...,None])
    area=(ring[:,0]*np.roll(ring[:,1],-1)-ring[:,1]*np.roll(ring[:,0],-1)).sum()
    # RPC projection can mirror the patch axes. Orient using the actual
    # projected winding (distinct from the mapped geographic winding).
    proj_edges=edges0[:, :, 0, :]
    pa=(proj_edges[...,0]*np.roll(proj_edges[...,1],-1,axis=1)
        -proj_edges[...,1]*np.roll(proj_edges[...,0],-1,axis=1)).sum(axis=1)
    if abs(area)<1.e-8 or not np.isfinite(mids).all() or min(abs(pa))<80:
        return None
    outward*=np.sign(pa)[:,None,None,None]
    shift=mids[-1]-mids[0]
    travel=abs(np.sum(shift*outward[nz//2],axis=-1)).mean(axis=-1)
    native=length[nz//2,:,0]
    usable=(native>=18)&(lengths*span>=3)
    useful = usable & (travel>=5.)
    if usable.sum()<4 or useful.sum()<2:
        return None
    # Symmetric taps, no large extrapolation of a low-resolution raster.
    def tap(offset):
        a=mids+offset*outward
        return sample(rgb,mask,(a[...,0],a[...,1]))
    a,ok1=tap(-1.35);b,ok2=tap(1.35)
    tinted=a-b
    delta=np.linalg.norm(tinted,axis=-1)
    valid=ok1&ok2
    if semantics is not None:
        # Segmentation cannot make a roof or score an edge. At the projected
        # roof side it may only veto a confidently conflicting native tap.
        near=np.floor(mids-1.35*outward).astype('i4')
        for du,dv in ((0,0),(1,0),(0,1),(1,1)):
            valid&=semantic_ok(semantics,ROOF,near[...,0]+du,near[...,1]+dv)
    if min(np.count_nonzero(valid,axis=-1)[:,usable].max(axis=0),default=0)<count*.80:
        return None
    # A repeated window/parking stripe should not establish a roof: prefer a
    # coherent material boundary across the length of each edge and across
    # separate edges over a high peak on one line.
    shade=np.median(tinted,axis=-2)
    norm=np.linalg.norm(shade,axis=-1)
    consistent=np.sum(tinted*shade[...,None,:],axis=-1)>=.50*delta*norm[...,None]
    supported=valid&(delta>=18)&consistent
    strength=np.median(np.where(supported,np.minimum(delta,70.),0.),axis=-1)
    select=(supported.sum(axis=-1)>=count*.68)&(strength>=18)&usable
    score=(np.where(select,strength,0.)[:,usable].mean(axis=1)*
           (.70+.30*select[:,useful].mean(axis=1)))
    choices=np.where((select[:,usable].mean(axis=1)>=.70)&(select[:,useful].sum(axis=1)>=2),score,0.)
    best=int(np.argmax(choices))
    if best<2 or best>=nz-2 or choices[best]<18:
        return None
    # Demand a unique peak outside the native pixel / height ambiguity of
    # the exact solution. Both directions must shift an edge for a sub-2m fit.
    deriv=np.sort(travel[useful])[-2]/(heights[-1]-heights[0])
    if deriv<.55:
        return None
    away=abs(heights-heights[best])>max(1.25,1.8/deriv)
    if not away.any() or choices[best]<max(choices[away].max()+7.,choices[away].max()*1.28):
        return None
    basin=(choices>=choices[best]*.83)
    if np.ptp(heights[basin])>2.5:
        return None
    return round(float(np.average(heights[basin],weights=choices[basin])),2)


def stretch_quality(xyz,pixels,span):
    """Projective local sampling: prevent excessive differential magnification.

    Normalize local image derivatives by true distance along the modeled face,
    then evaluate their 2x2 minimum singular scale and anisotropy.  No constant
    image-space 'stretch' is allowed to turn a grazing line into a wall image.
    """
    metres=xyz*np.asarray([span,span,1.])
    u=np.gradient(metres,axis=1)
    v=np.gradient(metres,axis=0)
    # UV axes need not be orthogonal on a sloped or irregular roof.
    nu=np.linalg.norm(u,axis=-1)
    nv=np.linalg.norm(v,axis=-1)
    uv_cos=np.sum(u*v,axis=-1)/np.maximum(1.e-9,nu*nv)
    residual=np.sqrt(np.maximum(1.e-9, 1.-uv_cos**2))
    a=np.gradient(pixels,axis=1)/np.maximum(1.e-9,nu[...,None])
    b=np.gradient(pixels,axis=0)/np.maximum(1.e-9,nv[...,None])
    b=(b-uv_cos[...,None]*a)/residual[...,None]
    energy=np.sum(a*a+b*b,axis=-1)
    det=np.abs(a[...,0]*b[...,1]-a[...,1]*b[...,0])
    smax=np.sqrt(.5*(energy+np.sqrt(np.maximum(0.,energy*energy-4.*det*det))))
    smin=det/np.maximum(1.e-9,smax)
    ratio=smax/np.maximum(1.e-9,smin)
    return smin,ratio,np.isfinite(smin)&np.isfinite(ratio)&(residual>.22)

def restrained_stretch(xyz,pixels,span):
    minor,ratio,usable=stretch_quality(xyz,pixels,span)
    return usable&(minor>=.42)&(ratio<=4.8)
