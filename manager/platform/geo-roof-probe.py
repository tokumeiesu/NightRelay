"""Readiness of the exact geodata Python used by the building scene worker."""
from importlib.metadata import version
from pathlib import Path
import importlib
import importlib.util
import io
import json
import re
import sys


def bounds(v, lo, hi):
    vals = re.match(r'^(\d+)\.(\d+)', v)
    return vals is not None and lo <= tuple(map(int, vals.groups())) < hi


def message(exc, maxlen=200):
    lines=str(exc).splitlines()
    return (lines[0] if lines else type(exc).__name__)[:maxlen]


def probe():
    targets = {
        'numpy': ('numpy', (1, 24), (3, 0)),
        'pillow': ('PIL.Image', (10, 0), (14, 0)),
        'shapely': ('shapely', (2, 0), (3, 0)),
        'rasterio': ('rasterio', (1, 4), (2, 0)),
    }
    versions, errors = {}, {}
    loaded = {}
    for name, (module, low, high) in targets.items():
        try:
            current = version(name)
            if not bounds(current, low, high):
                raise RuntimeError(f'{current}; expected at least {low[0]}.{low[1]} and below {high[0]}')
            loaded[name] = importlib.import_module(module)
            versions[name] = current
        except Exception as exc:
            errors[name] = f'{type(exc).__name__}: {message(exc)}'
    if errors:
        return {'ready': False, 'versions': versions, 'errors': errors}
    np, image, shapes, raster = (loaded[k] for k in targets)
    try:
        img = image.new('RGB', (16, 16), (122, 105, 92))
        data = io.BytesIO()
        img.save(data, format='JPEG')
        with image.open(io.BytesIO(data.getvalue())) as decoded:
            if np.asarray(decoded.convert('RGB'), dtype='uint8').shape != (16, 16, 3):
                raise RuntimeError('JPEG decode or array bridge')
    except Exception as exc:
        errors['pillow'] = f'JPEG: {type(exc).__name__}: {message(exc,180)}'
    try:
        footprint = shapes.Polygon([(1, 1), (4, 1), (4, 4), (1, 4)])
        if not shapes.contains_xy(footprint, 2, 2) or shapes.contains_xy(footprint, 5, 5):
            raise RuntimeError('contains_xy did not distinguish interior')
        rows = shapes.STRtree([footprint]).query(shapes.Point(2, 2))
        if np.asarray(rows).tolist() != [0]:
            raise RuntimeError('Shapely 2 index-returning STRtree required')
    except Exception as exc:
        errors['shapely'] = f'GEOS: {type(exc).__name__}: {message(exc,180)}'
    if 'shapely' not in errors:
        try:
            from rasterio.features import rasterize
            from rasterio.transform import from_origin
            from rasterio.io import MemoryFile
            m = rasterize([(footprint, 1)], out_shape=(8, 8), dtype='uint8')
            if int(np.count_nonzero(m)) != 9:
                raise RuntimeError('Rasterio/NumPy raster operation')
            with MemoryFile() as mem:
                with mem.open(driver='GTiff', width=8, height=8, count=1, dtype='uint8',
                              transform=from_origin(100, 200, 1, 1)) as ds:
                    ds.write(m, 1)
                with mem.open() as ds:
                    if not np.array_equal(m, ds.read(1)):
                        raise RuntimeError('Rasterio/GDAL TIFF bridge')
        except Exception as exc:
            errors['rasterio'] = f'GDAL: {type(exc).__name__}: {message(exc,180)}'
    # An importable dependency set alone does not ensure the actual module
    # reached by Manager launch imports successfully on this interpreter.
    if not errors:
        try:
            worker = Path(__file__).resolve().parents[2]/'game'/'tools'/'building-recovery.py'
            sys.path.insert(0, str(worker.parent))
            spec = importlib.util.spec_from_file_location('nr_building_recovery_probe', worker)
            if spec is None or spec.loader is None:
                raise RuntimeError('building recovery worker not found')
            module = importlib.util.module_from_spec(spec)
            spec.loader.exec_module(module)
        except Exception as exc:
            errors['worker'] = f'{type(exc).__name__}: {message(exc,180)}'
    return {'ready': not errors, 'versions': versions, 'errors': errors}


if __name__ == '__main__':
    print(json.dumps(probe(), ensure_ascii=True, separators=(',', ':')))
