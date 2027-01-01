from pathlib import Path
import runpy,numpy as np
s=runpy.run_path(str(Path(__file__).with_name('street-facade.py')))
approx=s['plausible_wall_appearance'];bitmap=s['near_visible_mask']
y,x=np.indices((18,16));a=np.repeat((110+19*np.sin(x/2)+8*np.cos(y/2))[:,:,None],3,axis=2)
b=np.roll(a,1,axis=1)+30
assert approx(a,b)
foreign=np.tile(np.array([35.,130.,35.]),(18,16,1))
assert not approx(a,foreign)
occluded=a.copy();occluded[:8,:]=20.
assert not approx(a,occluded)
reverse=245-a
assert not approx(a,reverse)
r0=np.full((44,64,3),114.);r1=r0+30.
base=np.zeros((3,8),bool);base[1,1]=True
rays=np.ones(8,bool);rays[2]=False
fresh=bitmap(r0,r1,base,rays)
assert fresh.any() and not fresh[:,4:6].any() and not fresh[:,6:].any()
assert not bitmap(r0,r1,np.zeros_like(base),rays).any()
print('PASS atmosphere tolerates exposure and slight offset, rejects discordant surface, occluder, blocked and unanchored cells')

