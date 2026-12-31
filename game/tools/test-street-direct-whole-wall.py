from pathlib import Path
import numpy as np,runpy
scope=runpy.run_path(str(Path(__file__).with_name('street-facade.py')))
f=scope['folded_faces']; transfer=scope['transfer_registered_faces']
orig=f.__globals__
orig['load_ground']=lambda _:lambda uv:0.
orig['read_photo']=lambda p:p['im']
w,h=2048,1024
yaw=(np.arange(w)+.5)/w*2*np.pi-np.pi;elev=np.pi/2-(np.arange(h)+.5)/h*np.pi
dx=np.sin(yaw)[None,:]*np.cos(elev)[:,None];dy=-np.cos(yaw)[None,:]*np.cos(elev)[:,None]
def frame(i,x,y):
    t=-y/np.where(abs(dy)>1.e-8,dy,1.e-8);q=x+t*dx
    im=np.repeat(np.where((t>0)&(q>=0)&(q<=8),145,45)[:,:,None],3,axis=2).astype('u1')
    return dict(id=i,producer='test',date='2026-01-01',uv=[x/100,y/100],eyeHeight=2.2,az=0.,pitch=0.,roll=0.,im=im)
r=dict(span=100.,buildings=[dict(ring=[[0,0],[.08,0],[.08,.02],[0,.02]],height=4.6)],frames=[frame('a',1,-8),frame('b',6.2,-9)])
strict=[];registered=[]
audit=f(r,strict,registered)
assert registered and all(p['edge']==0 for p in registered)
data,whole=transfer(r,registered,registered,source_class=6)
assert whole['registeredWholeWalls']==1 and abs(whole['modelWallM2']-36.8)<1e-7
assert data[0]['interval']==[0.,1.,0.,3.3]
faces,avg=scope['chart_face_tiles'](strict+data,r['buildings'],100.)
assert avg['directFullWallM2']>0 and avg['fullWallM2']==0 and abs(avg['directM2']-36.8)<1e-7
faces,avg=scope['chart_face_tiles'](strict+data+[{**p,'_sourceClass':5} for p in data],r['buildings'],100.)
assert avg['directFullWallM2']==0 and avg['fullWallM2']>0 and abs(avg['directM2']-36.8)<1e-7 and avg['overlapExcludedM2']>0
assert not f({**r,'frames':r['frames'][:1]},[],[])['wholeRegistrationTrials']
print('PASS unaided direct fit fills 36.8 m2 to true edge; old-route overlap does not count twice; one view cannot unlock full')

