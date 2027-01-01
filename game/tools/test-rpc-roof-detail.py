"""Known depth/RGB scenes: validate evidence, scale and occluded texture."""
import json
from pathlib import Path
import runpy
import subprocess
import sys
import tempfile
import unittest
import warnings
import numpy as np
import rasterio
from rpc_roof_detail import raised_parts

fixture=runpy.run_path(str(Path(__file__).with_name('test-rpc-faces.py')))
RING=fixture['building']()[0]['ring']

def up(y):
    return np.repeat(np.repeat(y,4,axis=0),4,axis=1)

def depth_scene():
    z=np.full((128,128),4.)
    color=np.full((128,128,3),[120,102,90],dtype='u1')
    z[45:84,46:77]=18.
    return z,color

class RoofDetailTests(unittest.TestCase):
    def test_relative_height_size_and_own_rgb(self):
        z,rgb=depth_scene()
        z[58:62,58:62]=21.
        rgb[58:62,58:62]=[168,139,88]
        z[69,69]=20. # one source cell cannot become a separate object
        self.assertEqual(raised_parts(up(z),up(rgb),RING,14,256,1.),
            [[.46875,.46875,8.,8.,3.,168,139,88]])
    def test_not_a_raised_object(self):
        for mode in ('one-cell','slope','wrong-ground','roof-edge','void','large'):
            with self.subTest(mode=mode):
                z,rgb=depth_scene()
                z[58:62,58:62]=21.
                if mode=='one-cell':z[58:62,58:62]=18.;z[58,59]=21.
                if mode=='slope':z[45:84,46:77]=17.+np.arange(39)[:,None]*.19
                if mode=='wrong-ground':z[z==4.]=9.
                if mode=='roof-edge':z[58:62,58:62]=18.;z[45:50,58:62]=21.
                if mode=='void':z[50:70,50:70]=np.nan;z[58:62,58:62]=21.
                if mode=='large':z[54:65,55:68]=21.
                self.assertEqual(raised_parts(up(z),up(rgb),RING,14,256,1.),[])
        z,rgb=depth_scene()
        self.assertEqual(raised_parts(up(z),up(rgb),RING,14,256,2.),[])
        # An extended rooftop component is eligible only when at least
        # three independent images corroborate a considerable internal core.
        z,rgb=depth_scene();z[56:63,57:64]=21.
        two=np.where(np.isfinite(z),2,0).astype('u1')
        self.assertEqual(raised_parts(up(z),up(rgb),RING,14,256,1.,two),[])
        three=two.copy();three[57:62,58:63]=3
        self.assertEqual(raised_parts(up(z),up(rgb),RING,14,256,1.,three)[0][2:5],[14.,14.,3.])

    def test_native_rpc_worker_with_rooftop_structure(self):
        with tempfile.TemporaryDirectory() as root:
            p=Path(root);chips=p/'satellite-rpc';out=p/'result';out.mkdir()
            outer=fixture['building']()
            stair=fixture['building']((.415,.435,.470,.490),height=17.)
            req,_=fixture['fixture'](chips,[outer,stair])
            req.update(rows=[{**outer[0],'flat':True}],photo=False,base=False,estimate=True)
            proc=Path(__file__).with_name('surface-fit.py')
            def run(extra={}):
                f=out/'fit.json';f.write_text(json.dumps({**req,**extra}))
                return json.loads(subprocess.check_output([sys.executable,'-B',str(proc),str(f),str(p/'cloud-grid')]))
            got=run()
            row=got['rows'][0]
            self.assertEqual(row.get('roofObjectEvidence'),'rpc-stereo-relative-protrusions',row)
            self.assertEqual(len(row['roofObjects']),1)
            part=row['roofObjects'][0]
            self.assertLess(abs(part[0]-(.415+.470)/2),.020)
            self.assertLess(abs(part[1]-(.435+.490)/2),.020)
            self.assertAlmostEqual(part[4],3,delta=1.)
            # Ground truth is 14.08 m on each side. The older matcher only
            # saw the centre; three-angle evidence can report the outer extent.
            self.assertTrue(8<=part[2]<=16 and 8<=part[3]<=16)
            self.assertLess(max(abs(part[2]-14.08),abs(part[3]-14.08)),4.2)
            self.assertGreater(part[-1],115)
            self.assertEqual(got['rpcRoofs'],1) # occluder doesn't discard the entire base roof
            self.assertGreater(got['stereoSamples'],3500)
            self.assertNotIn('roofObjects',run({'geometryProtected':True})['rows'][0])
            self.assertNotIn('roofObjects',run({'estimate':False})['rows'][0])

if __name__=='__main__':
    warnings.filterwarnings('ignore',category=rasterio.errors.NotGeoreferencedWarning)
    unittest.main()

