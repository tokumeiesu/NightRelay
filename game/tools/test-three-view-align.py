import importlib.util, pathlib, numpy as np, cv2
p=pathlib.Path(__file__).parent/'capture-three-view-align.py'
sp=importlib.util.spec_from_file_location('align',p);m=importlib.util.module_from_spec(sp);sp.loader.exec_module(m)
rng=np.random.default_rng(2370)
K=np.array([[980.,0,600.],[0,980.,600.],[0,0,1.]])
C=np.array([[0.,0,0],[16.,-.6,0],[6.,10.,-1.]])
points=np.c_[rng.uniform(-50,55,650),rng.uniform(-46,45,650),rng.uniform(122,172,650)]
world=C+np.array([6378000.,0.,0.])
angles=[np.zeros(3),np.array([.0012,.0009,-.0005]),np.array([-.00115,.0009,.0003])]
rp=[cv2.Rodrigues(a)[0] for a in angles]
def eval_uv():
 ret=[]
 for i in range(3):
  u=(points-C[i])@rp[i]@K.T
  ret.append(u[:,:2]/u[:,2:]+rng.normal(0,.09,(len(points),2)))
 return np.stack(ret,axis=1)
views=[dict(K=K.tolist(),cameraToECEF=np.eye(3).tolist(),centerECEF=c.tolist()) for c in world]
got=m.align(views,eval_uv(),(1200,1200))
assert got is not None, 'bounded known correction should be admitted'
assert got['thirdAfterPx'][0]<got['thirdBeforePx'][0]*.55,got
assert got['thirdAfterPx'][0]<.5,got
assert m.align(views,eval_uv()[:10],(1200,1200)) is None
print('PASS optically projected synthetic correction, spatial holdout and low-support rejection',got['thirdBeforePx'],got['thirdAfterPx'])
