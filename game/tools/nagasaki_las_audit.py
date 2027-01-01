"""Audit a manually obtained official Open Nagasaki LAS; no download or rendering."""
import argparse, hashlib, json, pathlib, re, shutil, tempfile, zipfile
import numpy as np
from nagasaki_lidar import tile_grid, uv, decode_dem, sample_grid, footprint, reconstruct

def read_digest(path):
    h=hashlib.sha256()
    with path.open('rb') as f:
        for b in iter(lambda:f.read(1<<20),b''): h.update(b)
    return h.hexdigest()

def independent_unclassified_ground(patch,coords,z,dem,rings):
    # Extract candidate ground using only original geometry and mapped exclusions.
    # DEM is read only after selection; checkerboard holdout points are not fit.
    _,_,span=tile_grid(patch)
    valid=(coords>.02).all(1)&(coords<.98).all(1)
    for r in rings:
        lo,hi=r.min(0)-1.3/span,r.max(0)+1.3/span
        valid &= ~((coords>=lo).all(1)&(coords<=hi).all(1))
    ids=np.flatnonzero(valid)
    ix=np.floor(coords[ids,0]*span/3).astype('i4');iy=np.floor(coords[ids,1]*span/3).astype('i4')
    key=iy*1000+ix
    order=np.lexsort((z[ids],key));keys=key[order];ids=ids[order]
    cells=np.split(ids,np.flatnonzero(keys[1:]!=keys[:-1])+1)
    source,tile=[],[]
    for group in cells:
        if len(group)<12: continue
        # An isolated lowest outlier is not a ground observation.
        q=group[int(.12*len(group))];end=group[int(.33*len(group))]
        if z[end]-z[q]>.44: continue
        x,y=np.floor(coords[q]*span/3).astype(int)
        source.append(q);tile.append((int(x),int(y)))
    source=np.asarray(source,dtype='i8');tile=np.asarray(tile,dtype='i4')
    if len(source)<500: raise ValueError('Too few independently selected lower-surface cells')
    assignments=((tile[:,0]//3+tile[:,1]//3)%2)==0
    if min(np.count_nonzero(assignments),np.count_nonzero(~assignments))<180:
        raise ValueError('Spatial holdout is not sufficiently populated')
    def compare(ids):
        residual=z[ids]-sample_grid(dem,coords[ids]); valid=np.isfinite(residual)
        residual=residual[valid]
        return dict(points=len(residual),medianM=float(np.median(residual)) if len(residual) else None,
                    absP90M=float(np.quantile(abs(residual),.9)) if len(residual) else None)
    calibration=source[assignments]; holdout=source[~assignments]
    return calibration,compare(calibration),compare(holdout)


def audit(source, expected_sha, sheet, patch, dem=None, declared_epsg=None, rings=(), *, with_surface=False):
    import laspy
    from rasterio.warp import transform
    from rasterio.crs import CRS
    source=pathlib.Path(source)
    if not re.fullmatch(r'01[A-Z]{2}[0-9]{4}',sheet): raise ValueError('Invalid survey sheet')
    if source.is_symlink() or not source.is_file() or not 100<source.stat().st_size<=800_000_000: raise ValueError('Expected one local bounded archive or LAS file')
    if not re.fullmatch('[a-f0-9]{64}',expected_sha) or read_digest(source)!=expected_sha: raise ValueError('Source SHA-256 mismatch')
    if len(rings)>400 or any(r.ndim!=2 or r.shape[1]!=2 or not 3<=len(r)<=40 or not np.isfinite(r).all() or (r<-.25).any() or (r>1.25).any() for r in rings): raise ValueError('Invalid mapped footprint rings')
    tile_grid(patch)
    name=re.compile(re.escape(sheet)+r'_org\.la[sz]',re.I)
    suffix=source.suffix.lower()
    with tempfile.TemporaryDirectory(prefix='nr-las-audit-') as temp:
        if suffix=='.zip':
            if source.stem.upper() not in (sheet,sheet+'_ORG.LAS'): raise ValueError('ZIP filename does not match survey sheet')
            with zipfile.ZipFile(source) as z:
                files=z.infolist()
                if len(files)>8 or any('/' in f.filename or '\\' in f.filename for f in files): raise ValueError('Unexpected archive layout')
                selected=[f for f in files if name.fullmatch(f.filename)]
                if len(selected)!=1 or any(not (name.fullmatch(f.filename) or f.filename.lower().endswith(('.txt','.pdf'))) for f in files): raise ValueError('Expected exactly one original LAS')
                info=selected[0]
                if not 227<=info.file_size<=1_450_000_000 or info.flag_bits&1: raise ValueError('LAS size or ZIP encryption is unsupported')
                path=pathlib.Path(temp)/'original.las'
                with z.open(info) as inp,path.open('wb') as out: shutil.copyfileobj(inp,out,1<<20)
                if path.stat().st_size!=info.file_size: raise ValueError('Incomplete original LAS')
        elif suffix in ('.las','.laz') and name.fullmatch(source.name):
            path=source
        else:
            raise ValueError('Unexpected original filename')
        with laspy.open(path) as h:
            header=h.header
            wkt=next((v.string for v in header.vlrs if getattr(v,'record_id',0)==2112 and hasattr(v,'string')),None)
            code=CRS.from_wkt(wkt).to_epsg() if wkt and len(wkt)<=20000 else None
            if wkt and code is None: raise ValueError('Cannot identify LAS WKT coordinate system')
            if not wkt:
                keys=next((v.geo_keys for v in header.vlrs if getattr(v,'record_id',0)==34735 and hasattr(v,'geo_keys')),())
                authority=next((k.value_offset for k in keys if k.id==3072 and k.tiff_tag_location==0),None)
                if authority is not None: code=int(authority)
            original=code is not None
            if not original:code=declared_epsg
            if code!=6669 or (declared_epsg and declared_epsg!=code): raise ValueError('Require documented JGD2011 / Japan Plane Rectangular CS I; no filename-based CRS inference')
            if not 1<=header.point_count<=40_000_000: raise ValueError('Invalid original point count')
            corner_lon,corner_lat,_=tile_grid(patch)
            ee,nn=transform('EPSG:4326','EPSG:6669',corner_lon,corner_lat)
            lo=np.array([min(ee),min(nn)]); hi=np.array([max(ee),max(nn)])
            if np.any(np.asarray(header.maxs[:2])<lo) or np.any(np.asarray(header.mins[:2])>hi): raise ValueError('Original LAS does not overlap the target')
            rgb={'red','green','blue'}<=set(header.point_format.dimension_names)
            scale=list(map(float,header.scales))
            valid_n=rgb_nonzero=0
            ground_errors=[]
            counts={}; xyz=[]; colors=[]
            building_samples=[[] for _ in rings]
            for chunk in h.chunk_iterator(200_000):
                e,n,z=map(np.asarray,(chunk.x,chunk.y,chunk.z))
                pick=(e>=lo[0])&(e<=hi[0])&(n>=lo[1])&(n<=hi[1])&np.isfinite(z)&(z>=-200)&(z<=1400)&~np.asarray(chunk.withheld,dtype=bool)
                if not np.any(pick): continue
                l,b=transform('EPSG:6669','EPSG:4326',e[pick],n[pick])
                coords=uv(l,b,patch)
                keep=(coords>=0).all(1)&(coords<=1).all(1)
                c=np.asarray(chunk.classification)[pick][keep]
                v=z[pick][keep]
                for key,num in zip(*np.unique(c,return_counts=True)):
                    counts[int(key)]=counts.get(int(key),0)+int(num)
                if with_surface:
                    xyz.append((coords[keep],v,c))
                    if rgb:
                        colors.append(np.column_stack([np.asarray(getattr(chunk,k))[pick][keep] for k in ('red','green','blue')]))
                valid_n+=len(c)
                if valid_n>1_800_000: raise ValueError('Target patch exceeds bounded audit budget')
                if rgb: rgb_nonzero+=int(np.count_nonzero((chunk.red[pick][keep]|chunk.green[pick][keep]|chunk.blue[pick][keep])!=0))
                if rings and dem is not None and np.any(c==6):
                    building=coords[keep][c==6]; levels=v[c==6]
                    above=levels-sample_grid(dem,building)
                    for i,ring in enumerate(rings):
                        f=(building>=ring.min(0)).all(1)&(building<=ring.max(0)).all(1)&(above>1.8)&(above<80)
                        if f.any(): building_samples[i].extend(above[f][footprint(building[f],ring)].tolist())
                if dem is not None and np.any(c==2):
                    dz=v[c==2]-sample_grid(dem,coords[keep][c==2]);ground_errors.extend(dz[np.isfinite(dz)].tolist())
            if not valid_n: raise ValueError('No valid points inside target patch')
    g=np.asarray(ground_errors)
    samples=[dict(footprintIndex=i,points=len(b),heightP50M=float(np.median(b)),heightP90M=float(np.quantile(b,.9))) for i,b in enumerate(building_samples) if len(b)>=16]
    doc=dict(schema=1,mode='local original survey audit only',source='Open Nagasaki / Nagasaki Prefecture',sourceURL='https://opennagasaki.nerc.or.jp/map.html',license='CC BY 4.0 after confirming resource terms',sheet=sheet,archiveSHA256=expected_sha,patch=patch,crs=code,crsOrigin='LAS header' if original else 'explicit provider metadata',
        quantizationM=scale,providerAccuracyM=None,points=valid_n,classification=counts,rgbFields=rgb,rgbValues=rgb_nonzero,distinctVerifiedRoofBuildings=None, buildingClassHeightSamples=samples,
        groundComparison=dict(points=len(g),medianM=float(np.median(g)) if len(g) else None,absP90M=float(np.quantile(abs(g),.9)) if len(g) else None),eligibleForRender=False)
    if with_surface:
        if dem is None or not rings: raise ValueError('Need independent DEM and mapped footprints')
        result=doc['groundComparison']
        coordinates,z,classes=[np.concatenate([t[i] for t in xyz]) for i in range(3)]
        if len(g)<180:
            try: anchors,train,result=independent_unclassified_ground(patch,coordinates,z,dem,rings)
            except ValueError as exc:return dict(archive=doc,state='unavailable',detail=str(exc))
            doc['groundComparison']=result
            doc['groundCalibration']=train
            doc['groundEvidence']='Independent 3m lower envelope outside all mapped outlines; separate spatial holdout'
            # Preserve original classes in archive statistics. In reconstruction only,
            # supply the independent fit group (do not add holdout ground labels).
            classes[anchors]=2
        if result['points']<180 or abs(result['medianM'])>.75 or result['absP90M']>2.0:
            return dict(archive=doc, state='unavailable', detail='Independent ground does not confirm provider height reference')
        if valid_n>1_400_000: raise ValueError('Archive patch exceeds measured-surface budget')
        pix=np.concatenate(colors) if rgb else np.zeros((valid_n,3),dtype='u1')
        if np.max(pix,initial=0)>255: pix=np.rint(pix.astype('f8')/257)
        try: surface=reconstruct(patch,coordinates,z,classes,pix.astype('u1'),dem,rings)
        except ValueError as exc: return dict(archive=doc,state='unavailable',detail=str(exc))
        if abs(surface['validatedVerticalDeltaM'])>.75:
            return dict(archive=doc,state='unavailable',detail='Independent ground anchors did not confirm vertical reference')
        return dict(archive=doc,state='ready',surface=surface)
    return doc

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('source',type=pathlib.Path); p.add_argument('--sha256',required=True); p.add_argument('--sheet',required=True)
    p.add_argument('--tile',type=int,nargs=2,required=True,metavar=('X','Y')); p.add_argument('--dem',type=pathlib.Path)
    p.add_argument('--footprints',type=pathlib.Path,help='Existing coordinate-aligned world composite JSON with footprintHints')
    p.add_argument('--provider-epsg',type=int,choices=(6669,),help='Use only when independent source metadata explicitly declares the CRS')
    p.add_argument('--mesh',action='store_true',help='Build separately attributed measured surfaces after independent DEM verification')
    a=p.parse_args()
    try:
        patch=dict(z=17,x=a.tile[0],y=a.tile[1]); rings=[]
        if a.footprints:
            if a.footprints.stat().st_size>30_000_000 or not a.dem: raise ValueError('Bounded world composite and DEM required for footprint checks')
            doc=json.loads(a.footprints.read_text('utf-8-sig'))
            if doc.get('patch')!=patch: raise ValueError('Footprint tile mismatch')
            rings=[np.array(v['ring'],dtype='f8') for v in doc['footprintHints']]
        print(json.dumps(audit(a.source,a.sha256,a.sheet,patch,decode_dem(a.dem) if a.dem else None,a.provider_epsg,rings,with_surface=a.mesh),ensure_ascii=False,allow_nan=False,indent=2))
    except (ValueError,OSError,zipfile.BadZipFile,KeyError) as exc: p.exit(2,f'Survey not verified: {exc}\n')
