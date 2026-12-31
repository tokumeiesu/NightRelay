
"""Bounded tile-sized chips of independent Swiss original aerial frames.
Original TIFF pixel coordinates are kept through crop, with absolute survey
camera centres. The approximate TIFF map affine is never used as camera pose.
"""
import base64, csv, hashlib, io, json, math, os, re, sys, urllib.parse, urllib.request
from pathlib import Path
from statistics import median
import cv2
import numpy as np
import rasterio
from rasterio.warp import transform
from rasterio.enums import Resampling
from rasterio.windows import Window

GRID='https://cdn.proj.org/ch_swisstopo_chgeo2004_ETRS89_LN02.tif'
GRID_MIRROR='https://raw.githubusercontent.com/OSGeo/PROJ-data/master/ch_swisstopo/ch_swisstopo_chgeo2004_ETRS89_LN02.tif'
GRID_SHA='ec9638c152f4519278b3e7a781d1a7c2769bd54de39accec099bd5036f4fd214'
CAT='ch.swisstopo.lubis-luftbilder_farbe'
REF='https://api3.geo.admin.ch/rest/services/profile.json'
URL='https://data.geo.admin.ch/'
N=131072
SIZE=1184
POI=[(.18,.18),(.49,.18),(.82,.18),(.82,.48),(.82,.82),(.48,.82),(.18,.82),(.18,.48),(.5,.5)]
class NoRedirect(urllib.request.HTTPRedirectHandler):
    def redirect_request(self,*args,**kwargs):
        return None

def fetch(url,n):
    q=urllib.request.Request(url,headers={'User-Agent':'NightRelay/0.3.88 (aerial capture, one local patch)'})
    for count in range(2):
        try:
            with urllib.request.build_opener(NoRedirect()).open(q,timeout=8) as response:
                if response.url != url or response.status != 200: raise ValueError('source response')
                doc=response.read(n+1)
            break
        except urllib.error.URLError:
            if count==1:raise
    if not 0<len(doc)<=n:raise ValueError('source input size')
    return doc

def load_grid(root):
    f=root/'swiss-ln02-et89.tif'
    if f.is_file() and f.stat().st_size==295192 and hashlib.sha256(f.read_bytes()).hexdigest()==GRID_SHA:return f
    try:b=fetch(GRID,295192)
    except Exception:b=fetch(GRID_MIRROR,295192)
    if hashlib.sha256(b).hexdigest()!=GRID_SHA:raise ValueError('geoid grid integrity')
    with rasterio.io.MemoryFile(b) as mem,mem.open() as r:
        if r.count!=1 or not r.crs.is_geographic or r.width>2048 or r.height>2048 or not (r.bounds.left<7.4<r.bounds.right and r.bounds.bottom<46.9<r.bounds.top):
            raise ValueError('geoid grid source')
    root.mkdir(exist_ok=True,parents=True)
    t=f.with_suffix('.part');t.write_bytes(b);os.replace(t,f);return f

def lon_lat(u,v,p):
    return ((p['x']+u)/N*360.-180.,math.degrees(math.atan(math.sinh(math.pi*(1.-2.*(p['y']+v)/N)))))
def pcoord(lon,lat,p):
    return [(lon+180.)*N/360.-p['x'],(1.-math.asinh(math.tan(math.radians(lat)))/math.pi)*N*.5-p['y']]
def to_swiss(lon,lat): return [v[0] for v in transform('EPSG:4258','EPSG:2056',[lon],[lat])]
def to_ll(e,n): return [v[0] for v in transform('EPSG:2056','EPSG:4258',[e],[n])]
def geoid(grid,lon,lat):
    x,y=(~grid.transform)*(lon,lat);x-=.5;y-=.5
    i,j=math.floor(x),math.floor(y)
    if not (0<=i<grid.width-1 and 0<=j<grid.height-1): raise ValueError('outside geoid grid')
    w=grid.read(1,window=Window(i,j,2,2),masked=True)
    if np.ma.getmaskarray(w).any() or w.shape!=(2,2):raise ValueError('missing geoid cell')
    h=float(np.array([1-(y-j),y-j])@w@np.array([1-(x-i),x-i]))
    if not 25<h<70:raise ValueError('geoid model content')
    return h

def ecef(ll,h):
    l,p=map(math.radians,ll);c=math.cos(p);s=math.sin(p)
    a=6378137.;e2=6.6943799901413165e-3;r=a/math.sqrt(1-e2*s*s)
    return np.array([(r+h)*c*math.cos(l),(r+h)*c*math.sin(l),(r*(1-e2)+h)*s])
def swiss_ecef(grid,e,n,z):
    ll=to_ll(e,n)
    return ecef(ll,z+geoid(grid,*ll))
def basis(grid,e,n,z):
    x=swiss_ecef(grid,e,n,z)
    ex=swiss_ecef(grid,e+20,n,z)-x;ex/=np.linalg.norm(ex)
    ez=swiss_ecef(grid,e,n,z+20)-x;ez/=np.linalg.norm(ez)
    en=np.cross(ez,ex);en/=np.linalg.norm(en)
    return x,np.stack([np.cross(en,ez),en,ez],axis=1)
def rotation(omega,phi,kappa):
    # Swiss aerial orientation is documented in gons. The classic
    # photogrammetric camera axes y-up/backwards become image-down/forwards.
    o,f,k=np.array([omega,phi,kappa])*math.pi/200
    rx=np.array([[1,0,0],[0,math.cos(o),-math.sin(o)],[0,math.sin(o),math.cos(o)]])
    ry=np.array([[math.cos(f),0,math.sin(f)],[0,1,0],[-math.sin(f),0,math.cos(f)]])
    rz=np.array([[math.cos(k),-math.sin(k),0],[math.sin(k),math.cos(k),0],[0,0,1]])
    return rx@ry@rz@np.diag([1,-1,-1])

def rows(frame,inputs):
    i=frame['id']
    if not re.fullmatch(r'lubis-luftbilder_farbe_\d{3}-\d{3}-\d{3}',i):
        raise ValueError('Swiss RGB source id')
    root=URL+CAT+'/'+i+'/'
    if frame['photoURL']!=root+i+'_2056.tif' or frame['metadataURL']!=root+i+'.csv':
        raise ValueError('not an original official TIFF/CSV')
    path=inputs/(i+'.csv')
    b=path.read_bytes() if path.is_file() else fetch(frame['metadataURL'],16384)
    if len(b)>16384:raise ValueError('camera metadata bounds')
    # STAC publishes separate SHA keys, where present. The caller validates
    # whole small inputs; publicly served JPEG COG windows are never archived.
    expected=frame.get('metadataSHA')
    if expected and not hashlib.sha256(b).hexdigest()==expected:
        raise ValueError('mismatched camera metadata')
    r=list(csv.DictReader(io.StringIO(b.decode('utf-8-sig')),delimiter=';'))
    if len(r)!=1:raise ValueError('one survey camera per image')
    r=r[0]; taken=(r.get('DATE') or r.get('ACQUIRED') or '')[:10]
    if re.fullmatch(r'\d{2}\.\d{2}\.\d{4}',taken):taken='-'.join(reversed(taken.split('.')))
    if r.get('FEATURE_ID') not in (i,i[-11:]) or taken!=frame['date'] or r.get('ROTATION')!='0' or r.get('FILENAME')!=i+'_2056.tif' or r.get('DIMENSION','').replace(' ','')!='23x23':
        raise ValueError('image camera identity/calendar')
    e,n,z,o,f,k,length=(float(r[x]) for x in ('E','N','Z','OMEGA','PHI','KAPPA','FOCAL_LENGTH'))
    if not (2.48e6<e<2.85e6 and 1.04e6<n<1.31e6 and 500<z<9500 and abs(o)<25 and abs(f)<25 and abs(k)<500 and 88<length<310):
        raise ValueError('invalid/unavailable calibrated focal length or pose')
    if not re.fullmatch(r'lubis-luftbilder_farbe-calibration_[0-9]{3,5}\.pdf',r.get('CALIBRATION','')) or frame.get('calibrationURL')!=root+r['CALIBRATION']:
        raise ValueError('no surveyed lens certificate')
    return e,n,z,o,f,k,length/0.014

def ground(p,start_dir,grid):
    cart=[to_swiss(*lon_lat(u,v,p)) for u,v in POI]
    shape={'type':'LineString','coordinates':[[round(q,3) for q in a] for a in cart]}
    req=urllib.parse.urlencode({'sr':2056,'distinct_points':'true','nb_points':9,'geom':json.dumps(shape,separators=(',',':'))})
    path=start_dir/'dem-profile.json'
    records=json.loads(path.read_bytes() if path.is_file() else fetch(REF+'?'+req,32000))
    if not isinstance(records,list) or not 4<=len(records)<=48:raise ValueError('independent terrain profile count')
    anchors=[]
    for e,n in cart:
        for row in records:
            if math.hypot(e-row['easting'],n-row['northing'])>.05:continue
            z=float(row['alts']['DTM2'])
            if not 0<z<5500:raise ValueError('invalid terrain height')
            ll=to_ll(e,n)
            llp=pcoord(*ll,p)
            if any(abs(q)<.001 or abs(q-1)<.001 for q in llp): continue
            anchors.append([*llp,z+geoid(grid,*ll)])
            break
    if len(anchors)<5:raise ValueError('independent terrain controls had no reliable positions')
    return anchors

def checked_edge_crop(x,y,side,width,height,p,h,controls,r,center,f):
    """Shift a bounded crop inside the scan; prove actual local image overlap."""
    margin=100
    maxx,maxy=width-side-margin,height-side-margin
    if min(maxx,maxy)<margin:raise ValueError('edge crop exceeds raw scan')
    nx,ny=max(margin,min(x,maxx)),max(margin,min(y,maxy))
    if math.hypot(nx-x,ny-y)>side*.33:raise ValueError('edge crop leaves too little patch coverage')
    def visible(samples):
        xyz=(np.array([ecef(lon_lat(u,v,p),z) for u,v,z in samples])-center)@r
        if np.any(xyz[:,2]<150):raise ValueError('edge crop visibility behind camera')
        uv=f*xyz[:,:2]/xyz[:,2,None]+[width*.5-nx,height*.5-ny]
        return np.all((uv>=32)&(uv<side-32),axis=1)
    grounded=np.asarray(controls)[visible(controls)]
    if len(grounded)<5 or np.min(np.ptp(grounded[:,:2],axis=0))<.3:
        raise ValueError('edge crop lacks independently located control')
    uv=[(u,v) for u in np.linspace(.08,.92,5) for v in np.linspace(.08,.92,5)]
    ground=np.count_nonzero(visible([(u,v,h) for u,v in uv]))
    relief=np.count_nonzero(visible([(u,v,h+40) for u,v in uv]))
    if ground<19 or relief<17:raise ValueError('edge crop does not cover local relief')
    return nx,ny,{'groundProbes':int(ground),'reliefProbes':int(relief),'controlPoints':len(grounded)}

def camera_crop(frame,grid,inputs,p,h,seq,destination,*,controls=()):
    e,n,z,om,ph,ka,f=rows(frame,inputs)
    if not 200<z-h<8800:raise ValueError('camera above requested surface')
    center,b=basis(grid,e,n,z)
    r=b@rotation(om,ph,ka)
    # Project the live patch, including its halo and tall surfaces. The pair
    # still has independent physical origins and calibrated exposure angles.
    pts=np.array([ecef(lon_lat(u,v,p),h+dz) for u,v in ((-.14,-.14),(1.14,-.14),(-.14,1.14),(1.14,1.14))
                  for dz in (-35.,110.)])
    q=(pts-center)@r
    if np.min(q[:,2])<150:raise ValueError('patch behind camera')
    pixels=f*q[:,:2]/q[:,2,None]
    mid=(pixels.max(axis=0)+pixels.min(axis=0))*.5
    needed=float(np.max(np.ptp(pixels,axis=0)))
    # Keep an unchanged projection around the centre known from the
    # camera orientation. This is not a map reprojection or orthophoto.
    edge_coverage=None
    with rasterio.open(frame['photoURL']) as im:
        if im.count!=3 or im.dtypes!=('uint8',)*3 or not (13500<im.width<=18500 and 13500<im.height<=18500) or not im.is_tiled:
            raise ValueError('unexpected original color scan characteristics')
        side=int(math.ceil(max(SIZE,needed+100)))
        if side>6000:raise ValueError('camera ROI too large')
        x,y=np.rint(np.array([im.width,im.height])*.5+mid-side*.5).astype(int)
        x,y=int(x),int(y)
        if x<2 or y<2 or x+side>=im.width-2 or y+side>=im.height-2:
            x,y,edge_coverage=checked_edge_crop(x,y,side,im.width,im.height,p,h,controls,r,center,f)
        arr=im.read([1,2,3],window=Window(x,y,side,side),out_shape=(3,SIZE,SIZE),resampling=Resampling.bilinear)
        w0,h0=im.width,im.height
    scale=SIZE/side
    principalX=(w0*.5-x+.5)*scale-.5
    principalY=(h0*.5-y+.5)*scale-.5
    k=[[f*scale,0.,principalX],[0.,f*scale,principalY],[0.,0.,1.]]
    ok,jpg=cv2.imencode('.jpg',np.ascontiguousarray(arr[::-1].transpose(1,2,0)),[cv2.IMWRITE_JPEG_QUALITY,96])
    if not ok:raise ValueError('encode raw crop')
    name=f'view-{seq}.jpg';raw=jpg.tobytes();(destination/name).write_bytes(raw)
    camera=dict(file=name,sha256=hashlib.sha256(raw).hexdigest(),K=k,cameraToECEF=r.tolist(),centerECEF=center.tolist())
    if edge_coverage:camera['cropCoverage']=edge_coverage
    return camera,[x,y,side],z

def main(request,out):
    out.mkdir(parents=True,exist_ok=True)
    p=request['patch'];frames=request['frames'];date=request['date']
    history=request.get('alternateDate')
    mixed=request.get('coordinateEpochs') is True
    dates=sorted({row.get('date','') for row in frames}) if mixed else [date,history] if history is not None else [date]
    if mixed and (not 2<=len(dates)<=4 or dates[-1]!=date or len(frames)<3 or history is not None):
        raise ValueError('bounded original frames with a recent reference are required')
    if history is not None and (not isinstance(history,str) or history>=date or history[:4]==date[:4]):
        raise ValueError('earlier observations require another year')
    if (not 2<=len(frames)<=8 or len(set(r.get('id') for r in frames))!=len(frames)
            or set(r.get('date') for r in frames)!=set(dates)
            or any(not re.fullmatch(r'\d{4}-\d{2}-\d{2}',t)
                   or not (1 if mixed else 2)<=sum(r.get('date')==t for r in frames)<=((6 if history is not None or mixed else 8) if t==date else (6 if mixed else 2)) for t in dates)):
        raise ValueError('independent same-day flight pairs are required')
    source_base=out/'support';source_base.mkdir(exist_ok=True)
    for row in frames:
        metadata=row.pop('metadataBase64',None)
        if metadata is not None and len(metadata)<=11000 and re.fullmatch(r'lubis-luftbilder_farbe_\d{3}-\d{3}-\d{3}',row.get('id','')):
            raw=base64.b64decode(metadata,validate=True)
            if hashlib.sha256(raw).hexdigest()!=row.get('metadataSHA'):raise ValueError('camera metadata bytes' )
            (source_base/(row['id']+'.csv')).write_bytes(raw)
    with rasterio.Env(GDAL_DISABLE_READDIR_ON_OPEN='EMPTY_DIR',CPL_VSIL_CURL_ALLOWED_EXTENSIONS='.tif',GDAL_HTTP_CONNECTTIMEOUT='7',GDAL_HTTP_TIMEOUT='11',GDAL_HTTP_MAX_RETRY='0',GDAL_HTTP_FOLLOW_REDIRECT='NO',GDAL_CACHEMAX=50*1024*1024,VSI_CACHE=False):
        with rasterio.open(load_grid(out.parent)) as model:
            controls=ground(p,source_base,model)
            ht=median(a[2] for a in controls)
            avail=[]
            for i,row in enumerate(sorted(frames,key=lambda r:r['date'],reverse=True)):
                if row['date']!=date and sum(a[0]['captureDate']==date for a in avail)<(1 if mixed else 2):
                    break
                try:
                    camera,window,z=camera_crop(row,model,source_base,p,ht,i,out,controls=controls)
                    camera['captureDate']=row['date']
                    avail.append((camera,row['id'],window,z))
                except Exception as exc:
                    print(f'Swiss original {row.get("id","?")} not usable: {str(exc)[:140]}',file=sys.stderr)
            if sum(a[0]['captureDate']==date for a in avail)<(1 if mixed else 2):raise ValueError('missing confirmed latest archived frames')
            if history and sum(a[0]['captureDate']==history for a in avail)<2:
                avail=[a for a in avail if a[0]['captureDate']==date]
    dups=set()
    chosen=[]
    for a in avail:
        if a[0]['sha256'] not in dups:chosen.append(a);dups.add(a[0]['sha256'])
    avail=chosen
    if mixed:
        # Independently oriented full crops are required for geometry.
        # A partially overlapping frame may supplement their field of view,
        # but must not create an epoch on its own.
        complete=[a for a in avail if 'cropCoverage' not in a[0]]
        if (len(complete)>=3 and any(a[0]['captureDate']==date for a in complete) and
               any(a[0]['captureDate']<date for a in complete)):
            dates=[a[0]['captureDate'] for a in complete]
            avail=[a for a in avail if a[0]['captureDate'] in dates]
        elif sum(a[0]['captureDate']==date for a in complete)>=2:
            avail=[a for a in avail if a[0]['captureDate']==date]
        else:raise ValueError('no shared coordinate coverage from three calibrated epochs/views')
    else:
        # Edge views supplement an epoch that already has two unchanged full crops;
        # neither a partial scan nor an older frame may silently form the fallback.
        for epoch in dates:
            subset=[a for a in avail if a[0]['captureDate']==epoch]
            strict=[a for a in subset if 'cropCoverage' not in a[0]]
            if len(strict)<2:
                avail=[a for a in avail if a[0]['captureDate']!=epoch]
                if epoch==date:raise ValueError('fewer than two full latest archived frames')
        if sum(a[0]['captureDate']==date for a in avail)<2:raise ValueError('independent original views required')
        if history and sum(a[0]['captureDate']==history for a in avail)<2:
            avail=[a for a in avail if a[0]['captureDate']==date]
    selected={a[0]['file'] for a in avail}
    for i in range(len(frames)):
        name=f'view-{i}.jpg'
        if name not in selected:(out/name).unlink(missing_ok=True)
    doc=dict(schema=2,patch=p,datum='WGS84-ellipsoid',imageSize=[SIZE,SIZE],framing='image-crop-v1',
      rightsConfirmed=True,derivativesAllowed=True,noncommercial=False,source='swisstopo LUBIS original images ('+date+')',
      sourceURL='https://www.swisstopo.admin.ch/en/analogue-aerial-photographs',license='swisstopo open geodata attribution',
      poseErrorM=3,anchorAuthority='independent-survey',groundAnchors=controls,views=[a[0] for a in avail])
    (out/'descriptor.json').write_text(json.dumps(doc,separators=(',',':')),encoding='utf-8')
    print(json.dumps(dict(views=[a[1] for a in avail],windows=[a[2] for a in avail],datum=doc['datum'])))
if __name__=='__main__':
    main(json.loads(Path(sys.argv[1]).read_text(encoding='utf-8')),Path(sys.argv[2]))
