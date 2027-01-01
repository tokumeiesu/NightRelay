"""CPU-only regression, no network or source image required."""

import unittest

import numpy as np
from capture_angle_admission import cropped_pair_angle_proof, ortho_relief_screening


def point(u,v,z,patch):
    # ENU in a small synthetic tangent reference patch.
    return np.array([120*u,120*v,z])


def camera(x, y, height, focal=1300.):
    k=np.asarray([[focal,0.,650.],[0.,focal,650.],[0.,0.,1.]])
    return k,np.zeros(5),np.diag([1.,-1.,-1.]),np.asarray([x,y,height])


def doc():
    return dict(rightsConfirmed=True,derivativesAllowed=True,anchorAuthority='independent-survey',
                source='survey calibrated original',framing='image-crop-v1',patch={},
                imageSize=[1300,1300],groundAnchors=[[x,y,0] for x in [.2,.5,.8] for y in [.2,.5,.8]],
                left={'sha256':'a'*64,'captureDate':'2026-06-10'},
                right={'sha256':'b'*64,'captureDate':'2026-06-10'})


class AngleProof(unittest.TestCase):
    def setUp(self):
        self.left=camera(-30.,60.,280.)
        self.right=camera(150.,60.,280.)

    def test_resolves_tall_object(self):
        p=cropped_pair_angle_proof(doc(),self.left,self.right,point)
        self.assertEqual(9,p['angleSupportAnchors'])
        self.assertTrue(34.<p['raySeparationMedianDeg']<36.)
        # Difference of horizontal slopes 180/280, 1300/280 px per metre:
        self.assertAlmostEqual(180./280.*1300./280.,p['reliefSignalPxPerMP25'],places=4)

    def test_adequate_center_baseline_but_vertical_barely_displaces(self):
        with self.assertRaisesRegex(ValueError,'lack overlap'):
            d=doc();d['groundAnchors']=[[.5+.001*x,.5+.002*y,0] for x in range(3) for y in range(3)]
            cropped_pair_angle_proof(d,camera(60,60,280),camera(60,60,400),point)

    def test_angle_can_be_distinct_but_not_resolve_building(self):
        with self.assertRaisesRegex(ValueError,'pixel scale'):
            cropped_pair_angle_proof(doc(),camera(1.5,60,280,210.),camera(118.5,60,700,210.),point)

    def test_sub_degree_crossings_with_source_pixel_evidence(self):
        d=doc();a=camera(58.9,60.,145.,1850.);b=camera(61.1,60.,145.,1850.)
        proof=cropped_pair_angle_proof(d,a,b,point)
        self.assertTrue(.65<proof['raySeparationMedianDeg']<.90)
        self.assertEqual(proof['angleTier'],'reciprocal-subpixel')
        self.assertGreaterEqual(proof['reliefSignalPxPerMP25'],.125)
        for c in (d['left'],d['right']):c.pop('captureDate')
        with self.assertRaisesRegex(ValueError,'pixel scale'):
            cropped_pair_angle_proof(d,a,b,point)

    def test_wrong_epoch_duplicate_and_no_permission(self):
        for change,reason in [
            (lambda d:d['right'].update(captureDate='2025-06-10'),'epoch'),
            (lambda d:d['right'].update(sha256='a'*64),'independent image'),
            (lambda d:d.update(derivativesAllowed=False),'rights'),
            (lambda d:d.update(anchorAuthority='self-reconstructed'),'independent control')
        ]:
            d=doc();change(d)
            with self.assertRaisesRegex(ValueError,reason):
                cropped_pair_angle_proof(d,self.left,self.right,point)

    def test_different_georeferenced_map_products_do_not_pass_as_calibration(self):
        for source in ['NASA Blue Marble','Sentinel-2 L2A','L1C','EOxCloudless 2024','SWISSIMAGE','RGB orthorectified']:
            d=doc();d['source']=source
            with self.assertRaisesRegex(ValueError,'orthorectified map'):
                cropped_pair_angle_proof(d,self.left,self.right,point)
        screen=ortho_relief_screening([(9.,97.),(9.,264.)],10.)
        self.assertGreater(screen['potentialUnrectifiedShiftPx'],.09)
        self.assertLess(screen['potentialUnrectifiedShiftPx'],.1)
        self.assertFalse(screen['supportsMetricGeometry'])


if __name__=='__main__':unittest.main()
