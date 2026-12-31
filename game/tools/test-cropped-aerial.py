
import importlib.util
from pathlib import Path
import unittest
import numpy as np

loader=importlib.util.spec_from_file_location('capture',Path(__file__).with_name('capture-reconstruct.py'))
capture=importlib.util.module_from_spec(loader)
loader.loader.exec_module(capture)

class CroppedAerial(unittest.TestCase):
    def test_signed_disparity_keeps_physical_depth(self):
        d=np.linspace(-91.5,-74.2,180)
        l,n=capture.aerial_search({},1184,5900*397,d,1570.,cropped=True)
        assert -118<l<-75 and 32<=n<=64
        assert l+1570>1400
        with self.assertRaises(ValueError):
            capture.aerial_search({},1184,5900*397,d,0.,cropped=False)

    def test_ground_is_check_not_an_offset(self):
        p={'z':17,'x':68244,'y':46134}
        uv=[[.18,.18],[.48,.18],[.82,.18],[.82,.82],[.18,.82],[.48,.82]]
        q=np.arange(-.02,.021,.0031)
        anchors=[[u,v,573+i*.65] for i,(u,v) in enumerate(uv)]
        def points(dz,empty=False):
            out=[]
            for i,(u,v,h) in enumerate(anchors):
                if empty and i>=3:break
                for dx in q:
                    for dy in q:
                        out.append(capture.patch_to_ecef(u+dx,v+dy,h+dz,p))
            return np.array(out)
        d={'patch':p,'groundAnchors':anchors}
        n,error=capture.verify_crop_ground(d,points(-1.8))
        self.assertEqual(n,len(anchors))
        self.assertAlmostEqual(error,1.8,places=4)
        with self.assertRaises(ValueError):capture.verify_crop_ground(d,points(-8.))
        with self.assertRaises(ValueError):capture.verify_crop_ground(d,points(-1.8,True))
        with self.assertRaises(ValueError):capture.verify_crop_ground({'patch':p},points(0.))

if __name__=='__main__':unittest.main()
