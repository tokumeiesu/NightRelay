
"""Sample coarse incidence (never camera geometry) where the same-band official detector mask permits."""
import hashlib
import json
import math
from pathlib import Path
import sys

from sentinel_view_angles import parse_tile_metadata, sample_points

BANDS = {'B02':1, 'B03':2, 'B04':3}

def pixel_centers(tile):
    if tile.get('z') != 14 or any(type(tile.get(k)) is not int or not 0 <= tile[k] < 16384 for k in ('x','y')):
        raise ValueError('invalid Sentinel view sampling tile')
    def lon(v):
        return 360*v/16384-180
    def lat(v):
        return math.degrees(math.atan(math.sinh(math.pi*(1-2*v/16384))))
    return [(lon(tile['x']+x),lat(tile['y']+y)) for y in (.15,.5,.85) for x in (.15,.5,.85)]

def run(doc, home):
    pts = pixel_centers(doc['tile'])
    requests = doc['scenes']
    if not isinstance(requests,list) or len(requests) > 5:
        raise ValueError('invalid number of angle acquisitions')
    output = []
    for req in requests:
        i = req.get('index')
        if type(i) is not int or not 0 <= i < 5:
            raise ValueError('invalid acquisition cache index')
        try:
            xml = (home / f'{i}-meta.xml').read_bytes()
            meta = parse_tile_metadata(xml, expected_tile_id=req.get('tileId'),
                   expected_datetime=req['time'], expected_mgrs=req['mgrs'], expected_spacecraft=req['sensor'])
        except (OSError, TypeError, ValueError, KeyError) as exc:
            print('Sentinel-2 viewing incidence not used: '+str(exc)[:115],file=sys.stderr)
            continue
        directions = {}
        for band, number in BANDS.items():
            path = home / f'{i}-{band}.jp2'
            if not path.is_file():
                continue
            try:
                hits=sample_points(meta,pts,band_id=number,mask_path=path)
                if any(hits):
                    directions[band]=[dict(detector=h['detector_id'],enu=h['enu']) if h and h['confidence']=='detector-mask' else None for h in hits]
            except (OSError, TypeError, ValueError, RuntimeError) as e:
                print('Sentinel-2 detector footprint not used: '+str(e)[:115],file=sys.stderr)
        if directions:
            output.append(dict(id=req['id'],date=req['date'],sensor=req['sensor'],time=req['time'],mgrs=meta.mgrs,
                orbit=req['orbit'],absoluteOrbit=meta.absolute_orbit,tileId=meta.tile_id,
                spacingM=5000,xmlSHA256=hashlib.sha256(xml).hexdigest(),directions=directions))
    return output

if __name__ == '__main__':
    print(json.dumps(run(json.loads(Path(sys.argv[1]).read_bytes()),Path(sys.argv[2])),
        ensure_ascii=True,allow_nan=False,separators=(',',':')))
