"""Deterministic full/stereo mesh path; no external imagery required."""
from unittest.mock import patch
from time import perf_counter
import numpy as np
import capture_mesh as mesh

h,w=96,120
y,x=np.mgrid[:h,:w]
f=95.
doc={'schema':2,'framing':'image-crop-v1','patch':{'z':17,'x':68244,'y':46134}}
z=np.full((h,w),22.,dtype='f8')
valid=np.zeros((h,w),bool)
labels=np.zeros((h,w),'u1')
image=np.full((h,w,3),40.,dtype='u1')
# Open, continuous known surface should survive the finer pass.
valid[:,:20]=True
# Three detached 3-5px structures occupy empty parts of separate coarse cells.
pieces=[(slice(24,29),slice(24,29)),(slice(44,49),slice(74,79)),(slice(65,68),slice(95,98))]
for n,box in enumerate(pieces,1):
 valid[box]=True;labels[box]=n;z[box]=24.+n;image[box]=[35*n,140,205]
# Two visible strips separated by one invalid pixel, never a continuous slab.
for n,box in [(4,(slice(74,79),slice(34,37))),(5,(slice(74,79),slice(38,41)))]:
 valid[box]=True;labels[box]=n;z[box]=28.;image[box]=[18*n,180,110]
# Sparse pixels alone supply measurements but cannot form a surface.
for j,i in [(55,55),(57,57),(55,57),(57,55),(56,58),(58,56)]:
 valid[j,i]=True;labels[j,i]=6;z[j,i]=25.
xyz=np.dstack(((x-w/2)/f*z,(y-h/2)/f*z,z))
data={'xyz':xyz,'valid':valid,'image':image,'reciprocal':(y*w+x).astype('i4'),'rr':np.eye(3),'r':np.eye(3),'o':np.zeros(3),'stats':{'maxDepthEnvelopeM':.5}}
def ecef(points,p):
 return np.column_stack(((points[:,0]/points[:,2]*f+w/2)/(w-1),(points[:,1]/points[:,2]*f+h/2)/(h-1),points[:,2]))
def run(sample=data,n=mesh.MAX_TRIANGLES):
 witnesses=[]
 start=perf_counter()
 q=mesh.stereo_mesh(doc,sample,ecef,limit=n,save_witness=lambda m,p:witnesses.append(p.copy()))
 return q,witnesses,perf_counter()-start
def supports(q,witness):
 seen=set();per=[]
 for i,j,k in q['triangles']:
  raw=witness[[i,j,k]]
  hits=labels[raw[:,1],raw[:,0]]
  seen.update(int(n) for n in hits if n)
  per.append(tuple(hits.tolist()))
 return seen,per
with patch.object(mesh,'_detail_mesh',lambda *a,**k:None):
 previous,bw,baseline=run()
fresh,fw,now=run()
assert previous and fresh
before,old_faces=supports(previous,bw[0]);after,new_faces=supports(fresh,fw[0])
assert before==set(),before
assert {1,2,3}.issubset(after),after
assert not ({6}&after),after
assert all(len(set(v))==1 for v in new_faces),new_faces
assert len(new_faces)>len(old_faces)
assert fresh['observedRefinementFaces']==len(new_faces)-len(old_faces)
assert fresh['sourcePixels']<=mesh.MAX_VERTICES and len(fresh['triangles'])<=mesh.MAX_TRIANGLES
assert now<1.0,(now,baseline)
# Fine alone is accepted without padding, coarse area, or texture invention.
isolated=dict(data,valid=valid &(labels!=0)&(labels<4))
only,we,ms=run(isolated,n=32)
assert only and len(only['triangles'])<=32
assert only['observedRefinementFaces']==len(only['triangles'])
assert {1,2,3}==supports(only,we[0])[0]
print(f"PASS sparse observed objects {len(before)} -> {len(after & {1,2,3})} / 3; faces {len(old_faces)} -> {len(new_faces)} (+{fresh['observedRefinementFaces']}); invalid slit and unsupported points unbridged; {now*1000:.1f} ms")
