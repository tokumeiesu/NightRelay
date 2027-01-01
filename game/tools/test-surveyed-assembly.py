import importlib.util
from pathlib import Path
import numpy as np
from shapely.geometry import Polygon
p=Path(__file__).with_name('building-recovery.py')
spec=importlib.util.spec_from_file_location('nr_recovery',p)
m=importlib.util.module_from_spec(spec)
spec.loader.exec_module(m)
def build(corner=False, broken=False):
    span=300
    ring=Polygon([(140,140),(150,140),(150,150),(140,150)])
    anchors=[[x/span,y/span,33] for x,y in ((120,120),(140,120),(160,120),(120,145),(160,145),(120,170),(140,170),(160,170))]
    def roof(x,y):
        level=39+.20*(x-140)+(1.7 if broken and y>145 else 0)
        return [x/span,y/span,level,44,81,92]
    faces=[]
    for x in np.linspace(140.4,142.5 if corner else 148.8,7):
        for y in np.linspace(140.4,142.5 if corner else 148.8,7):
            faces.append([1,[roof(x,y),roof(x+.85,y),roof(x,y+.85)]])
    for x in (141,142,143,144,145):
        faces.append([2,[[x/span,140/span,35,210,46,28],[(x+.7)/span,140/span,35,210,46,28],[x/span,140/span,36.1,210,46,28]]])
    return m.fitted_building_surface(ring,m.measured({'anchors':anchors,'faces':faces},span),span,7)
good,tones=build(); assert good and np.allclose(good['heights'],[6,8,8,6],atol=.03),good
assert tones[0] is not None and all(c is None for c in tones[1:]), tones
assert build(corner=True)[0] is None,'a fragment must not extend to the complete roof'
assert build(broken=True)[0] is None,'divergent heights must not become a fabricated plane'
print('PASS survey-derived slope, independent per-facade RGB, sparse roof and contradictory plane rejection')
