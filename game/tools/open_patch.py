"""Declarative local data-patch engine (NRPatch v1).

Allows shipping tiny JSON fixes (exclude bad IDs/boxes, override heights,
correct bridge/tunnel flags, disable broken upstream sources) with zero
GB-scale asset re-hosting and zero game executable rebuilds.
"""
from __future__ import annotations
import hashlib
import json
import math
import os
import ssl
import time
from pathlib import Path
from urllib.error import HTTPError
from urllib.parse import urlparse
from urllib.request import Request, urlopen

MAX_RULES_BYTES = 2 << 20
HERE = Path(__file__).resolve().parent
DEFAULT_FILE = HERE / 'nr-patch-rules.default.json'


def _ssl_ctx():
    try:
        import certifi
        return ssl.create_default_context(cafile=certifi.where())
    except Exception:
        return ssl.create_default_context()


def _empty_rules() -> dict:
    return {
        'schema': 1,
        'revision': 'base',
        'disableSources': [],
        'excludeIds': [],
        'excludeBoxes': [],
        'heightOverrides': {},
        'altitudeOffsets': {},
        'roadFlags': {},
    }


def _validate(raw: dict) -> dict:
    if not isinstance(raw, dict) or raw.get('schema') != 1:
        raise ValueError('unsupported patch rules schema')
    out = _empty_rules()
    out['revision'] = str(raw.get('revision', 'custom'))[:64]
    out['disableSources'] = [str(s) for s in (raw.get('disableSources') or []) if isinstance(s, str)][:128]
    out['excludeIds'] = [str(s) for s in (raw.get('excludeIds') or []) if isinstance(s, str)][:4096]
    boxes = []
    for row in (raw.get('excludeBoxes') or [])[:512]:
        if isinstance(row, dict) and isinstance(row.get('bbox'), list) and len(row['bbox']) == 4:
            vals = [float(v) for v in row['bbox']]
            if all(math.isfinite(v) for v in vals) and vals[0] < vals[2] and vals[1] < vals[3]:
                boxes.append({
                    'bbox': vals,
                    'source': str(row['source']) if row.get('source') else None,
                    'role': str(row['role']) if row.get('role') else None,
                })
    out['excludeBoxes'] = boxes
    for key, val in (raw.get('heightOverrides') or {}).items():
        if isinstance(key, str) and isinstance(val, (int, float)) and 1.0 <= float(val) <= 1000.0:
            out['heightOverrides'][key] = round(float(val), 3)
    for key, val in (raw.get('altitudeOffsets') or {}).items():
        if isinstance(key, str) and isinstance(val, (int, float)) and -200.0 <= float(val) <= 200.0:
            out['altitudeOffsets'][key] = round(float(val), 3)
    for key, flags in (raw.get('roadFlags') or {}).items():
        if not isinstance(key, str) or not isinstance(flags, dict):
            continue
        clean = {}
        for bk in ('bridge', 'tunnel', 'oneWay'):
            if bk in flags and isinstance(flags[bk], bool):
                clean[bk] = flags[bk]
        if 'width' in flags and isinstance(flags['width'], (int, float)) and 2.6 <= float(flags['width']) <= 45.0:
            clean['width'] = round(float(flags['width']), 2)
        if clean:
            out['roadFlags'][key] = clean
    return out


def rules_hash(rules: dict) -> str:
    payload = json.dumps(rules, sort_keys=True, separators=(',', ':')).encode('utf-8')
    return hashlib.sha256(payload).hexdigest()[:16]


def load_rules(oe_folder: Path | str) -> dict:
    """Load local patch rules merged over bundled defaults."""
    base = _empty_rules()
    if DEFAULT_FILE.is_file():
        try:
            base = _validate(json.loads(DEFAULT_FILE.read_bytes()))
        except Exception:
            pass
    local_file = Path(oe_folder) / 'nr-patch-rules.json'
    if local_file.is_file() and local_file.stat().st_size <= MAX_RULES_BYTES:
        try:
            local = _validate(json.loads(local_file.read_bytes()))
            merged = _empty_rules()
            merged['revision'] = local['revision']
            merged['disableSources'] = sorted(set(base['disableSources']) | set(local['disableSources']))
            merged['excludeIds'] = sorted(set(base['excludeIds']) | set(local['excludeIds']))
            merged['excludeBoxes'] = base['excludeBoxes'] + local['excludeBoxes']
            merged['heightOverrides'] = {**base['heightOverrides'], **local['heightOverrides']}
            merged['altitudeOffsets'] = {**base['altitudeOffsets'], **local['altitudeOffsets']}
            merged['roadFlags'] = {**base['roadFlags'], **local['roadFlags']}
            merged['hash'] = rules_hash(merged)
            return merged
        except Exception:
            pass
    base['hash'] = rules_hash(base)
    return base


def fetch_rules(url: str, oe_folder: Path | str, timeout: float = 8.0) -> dict:
    """Optionally refresh nr-patch-rules.json over strict HTTPS with ETag/304."""
    parsed = urlparse(url or '')
    if parsed.scheme != 'https' or not parsed.hostname or parsed.username or parsed.password:
        return {'status': 'disabled', 'updated': False}
    target = Path(oe_folder) / 'nr-patch-rules.json'
    meta_file = Path(oe_folder) / 'nr-patch-rules.meta.json'
    prev = {}
    if meta_file.is_file():
        try:
            prev = json.loads(meta_file.read_bytes())
        except Exception:
            prev = {}
    headers = {'User-Agent': 'NightRelay patch reader/0.3', 'Accept': 'application/json'}
    if prev.get('etag') and target.is_file():
        headers['If-None-Match'] = str(prev['etag'])
    elif prev.get('lastModified') and target.is_file():
        headers['If-Modified-Since'] = str(prev['lastModified'])
    try:
        with urlopen(Request(url, headers=headers), timeout=timeout, context=_ssl_ctx()) as resp:
            raw = resp.read(MAX_RULES_BYTES + 1)
            if len(raw) > MAX_RULES_BYTES:
                raise ValueError('patch rules exceed 2 MiB limit')
            validated = _validate(json.loads(raw))
            target.parent.mkdir(parents=True, exist_ok=True)
            tmp = target.with_suffix('.tmp')
            tmp.write_bytes(json.dumps(validated, ensure_ascii=False, indent=2).encode('utf-8'))
            os.replace(tmp, target)
            meta = {
                'url': url,
                'etag': resp.headers.get('ETag') or '',
                'lastModified': resp.headers.get('Last-Modified') or '',
                'checked': int(time.time()),
                'revision': validated['revision'],
                'hash': rules_hash(validated),
            }
            meta_file.write_bytes(json.dumps(meta, indent=2).encode('utf-8'))
            return {'status': 'updated', 'updated': True, 'revision': validated['revision'], 'hash': meta['hash']}
    except HTTPError as exc:
        if exc.code == 304:
            prev['checked'] = int(time.time())
            meta_file.parent.mkdir(parents=True, exist_ok=True)
            meta_file.write_bytes(json.dumps(prev, indent=2).encode('utf-8'))
            return {'status': 'not-modified', 'updated': False, 'revision': prev.get('revision', 'base')}
        return {'status': 'error', 'updated': False, 'error': f'HTTP {exc.code}'}
    except Exception as exc:
        return {'status': 'error', 'updated': False, 'error': f'{type(exc).__name__}: {exc}'}


def _in_box(lon: float, lat: float, bbox: list[float]) -> bool:
    return bbox[0] <= lon <= bbox[2] and bbox[1] <= lat <= bbox[3]


def apply_rules(tile, data: dict, rules: dict | None = None) -> dict:
    """Apply declarative patch rules to a published tile dict in-place."""
    if rules is None:
        rules = load_rules(tile.folder)
    exclude_ids = set(rules.get('excludeIds') or ())
    exclude_boxes = rules.get('excludeBoxes') or []
    height_ovr = rules.get('heightOverrides') or {}
    alt_off = rules.get('altitudeOffsets') or {}
    road_flags = rules.get('roadFlags') or {}

    stats = {'excluded': 0, 'heights': 0, 'altitudes': 0, 'roads': 0}
    if not (exclude_ids or exclude_boxes or height_ovr or alt_off or road_flags):
        data['patchRevision'] = rules.get('hash', rules_hash(rules))
        return stats

    def drop_by_box(role: str, src: str | None, lon: float, lat: float) -> bool:
        for bx in exclude_boxes:
            if bx.get('role') and bx['role'] != role:
                continue
            if bx.get('source') and bx['source'] != src:
                continue
            if _in_box(lon, lat, bx['bbox']):
                return True
        return False

    new_bldgs = []
    for b in data.get('buildings', []):
        bid = str(b.get('id', ''))
        src = b.get('openSource')
        if bid in exclude_ids:
            stats['excluded'] += 1
            continue
        ring = b.get('ring')
        if exclude_boxes and ring and len(ring) >= 1:
            lon, lat = tile.to_geo(ring[0][0], ring[0][1])
            if drop_by_box('buildings', src, lon, lat):
                stats['excluded'] += 1
                continue
        if bid in height_ovr:
            h = height_ovr[bid]
            b['height'] = h
            b['observedHeight'] = h
            b['heightProvenance'] = 'open:nr-patch'
            stats['heights'] += 1
        off = alt_off.get(bid, alt_off.get(src, 0.0)) if alt_off else 0.0
        if off and isinstance(b.get('openAltitude'), (int, float)):
            b['openAltitude'] = round(float(b['openAltitude']) + float(off), 3)
            stats['altitudes'] += 1
        new_bldgs.append(b)
    data['buildings'] = new_bldgs

    new_roads = []
    for r in data.get('roads', []):
        sid = str(r.get('segId', ''))
        if sid in exclude_ids:
            stats['excluded'] += 1
            continue
        if sid in road_flags:
            r.update(road_flags[sid])
            stats['roads'] += 1
        new_roads.append(r)
    data['roads'] = new_roads

    new_assets = []
    for a in data.get('assets', []):
        aid = str(a.get('id', ''))
        src = a.get('openSource')
        geo = a.get('geo')
        if aid in exclude_ids:
            stats['excluded'] += 1
            continue
        if exclude_boxes and isinstance(geo, list) and len(geo) == 2 and drop_by_box('assets', src, geo[0], geo[1]):
            stats['excluded'] += 1
            continue
        off = alt_off.get(aid, alt_off.get(src, 0.0)) if alt_off else 0.0
        if off and isinstance(a.get('openAltitude'), (int, float)):
            a['openAltitude'] = round(float(a['openAltitude']) + float(off), 3)
            stats['altitudes'] += 1
        new_assets.append(a)
    data['assets'] = new_assets

    data['patchRevision'] = rules.get('hash', rules_hash(rules))
    return stats
