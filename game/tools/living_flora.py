"""Build local Night Relay vegetation resources from the user's Arnold MAX scenes.

Requires numpy, scipy, olefile, fast-simplification. No MAX plug-in is run.
The input stays local. Only clipped, reduced runtime geometry is emitted.
"""
from pathlib import Path
import argparse,struct,os
os.environ["OPENBLAS_NUM_THREADS"]="1"
import numpy as np
import fast_simplification
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components
from scipy.spatial import ConvexHull, QhullError
import gzip,olefile,collections
def read(folder,name):
 with olefile.OleFileIO(str(folder)) as f: s=f.openstream(name).read()
 return gzip.decompress(s) if s[:2]==b'\x1f\x8b' else s
def chunks(data):
 offset=0
 while offset+6<=len(data):
  tag,l=struct.unpack_from('<HI',data,offset);start=offset+6
  if l==0:l=struct.unpack_from('<Q',data,start)[0];start+=8;size=l&0x7fffffffffffffff; sub=l>>63
  else:size=l&0x7fffffff;sub=l>>31
  if size<start-offset or offset+size>len(data):break
  yield tag,sub,memoryview(data)[start:offset+size]
  offset+=size
def meshes(file):
 names={}
 for i,(_,_,data) in enumerate(chunks(read(file,'ClassDirectory3'))):
  for key,_,b in chunks(data):
   if key==0x2042: names[i]=bytes(b).decode('utf-16-le','ignore').rstrip(chr(0))
 for _,_,block in chunks(read(file,'Scene')):
  for idx,_,data in chunks(block):
   if names.get(idx)!='Editable Mesh': continue
   for key,_,cell in chunks(data):
    if key!=0x8fe: continue
    a={k:v for k,_,v in chunks(cell)}
    if 0x914 not in a or 0x912 not in a:continue
    v=np.frombuffer(a[0x914],'<f',offset=4).reshape(-1,3)
    f=np.frombuffer(a[0x912],'<u4',offset=4).reshape(-1,5)
    if len(f): yield v,f[:,:3],f[:,4]>>16

# See NRFlora.h. Keep source scale independent of the street's measured tree height.
species="Abelia Acer Agave Allium Alnus Ammophila Campsis Cistus Cynodon Cyperus Digitaria Lolium Ophiopogon Setaria Zoysia".split()
leaf_rgb=[(74,123,47),(82,133,50),(99,140,107),(119,154,66),(78,122,59),
          (156,163,91),(57,114,48),(103,135,77),(88,130,53),(98,142,47),
          (133,149,69),(103,142,63),(54,101,51),(135,157,69),(111,150,62)]
def compact(v,f):
 ids,j=np.unique(f.reshape(-1),return_inverse=True)
 return v[ids].copy(),j.reshape(-1,3).astype(np.int32)
def parts(v,f):
 i=np.r_[f[:,0],f[:,1]];j=np.r_[f[:,1],f[:,2]]
 _,lab=connected_components(coo_matrix((np.ones(len(i),np.uint8),(i,j)),shape=(len(v),len(v))),directed=False)
 first=np.full((lab.max()+1,3),np.inf);last=-first
 np.minimum.at(first,lab,v);np.maximum.at(last,lab,v)
 return lab,first,last
def reduce(v,f,budget):
 if not len(f) or budget<1:return np.empty((0,3)),np.empty((0,3),np.int32)
 if len(f)<=budget:return v,f
 return fast_simplification.simplify(np.ascontiguousarray(v,dtype=np.float64),np.ascontiguousarray(f,dtype=np.int32),target_count=budget,agg=7.)
def units(x):
 return x/np.maximum(1e-6,np.linalg.norm(x,axis=-1,keepdims=True))
class Plant:
 def __init__(self,kind,lod,rng):
  self.kind=kind;self.lod=lod;self.rng=rng;self.n=0;self.v=[];self.f=[];self.c=[]
 def add(self,v,f,base,wood=False,flower=False):
  if len(f)==0:return
  # MAX objects are Z up. Preserve a right handed basis until serialization.
  tint=self.rng.uniform(.91,1.09)
  h=np.clip(v[:,2:3]/100,0.,1.)
  var=(.91+.12*np.sin(v[:,0:1]*.27+v[:,1:2]*.13+v[:,2:3]*.35))
  color=(np.asarray(base)[None,:]*var*tint*(.76+.35*h if wood else .63+.56*np.sqrt(h)))
  if not wood and not flower:
   color+=h**3*np.array([12,7,-1.])
  self.c.append(np.c_[np.clip(color,3,247),np.full(len(v),51 if wood else 102)].astype('u1'))
  self.v.append(v);self.f.append(f+self.n);self.n+=len(v)
 def canopy(self,pts,count,rgb):
  # Fit branch clusters to the actual leaf positions, rather than one ellipsoid.
  if len(pts)<20:return
  sub=[pts]
  while len(sub)<count:
   m=max(range(len(sub)),key=lambda i:len(sub[i]))
   q=sub.pop(m)
   if len(q)<24:sub.append(q);break
   ax=np.ptp(q,axis=0).argmax();o=np.argpartition(q[:,ax],len(q)//2)
   sub.extend((q[o[:len(q)//2]],q[o[len(q)//2:]]))
  a=np.arange(13 if self.lod==0 else 10 if self.lod==1 else 8)
  z=1.-2*(a+.5)/len(a);r=np.sqrt(1-z*z)
  dirs=np.c_[r*np.cos(2.4*a),r*np.sin(2.4*a),z]
  for q in sub:
   center=q.mean(0)
   cloud=q[np.argmax(q@dirs.T,axis=0)]
   cloud=center+(cloud-center)*(.89 if self.lod==0 else 1.04)
   try:
    ch=ConvexHull(cloud)
   except QhullError:continue
   f=ch.simplices.copy()
   tri=cloud[f];norm=np.cross(tri[:,1]-tri[:,0],tri[:,2]-tri[:,0])
   flip=(norm*(tri[:,0]-center)).sum(1)<0
   f[flip]=f[flip][:,[0,2,1]]
   self.add(cloud,f,rgb*self.rng.uniform(.77,.96))
 def save(self,file):
  if not self.n:raise ValueError("Empty plant, unsupported MAX file")
  v=np.vstack(self.v);f=np.vstack(self.f);c=np.vstack(self.c)
  tri=v[f];norms=np.cross(tri[:,1]-tri[:,0],tri[:,2]-tri[:,0])
  kept=(np.linalg.norm(norms,axis=1)>.000003)&np.isfinite(norms).all(1)
  f=f[kept];norms=units(norms[kept])
  n=np.zeros_like(v)
  for k in range(3):np.add.at(n,f[:,k],norms)
  n=units(n)
  # Lift blade normals for soft diffuse light on thin two-sided foliage.
  foliage=c[:,3]==102
  n[foliage,2]=.38+.62*np.abs(n[foliage,2])
  n=units(n)
  data=np.empty(self.n,dtype=[('position','<f4',3),('normal','<i1',4),('rgba','u1',4)])
  data['position']=v*[1.,-1.,1.];data['normal'][:,:3]=np.rint(n*[127,-127,127])
  data['normal'][:,3]=0;data['rgba']=c
  with file.open("wb") as out:
   out.write(struct.pack("<4sII",b'NRF1',len(v),len(f)*3))
   out.write(data.tobytes());out.write(f.astype('<u4').tobytes())

def bake(scene,kind,sample,out):
 tree=kind in (1,4);shrub=kind in (0,6,7);woody=tree or shrub
 lods=[Plant(kind,l,np.random.default_rng(561*kind+sample*71+l)) for l in range(3)]
 for original,tri,mat in meshes(scene):
  valid=(tri.max(1)<len(original))&(tri[:,0]!=tri[:,1])&(tri[:,1]!=tri[:,2])&(tri[:,2]!=tri[:,0])
  tri=tri[valid];mat=mat[valid]
  if not len(tri):continue
  extent=np.ptp(original,axis=0)
  src=original.astype(np.float64)
  if tree:
   base=src[src[:,2]<src[:,2].min()+extent[2]*.013]
   src[:,:2]-=np.median(base[:,:2],axis=0)
  else:src[:,:2]-=(src.max(0)[:2]+src.min(0)[:2])*.5
  src[:,2]-=max(src[:,2].min(),0.)
  src*=100/np.maximum(.1,np.r_[np.repeat(extent[:2].max(),2),src[:,2].max()])
  for k in np.unique(mat):
   v,f=compact(src,tri[mat==k])
   lab,lo,hi=parts(v,f)
   sizes=np.bincount(lab[f[:,0]],minlength=len(lo))
   scale=np.linalg.norm(hi-lo,axis=1)
   color=np.asarray(leaf_rgb[kind],float)
   wood=woody and k==0
   flowers={0:(2,(225,193,197)),3:(3,(229,223,217)),6:(3,(223,95,54)),7:(1,(232,167,193))}.get(kind)
   bloom=flowers and k==flowers[0]
   if wood:color=np.array([106,83,62.])
   if bloom:color=np.array(flowers[1])
   if tree and k==1:continue # fine petioles disappear at game scale
   if kind==3 and k==3 and len(lo)>3000:
    # Keep taller groups from the white umbels.
    scale=scale*np.maximum(.05,hi[:,2]/100.)**2
   for l,m in enumerate(lods):
    if wood:
     target=([2480,660,125] if tree else [410,126,42])[l]
     order=np.argsort(-(sizes**.55*scale**.82))[:[170,39,8][l] if tree else [39,14,6][l]]
     cv,cf=compact(v,f[np.isin(lab[f[:,0]],order)])
     cv,cf=reduce(cv,cf,target)
     m.add(cv,cf,color,wood=True);continue
    if woody and not bloom:
     groups=([187,72,23] if tree else [48,21,8])[l]
     centers=(hi+lo)*.5
     m.canopy(centers,groups,color)
    if woody and not bloom and l==2:continue
    if bloom:target=[232,62,12][l]
    elif tree:target=[6200,1040,0][l]
    elif shrub:target=[1970,371,0][l]
    elif kind==2:target=[750,190,56][l]
    elif kind==3:target=[193,56,20][l]
    else:target=[198,73,24][l]
    # Sample complete leaves/grass clumps, preserving their curved source silhouettes.
    n=min(len(sizes),max(2,int(target/max(3.,np.median(sizes)*(.88 if woody and not bloom else .19)))))
    if not woody:n=min(len(sizes),max(5,min(target//2,n*2)))
    weights=(np.maximum(.001,scale)**1.6)*m.rng.uniform(.25,1.,len(sizes))
    if not woody and not bloom:weights*=.2+np.clip((hi[:,2]-lo[:,2])/48.,0.,1.)
    take=np.argsort(-weights)[:n]
    if woody or bloom:
     # Distribute leaf clusters throughout the plant, including the lower face.
     take=m.rng.choice(len(sizes),n,replace=False,p=weights/weights.sum())
    chosen=np.flatnonzero(np.isin(lab[f[:,0]],take))
    anchor=(lo+hi)*.5
    stretch=np.clip((len(sizes)/len(take))**.28,1.,3.1 if woody else 1.48)
    if not woody:anchor[:,2]=v[:,2].min()
    vv=anchor[lab]+(v-anchor[lab])*[stretch,stretch,stretch if woody else 1.]
    cv,cf=compact(vv,f[chosen])
    if len(cf)>target*1.08:
     a,b=reduce(cv,cf,target)
     if len(b)>0:cv,cf=a,b
    if len(cf)>target*2:
     cv,cf=compact(cv,cf[:target*2])
    m.add(cv,cf,color,flower=bloom)
 for l,m in enumerate(lods):
  target=out/f'{kind:02d}-{sample}-{l}.nrf'
  temp=target.with_suffix('.nrf.part')
  m.save(temp)
  temp.replace(target)
def main():
 ap=argparse.ArgumentParser();ap.add_argument("scenes",type=Path);ap.add_argument("output",type=Path)
 args=ap.parse_args();out=args.output/'flora';out.mkdir(parents=True,exist_ok=True)
 sources=sorted(args.scenes.rglob('*Arnold*/*.max'))
 for kind,key in enumerate(species):
  variants=[p for p in sources if '_'+key+'_' in p.name]
  if not variants:continue
  for sample,scene in enumerate([variants[-1],variants[min(3,len(variants)-1)]]):
   if all((out/f'{kind:02d}-{sample}-{level}.nrf').is_file() for level in range(3)):continue
   print(scene.name,flush=True)
   bake(scene,kind,sample,out)
if __name__=="__main__":main()
