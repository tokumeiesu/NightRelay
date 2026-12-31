"""Build reusable GNM / Rocketbox correspondences. Never executes downloaded JS.

The two data tables are the published interactive samples of GNM, not a learned
approximation to the controls. Joint order, units and deformation weights are
retained. Clothing stays attached to the existing skin in the live animation.
"""
from __future__ import annotations
from pathlib import Path
import base64,hashlib,json,math,os,struct,sys,zlib,io
import numpy as np
from scipy.spatial import cKDTree
from PIL import Image

def array(v,k='f4'):
    if isinstance(v,str):return np.frombuffer(base64.b64decode(v),dtype=k)
    return np.asarray(v,dtype=k)
def unit(v):return v/np.maximum(1e-9,np.linalg.norm(v,axis=-1,keepdims=True))
def ue(p):return p[..., [2,0,1]]*np.array([1,-1,1],np.float32)
def raw(x,k):return np.asarray(x,dtype=k).tobytes()
def pack(*i):return struct.pack('<'+'I'*len(i),*i)
def write(name,magic,b):
    tmp=name.with_suffix(name.suffix+'.new-'+str(os.getpid()))
    tmp.write_bytes(magic+pack(len(b))+zlib.compress(b,3))
    os.replace(tmp,name)
def data(name):
    s=name.read_text(encoding='utf8')
    return json.loads(s[s.index('{'):s.rindex('}')+1])
def basis(code,n):
    scales=np.asarray(code['scales'],np.float32)
    if 'counts' not in code:
        dense=array(code['data'],code.get('dtype','int16')).reshape(-1,n,3)
        for a,s in zip(dense,scales):
            ix=np.flatnonzero(a.any(1));yield ix,a[ix],s
    else:
        ids=array(code['indices'],'u2')
        deltas=array(code['deltas'],'i2').reshape(-1,3)
        i=0
        for size,s in zip(code['counts'],scales):
            yield ids[i:i+size],deltas[i:i+size],s
            i+=size

def table(model,out,body):
    n=model['numVertices']
    v=array(model['templateVertices']).reshape(n,3)*100
    j=array(model['templateJointPositions']).reshape(-1,3)*100
    parents=model['jointParentIndices']
    if body:
        rig=model['rigControlJointIndices'];tw=model['rigTwistDriverIndices'];wt=model['rigTwistFractions']
        rot=array(model['boneAlignedOrientations'])
        idx=array(model['sparseSkinJoints'],'u1').reshape(n,5)
        weights=array(model['sparseSkinWeights']).reshape(n,5)
        remap=array(model['skinUvRemap'],'u2')
        faces=array(model['skinUvTriangles'],'u2')
        uv=array(model['skinUvCoords']).reshape(-1,2)
        parts=array(model['innerRemap'],'u2')
        triangles=np.r_[faces,array(model['innerTriangles'],'u2').astype('u4')+len(remap)]
        tags=np.r_[np.zeros(len(remap),'u1'),array(model['innerRegion'],'u1')]
        uv=np.vstack((uv,np.zeros((len(parts),2),'f4')))
        remap=np.r_[remap,parts]
        visible=array(model['visibleTriangles'],'u2')
        reg=np.zeros(n,'u1');reg[remap]=tags
    else:
        rig=np.arange(4);tw=[-1]*4;wt=[0]*4;rot=np.tile(np.eye(3),(4,1))
        idx=np.zeros((n,5),'u1');idx[:,:4]=np.arange(4)
        weights=np.zeros((n,5),'f4');weights[:,:4]=array(model['skinningWeights']).reshape(4,n).T
        remap=array(model['uvVertexRemap'],'u2')
        uv=array(model['uvCoords']).reshape(-1,2)
        part=lambda x:array(model['partTriangles'][x],'u2')
        tri=array(model['triangles'],'u2').reshape(-1,3)
        triangles=array(model['uvTriangles'],'u2').reshape(-1,3)[part('visible')].ravel()
        visible=tri[part('visible')].ravel()
        reg=np.zeros(n,'u1')
        for i,k in enumerate(('scleras','irises','pupils','teeth_only','gums_only','tongue'),1):
            reg[tri[part(k)].ravel()]=i
        tags=reg[remap]
    values=list(basis(model['identityBasis'],n))
    expr=list(basis(model['expressionBasis'],n))
    joint_deltas=array(model['jointIdentityBasis']).reshape(len(values),len(j),3)*100
    b=bytearray(pack(n,len(j),len(rig),len(values),len(expr),len(remap),len(triangles)))
    for x,k in ((v,'f4'),(j,'f4'),(parents,'i4'),(rot,'f4'),(rig,'i4'),(tw,'i4'),(wt,'f4'),
                (idx,'u1'),(weights,'f4'),(joint_deltas,'f4'),(remap,'u2'),(uv,'f4'),(tags,'u1'),(triangles,'u2')):
        b+=raw(x,k)
    for ids,d,s in values+expr:
        b+=struct.pack('<If',len(ids),float(s)*100.)+raw(ids,'u2')+raw(d,'i2')
    write(out/('body.nrg' if body else 'head.nrg'),b'NRG4',b)
    # Index only outward-facing, actually rendered surfaces. Teeth, tongue,
    # eyeballs and skin remain separate correspondences at short distances.
    used=np.unique(visible)
    trees={}
    for tag in range(5):
        match=np.isin(reg[used],([0],[1,2,3],[4,5],[6],list(range(7)))[tag])
        ids=used[match]
        if len(ids):trees[tag]=(cKDTree(ue(v[ids])),ids)
    return ue(v),ue(j),trees

def match(q,trees,region=None):
    ids=np.zeros((len(q),4),'u2');w=np.zeros_like(ids,dtype='f4')
    if region is None:region=np.full(len(q),4)
    for r in np.unique(region):
        m=region==r
        tree,indices=trees.get(int(r),trees[4])
        d,k=tree.query(q[m],k=4)
        a=1/(.012+d*d);w[m]=a/a.sum(1)[:,None];ids[m]=indices[k]
    return raw(ids,'u2')+raw(np.rint(255*w),'u1')

def zx(a,b):
    z=unit(b-a);y=unit(np.cross(z,[1.,0.,0.]));return np.stack((np.cross(y,z),y,z),axis=1)
def bind(j):
    aim=np.zeros((15,3,4),dtype='f4')
    def put(i,o,r=np.eye(3)):aim[i,:,:3]=r;aim[i,:,3]=o
    def bone(i,s,t,length):
        r=zx(s,t);r[:,2]*=np.linalg.norm(t-s)/length
        put(i,s,r)
    put(0,j[0]);put(1,j[0]);put(2,(j[6]+j[7])*.5-[6.86,0.,0.])
    for side,(leg,arm) in enumerate(((60,33),(56,9))):
        a=3+6*side
        bone(a,j[leg],j[leg+1],41)
        bone(a+1,j[leg+1],j[leg+2],40)
        put(a+2,j[leg+2])
        bone(a+3,j[arm],j[arm+1],30)
        bone(a+4,j[arm+1],j[arm+2],27)
        put(a+5,j[arm+2],zx(j[arm+2],j[arm+11]))
    return aim
def vertices(file):
    b=zlib.decompress(file.read_bytes()[8:])
    n,i,m,w,h=struct.unpack_from('<5I',b)
    mat=np.frombuffer(b,dtype='<f4',count=180,offset=20).reshape(15,3,4)
    v=np.frombuffer(b,dtype=[('p','<f4',3),('normal','i1',4),('tan','i1',4),('uv','<u2',2),
                          ('j','u1',4),('w','u1',4),('tint','u1',4)],offset=740,count=n)
    tri=np.frombuffer(b,dtype='<u4',count=i,offset=740+36*n).reshape(-1,3)
    tex=np.frombuffer(b,dtype='u1',count=4*w*h,offset=740+36*n+i*4+m*(4+22*6)).reshape(h,w,4)
    return v,tri,mat,tex

def convert(file,out,full,head):
    v,tri,mat,tex=vertices(file)
    body,j,trees=full
    aim=bind(j);binding=aim[:,:,:3]@mat
    binding[:,:,3]+=aim[:,:,3]
    # Weighted reference in the same A-stance as the official demonstration.
    per_vertex=np.einsum('ij,ijkl->ikl',v['w']/255.,binding[v['j']])
    q=np.einsum('ijk,ik->ij',per_vertex,np.c_[v['p'],np.ones(len(v))])
    normal=unit(np.einsum('ijk,ik->ij',per_vertex[:,:,:3],v['normal'][:,:3]))
    skull=(j[6]+j[7])*.5
    face=np.flatnonzero((q[:,2]>skull[2]-14)&(np.abs(q[:,1])<17))
    local=q[face]-skull+(head[1][2]+head[1][3])*.5
    pts=local-(head[1][2]+head[1][3])*.5
    region=np.zeros(len(local),'u1')
    tissue=(v['normal'][face,3]==3)
    region[tissue&(np.abs(pts[:,2])<2.4)&(np.abs(pts[:,1])<5.5)]=1
    mouth=tissue&(pts[:,2]<-3.5)&(pts[:,2]>-10)&(np.abs(pts[:,1])<3.8)
    region[mouth]=2
    rgb=v['tint'][face,:3].astype(float)
    region[mouth&(rgb[:,0]>1.48*rgb[:,1])]=3
    b=pack(len(v),len(face))+raw(binding,'f4')+match(q,trees)+raw(face,'u2')+match(local,head[2],region)
    write(out/(file.name+'g'),b'NRB4',b)
    return q,normal,tri,tex,v,skull

def portrait(q,normal,tri,texture,v,skull):
    # Single-pass orthographic raster of the actual clothed cast at the reference pose.
    # The resulting atlas is rendered once, not 111 SceneCapture actors at startup.
    W,H=288,360
    turn=-.235
    d=np.array([math.cos(turn),math.sin(turn),0.])
    across=np.array([d[1],-d[0],0.])
    x=(q-skull)@across*(W/44.)+W*.5
    y=(skull[2]-q[:,2])*(W/44.)+H*.30
    z=(q-skull)@d
    coords=np.stack((x,y),1)
    out=np.zeros((W*H,4),'u1')
    depth=np.full(W*H,-10000.)
    a,b,c=coords[tri].transpose(1,0,2)
    lx=np.maximum(np.floor(np.minimum(np.minimum(a,b),c)).astype(int),0)
    rx=np.minimum(np.ceil(np.maximum(np.maximum(a,b),c)).astype(int),[W,H])
    wh=np.maximum(rx-lx,0);area=wh.prod(1)
    flat=np.flatnonzero(area)
    uv=v['uv']*np.array([2047.,1023.])/65535.
    key=unit(np.array([1.,.58,.72]))
    for i in range(0,len(flat),700):
        t=flat[i:i+700]
        span=area[t];ids=np.repeat(t,span)
        k=np.arange(len(ids))-(np.cumsum(area)[ids]-area[ids]-area[:t[0]].sum())
        u=lx[ids,0]+k%wh[ids,0];h=lx[ids,1]+k//wh[ids,0]
        p=np.stack((u+.5,h+.5),1)-a[ids];v1=b[ids]-a[ids];v2=c[ids]-a[ids]
        def cross(m,n):return m[:,0]*n[:,1]-m[:,1]*n[:,0]
        det=cross(v1,v2)+1e-13
        alpha=cross(p,v2)/det;beta=cross(v1,p)/det
        valid=(alpha>=0)&(beta>=0)&(alpha+beta<=1)
        if not valid.any():continue
        index=(h*W+u)[valid];weight=np.stack((1.-alpha-beta,alpha,beta),1)[valid]
        ii=tri[ids[valid]];front=(weight*z[ii]).sum(1)
        np.maximum.at(depth,index,front)
        hit=front>=depth[index]
        if not hit.any():continue
        def interp(buf):return np.einsum('ij,ijk->ik',weight[hit],buf[ii[hit]])
        tx,ty=np.rint(interp(uv)).astype(int).T
        n=unit(interp(normal))
        col=texture[ty,tx,:3].astype(float)
        factor=np.sqrt(.55+.96*np.maximum(n@key,0.)+.17*np.maximum(n[:,2],0.))
        rim=np.clip(1.-np.abs(n@d),0,1)**4
        col=col*factor[:,None]+rim[:,None]*[17,11,5]
        out[index[hit],:3]=np.clip(col,0,255);out[index[hit],3]=255
    # Downsample coverage and unpremultiply for transparent Slate brushes.
    a=out.reshape(H//2,2,W//2,2,4).astype(float).mean((1,3))
    a[:,:,:3]*=255./np.maximum(1,a[:,:,3:4])
    return np.clip(np.rint(a),0,255).astype('u1')

def main():
    from argparse import ArgumentParser
    ap=ArgumentParser()
    ap.add_argument('sources',type=Path)
    ap.add_argument('people',type=Path)
    ap.add_argument('dest',type=Path)
    a=ap.parse_args()
    dest=a.dest;dest.mkdir(parents=True,exist_ok=True)
    full=data(a.sources/'gnm_body_data.js')
    face=data(a.sources/'gnm_data.js')
    db=table(full,dest,True);dh=table(face,dest,False)
    # GNM Head and Body have separate PCA bases. Warp the skin and oral cavity by
    # the matching region of the standalone head when using those sliders.
    q,j,trees=db
    top=np.flatnonzero(q[:,2]>j[4,2]+2.)
    hq=q[top]-j[6:8].mean(0)+dh[1][2:4].mean(0)
    ids=array(full['innerRemap'],'u2');reg=np.zeros(len(q),'u1')
    reg[ids]=np.take([0,1,1,1,2,2,3],array(full['innerRegion'],'u1'))
    write(dest/'bridge.nrg',b'NRG5',pack(len(top))+raw(top,'u2')+match(hq,dh[2],reg[top]))
    for kind,img in (('body',Image.open(a.sources/'edgeflow_body_4k.png')),
                     ('head',Image.open(io.BytesIO(base64.b64decode(face['edgeflowTextureDataUrl'].split(',')[1]))))):
        grid=np.asarray(img.convert('L').resize((2048,2048),Image.Resampling.LANCZOS))
        write(dest/(kind+'.weave'),b'NRG6',grid.tobytes())
    board=np.zeros((180*10,144*12,4),'u1')
    for i,source in enumerate(sorted(a.people.glob('???.nra'))):
        number=int(source.stem)
        if not 0<=number<111:continue
        q,n,f,t,v,s=convert(source,dest,db,dh)
        convert(source.with_suffix('.nrl'),dest,db,dh)
        x,y=number%12*144,number//12*180
        board[y:y+180,x:x+144]=portrait(q,n,f,t,v,s)
        if i%10==0:print(source.stem,flush=True)
    write(dest/'people.atlas',b'NRA4',board.tobytes())
    (dest/'sources.txt').write_text(
        'Google GNM Body v4.0 and GNM Head interactive samples, converted to Night Relay runtime buffers.\n'
        'https://google.github.io/GNM/body/  https://google.github.io/GNM/head/\n'
        'Microsoft Rocketbox, retargeting and local thumbnails. See accompanying credits and licences in living-479/people.\n'
        +'\n'.join(f'{f.name}  {hashlib.sha256(f.read_bytes()).hexdigest()}' for f in
          [a.sources/'gnm_body_data.js',a.sources/'gnm_data.js',a.sources/'edgeflow_body_4k.png']),encoding='utf8')
if __name__=='__main__':main()
