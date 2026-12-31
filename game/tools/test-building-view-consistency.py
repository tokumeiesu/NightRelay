"""Offline CPU checks for composite worker building geometry; not a UE framebuffer test.

Run without args for the production-worker synthetic fixture (NumPy, Pillow, Shapely,
rasterio and Node). Pass --scene and --atlas for a separately sourced real patch.
The optional --context file gives road corridors as {"roads":[[[u,v],[u,v],width_m]]}.
"""
import argparse
from copy import deepcopy
import hashlib
import json
import math
import os
from pathlib import Path
import subprocess
import sys
import tempfile
from dataclasses import dataclass
import numpy as np
from PIL import Image, ImageDraw
from shapely.geometry import LineString, Polygon
from shapely.ops import unary_union

TOOLS = Path(__file__).resolve().parent
ROOF, WALL = 1, 2
LIGHT = np.array([-.38, -.45, .81])
LIGHT /= np.linalg.norm(LIGHT)

@dataclass
class Face:
    xyz: np.ndarray
    uv: np.ndarray
    kind: int
    object_id: int
    color: np.ndarray
    finish: bool = False

def image_rgb(where):
    if where.is_file():
        with Image.open(where) as im:
            return np.array(im.convert('RGB'))
    pieces = [Image.open(where / f'{i}.jpg').convert('RGB') for i in range(4)]
    w,h = pieces[0].size
    assert all(im.size == (w,h) for im in pieces), 'Mismatched atlas tiles'
    atlas = Image.new('RGB',(2*w,2*h))
    for i,im in enumerate(pieces):
        atlas.paste(im,((i%2)*w,(i//2)*h))
    return np.array(atlas)

def rgb(paint,fallback):
    if isinstance(paint,str) and len(paint)==7 and paint[0]=='#':
        try: return np.array([int(paint[i:i+2],16) for i in (1,3,5)])
        except ValueError: pass
    return np.array(fallback)

def assembly(scene,span):
    """Reuse worker footprint, profile and cap. Flat ground is a view test datum."""
    assert scene.get('schema')==1 and scene.get('ready') is True
    faces,bounds,labels,estimates={}, {},{},set()
    for idx,b in enumerate(scene['buildings'],1):
        ring=np.asarray(b['ring'],dtype=float)
        height=float(b['height'])
        assert 3<=len(ring)<=32 and ring.shape==(len(ring),2) and np.isfinite(ring).all()
        assert math.isfinite(height) and 1<=height<=1000
        poly=Polygon(ring)
        assert poly.is_valid and poly.area>0, f'invalid footprint: {b.get("id",idx)}'
        bounds[idx]=poly
        label=b.get('id') or 'outline-'+hashlib.sha256(ring.tobytes()).hexdigest()[:12]
        labels[idx]=label
        if b.get('visualOnly'):estimates.add(idx)
        cap=[];sides=[]
        roof=b.get('roofMesh')
        rise=float((roof or {}).get('rise', b.get('pyramid') or 0))
        plane=height-rise
        assert math.isfinite(rise) and 0<=rise<height
        def add(points,kind,shade=None,wall_uv=None):
            p=np.asarray(points,dtype=float)
            assert p.shape==(3,3) and np.isfinite(p).all()
            xyz=p.copy()
            xyz[:,:2]*=span
            item=Face(xyz,p[:,:2].copy() if wall_uv is None else np.asarray(wall_uv),kind,idx,shade,wall_uv is not None)
            (cap if kind==ROOF else sides).append(item)
        if roof:
            for a in roof['faces']:
                add([(x,y,plane+z) for x,y,z in a],ROOF)
        elif rise:
            center=b['center']
            for i,a in enumerate(ring):
                q=ring[(i+1)%len(ring)]
                add([(*a,plane),(*q,plane),(*center,height)],ROOF)
        else:
            ti=np.asarray(b['triangles'])
            assert len(ti)==3*(len(ring)-2) and np.issubdtype(ti.dtype,np.integer)
            assert ((ti>=0)&(ti<len(ring))).all()
            for triplet in ti.reshape((-1,3)):
                add([(*ring[c],height) for c in triplet],ROOF)
        # Independent projected cap-vs-footprint polygon comparison.
        covered=unary_union([Polygon(f.uv) for f in cap if Polygon(f.uv).area>1e-10])
        mismatch=poly.symmetric_difference(covered).area/poly.area
        assert mismatch<2e-5, f'{label} roof/footprint mismatch: {mismatch}'
        for i,a in enumerate(ring):
            q=ring[(i+1)%len(ring)]
            profile=roof['profiles'][i] if roof else [[0,0],[1,0]]
            assert len(profile)>=2 and profile[0][0]==0 and profile[-1][0]==1
            edge=b.get('edgeColors',[])
            shade=rgb(edge[i] if i<len(edge) and edge[i] else b.get('facadeColor'),(156,145,135))
            slots=b.get('finishSlots',[])
            slot=slots[i] if i<len(slots) else None
            def finish_uv(*vectors):
                # Same atlas grid/guard pixels as NRSceneDetail::FinishUV.
                if not isinstance(slot,int) or not 0<=slot<2048:return None
                return [((slot%32*32+2.5+t*27)/1024,
                         (slot//32*16+2.5+(1-max(0,min(1,z/height)))*11)/1024) for t,z in vectors]
            for (p0,z0),(p1,z1) in zip(profile,profile[1:]):
                assert 0<=p0<p1<=1 and 0<=z0<=rise+1e-6 and 0<=z1<=rise+1e-6
                x=a+(q-a)*p0;y=a+(q-a)*p1
                add([(*x,0),(*y,0),(*y,plane+z1)],WALL,shade,finish_uv((p0,0),(p1,0),(p1,plane+z1)))
                add([(*x,0),(*y,plane+z1),(*x,plane+z0)],WALL,shade,finish_uv((p0,0),(p1,plane+z1),(p0,plane+z0)))
        faces[idx]=(cap,sides)
    return faces,bounds,labels,estimates

def camera(which,span,focus,street):
    x,y=np.asarray(focus)*span
    if which=='top':
        return np.array([span/2,span/2,span*2.]),np.eye(3)*np.array([[1],[1],[-1]]),True
    if which=='oblique':
        eye=np.array([x-span*.066,y+span*1.03,span*.97]);target=np.array([x,y,0])
    else:
        sx,sy=np.asarray(street)*span;eye=np.array([sx,sy,1.7]);target=np.array([x,y,max(4,span*.022)])
    forward=target-eye;forward/=np.linalg.norm(forward)
    right=np.cross(forward,[0,0,1.]);right/=np.linalg.norm(right)
    down=np.cross(forward,right)
    return eye,np.array((right,down,forward)),False

def plane_positive(pts,near=.12):
    out=[]
    for a,b in zip(pts,np.roll(pts,-1,axis=0)):
        if a[2]>=near:out.append(a)
        if (a[2]>=near)!=(b[2]>=near):out.append(a+(b-a)*(near-a[2])/(b[2]-a[2]))
    return out

def render(which,faces,atlas,span,focus,street,finish=None,n=560):
    eye,basis,ortho=camera(which,span,focus,street)
    depth=np.full((n,n),np.inf);ids=np.zeros((n,n),dtype=np.int32);kind=np.zeros((n,n),dtype=np.uint8)
    image=np.full((n,n,3),(188,208,227),dtype=np.uint8)
    raw=np.zeros_like(image)
    textured=np.zeros((n,n),dtype=bool)
    world=np.full((n,n,2),np.nan)
    def sample(uv,rgb=atlas):
        h,w=rgb.shape[:2]
        return rgb[np.clip(np.floor(uv[...,1]*h+1e-8).astype(int),0,h-1),
                   np.clip(np.floor(uv[...,0]*w+1e-8).astype(int),0,w-1)]
    focal=n*.76
    def draw(face):
        normal=np.cross(face.xyz[1]-face.xyz[0],face.xyz[2]-face.xyz[0])
        length=np.linalg.norm(normal)
        if length<1e-10:return
        normal/=length
        if face.kind!=WALL and normal[2]<0:normal=-normal
        light=.61+.39*max(0,float(np.dot(normal,LIGHT)))
        pts=np.column_stack(((face.xyz-eye)@basis.T,face.uv,face.xyz[:,:2]))
        pts=plane_positive(pts)
        for k in range(1,len(pts)-1):
            t=np.array([pts[0],pts[k],pts[k+1]])
            z=t[:,2]
            screen=t[:,:2]*(n/span*.90 if ortho else focal/z[:,None])+n*.5
            low=np.maximum(np.floor(screen.min(axis=0)).astype(int),0)
            high=np.minimum(np.ceil(screen.max(axis=0)).astype(int),n)
            x0,y0=low;x1,y1=high
            if x0>=x1 or y0>=y1:continue
            a,b,c=screen
            u=b-a;v=c-a
            determinant=u[0]*v[1]-u[1]*v[0]
            if abs(determinant)<1e-9:continue
            yy,xx=np.mgrid[y0:y1,x0:x1];xx=xx+.5-a[0];yy=yy+.5-a[1]
            ub=(xx*v[1]-yy*v[0])/determinant;vc=(yy*u[0]-xx*u[1])/determinant
            weights=np.stack((1-ub-vc,ub,vc),axis=-1)
            good=weights.min(axis=-1)>=-1e-8
            if ortho:zz=weights@z
            else:
                weights=weights/z
                inv=weights.sum(axis=-1)
                zz=1/np.maximum(inv,1e-12)
                weights=weights*zz[...,None]
            sl=(slice(y0,y1),slice(x0,x1))
            good&=zz<depth[sl]-1e-9
            if not good.any():continue
            zpart=depth[sl];zpart[good]=zz[good]
            uv=weights[good]@t[:,3:5]
            supported=((uv>=-1e-8)&(uv<=1+1e-8)).all(axis=-1)
            if face.finish and finish is not None:tone=sample(uv,finish)
            elif face.color is None:tone=np.where(supported[:,None],sample(uv),np.array([151,140,123]))
            else:tone=face.color
            textured[sl][good]=supported&(face.color is None)
            image[sl][good]=np.uint8(np.clip(np.round(tone*light),0,255))
            raw[sl][good]=tone
            world[sl][good]=weights[good]@t[:,5:7]
            ids[sl][good]=face.object_id;kind[sl][good]=face.kind
    # Same image, same world-UV mapping, same fixed light; never reproject a crop into a facade.
    ground=np.array([[0,0,0],[span,0,0],[span,span,0],[0,span,0.]])
    for i in ((0,1,2),(0,2,3)):
        p=ground[list(i)]
        draw(Face(p,p[:,:2]/span,0,0,None))
    for cap,walls in faces.values():
        for f in (*cap,*walls):draw(f)
    occupied=(kind==ROOF)&(ids>0)&textured
    # Independent ground pixel lookup from world coordinates, not from bound UV.
    actual_comparison=sample(world[occupied]/span)
    count=int(occupied.sum())
    max_rgb_error=int(np.abs(raw[occupied].astype(int)-actual_comparison.astype(int)).max()) if count else None
    return image, ids, kind, max_rgb_error, count

def verify(scene,atlas,span,context,focus,street,synthetic=False,finish=None):
    faces,bounds,labels,estimates=assembly(scene,span)
    assert faces,'no reconstructable buildings'
    duplicates=len(set(labels.values()))!=len(labels)
    assert not duplicates,'unstable or duplicate object IDs'
    for a,b,width in context.get('roads',[]):
        corridor=LineString((a,b)).buffer(width/span*.4)
        for k in estimates:
            overlap=corridor.intersection(bounds[k]).area/max(bounds[k].area,1e-10)
            assert overlap<.25, f'road incorrectly extruded as {labels[k]} ({overlap:.1%})'
    views={}; metrics={}; visible={}
    for name in ('top','oblique','street'):
        image,ids,kind,e,samples=render(name,faces,atlas,span,focus,street,finish)
        assert e in (0,None),f'{name} roof texture moved off its original ground-photo UV: max RGB error {e}'
        r=set(np.unique(ids[kind==ROOF]))-{0};w=set(np.unique(ids[kind==WALL]))-{0}
        assert (r|w)<=set(faces), 'new object appeared during camera change'
        visible[name]=(r,w)
        views[name]=image
        metrics[name]={'visible_roof_ids':len(r),'visible_wall_ids':len(w),'roof_pixels':int((kind==ROOF).sum()),
                       'wall_pixels':int((kind==WALL).sum()),'verified_roof_pixels':samples,'rgb_uv_error_max':e}
        if synthetic and name=='top':
            assert r==set(faces),f'top cropped synthetic roof(s): {set(faces)-r}'
            assert not w,'walls visible from exactly overhead'
        if synthetic and name=='oblique':
            assert len(r)>=2 and samples>0,'oblique fixture did not test independently projected roofs'
        if synthetic and name=='street':
            assert len(w)>0,'no wall entered street camera'
            assert w&visible['top'][0]&visible['oblique'][0],'did not track the same building across cameras'
    a=hashlib.sha256(atlas.tobytes()).hexdigest()
    digest=hashlib.sha256()
    for idx in faces:
        for group in faces[idx]:
            for f in group:
                digest.update(f.xyz.tobytes());digest.update(f.uv.tobytes())
    return views, {'geometry_sha256':digest.hexdigest(),'atlas_rgb_sha256':a,'objects':len(faces),
                   'inferred_objects':len(estimates),'street_facing_dist_m':float(np.linalg.norm((np.asarray(street)-focus)*span)),
                   'road_checks':len(context.get('roads',[])),
                   'roof_to_street_identity_count':len(visible['top'][0]&visible['oblique'][0]&visible['street'][1]),
                   'shared_photo_id':scene.get('image',{}).get('photoId'),'views':metrics,
                   'mode':'offline CPU, same decoded patch and synthetic flat-ground datum; not UE'}

def negative_detection(scene,atlas,span,context,focus,street):
    broken=deepcopy(scene)
    row=next(b for b in broken['buildings'] if b.get('roofMesh'))
    row['roofMesh']['faces'][0][0][0]+=.035
    try:assembly(broken,span)
    except AssertionError as e:assert 'roof/footprint mismatch' in str(e)
    else:raise AssertionError('test did not detect footprint-breaking roof change')
    faces,*_=assembly(scene,span)
    for cap,_ in faces.values():
        for f in cap:f.uv[:,0]+=.023
    *_,err,n=render('top',faces,atlas,span,focus,street)
    assert n>0 and err and err>0,'test did not detect sliding UVs'
    broken=deepcopy(scene)
    a,b,width=context['roads'][0]
    y=(a[1]+b[1])*.5
    broken['buildings'].append({'id':'injected-road','ring':[[.2,y-.004],[.8,y-.004],[.8,y+.004],[.2,y+.004]],
                               'height':5,'triangles':[0,1,2,0,2,3],'visualOnly':True})
    try:verify(broken,atlas,span,context,focus,street,False)
    except AssertionError as e:assert 'road incorrectly extruded' in str(e)
    else:raise AssertionError('test did not detect a road-themed extrusion')

def montage(images,dest,real):
    width=next(iter(images.values())).shape[1]
    picture=Image.new('RGB',(width*len(images),width+50),(23,29,41))
    draw=ImageDraw.Draw(picture)
    for i,(name,rgb) in enumerate(images.items()):
        x=i*width
        picture.paste(Image.fromarray(rgb),(x,40))
        draw.text((x+10,14),f'{name.upper()} | '+('SUPPLIED AERIAL PHOTO' if real else 'SYNTHETIC FIXTURE')+' | CPU CHECK (not UE)',fill='white')
    picture.save(dest)

def run(args):
    with tempfile.TemporaryDirectory(prefix='nr-views-') as directory:
        root=Path(directory)
        synthetic=args.scene is None
        if synthetic:
            subprocess.run([sys.executable,'-B',str(TOOLS/'test-aerial-roofs.py'),str(root)],check=True,
                           stdout=sys.stderr)
            environment={**os.environ,'NIGHTRELAY_GEO_PYTHON':sys.executable}
            subprocess.run(['node',str(TOOLS/'test-building-view-fixture.mjs'),str(root)],check=True,env=environment)
            scene_file=root/'scene.json'; context_file=root/'fixture.json'; atlas_file=root/'generated'
        else:
            assert args.atlas is not None,'--scene requires --atlas'
            scene_file,context_file,atlas_file=args.scene,args.context,args.atlas
        scene=json.loads(scene_file.read_text())
        context=json.loads(context_file.read_text()) if context_file else {}
        if args.span:span=args.span
        else:
            y=scene['patch']['y']
            latitude=math.atan(math.sinh(math.pi*(1-2*(math.floor(y/8)+.5)/16384)))
            span=40075016.68557849*math.cos(latitude)/131072
        assert math.isfinite(span) and 0<span<500
        focus=np.asarray(args.focus if args.focus else (.40,.26) if synthetic else (.50,.45))
        street=args.street if args.street else (.41,.59) if synthetic else (.51,.77)
        atlas=image_rgb(atlas_file)
        finish_path=(atlas_file if atlas_file.is_dir() else atlas_file.parent)/'finish.jpg'
        finish=image_rgb(finish_path) if finish_path.is_file() and scene.get('finishAtlas') else None
        images,report=verify(scene,atlas,span,context,focus,street,synthetic,finish)
        report['modelled_wall_atlas_loaded']=finish is not None
        if synthetic:
            negative_detection(scene,atlas,span,context,focus,street)
            report['negative_controls']='bad footprint, sliding UV, and raised road rejected'
        if args.montage:montage(images,args.montage,not synthetic)
        print(json.dumps(report,indent=2))

if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--scene',type=Path);parser.add_argument('--atlas',type=Path)
    parser.add_argument('--context',type=Path);parser.add_argument('--montage',type=Path)
    parser.add_argument('--focus',type=float,nargs=2,metavar=('U','V'))
    parser.add_argument('--street',type=float,nargs=2,metavar=('U','V'))
    parser.add_argument('--span',type=float)
    run(parser.parse_args())
