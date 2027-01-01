from pathlib import Path
import runpy,numpy as np
scope=runpy.run_path(str(Path(__file__).with_name('street-facade.py')))
func=scope['transfer_registered_faces'];func.__globals__['load_ground']=lambda _:lambda uv:0.
r={'span':100.,'buildings':[{'height':6.,'ring':[[0,0],[.08,0],[.08,.03],[0,.03]]}]}
a=np.full((192,384,3),145,dtype='u1')
views=[dict(id=s,xy=np.array([x,-8.]),eye=np.array([x,-8.,2.]),az=0.,pitch=0.,roll=0.,im=a) for s,x in [('A',.5),('B',5.)]]
s=dict(row=0,edge=0,interval=[.26,.72,.72,2.65],frames=['A','B'])
anchor={**s,'views':views,'score':.92}
raw,audit=func(r,[anchor],[s])
assert len(raw)==2 and abs(audit['visibleSampledM2']-48)<1.e-7
assert raw[0]['interval']==[0.,1.,0.,3.3] and raw[1]['interval']==[0.,1.,3.3,6.]
assert all(q['edge']==0 for q in raw)
charts,m=scope['chart_face_tiles'](raw,r['buildings'],r['span'])
assert len(charts)==2 and all(q['wholeWall'] and q['interval'][:2]==[0.,1.] for q in charts)
assert abs(m['fullWallM2']-48)<1.e-7
r['buildings'].append(dict(height=15.,ring=[[-.3,-.06],[.4,-.06],[.4,-.054],[-.3,-.054]]))
raw,hidden=func(r,[anchor],[s])
assert not raw and hidden['blockedWallIntervals']>0
assert not func(r,[{**anchor,'edge':1}],[s])[0]
print('PASS full wall 48 m2, no colour rematch required, limits clip to one edge, known foreground and wrong wall rejected')

