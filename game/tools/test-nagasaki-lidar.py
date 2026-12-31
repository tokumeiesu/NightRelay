"""Observed vertices, open boundaries, false positives, bounded provider reads."""
import io
import unittest
import numpy as np
from nagasaki_lidar import COPCRange,reconstruct,tile_grid

p={'z':17,'x':112807,'y':52863}
ring=np.array([[.42,.42],[.51,.42],[.51,.49],[.42,.49]])
def sample(walls=False):
    span=tile_grid(p)[2]
    rng=np.random.default_rng(71)
    x=rng.uniform(.05,.95,5300);y=rng.uniform(.05,.95,5300)
    xy=np.column_stack([x,y]); z=55.+np.sin(x*2)*.08
    cls=np.full(len(z),2)
    r0,r1=np.meshgrid(np.arange(.422,.507,.002),np.arange(.422,.487,.002))
    roof=np.column_stack([r0.ravel(),r1.ravel()])
    rz=59.+3.*np.sin(12*roof[:,0])**2
    tree=rng.uniform(.65,.77,(300,2))
    pts=[xy,roof,tree]; heights=[z,rz,rng.uniform(57.,63.,len(tree))]
    classes=[cls,np.full(len(rz),1),np.full(len(tree),5)]
    if walls:
        wallxy,h=np.meshgrid(np.arange(.423,.506,.0016),np.arange(55.85,59.3,.28))
        walls=np.column_stack([wallxy.ravel(),np.full(wallxy.size,.42)])
        pts.append(walls);heights.append(h.ravel());classes.append(np.full(len(h.ravel()),1))
    coords=np.concatenate(pts);zs=np.concatenate(heights);cl=np.concatenate(classes)
    color=np.full((len(zs),3),110,'u1');color[len(z):len(z)+len(rz)]=[157,70,60]
    return coords,zs,cl,color,np.full((256,256),22.57),[ring]

class FakeReply(io.BytesIO):
    def __init__(self,url,start,end,status=206):
        super().__init__(b'x'*(end-start+1));self.url=url;self.status=status
        self.headers={'Content-Range':f'bytes {start}-{end}/4096'}
    def geturl(self):return self.url
class Fake:
    def __init__(self,status=206,wrong=False):self.status=status;self.wrong=wrong
    def open(self,req,timeout):
        s,e=map(int,req.headers['Range'][6:].split('-'))
        return FakeReply(req.full_url,s+int(self.wrong),min(4095,e),self.status)
class Tests(unittest.TestCase):
    def test_observed(self):
        r=reconstruct(p,*sample());self.assertGreater(r['roofFaces'],50);self.assertEqual(r['wallFaces'],0)
        self.assertEqual(r['buildings'],1);self.assertGreaterEqual(r['checks'],4)
        self.assertAlmostEqual(r['validatedVerticalDeltaM'],32.48,places=1)
        for face in r['faces']:
            for q in face:self.assertEqual(q[3:],[157,70,60]);self.assertGreater(q[2],59);self.assertLess(q[0],.52)
    def test_wall_by_points_only(self):
        a=reconstruct(p,*sample(True));self.assertGreater(a['wallFaces'],0)
        self.assertGreater(a['roofFaces'],a['wallFaces'])
        for f in a['faces'][-a['wallFaces']:]:
            self.assertTrue(all(abs(x[1]-.42)<.001 for x in f))
    def test_unrelated_ground_rejected(self):
        xy,z,cl,rgb,dem,rings=sample()
        with self.assertRaises(ValueError):reconstruct(p,xy,z,cl,rgb,dem+100,rings)
        with self.assertRaises(ValueError):reconstruct(p,xy,z,cl,rgb,dem,[])
    def test_range(self):
        url='https://gsvrg.ipri.aist.go.jp/3ddb-pds/copc/107944.copc.laz'
        s=COPCRange(url,remaining=70,opener=Fake())
        self.assertEqual(s._get(15,32),b'x'*32);self.assertEqual(s._get(15,32),b'x'*32)
        self.assertEqual(s.total,32);self.assertEqual(s.requests,1)
        with self.assertRaises(OSError):s._get(100,65)
        with self.assertRaises(OSError):COPCRange(url,opener=Fake(200))._get(15,32)
        with self.assertRaises(OSError):COPCRange(url,opener=Fake(wrong=True))._get(15,32)
        with self.assertRaises(ValueError):COPCRange(url+'?url=http')
        with self.assertRaises(OSError):s.read(-1)
if __name__=='__main__':unittest.main()
