"""Estimate a matched cast shadow in an individually dated ground-registered frame."""
import json, math, sys
from PIL import Image
import numpy as np
from shadow_clock import date_fit

def ground_raster(rgb, frame, span):
    # North-up sample of the original pinhole image on the independent DEM.
    # Outside-valid pixels remain NaN so a black crop edge is never a shadow.
    P=frame['pin'];p=P['p'];n=max(128,min(600,round(span/max(.24,frame['gsd']))))
    g=frame['ground'];mx,my,ms=g['transform'];dem=np.asarray(g['meters'],dtype=float)
    yy,xx=np.mgrid[:n,:n];u=(xx+.5)/n;v=(yy+.5)/n
    gx=(u-mx)/ms*(len(dem)-1);gy=(v-my)/ms*(len(dem)-1)
    valid=(gx>=0)&(gx<len(dem)-1)&(gy>=0)&(gy<len(dem)-1)
    ix=np.clip(np.floor(gx).astype(int),0,len(dem)-2);iy=np.clip(np.floor(gy).astype(int),0,len(dem)-2)
    f=gx-ix;t=gy-iy
    z=(1-t)*((1-f)*dem[iy,ix]+f*dem[iy,ix+1])+t*((1-f)*dem[iy+1,ix]+f*dem[iy+1,ix+1])
    lon=(u+p['x'])/131072*2*math.pi-math.pi
    lat=np.arctan(np.sinh(math.pi*(1.-2.*(v+p['y'])/131072)))
    sin=np.sin(lat);N=6378137./np.sqrt(1.-.0066943799901413165*sin*sin)
    pos=np.stack(((N+z)*np.cos(lat)*np.cos(lon),(N+z)*np.cos(lat)*np.sin(lon),(N*(1.-.00669437999014)+z)*sin),axis=-1)
    cam=(pos-np.asarray(P['C']))@np.asarray(P['R'])
    px=cam@np.asarray(P['K']).T
    valid&=np.isfinite(z)&(px[...,2]>1.)
    with np.errstate(divide='ignore',invalid='ignore'):
        a=np.where(valid,px[...,0]/px[...,2],-1.);b=np.where(valid,px[...,1]/px[...,2],-1.)
    hh,ww=rgb.shape[:2];valid&=(a>=0)&(a<ww-1)&(b>=0)&(b<hh-1)
    output=np.full((n,n,3),np.nan,dtype='f4')
    output[valid]=rgb[b[valid].astype(int),a[valid].astype(int)]
    return output

def analyze(frame, rings, span):
    rgb = np.asarray(Image.open(frame['file']).convert('RGB'), dtype=np.float32)
    if frame.get('pin') is not None:
        if not frame.get('ground'):return [],None
        rgb=ground_raster(rgb,frame,span)
    h,w = rgb.shape[:2]
    grey = rgb @ np.array([.2126,.7152,.0722],dtype=np.float32)
    x,y,s = frame['transform']
    # Input is north-up; all distances below are ground metres, never pixels.
    step = max(span*s/min(h,w),frame['gsd'])
    stride=max(step,.45)
    den = span
    ground=frame.get('ground')
    g=np.asarray(ground['meters'],dtype=float) if ground else None
    def z(p):
        if ground is None: return None
        gx,gy,gs=ground['transform']
        v=(p-[gx,gy])/gs*(len(g)-1)
        if min(v)<0 or max(v)>=len(g)-1: return None
        i,j=np.floor(v).astype(int); u,t=v-[i,j]
        if not np.isfinite(g[j:j+2,i:i+2]).all(): return None
        return (1-t)*((1-u)*g[j,i]+u*g[j,i+1])+t*((1-u)*g[j+1,i]+u*g[j+1,i+1])
    def intensity(points):
        uv=(points-[x,y])/s
        if np.any(uv<.005) or np.any(uv>=.995): return None
        q=grey[(uv[:,1]*h).astype(int),(uv[:,0]*w).astype(int)]
        return q if np.isfinite(q).all() else None
    prepared=[]
    for q in rings:
        p=np.array(q); prepared.append((p,p.min(axis=0),p.max(axis=0)))
    def occupied(points,idx):
        lo,hi=points.min(axis=0),points.max(axis=0)
        for n,(poly,lower,upper) in enumerate(prepared):
            if n==idx or np.any(lo>upper) or np.any(hi<lower): continue
            ins=np.zeros(len(points),dtype=bool);u,v=points.T
            for i,(ax,ay) in enumerate(poly):
                bx,by=poly[(i+1)%len(poly)]
                if abs(by-ay)>1e-12:
                    ins ^= ((ay>v)!=(by>v)) & (u<(bx-ax)*(v-ay)/(by-ay)+ax)
            if ins.any(): return True
        return False
    estimate=None
    if frame.get('sun') is None:
        estimate=date_fit(frame,grey,z,occupied,span)
        if not estimate or estimate.get('state')!='held-out-verified':return [],estimate
        frame={**frame,'sun':estimate['sun']}
    a,e=map(math.radians,frame['sun']);d=np.array([-math.sin(a),math.cos(a)])
    across=np.array([-d[1],d[0]]);tangent=math.tan(e)
    results=[]
    for idx,(ring,_,__) in enumerate(prepared):
        if np.ptp(ring @ across)*den < 3*step: continue
        if ground is None: continue
        candidates=[]
        for i,p in enumerate(ring):
            q=ring[(i+1)%len(ring)]
            if min(p@d,q@d) < max(ring@d)-max(step*2,2.)/den: continue
            if abs((q-p)@across)*den<2.5*step: continue
            lengths=np.arange(1,min(205,math.ceil(90/stride)))*stride
            matches=[]
            for frac in (.25,.5,.75):
                origin=p+frac*(q-p); b=z(origin)
                line=origin+lengths[:,None]*d/den
                valid=np.all((line>[x+.006*s,y+.006*s])&(line<[x+.994*s,y+.994*s]),axis=1)
                clipped=np.flatnonzero(~valid)
                if clipped.size:line=line[:clipped[0]]
                if len(line)<7:continue
                values=intensity(line)
                if values is None or b is None or len(values)<7: continue
                for j in range(3,len(values)-2):
                    dark=float(np.median(values[:j])); bright=float(np.median(values[j:j+3]))
                    if bright-dark<max(17,.20*bright) or np.max(values[:j])>dark+.66*(bright-dark): continue
                    if occupied(line[:j+2],idx): break
                    flank=line[:j]+across*(np.ptp(ring@across)+step/den)
                    side=intensity(flank)
                    if side is None or np.median(side)<dark+.30*(bright-dark): continue
                    dist=(lengths[j-1]+lengths[j])/2
                    tip_z=z(origin+dist*d/den)
                    # Midpoints guard against intervening terrain and receivers that
                    # are substantially uphill/downhill from the inferred light ray.
                    mids=[z(origin+dist*f*d/den) for f in (.25,.5,.75)]
                    if tip_z is None or any(k is None for k in mids): break
                    height=dist*tangent+tip_z-b
                    if not 2.5<=height<=160 or any(v>b+height-dist*f*tangent+.5 for f,v in zip((.25,.5,.75),mids)): break
                    matches.append((float(height),float(dist))); break
            if len(matches)>=2:
                hh,ll=np.median(matches,axis=0)
                if np.ptp([m[0] for m in matches])<=max(1.,step*tangent*1.75,.2*hh):
                    candidates.append((len(matches),float(hh),float(ll),i))
        if candidates:
            supports,hh,ll,edge=max(candidates,key=lambda m:m[0])
            results.append(dict(index=idx,height=hh,length=ll,edge=edge,rays=supports,uncertainty=max(.35,stride*tangent),source=frame['id']))
    return results,estimate

def facade(rgb, q):
    # Projective rectification of an independently registered, visible wall.
    # q is in original image coordinates, left/right along the matched edge,
    # ordered bottom-left, bottom-right, top-right, top-left.
    q=np.array(q,dtype=float)
    if q.shape!=(4,2) or np.any(q<.002) or np.any(q>.998): return None
    h,w=rgb.shape[:2]
    edges=np.roll(q,-1,axis=0)-q
    a,b=edges.T;c,d=np.roll(edges,-1,axis=0).T
    turns=a*d-b*c
    if not (min(turns)>1e-5 or max(turns)<-1e-5) or min(np.linalg.norm(edges*[w,h],axis=1))<6: return None
    matrix=[]; values=[]
    for (u,v),(x,y) in zip(((0,0),(1,0),(1,1),(0,1)),q):
        matrix.extend([[u,v,1,0,0,0,-x*u,-x*v],[0,0,0,u,v,1,-y*u,-y*v]])
        values.extend([x,y])
    M=np.array([*np.linalg.solve(matrix,values),1]).reshape(3,3)
    colors=[]
    for v in (0,.25,.5,.75,1):
        for u in (0,1/3,2/3,1):
            p=M@[.06+.88*u,.06+.88*v,1]
            if abs(p[2])<1e-5:return None
            x,y=p[:2]/p[2]
            if not 0<x<1 or not 0<y<1:return None
            rr=rgb[int(y*h),int(x*w)]
            colors.append('#'+''.join('%02x'%int(c) for c in rr))
    return colors

if __name__=='__main__':
    d=json.load(sys.stdin)
    out=[]; walls=[]; clocks=[]
    for frame in d['frames']:
        try:
            heights,clock=analyze(frame,d['rings'],d['span'])
            out.extend(heights)
            if clock:clocks.append(dict(source=frame['id'],**clock))
            if frame.get('facades'):
                rgb=np.asarray(Image.open(frame['file']).convert('RGB'))
                for f in frame['facades']:
                    c=facade(rgb,f['quad'])
                    if c:walls.append(dict(index=f['index'],edge=f['edge'],source=frame['id'],colors=c))
        except (OSError, ValueError, KeyError, np.linalg.LinAlgError): pass
    print(json.dumps(dict(heights=out,walls=walls,clocks=clocks),allow_nan=False))
