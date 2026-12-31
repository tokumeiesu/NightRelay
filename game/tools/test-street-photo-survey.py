import runpy, numpy as np, json
from pathlib import Path
scope=runpy.run_path(str(Path(__file__).with_name("street-facade.py")))
f=scope['folded_faces'];g=f.__globals__
g['read_photo']=lambda p:p['im'];g['load_ground']=lambda r:lambda uv:0.
w,h=3072,1536
yaw=(np.arange(w)+.5)/w*2*np.pi-np.pi;elev=np.pi/2-(np.arange(h)+.5)/h*np.pi
dx=np.sin(yaw)[None,:]*np.cos(elev)[:,None]
dy=-np.cos(yaw)[None,:]*np.cos(elev)[:,None]
def view(ident,x,y,hide_base=False,block=False):
    t=-y/np.where(abs(dy)>1.e-9,dy,1.e-9);u=x+t*dx;z=t*np.sin(elev)[:,None]+2.2
    on=(t>0)&(u>=.12)&(u<=8.1)&(z<=4.40)&((z>=.16) | hide_base)
    src=np.where(on,160.,40.)
    if block:src=np.where((u>2)&(u<5),10,src)
    return dict(id=ident,producer='fixture',date='2026-01-01',uv=[x/100,y/100],eyeHeight=2.2,az=0.,pitch=0.,roll=0.,im=np.repeat(src[:,:,None],3,axis=2).astype('f4'))
b={'ring':[[0.,0.],[.08,0.],[.08,.03],[0.,.03]],'height':4.6}
def run(frames):
    out=[];a=f(dict(span=100.,buildings=[b],frames=frames),out);return a
cam1=view('a',.9,-6)
cam2=view('b',6.1,-14)
result=run([cam1,cam2]);print(result['photoSurvey'])
target=next(q for q in result['photoSurvey'] if 'areaM2' in q)
expected=(8.1-.12)*(4.4-.16)
assert abs(target['areaM2']-expected)<1.2
assert abs(target['widthM']-7.98)<.18 and abs(target['heightM']-4.24)<.18
assert run([cam1])['photoSurveyClosedFaces']==0
unseen=run([view('c',.9,-6,True),view('d',6.1,-14,True)])
assert not unseen['photoSurveyClosedFaces']
print('PASS calibrated closed wall, area metres squared from four image edges, one view and unseen base not closed')




pts=np.array([[.12,0,.16],[8.1,0,.16],[8.1,0,4.4],[.12,0,4.4]])
trial=scope['closed_wall_sample_grid'](pts,[0.,1.],[0.,4.6],4.6)
assert np.allclose(trial,pts[[0,1,3,2]].reshape(2,2,3))
print('PASS original-photo sample coordinates bounded to measured corners')
