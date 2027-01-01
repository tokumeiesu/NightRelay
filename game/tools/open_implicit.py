"""Bounded 3D Tiles 1.1 implicit quadtree and octree traversal."""
from __future__ import annotations
import json,math,struct,gzip,io
from urllib.parse import urljoin
import numpy as np
def manifest(blob,ref,fetch):
    if blob.startswith(b'subt'):
        magic,v,n,m=struct.unpack_from('<4sIQQ',blob)
        if v!=1 or n+m+24>len(blob) or n>5000000:raise ValueError('subtree header')
        info=json.loads(blob[24:24+n])
        payload=memoryview(blob)[24+n:24+n+m]
    else:
        info=json.loads(blob);payload=b''
    buffers=[]
    for row in info.get('buffers',[]):
        uri=row.get('uri')
        b=memoryview(fetch(urljoin(ref,uri),8<<20,True)) if uri else payload
        if len(b)<row.get('byteLength',0):raise ValueError('subtree buffer')
        buffers.append(b)
    def test(key,index,layer=0):
        val=info.get(key) or {}
        if isinstance(val,list):
            if layer>=len(val):return False
            val=val[layer]
        if 'constant' in val:return bool(val['constant'])
        i=val.get('bitstream',val.get('bufferView'))
        if i is None:return False
        view=info['bufferViews'][int(i)]
        arr=buffers[view.get('buffer',0)]
        offset=view.get('byteOffset',0);j=index//8
        return 0<=j<view['byteLength'] and offset+j<len(arr) and bool(arr[offset+j]&(1<<(index%8)))
    return test
def bounds(parent,k,octree):
    dx=k&1;dy=k>>1&1;dz=k>>2&1
    if 'region' in parent:
        w,s,e,n,l,h=parent['region'];x=(w+e)/2;y=(n+s)/2;z=(l+h)/2
        return dict(region=[x if dx else w,y if dy else s,e if dx else x,n if dy else y,
            z if octree and dz else l,h if not octree or dz else z])
    if 'box' in parent:
        a=np.array(parent['box'],dtype='f8').reshape(4,3)
        a[1:3]*=.5;a[0]+=a[1]*(dx*2-1)+a[2]*(dy*2-1)
        if octree:a[3]*=.5;a[0]+=a[3]*(dz*2-1)
        return dict(box=a.ravel().tolist())
    raise ValueError('implicit bounding volume')
def walk(tile,root,parent,ref,fetch,distance):
    spec=root.get('implicitTiling') or root.get('extensions',{}).get('3DTILES_implicit_tiling')
    template=spec['subtrees']['uri'];count=int(spec['subtreeLevels'])
    levels=int(spec.get('availableLevels',1+int(spec.get('maximumLevel',16))))
    if not 1<=count<=16 or not 1<=levels<=32:raise ValueError('implicit levels')
    octree=spec.get('subdivisionScheme')=='OCTREE';arity=8 if octree else 4
    layers=root.get('contents') or [root.get('content') or {}]
    if not any(v.get('uri') for v in layers):return
    seen=0;subtrees=0;files=0
    def visit(bound,level,x,y,z,test=None,row=0,morton=0):
        nonlocal seen,subtrees,files
        if level>=levels or tile.expired() or seen>12000 or files>=850:return
        seen+=1
        d=distance(tile,bound,parent)
        if not math.isfinite(d):return
        def path(name):
            for key,v in [('level',level),('x',x),('y',y),('z',z)]:name=name.replace('{'+key+'}',str(v))
            return urljoin(ref,name)
        if test is None or row==count:
            if test is not None and not test('childSubtreeAvailability',morton):return
            if subtrees>=40:return
            subtrees+=1
            p=path(template)
            try:
                data=fetch(p,10<<20,True)
                if data[:2]==b'\x1f\x8b':
                    with gzip.GzipFile(fileobj=io.BytesIO(data)) as f:data=f.read(12<<20)
                test=manifest(data,p,fetch)
            except Exception as exc:tile.note(exc);return
            row=morton=0
        index=(arity**row-1)//(arity-1)+morton
        if not test('tileAvailability',index):return
        if level+1<levels:
            children=[(k,bounds(bound,k,octree)) for k in range(arity)]
            for k,b in sorted(children,key=lambda t:distance(tile,t[1],parent)):
                yield from visit(b,level+1,x*2+(k&1),y*2+((k>>1)&1),z*2+((k>>2)&1),test,row+1,morton*arity+k)
        for i,t in enumerate(layers):
            if t.get('uri') and test('contentAvailability',index,i):
                files+=1
                yield (level+1<levels and root.get('refine')!='ADD',d,float(root.get('geometricError',0))/2**level,path(t['uri']))
    yield from visit(root['boundingVolume'],0,0,0,0)
