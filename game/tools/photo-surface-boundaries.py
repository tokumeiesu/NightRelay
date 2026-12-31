"""Extract bounded visual region edges, never a depth/roof-height measurement."""
import json,sys
import cv2 as cv
import numpy as np
cv.setNumThreads(1)
def detect(path,min_len):
 img=cv.imread(path,cv.IMREAD_UNCHANGED)
 if img is None or img.ndim!=3 or min(img.shape[:2])<48 or img.shape[0]*img.shape[1]>1600000:return []
 h,w=img.shape[:2]
 valid=img[:,:,3]>230 if img.shape[2]==4 else np.ones((h,w),bool)
 lab=cv.cvtColor(img[:,:,:3],cv.COLOR_BGR2LAB).astype('float32')
 detector=cv.createLineSegmentDetector(cv.LSD_REFINE_STD)
 lines=[]
 for k in range(3):
  sig=np.clip(lab[:,:,k] if k==0 else (lab[:,:,k]-128)*2.4+128,0,255).astype('uint8')
  found=detector.detect(cv.GaussianBlur(sig,(3,3),.65))[0]
  if found is not None:lines.extend(found.reshape(-1,4).tolist())
 out=[]
 for line in lines:
  a=np.array(line[:2]);b=np.array(line[2:]);l=np.linalg.norm(a-b)
  if l<min_len:continue
  t=(b-a)/l;n=np.array([-t[1],t[0]])
  center=np.linspace(a,b,13)[2:-2]
  s1=np.rint(center+n*2.3).astype(int);s2=np.rint(center-n*2.3).astype(int)
  if not ((s1[:,0]>=1)&(s1[:,0]<w-1)&(s2[:,0]>=1)&(s2[:,0]<w-1)&(s1[:,1]>=1)&(s1[:,1]<h-1)&(s2[:,1]>=1)&(s2[:,1]<h-1)).all():continue
  keep=valid[s1[:,1],s1[:,0]] & valid[s2[:,1],s2[:,0]]
  if keep.sum()<7:continue
  x=lab[s1[:,1],s1[:,0]][keep];y=lab[s2[:,1],s2[:,0]][keep]
  d=x-y;m=np.median(d,axis=0);chrom=float(np.linalg.norm(m[1:]))
  # Compact parallel boundaries with textured mottling do not override geometric evidence.
  if np.linalg.norm(m)<11 or np.median(np.linalg.norm(d-m,axis=1))>max(11.,np.linalg.norm(m)*.58):continue
  kind='appearance' if chrom>=8 else 'shade'
  if kind=='shade' and abs(m[0])<17:continue
  if any(abs(np.dot(t,c[1]))>.985 and np.linalg.norm((a+b)*.5-c[0])<8 for c in out):continue
  out.append(((a+b)*.5,t,{'points':[[round(float(a[0]/(w-1)),7),round(float(a[1]/(h-1)),7)],[round(float(b[0]/(w-1)),7),round(float(b[1]/(h-1)),7)]], 'kind':kind, 'score':round(float(min(200.,l*np.linalg.norm(m)/25)),3)}))
 return sorted([v[2] for v in out],key=lambda x:-x['score'])[:160]
if __name__=='__main__':
 req=json.loads(sys.stdin.read())
 print(json.dumps([detect(q['file'],q['minLen']) for q in req],separators=(',',':')))
