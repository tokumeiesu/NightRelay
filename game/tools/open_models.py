"""CityGML/CityJSON, 3D Tiles and locally georeferenced authored models."""
from __future__ import annotations
import gzip,base64,io,json,struct,math,re,hashlib,os
from collections import defaultdict
from pathlib import Path
from urllib.parse import urljoin,urlsplit
import numpy as np
from open_tile import lod_number,mesh_face,transformer,clean,numeric
from shapely import Point,Polygon
from defusedxml.ElementTree import iterparse
from PIL import Image
ROLES={'Room':'interiors','BuildingRoom':'interiors','BuildingStorey':'interiors','Storey':'interiors',
    'BuildingUnit':'interiors','BuildingFurniture':'interiors','BuildingConstructiveElement':'interiors',
    'Building':'buildings','BuildingPart':'buildings','BuildingInstallation':'buildings','Road':'roads',
    'Railway':'rail','RailwayTrack':'rail','Bridge':'bridges','Tunnel':'tunnels','CityFurniture':'furniture',
    'SolitaryVegetationObject':'vegetation','PlantCover':'vegetation','LandUse':'land','WaterBody':'water',
    'ReliefFeature':'terrain','TINRelief':'terrain','TransportationComplex':'roads','GenericCityObject':'furniture'}
def polygons(data):
    if not isinstance(data,list) or not data:return
    if isinstance(data[0],list) and data[0] and isinstance(data[0][0],int):
        yield data;return
    for q in data:yield from polygons(q)
def surfaces(tile,items,uid,attrs,role,detail):
    vertices=[];indices=[];v=[];t=[];offset=0;count=0
    for rings in items:
        try:tri=mesh_face(rings)
        except (ValueError,IndexError,TypeError):continue
        if not tri:continue
        xy,ids=tri;v.append(xy);t.append(ids+offset)
        offset+=len(xy);count+=len(ids)
        if offset>1050000 or count>350000:return
        # Retain contiguous pages, not hundreds of thousands of tiny array
        # objects, while collecting a multi-surface or a detailed station.
        if len(v)>=2048:
            vertices.append(np.vstack(v));indices.append(np.vstack(t));v.clear();t.clear()
    if v:vertices.append(np.vstack(v));indices.append(np.vstack(t))
    if indices:
        tile.model(vertices[0] if len(vertices)==1 else np.vstack(vertices),
                   indices[0] if len(indices)==1 else np.vstack(indices),uid,attrs,role,detail)
def crs_name(name):
    if not name:return None
    if isinstance(name,dict):name=name.get('uri') or name.get('href')
    if not name:return None
    m=re.search(r'(?i)EPSG.*?([0-9]{4,6})\s*$',str(name))
    return 'EPSG:'+m[1] if m else name
def cityjson(tile,d,opt,header=None):
    meta=header or d
    tx=d.get('transform') or meta.get('transform') or {}
    nodes=d.get('CityObjects',{})
    crs=opt.get('crs') or crs_name(meta.get('metadata',{}).get('referenceSystem')) or crs_name(meta.get('referenceSystem'))
    if not crs or not d.get('vertices'):return
    v=np.array(d['vertices'],dtype='f8')*tx.get('scale',[1.,1.,1.])+tx.get('translate',[0.,0.,0.])
    v=tile.project(v,crs,opt)
    key=tile.cursor('city-node')
    start=tile.resume(key)
    for index,(uid,node) in enumerate(nodes.items()):
        if index<start:continue
        if tile.expired():
            tile.advance(key,index);return
        if not isinstance(node,dict) or node.get('type') not in ROLES:continue
        groups=defaultdict(list)
        for g in node.get('geometry',[]):
            if 'boundaries' in g:groups[lod_number(g.get('lod',opt.get('lod',1)))].append(g)
        attrs=node.get('attributes',{}) or {}
        for parent in node.get('parents',[]):
            attrs={**(nodes.get(parent,{}).get('attributes') or {}),**attrs}
        for lod in sorted(groups,reverse=True):
            before=sum(tile.by_source.values())
            def faces():
                for g in groups[lod]:
                    for rings in polygons(g['boundaries']):
                        if len(rings)>2048 or any(min(r,default=-1)<0 or max(r,default=len(v))>=len(v) for r in rings):continue
                        yield [v[r] for r in rings]
            surfaces(tile,faces(),uid,attrs,ROLES[node['type']],lod)
            if sum(tile.by_source.values())>before:break
    tile.advance(key,0)

def tag(n):return n.tag.split('}')[-1]
def gml(tile,file,opt):
    from rasterio.warp import transform_bounds
    crs=crs_name(opt.get('crs'));active=None
    key=tile.cursor('citygml-object');start=tile.resume(key);index=0
    fast_box=None
    if crs and opt.get('axis')!='yx' and float(opt.get('scale',1))==1. and 'origin' not in opt and str(crs) not in ('EPSG:6697','EPSG:6668','EPSG:4326','EPSG:4979','EPSG:4612'):
        try:
            fb=transform_bounds('EPSG:4326',crs,*tile.bounds,densify_pts=5)
            pad=max(400.,tile.size*0.75)
            fast_box=(fb[0]-pad,fb[1]-pad,fb[2]+pad,fb[3]+pad)
        except Exception:fast_box=None
    def outside_fast_box(x):
        if fast_box is None:return False
        for node in x.iter():
            t=tag(node)
            if t not in ('posList','coordinates','pos') or not node.text:continue
            ref=crs_name(node.get('srsName')) or crs
            if ref!=crs:return False
            a=np.fromstring(node.text.replace(',',' '),sep=' ',count=3)
            if len(a)<2 or not np.isfinite(a[:2]).all():return False
            return bool(a[0]<fast_box[0] or a[0]>fast_box[2] or a[1]<fast_box[1] or a[1]>fast_box[3])
        return False
    # Resolve local fragment references only. Room shells and lower LODs
    # often refer to the same GML surfaces in a different part of a building.
    def ident(node):
        return next((v for k,v in node.attrib.items() if k.endswith('}id') or k=='id'),None)
    def read_object(x,role,lookup,attrs,owner):
        if outside_fast_box(x):return
        groups=defaultdict(list);used=set()
        uid=ident(x) or owner
        def visit(node,level,depth):
            if depth>80:return
            name=tag(node)
            if node is not x and ROLES.get(name)=='interiors':return
            if name in ('measuredHeight','storeysAboveGround','roofType','function','name') and node.text:
                attrs.setdefault(name,node.text.strip())
            if name.lower().startswith('lod'):level=lod_number(name)
            if name in ('Triangle','Polygon','PolygonPatch'):
                token=(id(node),level)
                if token not in used:
                    groups[level].append(node);used.add(token)
                return
            for k,ref in node.attrib.items():
                if k.endswith('}href') and ref.startswith('#') and ref[1:] in lookup:
                    token=('ref',ref,level)
                    if token not in used:
                        used.add(token);visit(lookup[ref[1:]],level,depth+1)
            for child in node:visit(child,level,depth+1)
        visit(x,lod_number(opt.get('lod',tile.detail or (4 if role=='interiors' else 1))),0)
        for lod in sorted(groups,reverse=True):
            before=tile.by_source.get(tile.source,0)
            def faces():
                for p in groups[lod]:
                    rings=[]
                    linear=[r for r in p.iter() if tag(r)=='LinearRing']
                    for ring in linear or [r for r in p.iter() if tag(r)=='Ring']:
                        seq=[];ref=opt.get('crs') or crs_name(ring.get('srsName')) or crs_name(p.get('srsName')) or crs
                        for coords in ring.iter():
                            if tag(coords) not in ('posList','coordinates','pos') or not coords.text:continue
                            if not opt.get('crs') and coords.get('srsName'):ref=crs_name(coords.get('srsName'))
                            a=np.fromstring(coords.text.replace(',',' '),sep=' ')
                            dim=int(coords.get('srsDimension',ring.get('srsDimension',p.get('srsDimension',3 if len(a)%3==0 else 2))))
                            if dim in (2,3) and len(a)%dim==0:seq.extend(a.reshape(-1,dim))
                        if len(seq)<3 or not ref:continue
                        axis=opt.get('axis')
                        if not axis and str(ref) in ('EPSG:6697','EPSG:6668','EPSG:4326','EPSG:4979','EPSG:4612'):
                            if abs(seq[0][0])<90 and (abs(seq[0][1])>90 or tile.south-.1<=seq[0][0]<=tile.north+.1):axis='yx'
                        try:v=tile.project(seq,ref,dict(opt,axis=axis))
                        except Exception:continue
                        rings.append(v)
                    if not rings:continue
                    if lod==0 and role=='buildings':
                        tile.building(Polygon(rings[0][:,:2],[r[:,:2] for r in rings[1:]]),uid,attrs,attrs.get('measuredHeight'),lod)
                    else:yield rings
            surfaces(tile,faces(),uid,attrs,role,lod)
            if tile.by_source.get(tile.source,0)>before:break
    context=iterparse(file,events=('start','end'));root=None
    for ev,x in context:
        kind=tag(x)
        if ev=='start':
            if root is None:root=x
            if not crs and x.get('srsName'):crs=crs_name(x.get('srsName'))
            if active is None and kind in ROLES:active=x
            continue
        if active is None:
            x.clear()
            if root is not None and kind in ('cityObjectMember','featureMember','member'):root.clear()
            continue
        if x is not active:continue
        active=None
        if index<start:
            index+=1;x.clear();continue
        if tile.expired():tile.advance(key,index);return
        role=ROLES[kind]
        lookup={ident(p):p for p in x.iter() if ident(p)}
        read_object(x,role,lookup,{},ident(x) or str(index))
        if role=='buildings':
            # Record genuine rooms independently. They cannot replace the
            # external building in the footprint selection pass.
            for j,child in enumerate(x.iter()):
                if tag(child) not in ('Room','BuildingRoom','BuildingStorey','BuildingUnit','Storey'):continue
                read_object(child,'interiors',lookup,{},f'{ident(x) or index}-room-{j}')
        index+=1;x.clear()
    tile.advance(key,0)

def matrix(values=None):
    return np.array(values,dtype='f8').reshape(4,4).T if values is not None else np.eye(4)
def node_matrix(node):
    if 'matrix' in node:return matrix(node['matrix'])
    out=np.eye(4);x,y,z,w=node.get('rotation',[0,0,0,1])
    out[:3,:3]=np.array([[1-2*y*y-2*z*z,2*x*y-2*z*w,2*x*z+2*y*w],
        [2*x*y+2*z*w,1-2*x*x-2*z*z,2*y*z-2*x*w],
        [2*x*z-2*y*w,2*y*z+2*x*w,1-2*x*x-2*y*y]])*node.get('scale',[1,1,1])
    out[:3,3]=node.get('translation',[0,0,0])
    return out
def apply(pts,m):
    return np.asarray(pts,dtype='f8')@m[:3,:3].T+m[:3,3]
def distance(tile,bound,m):
    if not bound:return 0.
    if 'region' in bound:
        w,s,e,n=map(math.degrees,bound['region'][:4])
        if not tile.intersects([w,s,e,n]):return math.inf
        return math.dist(tile.to_local((w+e)/2,(s+n)/2),tile.focus)
    if 'box' in bound:
        a=np.array(bound['box']).reshape((4,3))
        mid=apply(a[:1],m)[0];r=np.linalg.norm(a[1:]@m[:3,:3].T)
    elif 'sphere' in bound:
        a=bound['sphere'];mid=apply([a[:3]],m)[0];r=a[3]*np.linalg.norm(m[:3,:3],axis=0).max()
    else:return 0.
    if np.linalg.norm(mid)<1.e6 or r>300000:return 0.
    lon,lat,_=transformer('EPSG:4978').transform(*mid)
    if abs(lat)>=89:return math.inf
    p=tile.to_local(lon,lat)
    if max(map(abs,p))>tile.half+r*1.18:return math.inf
    return math.dist(p,tile.focus)
def split_glb(raw):
    batch={};rtc=np.zeros(3)
    if raw[:4]==b'b3dm':
        version,total,fl,fb,bl,bb=struct.unpack_from('<6I',raw,4)
        if version!=1 or total>len(raw):raise ValueError('b3dm header')
        f=json.loads(raw[28:28+fl]) if fl else {}
        off=28+fl+fb
        batch=json.loads(raw[off:off+bl]) if bl else {}
        rtc=np.array(f.get('RTC_CENTER',[0.,0.,0.]),dtype='f8')
        raw=raw[off+bl+bb:total]
    if raw[:4]!=b'glTF':raise ValueError('not GLB')
    version,total=struct.unpack_from('<II',raw,4)
    if version!=2 or total>len(raw):raise ValueError('glTF version')
    cur=12;doc=None;binary=None
    while cur+8<=total:
        size,what=struct.unpack_from('<I4s',raw,cur);cur+=8
        if size>total-cur:raise ValueError('bad glb chunk')
        if what==b'JSON':doc=json.loads(raw[cur:cur+size].rstrip(b'\x00 '))
        if what==b'BIN\0':binary=memoryview(raw)[cur:cur+size]
        cur+=size
    if not doc or binary is None:raise ValueError('external glTF buffer')
    return doc,binary,batch,rtc
def glb(tile,raw,source_id,role,lod,transform=None,opts=None,up='Y'):
    opts=opts or {}
    doc,binary,batch,rtc=split_glb(raw)
    if not isinstance(batch,dict):batch={}
    m=matrix() if transform is None else transform.copy()
    rtc+=np.asarray(doc.get('extensions',{}).get('CESIUM_RTC',{}).get('center',[0,0,0]))
    trans=np.eye(4);trans[:3,3]=rtc
    if up=='Y':trans[:3,:3]=[[1,0,0],[0,0,-1],[0,1,0]]
    elif up=='X':trans[:3,:3]=[[0,0,-1],[0,1,0],[1,0,0]]
    m=m@trans
    def chunk(i):
        view=doc['bufferViews'][i];start=view.get('byteOffset',0);end=start+view['byteLength']
        if view.get('buffer',0)!=0 or not 0<=start<=end<=len(binary):raise ValueError('bufferView')
        return binary[start:end]
    def accessor(i):
        a=doc['accessors'][i]
        dtype=np.dtype({5120:'i1',5121:'u1',5122:'<i2',5123:'<u2',5125:'<u4',5126:'<f4'}[a['componentType']])
        count=a['count'];cols={'SCALAR':1,'VEC2':2,'VEC3':3,'VEC4':4}[a['type']]
        if count<1 or count>8500000:raise ValueError('accessor size')
        step=doc['bufferViews'][a['bufferView']].get('byteStride',cols*dtype.itemsize)
        return np.ndarray((count,cols),dtype,chunk(a['bufferView']),a.get('byteOffset',0),strides=(step,dtype.itemsize))
    tables=doc.get('extensions',{}).get('EXT_structural_metadata',{}).get('propertyTables',[])
    if tables:
        table=tables[0]
        for k,p in (table.get('properties') or {}).items():
            if not isinstance(p,dict) or 'stringOffsets' not in p or 'values' not in p or k not in ('id','gml_id','gml:id','name','bldg:storeysAboveGround','identifier'):continue
            offsets=np.frombuffer(chunk(p['stringOffsets']),dtype={'UINT8':'u1','UINT16':'<u2','UINT32':'<u4','UINT64':'<u8'}.get(p.get('stringOffsetType'),'<u4'))
            val=chunk(p['values'])
            if len(offsets)<60000:batch[k]=[bytes(val[int(a):int(b)]).decode('utf8','ignore') for a,b in zip(offsets,offsets[1:])]
    samples={};tex_assets={};pieces=defaultdict(list)
    quality=os.getenv('NIGHTRELAY_QUALITY','medium').strip().lower()
    if quality=='lite':tex_max,tex_q,tex_cap=0,0,0
    elif quality=='high':tex_max,tex_q,tex_cap=1024,84,768*1024
    else:tex_max,tex_q,tex_cap=512,72,256*1024
    def prepare_texture(prim,u):
        mat=doc.get('materials',[])[prim['material']].get('pbrMetallicRoughness',{})
        ref=mat.get('baseColorTexture')
        if ref and u is not None:
            i=doc['textures'][ref['index']]['source']
            if i not in samples:
                f=Image.open(io.BytesIO(chunk(doc['images'][i]['bufferView'])))
                if f.width*f.height>25000000 or len(samples)>=48:return None,None
                if tex_max<=0:
                    f.thumbnail((128,128))
                    samples[i]=np.asarray(f.convert('RGB'))
                    return samples[i],None
                f.thumbnail((tex_max,tex_max))
                rgb_img=f.convert('RGB')
                samples[i]=np.asarray(rgb_img)
                buf=io.BytesIO()
                rgb_img.save(buf,format='JPEG',quality=tex_q,optimize=True)
                raw_jpg=buf.getvalue()
                if 0<len(raw_jpg)<=tex_cap:
                    th=hashlib.sha256(raw_jpg).hexdigest()
                    tex_assets[i]=th
                    if th not in tile.textures:tile.textures[th]=raw_jpg
            return samples[i],tex_assets.get(i)
        return None,None
    def texture(prim,u,tris):
        mat=doc.get('materials',[])[prim['material']].get('pbrMetallicRoughness',{})
        img,th=prepare_texture(prim,u)
        if img is not None and u is not None:
            h,w=img.shape[:2]
            uv_f=np.asarray(u,dtype='f8')
            if u.dtype.kind=='u':uv_f=uv_f/np.iinfo(u.dtype).max
            uv=uv_f[tris].mean(axis=1)
            return img[(uv[:,1]*h).astype(int)%h,(uv[:,0]*w).astype(int)%w],th
        if 'baseColorFactor' in mat and min(mat['baseColorFactor'][:3])<.96:
            return np.tile((np.clip(mat['baseColorFactor'][:3],0.,1.)**.45*255).astype('u1'),(len(tris),1)),None
        return None,None
    def walk(index,parent,chain):
        if len(chain)>32 or index in chain or tile.expired():return
        node=doc['nodes'][index];here=parent@node_matrix(node)
        for ix in node.get('children',[]):walk(ix,here,chain+(index,))
        if 'mesh' not in node:return
        for p in doc['meshes'][node['mesh']]['primitives']:
            if p.get('mode',4)!=4:continue
            ext=p.get('extensions',{}).get('KHR_draco_mesh_compression')
            if ext:
                import DracoPy
                mesh=DracoPy.decode(bytes(chunk(ext['bufferView'])))
                arr={k:mesh.get_attribute_by_unique_id(q)['data'] for k,q in ext['attributes'].items()}
                pos=mesh.points;tri=mesh.faces.reshape(-1,3)
            else:
                arr={key:accessor(i) for key,i in p['attributes'].items() if key in ('POSITION','_BATCHID','BATCHID','_FEATURE_ID_0','COLOR_0','TEXCOORD_0')}
                pos=arr['POSITION'];tri=(accessor(p['indices']) if 'indices' in p else np.arange(len(pos))).reshape(-1,3)
            if len(tri)>1700000 or not len(tri) or tri.min()<0 or tri.max()>=len(pos):continue
            xyz=tile.project(apply(pos,here),opts.get('crs','EPSG:4978'),opts)
            ids=next((np.asarray(arr[k]).ravel() for k in ('_BATCHID','BATCHID','_FEATURE_ID_0') if k in arr),None)
            rgb=None;th=None;uv_src=None
            if 'TEXCOORD_0' in arr:
                uv_raw=np.asarray(arr['TEXCOORD_0'])
                if uv_raw.ndim==2 and uv_raw.shape[1]>=2 and len(uv_raw)==len(pos):
                    uv_src=uv_raw[:,:2].astype('f4')
                    if uv_raw.dtype.kind=='u':uv_src=uv_src/float(np.iinfo(uv_raw.dtype).max)
            if 'COLOR_0' in arr:
                c=np.asarray(arr['COLOR_0'])[:,:3];f=np.iinfo(c.dtype).max if c.dtype.kind=='u' else 1.
                rgb=(np.clip(c[tri].mean(1)/f,0.,1.)**.45*255).astype('u1')
            elif 'material' in p:
                try:rgb,th=texture(p,arr.get('TEXCOORD_0'),tri)
                except (KeyError,IndexError,ValueError,OSError):pass
            part_id=ids[tri[:,0]].astype('i8') if ids is not None else np.full(len(tri),-index-1)
            order=np.argsort(part_id,kind='stable')
            for group in np.split(order,np.nonzero(np.diff(part_id[order]))[0]+1):
                if len(pieces)>50000 or tile.expired():return
                points,faces=np.unique(tri[group].ravel(),return_inverse=True)
                local=xyz[points];lo=local.min(0);hi=local.max(0)
                if (lo[:2]>tile.half).any() or (hi[:2]<-tile.half).any():continue
                sub_uv=uv_src[points] if (th and uv_src is not None) else None
                pieces[int(part_id[group[0]])].append((local,faces.reshape(-1,3),None if rgb is None else rgb[group],sub_uv,th if sub_uv is not None else None))
    scenes=doc.get('scenes')
    roots=scenes[doc.get('scene',0)]['nodes'] if scenes else sorted(set(range(len(doc['nodes'])))-{k for n in doc['nodes'] for k in n.get('children',[])})
    for root in roots:walk(root,m,())
    for k,items in pieces.items():
        if tile.expired():break
        def attr(*keys):
            for key in keys:
                seq=batch.get(key)
                if isinstance(seq,list) and 0<=k<len(seq) and seq[k] is not None:return seq[k]
        uid=attr('gml_id','gml:id','id','identifier','EGID') or f'{source_id}.{k}'
        attrs={'name':attr('gml:name','name'),'floors':attr('bldg:storeysAboveGround','storeysAboveGround')}
        vs=[];tri=[];col=[];uvs=[];tri_tex=[];tex_list=[];tex_ids={};has_any_tex=False;start=0
        for v,ix,colors,uv_part,th in items:
            vs.append(v);tri.append(ix+start);start+=len(v)
            col.append(colors if colors is not None else np.zeros((len(ix),3),'u1'))
            if uv_part is not None and th:
                has_any_tex=True
                if th not in tex_ids:tex_ids[th]=len(tex_list);tex_list.append(th)
                uvs.append(uv_part.astype('f4'))
                tri_tex.append(np.full(len(ix),tex_ids[th],dtype='i4'))
            else:
                uvs.append(np.zeros((len(v),2),dtype='f4'))
                tri_tex.append(np.full(len(ix),-1,dtype='i4'))
        if has_any_tex:
            tile.model(np.vstack(vs),np.vstack(tri),uid,attrs,role,lod,np.vstack(col),np.vstack(uvs),np.concatenate(tri_tex),tex_list)
        else:
            tile.model(np.vstack(vs),np.vstack(tri),uid,attrs,role,lod,np.vstack(col))

def tileset(tile,url,fetch,role,lod,limit=12,opts=None):
    """Resolve descendants before ancestors. REPLACE parents are used
    only for missing leaf coverage, never as duplicate façade layers."""
    seen=set();jobs=[];manifests=0;nodes=0
    def doc(path,m,level=0,rank=0):
        nonlocal manifests
        if path in seen or level>9:return
        if tile.expired():tile.incomplete=True;return
        if manifests>=18:return
        seen.add(path);manifests+=1
        blob=fetch(path,16777216,True)
        if blob[:2]==b'\x1f\x8b':
            with gzip.GzipFile(fileobj=io.BytesIO(blob)) as f:blob=f.read(20<<20)
        data=json.loads(blob)
        up=data.get('asset',{}).get('gltfUpAxis','Y')
        def visit(row,parent,depth,inherited='REPLACE'):
            refine=str(row.get('refine',inherited)).upper()
            nonlocal nodes
            nodes+=1
            if tile.expired():tile.incomplete=True;return
            if nodes>70000 or depth>40:return
            mat=parent@matrix(row.get('transform'))
            if not np.isfinite(mat).all():return
            d=distance(tile,row.get('boundingVolume'),mat)
            if not math.isfinite(d):return
            if 'implicitTiling' in row or '3DTILES_implicit_tiling' in row.get('extensions',{}):
                from open_implicit import walk
                for ancestor,dist,err,dst in walk(tile,row,mat,path,fetch,distance):
                    jobs.append((ancestor,dist,err,dst,mat,up))
                return
            children=row.get('children',[])
            for child in sorted(children,key=lambda c:distance(tile,c.get('boundingVolume'),mat@matrix(c.get('transform')))):
                visit(child,mat,depth+1,refine)
            for content in row.get('contents') or [row.get('content') or {}]:
                rel=content.get('uri') or content.get('url')
                if not rel or '{' in rel:continue
                dst=urljoin(path,rel)
                dist=distance(tile,content['boundingVolume'],mat) if content.get('boundingVolume') else d
                if not math.isfinite(dist):continue
                if urlsplit(dst).path.lower().endswith('.json'):
                    try:doc(dst,mat,level+1,depth+1)
                    except Exception as e:tile.note(e)
                elif urlsplit(dst).path.lower().endswith(('.b3dm','.glb')):
                    jobs.append((bool(row.get('children')) and refine!='ADD',dist,float(row.get('geometricError',0)),dst,mat,up))
        visit(data['root'],m,rank)
    doc(url,np.eye(4))
    used=0;completed=set()
    for parent,d,err,dst,mat,axis in sorted(jobs,key=lambda v:(v[0],v[2],v[1],v[3])):
        key=tile.checkpoint('tiles',role,lod,dst,np.round(mat,8).tolist())
        if key in completed or tile.progress.get(key):continue
        if tile.expired() or used>=limit:
            tile.incomplete=True;break
        try:
            raw=fetch(dst,33554432,False)
            if raw[:2]==b'\x1f\x8b':
                with gzip.GzipFile(fileobj=io.BytesIO(raw)) as z:raw=z.read(33554432)
            tile.geometric_error=max(0.,err) if math.isfinite(err) else None
            tile.ancestor=bool(parent)
            glb(tile,raw,hashlib.sha1(dst.encode()).hexdigest()[:15],role,lod,mat,opts,axis)
            used+=1;completed.add(key)
            if not tile.expired():tile.progress[key]=True
            else:tile.incomplete=True
        except Exception as e:tile.note(e)
        finally:
            tile.geometric_error=None;tile.ancestor=False
