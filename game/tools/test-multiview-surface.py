import unittest
import numpy as np
from multiview_surface import fuse_surface_batches

O=np.array([[-3.,-7.,7.],[4.,-8.,9.],[10.,-5.,8.],[-9.,-4.,10.]])
def batch(x,n,a,b,u=.065,centres=O):
    x=np.atleast_2d(x).astype(float); normal=np.tile(n,(len(x),1)) if np.asarray(n).ndim==1 else n
    o=centres[[a,b]]
    rays=x[:,None,:]-o[None,:,:];rays/=np.linalg.norm(rays,axis=2)[:,:,None]
    return dict(xyz=x,normal=normal,cameras=(a,b),centres=o,rays=rays,uncertainty=u)

class MultiViewSurface(unittest.TestCase):
    def test_actual_house_height_and_wall_rmse(self):
        x,z=np.meshgrid(np.arange(0,5,.28),np.arange(.4,6,.28));n=x.size
        wall=np.column_stack([x.ravel(),np.zeros(n),z.ravel()])
        rx,ry=np.meshgrid(np.arange(0,6,.28),np.arange(.5,5,.28));m=rx.size
        roof=np.column_stack([rx.ravel(),ry.ravel(),np.full(m,6.)])
        goal=np.r_[wall,roof]
        normals=np.r_[np.tile([0,-1,0],(n,1)),np.tile([0,0,1],(m,1))]
        rng=np.random.default_rng(87)
        b0=goal+normals*rng.normal(.02,.044,(n+m,1))
        b1=goal+normals*rng.normal(-.027,.033,(n+m,1))
        b2=goal+normals*rng.normal(.007,.027,(n+m,1))
        # Roof corner and main wall are missing from one view; other views fill
        # confirmation where independently visible but do not invent points.
        eligible=np.ones(n+m,bool);eligible[(wall[:,0]>3.2).nonzero()[0]]=False
        src=[batch(b0,normals,0,1),batch(b1[eligible],normals[eligible],1,2),batch(b2,normals,0,3)]
        result=fuse_surface_batches(src)
        ia=result['base_refs'][:,0]==0
        rr=result['xyz'][ia]
        self.assertEqual(sum(ia),len(goal))
        self.assertGreater(np.count_nonzero(result['confirmed'][ia]),.95*len(goal))
        self.assertGreater(np.count_nonzero(result['camera_counts'][ia]==4),.60*len(goal))
        w0=float(np.sqrt(np.mean((b0[:n,1]-goal[:n,1])**2)))
        w1=float(np.sqrt(np.mean((rr[:n,1]-goal[:n,1])**2)))
        h0=float(np.sqrt(np.mean((b0[n:,2]-6.)**2)))
        h1=float(np.sqrt(np.mean((rr[n:,2]-6.)**2)))
        self.assertLess(w1,w0*.8);self.assertLess(h1,h0*.8)
        np.testing.assert_allclose(rr[:n,[0,2]],b0[:n,[0,2]],atol=1e-10)
        np.testing.assert_allclose(rr[n:,:2],b0[n:,:2],atol=1e-10)
        print(f'House fixture ground truth wall RMSE {w0:.4f} -> {w1:.4f} m, roof height {h0:.4f} -> {h1:.4f} m, positive 3+ view {sum(result["confirmed"][ia])}/{len(goal)}')

    def test_two_only_and_invalid_third_ray_are_not_upgraded(self):
        a=batch([[0,0,3],[.5,0,3]],[0,-1,0],0,1)
        b=batch([[.02,0,3],[.52,0,3]],[0,-1,0],1,2)
        b['valid']=np.array([[True,False],[True,True]])
        b['rays'][1,1]=[1,0,0]
        result=fuse_surface_batches([a,b])
        self.assertEqual(result['camera_counts'].tolist(),[2,2])
        self.assertFalse(result['confirmed'].any())
        np.testing.assert_array_equal(result['xyz'],a['xyz'])

    def test_opposite_walls_are_never_merged(self):
        centres=np.r_[O,[[0,7,6],[6,8,8]]]
        front=batch([[0,0,3]], [0,-1,0],0,1,centres=centres)
        back=batch([[.01,.05,3]],[0,1,0],4,5,centres=centres)
        result=fuse_surface_batches([front,back])
        self.assertEqual(result['xyz'].shape,(2,3))
        self.assertEqual(result['camera_counts'].tolist(),[2,2])
        self.assertEqual(result['normal_shift_m'].tolist(),[0,0])

    def test_duplicate_view_and_nearly_identical_rays_are_not_independent(self):
        a=batch([[0,0,3]],[0,-1,0],0,1)
        centres=np.r_[O,[[4.20,-8.03,9.01],[4.02,-8.001,9.002]]]
        b=batch([[0,.002,3]],[0,-1,0],0,5,centres=centres)
        c=batch([[0,.011,3]],[0,-1,0],0,4,centres=centres)
        r=fuse_surface_batches([a,b]);self.assertFalse(r['confirmed'].any())
        r=fuse_surface_batches([a,c]);self.assertFalse(r['confirmed'].any())
        centres[-2]=O[1]+np.array([.06,-.08,.29])
        b=batch([[0,.01,3]],[0,-1,0],0,1,centres=centres)
        b['centres'][1]+=np.array([.09,0,0])
        with self.assertRaises(ValueError):fuse_surface_batches([a,b])

    def test_far_surface_and_small_overlap_change_do_not_upgrade(self):
        a=batch([[0,0,3]],[0,-1,0],0,1)
        b=batch([[0,.34,3]],[0,-1,0],1,2)
        self.assertFalse(fuse_surface_batches([a,b])['confirmed'].any())
        b=batch([[0,.04,3]],[1,-1,0],1,2)
        self.assertFalse(fuse_surface_batches([a,b])['confirmed'].any())
        with self.assertRaises(ValueError):fuse_surface_batches([a,b],max_points=1)

if __name__=='__main__':
    unittest.main()
