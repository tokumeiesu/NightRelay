import importlib.util
from pathlib import Path
s=importlib.util.spec_from_file_location('patch',Path(__file__).with_name('mesh-patch.py'));m=importlib.util.module_from_spec(s);s.loader.exec_module(m)
# Four tiny surveyed planes with a missing center, independent datum and road mask.
v=[];i=[]
for x,y in [(-.5,0),(0,-.5),(.5,0),(0,.5)]:
 k=len(v);v.extend([[x-.15,y-.15,10],[x+.15,y-.15,10],[x,y+.15,10]]);i.append([k,k+1,k+2])
d={'vertices':v,'triangles':i,'queries':[{'x':0,'y':0,'spacing':.5,'reference':10,'road':True,'protected':False}]}
r=m.repair(d,'cpu');assert r['backend']=='cpu' and len(r['patches'])==1 and r['patches'][0]['vertices'][0]==[0,0,10]
d['queries'][0]['protected']=True;assert not m.repair(d,'cpu')['patches'];d['queries'][0]['protected']=False
# A second level in a neighbor must reject the proposed repair.
v.extend([[-.65,-.15,11],[-.35,-.15,11],[-.5,.15,11]]);i.append([12,13,14]);assert not m.repair(d,'cpu')['patches']
print('PASS actual triangle sampling, collision-only hole patch, protected and multilevel rejection')
