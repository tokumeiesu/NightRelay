"""Independent rotated single-photo hip, gable, flat and adversarial evidence."""
from pathlib import Path
from math import sin,cos,radians
import runpy
import unittest
import numpy as np
from shapely import Polygon
from aerial_roofs import optical_roof_shape
fit=runpy.run_path(str(Path(__file__).with_name('surface-fit.py')))['fit']

N=512
Y,X=np.mgrid[:N,:N]+.5

def fixture(angle,case,offset=0.):
    t=radians(angle);axis=np.array([cos(t),sin(t)]);side=np.array([-sin(t),cos(t)])
    xy=np.stack((X-250,Y-225),-1);u,v=xy@axis,xy@side
    ring=np.array([(250,225)+axis*x+side*y for x,y in
                   [(-35,-19),(35,-19),(35,19),(-35,19)]])
    interior=(abs(u)<35)&(abs(v)<19)
    img=np.full((N,N),114.,float)
    col=np.where(v<offset,96.,181.)
    if case=='hipped':
        end=(35-abs(u))<19-abs(v)
        col[end&(u<0)]=139.;col[end&(u>0)]=133.
    elif case=='falseHip':
        col[abs(u)>16]=133.
    elif case=='parking':
        col[:]=124
        col[np.mod(v+20,6)<1.5]=245
    elif case=='flat':
        col[:]=140
    elif case=='unbounded':
        img[v>0]=180
    img[interior]=col[interior]
    image=np.stack([img]*3,-1)
    if case=='vegetation':image[:,:,1]+=43
    return ring, image.astype('u1')

class OpticalShape(unittest.TestCase):
    def test_distinct_gable_hypotheses_and_hips_rotated(self):
        for degrees in (0,17,35,78,90,113):
            for kind in ('gabled','hipped'):
                ring,image=fixture(degrees,kind)
                result=optical_roof_shape(Polygon(ring),image,.24,9.)
                self.assertEqual(result['kind'],kind)
                self.assertLessEqual(abs((result['direction']-(90+degrees)+90)%180-90),.5)
                self.assertEqual(result['roofRiseEvidence'],'modelled-from-footprint')
                self.assertEqual(result['roofShapeEvidence'],'optical-ridge-and-hips' if kind=='hipped' else 'optical-continuous-ridge')
    def test_off_center_crease_keeps_observed_location(self):
        for degrees in (0,29,90,130):
            for distance in (-6.,6.):
                ring,image=fixture(degrees,'gabled',distance)
                row=optical_roof_shape(Polygon(ring),image,.24,9.)
                self.assertIsNotNone(row,(degrees,distance))
                self.assertEqual(row['kind'],'gabled')
                frac=row['ridgeFraction']
                t=radians(row['direction']);target=np.array([cos(t),sin(t)])
                signed=float(np.array([-sin(radians(degrees)),cos(radians(degrees))])@target)
                self.assertAlmostEqual(frac,.5+signed*distance/38.,delta=.040)
    def test_flat_vegetation_parking_or_wrong_hip_not_raised(self):
        for kind in ('flat','vegetation','parking','unbounded','falseHip'):
            l,image=fixture(35,kind)
            self.assertIsNone(optical_roof_shape(Polygon(l),image,.24,9.))
    def test_end_to_end_worker_preserves_height_and_measured_survey_priority(self):
        ring,image=fixture(0,'gabled')
        row={'ring':(ring/512).tolist(),'height':9.,'flat':True}
        cloud=np.full((N,N,6),np.nan,'f4')
        result=fit(row,image,cloud,512*.24,detail=True)
        self.assertEqual(result['method'],'aerial-ridge-estimate')
        self.assertEqual(row['height'],9.)
        self.assertNotIn('observedHeight',result)
        cloud[:,:,0]=27.+2.5*(1.-abs(Y-225)/19.)
        result=fit(row,image,cloud,512*.24,detail=True)
        self.assertEqual(result['method'],'lidar-fit')
        self.assertNotIn('roofRiseEvidence',result)
        self.assertAlmostEqual(result['rise'],2.5,places=2)
        row['flat']=False
        cloud[:]=np.nan
        result=fit(row,image,cloud,512*.24,detail=True)
        self.assertNotIn('kind',result)

if __name__=='__main__':unittest.main()
