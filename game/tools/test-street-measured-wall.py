from pathlib import Path
import runpy
import numpy as np
s=runpy.run_path(str(Path(__file__).with_name("street-facade.py")))
score=s['joined_boundary_score'];measure=s['measured_landmark_mask']
base=([13.,9.,8.,0.],[11.,0.,10.,0.])
assert score([16.,12.,9.,0.],[15.,0.,13.,0.],{0},base)>score(*base,{0},base)
assert score([18.,15.,0.,0.],[5.,17.,14.,0.],{0},base) is None
mask=np.zeros((3,8),bool);mask[0,0]=True;mask[0,1]=True
a=np.full((44,64,3),100.,float);a[:,5:]=142.;b=a.copy()
b[0:8,16:20]=220  # hidden/other material in one of two photos
vis=np.ones(8,bool);vis[3]=False
fine,refs,n=measure(a,b,mask,vis,4,.35,2.9,5)
assert refs and n>0
assert not fine[0,4] and not fine[:,6:8].any()
assert all(abs(l+r-4)<1e-8 and abs(lo+hi-5)<1e-8 for l,r,lo,hi,*_ in refs)
u,refs,n=measure(np.full_like(a,100),np.full_like(a,100),mask,vis,4,.35,2.9,5)
assert not refs and n==0 and u.sum()==8
print("PASS pose support on both views, landmark distances, no extension on hidden, mismatched or landmark-free cells")

