import runpy
from pathlib import Path
import numpy as np
g=runpy.run_path(str(Path(__file__).with_name('gsi-ground-calibrate.py')))
X=np.array([[x,y,40.] for x in range(-45,60,14) for y in range(-52,70,15)])
def cam(center):
    r=np.diag([1.,-1.,-1.]);k=np.array([[3100.,0,640],[0,3100.,640],[0,0,1.]])
    t=-r@np.array(center); t2=(X@r.T+t)@k.T
    return dict(K=k,rot=r,trans=t),t2[:,:2]/t2[:,2,None]
a,i=cam([-120,0,780]);b,j=cam([120,0,780])
tri,px=g['triangulate'](a,b,i,j)
metrics=lambda x,q=px:g['errors'](x,X,q,np.floor(X[:,:2]/25))
assert g['passed'](metrics(tri)) and np.max(abs(tri-X))<1.e-7
assert not g['passed'](metrics(tri+[0,0,-3]))
assert not g['passed'](metrics(tri+[3,0,0]))
assert not g['passed'](metrics(tri,np.ones(len(tri))*.8))
assert not g['passed'](g['errors'](X[:9],X[:9],np.zeros(9),np.floor(X[:9,:2]/25)))
assert g['errors'](np.repeat(X[:1],20,axis=0),np.repeat(X[:1],20,axis=0),np.zeros(20),np.zeros((20,2)))['points']==1
print('PASS: actual triangulation, spatially independent ground receipt, low-altitude bias/planimetric displacement, outliers, duplicate controls')
