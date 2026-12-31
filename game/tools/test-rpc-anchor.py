"""Independent calibrated oblique scenes for the local ground consensus."""
from pathlib import Path
import runpy
import tempfile
import unittest

import numpy as np
from rasterio.transform import RPCTransformer
from rpc_anchor import infer_ground_anchor
from rpc_faces import project
from satellite_rpc import _sample

fixture = runpy.run_path(str(Path(__file__).with_name('test-rpc-faces.py')))
building, make = fixture['building'], fixture['fixture']


def boxes():
    return [
        building((.13,.20,.29,.35),height=9.),
        building((.60,.19,.76,.34),height=13.),
        building((.33,.61,.50,.77),height=15.),
    ]


class GroundAnchor(unittest.TestCase):
    def evaluate(self, source=None, cam=None, change=None, levels=None, modify=None):
        source=boxes() if source is None else source
        cam=(4.4,1.9) if cam is None else cam
        for row,_ in source:
            row['flat']=True
            row['anchorHeightEvidence']='plateau:measuredHeight'
        with tempfile.TemporaryDirectory() as d:
            req,(cameras,search)=make(Path(d),source,cams=(cam,))
        if change is not None:
            change(req)
        rpc,rgb,mask=cameras[0]
        if modify is not None:
            modify(rgb,mask)
        with RPCTransformer(rpc) as pr:
            return infer_ground_anchor(req,search if levels is None else levels,rgb,mask,
                                       lambda xyz:project(pr,req,xyz),_sample)

    def test_three_independent_roofs_recover_local_height(self):
        found=self.evaluate()
        self.assertIsNotNone(found)
        self.assertEqual(found['support'],3)
        self.assertEqual(found['kind'],'roof-consensus')
        self.assertAlmostEqual(found['ground'],4.,delta=.75)
        self.assertLessEqual(found['spreadM'],1.)
        self.assertGreater(found['radiusM'],45.)
        self.assertLessEqual(found['radiusM'],120.)

    def test_input_provenance_and_nonflat_roofs_do_not_anchor(self):
        for change in (
                lambda r:r['rows'][0].pop('anchorHeightEvidence'),
                lambda r:r['rows'][0].update(heightInferred=True),
                lambda r:r['rows'][0].update(anchorHeightEvidence='overture:floor-estimate'),
                lambda r:r['rows'][0].update(flat=False),
                lambda r:r['rows'][0].update(pyramid={'rise':3}),
                lambda r:r['rows'].extend([r['rows'][0]]*4) or r['rows'].pop(2)):
            self.assertIsNone(self.evaluate(change=change))

    def test_wrong_heights_with_no_common_flat_terrain_fail_closed(self):
        self.assertIsNone(self.evaluate(change=lambda r:r['rows'][0].update(height=15.)))
        self.assertIsNone(self.evaluate(levels=np.arange(4.,29.)))
        self.assertIsNone(self.evaluate(modify=lambda a,m:a.fill(127)))

    def test_degenerate_view_and_foreground_mask(self):
        self.assertIsNone(self.evaluate(cam=(0.,0.)))
        self.assertAlmostEqual(self.evaluate(cam=(4.4,.01))["ground"],4.,delta=.75)
        self.assertIsNone(self.evaluate(modify=lambda a,m:m[:300].fill(False)))

    def test_orthometric_height_is_never_used(self):
        def metadata(req):
            req['terrain']={'datum':'JGD-orthometric','heights':[646.]}
            req['groundMeters']=-120.
        self.assertEqual(self.evaluate(),self.evaluate(change=metadata))

if __name__=='__main__':unittest.main()
