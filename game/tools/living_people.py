"""Adapt local Rocketbox FBX bodies to the Night Relay rig and Google GNM v3.
Needs numpy, scipy, Pillow, ufbx, fast-simplification and the local GNM semantic model data.
"""
import argparse,os,shutil,struct,zlib
from pathlib import Path
os.environ['OPENBLAS_NUM_THREADS']='1'
import numpy as np
from PIL import Image
import ufbx,fast_simplification
from scipy.spatial import cKDTree

def decoder(root,kind):
 # Google GNM v3 (Apache 2.0), semantic_sampler's dense network format.
 # Load just the two NPZs, never Python modules from the user's Downloads folder.
 file=root/'gnm'/'shape'/'data'/'semantic_sampler'/f'{kind}_decoder_model.npz'
 with np.load(file,allow_pickle=False) as data:
  n=int(data['latent_dim']);m=int(data['condition_dim'])
  layers=[]
  for i,op in enumerate(data['activations']):
   op=op.decode('utf8') if isinstance(op,bytes) else str(op)
   if op not in ('linear','relu'):raise ValueError('GNM activation')
   layers.append((data[f'kernel_{i}'].astype('f'),data[f'bias_{i}'].astype('f'),op))
 if not 0<n<1024 or not 0<m<=128:raise ValueError('GNM shape')
 def sample(count,rng,*labels):
  x=np.zeros((count,n+m),'f');x[:,:n]=rng.normal(size=(count,n))
  for label in labels:x[:,n+label]=1
  for w,b,op in layers:
   x=x@w+b
   if op=='relu':np.maximum(x,0,out=x)
  return x
 return sample

def unit(v):
 return v/np.maximum(1e-8,np.linalg.norm(v,axis=-1,keepdims=True))
def limit(v,r):
 return v/np.maximum(1.,np.linalg.norm(v,axis=-1,keepdims=True)/r)
def ue(v):
 return np.asarray(v)[...,[2,0,1]]*[1.,-1.,1.]
def build_head(path,gnm):
 # Regress interpretable controls into the GNM identity basis in centimetres.
 head=np.load(path,allow_pickle=False)
 v=head['template_vertex_positions']*100
 regions=dict(zip(head['vertex_group_names'],head['vertex_groups']))
 skin=regions['skin_exterior']>.4
 x,y,z=v.T
 def mask(cx,cy,cz,wx,wy,wz):
  return np.exp(-.5*(((np.abs(x)-cx)/wx)**2+((y-cy)/wy)**2+((z-cz)/wz)**2))
 eye=mask(3.1,30.3,10.5,1.85,1.1,2.45)
 nose=mask(0,26.65,13.8,1.7,2.22,1.8)
 lips=mask(0,23.24,12.13,2.85,1.55,2.5)
 chin=mask(0,19.,10.99,4.65,2.85,4.)
 cheek=mask(4.93,25.7,10.,2.16,2.49,3.)
 face=mask(2.,25.1,9.,7.,8.,8.);o=x*0
 guide=np.array([
  [x*.143*face,o,o],[o,(y-30.3)*.091*face,o],
  [.177*x*chin,-.38*chin,.65*chin],
  [(x-np.sign(x)*3.1)*.21*eye,(y-30.3)*.32*eye,.1*eye],
  [.51*np.sign(x)*eye,o,o],[.06*x*nose,.18*nose,.84*nose],
  [.25*x*lips,.124*(y-23.24)*lips,.18*lips],
  [.49*cheek*np.sign(x),.17*cheek,.6*cheek],
  [o,.59*mask(3.,31.7,11.,2.4,.8,1.8),o],
 ],np.float32).transpose(0,2,1)
 basis=head['vertex_identity_basis'].astype('f')*100
 a=basis[:,skin,:].reshape(len(basis),-1);goal=guide[:,skin].reshape(len(guide),-1)
 reg=np.linalg.solve(a@a.T+np.eye(len(a),dtype='f')*.088,a@goal.T).T
 controls=(reg@basis.reshape(len(basis),-1)).reshape(guide.shape)
 for i,channel in enumerate(controls):
  h=np.linalg.norm(guide[i],axis=1)
  k=np.sum(h*h)/max(.001,np.sum(guide[i]*channel))
  channel*=np.clip(k,.9,2.7)*np.minimum(1.,.15+h[:,None]*5.)
  controls[i]=limit(channel,1.37)
 ident=decoder(gnm,'identity')
 motion=decoder(gnm,'expression')
 rng=np.random.default_rng(479);samples=[]
 # Keep individual residuals only. No group labels or class means in game data.
 for g in range(2):
  for e in range(4):
   q=ident(24,rng,g,2+e)
   samples.extend((q-q.mean(0))[:5])
 variation=(np.array(samples)@basis.reshape(len(basis),-1)).reshape(-1,len(v),3)
 variation-=variation[:,regions['eyes']>.4].mean(1)[:,None,:]
 variation=limit(variation,.98)
 coeff=np.stack([motion(96,rng,i).mean(0) for i in range(20)])
 expr=(coeff@head['expression_basis'].reshape(len(coeff[0]),-1)*100.).reshape(-1,len(v),3)
 emotions=np.stack([
  .58*expr[5]+.42*expr[10],.61*expr[11]+.39*expr[3],
  expr[0],expr[6],.43*expr[1]+.57*expr[18],.54*expr[4]+.46*expr[7],
  .67*expr[4]+.33*expr[0],.59*expr[9]+.41*expr[8],
  .6*expr[5]+.4*expr[15],expr[13]*np.clip(x[:,None]+.5,0,1)+expr[14]*np.clip(.5-x[:,None],0,1)])
 return v,skin,controls,variation,emotions,head['template_joint_positions'][2:]*100
def labels(bone):
 return bone.split(':')[-1].lower().replace('bip01 ','').replace('bip001 ','').strip()
def slot(name):
 if name.startswith(('l ','r ')):
  side=3 if name.startswith('l ') else 9
  word=name[2:]
  for i,key in enumerate(('thigh','calf',('foot','toe'),'upperarm','forearm',('hand','finger'))):
   if word.startswith(key):return side+i
 if 'pelvis' in name or name=='root':return 0
 if 'clavicle' in name or 'spine' in name or 'neck' in name:return 1
 return 2
def affine(rot,base,offset=None):
 return np.c_[rot,(np.zeros(3) if offset is None else offset)-rot@base]
def segment(a,b,length):
 z=unit(b-a);y=unit(np.cross(z,[1.,0.,0.]));x=np.cross(y,z)
 return affine(np.array([x,y,z*(length/max(1.,np.linalg.norm(b-a)))]),a)
def skeleton(j):
 p=j['pelvis'];eye=(j['leye']+j['reye'])*.5
 length=eye[2]-p[2];out=[]
 yscale=np.clip(20.45/abs(j['l upperarm'][1]),.87,1.18)
 shear=np.clip((9.52-(eye[0]-p[0]))/length,-.16,.16)
 body=affine(np.array([[1,0,shear],[0,yscale,0],[0,0,72/length]]),p)
 out.append(affine(np.diag([1.,yscale,72/length]),p))
 out.append(body);out.append(affine(np.eye(3),eye,[6.86,0.,0.]))
 for side in ('l ','r '):
  hip,knee,ankle,shoulder,elbow,hand=[j[side+t] for t in ('thigh','calf','foot','upperarm','forearm','hand')]
  out.extend([segment(hip,knee,41),segment(knee,ankle,40)])
  out.append(affine(np.diag([1,1,8.85/max(2.,ankle[2])]),ankle))
  out.extend([segment(shoulder,elbow,30),segment(elbow,hand,27)])
  finger=j.get(side+'finger2',hand+(hand-elbow)*.4)
  out.append(segment(hand,finger,np.linalg.norm(finger-hand)))
 return np.array(out,dtype='<f4')
def fit_face(head,seq,pos,joints,weights,shapes,world):
 v,skin,controls,variation,emotions,eyes=head
 ref=ue(v);eye=(joints['leye']+joints['reye'])*.5;origin=ue(eyes).mean(0)
 lip=.5*(joints.get('mupperlip',eye+[3.,0.,-6.4])+joints.get('mbottomlip',eye+[3.,0.,-7.4]))
 lower=np.clip((eye[2]-lip[2])/7.1,.81,1.19)
 across=np.clip(abs(joints['leye'][1]-joints['reye'][1])/6.17,.82,1.25)
 q=(pos-eye)/[1.,across,lower]+origin
 q[:,0]-=np.clip((eye[2]-pos[:,2])/7.,0.,1.)*(lip[0]-eye[0]-2.64)
 ids=np.flatnonzero(skin)
 dist,near=cKDTree(ref[ids]).query(q,k=5)
 alpha=1./(.008+dist**2);alpha/=alpha.sum(1,keepdims=True)
 mask=np.clip((3.-dist[:,0])/1.9,0.,1.)*np.clip(weights[:,2]*1.6,0.,1.)
 eye_d=np.minimum(np.linalg.norm(pos-joints['leye'],axis=1),np.linalg.norm(pos-joints['reye'],axis=1))
 inside=np.clip((1.16-eye_d)*5.,0.,1.)
 data=np.concatenate([controls,variation[[(seq*7+t*11)%len(variation) for t in range(3)]],emotions])
 delta=np.einsum('cnkd,nk->cnd',ue(data[:,ids[near],:]),alpha).astype('f')
 delta*=mask[:,None]
 delta[:12]*=[1.,across,lower];delta[12:]*=(1.-inside[:,None])
 # Original FBX mouth, tongue, eyelid topology complements GNM motion.
 def channel(*keys):
  target=np.zeros_like(pos)
  for name,k in keys:
   for shape in shapes:
    if not shape.name.lower().endswith(name.lower()):continue
    indices=np.asarray(shape.offset_vertices,dtype=np.int32)
    if len(indices):target[indices]+=k*ue(np.asarray(shape.position_offsets)@world.T)
  return target
 def both(key,w):return channel((key+'Left',w),(key+'Right',w))
 if shapes:
  rb=np.array([
   both("MouthSmile",.87)+both("CheekSquint",.38)+channel(("JawOpen",.14)),
   both("MouthFrown",.66)+channel(("BrowInnerUp",.76)),
   both("EyeWide",.74)+both("BrowOuterUp",.88)+channel(("BrowInnerUp",.8),("JawOpen",.42)),
   both("EyeSquint",.82)+both("BrowDown",.58)+both("MouthPress",.52),
   both("BrowDown",.9)+both("NoseSneer",.49)+both("MouthFrown",.43),
   channel(("JawOpen",.32))+both("EyeSquint",.49)+both("BrowDown",.31),
   channel(("AA_VI_10_aa",.86)),channel(("AA_VI_13_O",.88)),
   channel(("AA_VI_11_E",.86)),both("EyeBlink",1.)])
  for i,r in enumerate(rb):
   if np.max(np.abs(r))<.01:continue
   mix=[.43,.53,.6,.56,.58,.64,.8,.8,.8,.96][i]
   delta[12+i]=delta[12+i]*(1.-mix)+limit(r,2.5)*mix
 return limit(delta,2.55)
def tiles(root,mats):
 # One draw call for the entire actor, including the alpha-tested hair cards.
 w,h=2048,1024
 rgb=Image.new("RGBA",(w,h),(171,167,160,255));nrm=Image.new("RGB",(w,h),(128,128,255))
 paths=sorted(x for x in root.rglob('*') if x.suffix.lower() in ('.tga','.png') and 'color' in x.stem.lower())
 rects=[];types=[];count=0
 for i,mat in enumerate(mats):
  name=mat.name.lower()
  key=next((k for k in ('opacity','head','body','helmet','equipment','hair','gear') if k in name),'body' if i==0 else 'head' if i==1 else 'opacity')
  if key=='body':x,y,a,b=0,0,1024,1024
  elif key=='head':x,y,a,b=1024,0,704,704
  else:
   x,y,a,b=[(1024,704,512,320),(1728,0,320,512),(1728,512,320,512),(1536,704,192,320)][min(count,3)]
   count+=1
  types.append(3 if key=='head' else 2 if key in ('hair','opacity') else 0)
  rects.append(((x+2.)/w,(y+2.)/h,(a-4.)/w,(b-4.)/h))
  files=[p for p in paths if key in p.stem.lower()]
  if not files:continue
  file=files[0]
  with Image.open(file) as source:
   patch=source.convert("RGBA").resize((a,b),Image.Resampling.LANCZOS)
   if key not in ('opacity','hair'):patch.putalpha(255)
   rgb.paste(patch,(x,y))
  normal=next((f for f in file.parent.iterdir() if key in f.stem.lower() and 'normal' in f.stem.lower() and 'wrinkle' not in f.stem.lower() and f.suffix.lower()=='.tga'),None)
  if normal:
   with Image.open(normal) as source:nrm.paste(source.convert('RGB').resize((a,b),Image.Resampling.LANCZOS),(x,y))
 return np.asarray(rects),np.asarray(types),np.asarray(rgb),np.asarray(nrm)
def encode(path,v,uv,n,tangent,sign,bi,bw,tags,tint,faces,frames,morph,atlas):
 # Header, inverse bind 3x4 rows, packed vertices, indices, sparse face deltas.
 near=morph is not None
 shaped=np.flatnonzero(abs(morph).max(axis=(0,2))>.0016) if near else np.empty(0,np.int32)
 header=struct.pack("<5I",len(v),faces.size,len(shaped),2048 if near else 0,1024 if near else 0)
 rows=np.zeros(len(v),[('p','<f4',3),('normal','i1',4),('tan','i1',4),('uv','<u2',2),
                      ('j','u1',4),('w','u1',4),('tint','u1',4)])
 rows['p']=v;rows['normal'][:,:3]=np.round(unit(n)*127);rows['normal'][:,3]=tags
 rows['tan'][:,:3]=np.round(unit(tangent)*127);rows['tan'][:,3]=sign
 rows['uv']=np.clip(np.rint(uv*65535.),0,65535)
 rows['j']=bi;rows['w']=np.clip(np.rint(bw*255),0,255)
 rows['w'][:,0]=np.clip(255-rows['w'][:,1:].astype(int).sum(1),0,255)
 rows['tint']=tint
 blob=header+frames.tobytes()+rows.tobytes()+faces.astype('<u4').tobytes()
 if near:
  blob+=shaped.astype('<u4').tobytes()+np.rint(morph[:,shaped,:]*4096).astype('<i2').tobytes()
  color,normal=atlas
  # Raw BGRA at the game end. Keep only the tangent-space X and Y channels.
  blob+=color[:,:,[2,1,0,3]].tobytes()+normal[:,:,:2].tobytes()
 tmp=path.with_suffix(path.suffix+'.part')
 tmp.write_bytes(struct.pack("<4sI",b'NRA2',len(blob))+zlib.compress(blob,2))
 tmp.replace(path)
def avatar(path,idx,head,out):
 scene=ufbx.load_file(str(path))
 # Keep the ufbx owners alive for the entire extraction.
 nodes=list(scene.nodes);meshes=list(scene.meshes);materials=list(scene.materials)
 skins=list(scene.skin_deformers);clusters=list(scene.skin_clusters);shapes=list(scene.blend_shapes)
 m=max((m for m in meshes if len(m.skin_deformers)),key=lambda m:m.num_vertices)
 skin=m.skin_deformers[0]
 joints={labels(c.bone_node.name):ue(c.bind_to_world.c3) for c in skin.clusters}
 proxy=skin.clusters[0]
 geom=np.asarray(proxy.bind_to_world).T.copy()
 inv=np.asarray(proxy.geometry_to_bone).T.copy()
 basic=geom[:,:3]@inv[:,:3]
 trans=geom[:,:3]@inv[:,3]+geom[:,3]
 pos=ue(np.asarray(m.vertices)@basic.T+trans)
 for side,sign in (('l',-1.),('r',1.)):
  if side+'eye' in joints:continue
  # Some of the "facial" FBX files provide eyelids solely as morph targets.
  blink=next((s for s in shapes if s.name.endswith('EyeBlink'+('Left' if sign<0 else 'Right'))),None)
  point=joints['head']+np.array([8.55,3.05*sign,8.97])
  if blink and blink.num_offsets>0:
   ids=np.asarray(blink.offset_vertices,dtype='i4')
   d=np.linalg.norm(np.asarray(blink.position_offsets),axis=1)
   if d.max()>.001:
    center=np.average(pos[ids],axis=0,weights=d*d)
    point=np.array([center[0]-1.06,sign*np.clip(abs(center[1]),2.7,3.45),center[2]-.22])
  joints[side+'eye']=point
 frames=skeleton(joints)
 weights=np.zeros((len(pos),15),np.float32)
 for c in skin.clusters:
  if c.num_weights:weights[np.asarray(c.vertices,dtype='i4'),slot(labels(c.bone_node.name))]+=np.asarray(c.weights)
 weights[weights.sum(1)<1.e-6,1]=1.
 bones=np.argsort(-weights,axis=1)[:,:4]
 factors=np.take_along_axis(weights,bones,axis=1);factors/=factors.sum(1,keepdims=True)
 morph=fit_face(head,idx,pos,joints,weights,shapes,basic)
 rects,types,color,normal=tiles(path.parent.parent,list(m.materials))
 faceinfo=np.array(m.faces,dtype='i4')
 face_mat=np.asarray(m.face_material,dtype='i4')
 if not len(face_mat):face_mat=np.zeros(m.num_faces,'i4')
 if faceinfo[:,1].max()==3:
  corners=faceinfo[:,0,None]+np.arange(3)
  mats=face_mat
 else:
  corners=[];mats=[]
  for i,(a,b) in enumerate(faceinfo):
   for k in range(2,b):
    corners.append((a,a+k-1,a+k));mats.append(face_mat[i])
  corners=np.array(corners);mats=np.array(mats)
 vi=np.asarray(m.vertex_indices)
 uvid=np.array(m.vertex_uv.indices)
 vnid=np.array(m.vertex_normal.indices)
 triplets=np.c_[vi[corners].ravel(),uvid[corners].ravel(),vnid[corners].ravel(),np.repeat(mats,3)]
 unique,inv=np.unique(triplets,axis=0,return_inverse=True)
 v,uv,n,mat=unique.T
 faces=inv.reshape(-1,3)
 uvt=np.asarray(m.vertex_uv.values)[uv].copy()
 uvt[:,1]=1.-uvt[:,1]
 uvt=rects[mat,:2]+np.clip(uvt,0.,1.)*rects[mat,2:]
 norm=unit(ue(np.asarray(m.vertex_normal.values)[n]@basic.T))
 pv=pos[v]
 tri=pv[faces];maptri=uvt[faces]
 e1=tri[:,1]-tri[:,0];e2=tri[:,2]-tri[:,0]
 # Winding from the mesh, independently of the exporter's axis convention.
 if np.median((np.cross(e1,e2)*norm[faces[:,0]]).sum(1))>0:faces=faces[:,[0,2,1]]
 a=maptri[:,1]-maptri[:,0];b=maptri[:,2]-maptri[:,0]
 handed=np.sign((a[:,0]*b[:,1]-b[:,0]*a[:,1]))[:,None]
 dt=unit((e1*b[:,1:]-e2*a[:,1:])*handed)
 db=unit((e2*a[:,:1]-e1*b[:,:1])*handed)
 tan=np.zeros_like(pv);bitan=np.zeros_like(pv)
 for k in range(3):
  np.add.at(tan,faces[:,k],dt);np.add.at(bitan,faces[:,k],db)
 tan=unit(tan-norm*(tan*norm).sum(1,keepdims=True))
 flip=np.sign((np.cross(norm,tan)*bitan).sum(1))
 tags=types[mat].copy()
 tint=color[(uvt[:,1]*1024).astype(int),(uvt[:,0]*2048).astype(int)]
 # Tint masks leave eyes, teeth, footwear and accessories untouched.
 dist=(pos[v,2]-joints['pelvis'][2])
 rgb=tint[:,:3].astype(float)
 skin_tone=(rgb[:,0]>rgb[:,1]*1.06)&(rgb[:,1]>rgb[:,2]*1.035)&(rgb[:,0]>77)
 tags[(tags==0)&(dist<-6.)]=4
 tags[(tags==0)&(weights[v,8]+weights[v,14]>.46)]=1
 tags[(tags==3)&skin_tone]=1
 tags[(tags==3)&(pos[v,2]>joints['leye'][2]+3.6)&~skin_tone]=2
 tags[(tags==2)&(dist<42.)]=0
 encode(out/f'{idx:03d}.nra',pv,uvt,norm,tan,flip,bones[v],factors[v],tags,tint,faces,frames,morph[:,v],(color,normal))
 # No face stream or texture allocation on background actors. Retain the
 # original surface colours, skin weights and silhouette in a decimated mesh.
 full=vi[corners]
 if np.median((np.cross(e1,e2)*norm[inv.reshape(-1,3)[:,0]]).sum(1))>0:full=full[:,[0,2,1]]
 reduced,small=fast_simplification.simplify(pos.copy(),np.ascontiguousarray(full,dtype=np.int32),target_count=min(1450,len(full)))
 near=cKDTree(pv).query(reduced,k=1)[1]
 nv=v[near]
 encode(out/f'{idx:03d}.nrl',reduced,uvt[near],norm[near],tan[near],flip[near],bones[nv],factors[nv],tags[near],tint[near],small,frames,None,None)

def main():
 ap=argparse.ArgumentParser()
 for n in ('rocketbox','gnm','head','output'):ap.add_argument(n,type=Path)
 ap.add_argument('--start',type=int,default=0)
 args=ap.parse_args();out=args.output/'people';out.mkdir(parents=True,exist_ok=True)
 shutil.copyfile(args.gnm/'LICENSE',out/'LICENSE-GNM.txt')
 shutil.copyfile(args.rocketbox/'LICENSE.md',out/'LICENSE-Rocketbox.txt')
 files=[];seen=set()
 for group in ('Adults','Professions'):
  root=args.rocketbox/'Assets'/'Avatars'/group
  for d in sorted(root.iterdir()):
   if not d.is_dir() or d.name in seen:continue
   matches=[f for f in (d/'Export').glob('*.fbx') if 'facial' in f.stem.lower()]
   if matches:files.append(matches[0]);seen.add(d.name)
 (out/'cast.txt').write_text('\n'.join(f.parent.parent.name for f in files)+'\n',encoding='utf8')
 model=build_head(args.head,args.gnm)
 for idx,path in enumerate(files):
  if idx<args.start:continue
  if all((out/f'{idx:03d}.{ext}').is_file() for ext in ('nra','nrl')):continue
  print(idx,path.name,flush=True)
  avatar(path,idx,model,out)
if __name__=="__main__":main()
