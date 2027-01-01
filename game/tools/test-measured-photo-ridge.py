"""Measured geometry may confirm an optical ridge but must not inherit its grade."""
import runpy
from pathlib import Path
import numpy as np
from shapely import Polygon,STRtree
m=runpy.run_path(str(Path(__file__).with_name("building-recovery.py")))
fit=m["measured_ridge"]
poly=Polygon([(1.,1.),(15.,1.),(15.,11.),(1.,11.)])
ridge={"direction":90.,"ridgeFraction":.58,"kind":"gabled","rise":.65}
anchors=np.array([[0,0,30],[16,0,30],[0,12,30],[16,12,30],
                   [6,2,30],[8,10,30],[2,6,30],[14,6,30]])
def model(kind):
    rows=[]
    for x in np.arange(1.8,14.5,1.5):
        for y in np.arange(1.45,10.7,.75):
            a=min((y-1.)/5.8,(11.-y)/4.2)
            z=34.15+(2.1*a if kind=="gable" else 0.)
            rows.append((Polygon([(x-.23,y-.22),(x+.21,y-.22),(x,y+.27)]), np.array([x,y,z]),None))
    return anchors,rows,STRtree([x[0] for x in rows]),[],STRtree([])
got=fit(poly,ridge,model("gable"))
assert got and abs(got["rise"]-2.1)<.025 and abs(got["peakM"]-6.25)<.025,got
assert not fit(poly,ridge,model("flat"))
assert not fit(poly,{**ridge,"direction":0.},model("gable"))
assert not fit(poly,ridge,None)
print("PASS measured slope vs optical prior; wrong axis, flat scan and missing survey rejected",got)
