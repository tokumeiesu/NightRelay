"""Validate genuine camera-to-wall reprojection of a known nonplanar western window wall."""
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
from rpc_wall_detail import depth_at, _grid_from_cells

here=Path(__file__).resolve().parent
fixture=runpy.run_path(str(here/'test-rpc-faces.py'))

class LocalWallTests(unittest.TestCase):
    def invoke(self,root,cams,shape=True,registered=False):
        p=Path(root);chips=p/'satellite-rpc';out=p/'worker';out.mkdir(exist_ok=True)
        row=fixture['building']()
        row[0]['truthLocalDepth']=shape
        req,_=fixture['fixture'](chips,[row],cams)
        req.update(rows=[{**row[0],'flat':True,'registered':[3] if registered else []}],
            photo=False,base=False,estimate=True)
        f=out/'fit.json';f.write_text(json.dumps(req))
        return json.loads(subprocess.check_output([sys.executable,'-B',str(here/'surface-fit.py'),str(f),str(p/'cloud-grid')]))['rows'][0]
    def test_true_bay_and_recess_from_rgb_geotiff(self):
        with tempfile.TemporaryDirectory() as root:
            record=self.invoke(root,fixture['CAM'])
            wall=record['rpcWalls'][3]
            self.assertEqual(wall['depthEvidence'],'paired-rpc-facade-disparity')
            self.assertEqual(wall['depthViews'],3)
            # Boundary RGB support is deliberately stricter than the depth-fit
            # support; the synthetic silhouette's unsafe rim is not paired.
            self.assertGreater(wall['coverage'],.90)
            self.assertGreater(wall['pairCoverage'],.71)
            self.assertTrue(all('depthGrid' not in w for w in record['rpcWalls'][:3] if w))
            grid=np.array(wall['depthGrid']).reshape(7,9)
            self.assertGreaterEqual(depth_at(grid,np.array(.30),np.array(.51)),.65)
            self.assertLessEqual(depth_at(grid,np.array(.74),np.array(.50)),-.46)
            self.assertEqual(depth_at(grid,np.array(.5),np.array(.5)),0.)
            self.assertTrue((grid[[0,-1]]==0.).all() and (grid[:,[0,-1]]==0.).all())
            self.assertLessEqual(np.max(abs(grid)),1.2)
            u,v=np.meshgrid((np.arange(70)+.5)/70,(np.arange(70)+.5)/70)
            measured=fixture['local_facade_truth'](u,v)
            reconstructed=depth_at(grid,u,v)
            before=float(np.sqrt(np.mean(measured**2)))
            after=float(np.sqrt(np.mean((measured-reconstructed)**2)))
            self.assertLess(after,before*.70)
            print('PASS independent geometric reference: plane RMSE %.3f m, local mesh %.3f m'%(before,after),flush=True)
            with rasterio.open(Path(root)/'worker'/'rpc-faces.png') as img:
                left=img.read([1,2,3])[:,(wall['slot']//16)*64+12:(wall['slot']//16)*64+51,(wall['slot']%16)*64+12:(wall['slot']%16)*64+51]
            tone=left.mean((1,2))
            self.assertGreater(tone[1]-max(tone[0],tone[2]),32)
            self.assertIn('rpcRoof',record)
    def test_one_view_can_supply_colour_but_not_depth(self):
        with tempfile.TemporaryDirectory() as root:
            r=self.invoke(root,((.05,3.8),(4.4,1.9)))
            wall=r['rpcWalls'][3]
            self.assertEqual((wall['views'],wall['viewMask']),(1,2))
            self.assertNotIn('depthGrid',wall)
            self.assertEqual(wall['relief'],0)
    def test_planar_or_registered_stays_without_new_depth(self):
        with tempfile.TemporaryDirectory() as root:
            r=self.invoke(root,fixture['CAM'],shape=False)
            self.assertIsNotNone(r['rpcWalls'][3])
            self.assertTrue(all('depthGrid' not in w for w in r['rpcWalls'] if w))
            r=self.invoke(root,fixture['CAM'],registered=True)
            self.assertIsNone(r['rpcWalls'][3])
    def test_isolated_or_wallwide_displacements_discarded(self):
        isolated=np.zeros((6,8))
        isolated[1,2]=1.2
        isolated[2,5]=-1.2
        self.assertIsNone(_grid_from_cells(isolated))
        self.assertIsNone(_grid_from_cells(np.ones((6,8))))
        same=np.zeros((6,8));same[1:4,2:5]=.8
        grid,_=_grid_from_cells(same)
        self.assertTrue((grid[:,0]==0).all() and (grid[:,-1]==0).all())

if __name__=='__main__':
    warnings.filterwarnings('ignore',category=rasterio.errors.NotGeoreferencedWarning)
    unittest.main()

