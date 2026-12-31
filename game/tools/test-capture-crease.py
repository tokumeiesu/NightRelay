import numpy as np
from capture_crease import sharpen_roof_creases
def surfaces():
    a=np.array([(x,y,7-abs(x)*.53+.037*(x==0)) for x in range(-2,3) for y in range(5)],float)
    faces=[]; labels=[]
    for i in range(4):
        for j in range(4):
            k=i*5+j; faces.extend([[k,k+5,k+1],[k+5,k+6,k+1]]);labels.extend([i//2,i//2])
    return a,np.array(faces),np.array(labels)
v,t,groups=surfaces(); ground=np.array([[-4,-4,1],[-4,8,1],[4,-4,1],[4,8,1]],float)
r,s=sharpen_roof_creases(v,t,ground)
assert s['planes']==2 and s['edges']>=3 and s['vertices']>=2,(r,s)
assert max(abs(r[[11,12,13],2]-7))<.022,(r,s)
assert np.array_equal(r[:10],v[:10])
for k,j,anchors,views,lab,admit in [
  (v,t,ground,1,None,None),(v,t,ground,2,groups,None),(v,t,ground,2,None,lambda i,p:False),
  (v,t,ground+np.array([0,0,5.7]),2,None,None),(v,t,np.array([[-4,-4,1],[-4,8,4],[4,-4,1],[4,8,4]]),2,None,None)
]:
    a,b=sharpen_roof_creases(k,j,anchors,views,lab,admit)
    assert np.array_equal(a,k) and b['vertices']==0,b
gap=v.copy();gap[15:,2]-=1.4
a,b=sharpen_roof_creases(gap,t[groups==0],ground)
assert np.array_equal(a,gap) and not b['vertices'],b
# Join an explicitly observed vertical wall to a crease vertex. Because a
# nonroof incident face exists, that shared corner must remain unchanged.
v2=np.vstack((v,[0,2,4.9],[0,3,4.9])); t2=np.vstack((t,[12,13,25],[13,26,25]))
a,b=sharpen_roof_creases(v2,t2,ground)
assert np.array_equal(a[[12,13,25,26]],v2[[12,13,25,26]]),b
# Two disconnected roofs/parts with coincident edge points never create topology.
i=t[groups==1];dup=np.vstack((v,v));disconnected=np.vstack((t[groups==0],i+len(v)))
a,b=sharpen_roof_creases(dup,disconnected,ground)
assert np.array_equal(a,dup) and b['vertices']==0,b
# Recognize an actual eave with two adjacent measured wall strips.
ve=np.vstack((v, [[-2,y,3.2] for y in range(5)]))
te=np.vstack((t, [[j,j+1,j+25] for j in range(4)], [[j+1,j+26,j+25] for j in range(4)]))
ae,be=sharpen_roof_creases(ve,te,ground)
assert be['eaves']==4 and np.array_equal(ae[:5],ve[:5]),be
assert s['eaves']==0
print('PASS crease and eave fixtures',s,be['eaves'])
