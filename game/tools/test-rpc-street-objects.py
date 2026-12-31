"""Independent ground/occlusion cases and the three-camera RPC work path."""
from pathlib import Path
import json
import runpy
import subprocess
import sys
import tempfile
import unittest
import warnings
import numpy as np
import rasterio
from rasterio.transform import RPCTransformer
from scene_features import no_plant
from rpc_faces import View
from rpc_street_objects import recover

here=Path(__file__).resolve().parent
fixture=runpy.run_path(str(here/'test-rpc-faces.py'))

def up(data):
    return np.repeat(np.repeat(data,4,axis=0),4,axis=1)

def patch():
    heights=np.full((128,128),4.)
    colour=np.full((128,128,3),[101,94,89],dtype='u1')
    heights[59:65,61:67]=9.
    heights[62:65,61:64]=4.
    colour[heights>5]=[52,149,76]
    return heights,colour

class StreetTests(unittest.TestCase):
    def test_observed_outline_and_native_colour(self):
        z,r=patch()
        out,occ,deny=recover(up(z),up(r),np.zeros((512,512),bool),None,256,1.)
        self.assertEqual(len(out),1)
        obj=out[0]
        self.assertEqual(obj['evidence'],'rpc-raised-silhouette')
        self.assertEqual(obj['samples'],27)
        V=np.asarray(obj['v'])
        top=np.array([t=='1' for t in obj['top']])
        self.assertTrue(np.all(V[top,2]==5))
        self.assertTrue(np.all(V[top,3:]==[52,149,76]))
        self.assertTrue(np.all(V[~top,2]==0))
        indices=np.asarray(obj['i']).reshape(-1,3)
        roof=top[indices].all(1)
        self.assertEqual(roof.sum(),54)
        mid=V[indices[roof],:2].mean(1)
        self.assertFalse(((mid[:,0]<64/128)&(mid[:,1]>62/128)).any()) # the L is not a filled box
        self.assertGreater(deny.sum(),0)
        self.assertEqual(len(occ),1)
    def test_not_in_building_or_road_or_replacing_measured(self):
        z,r=patch()
        a={'span':256.,'masks':[[[.46,.45],[.54,.45],[.54,.54],[.46,.54]]]}
        b={'span':256.,'roads':[[[.4,.485],[.68,.485],4.]]}
        for mask in (no_plant(a),no_plant(b)):
            self.assertEqual(recover(up(z),up(r),mask,None,256,1.)[0],[])
        c=np.full((512,512,6),np.nan,'f4')
        c[60*4:61*4,62*4:63*4,0]=9.
        self.assertEqual(recover(up(z),up(r),np.zeros_like(c[:,:,0],bool),c,256,1.)[0],[])
    def test_reject_low_points_and_ramp(self):
        _,r=patch()
        a=np.full((128,128),4.);a[60,63]=9.
        b=np.broadcast_to(np.arange(128)*.13,(128,128))
        for z in (a,b):
            self.assertEqual(recover(up(z),up(r),np.zeros((512,512),bool),None,256,1.)[0],[])
    def test_only_the_view_behind_the_object_is_occluded(self):
        z,r=patch()
        # The independent silhouette closes the camera mask between depth
        # samples; it is not an image source for the confirmed wall.
        _,objects,_=recover(up(z),up(r),np.zeros((512,512),bool),None,256,1.)
        self.assertEqual(len(objects),1)
        with tempfile.TemporaryDirectory() as folder:
            path=Path(folder)
            req,(views,levels)=fixture['fixture'](path,[fixture['building']()])
            wall=np.array([[[.55,.34,4.],[.55,.66,4.],[.55,.66,18.]],
                           [[.55,.34,4.],[.55,.66,18.],[.55,.34,18.]]])
            point=np.array([[[.55,.477,5.25],[.55,.56,5.25],[.55,.477,12.]]])
            for idx,(rpc,rgb,mask) in enumerate(views[:2]):
                with RPCTransformer(rpc) as tr:
                    plain=View(tr,rgb,mask,req,[(wall,5)],np.empty((0,3)),levels[0])
                    guarded=View(tr,rgb,mask,req,[(wall,5),(objects[0],-1)],np.empty((0,3)),levels[0])
                    self.assertTrue(plain.pull(point,5,2.5)[1].all())
                    expected=[[idx==0,True,True]]
                    np.testing.assert_array_equal(guarded.pull(point,5,2.5)[1],expected)
    def test_real_camera_path_from_synthetic_images(self):
        with tempfile.TemporaryDirectory() as folder:
            p=Path(folder);chips=p/'satellite-rpc';out=p/'worker';out.mkdir()
            wall=fixture['building']((.495,.35,.68,.66),height=14.)
            object_truth=fixture['building']((.342,.413,.412,.480),height=5.)
            req,_=fixture['fixture'](chips,[wall,object_truth])
            req.update(rows=[{**wall[0],'flat':True}],masks=[wall[0]['ring']],roads=[],
                       photo=False,base=False,estimate=True,streetContext=True)
            def run(patch={}):
                path=out/'fit.json';path.write_text(json.dumps({**req,**patch}))
                return json.loads(subprocess.check_output([sys.executable,'-B',str(here/'surface-fit.py'),str(path),str(p/'cloud-grid')]))
            got=run()
            self.assertGreater(got['stereoSamples'],3500)
            self.assertEqual(len(got['street']),1)
            v=np.asarray(got['street'][0]['v'])
            top=v[:,2]>0
            self.assertAlmostEqual(float(np.median(v[top,2])),5.,delta=1.)
            self.assertAlmostEqual(float(np.mean(v[top,0])),.377,delta=.026)
            self.assertAlmostEqual(float(np.mean(v[top,1])),.446,delta=.026)
            self.assertGreater(v[top,5].mean()-v[top,3].mean(),24)
            self.assertGreater(got['rpcWalls'],0)
            self.assertEqual(run({'streetProtected':True})['street'],[])
            self.assertEqual(run({'streetContext':False})['street'],[])

if __name__=='__main__':
    warnings.filterwarnings('ignore',category=rasterio.errors.NotGeoreferencedWarning)
    if len(sys.argv)==3 and sys.argv[1]=='--fixture':
        fixture['fixture'](Path(sys.argv[2]),[fixture['building']((.495,.35,.68,.66),height=14.),
          fixture['building']((.342,.413,.412,.480),height=5.)])
        sys.exit()
    unittest.main()

