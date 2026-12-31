"""Photo colors for a small mapped wall interval, only after an independent second view agrees."""
import hashlib,json,sys,runpy
from pathlib import Path
from collections import OrderedDict
from PIL import Image
import numpy as np
from shapely.geometry import LineString, Point, Polygon
from shapely.strtree import STRtree

W,H=16,18

def normalized(a):
    v=(a[...,0]+2*a[...,1]+a[...,2])*.25
    return v

def decode_photo(f):
    p=Path(f['image'])
    if not p.is_file() or not 4<=p.stat().st_size<=5*1024*1024:return None
    b=p.read_bytes()
    if hashlib.sha256(b).hexdigest()!=f['sha']:return None
    from io import BytesIO
    with Image.open(BytesIO(b)) as im:
        w,h=im.size
        if w<4 or w>8192 or abs(w/h-2)>.025 or im.format!='JPEG':return None
        return np.asarray(im.convert('RGB'),dtype='u1')

_decoded=OrderedDict()
_decoded_bytes=0
def read_photo(f):
    """One hash-checked decode per source, shared by both acquisition routes."""
    global _decoded_bytes
    key=(f['image'],f['sha'])
    if key in _decoded:
        _decoded.move_to_end(key)
        return _decoded[key]
    b=decode_photo(f)
    if b is None:return None
    budget=256*1024*1024
    size=b.nbytes
    if size>budget:return b
    while _decoded and _decoded_bytes+size>budget:
        _,old=_decoded.popitem(last=False)
        _decoded_bytes-=old.nbytes
    _decoded[key]=b
    _decoded_bytes+=size
    return b


def load_ground(r):
    t=r['terrain'];n=t['n']
    if not isinstance(n,int) or not 3<=n<=513:return None
    z=np.asarray(t['heights'],dtype=float)
    if z.size!=n*n or not np.isfinite(z).all():return None
    z=z.reshape(n,n)
    def ground(uv):
        uv=np.asarray(uv)*1.
        x,y=(uv+np.asarray(r['tile']))*(n-1)/8
        i,j=int(np.floor(x)),int(np.floor(y))
        if not (0<=i<n-1 and 0<=j<n-1):return None
        a,b=x-i,y-j
        return float(z[j,i]*(1-a)*(1-b)+z[j,i+1]*a*(1-b)+z[j+1,i]*(1-a)*b+z[j+1,i+1]*a*b)
    return ground

def photo_projection(f,xyz,coordinates=False):
    img=f['im'];delta=xyz-f['eye'];h,w=img.shape[:2]
    yaw=np.deg2rad(f['az']);front=delta[...,0]*np.sin(yaw)-delta[...,1]*np.cos(yaw)
    right=delta[...,0]*np.cos(yaw)+delta[...,1]*np.sin(yaw)
    up=delta[...,2]
    tilt=np.deg2rad(f['pitch']);dy=np.cos(tilt)*front+np.sin(tilt)*up
    dz=-np.sin(tilt)*front+np.cos(tilt)*up
    roll=np.deg2rad(f['roll'])
    rx=np.cos(roll)*right+np.sin(roll)*dz
    rz=-np.sin(roll)*right+np.cos(roll)*dz
    deg=np.arctan2(rx,dy);elev=np.arctan2(rz,np.hypot(rx,dy))
    # Intersect the rendered wall grid with the source equirectangular derivatives.
    x=(.5+deg/(2*np.pi))*w-.5;y=(.5-elev/np.pi)*h-.5
    if np.any(y<2) or np.any(y>=h-2):return None
    if coordinates:return x,y,w
    ix=np.floor(x).astype(int);iy=np.floor(y).astype(int)
    fx=(x-ix)[...,None];fy=(y-iy)[...,None]
    p=img[iy,ix%w]*(1-fx)+img[iy,(ix+1)%w]*fx
    q=img[iy+1,ix%w]*(1-fx)+img[iy+1,(ix+1)%w]*fx
    return p*(1-fy)+q*fy

def clear_line(allpoly,tree,owner,a,b):
    L=np.linalg.norm(b-a)
    if L<1:return False
    # Endpoint can touch its own wall. Any mapped building before it makes the ray ambiguous.
    line=LineString([a,b+(a-b)*(.5/L)])
    for j in tree.query(line,predicate='intersects'):
        if j!=owner or allpoly[j].intersection(line).length>.08:return False
    return True


def comparable_pair(a,b,xyz,left=None,right=None):
    # Equalize effective resolution in wall coordinates for comparison only.
    def footprint(f):
        p=photo_projection(f,xyz,coordinates=True)
        if p is None:return None
        x,y,w=p
        return np.array([np.median(np.hypot((np.diff(x,axis=k)+w/2)%w-w/2,np.diff(y,axis=k))) for k in (1,0)])
    pa,pb=footprint(a),footprint(b)
    if pa is None or pb is None:return None
    target=np.maximum(.65,np.minimum(pa,pb))
    du,dv=np.gradient(xyz,axis=1),np.gradient(xyz,axis=0)
    def sample(f,p,rgb):
        u,v=np.clip(.5*np.sqrt(np.maximum(0,1/target**2-1/np.maximum(.15,p)**2)),0,.85)
        if max(u,v)<.14:return rgb if rgb is not None else photo_projection(f,xyz)
        s=0.
        for k,x,y in ((4,0,0),(2,-u,0),(2,u,0),(2,0,-v),(2,0,v),(1,-u,-v),(1,-u,v),(1,u,-v),(1,u,v)):
            c=photo_projection(f,xyz+du*x+dv*y)
            if c is None:return None
            s=s+k*c
        return s/16.
    x,y=sample(a,pa,left),sample(b,pb,right)
    return None if x is None or y is None else (x,y)


def visible_rgb_mask(left,right,rays):
    """Use low-frequency pixels throughout the proven wall, but never let a
    foreground object determine the exposure normalization of the whole wall."""
    blocks=[[b for b in np.array_split(y,8,axis=1)] for y in np.array_split(left-right,3,axis=0)]
    candidates=[]
    for row in blocks:
        for x,b in enumerate(row):
            if not rays[x]:continue
            m=np.median(b,axis=(0,1))
            if np.max(np.abs(m))<=22:
                candidates.append(m)
    # Always retain raw comparison as a hypothesis. Estimate only one
    # exposure offset per camera pair, from at least two independent cells.
    options=[np.zeros(3)]
    if len(candidates)>=2:
        ms=np.asarray(candidates)
        for m in ms:
            group=np.max(np.abs(ms-m),axis=1)<=8
            if np.count_nonzero(group)>=2:
                options.append(np.median(ms[group],axis=0))
    best=None;best_quality=None
    for tone in options:
        error=[[np.max(np.abs(b-tone),axis=2) for b in row] for row in blocks]
        mask=np.array([[rays[x] and np.median(e)<=15. and np.quantile(e,.9)<=36. for x,e in enumerate(row)] for row in error])
        quality=(int(mask.sum()),-float(np.max(np.abs(tone))))
        if best_quality is None or quality>best_quality:
            best,best_quality=mask,quality
    return best


def corner_trace(samples):
    """Measure a continuous fold as an elongated contrast response, not keypoints."""
    lum=normalized(samples)
    step=np.abs(np.diff(lum,axis=1))
    peak=np.argmax(step,axis=1)
    hit=(peak>=2)&(peak<=5)&(np.max(step,axis=1)>=9.)
    if np.mean(hit)<.64:return 0.
    response=np.max(step[:,2:6],axis=1)
    if np.median(response)<10. or np.median(response)<1.14*np.median(np.max(step[:,[0,1,6,7]],axis=1)):return 0.
    return float(np.median(response)*np.mean(hit))


def coherent_fold(samples):
    """A projected contour has the same cross-edge RGB direction for most
    of its length. Local occlusion or stronger texture elsewhere does not
    move the contour to a different offset on each scan line."""
    best=0.
    for x in (2,3,4,5):
        delta=np.mean(samples[:,x+1:x+3],axis=1)-np.mean(samples[:,x-1:x+1],axis=1)
        sign=np.median(delta,axis=0)
        norm=np.linalg.norm(sign)
        if norm<16.:continue
        axis=sign/norm
        response=delta@axis
        left=(samples[:,1]-samples[:,0])@axis
        right=(samples[:,-1]-samples[:,-2])@axis
        if np.median(response)<1.22*max(10.,np.median(abs(left)),np.median(abs(right))):continue
        # Each third must contain support: a short isolated object is not
        # a fold, even if it is much stronger than the building contour.
        supported=response>=12.
        if np.mean(supported)<.66 or min(np.mean(b) for b in np.array_split(supported,3))<.45:continue
        best=max(best,float(np.median(response)*np.mean(supported)/np.sqrt(3.)))
    return best


def contrast_fold(samples):
    """Bounded local contrast for contour detection only.
    A single gain for the complete corridor preserves coherent polarity and
    cannot turn a local isolated outlier into a long edge. Rendering and
    two-view colour comparison still read the original photo pixels.
    """
    centered=samples-np.median(samples,axis=1,keepdims=True)
    spread=float(np.quantile(np.abs(centered),.85))
    # Defer to the native detector on strongly contrasted corridors.
    # The gain cap keeps single-channel JPEG noise below a contour response.
    if spread<1.5 or spread>=12.:return 0.
    gain=min(1.90,12./spread)
    if gain<=1.05:return 0.
    return min(9.5,coherent_fold(centered*gain))


def joined_plane_candidates(span):
    """Bound competing plane poses to the survey uncertainty, not a search
    for arbitrary colours. Skew is a change of surface angle, never roll."""
    if span<=0:return []
    return [(d,a) for d,a in ((-.28,0),(-.14,0),(.14,0),(.28,0),(0,-.022),(0,.022),(-.14,-.022),(-.14,.022),(.14,-.022),(.14,.022))]


def joined_boundary_score(a,b,shared,baseline):
    """Preserve every shared corner. A second stable fold remains necessary
    on each photograph. Flat interior similarity cannot choose pose alone."""
    def quality(trace):
        a0=sorted(trace,reverse=True)
        return min(max(float(trace[i]) for i in shared),a0[1])
    qa,qb=quality(a),quality(b)
    la,lb=quality(baseline[0]),quality(baseline[1])
    if min(qa,qb)<7. or qa<la-.75 or qb<lb-.75:return None
    return min(qa,qb)+.35*(qa+qb)


def measured_landmark_mask(a,b,coarse,rays,L,z0,z1,wall_height):
    """A landmark checks location only. It is not copied into another area:
    every added square must independently contain corresponding visible RGB."""
    fine=np.repeat(np.repeat(coarse,2,axis=0),2,axis=1)
    def xy(nx,ny):
        return np.clip(np.floor(np.linspace(0,ny,len(a))).astype(int),0,ny-1),np.clip(np.floor(np.linspace(0,nx,len(a[0]))).astype(int),0,nx-1)
    yy,xx=xy(16,6)
    anchor=[]
    l,r=normalized(a),normalized(b)
    ly,lx=np.gradient(l);ry,rx=np.gradient(r)
    lm=np.hypot(lx,ly);rm=np.hypot(rx,ry)
    aligned=(lm>=9)&(rm>=9)&((lx*rx+ly*ry)>=.87*lm*rm)
    for y,x in np.argwhere(coarse):
        target=aligned & (yy[:,None]//2==y) & (xx[None,:]//2==x)
        pts=np.argwhere(target)
        if len(pts)<3:continue
        iy,ix=pts[np.argmax(np.minimum(lm,rm)[target])]
        u=.005+.99*ix/(len(xx)-1)
        z=z0+(z1-z0)*iy/(len(yy)-1)
        if 0<u<1 and 0<z<wall_height:
            anchor.append((L*u,L*(1-u),z,wall_height-z,y,x))
    if not anchor:return fine,[],0
    colour=np.max(np.abs(a-b),axis=2)
    extra=0
    for y,x in np.argwhere(~fine):
        if not rays[x//2]:continue
        u=.005+.99*(x+.5)/16
        z=z0+(z1-z0)*(y+.5)/6
        if not any(abs(y//2-ay)+abs(x//2-ax)==1 and np.hypot(L*u-left,z-bottom)<=2.0 for left,right,bottom,top,ay,ax in anchor):continue
        sample=colour[(yy[:,None]==y)&(xx[None,:]==x)]
        if len(sample)<10 or np.median(sample)>10 or np.quantile(sample,.9)>19:continue
        fine[y,x]=True;extra+=1
    return fine,anchor,extra


def image_contour_plane(f,sweep):
    """Fit a plane through the calibrated camera and its observed image line."""
    if sweep is None:return None
    rgb=photo_projection(f,sweep)
    if rgb is None or len(rgb)<10:return None
    steps=np.diff(rgb,axis=1)
    # Coherent signed transition: no row-by-row jump between unrelated marks.
    trial=[]
    for j in range(2,6):
        mean=np.median(steps[:,j],axis=0)
        scale=np.linalg.norm(mean)
        if scale<10.:continue
        signed=steps@(mean/scale)
        where=np.argmax(signed[:,j-1:j+2],axis=1)+j-1
        good=signed[np.arange(len(rgb)),where]>=max(8.,scale*.40)
        if np.mean(good)<.66 or min(np.mean(v) for v in np.array_split(good,3))<.45:continue
        rows=np.flatnonzero(good);col=where[rows]
        # Use the observed maximum response and a bounded sub-sample vertex,
        # not the nominal boundary's grid line as a measured position.
        center=signed[rows,col]
        lower=signed[rows,np.maximum(col-1,0)]
        upper=signed[rows,np.minimum(col+1,7)]
        denom=np.maximum(2*center-lower-upper,1.e-8)
        alpha=.5+np.clip(.5*(upper-lower)/denom,-.40,.40)
        points=sweep[rows,col]*(1-alpha[:,None])+sweep[rows,col+1]*alpha[:,None]
        rays=points-f['eye']
        rays/=np.linalg.norm(rays,axis=1)[:,None]
        _,sing,vh=np.linalg.svd(rays,full_matrices=False)
        if sing[1]<.010:continue
        normal=vh[-1];noise=float(np.quantile(abs(rays@normal),.9))
        if noise>.0045:continue
        trial.append((float(np.median(center))*np.mean(good),normal,noise))
    return max(trial,key=lambda q:q[0])[1:] if trial else None


def triangulated_contour(eye_a,eye_b,pa,pb,expect,axis):
    """Intersect the independent viewing planes at the expected axial station."""
    if pa is None or pb is None:return None
    na,ea=pa;nb,eb=pb
    line=np.cross(na,nb);condition=np.linalg.norm(line)
    if condition<.105:return None
    line/=condition
    if abs(line@axis)<.975:return None
    # Work relative to the local station for numeric stability.
    mat=np.stack((na,nb,axis))
    offset=np.linalg.solve(mat,[na@(eye_a-expect),nb@(eye_b-expect),0.])
    if np.linalg.norm(offset)>.72:return None
    point=expect+offset
    uncertainty=max(ea*np.linalg.norm(point-eye_a),eb*np.linalg.norm(point-eye_b))/condition
    if not np.isfinite(uncertainty) or uncertainty>.36:return None
    return point,line,float(uncertainty)


def closed_wall_measure(edges,tangent,vertical,h):
    """Use only photographed edges: base/top are not taken from height data."""
    def at(edge,station,axis):
        point,direction,_=edge
        return point+direction*((station-point@axis)/(direction@axis))
    out={}
    if 0 in edges and 1 in edges:
        station=(edges[0][0]+edges[1][0])@vertical*.5
        a,b=(at(edges[k],station,vertical) for k in (0,1))
        delta=b-a;width=delta@tangent
        if width>1 and np.linalg.norm(delta-tangent*width)<.50:out['widthM']=float(width)
    if 2 in edges and 3 in edges:
        station=(edges[2][0]+edges[3][0])@tangent*.5
        a,b=(at(edges[k],station,tangent) for k in (2,3))
        ht=(a-b)@vertical
        if .7<ht<h+.8:out['heightM']=float(ht)
    if 'widthM' in out and 'heightM' in out:
        # Form four corners at intersections of the measured side/eave lines.
        corners=[]
        for side,hor in ((0,3),(1,3),(1,2),(0,2)):
            p,u,_=edges[side];q,v,_=edges[hor]
            t=np.linalg.lstsq(np.stack((u,-v),axis=1),q-p,rcond=None)[0]
            l=p+u*t[0];r=q+v*t[1]
            if np.linalg.norm(l-r)>.32:break
            corners.append((l+r)*.5)
        if len(corners)==4:
            pts=np.stack(corners);pts-=pts.mean(axis=0)
            lengths=np.linalg.norm(np.roll(pts,-1,axis=0)-pts,axis=1)
            uv=pts@np.stack((tangent,vertical),axis=1)
            area=.5*abs(uv[:,0]@np.roll(uv[:,1],-1)-uv[:,1]@np.roll(uv[:,0],-1))
            if area>1:
                out.update(areaM2=float(area),edgesM=[float(k) for k in lengths],_corners=np.asarray(corners))
    return out


def closed_wall_sample_grid(corners,us,heights,h):
    """Sample original sky-to-ground visibility in the measured quadrilateral."""
    a,b,c,d=corners
    u=np.asarray(us)[:,None]
    bottom=a+u*(b-a);top=d+u*(c-d)
    v=np.asarray(heights)[:,None,None]/h
    if np.any((v<0)|(v>1)):raise ValueError("sample outside proven wall")
    return bottom[None,:,:]+v*(top-bottom)[None,:,:]


def near_visible_mask(a,b,verified,rays):
    """Offer one neighbouring cell, only on a jointly proven visible plane."""
    out=np.zeros_like(verified)
    for y,x in np.argwhere(~verified):
        if not rays[x]:continue
        if not any(0<=j<3 and 0<=k<8 and verified[j,k] for j,k in ((y-1,x),(y+1,x),(y,x-1),(y,x+1))):continue
        aa=np.array_split(np.array_split(a,3,axis=0)[y],8,axis=1)[x]
        bb=np.array_split(np.array_split(b,3,axis=0)[y],8,axis=1)[x]
        if plausible_wall_appearance(aa,bb):out[y,x]=True
    return np.repeat(np.repeat(out,2,axis=0),2,axis=1)


def folded_faces(r,retained,registered=None):
    """Independent route: footprint hinges lead, no window match is required."""
    span=r['span'];ground=load_ground(r);bs=r['buildings']
    audit={'walls':0,'coherentEvidence':0,'contrastNewEvidence':0,'bandWithTwoBoundaries':0,'bandWithTwoViews':0,'unprojectablePairs':0,'oneCellPairs':0,'wholeRegistrationTrials':0,'nearAppearanceTrialCells':0,'poseTested':0,'poseAccepted':0,'photoSurveyWidths':0,'photoSurveyHeights':0,'photoSurveyClosedFaces':0,'photoSurveyProjectionPairs':0,'photoSurveyClosedProjectionPairs':0,'photoSurvey':[],'measuredLandmarks':0,'landmarkAddedCells':0,'landmarkMaxWallEdgeDistancesM':[],'pairTests':0,'cornerProof':0,'cornerBandsChecked':0,'visibleCornerViews':0,'wrongPlane':0,'viewMismatch':0,'blocked':0,'wholeBands':0,'partialBands':0,'observedMaskCells':0,'maskedCells':0}
    if ground is None:return audit
    near_evidence=[]
    fs=[]
    for s in r['frames']:
        im=read_photo(s);z=ground(s['uv'])
        if im is not None and z is not None:
            xy=np.asarray(s['uv'])*span
            fs.append({**s,'im':im,'xy':xy,'eye':np.array([*xy,z+float(s.get('eyeHeight',2.2))])})
    polys=[Polygon(np.asarray(b['ring'])*span) for b in bs];tree=STRtree(polys)
    for i,b in enumerate(bs):
        if len(fs)<2 or (audit['pairTests']>=95 or audit['cornerBandsChecked']>=100):break
        if not polys[i].is_valid:continue
        ring=np.asarray(b['ring'])*span;h=float(b['height']);sense=1 if polys[i].exterior.is_ccw else -1
        for k,A in enumerate(ring):
            if (audit['pairTests']>=95 or audit['cornerBandsChecked']>=100):break
            B=ring[(k+1)%len(ring)];E=B-A;L=np.linalg.norm(E)
            if not 3.0<=L<=40:continue
            normal=sense*np.array([E[1],-E[0]])/L
            def bent(v):
                l=np.linalg.norm(v)
                return l>0 and abs(v@E/(l*L))<.970
            if not (bent(A-ring[k-1]) and bent(ring[(k+2)%len(ring)]-B)):continue
            cams=[]
            for f in fs:
                v=f['xy']-(A+B)*.5;dist=np.linalg.norm(v)
                if not 3.3<=dist<=46 or v@normal/dist<.38:continue
                # A mapped occluder intersecting one ray is local, not a reject
                # for the entire facade. Check both ends and centre of each cell.
                blocked=[]
                for cx in range(8):
                    vis=all(clear_line(polys,tree,i,f['xy'],A+E*t) for t in np.linspace(.005+.990*cx/8,.005+.990*(cx+1)/8,3))
                    blocked.append(not vis)
                if any(blocked):audit['blocked']+=1
                if sum(blocked)>6:continue
                cams.append((dist,{**f,'wallVisibility':~np.asarray(blocked,dtype=bool)}))
            cams=[f for _,f in sorted(cams,key=lambda cf:cf[0])[:6]]
            if len(cams)<2:continue
            audit['walls']+=1
            prev=[p for p in retained if (p['row'],p['edge'])==(i,k)]
            bands=[(float(p['interval'][2]),float(p['interval'][3]),p) for p in prev]
            top=h-.35
            # Bands meet at exactly the same heights so a visible facade does
            # not have thin seams where neighbouring geometric strips meet.
            cuts=[.35]+[z for z in (*[2.90,5.20,7.50,9.80],*np.arange(12.10,top,2.30)) if top-z>1.22]+[top]
            if len(cuts)==2 and top>3.30:cuts=[.35,3.30]
            caps=list(zip(cuts[:-1],cuts[1:]))
            bands.extend((z0,z1,None) for z0,z1 in caps if z1-z0>1.22 and not any(min(z1,p['interval'][3])-max(z0,p['interval'][2])>.001 for p in prev))
            def grid(us,vs,normal_offset=0.,skew=0.):
                u=np.asarray(us)
                xy=A+u[:,None]*E+(normal_offset+np.clip((u-.5)*L*skew,-.30,.30))[:,None]*normal
                base=[ground(x/span) for x in xy]
                if None in base or max(base)-min(base)>1.0:return None
                g=np.empty((len(vs),len(us),3));g[:,:,:2]=xy[None,:,:]
                g[:,:,2]=np.asarray(base)[None,:]+np.asarray(vs)[:,None]
                return g
            for z0,z1,old in bands:
                if (audit['pairTests']>=95 or audit['cornerBandsChecked']>=100):break
                if old is not None and old['interval'][1]-old['interval'][0]>.970:continue
                audit['cornerBandsChecked']+=1
                vs=np.linspace(z0+.1,z1-.1,18);offset=np.linspace(-.36,.36,9)/L
                def score(pix,shift):
                    if pix is None:return 0.
                    legacy=corner_trace(pix)
                    coherent=coherent_fold(pix)
                    if shift==0 and legacy<7.<=coherent:audit['coherentEvidence']+=1
                    base=max(legacy,coherent)
                    if base>=7.:return base
                    enhanced=contrast_fold(pix)
                    if shift==0 and enhanced>=7.:audit['contrastNewEvidence']+=1
                    return max(base,enhanced)
                def trace(f,shift=0.,skew=0.,record=False):
                    scores=[]
                    for side,t in enumerate((0.,1.)):
                        if not f['wallVisibility'][7*side]:scores.append(0.);continue
                        g=grid(t+offset,vs,shift,skew)
                        pix=photo_projection(f,g) if g is not None else None
                        scores.append(score(pix,shift if record else 1.))
                    # Long horizontal eave/ground edge is a second fold when
                    # the adjoining wall shares the same colour at a corner.
                    roof=h-.15
                    for z in (roof,.12):
                        xs=np.linspace(.12,.88,18);samples=xs[f['wallVisibility'][np.floor(xs*8).astype(int)]]
                        g=grid(samples,z+np.linspace(-.36,.36,9),shift,skew) if len(samples)>=10 else None
                        pix=photo_projection(f,g) if g is not None else None
                        scores.append(score(pix.transpose(1,0,2) if pix is not None else None,shift if record else 1.))
                    return np.asarray(scores)
                shifts=(-.75,.75)
                usable=[]
                any_two=False
                traces={}
                for f in cams:
                    strength=trace(f,record=True);traces[f['id']]=strength;seen=strength>=7.
                    if np.any(seen[:2]):audit['visibleCornerViews']+=1
                    if not np.any(seen[:2]) or np.count_nonzero(seen)<2:continue
                    any_two=True
                    low,high=(trace(f,s) for s in shifts)
                    stable=set()
                    for first in range(2):
                        for second in range(first+1,4):
                            if not seen[first] or not seen[second]:continue
                            if min(strength[first],strength[second])>=max(min(low[first],low[second]),min(high[first],high[second]))+2.:
                                stable.add((first,second))
                    if not stable:
                        audit['wrongPlane']+=1;continue
                    usable.append((f,stable))
                if any_two:audit['bandWithTwoBoundaries']+=1
                if len(usable)<2:continue
                audit['bandWithTwoViews']+=1
                g=grid(np.linspace(.005,.995,64),np.linspace(z0,z1,44))
                if g is None:continue
                got=None
                near_best=None
                pose_cache={}
                contour_cache={}
                for j,(fa,sa) in enumerate(usable):
                    for fb,sb in usable[j+1:]:
                        if (audit['pairTests']>=95 or audit['cornerBandsChecked']>=100):break
                        if fa['id']==fb['id'] or fa['date'][:10]!=fb['date'][:10] or fa['producer']!=fb['producer']:continue
                        if not 3.3<np.linalg.norm(fa['xy']-fb['xy'])<19:continue
                        va=fa['xy']-(A+B)*.5;vb=fb['xy']-(A+B)*.5
                        if va@vb/(np.linalg.norm(va)*np.linalg.norm(vb))>.990:continue
                        common={x for pair in sa for x in pair if x<2}&{x for pair in sb for x in pair if x<2}
                        if not common:continue
                        rays=fa['wallVisibility']&fb['wallVisibility']
                        if np.count_nonzero(rays)<2:continue
                        audit['pairTests']+=1;audit['cornerProof']+=1
                        if any(np.max(np.abs(np.arctan2((g-f['eye'])[...,2],np.linalg.norm((g-f['eye'])[...,:2],axis=-1))))>1.08 for f in (fa,fb)):continue
                        p=comparable_pair(fa,fb,g)
                        if p is None:
                            audit['unprojectablePairs']+=1;continue
                        mask=visible_rgb_mask(p[0],p[1],rays)
                        plain_cells=int(mask.sum())
                        # Two independent cameras and stable corner/eave
                        # geometry established this wall. Retain the calibrated
                        # reference for whole-surface re-projection, not just
                        # the photometrically matched cells.
                        if registered is not None and plain_cells>=2:
                            registered.append({'row':i,'edge':k,'frames':[fa['id'],fb['id']],
                                 'interval':[.005,.995,z0,z1],'views':(fa,fb),
                                 'score':min(.99,.80+.007*plain_cells)})
                            audit['wholeRegistrationTrials']+=1
                        sample_grid=g
                        baseline=(traces[fa['id']],traces[fb['id']])
                        if not mask.all() and np.count_nonzero(mask)>=1:
                            grade=joined_boundary_score(*baseline,common,baseline) or 0.
                            candidates=[]
                            for d,angle in joined_plane_candidates(L):
                                vals=[]
                                for f in (fa,fb):
                                    key=(f['id'],d,angle)
                                    if key not in pose_cache:pose_cache[key]=trace(f,d,angle)
                                    vals.append(pose_cache[key])
                                rating=joined_boundary_score(*vals,common,baseline)
                                if rating is not None and rating>=grade+1.:
                                    candidates.append((rating,d,angle))
                            for rating,d,angle in sorted(candidates,reverse=True)[:2]:
                                trial=grid(np.linspace(.005,.995,64),np.linspace(z0,z1,44),d,angle)
                                if trial is None:continue
                                trial_rays=np.zeros(8,dtype=bool)
                                for cx in np.flatnonzero(rays):
                                    trial_rays[cx]=all(clear_line(polys,tree,i,f['xy'],trial[0,j,:2]) for j in (8*cx,8*cx+4,8*cx+7) for f in (fa,fb))
                                q=comparable_pair(fa,fb,trial)
                                if q is None:continue
                                alternate=visible_rgb_mask(q[0],q[1],trial_rays)
                                audit['poseTested']+=1
                                # Do not trade confirmed cells for speculative gain.
                                if np.count_nonzero(alternate)>np.count_nonzero(mask) and np.all(alternate|~mask):
                                    sample_grid=trial;mask=alternate;p=q;rays=trial_rays
                            if sample_grid is not g:audit['poseAccepted']+=1
                        audit['observedMaskCells']+=int(mask.sum());audit['maskedCells']+=int(mask.size-mask.sum())
                        if not mask.all():audit['viewMismatch']+=1
                        # Photos must independently contain each claimed edge.
                        # Keep approximate metadata only for where to look.
                        if np.count_nonzero(mask)>=2:
                            measured={}
                            vertical=np.array([0.,0.,1.]);tangent=np.r_[E/L,0.]
                            for side in range(4):
                                if side<2:
                                    u=float(side)
                                    if not (fa['wallVisibility'][7*side] and fb['wallVisibility'][7*side]):continue
                                    sw=grid(u+offset,vs);expected=grid([u],[(z0+z1)*.5]);axis=vertical
                                else:
                                    if np.count_nonzero(rays)<6:continue
                                    z=h-.15 if side==2 else .12
                                    us=np.linspace(.12,.88,18)
                                    us=us[rays[np.floor(us*8).astype(int)]]
                                    if len(us)<10:continue
                                    sw=grid(us,z+np.linspace(-.36,.36,9));expected=grid([.5],[z]);axis=tangent
                                    if sw is not None:sw=sw.transpose(1,0,2)
                                if expected is None or sw is None:continue
                                proof_pair=[]
                                for f in (fa,fb):
                                    key=(f['id'],side,tuple(np.flatnonzero(rays)) if side>=2 else ())
                                    if key not in contour_cache:contour_cache[key]=image_contour_plane(f,sw)
                                    proof_pair.append(contour_cache[key])
                                line=triangulated_contour(fa['eye'],fb['eye'],*proof_pair,expected[0,0],axis)
                                if line is not None:measured[side]=line
                            if len(measured)>=2:
                                dims=closed_wall_measure(measured,tangent,vertical,h)
                                closed=dims.pop('_corners',None)
                                if dims:
                                    dims.update(row=i,edge=k,z0=z0,z1=z1,
                                      surveyFrames=[fa['id'],fb['id']],
                                      uncertaintyM=max(p[2] for p in measured.values()))
                                    audit['photoSurvey'].append(dims)
                                    audit['photoSurveyWidths']+=int('widthM' in dims)
                                    audit['photoSurveyHeights']+=int('heightM' in dims)
                                    audit['photoSurveyClosedFaces']+=int('areaM2' in dims)
                                # Do not change the building footprint. Use a
                                # reconstructed contour only to improve the
                                # mapping of actual photographed points.
                                if 'widthM' in dims and abs(dims['widthM']-L)<.72:
                                    a0=measured[0][0];b0=measured[1][0]
                                    us=np.linspace(.005,.995,64)
                                    trial=g.copy();mapped=a0[None,:2]+us[:,None]*(b0-a0)[None,:2]
                                    trial[:,:,:2]=mapped[None,:,:]
                                    if closed is not None:
                                        trial=closed_wall_sample_grid(closed,us,np.linspace(z0,z1,44),h)
                                    trial_rays=np.zeros(8,dtype=bool)
                                    for cx in np.flatnonzero(rays):
                                        trial_rays[cx]=all(clear_line(polys,tree,i,f['xy'],trial[0,j,:2]) for j in (8*cx,8*cx+4,8*cx+7) for f in (fa,fb))
                                    q=comparable_pair(fa,fb,trial)
                                    if q is not None:
                                        tr=visible_rgb_mask(q[0],q[1],trial_rays)
                                        if np.all(tr|~mask) and tr.sum()>mask.sum():
                                            sample_grid=trial;mask=tr;p=q;rays=trial_rays
                                            audit['photoSurveyProjectionPairs']+=1
                                            audit['photoSurveyClosedProjectionPairs']+=int(closed is not None)
                        n=np.count_nonzero(mask)
                        if n==1:audit['oneCellPairs']+=1
                        if n<2:continue
                        near=near_visible_mask(p[0],p[1],mask,rays)
                        mask,landmarks,extra=measured_landmark_mask(p[0],p[1],mask,rays,L,z0,z1,h)
                        audit['measuredLandmarks']+=len(landmarks)
                        audit['landmarkAddedCells']+=extra
                        if landmarks:
                            vals=np.max(np.asarray(landmarks)[:,:4],axis=0)
                            old_edge=audit['landmarkMaxWallEdgeDistancesM'] or [0.,0.,0.,0.]
                            audit['landmarkMaxWallEdgeDistancesM']=[float(x) for x in np.maximum(vals,old_edge)]
                        raw=photo_projection(fa,sample_grid)
                        if raw is None:continue
                        near&=~mask
                        if near.any():
                            audit['nearAppearanceTrialCells']+=int(near.sum())
                            if near_best is None or near.sum()>near_best[0].sum():
                                near_best=(near,raw,[fa['id'],fb['id']])
                        if got is None:
                            got=(raw,mask,[fa['id'],fb['id']])
                        elif np.any(mask&~got[1]):
                            first,seen,ids=got
                            merged_ids=list(dict.fromkeys(ids+[fa['id'],fb['id']]))
                            if len(merged_ids)>6:continue
                            yy=np.clip(np.floor(np.linspace(0,mask.shape[0],44)).astype(int),0,mask.shape[0]-1)
                            xx=np.clip(np.floor(np.linspace(0,mask.shape[1],64)).astype(int),0,mask.shape[1]-1)
                            overlap=(seen&mask)[yy[:,None],xx[None,:]]
                            if not np.any(overlap):continue
                            delta=first[overlap]-raw[overlap]
                            tone=np.median(delta,axis=0)
                            if np.max(np.abs(tone))>16 or np.median(np.abs(delta-tone))>16:continue
                            use=(mask&~seen)[yy[:,None],xx[None,:]]
                            first[use]=raw[use]
                            got=(first,seen|mask,merged_ids)
                        if got[1].all():break
                    if got is not None and got[1].all():break
                if not got:continue
                raw,mask,frames=got
                rectangle=[.005,.995,z0,z1]
                whole=bool(mask.all())
                item={'row':i,'edge':k,'frames':frames,'interval':rectangle,
                      'score':.86,'columns':64,'rows':44,'patches':1,'upper':rectangle[2]>=2.74,'bottomJoin':[],
                      'topJoin':[],'boundary':'dual-view-fold-edges-v1','_shapeMask':mask.tolist(),'rgb':np.rint(raw).clip(0,255).astype('u1').tobytes().hex()}
                if old is not None:
                    if any(p is not old and (p['row'],p['edge'])==(i,k) and min(z1,p['interval'][3])-max(z0,p['interval'][2])>1e-8 for p in retained):continue
                    retained[retained.index(old)]=item
                else:
                    if len(retained)>=28 or sum(p['row']==i for p in retained)>=8:continue
                    if any((p['row'],p['edge'])==(i,k) and min(z1,p['interval'][3])-max(z0,p['interval'][2])>1e-8 for p in retained):continue
                    retained.append(item)
                audit['wholeBands' if whole else 'partialBands']+=1
                if near_best is not None:
                    more,original,owners=near_best
                    more&=~mask
                    if more.any():
                        near_evidence.append({**item,'_sourceClass':4,'_shapeMask':more.tolist(),'frames':owners,
                             'rgb':np.rint(original).clip(0,255).astype('u1').tobytes().hex()})
    retained.extend(near_evidence)
    return audit


MASK_H,MASK_W=43,63


def chart_face_tiles(evidence,buildings,span):
    """Opaque wall meshes carry one sparse face atlas, not rendered old crops."""
    groups={}
    for p in evidence:groups.setdefault((p['row'],p['edge']),[]).append(p)
    made=[];areas=dict(directM2=0.,boundaryM2=0.,landmarkM2=0.,reacquiredM2=0.,approximateM2=0.,fullWallM2=0.,directFullWallM2=0.,connectedFullWallM2=0.,
                         overlapExcludedM2=0.,directCharts=0,directBuildings=0)
    for (row,edge),parts in groups.items():
        room=float(buildings[row]['height'])-.25
        ring=np.asarray(buildings[row]['ring'])*span
        L=float(np.linalg.norm(ring[edge]-ring[(edge+1)%len(ring)]))
        wall_fill=[p for p in parts if p.get('_sourceClass') in (5,6,7)]
        has_full=bool(wall_fill)
        if has_full:
            room=float(buildings[row]['height'])
            cuts=sorted({q for p in wall_fill for q in p['interval'][2:]})
        else:
            cuts=[.30,3.30,6.40,9.50,11.85]+[float(z) for z in np.arange(14.95,room,3.10)]+([room] if room>11.85 else [])
        left,right=(0.,1.) if has_full else (.005,.995)
        for low,high in zip(cuts,cuts[1:]):
            selected=[p for p in parts if min(high,room,p['interval'][3])-max(low,p['interval'][2])>.05]
            if not selected:continue
            z0=max(low,min(p['interval'][2] for p in selected))
            z1=min(high,room,max(p['interval'][3] for p in selected))
            if z1-z0<(.55 if has_full else .70):continue
            us=np.linspace(left,right,64);vs=np.linspace(z0,z1,44)
            coverage=np.zeros((43,63),dtype='u1')
            pixels=np.zeros((44,64,3),dtype='f4')
            frames=[]
            assigned_vertices=np.zeros((44,64),dtype=bool)
            overlap=np.zeros_like(coverage,dtype=bool)
            for p in sorted(selected,key=lambda v:v.get('_sourceClass',1)):
                a,b,c,d=p['interval']
                cx=(us[:-1]>=a-1.e-8)&(us[1:]<=b+1.e-8)
                cy=(vs[:-1]>=c-1.e-8)&(vs[1:]<=d+1.e-8)
                use=cy[:,None]&cx[None,:]
                direct=p.get('_shapeMask')
                if direct:
                    # Four corners, not only the centre, must lie in verified cells.
                    uu=(us-a)/(b-a);vv=(vs-c)/(d-c)
                    trace_mask=np.asarray(direct,dtype=bool)
                    my,mx=trace_mask.shape
                    for eps in (-1.e-7,1.e-7):
                        ix=np.clip(np.floor((uu+eps)*mx).astype(int),0,mx-1)
                        iy=np.clip(np.floor((vv+eps)*my).astype(int),0,my-1)
                        included=trace_mask[iy[:,None],ix[None,:]]
                        use&=included[:-1,:-1]&included[1:,:-1]&included[:-1,1:]&included[1:,1:]
                else:continue
                if '_outside' in p:
                    seed_left,seed_right=p['_outside']
                    use&=((us[1:]<=seed_left+1.e-8)|(us[:-1]>=seed_right-1.e-8))[None,:]
                if not use.any():continue
                overlap |= use & (coverage!=0)
                use &= coverage==0
                if not use.any():continue
                origin=list(dict.fromkeys(frames+p['frames']))
                if len(origin)>6:continue
                frames=origin
                coverage[use]=p.get('_sourceClass',1)
                verts=np.zeros((44,64),dtype=bool)
                verts[:-1,:-1]|=use;verts[1:,:-1]|=use;verts[:-1,1:]|=use;verts[1:,1:]|=use
                pos=np.frombuffer(bytes.fromhex(p['rgb']),dtype='u1').reshape(44,64,3)
                x=np.clip((us-a)/(b-a)*63,0,63);y=np.clip((vs-c)/(d-c)*43,0,43)
                x0=np.minimum(x.astype(int),62);y0=np.minimum(y.astype(int),42)
                dx=(x-x0)[None,:,None];dy=(y-y0)[:,None,None]
                P=pos[y0[:,None],x0[None,:]]*(1-dx)+pos[y0[:,None],(x0+1)[None,:]]*dx
                Q=pos[(y0+1)[:,None],x0[None,:]]*(1-dx)+pos[(y0+1)[:,None],(x0+1)[None,:]]*dx
                verts&=~assigned_vertices
                pixels[verts]=(P*(1-dy)+Q*dy)[verts]
                assigned_vertices|=verts
            if len(frames)<2 or np.count_nonzero(coverage)<55:continue
            cell=L*(right-left)/63*(z1-z0)/43
            per_kind=[float(cell*np.count_nonzero(coverage==k)) for k in (1,2,3,4,5,6,7)]
            intersected=float(cell*np.count_nonzero(overlap))
            face={'row':row,'edge':edge,'frames':frames,'interval':[left,right,z0,z1],
                  'score':.86,'columns':64,'rows':44,'patches':1,'upper':low>=3.3,
                  'bottomJoin':[],'topJoin':[],'boundary':'dual-view-fold-edges-v1','binding':'same-wall-masked-v1','wholeWall':has_full,
                  'mask':''.join(str(int(v!=0)) for v in coverage.ravel()),
                  'rgb':np.rint(pixels).clip(0,255).astype('u1').tobytes().hex()}
            made.append((face,per_kind,intersected))
    # Tight render budget: promote outline evidence, then preserve the most
    # existing observed area, without duplicating a wall's sections.
    out=[];direct_rows=set();rowcounts={}
    for face,kinds,overlap in sorted(made,key=lambda m:(-bool(m[1][0]),-sum(m[1]),m[0]['row'])):
        row=face['row']
        if len(out)>=28 or rowcounts.get(row,0)>=8:continue
        rowcounts[row]=rowcounts.get(row,0)+1;out.append(face)
        for name,value in zip(('boundaryM2','landmarkM2','reacquiredM2','approximateM2','fullWallM2','directFullWallM2','connectedFullWallM2'),kinds):areas[name]+=value
        areas['directM2']+=sum(kinds)
        areas['overlapExcludedM2']+=overlap
        areas['directCharts']+=1;direct_rows.add(row)
    areas['directBuildings']=len(direct_rows)
    return out,areas


def plausible_wall_appearance(a,b):
    """Compare photographed wall appearance at a slightly coarser scale.
    A colour/exposure difference is allowed; a conflicting large shape is not.
    This never establishes the wall's pose or visibility by itself."""
    delta=a-b
    tone=np.median(delta,axis=(0,1))
    if np.max(abs(tone))>46 or np.ptp(tone)>26:return False
    def pool(v):
        return np.stack([np.stack([c.mean(axis=(0,1)) for c in np.array_split(row,min(8,row.shape[1]),axis=1)]) for row in np.array_split(v,6,axis=0)])
    lo,hi=pool(a),pool(b)
    residual=np.max(np.abs(lo-hi-tone[None,None,:]),axis=2)
    if np.median(residual)>20 or np.quantile(residual,.85)>37:return False
    if any(np.median(v)>27 for v in np.array_split(residual,3)):return False
    coarse_a,coarse_b=normalized(lo),normalized(hi)
    sa,sb=coarse_a.std(),coarse_b.std()
    if max(sa,sb)>30 and min(sa,sb)<9:return False
    if min(sa,sb)>9:
        ca=coarse_a-coarse_a.mean();cb=coarse_b-coarse_b.mean()
        if (ca*cb).sum()/max(1.e-8,np.linalg.norm(ca)*np.linalg.norm(cb))<.22:return False
    return True


def transfer_registered_faces(r,anchors,seeds,source_class=5):
    """Reproject visible original pixels to the complete registered mesh face.
    No local colour comparison is needed after validating a registration
    against known landmark observations and a second camera."""
    bs=r['buildings'];span=r['span'];ground=load_ground(r)
    data=[];audit=dict(registeredWholeWalls=0,modelWallM2=0.,visibleSampledM2=0.,blockedWallIntervals=0,noReferenceWalls=0)
    if ground is None:return data,audit
    polys=[Polygon(np.asarray(b['ring'])*span) for b in bs];tree=STRtree(polys)
    groups={}
    for m in seeds:groups.setdefault((m['row'],m['edge']),[]).append(m)
    for (i,k),rows in groups.items():
        b=bs[i];h=float(b['height']);ring=np.asarray(b['ring'])*span
        A,B=ring[k],ring[(k+1)%len(ring)];E=B-A;L=float(np.linalg.norm(E))
        if not (.75<=h<=80 and (1.2 if source_class==7 else 3.)<=L<=45):continue
        uses=[]
        for p in anchors:
            if (p['row'],p['edge'])!=(i,k):continue
            u0,u1,z0,z1=p['interval']
            for seed in rows:
                a,v,c,d=seed['interval']
                ow=min(u1,v)-max(u0,a);oh=min(z1,d)-max(z0,c)
                if ow<=.06 or oh<=.50*(d-c) or len(set(p['frames'])&set(seed['frames']))<1:continue
                uses.append(p);break
        if not uses:
            audit['noReferenceWalls']+=1;continue
        # Use the actual registered panorama as the primary image for the
        # whole face. Corroborating photographs can fill a blocked view.
        sources={}
        scores={}
        for p in sorted(uses,key=lambda q:-q['score']):
            if len(set(p['frames']))<2:continue
            for f in p['views']:
                if f['id'] not in sources and (len(sources)<4):
                    sources[f['id']]=(f,p['frames']);scores[f['id']]=p['score']
        if not sources:continue
        audit['registeredWholeWalls']+=1;audit['modelWallM2']+=h*L
        bands=[0.,min(h,3.30)]
        if h>3.30:bands.append(h)
        xy=A+np.linspace(0.,1.,64)[:,None]*E
        base=[ground(x/span) for x in xy]
        if None in base or max(base)-min(base)>2.0:continue
        for z0,z1 in zip(bands,bands[1:]):
            if not z1-z0>=.55:continue
            grid=np.empty((44,64,3));grid[:,:,:2]=xy[None,:,:]
            grid[:,:,2]=np.asarray(base)[None,:]+np.linspace(z0,z1,44)[:,None]
            mask=np.zeros((43,63),dtype=bool);rgb=np.zeros((44,64,3),dtype='f4')
            vertices=np.zeros((44,64),dtype=bool)
            owners=[]
            for fa,registered in sources.values():
                view_poly=photo_projection(fa,grid,coordinates=True)
                if view_poly is None:continue
                visible=np.array([all(clear_line(polys,tree,i,fa['xy'],A+t*E) for t in np.linspace((j+.02)/12,(j+.98)/12,3))
                                  for j in range(12)])
                audit['blockedWallIntervals']+=int((~visible).sum())
                origin=list(dict.fromkeys(owners+list(registered)))
                if len(origin)>6:continue
                # Resolve panorama seams cylindrically; samples near a pole
                # or over the published camera tilt are not source proof.
                delta=grid-fa['eye']
                vgood=np.abs(np.arctan2(delta[...,2],np.linalg.norm(delta[...,:2],axis=-1)))<=1.12
                xs=np.clip(np.floor(np.linspace(0.,12.,64)).astype(int),0,11)
                vgood&=visible[xs][None,:]
                good=vgood[:-1,:-1]&vgood[1:,:-1]&vgood[:-1,1:]&vgood[1:,1:]&~mask
                if not good.any():continue
                pixels=photo_projection(fa,grid)
                if pixels is None:continue
                owners=origin;mask|=good
                used=np.zeros((44,64),dtype=bool)
                used[:-1,:-1]|=good;used[1:,:-1]|=good;used[:-1,1:]|=good;used[1:,1:]|=good
                used&=~vertices;rgb[used]=pixels[used];vertices|=used
            if not mask.any() or len(owners)<2:continue
            audit['visibleSampledM2']+=L*(z1-z0)*int(mask.sum())/(43*63)
            data.append({'row':i,'edge':k,'frames':owners,'interval':[0.,1.,z0,z1],
                         '_sourceClass':source_class,'_shapeMask':mask.tolist(),
                         'rgb':np.rint(rgb).clip(0,255).astype('u1').tobytes().hex()})
    return data,audit


def collinear_between(ring,k):
    """Map splits do not create a new physical wall if the three edges share
    direction and plane. Bounds deliberately exclude corners and recesses."""
    n=len(ring);a,b,c,d=[ring[j%n] for j in (k-1,k,k+1,k+2)]
    e=b-a;f=c-b;g=d-c
    le,lf,lg=(np.linalg.norm(v) for v in (e,f,g))
    if not (1.2<=lf<3. and min(le,lg)>=max(3.,lf)):return False
    u=f/lf;normal=np.array([-u[1],u[0]])
    return bool(e@u/le>.9994 and g@u/lg>.9994 and max(abs((a-b)@normal),abs((d-c)@normal))<.18)


def connected_wall_registration(r,seeds,anchors,whole):
    """Register a missing map segment only with the SAME view pair as both
    neighbours and independent pixels actually observed on the segment."""
    span=r['span'];bs=r['buildings'];ground=load_ground(r)
    audit=dict(candidates=0,sharedCameraPairs=0,registrationAccepted=0,visibleSampledM2=0.,modelWallM2=0.)
    if ground is None:return [],audit
    polys=[Polygon(np.asarray(b['ring'])*span) for b in bs];tree=STRtree(polys)
    existing={(p['row'],p['edge']) for p in whole}
    index={}
    for p in anchors:index.setdefault((p['row'],p['edge']),[]).append(p)
    edges=[]
    for se in seeds:
        i,k=se['row'],se['edge'];b=bs[i];ring=np.asarray(b['ring'])*span;n=len(ring)
        if (i,k) in existing or not collinear_between(ring,k):continue
        prev,next_=(i,(k-1)%n),(i,(k+1)%n)
        if prev not in existing or next_ not in existing:continue
        audit['candidates']+=1
        statuses={}
        for q in index.get(prev,[]):
            for p in index.get(next_,[]):
                if q['score']<.82 or p['score']<.82:continue
                left,right=({f['id']:f for f in x['views']} for x in (q,p))
                shared=[]
                for id_ in sorted(set(left)&set(right)&set(se['frames'])):
                    x=left[id_];y=right[id_]
                    yaw=(float(x['az'])-float(y['az'])+180.)%360.-180.
                    if np.linalg.norm(x['eye']-y['eye'])<=.12 and max(abs(yaw),abs(float(x['pitch'])-float(y['pitch'])),abs(float(x['roll'])-float(y['roll'])))<=.65:
                        shared.append(x)
                if len(shared)!=2:continue
                if np.linalg.norm(shared[0]['xy']-shared[1]['xy'])<3.3:continue
                ids=tuple(f['id'] for f in shared)
                statuses.setdefault(ids,shared)
        A=ring[k];E=ring[(k+1)%n]-A
        a,v,z0,z1=se['interval'];xy=A+np.linspace(a,v,64)[:,None]*E
        base=[ground(x/span) for x in xy]
        if None in base or max(base)-min(base)>.95:continue
        xyz=np.empty((44,64,3))
        xyz[:,:,:2]=xy[None,:,:];xyz[:,:,2]=np.asarray(base)[None,:]+np.linspace(z0,z1,44)[:,None]
        seed_rgb=np.frombuffer(bytes.fromhex(se['rgb']),dtype='u1').reshape(44,64,3).astype(float)
        for ids,fs in statuses.items():
            audit['sharedCameraPairs']+=1
            if not all(clear_line(polys,tree,i,f['xy'],A+t*E) for f in fs for t in np.linspace(a,v,5)):continue
            p=comparable_pair(*fs,xyz)
            if p is None:continue
            local=visible_rgb_mask(*p,np.ones(8,bool))
            # Spatially distributed confirmation of a seed already measured
            # under depth control; one window-sized coincidence is not enough.
            if local.sum()<8 or np.count_nonzero(local.any(axis=0))<4 or np.count_nonzero(local.any(axis=1))<2:continue
            raws=[photo_projection(f,xyz) for f in fs]
            if any(z is None for z in raws):continue
            # Existing seed confirms the correct world-facing wall. The
            # whole extension then samples original pixels with no rematch.
            def seed_agrees(rgb):
                diff=seed_rgb-rgb;tone=np.median(diff,axis=(0,1))
                return np.max(abs(tone))<=22 and np.median(np.max(abs(diff-tone),axis=2))<=19
            if not any(seed_agrees(rgb) for rgb in raws):continue
            edges.append({**se,'frames':list(ids),'views':tuple(fs),'score':.94})
            existing.add((i,k));audit['registrationAccepted']+=1
            break
    data,q=transfer_registered_faces(r,edges,edges,source_class=7) if edges else ([],{})
    audit.update(q)
    return data,audit


def add_anchor_observations(r,evidence,folds):
    """New acquisition from 0.3.162 logic, not the old rendered/cache format."""
    scopes=runpy.run_path(str(Path(__file__).with_name('street-facade-anchors162.py')))
    restored=scopes['restored_anchor_panels']
    restored.__globals__['read_photo']=read_photo
    seeds,extended,wide_approx,audit,restored_anchors=restored(r,plausible_wall_appearance)
    observations={}
    for m in folds.get('photoSurvey',[]):
        if 'widthM' in m:
            observations.setdefault((m['row'],m['edge']),[]).append(m['widthM'])
    audit.update(seedPanels=len(seeds),mappedDimensionsUsed=0,photoDimensionsUsed=0)
    for seed,wide in zip(seeds,extended):
        evidence.append({**seed,'_shapeMask':[[True]],'_sourceClass':2})
        if wide is seed:continue
        i,k=seed['row'],seed['edge']
        b=r['buildings'][i];height=float(b['height']);ring=np.asarray(b['ring'])*r['span']
        l=float(np.linalg.norm(ring[(k+1)%len(ring)]-ring[k]))
        values=observations.get((i,k),[])
        # Use a consistent photographed width, otherwise the known mapped
        # edge bounds are the scale, not a claimed photo measurement.
        lambda_width=float(np.median(values)) if len(values)>=2 and max(values)-min(values)<=.32 else l
        if lambda_width<=0 or not np.isfinite(lambda_width):continue
        a,v,z0,z1=seed['interval'];s0,s1,bottom,top=wide['interval']
        # Only add retrievable neighbouring image content inside the measured
        # same-wall interval. The centre remains the independently verified seed.
        extension=(a-s0+s1-v)*lambda_width
        if not (.15<=extension<=4.5 and .25<=bottom<top<=height-.25+1.e-5):continue
        audit['photoDimensionsUsed' if lambda_width!=l else 'mappedDimensionsUsed']+=1
        evidence.append({**wide,'_shapeMask':[[True]],'_sourceClass':3,'_outside':(a,v)})
    for strict,approx in zip(extended,wide_approx):
        if approx is strict:continue
        i,k=strict['row'],strict['edge']
        b=r['buildings'][i];height=float(b['height'])
        ring=np.asarray(b['ring'])*r['span']
        l=float(np.linalg.norm(ring[(k+1)%len(ring)]-ring[k]))
        a,v,z0,z1=strict['interval'];s0,s1,bottom,top=approx['interval']
        extension=(a-s0+s1-v)*l
        if not (.12<=extension<=2.7 and .25<=bottom<top<=height-.25+1.e-5):continue
        evidence.append({**approx,'_shapeMask':[[True]],'_sourceClass':4,'_outside':(a,v)})
    full,whole=transfer_registered_faces(r,restored_anchors,seeds)
    evidence.extend(full)
    audit['fullWall']=whole
    connected,report=connected_wall_registration(r,seeds,restored_anchors,full)
    evidence.extend(connected)
    audit['connectedWall']=report
    return audit


def main(r):
    global _decoded_bytes
    _decoded.clear();_decoded_bytes=0
    evidence=[];registered=[]
    folds=folded_faces(r,evidence,registered) if r['frames'] else {}
    anchors=add_anchor_observations(r,evidence,folds) if r['frames'] else {}
    direct,whole=transfer_registered_faces(r,registered,registered,source_class=6) if registered else ([],{})
    evidence.extend(direct)
    charts,stats=chart_face_tiles(evidence,r['buildings'],r['span'])
    return {'checked':folds.get('pairTests',0),'quality':{'foldBoundaryFaces':folds,'landmarkReprojection':anchors,
            'directWholeWall':whole,'wallFaceCharts':stats,'legacyDrawPanels':0},'matches':charts}


if __name__=='__main__':
    print(json.dumps(main(json.loads(Path(sys.argv[1]).read_text(encoding='utf8'))),separators=(',',':')))
