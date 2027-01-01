from pathlib import Path
import runpy,numpy as np
s=runpy.run_path(str(Path(__file__).with_name('street-facade.py')))
c=s['collinear_between']
# A real horizontal wall split into a small segment with survey rounding.
p=np.array([[0,0],[7,0],[9.5,.008],[15,.008],[15,3],[0,3]],float)
assert c(p,1)
# Recess, projection, or 90-degree corner may not borrow a neighbouring camera registration.
p[2,1]=.5
assert not c(p,1)
p[2]=[7,2.5];p[3]=[13,2.5]
assert not c(p,1)
p[2]=[11,0];p[3]=[18,0]
assert not c(p,1)
print('PASS map-split wall segment; recess, corner and non-short segment not joined')

