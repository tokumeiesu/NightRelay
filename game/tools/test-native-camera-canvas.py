"""Translation-only photogrammetry, with no fake usable pixels."""
from pathlib import Path
from tempfile import TemporaryDirectory
from PIL import Image
import cv2
import importlib.util
import numpy as np
spec=importlib.util.spec_from_file_location('capture',Path(__file__).with_name('capture-reconstruct.py'))
m=importlib.util.module_from_spec(spec);spec.loader.exec_module(m)
with TemporaryDirectory() as d:
    d=Path(d); rng=np.random.default_rng(14)
    s1=(398,350)
    s2=(298,366)
    a=rng.integers(0,256,(s1[1],s1[0],3),'u1');b=rng.integers(0,256,(s2[1],s2[0],3),'u1')
    Image.fromarray(a).save(d/'a.png');Image.fromarray(b).save(d/'b.png')
    camera=lambda s,o:{'chipSize':list(s),'K':[[460.,0.,s[0]*.5],[0.,455.,s[1]*.5],[0.,0.,1.]],'cameraToECEF':np.eye(3).tolist(),'centerECEF':[6378137.,o,100.]}
    raw={'schema':2,'framing':'image-crop-v1','imageSize':list(s1),'left':camera(s1,0),'right':camera(s2,5),
         'nativeWindows':[(0,0,9999,9999)]*2}
    tx,l,r,masks=m.pair_frames(raw,d/'a.png',d/'b.png')
    assert tx['imageSize']==[398,366]
    for name,img,original,mask,window in zip(('left','right'),[l,r],[a,b],masks,tx['nativeWindows']):
        x,y,u,v=window
        assert np.array_equal(img[y:v,x:u],original)
        assert np.count_nonzero(mask)==(v-y-20)*(u-x-20)
        assert np.all(mask[y+10:v-10,x+10:u-10]==255)
        uv=cv2.undistortPoints(np.array([[[152.,125.]]]),np.asarray(raw[name]['K']),None)
        adj=cv2.undistortPoints(np.array([[[152.+x,125.+y]]]),np.asarray(tx[name]['K']),None)
        np.testing.assert_allclose(uv,adj,atol=1.e-10)
    try:m.pair_frames({**raw,'right':{**raw['right'],'chipSize':[300,366]}},d/'a.png',d/'b.png')
    except ValueError:pass
    else:raise AssertionError('invalid size metadata')
print('PASS exact pixels and original rays under integer translation; no valid fake border, reject false dimensions')
