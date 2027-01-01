"""Independent subpixel boundary fixture: prevent RGB from crossing face IDs."""
import unittest
import numpy as np
from rpc_faces import View,PIX,pack_pixels,texture_inputs
from rpc_texture import combine

NATIVE=192
NGRID=72
FACE=5
HEIGHT=16.
WALL=np.array([171,73,58],dtype='u1')
LEAF=np.array([42,205,51],dtype='u1')
Y,X=np.indices((PIX,PIX))
INSIDE=np.ones((PIX,PIX),bool)


def fixture(neighbor=0):
    """Geometry proxy at 3/8 native resolution and fine RGB as separate inputs."""
    frames=[]
    for number in range(2):
        view=View.__new__(View)
        view.scale=NGRID/NATIVE
        view.ids=np.full((NGRID,NGRID),FACE,dtype=np.int32)
        view.z=np.full((NGRID,NGRID),HEIGHT,dtype='f4')
        view.rgb=np.broadcast_to(WALL,(NATIVE,NATIVE,3)).copy()
        view.mask=np.ones((NATIVE,NATIVE),bool)
        if number==0:
            # RGB at the neighbouring material's true edge. The projected
            # sample *center* remains on the modeled surface for part of it.
            view.rgb[:,46:]=LEAF
            if neighbor:
                view.ids[:,18:]=neighbor
            else:
                view.z[:,18:]=HEIGHT+4 # depth guard independently needed
        else:
            # The other view can safely see the silhouette but not the left half.
            view.mask[:,:24]=False
        frames.append(view)
    xyz=np.dstack((X,Y,np.full(X.shape,HEIGHT)))
    px=np.dstack((9.0+X*(36.8/59.),7.+Y*(95./59.)))
    face=np.full(X.shape,FACE,dtype=np.int32)
    pulls=[]
    for i,cam in enumerate(frames):
        rgb,ok=cam.observe(xyz,face,px,2.4)
        pulls.append((rgb,ok,px,.85,i,1.0 if i==0 else .78,True))
    return frames,xyz,face,pulls


class BoundaryTests(unittest.TestCase):
    def test_native_filter_guard_rejects_other_face_and_uses_clear_second_view(self):
        for neighbor in (11,-1,0):
            cams,xyz,face,pulls=fixture(neighbor)
            earlier=combine(pulls,INSIDE)
            safer=combine(texture_inputs(cams,xyz,face,pulls),INSIDE)
            self.assertEqual(earlier[4],1);self.assertEqual(safer[4],1)
            self.assertTrue(safer[1].all())
            strip=X>=58
            old=np.mean(abs(earlier[0][strip]-WALL))
            new=np.mean(abs(safer[0][strip]-WALL))
            self.assertGreater(old,12.);self.assertLess(new,1.e-10)
            self.assertTrue((safer[2][X==59]==2).all())
            np.testing.assert_array_equal(earlier[0][X<35],safer[0][X<35])
            print(f'Boundary {neighbor}: RGB MAE {old:.2f} -> {new:.2f}')

    def test_no_alternate_view_preserves_fallback_and_does_not_claim_observation(self):
        cams,xyz,face,pulls=fixture(-1)
        res=combine(texture_inputs(cams,xyz,face,pulls[:1]),INSIDE)
        self.assertGreater(res[1].sum(),.90*INSIDE.size)
        self.assertFalse(res[1][:,-1].any())
        self.assertFalse(res[2][:,-1].any())
        rgb,_=pack_pixels(res[0],res[1],(130,120,99))
        np.testing.assert_array_equal(rgb[2:-2,-3,:3],np.broadcast_to([130,120,99],(PIX,3)))
        np.testing.assert_array_equal(rgb[2:-2,PIX//2,:3],np.broadcast_to(WALL,(PIX,3)))

    def test_native_full_scale_does_not_share_taps_with_adjacent_plane(self):
        c=View.__new__(View)
        c.scale=1.;c.z=np.full((100,100),HEIGHT,dtype='f4')
        c.ids=np.full((100,100),FACE,dtype=np.int32);c.ids[:,52:]=FACE+1
        c.rgb=np.broadcast_to(WALL,(100,100,3));c.mask=np.ones((100,100),bool)
        c.rgb=c.rgb.copy()
        c.rgb[:,51:]=LEAF
        xy=np.array([[[47.2,44.25],[50.8,44.25],[50.8,44.25],[50.1,44.25]]])
        xyz=np.full((1,4,3),HEIGHT)
        face=np.array([[FACE,FACE,FACE+1,FACE]])
        color,ok=c.observe(xyz,face,xy,2.4)
        np.testing.assert_array_equal(ok,[[True,True,False,True]])
        val,observed,*_=c.texture_pulls(xyz,face,(color,ok,xy,.85,0,1.,True))
        np.testing.assert_array_equal(observed,[[True,False,False,True]])
        np.testing.assert_array_equal(ok,[[True,True,False,True]])
        np.testing.assert_allclose(val[0,3],WALL,atol=1.e-12)


if __name__=='__main__':
    unittest.main()

