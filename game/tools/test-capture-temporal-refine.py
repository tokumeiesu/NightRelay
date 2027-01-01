"""Independent synthetic calibrated witnesses; never treat dates as changes."""
from copy import deepcopy
import hashlib
import importlib.util
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
import numpy as np

_src=Path(__file__).with_name('capture-temporal-refine.py')
_s=importlib.util.spec_from_file_location('cross_epoch_worker',_src)
w=importlib.util.module_from_spec(_s);_s.loader.exec_module(w)
patch={'z':17,'x':68244,'y':46134}
dates=['2026-07-08','2024-08-05','2019-02-03','2026-07-08','2022-06-13','2020-05-03']
pose=np.array([[0.,0.,10.],[1.4,.2,10.],[-1.7,.35,10.],[.05,.05,10.],[1.8,-1.,10.],[-1.35,-1.3,10.]])
base=np.array([4.3e6,5e5,4.5e6]); axes=np.eye(3)
rotation=np.diag([1.,-1.,-1.]); k=np.array([[84.,0.,64.],[0.,84.,64.],[0.,0.,1.]])
sign=lambda i:hashlib.sha256(('original-camera-'+str(i)).encode()).hexdigest()


def witness(folder,index,pair,*,height=0.,mask=None,old_appearance=0,declared_hashes=None,pose_override=None,projection=k):
    side=5
    y,x=np.meshgrid(np.linspace(-1.6,1.6,side),np.linspace(-1.6,1.6,side),indexing='ij')
    xy=np.column_stack((x.ravel(),y.ravel(),np.full(side*side,height))).astype('f4')
    q=[(r*side+c,r*side+c+1,(r+1)*side+c) for r in range(side-1) for c in range(side-1)]
    q+= [(b,b+side,c) for a,b,c in q]
    centres=pose[list(pair)].copy() if pose_override is None else pose_override
    normal=np.tile([0.,0.,1.],(len(xy),1))
    d=np.full((128,128),10.-height,dtype='f4')
    if mask:d[mask]=0.
    sig=np.full_like(d,.14,dtype='f2')
    dateset=[dates[i] for i in pair]
    hset=declared_hashes or list(map(sign,pair))
    with (folder/f'pair-{index}.npz').open('wb') as f:
        np.savez_compressed(f,xyz=xy,normal=normal,centres=centres,uncertainty=np.full(len(xy),.14),indices=np.arange(len(xy)),
                            frameBase=base,frameAxes=axes,cameraRect=base+centres[0],rayRect=rotation,projection=projection,
                            depth=d,denseSigma=sig,temporalDates=np.array(dateset,dtype='S10'),temporalHashes=np.array(hset,dtype='S64'),
                            temporalPatch=np.array([p for p in patch.values()],dtype='i4'),temporalFaces=np.array(q,dtype='i4'),
                            unrelatedColorMetadata=np.array(old_appearance))
    return dict(index=index,pair=list(pair),dates=dateset,hashes=hset)


def doc(a,b):
    return {'latest':dates[0],'patch':patch.copy(),'rows':[a,b]}


class TestTemporalFaces(unittest.TestCase):
    def setUp(self):self.temp=TemporaryDirectory();self.root=Path(self.temp.name)
    def tearDown(self):self.temp.cleanup()

    def test_all_faces_cross_epoch_despite_different_appearance(self):
        a=witness(self.root,0,[0,1],old_appearance=40);b=witness(self.root,1,[0,2],old_appearance=214)
        o=w.run(doc(a,b),self.root)
        self.assertEqual(o['method'],w.METHOD)
        self.assertEqual({d['index'] for d in o['outputs']},{0,1})
        for d in o['outputs']:
            self.assertEqual(d['stableFaces'],list(range(32)))
            self.assertEqual(d['stableVertices'],list(range(25)))
            self.assertEqual(d['views'],3)
            self.assertEqual(d['cameras'],[0,1,2])
            self.assertNotIn('corrections',d)

    def test_global_camera_labels_in_bounded_witness_batch(self):
        a=witness(self.root,92,[0,1]);b=witness(self.root,95,[0,2])
        a['pair']=[44,46];b['pair']=[44,47]
        r=w.run(doc(a,b),self.root)['outputs']
        self.assertEqual({v['index'] for v in r},{92,95})
        self.assertTrue(all(v['cameras']==[44,46,47] for v in r))
        b['pair'][1]=48
        with self.assertRaises(ValueError):w.run(doc(a,b),self.root)
        b['pair'][1]=47;b['index']=96
        with self.assertRaises(ValueError):w.run(doc(a,b),self.root)

    def test_moved_geometry_rejected_but_not_different_date(self):
        a=witness(self.root,0,[0,1]);b=witness(self.root,1,[0,2],height=.85)
        self.assertEqual(w.run(doc(a,b),self.root)['outputs'],[])
        b=witness(self.root,1,[0,2],height=.05,old_appearance=244)
        self.assertGreater(len(w.run(doc(a,b),self.root)['outputs']),0)

    def test_missing_centres_and_occluded_interior_cannot_bridge(self):
        a=witness(self.root,0,[0,1])
        b=witness(self.root,1,[0,2],mask=(slice(61,67),slice(61,67)))
        o=w.run(doc(a,b),self.root)['outputs']
        self.assertTrue(o)
        for q in o:
            self.assertLess(len(q['stableFaces']),32)
            self.assertGreater(len(q['stableFaces']),5)
            self.assertNotIn(12,q['stableVertices'])

    def _complementary(self,conflict=False,gap=False):
        # 0.8 m triangle on a plane viewed at ~16.8 px/m. View B ends before
        # the far corner; C starts after the two near corners. The intermediate
        # overlaps are real calibrated depth from independent older cameras.
        optics=k.copy();optics[0,0]=optics[1,1]=168.
        a=witness(self.root,0,[0,1],projection=optics)
        b=witness(self.root,1,[0,2],projection=optics,mask=(slice(None),slice(75,None)))
        c=witness(self.root,2,[0,4],projection=optics,mask=(slice(None),slice(0,72 if gap else 66)))
        parts=[a,b,c]
        if conflict:
            parts.append(witness(self.root,3,[0,5],height=.85,projection=optics))
        def primary(rows):
            packet={'latest':dates[0],'patch':patch.copy(),'rows':rows}
            return next((q for q in w.run(packet,self.root)['outputs'] if q['index']==0),None)
        return parts,primary

    def test_complementary_depth_with_connected_measured_overlap(self):
        rows,results=self._complementary()
        face=2
        for alt in rows[1:]:
            one=results([rows[0],alt])
            self.assertTrue(one is None or face not in one['stableFaces'])
        both=results(rows)
        self.assertIsNotNone(both)
        self.assertIn(face,both['stableFaces'])
        self.assertTrue(set([0,1,2,4]).issubset(both['cameras']))
        self.assertNotIn('corrections',both)

    def test_complementary_never_bridges_a_gap_or_conflicting_depth(self):
        for opts in ({'gap':True},{'conflict':True}):
            with self.subTest(**opts):
                rows,results=self._complementary(**opts)
                packet=results(rows)
                self.assertTrue(packet is None or 2 not in packet['stableFaces'])

    def test_isolated_or_metric_duplicate_overlap_cannot_connect(self):
        probes=w._SEEN@np.array([[0,0,0],[.8,0,0],[0,.8,0]])
        bits=lambda ids:sum(1<<j for j in ids)
        # Joint set covers all seven, but only shares probe 3.
        a=(0,bits([0,1,3,4]));b=(1,bits([2,3,5,6]))
        self.assertEqual(w._cover(probes,[a,b]),[])
        c=(1,bits([2,3,4,5,6]))
        self.assertEqual(w._cover(probes,[a,c]),[0,1])
        clustered=probes.copy();clustered[4]=clustered[3]+.001
        self.assertEqual(w._cover(clustered,[a,c]),[])

    def test_pose_relabel_cannot_become_a_third_exposure(self):
        a=witness(self.root,0,[0,1])
        b=witness(self.root,1,[3,1]) # 3 is distinct bytes, but almost the same position as 0
        self.assertEqual(w.run(doc(a,b),self.root)['outputs'],[])
        b=witness(self.root,1,[0,2],declared_hashes=[sign(0),sign(1)])
        with self.assertRaisesRegex(ValueError,'re-labelled'):w.run(doc(a,b),self.root)

    def test_binds_hashes_dates_and_geographic_patch(self):
        a=witness(self.root,0,[0,1]);b=witness(self.root,1,[0,2])
        for field,change in [('dates',['2026-07-08','2018-02-03']),('hashes',[sign(0),sign(3)])]:
            with self.subTest(field=field):
                bad=deepcopy(b);bad[field]=change
                with self.assertRaisesRegex(ValueError,'identity changed'):w.run(doc(a,bad),self.root)
        bad=doc(a,b);bad['patch']['x']+=1
        with self.assertRaisesRegex(ValueError,'patch mismatch'):w.run(bad,self.root)

    def test_older_only_witness_can_support_but_cannot_replace_current(self):
        a=witness(self.root,0,[0,1]);b=witness(self.root,1,[1,2])
        q=w.run(doc(a,b),self.root)['outputs']
        self.assertEqual([v['index'] for v in q],[0])
        self.assertEqual(q[0]['stableFaces'],list(range(32)))

if __name__=='__main__':unittest.main()
