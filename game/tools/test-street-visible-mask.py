import importlib.util,sys,numpy as np
spec=importlib.util.spec_from_file_location("worker",sys.argv[1]);m=importlib.util.module_from_spec(spec);spec.loader.exec_module(m)
l=np.full((44,64,3),120.)
r=l-21
r[:,24:]=25
visible=np.array([True]*8)
assert m.visible_rgb_mask(l,r,visible).sum()==9
visible[1]=False
assert m.visible_rgb_mask(l,r,visible).sum()==6
r[:]=25
assert not m.visible_rgb_mask(l,r,visible).any()
print("PASS 9 verified cells, 6 with mapped occluder, 0 on unrelated surface")

