"""Photo colors for a small mapped wall interval, only after an independent second view agrees."""
import hashlib,json,sys
from pathlib import Path
from PIL import Image
import numpy as np
from shapely.geometry import LineString, Point, Polygon
from shapely.strtree import STRtree

W,H=16,18

def normalized(a):
    v=(a[...,0]+2*a[...,1]+a[...,2])*.25
    return v

def agreement(a,b):
    a=normalized(a);b=normalized(b)
    if min(a.std(),b.std())<9 or min(np.ptp(a),np.ptp(b))<35:return -1.
    def corr(a,b):
        a=a.ravel()-np.mean(a);b=b.ravel()-np.mean(b)
        s=np.linalg.norm(a)*np.linalg.norm(b)
        return float(a@b/s) if s>1e-5 else -1.
    rgb=corr(a,b)
    gx=corr(np.diff(a,axis=1),np.diff(b,axis=1))
    gy=corr(np.diff(a,axis=0),np.diff(b,axis=0))
    if min(gx,gy)<.25:return -1.
    if any(corr(a[x,y],b[x,y])<.48 for x in (slice(0,H//2),slice(H//2,None)) for y in (slice(0,W//2),slice(W//2,None))):return -1.
    if np.median(np.abs(np.median(a,axis=0)-np.median(b,axis=0)))>26:return -1.
    return .76*rgb+.12*(gx+gy)

def read_photo(f):
    p=Path(f['image'])
    if not p.is_file() or not 4<=p.stat().st_size<=5*1024*1024:return None
    b=p.read_bytes()
    if hashlib.sha256(b).hexdigest()!=f['sha']:return None
    from io import BytesIO
    with Image.open(BytesIO(b)) as im:
        w,h=im.size
        if w<4 or w>8192 or abs(w/h-2)>.025 or im.format!='JPEG':return None
        return np.asarray(im.convert('RGB'),dtype='f4')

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


def stitch(group):
    """Only intersect patches registered to this same footprint edge. Keep exact photos elsewhere."""
    connected=[group[0]]
    ups,downs=group[0]['interval'][2:]
    lo,hi=group[0]['interval'][:2]
    for q in group[1:]:
        a,b,y0,y1=q['interval']
        if len(connected)>=3 or (y0,y1)!=(ups,downs):continue
        if min(b,hi)-max(a,lo)<.035 or max(hi,b)-min(lo,a)>(hi-lo)+.36:continue
        if a>=lo-.015 and b<=hi+.015:continue
        if len(set(q['frames']).union(*(set(c['frames']) for c in connected)))>6:continue
        connected.append(q);lo=min(a,lo);hi=max(b,hi)
    channels=[];weights=[];sources=[]
    for sample in connected:
        a,b=sample['interval'][:2]
        f,other=sample['views']
        for source_id in sample['frames']:
            if source_id not in sources:sources.append(source_id)
        ts=np.linspace(lo,hi,64)
        coords=sample['anchor']+ts[:,None]*sample['edge_vector']
        valid=(ts>=a-1.e-6)&(ts<=b+1.e-6)
        grid=np.zeros((44,64,3));grid[:,:,:2]=coords
        levels=[sample['ground'](c/sample['span']) for c in coords]
        if None in levels:return None
        grid[:,:,2]=np.asarray(levels)[None,:]+np.linspace(ups,downs,44)[:,None]
        first=photo_projection(f,grid);second=photo_projection(other,grid)
        if first is None or second is None:return None
        # Center all output on genuine imagery, selecting a sharply projected primary
        # locally, with a bounded neutral exposure match rather than spatial smoothing.
        delta=np.median((first-second)[:,valid],axis=(0,1)).clip(-14,14)
        second=(second+delta).clip(0,255)
        luminance_delta=np.abs(normalized(first)-normalized(second))
        g=lambda im:np.hypot(*np.gradient(normalized(im)))
        detail=np.maximum(g(first),g(second))
        mix=np.where((luminance_delta<12)&(detail<8),.20,0.)[:,:,None]
        channels.append(first*(1.-mix)+second*mix)
        weights.append(np.where(valid,np.maximum(.08,np.minimum(ts-a,b-ts)),0.)[None,:,None])
    ref=channels[0]
    for j in range(1,len(channels)):
        overlap=(weights[0]>0)&(weights[j]>0)
        x=overlap.ravel()
        if np.count_nonzero(x)<3:return stitch(group[:1])
        delta=ref[:,x]-channels[j][:,x]
        correction=np.median(delta,axis=(0,1))
        if np.max(np.abs(correction))>42 or np.median(np.abs(delta-correction))>24:return stitch(group[:1])
        channels[j]=(channels[j]+correction.clip(-22,22)).clip(0,255)
    weight=np.sum(weights,axis=0)
    if np.any(weight<=0):return stitch(group[:1]) if len(group)>1 else None
    smooth=sum(c*w for c,w in zip(channels,weights))/weight
    selected=np.argmax(np.concatenate(weights,axis=0),axis=0).ravel()[None,:]
    sharp=np.stack(channels)[selected,np.arange(44)[:,None],np.arange(64)[None,:]]
    grad=np.hypot(*np.gradient(normalized(sharp)))
    col=np.where((grad>=8)[...,None],sharp,smooth)
    return {'row':group[0]['row'],'edge':group[0]['edge'],'frames':sources,
            'interval':[lo,hi,ups,downs],'score':group[0]['score'],'columns':64,'rows':44,
            'patches':len(connected),'upper':group[0]['upper'],'rgb':np.rint(col).clip(0,255).astype('u1').tobytes().hex()}



def join_bands(matches):
    """Use only independently matched overlap, never fill an uncovered vertical strip."""

    for m in matches:
        m['pixels']=np.frombuffer(bytes.fromhex(m['rgb']),dtype=np.uint8).reshape(44,64,3).astype('f4')
        m['bottomJoin']=[];m['topJoin']=[]
    for low in sorted(matches,key=lambda m:m['interval'][2]):
        for high in matches:
            if low['row']!=high['row'] or low['edge']!=high['edge'] or high['bottomJoin']:continue
            a,b,l0,l1=low['interval'];c,d,h0,h1=high['interval']
            if not (l0<h0<l1<h1 and .04<l1-h0<.24):continue
            u,v=max(a,c),min(b,d)
            if v-u<.09:continue
            xs=np.linspace(u,v,64)
            h=(h0+l1)/2.
            def cross(m):
                x0,x1,z0,z1=m['interval'];p=m['pixels']
                yy=np.clip((h-z0)/(z1-z0)*43,0,42.99999);y=int(yy)
                line=p[y]*(1-yy+y)+p[y+1]*(yy-y)
                return np.column_stack([np.interp(xs,np.linspace(x0,x1,64),line[:,k]) for k in range(3)])
            A,B=cross(low),cross(high);diff=A-B;shift=np.median(diff,axis=0)
            if np.max(np.abs(shift))>36 or np.median(np.abs(diff-shift))>19:continue
            target=(A+B+shift.clip(-14,14))/2.
            for m,key in ((low,'topJoin'),(high,'bottomJoin')):
                x0,x1,z0,z1=m['interval'];pix=m['pixels']
                scale=np.linspace(z0,z1,44)
                if key=='topJoin':m['interval'][3]=h
                else:m['interval'][2]=h
                zs=np.linspace(m['interval'][2],m['interval'][3],44)
                tmp=np.array([[np.interp(zs,scale,pix[:,x,c]) for c in range(3)] for x in range(64)]).transpose(2,0,1)
                row=43 if key=='topJoin' else 0
                cols=np.linspace(x0,x1,64)
                ok=(cols>=u)&(cols<=v)
                tmp[row,ok]=np.column_stack([np.interp(cols[ok],xs,target[:,k]) for k in range(3)])
                m['pixels']=tmp;m[key]=[float(u),float(v)]
    for low in sorted(matches,key=lambda m:m['interval'][2]):
        for high in matches:
            if low['row']!=high['row'] or low['edge']!=high['edge']:continue
            _,_,l0,l1=low['interval'];_,_,h0,h1=high['interval']
            if not (l0<h0<l1<h1 and .04<l1-h0<.24):continue
            mid=(h0+l1)/2.
            for m,index in ((low,3),(high,2)):
                z0,z1=m['interval'][2:];m['interval'][index]=mid
                src=np.linspace(z0,z1,44);dst=np.linspace(*m['interval'][2:],44)
                pix=m['pixels']
                m['pixels']=np.array([[np.interp(dst,src,pix[:,x,c]) for c in range(3)] for x in range(64)]).transpose(2,0,1)
    for m in matches:
        m['rgb']=np.rint(m.pop('pixels')).clip(0,255).astype('u1').tobytes().hex()


def spatial_agreement(a,b):
    # Require the match in two independent checkerboard halves and not just a
    # dominant horizontal line. Check that both separated subsets agree.
    y,x=np.indices(a.shape[:2]);mask=((x//4+y//3)%2)==0
    ga=normalized(a);gb=normalized(b)
    def corr(x,y):
        x=x-x.mean();y=y-y.mean();d=np.linalg.norm(x)*np.linalg.norm(y)
        return float(x@y/d) if d>1e-5 else -1.
    return min(corr(ga[mask],gb[mask]),corr(ga[~mask],gb[~mask]))

def calibrated_wall_pair(fa,fb,xyz,normal,a,b,check,raw):
    if check['poseTests']>=78 or raw<.64:return None
    check['poseTests']+=1
    # Optimise local pose deltas only around the supplied georeference, never
    # move the wall or borrow pixels from a different plane. Search one camera,
    # then use a third independent camera as a separate admission control.
    candidates=[]
    for az,tilt,shift in [(0.,0.,0.),(-.85,0.,0.),(.85,0.,0.),(-1.55,0.,0.),(1.55,0.,0.),
                          (0.,-.85,0.),(0.,.85,0.),(0.,0.,-.30),(0.,0.,.30)]:
        f={**fb,'az':fb['az']+az,'pitch':fb['pitch']+tilt}
        eye=f['eye'].copy();eye[:2]+=shift*normal;f['eye']=eye
        p=photo_projection(f,xyz)
        if p is None:continue
        s=agreement(a,p)
        if s>=.865 and s>=raw+.023:candidates.append((s,f,p,az,tilt,shift))
    if not candidates:return None
    score,frame,patch,az,tilt,shift=max(candidates,key=lambda item:item[0])
    if spatial_agreement(a,patch)<.81:return None
    controls=[]
    for delta in (-1.45,-.68,.68,1.45):
        test=xyz.copy();test[:,:,:2]+=delta*normal[None,None,:]
        left=photo_projection(fa,test);right=photo_projection(frame,test)
        if left is None or right is None:return None
        controls.append(agreement(left,right))
    if score<max(controls)+.050:
        check['poseAmbiguousPlane']+=1;return None
    return score,frame,patch,(az,tilt,shift)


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


def joint_pair(fa,fb,xyz,normal,raw):
    tangent=np.asarray([-normal[1],normal[0]])
    def trial(d):
        az,pitch,n,t=d
        eye=fb['eye'].copy();eye[:2]+=n*normal+t*tangent
        f={**fb,'az':fb['az']+az,'pitch':fb['pitch']+pitch,'eye':eye}
        p=comparable_pair(fa,f,xyz)
        return (agreement(*p),f,p) if p is not None else (-1.,f,None)
    d=np.zeros(4);score,f,p=trial(d)
    for steps in ((1.1,.65,.29,.29),(.45,.33,.15,.15)):
        for i,h in enumerate(steps):
            for sign in (-1,1):
                v=d.copy();v[i]+=h*sign
                s,g,q=trial(v)
                if s>score:score,d,f,p=s,v,g,q
    if p is None or score<.865 or score<raw+.023 or spatial_agreement(*p)<.81:return None
    for shift in (-1.45,-.68,.68,1.45):
        q=xyz.copy();q[:,:,:2]+=shift*normal
        p=comparable_pair(fa,f,q)
        if p is None or score<agreement(*p)+.07:return None
    return score,f,d


def analyse(r,extended,local=False,legacy=False,pose=False,adapt=False):
    poseAudit={'poseTests':0,'poseThirdUnsupported':0,'poseAmbiguousPlane':0,'poseValidated':0,'scaleTests':0,'scaleMatches':0,'jointTests':0,'jointValidated':0,'jointUnsupported':0,'jointSamples':[],'samples':[]}
    losses={'directionOrRange':0,'occlusion':0,'groundMismatch':0,'independentPair':0,'lowResolutionChecked':0,'photoAppearance':0,'depthControl':0}
    span=r['span'];ground=load_ground(r)
    if ground is None:return {}
    fs=[]
    for f in (r['frames'] if extended else [f for f in r['frames'] if f.get('catalogRank',0)<12]):
        im=read_photo(f)
        z=ground(f['uv'])
        if im is not None and z is not None and (not legacy or im.shape[1]>=1200):
            xy=np.asarray(f['uv'])*span
            fs.append({**f,'im':im,'xy':xy,'eye':np.array([*xy,z+float(f.get('eyeHeight',2.20))])})
    bs=r['buildings'];polys=[Polygon(np.array(b['ring'])*span) for b in bs];tree=STRtree(polys)
    checked=0;scored=0;best=-1.;accepted=[]; upper={'eligibleViewPairs':0,'lowResolutionChecked':0,'rejectedVisibility':0,'rejectedAppearance':0,'rejectedDepth':0,'acceptedPairs':0,'eligibleCameras':0}
    for i,b in enumerate(bs):
        ring=np.array(b['ring'])*span
        if not polys[i].is_valid:continue
        sense=1 if polys[i].exterior.is_ccw else -1
        ceil=min(2.85,float(b['height'])-.35)
        if ceil<2.3:continue
        for k,A in enumerate(ring):
            B=ring[(k+1)%len(ring)];edge=B-A;L=np.linalg.norm(edge)
            if L<2.5 or L>70:continue
            normal=sense*np.array([edge[1],-edge[0]])/L
            for mid in ([.22,.42,.58,.78] if local else ([.5] if L<8 else ([.3,.5,.7,.16,.84] if extended else [.3,.5,.7]))):
                width=min(.7,(2.70 if local else 4.8)/L)
                lo=max(.10,mid-width/2.);hi=min(.90,mid+width/2.)
                if hi-lo<.18 or (local and (hi-lo)*L<1.75):continue
                center=A+edge*((lo+hi)*.5)
                lo3=A+lo*edge;hi3=A+hi*edge
                cams=[]
                for f in fs:
                    diff=f['xy']-center;dist=np.linalg.norm(diff)
                    if not (2.5 if local and not legacy else 3.3)<=dist<=(72 if pose else 45 if local and not legacy else 27) or diff@normal/dist<(.23 if pose else .33 if local and not legacy else .56):
                        losses['directionOrRange']+=1;continue
                    if not all(clear_line(polys,tree,i,f['xy'],p) for p in (lo3,center,hi3)):
                        losses['occlusion']+=1;continue
                    cams.append((dist,f))
                if len(cams)<2:continue
                uv=np.linspace(lo,hi,W)
                xys=A+uv[:,None]*edge
                level=[ground(x/span) for x in xys]
                if None in level or max(level)-min(level)>.95:
                    losses['groundMismatch']+=1;continue
                bands=[(.65,ceil,False)]
                for bottom in ((2.74,4.99,7.24,9.49) if extended and not local else (2.74,4.99)):
                    top=min(bottom+2.36,float(b['height'])-.50)
                    if top-bottom>=1.2:bands.append((bottom,top,True))
                for bottom,top,high in bands:
                    hh=np.linspace(bottom,top,H)
                    xyz=np.zeros((H,W,3));xyz[:,:,:2]=xys
                    xyz[:,:,2]=np.array(level)[None,:]+hh[:,None]
                    choices=[]
                    for _,f in sorted(cams,key=lambda v:v[0])[:(9 if extended else 6)]:
                        if local and not high:
                            pix=photo_projection(f,xyz,coordinates=True)
                            if pix is not None and float(np.min(np.ptp(pix[1],axis=0)))<22:
                                losses['lowResolutionChecked']+=1
                                if legacy:continue
                        if high:
                            if upper['eligibleViewPairs']>=(850 if extended else 620):continue
                            delta=xyz[1:-1,1:-1,:]-f['eye']
                            slope=np.arctan2(delta[...,2],np.linalg.norm(delta[...,:2],axis=-1))
                            if np.min(slope)<0 or np.max(slope)>(1.08 if local and not legacy else .76 if extended else .68) or np.linalg.norm(f['xy']-center)<(3.4 if local and not legacy else 7.5):
                                upper['rejectedVisibility']+=1;continue
                            pix=photo_projection(f,xyz,coordinates=True)
                            if pix is None:continue # Outside the actual photograph, not a resolution rejection
                            xx,yy,pw=pix
                            dxx=(np.diff(xx,axis=1)+pw/2)%pw-pw/2
                            horiz=float(np.min(np.sum(np.hypot(dxx,np.diff(yy,axis=1)),axis=1)))
                            vert=float(np.min(np.sum(np.abs(np.diff(yy,axis=0)),axis=0)))
                            if horiz<34 or vert<19:
                                upper['lowResolutionChecked']+=1
                                if legacy:continue
                            upper['eligibleCameras']+=1
                        rgb=photo_projection(f,xyz)
                        if rgb is not None:choices.append((f,rgb))
                    for ai,(fa,a) in enumerate(choices):
                        for fb,bv in choices[ai+1:]:
                            if fa['id']==fb['id'] or fa['date'][:10]!=fb['date'][:10] or fa['producer']!=fb['producer']:continue
                            baseline=np.linalg.norm(fa['xy']-fb['xy'])
                            if not 3.3<baseline<18:
                                losses['independentPair']+=1;continue
                            va=fa['xy']-center;vb=fb['xy']-center
                            if np.dot(va,vb)/(np.linalg.norm(va)*np.linalg.norm(vb))>.990:continue
                            if checked>=2400:continue
                            checked+=1
                            if high:upper['eligibleViewPairs']+=1
                            score=agreement(a,bv);best=max(best,score)
                            verified_pose=None;checking=fb;proof_frame=None;use_common=False
                            if pose and score<.865 and score>=.64:
                                maybe=calibrated_wall_pair(fa,fb,xyz,normal,a,bv,poseAudit,score)
                                if maybe is not None:
                                    adjusted_score,adjusted_frame,adjusted_patch,delta=maybe
                                    peers=[(other,pix) for other,pix in choices if other['id'] not in (fa['id'],fb['id'])
                                           and other['date'][:10]==fa['date'][:10] and other['producer']==fa['producer']
                                           and min(np.linalg.norm(other['xy']-f['xy']) for f in (fa,fb))>2.4
                                           and min(agreement(a,pix),agreement(adjusted_patch,pix))>=.80]
                                    if peers:
                                        score,checking,verified_pose=adjusted_score,adjusted_frame,delta;proof_frame=peers[0][0]['id']
                                        poseAudit['poseValidated']+=1
                                        if len(poseAudit['samples'])<8:poseAudit['samples'].append({'row':i,'edge':k,'frame':fb['id'],'yawDeltaDeg':delta[0],'pitchDeltaDeg':delta[1],'normalOffsetM':delta[2],'supportedBy':peers[0][0]['id'],'score':round(score,5)})
                                    else:poseAudit['poseThirdUnsupported']+=1
                            if adapt and poseAudit['scaleTests']<96 and .30<=score<.865:
                                poseAudit['scaleTests']+=1
                                common=comparable_pair(fa,fb,xyz,a,bv)
                                if common is not None:
                                    matched=agreement(*common)
                                    if matched>=.865 and matched>=score+.018 and spatial_agreement(*common)>=.81:
                                        score=matched;use_common=True
                                        poseAudit['scaleMatches']+=1
                            if adapt and poseAudit['jointTests']<24 and .48<=score<.865:
                                poseAudit['jointTests']+=1
                                joint=joint_pair(fa,fb,xyz,normal,score)
                                if joint is not None:
                                    adjusted_score,adjusted_frame,d=joint
                                    for peer,_ in choices:
                                        if peer['id'] in (fa['id'],fb['id']) or peer['date'][:10]!=fa['date'][:10] or peer['producer']!=fa['producer'] or min(np.linalg.norm(peer['xy']-f['xy']) for f in (fa,fb))<=2.4:continue
                                        p,q=comparable_pair(fa,peer,xyz),comparable_pair(adjusted_frame,peer,xyz)
                                        if p is not None and q is not None and min(agreement(*p),agreement(*q))>=.80:
                                            score,checking,proof_frame=adjusted_score,adjusted_frame,peer['id'];use_common=True
                                            poseAudit['jointValidated']+=1
                                            if len(poseAudit['jointSamples'])<8:poseAudit['jointSamples'].append(dict(row=i,edge=k,frame=fb['id'],supportedBy=proof_frame,delta=[float(v) for v in d],score=round(score,5)))
                                            break
                                    else:poseAudit['jointUnsupported']+=1
                            if score<((.82 if local else .79) if legacy else .84):
                                losses['photoAppearance']+=1;
                                if high:upper['rejectedAppearance']+=1
                                continue
                            # Wrong depth is our negative control: if the imagery would match
                            # equally well on a parallel or foreground plane, do not assign it.
                            controls=[]
                            for shift in [-1.45,1.45]:
                                q=xyz.copy();q[:,:,:2]+=shift*normal[None,None,:]
                                p=comparable_pair(fa,checking,q) if use_common else (photo_projection(fa,q),photo_projection(checking,q))
                                if p is not None and all(x is not None for x in p):controls.append(agreement(*p))
                            if len(controls)!=2 or score<max(controls)+(.07 if local else .055):
                                losses['depthControl']+=1;
                                if high:upper['rejectedDepth']+=1
                                continue
                            if high:upper['acceptedPairs']+=1
                            scored+=1
                            accepted.append({'row':i,'edge':k,'frames':[fa['id'],fb['id']]+([proof_frame] if proof_frame else []),
                                'interval':[round(lo,5),round(hi,5),round(bottom,5),round(top,5)],'score':round(score,5),
                                'views':(fa,checking),'anchor':A,'edge_vector':edge,'ground':ground,'span':span,'upper':high})
    groups={};rows=[]
    for m in sorted(accepted,key=lambda x:-x['score']):
        k=m['row'],m['edge'],m['interval'][2]
        groups.setdefault(k,[]).append(m)
    lows=[g for g in groups.values() if not g[0]['upper']]
    seen=set();first=[];extra=[]
    for group in lows:
        i=group[0]['row']
        (extra if i in seen else first).append(group);seen.add(i)
    for group in ((first+extra)[:18]+[g for g in groups.values() if g[0]['upper']][:8]):
        merged=stitch(group)
        if merged is not None:rows.append(merged)
    join_bands(rows)
    return {'checked':checked,'quality':{'bestAgreement':round(best,5),'passesDepthControl':scored,'poseAudit':poseAudit,'upper':upper,'rejectedAttempts':losses},'matches':rows,**({'_anchors':accepted} if adapt else {})}

def combine(r,legacy):
    base=analyse(r,False,legacy=legacy)
    current=analyse(r,True,legacy=legacy)
    local=analyse(r,True,local=True,legacy=legacy)
    current['quality']['localCrop']=local.get('quality',{})
    result=list(base.get('matches',[]))
    retained=0
    for src in current.get('matches',[]):
        x0,x1,z0,z1=src['interval']
        same=[(i,p) for i,p in enumerate(result) if p['row']==src['row'] and p['edge']==src['edge'] and
              min(z1,p['interval'][3])-max(z0,p['interval'][2])>.08]
        if not same:
            # Do not create a competing layer along a previously observed vertical interval.
            result.append(src)
            continue
        if len(same)!=1:retained+=1;continue
        idx,p=same[0];a,b,c,d=p['interval']
        area0=(b-a)*(d-c);area1=(x1-x0)*(z1-z0)
        # Require containment, not just a larger but shifted crop. Do not replace joints.
        if x0<=a+.003 and x1>=b-.003 and abs(z0-c)<.014 and abs(z1-d)<.014 and area1>area0*1.025 and not any(p[k] for k in ('bottomJoin','topJoin')) and not any(src[k] for k in ('bottomJoin','topJoin')):
            result[idx]=src
        else:retained+=1
    # First obtain the exact existing result. Offer localized new photos only
    # where no retained observation occupies the pixel rectangle.
    for src in local.get('matches',[]):
        x0,x1,z0,z1=src['interval']
        if any(p['row']==src['row'] and p['edge']==src['edge'] and
               min(z1,p['interval'][3])>max(z0,p['interval'][2]) and
               min(x1,p['interval'][1])>max(x0,p['interval'][0]) for p in result):continue
        if sum(p['row']==src['row'] for p in result)>=8:continue
        result.append(src)
    current['matches']=result[:28]
    current['previousBandsProtected']=retained
    return current

def expand_observed_wall(m,anchors,bs,ground,span,polys,tree,audit,approximate=None):
    # A textured registration locks camera pose; do not require every adjacent
    # patch to contain another window. Validate both photos on the SAME plane.
    a,b,z0,z1=map(float,m['interval'])
    if b-a<.18:return m
    chosen=sorted((p for p in anchors if (p['row'],p['edge'])==(m['row'],m['edge']) and
                   min(b,p['interval'][1])-max(a,p['interval'][0])>.08 and
                   min(z1,p['interval'][3])-max(z0,p['interval'][2])>.75*(z1-z0)),
                  key=lambda p:-p['score'])[:4]
    if not chosen:return m
    A=chosen[0]['anchor'];E=chosen[0]['edge_vector'];L=np.linalg.norm(E)
    def xyz(u,v,zb,zt,nx,ny):
        xy=A+np.linspace(u,v,nx)[:,None]*E
        levels=[ground(x/span) for x in xy]
        if None in levels or max(levels)-min(levels)>.95:return None
        out=np.zeros((ny,nx,3))
        out[:,:,:2]=xy[None,:,:];out[:,:,2]=np.array(levels)[None,:]+np.linspace(zb,zt,ny)[:,None]
        return out
    def seen(f,u,v,g):
        for t in np.linspace(u,v,5):
            if not clear_line(polys,tree,m['row'],f['xy'],A+t*E):return False
        d=g-f['eye']
        return np.max(np.abs(np.arctan2(d[...,2],np.linalg.norm(d[...,:2],axis=-1))))<1.08
    opts=[]
    for p in chosen:
        fa,fb=p['views']
        ap=p['interval'];g=xyz(max(a,ap[0]),min(b,ap[1]),z0,z1,16,18)
        if g is None:continue
        match=comparable_pair(fa,fb,g)
        if match is None or agreement(*match)<.79:continue
        delta=np.median(match[0]-match[1],axis=(0,1)).clip(-14,14)
        # Freeze pose and exposure at the independently recognised anchor.
        # Candidate segments must remain visible and agree in colour at all
        # heights. Strong non-matching structure (e.g. an occluder) rejects.
        def verify(u,v):
            audit['tested']+=1
            grid=xyz(u,v,z0,z1,16,18)
            if grid is None or not all(seen(f,u,v,grid) for f in (fa,fb)):
                audit['blocked']+=1;return False
            rgb=comparable_pair(fa,fb,grid)
            if rgb is None:return False
            diff=np.max(np.abs(rgb[0]-rgb[1]-delta),axis=2)
            strict=np.median(diff)<=17 and np.quantile(diff,.85)<=34 and max(float(np.median(t)) for t in np.array_split(diff,3))<=21
            ga,gb=(normalized(x) for x in rgb)
            if strict and (max(ga.std(),gb.std())<=20 or agreement(*rgb)>=.65):return True
            audit['disagree']+=1
            if approximate is None:return False
            if not approximate(*rgb):return False
            audit['relaxedChecksAccepted']+=1
            return True
        lo,hi=a,b
        step=min(.17,max(.045,1.15/L))
        for _ in range(1 if approximate is not None else 5):
            x=max(.09,lo-step)
            if lo-x<.015 or not verify(x,lo):break
            lo=x
        for _ in range(1 if approximate is not None else 5):
            x=min(.91,hi+step)
            if x-hi<.015 or not verify(hi,x):break
            hi=x
        if hi-lo>b-a+.030:opts.append((hi-lo,lo,hi,p))
    if not opts:return m
    _,lo,hi,p=max(opts,key=lambda k:k[0])
    grid=xyz(lo,hi,z0,z1,64,44)
    if grid is None:return m
    f=p['views'][0];fresh=photo_projection(f,grid)
    if fresh is None:return m
    original=np.frombuffer(bytes.fromhex(m['rgb']),dtype=np.uint8).reshape(44,64,3).astype('f4')
    xx=np.linspace(lo,hi,64);inside=(xx>=a)&(xx<=b)
    if not np.any(inside):return m
    saved=np.array([[np.interp(xx,np.linspace(a,b,64),original[y,:,c]) for c in range(3)]
                    for y in range(44)]).transpose(0,2,1)
    diff=saved[:,inside]-fresh[:,inside]
    correction=np.median(diff,axis=(0,1))
    if np.max(np.abs(correction))>26 or np.median(np.abs(diff-correction))>19:return m
    # Keep the original pixels over the prior accepted interval. Use fresh
    # source projections, never stretches of the old crop, outside it.
    new=np.clip(fresh,0,255)
    new[:,inside]=saved[:,inside]
    frames=list(dict.fromkeys(m['frames']+p['frames']))
    if len(frames)>6:return m
    return {**m,'interval':[lo,hi,z0,z1],'frames':frames,
            'rgb':np.rint(new).astype('u1').tobytes().hex()}


def expand_wall_bands(out,anchors,r,approximate=None):
    span=r['span'];bs=r['buildings'];ground=load_ground(r)
    polys=[Polygon(np.asarray(b['ring'])*span) for b in bs];tree=STRtree(polys)
    audit={'tested':0,'blocked':0,'disagree':0,'expandedBands':0,'addedSquareMetres':0.,'relaxedChecksAccepted':0}
    if ground is None:return out,audit
    for i,m in enumerate(out):
        a,b,z0,z1=m['interval']
        # Existing strip joins remain authoritative; horizontally widening
        # never modifies their vertically registered overlap.
        n=expand_observed_wall(m,anchors,bs,ground,span,polys,tree,audit,approximate)
        if n is m:continue
        lo,hi=n['interval'][:2]
        if any(j!=i and (p['row'],p['edge'])==(m['row'],m['edge']) and
               min(z1,p['interval'][3])-max(z0,p['interval'][2])>1e-8 and
               min(hi,p['interval'][1])-max(lo,p['interval'][0])>1e-8 for j,p in enumerate(out)):continue
        ring=np.asarray(bs[m['row']]['ring'])*span;edge=m['edge']
        audit['expandedBands']+=1
        audit['addedSquareMetres']+=float((hi-lo-b+a)*(z1-z0)*np.linalg.norm(ring[edge]-ring[(edge+1)%len(ring)]))
        out[i]=n
    audit['addedSquareMetres']=round(audit['addedSquareMetres'],5)
    return out,audit


def restored_anchor_panels(r,approximate=None):
    baseline=combine(r,True)
    enhanced=combine(r,False)
    corrected=analyse(r,True,local=True,pose=True)
    adaptive=analyse(r,True,local=True,pose=True,adapt=True)
    anchors=adaptive.pop('_anchors',[])
    seeds=[]
    for src in baseline['matches']+enhanced['matches']+corrected['matches']+adaptive['matches']:
        lo,hi,z0,z1=src['interval']
        if any((p['row'],p['edge'])==(src['row'],src['edge']) and
               min(p['interval'][1],hi)>max(p['interval'][0],lo)+1.e-8 and
               min(p['interval'][3],z1)>max(p['interval'][2],z0)+1.e-8 for p in seeds):continue
        if len(seeds)>=28 or sum(p['row']==src['row'] for p in seeds)>=8:continue
        seeds.append(src)
    # Revisit the accepted photograph and its verification view. Do not
    # stretch pixels from the original panel to fill its surroundings.
    extended,audit=expand_wall_bands(list(seeds),anchors,r)
    more,report=expand_wall_bands(list(extended),anchors,r,approximate) if approximate else (extended,{})
    audit["nearAppearance"]=report
    return seeds,extended,more,audit,anchors
