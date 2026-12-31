import runpy, sys
import numpy as np
from pathlib import Path
s=runpy.run_path(str(Path(__file__).with_name("street-facade.py")))
old, new = s["corner_trace"], s["coherent_fold"]
fill=np.tile(np.array([30.,60.,30.]), (18,9,1))
fill[:,4:]=[90.,30.,30.]
assert old(fill)==0 and new(fill)>=7
isolated=fill.copy();isolated[:7]=[30,60,30];isolated[12:]=[30,60,30]
assert new(isolated)==0
striped=fill.copy();striped[::2]=striped[::2,::-1]
assert new(striped)==0
outer=np.tile(np.array([30.,60.,30.]), (18,9,1));outer[:,1:]=[90.,30.,30.]
assert new(outer)==0
print("PASS: continuous isoluminant boundary admitted; short, reversed, and outside boundaries rejected")

