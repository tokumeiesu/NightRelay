"""Recover broad, independently sampled raised objects on a flat roof.

Only registered, lawful RPC stereo height and matching RGB enter here.
The result is a relative-height visual proxy and never moves the shell.
"""
import numpy as np
from shapely import Polygon, box, contains_xy

SIDE=128
MAX_WIDTH=12.

def raised_parts(elevation,rgb,ring,height,span,step,evidence=None):
    if elevation is None or rgb is None or not (0.5<=step<=1.5) or not (20<=span<=320):
        return []
    if elevation.shape!=(SIDE*4,SIDE*4) or rgb.shape!=(SIDE*4,SIDE*4,3):
        return []
    pitch=span/SIDE
    poly=Polygon(np.asarray(ring)*span)
    if not poly.is_valid or poly.area<80:return []
    x0,y0,x1,y1=poly.bounds
    lo=np.maximum(0,np.floor([x0/pitch-4,y0/pitch-4]).astype(int))
    hi=np.minimum(SIDE,np.ceil([x1/pitch+4,y1/pitch+4]).astype(int))
    if np.any(hi<=lo) or np.prod(hi-lo)>4500:return []
    ix=np.s_[lo[1]:hi[1],lo[0]:hi[0]]
    y,x=np.mgrid[lo[1]:hi[1],lo[0]:hi[0]]
    cx,cy=(x+.5)*pitch,(y+.5)*pitch
    z=elevation[::4,::4][ix]
    col=rgb[::4,::4][ix]
    evidence=evidence[ix] if evidence is not None and evidence.shape==(SIDE,SIDE) else None
    good=np.isfinite(z)
    inside=contains_xy(poly.buffer(-pitch*.65),cx,cy)
    roof=good&inside
    if roof.sum()<26 or roof.sum()<.64*inside.sum():return []
    top=float(np.median(z[roof]))
    # A robust, supported flat deck must dominate before a second tier
    # can be called rooftop geometry instead of a slope, tree or bad stereo.
    noise=max(.45,step*.55)
    level=roof&(abs(z-top)<=noise)
    if level.sum()<.69*roof.sum():return []
    outside=good&contains_xy(poly.buffer(3.4*pitch),cx,cy)&~contains_xy(poly.buffer(.8*pitch),cx,cy)
    ties=outside&(abs(z-(top-height))<=max(1.0,step*.85))
    if ties.sum()<10 or ties.sum()<.20*outside.sum():return []
    # Remove small alias-sized fragments and anything that would change
    # the measured outer roof silhouette at this resolution.
    up=roof&(z-top>=max(1.0,step*1.45))&(z-top<=4.5)
    visited=np.zeros_like(up)
    out=[]
    ny,nx=up.shape
    for ay,ax in zip(*np.nonzero(up)):
        if visited[ay,ax]:continue
        Q=[(ay,ax)];visited[ay,ax]=True;cells=[]
        while Q:
            iy,iu=Q.pop();cells.append((iy,iu))
            for v,u in ((iy-1,iu),(iy+1,iu),(iy,iu-1),(iy,iu+1)):
                if 0<=v<ny and 0<=u<nx and up[v,u] and not visited[v,u]:
                    visited[v,u]=True;Q.append((v,u))
        if not (4<=len(cells)<=62):continue
        j,i=np.asarray(cells).T
        width=(np.ptp(i)+1)*pitch; depth=(np.ptp(j)+1)*pitch
        if min(width,depth)<max(1.2,2*pitch) or max(width,depth)>16.:continue
        # Three distinct photographs can verify a larger core without
        # closing or shrinking a genuinely larger structure to a tiny box.
        # The old cap still protects two-view-only components.
        if max(width,depth)>MAX_WIDTH and (evidence is None or
                np.count_nonzero(evidence[j,i]>=3)<max(6,.25*len(cells))):
            continue
        if len(cells)*pitch*pitch<.69*width*depth:continue
        a=float((cx[j,i].min()+cx[j,i].max())*.5)
        b=float((cy[j,i].min()+cy[j,i].max())*.5)
        if not (0<a<span and 0<b<span):continue
        # A roof edge is normally binocularly occluded for several cells.
        # Require nearby independent flat-deck support on multiple sides, but
        # never turn the void between the feature and deck into extra volume.
        rel_x,rel_y=cx-a,cy-b
        ring=(abs(rel_x)<=width/2+5*pitch)&(abs(rel_y)<=depth/2+5*pitch)
        ring&=inside&((abs(rel_x)>width/2)|(abs(rel_y)>depth/2))
        flat=level&ring; seen=roof&ring
        if flat.sum()<12 or flat.sum()<.18*ring.sum() or flat.sum()<.76*seen.sum():continue
        sides=(rel_x<-width/2,rel_x>width/2,rel_y<-depth/2,rel_y>depth/2)
        if sum((flat&side).sum()>=3 for side in sides)<3:continue
        pad=pitch*.24
        if not poly.contains(box(a-width/2-pad,b-depth/2-pad,a+width/2+pad,b+depth/2+pad)):continue
        zz=z[j,i];rise=float(np.median(zz)-top)
        if np.quantile(abs(zz-np.median(zz)),.8)>noise:continue
        tint=np.rint(np.median(col[j,i],axis=0)).astype(int)
        if tint.sum()<9:continue
        out.append((len(cells),[round(a/span,6),round(b/span,6),round(float(width),2),
            round(float(depth),2),round(rise,2),*map(int,tint)]))
    return [q for _,q in sorted(out,key=lambda e:(-e[0],e[1][0],e[1][1]))[:6]]

