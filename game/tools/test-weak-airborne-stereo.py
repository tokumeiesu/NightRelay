"""Controlled same-date, independent low-angle cameras and true roof heights."""
import importlib.util
from pathlib import Path
import unittest
import cv2
import numpy as np

spec=importlib.util.spec_from_file_location('reconstruct',Path(__file__).with_name('capture-reconstruct.py'))
capture=importlib.util.module_from_spec(spec);spec.loader.exec_module(capture)
from capture_microdisparity import refine_reciprocal

def scene():
    size,F,alt=1104,1600.,155.
    p=dict(z=17,x=65536,y=65536)
    c=capture.patch_to_ecef(.5,.5,50.,p)
    up=capture.patch_to_ecef(.5,.5,51.,p)-c;up/=np.linalg.norm(up)
    east=capture.patch_to_ecef(.5001,.5,50.,p)-c
    east-=up*np.dot(up,east);east/=np.linalg.norm(east)
    south=np.cross(-up,east)
    pose=np.stack((east,south,-up),axis=1)
    k=np.array([[F,0.,(size-1)*.5],[0.,F,(size-1)*.5],[0.,0.,1.]])
    y,x=np.indices((size,size),dtype='f4')
    x=(x-k[0,2])/F;y=(y-k[1,2])/F
    rng=np.random.default_rng(172)
    coarse=rng.integers(16,240,(360,360,3),'u1')
    img=cv2.resize(coarse,(1520,1520),interpolation=cv2.INTER_CUBIC)
    finer=rng.integers(0,255,(1520,1520,3),'u1')
    img=cv2.addWeighted(img,.92,finer,.08,0.)
    def make(B):
        xy=[x*alt+B,y*alt]
        for a,b,u,v,h in ((-20,-5,-19,-6,5.5),(8,22,-15,1,9.5),(-14,-5,7,15,3.2),(11,16,10,15,2.7)):
            zx=x*(alt-h)+B;zy=y*(alt-h)
            belongs=(zx>=a)&(zx<=b)&(zy>=u)&(zy<=v)
            xy=[np.where(belongs,zx,xy[0]),np.where(belongs,zy,xy[1])]
        im=cv2.remap(img,(xy[0]*10.5+759).astype("f4"),(xy[1]*10.5+759).astype("f4"),cv2.INTER_LINEAR)
        cam=dict(K=k.tolist(),distortion=[0.]*5,cameraToECEF=pose.tolist(),
                 centerECEF=(c+B*east+alt*up).tolist(),captureDate='2026-01-02',sha256=('a' if B<0 else 'b')*64)
        return cam,im
    left,a=make(-1.22);right,b=make(1.22)
    return dict(schema=2,patch=p,rightsConfirmed=True,derivativesAllowed=True,anchorAuthority='independent-survey',poseErrorM=.08,
        source='Independent calibrated original image fixture',framing='image-crop-v1',imageSize=[size,size],
        groundAnchors=[[x,y,50.] for x in (.345,.5,.655) for y in (.345,.5,.655)],
        left=left,right=right,depthRangeM=[140.,159.]),a,b

class WeakOriginal(unittest.TestCase):
    def test_exact_low_angle_full_stereo(self):
        d,left,right=scene()
        result=capture.stereo(d,left,right)
        s=result['stats']
        self.assertEqual(s['angleTier'],'reciprocal-subpixel')
        self.assertGreater(.98,s['raySeparationMedianDeg']);self.assertGreater(s['raySeparationMedianDeg'],.73)
        self.assertGreater(s['subpixelVerifiedPixels'],500)
        self.assertLess(s['subpixelClosureMedianPx'],.24)
        self.assertGreaterEqual(s['terrainChecks'],5)
        xyz=capture.ecef_to_patch(result['world'],d['patch'])
        xy=(xyz[:,:2]-.5)*(40075016.68557849/131072)
        evidence=[]
        for x0,x1,y0,y1,h in [(-20,-5,-19,-6,55.5),(8,22,-15,1,59.5),(-14,-5,7,15,53.2),(11,16,10,15,52.7)]:
            keep=(xy[:,0]>x0+1.)&(xy[:,0]<x1-1.)&(xy[:,1]>y0+1.)&(xy[:,1]<y1-1.)
            if np.count_nonzero(keep)>=12:
                med=float(np.median(xyz[keep,2]));self.assertLess(abs(med-h),1.5,(med,h));evidence.append((int(keep.sum()),round(med-h,3)))
        self.assertGreaterEqual(len(evidence),3)
        print({k:s[k] for k in ('raySeparationMedianDeg','reliefSignalPxPerMP25','subpixelVerifiedPixels','terrainChecks','terrainMedianM')},evidence)
    def test_do_not_accept_flat_or_identical_fake_disparity(self):
        a=np.full((100,140),100,'u1');z=np.full(a.shape,5.25,'f4')
        self.assertFalse(refine_reciprocal(a,a,z,-z)[1].any())
        a=np.random.default_rng(50).integers(0,255,a.shape,'u1')
        self.assertFalse(refine_reciprocal(a,a,z,-z)[1].any())

if __name__=='__main__':unittest.main()
