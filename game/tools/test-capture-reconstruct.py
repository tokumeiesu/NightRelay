"""Synthetic calibrated imagery: test actual OpenCV computation, not a mocked matcher."""
import importlib.util, pathlib, unittest, math
import numpy as np
import cv2
S=importlib.util.spec_from_file_location('capture',pathlib.Path(__file__).with_name('capture-reconstruct.py'));c=importlib.util.module_from_spec(S);S.loader.exec_module(c)

def fixture():
    w,h=640,480;f=320.;p={'z':17,'x':65536,'y':65536};ground=c.patch_to_ecef(.5,.5,0,p)
    lon=((p['x']+.5)/c.N*2-1)*math.pi;lat=math.atan(math.sinh(math.pi*(1-2*(p['y']+.5)/c.N)))
    up=np.array([math.cos(lat)*math.cos(lon),math.cos(lat)*math.sin(lon),math.sin(lat)]);east=np.array([-math.sin(lon),math.cos(lon),0]);north=np.cross(up,east);rot=np.column_stack((east,-north,-up));o=ground+up*8
    k=[[f,0,w/2],[0,f,h/2],[0,0,1]];cam=lambda center:{'K':k,'cameraToECEF':rot.tolist(),'centerECEF':center.tolist(),'distortion':[0]*5}
    # f*baseline/depth = 120 px. Independent second view on the same textured plane.
    rng=np.random.default_rng(16);tex=rng.integers(0,256,(h,w+120,3),dtype=np.uint8);tex=cv2.GaussianBlur(tex,(3,3),.6)
    left=tex[:,:w].copy();right=tex[:,120:120+w].copy()
    doc={'patch':p,'poseErrorM':.01,'left':cam(o),'right':cam(o+east*3),'grids':[{'kind':'ground','width':9,'height':9,'bounds':[.492,.492,.507,.507]}]}
    return doc,left,right

class TestStereo(unittest.TestCase):
    def test_actual_stereo(self):
        doc,l,r=fixture();data=c.stereo(doc,l,r);self.assertGreater(data['stats']['features'],24);self.assertGreater(data['stats']['acceptedPixels'],10000)
        v=c.ecef_to_patch(data['world'],doc['patch']);self.assertLess(float(np.median(abs(v[:,2]))),.02)
        g=c.grids(doc,data);self.assertTrue(g);self.assertGreater(sum(x is not None for x in g[0]['vertices']),20)
        for x in filter(None,g[0]['vertices']):self.assertLess(abs(x[2]),.1)
        # Original sampled RGB, not a generated surface color.
        self.assertTrue(all(len(x)==6 and all(isinstance(a,int) for a in x[3:]) for x in filter(None,g[0]['vertices'])))
    def test_facade_projection(self):
        doc,l,r=fixture();p=doc['patch'];center=c.patch_to_ecef(.5,.5,5,p);lon=((p['x']+.5)/c.N*2-1)*math.pi;lat=math.atan(math.sinh(math.pi*(1-2*(p['y']+.5)/c.N)))
        up=np.array([math.cos(lat)*math.cos(lon),math.cos(lat)*math.sin(lon),math.sin(lat)]);east=np.array([-math.sin(lon),math.cos(lon),0]);north=np.cross(up,east);rot=np.column_stack((east,-up,north));o=center-north*8
        for name,pos in [('left',o),('right',o+east*3)]:doc[name]['cameraToECEF']=rot.tolist();doc[name]['centerECEF']=pos.tolist()
        f={'buildingId':'wall','a':[.495,.5],'b':[.505,.5],'base':3.5,'top':6.5};doc['facades']=[f]
        data=c.stereo(doc,l,r);bindings,atlas=c.facade_atlas(doc,data);self.assertEqual(len(bindings),1);self.assertEqual(atlas.shape,(512,512,3));self.assertGreater(atlas[:256,:256].std(),15)
        doc['facades']=[{**f,'a':[.495,.49],'b':[.505,.49]}];self.assertEqual(c.facade_atlas(doc,data)[0],[])
    def test_bad_alignment(self):
        doc,l,r=fixture();r=np.roll(r,25,axis=0)
        with self.assertRaises(ValueError):c.stereo(doc,l,r)
    def test_bad_pose(self):
        doc,l,r=fixture();doc['right']['cameraToECEF'][0][0]=4
        with self.assertRaises(ValueError):c.stereo(doc,l,r)
    def test_no_texture(self):
        doc,l,r=fixture()
        with self.assertRaises(ValueError):c.stereo(doc,np.zeros_like(l),np.zeros_like(r))
    def test_mixed_height(self):
        doc,l,r=fixture();p=doc['patch'];q=np.array([c.patch_to_ecef(.5,.5,h,p) for h in [0,0,.9,.9]])
        doc['grids']=[{'kind':'road','width':3,'height':3,'bounds':[.49,.49,.51,.51]}]
        self.assertEqual(c.grids(doc,{'world':q,'rgb':np.zeros((4,3),np.uint8)}),[])
if __name__=='__main__':unittest.main()
