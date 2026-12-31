import DracoPy as draco
import json, struct, sys, math
import numpy as np
from shapely import Polygon, union_all

# Decode only the supported PLATEAU LOD1 layout. The roof boundary is the
# footprint of a vertical extrusion. Do not fill courtyards or infer heights.
def decode(b, x, y):
    if b[:4] != b'b3dm' or struct.unpack_from('<II',b,4)!=(1,len(b)):
        raise ValueError('b3dm')
    f,fb,t,tb=struct.unpack_from('<4I',b,12)
    offset=28+f+fb
    data=json.loads(b[offset:offset+t])
    ids,heights=data['gml_id'],data['bldg:measuredHeight']
    i=offset+t+tb
    if b[i:i+4]!=b'glTF' or struct.unpack_from('<I',b,i+4)[0]!=2:
        raise ValueError('GLB')
    n=struct.unpack_from('<I',b,i+12)[0]
    gltf=json.loads(b[i+20:i+20+n])
    rtc=gltf['extensions']['CESIUM_RTC']['center']
    if len(gltf['nodes'])!=1 or gltf['nodes'][0]!={'mesh':0}:
        raise ValueError('unsupported transform')
    lat=math.atan(math.sinh(math.pi*(1-2*(y+.5)/16384)))
    scale=40075016.68557849*math.cos(lat)/16384
    parts={}
    for prim in gltf['meshes'][0]['primitives']:
        ext=prim['extensions']['KHR_draco_mesh_compression']
        view=gltf['bufferViews'][ext['bufferView']]
        start=i+28+n+view.get('byteOffset',0)
        mesh=draco.decode(b[start:start+view['byteLength']])
        batch=mesh.get_attribute_by_unique_id(ext['attributes']['_BATCHID'])['data'].ravel()
        # glTF Y-up to ECEF Z-up. Add RTC in double precision before projection.
        xyz=mesh.points[:,[0,2,1]]*[1.,-1.,1.]+rtc
        X,Y,Z=xyz.T
        rho=np.hypot(X,Y)
        phi=np.arctan2(Z,rho*.99330562000986)
        for _ in range(3):
            sin=np.sin(phi)
            phi=np.arctan2(Z+42697.67270718*sin/np.sqrt(1-.00669437999014*sin*sin),rho)
        uv=np.column_stack(((np.arctan2(Y,X)/(2*np.pi)+.5)*16384-x-.5,
                            (.5-np.arcsinh(np.tan(phi))/(2*np.pi))*16384-y-.5))*scale
        faces=mesh.faces
        a,c,d=xyz[faces].transpose(1,0,2)
        normal=np.cross(c-a,d-a)
        up=np.einsum('ij,j->i',normal,np.array(rtc)/np.linalg.norm(rtc))
        for tri in faces[(up>.001)&(up>.97*np.linalg.norm(normal,axis=1))]:
            k=int(batch[tri[0]])
            if k<0 or k>=len(ids) or not np.all(batch[tri]==k):continue
            parts.setdefault(k,[]).append(Polygon(uv[tri]))
    rows=[]
    for k,polys in parts.items():
        h=heights[k]
        if not isinstance(h,(float,int)) or not 1<=h<=1000 or not isinstance(ids[k],str):continue
        p=union_all(polys,grid_size=.01).simplify(.035,preserve_topology=True)
        if p.geom_type!='Polygon' or p.interiors or not p.is_valid or p.area<1:continue
        ring=np.round(np.asarray(p.exterior.coords)[:-1],2)
        if not 3<=len(ring)<=256 or not np.all(np.abs(ring.mean(axis=0))<scale/2):continue
        if not p.exterior.is_ccw:ring=ring[::-1]
        floors=data.get('bldg:storeysAboveGround')
        rows.append([ids[k],h,ring.tolist(),floors[k] if isinstance(floors,list) and k<len(floors) else None])
    return rows

if __name__=='__main__':
    x,y=map(int,sys.argv[1:3])
    for path in sys.argv[3:]:
        try:
            with open(path,'rb') as fp:rows=decode(fp.read(16777217),x,y)
            print(json.dumps(rows,separators=(',',':'),allow_nan=False))
        except Exception as exc:
            print(str(exc)[:120],file=sys.stderr)
            print('null')
