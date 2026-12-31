"""Bounded visual detail inferred from one 512 px patch. Coordinates: east, south."""
import math
from pathlib import Path
import numpy as np
import rasterio
from rasterio.features import rasterize
from shapely import Polygon, LineString, box

WC_CREDIT = ('© ESA WorldCover project 2021 / Contains modified Copernicus Sentinel data '
             '(2021) processed by ESA WorldCover consortium | v200 CC BY 4.0, '
             'tree cover 10 m, modelled crowns | doi:10.5281/zenodo.7254221')

def mean_box(values, radius):
    s = np.pad(values, radius, mode='edge')
    s = np.pad(s, ((1, 0), (1, 0))).cumsum(0, dtype=np.float64).cumsum(1)
    k = 2 * radius + 1
    return (s[k:, k:] - s[:-k, k:] - s[k:, :-k] + s[:-k, :-k]) / (k * k)

def no_plant(req):
    """Mask all known polygons, including adjacent owners and non-rendered footprints."""
    span = req['span']
    features = []
    if req.get('maskOverflow'):
        return np.ones((512, 512), bool)
    for ring in req.get('masks', []):
        p = Polygon(np.asarray(ring) * 512)
        if p.is_valid and not p.is_empty:
            features.append(p.buffer(512 * .8 / span, quad_segs=2))
    for a, b, width in req.get('roads', []):
        features.append(LineString(np.asarray([a, b])*512).buffer(
            (width/2 + 1.) * 512/span, quad_segs=2))
    if not features:
        return np.zeros((512, 512), bool)
    return rasterize(((p, 1) for p in features), out_shape=(512, 512),
                     all_touched=True, dtype='uint8').astype(bool)

def _accept(blocked, x, y, radius):
    r = max(1, math.ceil(radius))
    x, y = int(x), int(y)
    if not (0 <= x < 512 and 0 <= y < 512):
        return False
    return not blocked[max(0,y-r):y+r+1, max(0,x-r):x+r+1].any()

def _tree(x, y, height, radius, rgb, method):
    return [round((x+.5)/512, 6), round((y+.5)/512, 6), round(height, 2),
            round(radius, 2), *map(int,np.clip(rgb, 0, 255)), method]

def canopy(image, cloud, span, blocked, stereo=None):
    """Cluster RGB peaks, never infer an individual survey tree from a color alone."""
    rgb = image.astype('f4')
    r, g, b = rgb.transpose(2,0,1)
    green = (g > 38) & (g < 229) & (g-r > 7) & (g-b > 6) & ((2*g-r-b) > .20*g)
    green &= ~blocked
    pitch = span / 512
    k = max(2,min(12,int(1.3/pitch)))
    cover = mean_box(green, k)
    lum = (r + 2*g + b) * .25
    texture = np.sqrt(np.maximum(0,mean_box(lum*lum, k) - mean_box(lum,k)**2))
    # Returns must span the vegetation vertically, not an unrelated absolute datum.
    height = cloud[:,:,0] - cloud[:,:,1]
    reliable = (height >= 2.5) & (height <= 40)
    if stereo is not None:
        # Relative difference within one RPC model; never subtract an orthometric DEM.
        low = np.where(np.isfinite(stereo), stereo, np.inf)
        pad = max(2,min(24,int(4/pitch)))
        border = np.pad(low,pad,constant_values=np.inf)
        samples = np.stack([border[i:i+512,j:j+512] for i in (0,pad,pad*2) for j in (0,pad,pad*2)])
        nearby = np.partition(samples, 2, axis=0)[2]
        delta = stereo - nearby
        use = ~reliable & (delta >= 3) & (delta <= 35)
        height = np.where(use,delta,height)
        reliable |= use
    # Grass/fields are excluded unless a supporting height or textured crown is present.
    eligible = green & (cover > .43) & (reliable | ((texture > 9) & (cover < .99)))
    scores = np.where(eligible, cover*35 + np.minimum(texture,40) +
                      np.where(reliable,50 + np.minimum(height,35),0),0.)
    step = max(4,min(48,int(3.2/pitch)))
    count = math.ceil(512/step)
    cells = np.pad(scores, ((0,count*step-512),)*2).reshape(count,step,count,step)
    cells = cells.transpose(0,2,1,3).reshape(count*count, -1)
    best = cells.argmax(axis=1)
    top = cells.max(axis=1)
    out = []
    used = np.zeros((512,512),bool)
    for idx in np.argsort(-top,kind='stable')[:2048]:
        if top[idx] <= 0 or len(out) >= 192:
            break
        y = idx//count*step + best[idx]//step
        x = idx%count*step + best[idx]%step
        if used[y,x]:
            continue
        if reliable[y,x]:
            area = height[max(0,y-k):y+k+1,max(0,x-k):x+k+1]
            good = area[(area >= 2.5) & (area <= 40)]
        else:
            good = []
        measured = len(good) >= 3
        h = float(np.median(good)) if measured else 3.8 + min(3.,texture[y,x]/7)
        radius = float(np.clip(h*.29,1.2,4.8))
        if not _accept(blocked,x,y,radius*.65/pitch):
            continue
        rs = np.s_[max(0,y-k):y+k+1,max(0,x-k):x+k+1]
        tone = np.median(rgb[rs][green[rs]],axis=0)
        out.append(_tree(x,y,h,radius,tone,'height' if measured else 'rgb'))
        d = max(2, round(max(2.7,radius*1.6)/pitch))
        used[max(0,y-d):y+d+1,max(0,x-d):x+d+1] = True
    return out

def roof_objects(z, inside, xy, poly, image, pitch):
    """Compact contiguous protrusions above a flat, well supported plane. Not object IDs."""
    if z.size < 50 or np.isfinite(z).sum() < .75*z.size:
        return []
    base = float(np.nanmedian(z))
    if np.count_nonzero(np.abs(z-base) < .32) < .72*z.size:
        return []
    valid = (z > base+.64) & (z < base+4.5)
    if not valid.any() or np.sum(valid) > 1000:
        return []
    selected = np.zeros_like(inside)
    selected[inside] = valid
    height = np.zeros(inside.shape)
    height[inside] = z-base
    # Each visited pixel is removed once. Require compact support inside the roof footprint.
    result = []
    for j,i in zip(*np.nonzero(selected)):
        if not selected[j,i]:
            continue
        stack = [(j,i)]
        selected[j,i] = False
        cells = []
        while stack:
            v,u = stack.pop()
            cells.append((v,u))
            for a,b in ((v-1,u),(v+1,u),(v,u-1),(v,u+1)):
                if 0<=a<selected.shape[0] and 0<=b<selected.shape[1] and selected[a,b]:
                    selected[a,b] = False
                    stack.append((a,b))
        if len(cells) < 4:
            continue
        yy,xx = np.asarray(cells).T
        w,d = (np.ptp(xx)+1)*pitch,(np.ptp(yy)+1)*pitch
        if min(w,d)<.6 or max(w,d)>6 or len(cells)*pitch*pitch < .50*w*d:
            continue
        xyz = xy[yy,xx]
        mx,my = (xyz.min(0)+xyz.max(0))/2
        if not poly.contains(box(mx-w/2-.35,my-d/2-.35,mx+w/2+.35,my+d/2+.35)):
            continue
        h = float(np.median(height[yy,xx]))
        if np.median(np.abs(height[yy,xx]-h)) > .4:
            continue
        if image is not None:
            px,py = np.clip((xyz/pitch).astype(int),0,511).T
            tone = np.median(image[py,px],axis=0)
        else:
            tone = (158,157,151)
        result.append([round(mx/(pitch*512),6),round(my/(pitch*512),6),
                       round(float(w),2),round(float(d),2),round(h,2),*map(int,tone)])
        if len(result)>=6:
            break
    return result

def inferred_pigment(raw):
    # A roof is not a wall observation. Keep the broad colour family, not
    # its exposure or pattern. Bright roofs do not make featureless white walls.
    mid = raw.mean()
    return np.clip(92 + mid*.30 + (raw-mid)*.46,66,180)

def wall_seed(row,j,req):
    xy=np.rint(np.asarray(row['ring'][j])*1e6).astype('i8')
    return (int(xy[0])*73856093 ^ int(xy[1])*19349663 ^
            req['x']*83492791 ^ req['y']*2654435761)&0xffffffff


def unknown_pigment(row,j,req):
    # Continuous hue/saturation prior conditioned on the footprint and edge,
    # independent of region or selection order. Not a material ID.
    seed=wall_seed(row,0,req)
    rng=np.random.default_rng(seed)
    mid=rng.uniform(91.,152.)
    hue=rng.uniform(-math.pi,math.pi)
    chroma=rng.uniform(4.,27.)
    slant=np.asarray(row['ring'][(j+1)%len(row['ring'])])-row['ring'][j]
    mid+=np.clip(slant[0]*req['span']*.95,-12,12)
    return np.clip(mid+chroma*np.cos(hue+np.array([0,2.0944,4.1888])),65,174)


def wall_atlas(folder,req,results):
    """2048 independent 32x16 texel slots with a 2px replicated gutter."""
    entries = []
    for i,(row,e) in enumerate(zip(req['rows'],results)):
        ring = np.asarray(row['ring'],float)
        lengths = np.linalg.norm(np.roll(ring,-1,axis=0)-ring,axis=1) * req['span']
        measured = e.pop('_samples',{})
        colors = e.get('edgeColors', [None]*len(ring))
        for j,length in enumerate(lengths):
            # No region-specific architecture, no unobserved "photo" on a wall.
            tag = row.get('facadeColor')
            tint = colors[j] or tag or e.get('tone') or row.get('roofColor')
            camera=(e.get('rpcWalls') or [None]*len(ring))[j]
            if length < .82 or j in row.get('registered',[]) or (camera and not camera.get('rectification')):
                continue
            raw=None
            if isinstance(tint,str) and tint.startswith('#') and len(tint)==7:
                try:
                    raw=np.frombuffer(bytes.fromhex(tint[1:]),dtype=np.uint8).astype('f4')
                except ValueError:
                    pass
            generated=not (colors[j] or tag)
            if raw is None:
                raw=unknown_pigment(row,j,req)
                generated=True
            elif generated:
                raw=inferred_pigment(raw)
                # Same image family, small actual edge bias. Never texture a
                # wall with roof pixels or wash it white from a bright roof.
                raw=raw*.82+unknown_pigment(row,j,req)*.18
            entries.append((not bool(colors[j]),i,j,raw,measured.get(j),generated,length))
    if not entries:
        return False
    atlas = np.zeros((1024,1024,3),'u1')
    # A subdued low-frequency material grain, influenced by actual wall samples.
    yy,xx = np.mgrid[0:12,0:28]
    uv = np.stack([(xx+.5)/28,1-(yy+.5)/12],axis=-1)
    for slot,(_,i,j,tint,observations,generated,length) in enumerate(sorted(entries,key=lambda e:e[:3])[:2048]):
        entry = results[i]
        entry.setdefault('finishSlots',[None]*len(req['rows'][i]['ring']))[j]=slot
        # Seed by geometry, not selection order (stable across cache rebuilds).
        row=req['rows'][i]
        rng=np.random.default_rng(wall_seed(row,j,req))
        pixels = np.broadcast_to(tint,(12,28,3)).copy()
        if observations is not None:
            u,v,c = observations
            ix=np.linspace(0,len(u)-1,min(len(u),40)).astype(int)
            weight=np.exp(-((uv[:,:,0,None]-u[ix])**2*42+(uv[:,:,1,None]-v[ix])**2*23))
            pixels = (weight@c[ix]+.72*tint)/(weight.sum(2,keepdims=True)+.72)
        grain = rng.normal(0,2.7,(12,28)) + rng.normal(0,2.4,(1,28))
        if generated:
            # Variation at different physical scales is separable from the
            # photograph. Derive continuous parameters from footprint width,
            # height, roof pigment and direction, not a preset per country.
            u,v=uv[:,:,0],uv[:,:,1]
            h=float(row.get('height',5.))
            count=math.floor(h/3.22+.5)
            floors=row.get('floors')
            if isinstance(floors,int) and floors>0 and 2.05<=h/floors<=7.9:
                count=floors
            count=max(1,min(5,count))
            phase=rng.uniform(-math.pi,math.pi)
            slow=np.cos(u*math.tau*rng.uniform(.55,2.5)+phase)
            vertical=np.cos((u*rng.uniform(1.4,4.2)+v*.26)*math.tau-phase)
            bays=int(np.clip(round(length/rng.uniform(2.3,4.9)),1,10))
            seams=np.maximum(0,np.cos((u*bays+.04)*math.tau))**8
            floor=np.maximum(0,np.cos(v*count*math.tau+.35))**8
            structural=(.032+.034*np.clip(length/18,0,1))*seams+.047*floor
            joint=(.78+.22*np.minimum(1,np.minimum(u,1-u)*14.))
            foundation=.68+.32*np.clip(v*(5.5+rng.uniform(-.5,2)),0,1)
            eave=1-.14*np.clip((v-.82)*9,0,1)
            shade=(.98+rng.uniform(.06,.13)*slow+.045*vertical-structural)*joint*foundation*eave
            pixels=pixels*shade[:,:,None]
            pixels+=grain[:,:,None]+1.8*rng.normal(size=(12,1,1))
        else:
            # Actual color records remain the dominant signal. Mild material
            # variation only, no synthetic hue shift for a surveyed source.
            pixels = pixels*(.92+.08*uv[:,:,1,None])+grain[:,:,None]
        pixels = np.clip(pixels,0,255)
        entry.setdefault('finishTones',[None]*len(row['ring']))[j]='#%02x%02x%02x'%tuple(
            np.round(np.median(pixels.reshape(-1,3),axis=0)).astype(int))
        x,y = slot%32*32,slot//32*16
        atlas[y:y+16,x:x+32] = np.pad(pixels,((2,2),(2,2),(0,0)),mode='edge')
    with rasterio.open(folder/'finish.jpg','w',driver='JPEG',quality=94,
                       width=1024,height=1024,count=3,dtype='uint8') as ds:
        ds.write(atlas.transpose(2,0,1))
    return True

def worldcover(req, blocked, base, root):
    """Fallback only. Use native class-10 pixel centres; a cell is not a tree survey."""
    from rasterio.windows import from_bounds,Window
    from rasterio.transform import xy
    x,y = req['x'],req['y']
    lon=lambda u:u*360/131072-180
    lat=lambda v:math.degrees(math.atan(math.sinh(math.pi*(1-2*v/131072))))
    w,e,s,n = lon(x),lon(x+1),lat(y+1),lat(y)
    if n <= -60 or s >= 84:
        return []
    rows=[]
    for left in range(math.floor(w/3)*3,math.ceil(e/3)*3,3):
        for bottom in range(math.floor(s/3)*3,math.ceil(n/3)*3,3):
            tag = ('N' if bottom>=0 else 'S')+f'{abs(bottom):02d}'+('E' if left>=0 else 'W')+f'{abs(left):03d}'
            name=f'ESA_WorldCover_10m_2021_v200_{tag}_Map.tif'
            local=Path(root)/'worldcover-v200'/name
            if local.is_file() and not local.is_symlink():
                path=str(local)
            elif req.get('onlineCover'):
                path='/vsicurl/https://esa-worldcover.s3.eu-central-1.amazonaws.com/v200/2021/map/'+name
            else:
                continue
            with rasterio.Env(GDAL_DISABLE_READDIR_ON_OPEN='EMPTY_DIR',GDAL_HTTP_TIMEOUT='3',
                              GDAL_HTTP_CONNECTTIMEOUT='2',GDAL_HTTP_MAX_RETRY='0',
                              CPL_VSIL_CURL_ALLOWED_EXTENSIONS='.tif',GDAL_CACHEMAX=16777216):
                with rasterio.open(path,driver='GTiff') as f:
                    if f.crs != rasterio.crs.CRS.from_epsg(4326) or f.width!=36000 or f.height!=36000:
                        raise ValueError('WorldCover grid')
                    if max(abs(a-b) for a,b in zip(f.bounds,(left,bottom,left+3,bottom+3))) > 1e-6:
                        raise ValueError('WorldCover registration')
                    win=from_bounds(max(w,left),max(s,bottom),min(e,left+3),min(n,bottom+3),f.transform)
                    i=max(0,math.floor(win.col_off)); j=max(0,math.floor(win.row_off))
                    win=Window(i,j,min(36000-i,math.ceil(win.width)+2),min(36000-j,math.ceil(win.height)+2))
                    a=f.read(1,window=win)
                    v,u=np.nonzero(a==10)
                    if not v.size:
                        continue
                    xx,yy=xy(f.transform,v+j,u+i)
                    for longitude,latitude in zip(xx,yy):
                        px=512*((longitude+180)/360*131072-x)
                        py=512*((1-math.asinh(math.tan(math.radians(latitude)))/math.pi)*65536-y)
                        if not (0<=px<512 and 0<=py<512 and _accept(blocked,px,py,1.5*512/req['span'])):
                            continue
                        tint=(65,104,58)
                        if base is not None:
                            c=base[int(y%8*32+py/16),int(x%8*32+px/16)]
                            if c[1]>c[0] and c[1]>c[2]:
                                tint=c
                        rows.append(_tree(int(px),int(py),7.,3.8,tint,'cover'))
    # Spread the budget across the entire patch, including its southern edge.
    if len(rows)>192:
        rows=[rows[i] for i in np.linspace(0,len(rows)-1,192,dtype=int)]
    return rows
