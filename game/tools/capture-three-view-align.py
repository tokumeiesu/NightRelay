"""Small relative rotation of an unchanged same-epoch three-camera rig.
Image tracks are split by spatial cells. Surveyed camera positions, intrinsics,
ground controls and raw image files are never modified. Ballast/absolute ground
acceptance remains the normal downstream terrain test.
"""
import cv2, json, math, sys
import numpy as np
from pathlib import Path

PAIRS=((0,1),(0,2),(1,2))

def tracks(images):
    detector=cv2.SIFT_create(nfeatures=2800,contrastThreshold=.026)
    data=[detector.detectAndCompute(im,None) for im in images]
    matcher=cv2.BFMatcher(cv2.NORM_L2)
    def one(a,b):
        if a is None or b is None or min(len(a),len(b))<2:return {}
        return {p.queryIdx:p.trainIdx for pair in matcher.knnMatch(a,b,k=2) if len(pair)==2
                for p,q in [pair] if p.distance<.74*q.distance}
    def both(i,j):
        a,b=data[i][1],data[j][1];f,g=one(a,b),one(b,a)
        return {k:v for k,v in f.items() if g.get(v)==k}
    a,b,c=both(0,1),both(0,2),both(1,2)
    ids=[(i,j,b[i]) for i,j in sorted(a.items()) if i in b and c.get(j)==b[i]]
    return np.array([[data[k][0][row[k]].pt for k in range(3)] for row in ids],dtype=float).reshape(-1,3,2)

def align(views, pts, shape, exclude=None):
    if len(views)!=3 or len(pts)<35:return None
    K=np.array([v['K'] for v in views],dtype=float)
    R=np.array([v['cameraToECEF'] for v in views],dtype=float)
    C=np.array([v['centerECEF'] for v in views],dtype=float)
    D=[np.array(v.get('distortion',[0]*5),dtype=float) for v in views]
    if np.any([np.linalg.norm(C[b]-C[a])<.5 for a,b in PAIRS]):return None
    X=np.stack([cv2.undistortPoints(pts[:,k,None,:],K[k],D[k]).reshape(-1,2) for k in range(3)],axis=1)
    X=np.concatenate([X,np.ones((*X.shape[:2],1))],axis=2)
    def adjusted(x):return np.stack([R[0],R[1]@cv2.Rodrigues(x[:3])[0],R[2]@cv2.Rodrigues(x[3:])[0]])
    def residual(x,idx):
        A=adjusted(x); out=[]
        for i,j in PAIRS:
            n=np.cross(X[idx,i]@A[i].T,(C[j]-C[i])/np.linalg.norm(C[j]-C[i]))@A[j]
            out.append(np.sum(n*X[idx,j],axis=1)/np.maximum(1e-9,np.linalg.norm(n[:,:2]/[K[j,0,0],K[j,1,1]],axis=1)))
        return np.stack(out,axis=1)
    x=np.zeros(6); allids=np.arange(len(pts))
    valid=allids[np.max(np.abs(residual(x,allids)),axis=1)<12.]
    if exclude is not None:
        o=np.asarray(exclude)
        valid=valid[~np.any(((pts[valid]>=o[None,:,0,:]) & (pts[valid]<=o[None,:,1,:])).all(axis=2),axis=1)]
    h,w=shape
    cells=np.floor(pts[:,0]/np.array([w,h])*7).astype(int)
    mask=((cells[:,0]+2*cells[:,1])%4==0)
    fit=valid[~mask[valid]];verify=valid[mask[valid]]
    if len(fit)<24 or len(verify)<12 or len(set(map(tuple,cells[verify])))<5:return None
    if np.min(np.ptp(pts[verify,0],axis=0)/[w,h])<.28:return None
    for _ in range(8):
        r=residual(x,fit).ravel()
        weight=1./np.sqrt(1.+(r/1.2)**2)
        step=1.e-6
        J=np.stack([(residual(x+a,fit)-residual(x-a,fit)).ravel()/(2*step) for a in np.eye(6)*step],axis=1)
        lam=430.
        diff=np.linalg.lstsq(np.r_[J*weight[:,None],lam*np.eye(6)],np.r_[-r*weight,-x*lam],rcond=None)[0]
        x+=diff
        x=(x.reshape((2,3))*np.minimum(1.,.00188/np.maximum(1.e-12,np.linalg.norm(x.reshape((2,3)),axis=1)))[:,None]).reshape(6)
        if np.linalg.norm(diff)<2.e-8:break
    def error(pose):
        # Third image is not used to triangulate these withheld image tracks.
        R1,R2=pose[1].T,pose[2].T
        A=np.c_[R1,-R1@(C[1]-C[0])];B=np.c_[R2,-R2@(C[2]-C[0])]
        xyz=cv2.triangulatePoints(A,B,X[verify,1,:2].T,X[verify,2,:2].T).T
        with np.errstate(divide='ignore',invalid='ignore'):
            point=xyz[:,:3]/xyz[:,3:]; cam=point@pose[0]; good=(cam[:,2]>0) & np.isfinite(cam).all(axis=1)
        if good.sum()<len(verify)*.88:return math.inf,math.inf
        # Report in original pixels, including the source lens distortion.
        uv=cv2.projectPoints(cam[good],np.zeros(3),np.zeros(3),K[0],D[0])[0].reshape(-1,2)
        err=np.linalg.norm(uv-pts[verify[good],0],axis=1)
        return tuple(map(float,np.quantile(err,[.50,.90])))
    b=error(R);a=error(adjusted(x))
    pre=float(np.median(abs(residual(np.zeros(6),verify))))
    post=float(np.median(abs(residual(x,verify))))
    if not all(map(math.isfinite,[*b,*a,pre,post])) or a[0]>1.25 or a[1]>2.2 or a[0]>=b[0]*.85 or a[1]>b[1] or post>.65 or post>=pre*.9:return None
    return {'method':'three-view-withheld-rotation-v1','fit':len(fit),'heldOut':len(verify),
            'thirdBeforePx':b,'thirdAfterPx':a,'pairBeforeMedianPx':pre,'pairAfterMedianPx':post,
            'correctionMrad':(1000*np.linalg.norm(x.reshape((2,3)),axis=1)).tolist(),
            'rotations':adjusted(x).tolist()}

def main():
    source,out=sys.argv[1:]
    doc=json.loads(Path(source).read_text(encoding='utf-8-sig'))
    images=[cv2.imread(x,cv2.IMREAD_GRAYSCALE) for x in doc['images']]
    if len(images)!=3 or any(x is None or x.shape!=images[0].shape or not 180<=min(x.shape)<=max(x.shape)<=1600 for x in images):
        raise ValueError('three equal bounded source crops expected')
    rows=tracks(images)
    result=align(doc['views'],rows,images[0].shape,doc.get('exclude'))
    Path(out).write_text(json.dumps({'status':'verified' if result else 'withheld','tracks':len(rows),'proof':result}),encoding='utf8')
if __name__=='__main__':main()
