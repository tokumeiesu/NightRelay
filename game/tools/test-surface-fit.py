import runpy,numpy as np
from pathlib import Path
fit=runpy.run_path(str(Path(__file__).with_name('surface-fit.py')))['fit']
cloud=np.full((512,512,6),np.nan)
row=dict(ring=[[.1,.1],[.4,.1],[.4,.3],[.1,.3]],height=9)
y,x=np.mgrid[:512,:512]
cloud[:,:,0]=18+2*(1-abs((y+.5)/512-.2)*10)
a=fit(row,None,cloud,50)
assert a['method']=='lidar-fit' and a['kind']=='gabled' and abs(a['rise']-2)<.02,a
cloud[:,:,0]=20
assert 'kind' not in fit(row,None,cloud,50)
cloud[:]=np.nan
img=np.full((512,512,3),90)
img[(x>=51)&(x<=204)&(y>102)&(y<=153)]=165
assert fit(row,img,cloud,50)['method']=='aerial-ridge-estimate'
assert 'kind' not in fit(row,None,cloud,50)
print('PASS known lidar slope, flat rejection, aerial contrast and missing data')
