"""Bounded calibrated stereo -> georeferenced RGB height field + optional facade atlas.
No model inference, camera-pose invention, or source-image modification. OpenCV CPU.
"""
import json, math, sys
from pathlib import Path
import cv2
import numpy as np
from capture_mesh import stereo_mesh
from capture_mv_io import store_evidence
from capture_angle_admission import cropped_pair_angle_proof
from capture_microdisparity import refine_reciprocal

cv2.setNumThreads(2)
A=6378137.; E2=6.6943799901413165e-3; N=2**17

def arr(x,shape):
    a=np.asarray(x,dtype=np.float64)
    if a.shape!=shape or not np.isfinite(a).all(): raise ValueError('invalid calibration')
    return a

def camera(c,w,h,cropped=False):
    k=arr(c['K'],(3,3)); r=arr(c['cameraToECEF'],(3,3)); o=arr(c['centerECEF'],(3,))
    d=np.asarray(c.get('distortion',[0]*5),dtype=np.float64)
    if d.shape not in [(4,),(5,),(8,)] or not np.isfinite(d).all() or np.max(abs(d))>10: raise ValueError('distortion')
    if not (w*.15<=k[0,0]<=w*(40 if cropped else 10) and h*.15<=k[1,1]<=h*(40 if cropped else 10) and (-24*w<=k[0,2]<=25*w and -24*h<=k[1,2]<=25*h if cropped else 0<=k[0,2]<w and 0<=k[1,2]<h) and np.allclose(k[2],[0,0,1]) and abs(k[0,1])<1e-8 and abs(k[1,0])<1e-8):raise ValueError('intrinsics')
    if not np.allclose(r.T@r,np.eye(3),atol=1e-5) or abs(np.linalg.det(r)-1)>1e-5 or not 6.3e6<np.linalg.norm(o)<6.5e6: raise ValueError('ECEF pose')
    return k,d,r,o

def read_rgb(path,w,h):
    # Header preflight before decode; only JPEG/PNG, bounded declared dimensions.
    from PIL import Image
    with Image.open(path) as im:
        if im.format not in ('JPEG','PNG') or im.size!=(w,h):raise ValueError('image dimensions/format')
        return np.asarray(im.convert('RGB'))

def image_size(s):
    if (type(s) not in (list,tuple) or len(s)!=2 or
        any(type(q) is not int or not 256<=q<=1600 for q in s) or s[0]*s[1]>1_600_000):
        raise ValueError('invalid camera chip dimensions')
    return tuple(s)


def pair_frames(doc,left_path,right_path):
    """No resize or invented pixels: translate the native intrinsics to a
    common bounded canvas and carry hard real-pixel windows into stereo."""
    old=image_size(doc['imageSize'])
    left_size=image_size(doc['left'].get('chipSize',old))
    right_size=image_size(doc['right'].get('chipSize',old))
    if not (left_size==right_size==old) and (doc.get('schema')!=2 or doc.get('framing')!='image-crop-v1'):
        raise ValueError('native chip metadata requires calibrated crops')
    left=read_rgb(left_path,*left_size)
    right=read_rgb(right_path,*right_size)
    # Internal visibility information is recomputed from validated headers;
    # it is never taken from a provider manifest.
    prepared={k:v for k,v in doc.items() if k!='nativeWindows'}
    if left_size==right_size:
        prepared['imageSize']=list(left_size)
        return prepared,left,right,None
    w=max(left_size[0],right_size[0]);h=max(left_size[1],right_size[1])
    if w*h>1_600_000:
        w=min(left_size[0],right_size[0]);h=min(left_size[1],right_size[1])
    visible=[];images=[];windows=[]
    for name,img,(srcw,srch) in zip(('left','right'),(left,right),(left_size,right_size)):
        # Validate the native normalization before moving the principal point.
        k,*_=camera(doc[name],srcw,srch,True)
        dx=(w-srcw)//2;dy=(h-srch)//2
        lo_x,lo_y=max(0,dx),max(0,dy)
        hi_x,hi_y=min(w,dx+srcw),min(h,dy+srch)
        if hi_x-lo_x<256 or hi_y-lo_y<256:
            raise ValueError('fewer than 256 original pixels after a bounded canvas')
        dest=np.zeros((h,w,3),dtype=np.uint8)
        dest[lo_y:hi_y,lo_x:hi_x]=img[lo_y-dy:hi_y-dy,lo_x-dx:hi_x-dx]
        windows.append((lo_x,lo_y,hi_x,hi_y))
        validity=np.zeros((h,w),dtype=np.uint8)
        validity[lo_y+10:hi_y-10,lo_x+10:hi_x-10]=255
        visible.append(validity);images.append(dest)
        k=k.copy();k[0,2]+=dx;k[1,2]+=dy
        prepared[name]={**doc[name],'K':k.tolist()}
    prepared.update(imageSize=[w,h],nativeWindows=windows)
    return prepared,*images,tuple(visible)


def ecef_to_patch(points,p):
    x,y,z=points.T; r=np.hypot(x,y); lon=np.arctan2(y,x); lat=np.arctan2(z,r*(1-E2))
    for _ in range(8):
        n=A/np.sqrt(1-E2*np.sin(lat)**2); lat=np.arctan2(z+E2*n*np.sin(lat),r)
    n=A/np.sqrt(1-E2*np.sin(lat)**2); h=r/np.cos(lat)-n
    u=(lon+math.pi)/(2*math.pi)*N-p['x']; u-=np.round(u/N)*N
    v=(1-np.arcsinh(np.tan(lat))/math.pi)*.5*N-p['y']
    return np.column_stack((u,v,h))

def patch_to_ecef(u,v,h,p):
    lon=((p['x']+u)/N*2-1)*math.pi; lat=math.atan(math.sinh(math.pi*(1-2*(p['y']+v)/N)))
    n=A/math.sqrt(1-E2*math.sin(lat)**2)
    return np.array([(n+h)*math.cos(lat)*math.cos(lon),(n+h)*math.cos(lat)*math.sin(lon),(n*(1-E2)+h)*math.sin(lat)])

def alignment(left,right,with_disparities=False,masks=None):
    def detect(detector,metric,ratio,mutual=False):
        ka,da=detector.detectAndCompute(left,masks[0] if masks is not None else None);kb,db=detector.detectAndCompute(right,masks[1] if masks is not None else None)
        if da is None or db is None:return None
        matcher=cv2.BFMatcher(metric)
        def pairs(x,y):
            return [m for pair in matcher.knnMatch(x,y,k=2) if len(pair)==2
                    for m,n in [pair] if m.distance<ratio*n.distance]
        corr=pairs(da,db)
        if mutual:
            back={m.queryIdx:m.trainIdx for m in pairs(db,da)}
            corr=[m for m in corr if back.get(m.trainIdx)==m.queryIdx]
        if len(corr)<24:return None
        l=np.asarray([ka[m.queryIdx].pt for m in corr]);r=np.asarray([kb[m.trainIdx].pt for m in corr])
        errors=abs(l[:,1]-r[:,1])
        near=errors<=1.5
        if float(np.median(errors))>.65 or near.mean()<.85:return None
        if with_disparities:
            points=l[near];spread=np.ptp(points,axis=0)
            if len(points)<22 or np.min(spread)<min(left.shape)*.085:return None
        return len(errors),float(np.median(errors)),(l-r)[near,0]
    fit=detect(cv2.ORB_create(nfeatures=1600),cv2.NORM_HAMMING,.72)
    if fit is None and with_disparities:
        # Heavier but still bounded CPU fallback for differing oblique
        # viewpoints. Camera poses and epipolar tolerance do not change.
        fit=detect(cv2.SIFT_create(nfeatures=2200),cv2.NORM_L2,.75,True)
    if fit is None:raise ValueError('calibration not supported by sufficient image matches')
    return fit if with_disparities else fit[:2]

def aerial_search(doc,w,fb,disp,offset=0.,cropped=False):
    if 'depthRangeM' in doc:
        near,far=arr(doc['depthRangeM'],(2,))
        if not .2<=near<far<=(10000. if cropped else 2500.):raise ValueError('aerial depth range')
        lo=fb/far-offset;hi=fb/near-offset
        retained=disp[(disp>=lo-5)&(disp<=hi+5)]
        if len(retained)<max(15,.35*len(disp)):
            raise ValueError('provided depth range contradicts physical matches')
    else:
        retained=disp[(disp+offset>1.)&(abs(disp)<w*.78)]
        if len(retained)<max(15,.5*len(disp)):
            raise ValueError('verified stereo overlap/disparity too low')
        lo,hi=np.quantile(retained,[.03,.97])
        lo=max(1.-offset,lo-9.);hi+=9.
    minimum=max(int(-w*.81) if cropped else 0,int(math.floor(lo))-3)
    maximum=min(int(w*.81),int(math.ceil(hi))+3)
    count=max(32,math.ceil((maximum-minimum+1)/16)*16)
    if count>256 or minimum+count>w*.94 or maximum<=minimum+4:
        raise ValueError('disparity search/overlap budget')
    return minimum,count


def refine_crop_orientation(left,right,k1,k2,d1,d2,r1,r2,o1,o2,masks=None):
    """Keep surveyed camera centres. Only accept a tiny rotation supported
    by independent held-out correspondences on a naturally textured area."""
    det=cv2.SIFT_create(nfeatures=2600)
    a,desc_a=det.detectAndCompute(cv2.cvtColor(left,cv2.COLOR_RGB2GRAY),masks[0] if masks is not None else None)
    b,desc_b=det.detectAndCompute(cv2.cvtColor(right,cv2.COLOR_RGB2GRAY),masks[1] if masks is not None else None)
    if desc_a is None or desc_b is None:raise ValueError('no source photograph feature descriptors')
    m=cv2.BFMatcher(cv2.NORM_L2)
    def choose(x,y):
        return {p.queryIdx:p.trainIdx for pair in m.knnMatch(x,y,k=2) if len(pair)==2
                for p,q in [pair] if p.distance<.76*q.distance}
    forward=choose(desc_a,desc_b);back=choose(desc_b,desc_a)
    ids=sorted((i,j) for i,j in forward.items() if back.get(j)==i)
    if len(ids)<50:raise ValueError('insufficient mutual features for independent orientation test')
    u=np.asarray([a[i].pt for i,j in ids]);v=np.asarray([b[j].pt for i,j in ids])
    x=np.c_[cv2.undistortPoints(u[:,None,:],k1,d1).reshape(-1,2),np.ones(len(u))]
    y=np.c_[cv2.undistortPoints(v[:,None,:],k2,d2).reshape(-1,2),np.ones(len(v))]
    n=np.cross(x@r1.T,(o2-o1)/np.linalg.norm(o2-o1))
    def residual(update):
        adjusted=r2@cv2.Rodrigues(update)[0]
        n2=n@adjusted
        return np.einsum('ij,ij->i',n2,y)/np.maximum(1e-10,np.linalg.norm(n2[:,:2]/[k2[0,0],k2[1,1]],axis=1))
    delta=np.zeros(3)
    base=np.abs(residual(delta))
    plausible=base<18.
    kept=np.flatnonzero(plausible)
    if len(kept)<45 or len(kept)<len(ids)*.25:raise ValueError('survey pose not close to matched photographs')
    # Interleave actual points rather than splitting one side of the patch.
    kept=kept[np.lexsort((u[kept,1],u[kept,0]))]
    valid=kept[::3];train=kept[np.arange(len(kept))%3!=0]
    if len(valid)<15 or len(train)<30 or np.min(np.ptp(u[valid],axis=0))<min(left.shape[:2])*.16:
        raise ValueError('camera holdout too narrow')
    for iteration in range(9):
        err=residual(delta)[train]
        scale=max(.55,min(4.,1.4826*np.median(np.abs(err-np.median(err)))+.4))
        weight=np.sqrt(1./(1.+(err/scale)**2))
        eyed=np.eye(3)*1.e-6
        jac=np.stack([(residual(delta+d)[train]-residual(delta-d)[train])*5.e5 for d in eyed],axis=1)
        # Weak trust prior keeps the unobservable direction near its survey.
        j=np.concatenate([jac*weight[:,None],np.eye(3)*270.])
        step=np.linalg.lstsq(j,np.r_[-err*weight,-delta*270.],rcond=None)[0]
        delta+=step
        if np.linalg.norm(delta)>.005:raise ValueError('relative orientation correction diverged')
        if np.linalg.norm(step)<3.e-7:break
    if np.linalg.norm(delta)>.0021:raise ValueError('final pose correction exceeds survey bound')
    error=abs(residual(delta)[valid])
    if np.median(error)>.67 or (error<=1.3).mean()<.82 or np.median(error)>np.median(base[valid])*.85+.06:
        raise ValueError('relative orientation fails independent image holdout')
    return r2@cv2.Rodrigues(delta)[0],len(valid),float(np.median(error))



def verify_crop_ground(doc,world,side=False):
    """Validate metric placement independently of the photo pose refinement.
    Roofs/trees may cover some controls, but cannot move the surface datum."""
    anchors=np.asarray(doc.get('groundAnchors'),dtype=float)
    if anchors.ndim!=2 or anchors.shape[1]!=3 or len(anchors)<4 or len(anchors)>12 or not np.isfinite(anchors).all():
        raise ValueError('cropped aerial requires independent ground controls')
    local=ecef_to_patch(world,doc['patch'])
    seen=[];supports=[]
    for u,v,h in anchors:
        outer=((local[:,0]-u)**2+(local[:,1]-v)**2)<(.014 if side else .035)**2
        if np.count_nonzero(outer)<(25 if side else 40):continue
        height=float(np.quantile(local[outer,2],.25))
        d=height-h
        seen.append(d)
        if abs(d)<=(.9 if side else 2.7):supports.append([u,v,abs(d)])
    checks=np.asarray(supports)
    if side:
        if len(supports)<4 or len(seen)<4 or len(supports)*5<len(seen)*4:
            raise ValueError('independent local ground checks disagree with metric placement')
        sig=np.linalg.svd(checks[:,:2]-checks[:,:2].mean(axis=0),compute_uv=False)
        if sig[-1]<.014 or sig[0]<.037:
            raise ValueError('local ground checks are too clustered')
        return len(supports),float(np.median(checks[:,2]))
    if len(supports)<4 or len(seen)<5 or np.count_nonzero(np.asarray(seen)<-3.5)>len(seen)*.25 or np.min(np.ptp(checks[:,:2],axis=0))<.30:
        raise ValueError('independent ground checks disagree with metric placement')
    return len(supports),float(np.median(checks[:,2]))

def visual_anchor_residuals(doc,world):
    """A shared display offset for a locally coherent but displaced surface.
    Returned statistics are never a datum certificate or used by measured
    surface, collisions, or the recovered world map.
    """
    a=np.asarray(doc.get('groundAnchors',[]),dtype=float)
    if a.ndim!=2 or a.shape[1]!=3 or len(a)<5 or not np.isfinite(a).all():return None
    xyz=ecef_to_patch(world,doc['patch'])
    rows=[]
    for u,v,h in a:
        near=((xyz[:,0]-u)**2+(xyz[:,1]-v)**2)<.019**2
        if near.sum()<30:continue
        dz=float(np.quantile(xyz[near,2],.25))-h
        if math.isfinite(dz):rows.append((u,v,dz))
    q=np.asarray(rows)
    if len(q)<5 or np.min(np.ptp(q[:,:2],axis=0))<.45:return None
    med=float(np.median(q[:,2]))
    spread=float(np.quantile(abs(q[:,2]-med),.9))
    if abs(med)>45 or spread>10:return None
    return dict(method='coherent-visual-placement-v1',count=len(q),rawMedianM=round(med,4),dispersionP90M=round(spread,4),
                offsetM=round(-med,4),rawP90M=round(float(np.quantile(abs(q[:,2]),.9)),4))

def stereo(doc,left,right,source_masks=None):
    local=doc.get('datum')=='JGD-orthometric-local-v1'
    preview=local and doc.get('visualOnly') is True
    pose_frames=[doc.get(side,{}).get('poseFrame') for side in ('left','right')]
    if local and (pose_frames!=['WGS84-xy-JGD-height-lift']*2 or doc.get('localGroundProof',{}).get('method')!=('gsi-photo-visual-v1' if preview else 'gsi-dem-heldout-v1')) or not local and any(pose_frames):
        raise ValueError('mixed or unproved camera height datums')

    h,w=left.shape[:2]; aerial=doc.get('schema')==2
    cropped=aerial and doc.get('framing')=='image-crop-v1'
    temporal=doc.get('temporalCandidate') is True
    if temporal and (not cropped or not doc.get('fusionInput')):
        raise ValueError('cross-epoch pair is an internal witness, never a standalone mesh')
    k1,d1,r1,o1=camera(doc['left'],w,h,cropped);k2,d2,r2,o2=camera(doc['right'],w,h,cropped)
    pose=float(doc['poseErrorM'])
    if not math.isfinite(pose) or not 0<=pose<=(3. if aerial else .15):raise ValueError('pose uncertainty')
    proof=angle_proof=None
    if cropped:
        r2,holdout,holdout_err=refine_crop_orientation(left,right,k1,k2,d1,d2,r1,r2,o1,o2,source_masks)
        proof=(holdout,holdout_err)
        angle_proof=cropped_pair_angle_proof(doc,(k1,d1,r1,o1),(k2,d2,r2,o2),patch_to_ecef)
    r=r2.T@r1; t=r2.T@(o1-o2); baseline=np.linalg.norm(t)
    if not .15<=baseline<=(3500. if cropped else 1000. if aerial else 100.):raise ValueError('baseline')
    rr1,rr2,p1,p2,q,roi1,roi2=cv2.stereoRectify(k1,d1,k2,d2,(w,h),r,t,flags=0 if cropped else cv2.CALIB_ZERO_DISPARITY,alpha=-1 if cropped else 0)
    axis=int(abs(p2[1,3])>abs(p2[0,3]))
    reverse=p2[axis,3]>0
    if not aerial and (axis or reverse):raise ValueError('horizontal left-right pair required')
    if abs(p2[axis,3])<1.e-6 or abs(p2[1-axis,3])>1.e-5:raise ValueError('degenerate rectified baseline')
    def match_axis(a):
        if axis:a=np.swapaxes(a,0,1)
        if reverse:a=np.flip(a,axis=1)
        return np.ascontiguousarray(a)
    def physical_axes(a):
        if reverse:a=np.flip(a,axis=1)
        if axis:a=np.swapaxes(a,0,1)
        return np.ascontiguousarray(a)
    def rect(img,k,d,rr,p,mask):
        mx,my=cv2.initUndistortRectifyMap(k,d,rr,p,(w,h),cv2.CV_32FC1)
        valid=(mx>=0)&(mx<w-1)&(my>=0)&(my<h-1)
        if mask is not None:
            native=cv2.remap(mask,mx,my,cv2.INTER_NEAREST)
            valid&=(cv2.erode(native,np.ones((5,5),dtype='u1'))==255)
        return cv2.remap(img,mx,my,cv2.INTER_LINEAR),valid
    if cropped:
        # Each raw sensor sub-window is centred on the same terrain patch,
        # not the original principal ray. Rectify around the two respective
        # projected window centres without imposing the same principal point
        # along the baseline. Q retains the physical disparity difference.
        for a,k,r,d,p in ((left,k1,rr1,d1,p1),(right,k2,rr2,d2,p2)):
            c=np.array([[[w*.5,h*.5]]],dtype=np.float64)
            qxy=cv2.undistortPoints(c,k,d,R=r,P=p[:,:3]).reshape(2)
            p[0,2]+=w*.5-qxy[0]
            p[1,2]+=h*.5-qxy[1]
        # The perpendicular epipolar coordinate must remain identical. The
        # two projected crop centres may differ by a small height error.
        other=1-axis
        common=(p1[other,2]+p2[other,2])*.5
        p1[other,2]=p2[other,2]=common
        q[0,3]=-p1[0,2];q[1,3]=-p1[1,2]
        q[3,3]=-(p1[axis,2]-p2[axis,2])*q[3,2]
    offset=(-1. if reverse else 1.)*q[3,3]/q[3,2]
    ma,mb=source_masks if source_masks is not None else (None,None)
    l,lvalid=rect(left,k1,d1,rr1,p1,ma);ri,rvalid=rect(right,k2,d2,rr2,p2,mb)
    lm,rm=match_axis(l),match_axis(ri)
    lv,rv=match_axis(lvalid),match_axis(rvalid)
    g1=cv2.cvtColor(lm,cv2.COLOR_RGB2GRAY);g2=cv2.cvtColor(rm,cv2.COLOR_RGB2GRAY)
    width=g1.shape[1]
    if temporal:
        # Only correspondence intensity is normalized. Current camera RGB
        # remains exact; an older scan is never a replacement for current color.
        clahe=cv2.createCLAHE(clipLimit=1.35,tileGridSize=(12,12))
        g1,g2=clahe.apply(g1),clahe.apply(g2)
    if aerial:
        matches,epi,disp=alignment(g1,g2,True,(lv.astype("u1")*255,rv.astype("u1")*255) if source_masks is not None else None)
        lo,nd=aerial_search(doc,width,abs(p2[axis,3]),disp,offset,cropped)
    else:
        matches,epi=alignment(g1,g2)
        lo=0;nd=min(256,((w//3)//16)*16)
    if nd<32:raise ValueError('image too small for stereo')
    def match(a,b,minimum):
        return cv2.StereoSGBM_create(minDisparity=minimum,numDisparities=nd,blockSize=5,P1=8*25,P2=32*25,disp12MaxDiff=1,uniquenessRatio=12,speckleWindowSize=80,speckleRange=2,mode=cv2.STEREO_SGBM_MODE_SGBM_3WAY).compute(a,b).astype(np.float32)/16
    dl=match(g1,g2,lo);dr=match(g2,g1,-lo-nd+1 if aerial else -nd)
    small=angle_proof is not None and angle_proof['angleTier']=='reciprocal-subpixel'
    if small or temporal:
        if proof[0]<18 or proof[1]>(.40 if small else .48) or epi>(.40 if small else .48):
            raise ValueError('subpixel stereo requires independent accurate image alignment')
        dl,fine_ok,pixel_sigma,cycle=refine_reciprocal(g1,g2,dl,dr,radiometric=temporal)
    yy,xx=np.indices(dl.shape);xr=np.rint(xx-dl).astype(np.int32);cx=np.clip(xr,0,width-1)
    # Require mutual matching, sufficient texture, color agreement and conservative depth error.
    contrast=cv2.boxFilter(g1.astype(np.float32)**2,-1,(5,5))-cv2.boxFilter(g1.astype(np.float32),-1,(5,5))**2
    ls,rs=lm.astype(np.int16),rm[yy,cx].astype(np.int16)
    delta=np.max(abs(ls-rs),axis=2)
    # Dated color changes do not decide whether geometry is admissible.
    # CLAHE, reciprocity and local image structure provide image matching;
    # only measured XYZ/projection corroboration may join dated geometry.
    colorOK=np.ones(dl.shape,bool) if temporal else delta<=35
    valid=lv&rv[yy,cx]&((dl+offset)>1.)&(dl>lo)&(dl<lo+nd-1)&(xr>=0)&(xr<width)&(abs(dl+dr[yy,cx])<=.75)&(contrast>40)&colorOK
    if small or temporal:valid &= fine_ok
    # Keep the actual reciprocal partner index in the second rectified frame.
    # Do not infer this later from a textured triangle or assign it from RGB.
    # Index values remain in match-axis space (a bijection); their array, like
    # geometry and RGB, must be put back in the reference image's physical axes.
    reciprocal=physical_axes(np.where(valid,yy*width+cx,-1).astype('i4'))
    valid=physical_axes(valid)
    disparity=physical_axes(dl)
    metric_disparity=disparity+offset
    # SGBM runs horizontally and positive in match space. Q, output RGB,
    # camera angles and geographic coordinates always use the original axes.
    xyz=cv2.reprojectImageTo3D(-disparity if reverse else disparity,q)
    depth=xyz[:,:,2]
    # Two-pixel disparity envelope is deliberately conservative; no formal error certificate.
    # V2 separates disparity/depth envelope from the provider's pose
    # precision. The latter is not ground validation or absolute accuracy.
    if small or temporal:
        sigma=physical_axes(pixel_sigma)
        uncertainty=sigma*abs(depth)/np.maximum(metric_disparity-sigma,.12)
    else:
        uncertainty=(.88*abs(depth)/np.maximum(metric_disparity-.88,.12) if aerial else 2*abs(depth)/np.maximum(disparity,1)+pose)
    if preview:valid &= reciprocal>=0
    valid &= np.isfinite(xyz).all(axis=2)&(depth>.2)&(depth<(10000. if cropped else 2500. if aerial else 250.))&(uncertainty<=(8. if preview else 1.5 if aerial else .3))
    if aerial and 'depthRangeM' in doc:
        near,far=doc['depthRangeM'];valid&=(depth>=near)&(depth<=far)
    if np.count_nonzero(valid)<100:raise ValueError('insufficient verified stereo depth')
    # Row-vector conversion from rectified camera frame to original ECEF frame.
    world=xyz[valid].astype(np.float64)@rr1@r1.T+o1
    stats={'features':matches,'epipolarMedianPx':epi,'acceptedPixels':int(valid.sum()),
           'maxDepthEnvelopeM':float(uncertainty[valid].max())}
    if proof:
        side=angle_proof['angleTier']=='local-side'
        if preview:
            try:nerr,eerr=verify_crop_ground(doc,world,side=side)
            except ValueError:nerr,eerr=0,None
            stats['gfVisualOnly']=True
            placement=visual_anchor_residuals(doc,world)
            if placement:stats['visualPlacement']=placement
        else:nerr,eerr=verify_crop_ground(doc,world,side=side)
        stats.update(orientationHoldout=proof[0],orientationHoldoutPx=proof[1],terrainChecks=nerr,terrainMedianM=eerr)
        stats.update(angle_proof)
        if small or temporal:
            # Keep the same ground admission as ordinary photos and add
            # measurable reciprocal/match statistics for the Node receipt.
            # Do not fabricate a usable angle from the camera arrows alone.
            actual=physical_axes(cycle)[valid]
            if (not preview and (nerr<5 or eerr>1.25)) or valid.sum()<360 or np.median(actual)>.24:
                raise ValueError('subpixel geometry lacks independent ground or reciprocal support')
            stats.update(subpixelVerifiedPixels=int(valid.sum()),subpixelClosureMedianPx=float(np.median(actual)),
                         subpixelEnvelopeP75Px=max(.13,float(np.percentile(physical_axes(pixel_sigma)[valid],75))))
            if temporal:
                stats['temporalPair']={'method':'temporal-candidate-verified-v1','dates':[doc['left']['captureDate'],doc['right']['captureDate']],
                    'pixels':int(valid.sum()),'closurePx':float(np.median(actual))}
    if aerial:stats.update(poseUncertaintyM=pose,reconstructionMode='visual-photogrammetry-v2',searchDisparity=[lo,lo+nd-1],rectificationAxis='vertical' if axis else 'horizontal',referenceMirrored=bool(reverse))
    return {'world':world,'rgb':l[valid],'valid':valid,'xyz':xyz,'image':l,'rr':rr1,'r':r1,'o':o1,'o2':o2,'P':p1,'rightPose':r2@rr2.T,'rightP':p2[:,:3],'uncertainty':uncertainty,'reciprocal':reciprocal,'stats':stats}

def grids(doc,data):
    p=doc['patch']; v=ecef_to_patch(data['world'],p); rgb=data['rgb'];out=[]
    for g in doc.get('grids',[])[:8]:
        kind=g['kind']; w,h=g['width'],g['height']; u0,v0,u1,v1=g['bounds'];du=(u1-u0)/(w-1);dv=(v1-v0)/(h-1)
        # Bin observed samples to nearest geographic grid vertex, without interpolating unobserved samples.
        ix=np.rint((v[:,0]-u0)/du).astype(np.int32);iy=np.rint((v[:,1]-v0)/dv).astype(np.int32)
        dist=((v[:,0]-u0)/du-ix)**2+((v[:,1]-v0)/dv-iy)**2
        keep=(ix>=0)&(ix<w)&(iy>=0)&(iy<h)&(dist<=.18)&np.isfinite(v).all(axis=1)&(v[:,0]>=0)&(v[:,0]<=1)&(v[:,1]>=0)&(v[:,1]<=1)&(v[:,2]>=-500)&(v[:,2]<=10000)
        ids=np.flatnonzero(keep); cells=iy[ids]*w+ix[ids]; order=np.lexsort((dist[ids],cells)); ids=ids[order]; cells=cells[order]
        vertices=[None]*(w*h)
        for cell in np.unique(cells):
            candidates=ids[cells==cell]
            if len(candidates)<3:continue
            # Reject mixed elevations (occlusion boundaries, cars, roof/ground overlap).
            z=v[candidates,2]
            if np.percentile(z,90)-np.percentile(z,10)>.25:continue
            i=candidates[0];vertices[int(cell)]=[*map(float,v[i]),*map(int,rgb[i])]
        if sum(x is not None for x in vertices)>=3:out.append({'kind':kind,'width':w,'height':h,'vertices':vertices})
    return out

def facade_atlas(doc,data):
    # Reproject an explicitly identified planar building face, require stereo depth
    # agreement across a grid in the wall image, never use an arbitrary nearest facade.
    p=doc['patch']; l=data['image'];h,w=l.shape[:2];atlas=np.zeros((512,512,3),np.uint8); bindings=[]
    for f in doc.get('facades',[])[:4]:
        a,b=f['a'],f['b'];base,top=f['base'],f['top'];corners=np.array([patch_to_ecef(*a,base,p),patch_to_ecef(*b,base,p),patch_to_ecef(*b,top,p),patch_to_ecef(*a,top,p)])
        cam=(corners-data['o'])@data['r']@data['rr'].T
        if np.min(cam[:,2])<=.2:continue
        projected=cam@data['P'][:,:3].T;xy=(projected[:,:2]/projected[:,2,None]).astype(np.float32)
        if np.any(xy<2) or np.any(xy[:,0]>w-3) or np.any(xy[:,1]>h-3) or abs(cv2.contourArea(xy))<400 or not cv2.isContourConvex(xy):continue
        # Perspective-correct plane sample; check every sample against observed depth.
        good=True
        for u in np.linspace(.04,.96,9):
            for v in np.linspace(.04,.96,9):
                z=(1-v)*((1-u)*cam[0]+u*cam[1])+v*((1-u)*cam[3]+u*cam[2]); q=data['P'][:,:3]@z; px,py=np.rint(q[:2]/q[2]).astype(int)
                if not (0<=px<w and 0<=py<h and data['valid'][py,px] and np.linalg.norm(data['xyz'][py,px]-z)<=.3):good=False;break
            if not good:break
        if not good:continue
        # Reject any valid but inconsistent point, and require >=98% depth coverage of the face.
        dst=np.array([[2,253],[253,253],[253,2],[2,2]],np.float32);mat=cv2.getPerspectiveTransform(xy,dst)
        mask=np.zeros((h,w),np.uint8);cv2.fillConvexPoly(mask,np.rint(xy).astype(np.int32),1);mask=cv2.erode(mask,np.ones((3,3),np.uint8)).astype(bool)
        ys,xs=np.where(mask); supported=data['valid'][ys,xs]
        if not len(xs) or supported.mean()<.98:continue
        normal=np.cross(cam[1]-cam[0],cam[3]-cam[0]);normal/=np.linalg.norm(normal)
        if np.max(abs((data['xyz'][ys[supported],xs[supported]]-cam[0])@normal))>.3:continue
        tile=cv2.warpPerspective(l,mat,(256,256),flags=cv2.INTER_LINEAR,borderMode=cv2.BORDER_REPLICATE)
        i=len(bindings);ox=i%2*256;oy=i//2*256;atlas[oy:oy+256,ox:ox+256]=tile
        bindings.append({**f,'uv':[[(ox+2)/512,(oy+253)/512],[(ox+253)/512,(oy+253)/512],[(ox+253)/512,(oy+2)/512],[(ox+2)/512,(oy+2)/512]]})
    return bindings,atlas

def main():
    raw=json.loads(Path(sys.argv[1]).read_text(encoding='utf-8'))
    doc,left,right,masks=pair_frames(raw,sys.argv[2],sys.argv[3])
    data=stereo(doc,left,right,masks);g=grids(doc,data);facades,atlas=facade_atlas(doc,data)
    if facades:
        if not cv2.imwrite(sys.argv[5],cv2.cvtColor(atlas,cv2.COLOR_RGB2BGR),[cv2.IMWRITE_JPEG_QUALITY,95]):raise ValueError('atlas write')
    out={'grids':g,'facades':facades,'stats':data['stats']}
    if doc.get('mesh') is True:
        def write_photo(rgba):
            # Existing facade JPEG output remains a distinct registered atlas.
            # PNG is lossless; callers verify hash and RGBA before publishing.
            if len(sys.argv)<7 or doc.get('schema')!=2:return False
            target=Path(sys.argv[6])
            if target.exists():return False
            ok,png=cv2.imencode('.png',cv2.cvtColor(rgba,cv2.COLOR_RGBA2BGRA),
                                [cv2.IMWRITE_PNG_COMPRESSION,4])
            if not ok or not 64<=len(png)<=8*1024*1024:return False
            try:
                with target.open('xb') as f:f.write(png.tobytes())
            except OSError:
                return False
            return True
        def write_witness(mesh,positions):
            try:
                store_evidence(sys.argv[7],doc,data,mesh,positions,patch_to_ecef)
            except (OSError,ValueError,IndexError,FloatingPointError):
                pass # exact old stereo geometry is still usable
        mesh=stereo_mesh(doc,data,ecef_to_patch,patch_to_ecef=patch_to_ecef,save_texture=write_photo if len(sys.argv)>=7 and doc.get('schema')==2 else None,
            save_witness=write_witness if len(sys.argv)==8 and doc.get('fusionInput') is True and doc.get('schema')==2 else None)
        if mesh is not None:
            out['captureMesh']=mesh
            data['stats']['meshVertices']=len(mesh['vertices'])
            data['stats']['meshTriangles']=len(mesh['triangles'])
            data['stats']['meshSourceColourFaces']=len(mesh['sourceColourFaces'])
            if mesh.get('texturePixels'):
                data['stats']['meshTexturePixels']=mesh['texturePixels']
                data['stats']['meshTexturedFaces']=len(mesh['texturedFaces'])
    Path(sys.argv[4]).write_text(json.dumps(out,allow_nan=False),encoding='utf-8')
if __name__=='__main__':main()
