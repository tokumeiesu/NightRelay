"""Independent photometry perturbations at fixed known subpixel disparity."""
import unittest
import cv2
import numpy as np
from capture_microdisparity import refine_reciprocal


class IndependentRadiometry(unittest.TestCase):
    def setUp(self):
        self.rng=np.random.default_rng(7781)
        self.y,self.x=np.indices((240,360),dtype='f4')
        noise=self.rng.integers(25,235,self.x.shape,'u1')
        self.left=cv2.addWeighted(cv2.GaussianBlur(noise,(5,5),.86),.70,noise,.30,0.)
        self.true=3.38
        self.seed=np.full(self.left.shape,3.22,'f4')
        self.interior=(self.x>20)&(self.x<340)&(self.y>10)&(self.y<230)
        self.clahe=cv2.createCLAHE(clipLimit=1.35,tileGridSize=(12,12))

    def other(self,texture=None):
        q=self.left if texture is None else texture
        q=(.14+(q.astype('f4')/255.)**1.65*.83)*255.
        q=q+np.where(self.x>175.,40.,-3.)+(self.y-130.)*.10
        q=cv2.remap(cv2.GaussianBlur(q.astype('f4'),(7,7),.65),self.x+self.true,self.y,cv2.INTER_LINEAR)
        return np.uint8(np.clip(q+self.rng.normal(0,1.1,q.shape),0.,255.))

    def verify(self,left,right,seed=None):
        if seed is None:seed=self.seed
        a,b=self.clahe.apply(left),self.clahe.apply(right)
        return tuple(refine_reciprocal(a,b,seed,-seed,radiometric=ok) for ok in (False,True))

    def test_adds_true_disparity_without_lowering_precision(self):
        old,new=self.verify(self.left,self.other())
        def metrics(result):
            value,admitted,sigma,cycle=result
            valid=admitted&self.interior
            truth=valid&(abs(value-self.true)<=.16)
            return np.count_nonzero(truth)/np.count_nonzero(valid), np.count_nonzero(truth)/np.count_nonzero(self.interior)
        p0,r0=metrics(old);p1,r1=metrics(new)
        self.assertGreater(p1,.91);self.assertGreaterEqual(p1,p0-.006)
        self.assertGreater(r1,.80);self.assertGreater(r1-r0,.45)
        extra=new[1]&~old[1]
        self.assertTrue(np.array_equal(new[0][old[1]],old[0][old[1]]))
        self.assertTrue(np.all(new[2][extra]>=.165))
        self.assertTrue(np.all(new[3][extra]<=.30))
        print(f'±0.16 px, N={self.interior.sum()}: precision {100*p0:.2f}% -> {100*p1:.2f}%, recall {100*r0:.2f}% -> {100*r1:.2f}%')

    def test_unrelated_occluded_and_periodic_patches_do_not_gain_disparity(self):
        wrong=self.other()
        # Separate independent scene with no corresponding true patch.
        wrong[75:165,85:175]=self.rng.integers(20,235,(90,90),'u1')
        ground=(self.y>89)&(self.y<152)&(self.x>99)&(self.x<162)
        old,new=self.verify(self.left,wrong)
        self.assertLessEqual(np.count_nonzero((new[1]&~old[1])&ground),2)
        # A repeated window pattern produces an indistinguishable peak at a
        # wrong integer cycle. New normalization must not rescue that alias.
        repeat=np.uint8(135.+55.*np.sin(self.x*(2*np.pi/7.))+13.*np.sin(self.y*.83))
        pattern=self.other(repeat)
        alias=np.full_like(self.seed,10.22)
        old,new=self.verify(repeat,pattern,alias)
        self.assertLess(np.count_nonzero((new[1]&~old[1])&self.interior),.002*self.interior.sum())
        no_detail=np.full(self.left.shape,140,'u1')
        self.assertFalse(self.verify(no_detail,no_detail)[-1][1].any())


if __name__=='__main__':unittest.main()
