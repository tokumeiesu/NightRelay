from pathlib import Path
import runpy
import numpy as np
m=runpy.run_path(str(Path(__file__).with_name('street-facade.py')))
render=m['chart_face_tiles']
rgb=np.zeros((44,64,3),dtype='u1')
b=[{'height':6,'ring':[[0,0],[.2,0],[.2,.2],[0,.2]]}]
def item(u,v,kind,color,valid=True,**meta):
    src=rgb.copy();src[:]=color
    return dict(row=0,edge=0,frames=['a','b'],interval=[u,v,.35,2.9],rgb=src.tobytes().hex(),_sourceClass=kind,**({'_shapeMask':[[True]]} if valid else {}),**meta)
boundary=item(.06,.41,1,[43,88,41])
seed=item(.30,.64,2,[144,67,85])
extra=item(.30,.94,3,[31,55,145],_outside=(.30,.64))
out,report=render([extra,seed,boundary],b,50)
assert len(out)==1 and set(out[0]['mask'])=={'0','1'}
assert all(report[k]>0 for k in ('boundaryM2','landmarkM2','reacquiredM2','overlapExcludedM2'))
assert np.isclose(sum(report[k] for k in ('boundaryM2','landmarkM2','reacquiredM2')),report['directM2'])
im=np.frombuffer(bytes.fromhex(out[0]['rgb']),dtype='u1').reshape(44,64,3)
for u,color in ((.35,[43,88,41]),(.55,[144,67,85]),(.85,[31,55,145]),(.98,[0,0,0])):
    x=round((u-.005)/.99*63)
    assert np.all(im[18,x]==color), (u,im[18,x])
assert render([item(.1,.9,2,[100,100,100],valid=False)],b,50)[0]==[]
print('PASS boundary first, restored seed, surrounding pixels, overlap counted once, no unproven receipt')

