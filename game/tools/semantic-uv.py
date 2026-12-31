"""Associate a segmentation mask with glTF triangle UVs, evidence only.
Input must describe the exact registered texture (no atlas/ground-view inference assumption).
"""
import argparse, hashlib, json
import numpy as np

def triangle_candidates(uv,mask,confidence,registration):
    uv=np.asarray(uv,dtype=np.float64);mask=np.asarray(mask);confidence=np.asarray(confidence)
    if uv.ndim!=3 or uv.shape[1:]!=(3,2) or len(uv)>300000 or not np.isfinite(uv).all():raise ValueError('invalid UV')
    if mask.ndim!=2 or mask.dtype!=np.bool_ or confidence.shape!=mask.shape or not np.isfinite(confidence).all() or not mask.size or mask.size>4096**2:raise ValueError('invalid mask')
    if registration.get('sameTexture') is not True or registration.get('texCoord')!=0 or registration.get('transform')!='identity' or registration.get('imageDomain')!='registered-street-photo':raise ValueError('unregistered or out-of-domain texture')
    # glTF UV origin upper left. Reject repeat/mirror and degenerate triangles.
    h,w=mask.shape;out=[]
    for i,t in enumerate(uv):
        if np.any(t<0) or np.any(t>=1):continue
        u,v=t[1]-t[0],t[2]-t[0]
        if abs(u[0]*v[1]-u[1]*v[0])*h*w<2:continue
        # Conservative sample grid including edge midpoints and centroid. Not full coverage proof.
        points=np.vstack([t,(t+np.roll(t,-1,axis=0))/2,t.mean(axis=0)])
        x=(points[:,0]*w).astype(int);y=(points[:,1]*h).astype(int)
        if np.all(mask[y,x]) and np.all(confidence[y,x]>=.98):out.append(i)
    return {'candidateFaces':out,'independent':False,'renderUnchanged':True,'removalAuthorized':False}

def main():
    p=argparse.ArgumentParser();p.add_argument('uv_json');p.add_argument('image');p.add_argument('mask');p.add_argument('output');a=p.parse_args()
    with open(a.uv_json) as f:doc=json.load(f)
    if hashlib.sha256(open(a.image,'rb').read()).hexdigest()!=doc.get('textureSha256'):raise ValueError('texture mismatch')
    with np.load(a.mask,allow_pickle=False) as z:
        if str(z['imageSha256'])!=doc['textureSha256']:raise ValueError('inference image mismatch')
        result=triangle_candidates(doc['triangleUV'],z['candidate'],z['confidence'],doc['registration'])
    with open(a.output,'x') as f:json.dump(result,f)
if __name__=='__main__':main()
