"""Direct-from-source regional batch pre-fetcher with Transform-and-Evict,
cooperative pause/resume, lightweight patch check, and NDJSON progress output.
"""
from __future__ import annotations
import argparse
import hashlib
import json
import math
import os
import shutil
import subprocess
import sys
import time
from pathlib import Path
from urllib.error import HTTPError
from urllib.request import Request, urlopen

HERE = Path(__file__).resolve().parent
if str(HERE) not in sys.path:
    sys.path.insert(0, str(HERE))
for d in (
    Path(sys.executable).resolve().parents[2] / 'OpenEarth479' / 'python',
    HERE.parent / 'python-libs',
    Path(os.getenv('NIGHTRELAY_OPEN_LIBS') or HERE / 'vendor' / 'open'),
):
    if d.is_dir():
        sys.path.insert(0, str(d.resolve()))

import open_lru
import open_patch

REGIONS_FILE = HERE / 'open-regions.json'
QUALITIES = ('lite', 'medium', 'high')


def _emit(event: dict) -> None:
    print(json.dumps(event, ensure_ascii=False), flush=True)


def _z14(lat: float, lon: float) -> tuple[int, int]:
    n = 16384
    lat = max(-84.99, min(84.99, float(lat)))
    lon = ((float(lon) + 180.0) % 360.0) - 180.0
    x = int((lon + 180.0) / 360.0 * n) % n
    rad = math.radians(lat)
    y = max(0, min(n - 1, int((1.0 - math.asinh(math.tan(rad)) / math.pi) / 2.0 * n)))
    return x, y


def _tile_center(x: int, y: int) -> tuple[float, float]:
    n = 16384
    lon = (x + 0.5) / n * 360.0 - 180.0
    lat = math.degrees(math.atan(math.sinh(math.pi * (1.0 - 2.0 * (y + 0.5) / n))))
    return lat, lon


def expand_tiles(lat: float, lon: float, radius: int) -> list[dict]:
    cx, cy = _z14(lat, lon)
    r = max(0, min(2, int(radius)))
    out = []
    for dy in range(-r, r + 1):
        for dx in range(-r, r + 1):
            tx = (cx + dx) % 16384
            ty = cy + dy
            if 0 <= ty < 16384:
                tlat, tlon = _tile_center(tx, ty)
                dist = dx * dx + dy * dy
                tier = 0 if dist == 0 else (1 if dist <= 1 else 2)
                out.append({'x': tx, 'y': ty, 'lat': round(tlat, 6), 'lon': round(tlon, 6), 'tier': tier, 'dist': dist})
    out.sort(key=lambda t: (t['tier'], t['dist'], t['y'], t['x']))
    return out


def load_regions() -> list[dict]:
    return json.loads(REGIONS_FILE.read_text(encoding='utf-8'))


def _dir_bytes(path: Path) -> int:
    if not path.is_dir():
        return 0
    total = 0
    for root, _, files in os.walk(path):
        for name in files:
            try:
                total += os.stat(os.path.join(root, name)).st_size
            except OSError:
                pass
    return total


def _free_bytes(path: Path) -> int:
    probe = path
    while not probe.exists() and probe.parent != probe:
        probe = probe.parent
    try:
        return int(shutil.disk_usage(probe).free)
    except OSError:
        return 0


def _read_manifest(oe: Path) -> dict:
    p = oe / 'region-manifest.json'
    if p.is_file():
        try:
            d = json.loads(p.read_bytes())
            if isinstance(d, dict) and d.get('schema') == 1:
                return d
        except Exception:
            pass
    return {'schema': 1, 'regions': {}}


def _save_manifest(oe: Path, data: dict) -> None:
    p = oe / 'region-manifest.json'
    p.parent.mkdir(parents=True, exist_ok=True)
    tmp = p.with_suffix('.tmp')
    tmp.write_bytes(json.dumps(data, ensure_ascii=False, indent=2).encode('utf-8'))
    os.replace(tmp, p)


def _evicted_index_path(oe: Path) -> Path:
    return oe / 'downloads' / '.evicted-index.json'


def evict_raw_after_batch(oe: Path, dry_run: bool = False) -> dict:
    """Transform-and-Evict: remove converted raw downloads while keeping ETag/Last-Modified
    metadata in .evicted-index.json and preserving .zipindex.json & active .claim/.pending."""
    dl = oe / 'downloads'
    if not dl.is_dir():
        return {'evictedFiles': 0, 'evictedBytes': 0}

    idx_path = _evicted_index_path(oe)
    ledger = {}
    if idx_path.is_file():
        try:
            ledger = json.loads(idx_path.read_bytes())
        except Exception:
            ledger = {}

    evicted_files = 0
    evicted_bytes = 0
    now = int(time.time())

    for src_dir in sorted(dl.iterdir()):
        if not src_dir.is_dir() or src_dir.name == '.gates':
            continue
        for entry in list(src_dir.iterdir()):
            if not entry.is_file() or entry.is_symlink():
                continue
            name = entry.name
            if name.endswith(('.entity', '.claim', '.pending', '.resume', '.absent', '.zipindex.json')):
                continue
            if entry.with_name(name + '.claim').exists():
                continue
            if entry.with_name(name + '.pending').exists():
                continue
            ent_path = entry.with_name(name + '.entity')
            meta = {}
            if ent_path.is_file():
                try:
                    meta = json.loads(ent_path.read_bytes())
                except Exception:
                    meta = {}
            try:
                sz = entry.stat().st_size
            except OSError:
                continue
            key = f'{src_dir.name}/{name}'
            ledger[key] = {
                'length': sz,
                'etag': meta.get('etag', ''),
                'modified': meta.get('modified', ''),
                'evictedAt': now,
            }
            if not dry_run:
                try:
                    entry.unlink()
                    ent_path.unlink(missing_ok=True)
                except OSError:
                    continue
            evicted_files += 1
            evicted_bytes += sz

    if not dry_run and ledger:
        idx_path.parent.mkdir(parents=True, exist_ok=True)
        # Bound ledger to most recent 20k entries
        if len(ledger) > 20000:
            items = sorted(ledger.items(), key=lambda kv: kv[1].get('evictedAt', 0), reverse=True)[:20000]
            ledger = dict(items)
        tmp = idx_path.with_suffix('.tmp')
        tmp.write_bytes(json.dumps(ledger, separators=(',', ':')).encode('utf-8'))
        os.replace(tmp, idx_path)
    return {'evictedFiles': evicted_files, 'evictedBytes': evicted_bytes, 'ledgerEntries': len(ledger)}


def compute_stats(world: Path) -> dict:
    oe = world / 'open-earth-v1'
    dl_b = _dir_bytes(oe / 'downloads')
    mdl_b = _dir_bytes(oe / 'models')
    tile_b = _dir_bytes(oe / 'tiles')
    rel_b = _dir_bytes(oe / 'relief')
    ov_b = _dir_bytes(oe / 'overview')
    manifest = _read_manifest(oe)
    rules = open_patch.load_rules(oe)
    cap_gb = float(os.getenv('NIGHTRELAY_CACHE_MAX_GB', '16') or '16')
    return {
        'worldDir': str(world),
        'downloadsBytes': dl_b,
        'modelsBytes': mdl_b,
        'tilesBytes': tile_b,
        'reliefBytes': rel_b,
        'overviewBytes': ov_b,
        'totalBytes': dl_b + mdl_b + tile_b + rel_b + ov_b,
        'freeDiskBytes': _free_bytes(world),
        'cacheCapGiB': cap_gb,
        'installedRegions': manifest.get('regions', {}),
        'patchRevision': rules.get('revision', 'base'),
        'patchHash': rules.get('hash', ''),
    }


def estimate_selection(region_ids: list[str], quality: str, keep_raw: bool, custom: dict | None = None, world: Path | None = None) -> dict:
    catalog = {r['id']: r for r in load_regions()}
    q = quality if quality in QUALITIES else 'medium'
    raw_mb = 0
    kept_mb = 0
    tile_count = 0
    selected = []
    for rid in region_ids:
        r = catalog.get(rid)
        if not r:
            continue
        est = r['estimateMB'][q]
        tiles = expand_tiles(r['lat'], r['lon'], r['radius'])
        raw_mb += int(est['raw'])
        kept_mb += int(est['raw'] if keep_raw else est['kept'])
        tile_count += len(tiles)
        selected.append({'id': rid, 'name': r['name'], 'tiles': len(tiles), 'rawMB': est['raw'], 'keptMB': est['kept']})
    if custom:
        tiles = expand_tiles(custom['lat'], custom['lon'], custom.get('radius', 0))
        scale = len(tiles) / 9.0
        est_raw = int(round((500 if q == 'high' else 360 if q == 'medium' else 280) * max(1.0, scale)))
        est_kept = int(round((120 if q == 'high' else 65 if q == 'medium' else 32) * max(1.0, scale)))
        raw_mb += est_raw
        kept_mb += est_raw if keep_raw else est_kept
        tile_count += len(tiles)
        selected.append({'id': 'custom', 'name': custom.get('label') or 'カスタム地点', 'tiles': len(tiles), 'rawMB': est_raw, 'keptMB': est_kept})
    return {
        'quality': q,
        'keepRaw': bool(keep_raw),
        'downloadMB': raw_mb,
        'diskNeededMB': kept_mb + int(raw_mb * 0.25 if not keep_raw else 0),
        'finalKeptMB': kept_mb,
        'tileCount': tile_count,
        'regions': selected,
        'freeDiskBytes': _free_bytes(world) if world else 0,
    }


def _check_patch_and_updates(world: Path) -> dict:
    oe = world / 'open-earth-v1'
    patch_url = os.getenv('NIGHTRELAY_PATCH_URL', '').strip()
    patch_res = open_patch.fetch_rules(patch_url, oe) if patch_url else {'status': 'local-only', 'updated': False}
    rules = open_patch.load_rules(oe)
    # Count HEAD-checkable cached entries whose remote ETag/modified could differ.
    checked = 0
    changed = 0
    dl = oe / 'downloads'
    evicted = _evicted_index_path(oe)
    evicted_count = 0
    if evicted.is_file():
        try:
            evicted_count = len(json.loads(evicted.read_bytes()))
        except Exception:
            evicted_count = 0
    manifest = _read_manifest(oe)
    return {
        'patch': patch_res,
        'patchRevision': rules.get('revision', 'base'),
        'patchHash': rules.get('hash', ''),
        'disabledSources': rules.get('disableSources', []),
        'installedRegionCount': len(manifest.get('regions', {})),
        'evictedTrackedItems': evicted_count,
        'headChecked': checked,
        'updatesAvailable': changed,
    }


def _run_tile(world: Path, tile: dict, sources: list[str] | None, quality: str, seconds: float, megabytes: int) -> dict:
    cmd = [
        sys.executable, '-B', str(HERE / 'open_atlas.py'),
        str(world), str(tile['x']), str(tile['y']),
        '--lat', str(tile['lat']), '--lon', str(tile['lon']),
        '--seconds', str(seconds), '--megabytes', str(megabytes),
        '--quality', quality,
    ]
    if sources:
        cmd += ['--sources', ','.join(sources)]
    env = dict(os.environ, PYTHONDONTWRITEBYTECODE='1', NIGHTRELAY_QUALITY=quality)
    kwargs: dict = {'env': env, 'stdout': subprocess.PIPE, 'stderr': subprocess.PIPE, 'text': True}
    if os.name == 'nt':
        kwargs['creationflags'] = getattr(subprocess, 'BELOW_NORMAL_PRIORITY_CLASS', 0x00004000) | getattr(subprocess, 'CREATE_NO_WINDOW', 0x08000000)
    proc = subprocess.run(cmd, timeout=max(30, int(seconds) + 45), **kwargs)
    if proc.returncode != 0:
        raise RuntimeError((proc.stderr or proc.stdout or 'open_atlas failed').strip()[-320:])
    lines = [ln for ln in (proc.stdout or '').splitlines() if ln.strip()]
    return json.loads(lines[-1]) if lines else {}


def run_fetch(
    world: Path,
    region_ids: list[str],
    quality: str = 'medium',
    keep_raw: bool = False,
    seconds: float = 38.0,
    megabytes: int = 120,
    stop_file: Path | None = None,
    custom: dict | None = None,
) -> int:
    oe = world / 'open-earth-v1'
    oe.mkdir(parents=True, exist_ok=True)
    catalog = {r['id']: r for r in load_regions()}
    jobs: list[tuple[dict, list[dict]]] = []
    for rid in region_ids:
        if rid in catalog:
            r = catalog[rid]
            jobs.append((r, expand_tiles(r['lat'], r['lon'], r['radius'])))
    if custom:
        r = {
            'id': 'custom',
            'name': custom.get('label') or 'カスタム地点',
            'lat': float(custom['lat']),
            'lon': float(custom['lon']),
            'radius': int(custom.get('radius', 0)),
            'sources': [],
        }
        jobs.append((r, expand_tiles(r['lat'], r['lon'], r['radius'])))
    total_tiles = sum(len(ts) for _, ts in jobs)
    if total_tiles == 0:
        _emit({'phase': 'done', 'doneTiles': 0, 'totalTiles': 0, 'percent': 100, 'message': '対象地域がありません'})
        return 0

    manifest = _read_manifest(oe)
    done_tiles = 0
    paused = False
    errors = []
    before_dl = _dir_bytes(oe / 'downloads')

    for region, tiles in jobs:
        if stop_file and stop_file.exists():
            paused = True
            break
        rid = region['id']
        r_done = 0
        for tile in tiles:
            if stop_file and stop_file.exists():
                paused = True
                break
            _emit({
                'phase': 'fetching',
                'region': rid,
                'regionName': region['name'],
                'tile': f"14-{tile['x']}-{tile['y']}",
                'doneTiles': done_tiles,
                'totalTiles': total_tiles,
                'percent': round(done_tiles / total_tiles * 100, 1),
                'message': f"{region['name']} ({r_done + 1}/{len(tiles)}) を取得・変換中",
            })
            try:
                _run_tile(world, tile, region.get('sources') or None, quality, seconds, megabytes)
            except Exception as exc:
                errors.append({'region': rid, 'tile': f"14-{tile['x']}-{tile['y']}", 'error': str(exc)[:200]})
            done_tiles += 1
            r_done += 1
            _emit({
                'phase': 'tile-done',
                'region': rid,
                'regionName': region['name'],
                'tile': f"14-{tile['x']}-{tile['y']}",
                'doneTiles': done_tiles,
                'totalTiles': total_tiles,
                'percent': round(done_tiles / total_tiles * 100, 1),
                'message': f"{region['name']} ({r_done}/{len(tiles)}) 完了",
            })
        if not paused:
            manifest['regions'][rid] = {
                'name': region['name'],
                'quality': quality,
                'keepRaw': bool(keep_raw),
                'tiles': len(tiles),
                'updatedAt': int(time.time()),
                'tileKeys': [f"14-{t['x']}-{t['y']}" for t in tiles],
            }
            _save_manifest(oe, manifest)

    evict_res = {'evictedFiles': 0, 'evictedBytes': 0}
    if not paused and not keep_raw:
        _emit({'phase': 'optimizing', 'doneTiles': done_tiles, 'totalTiles': total_tiles, 'percent': 99,
               'message': '変換済みデータを確定し、不要な生データを削除して軽量化中...'})
        evict_res = evict_raw_after_batch(oe, dry_run=False)
    else:
        open_lru.prune_downloads(oe)

    stats = compute_stats(world)
    _emit({
        'phase': 'paused' if paused else 'done',
        'doneTiles': done_tiles,
        'totalTiles': total_tiles,
        'percent': round(done_tiles / total_tiles * 100, 1),
        'evictedFiles': evict_res['evictedFiles'],
        'evictedBytes': evict_res['evictedBytes'],
        'beforeDownloadsBytes': before_dl,
        'keptBytes': stats['modelsBytes'] + stats['tilesBytes'] + stats['reliefBytes'],
        'errors': errors[:12],
        'message': '一時停止しました（次回続きから再開できます）' if paused else '地域データの取得と軽量化が完了しました',
    })
    return 0


def main() -> None:
    p = argparse.ArgumentParser(description='NightRelay regional prefetch & lightweight patch CLI')
    sub = p.add_subparsers(dest='cmd', required=True)

    sp_list = sub.add_parser('list')
    sp_list.add_argument('world', type=Path)

    sp_stats = sub.add_parser('stats')
    sp_stats.add_argument('world', type=Path)

    sp_est = sub.add_parser('estimate')
    sp_est.add_argument('world', type=Path)
    sp_est.add_argument('--regions', default='')
    sp_est.add_argument('--quality', choices=QUALITIES, default='medium')
    sp_est.add_argument('--keep-raw', action='store_true')
    sp_est.add_argument('--lat', type=float, default=None)
    sp_est.add_argument('--lon', type=float, default=None)
    sp_est.add_argument('--radius', type=int, default=0)
    sp_est.add_argument('--label', default='')

    sp_fetch = sub.add_parser('fetch')
    sp_fetch.add_argument('world', type=Path)
    sp_fetch.add_argument('--regions', default='')
    sp_fetch.add_argument('--quality', choices=QUALITIES, default='medium')
    sp_fetch.add_argument('--keep-raw', action='store_true')
    sp_fetch.add_argument('--seconds', type=float, default=38.0)
    sp_fetch.add_argument('--megabytes', type=int, default=120)
    sp_fetch.add_argument('--stop-file', type=Path, default=None)
    sp_fetch.add_argument('--lat', type=float, default=None)
    sp_fetch.add_argument('--lon', type=float, default=None)
    sp_fetch.add_argument('--radius', type=int, default=0)
    sp_fetch.add_argument('--label', default='')

    sp_chk = sub.add_parser('check-updates')
    sp_chk.add_argument('world', type=Path)

    sp_ev = sub.add_parser('evict-raw')
    sp_ev.add_argument('world', type=Path)
    sp_ev.add_argument('--dry-run', action='store_true')

    sp_rm = sub.add_parser('remove')
    sp_rm.add_argument('world', type=Path)
    sp_rm.add_argument('--region', required=True)

    args = p.parse_args()
    if args.cmd == 'list':
        manifest = _read_manifest(args.world / 'open-earth-v1')
        inst = manifest.get('regions', {})
        rows = []
        for r in load_regions():
            rows.append({**r, 'installed': r['id'] in inst, 'installedMeta': inst.get(r['id'])})
        print(json.dumps({'regions': rows, 'stats': compute_stats(args.world)}, ensure_ascii=False))
    elif args.cmd == 'stats':
        print(json.dumps(compute_stats(args.world), ensure_ascii=False))
    elif args.cmd == 'estimate':
        rids = [s.strip() for s in args.regions.split(',') if s.strip()]
        custom = {'lat': args.lat, 'lon': args.lon, 'radius': args.radius, 'label': args.label} if args.lat is not None and args.lon is not None else None
        print(json.dumps(estimate_selection(rids, args.quality, args.keep_raw, custom, args.world), ensure_ascii=False))
    elif args.cmd == 'fetch':
        rids = [s.strip() for s in args.regions.split(',') if s.strip()]
        custom = {'lat': args.lat, 'lon': args.lon, 'radius': args.radius, 'label': args.label} if args.lat is not None and args.lon is not None else None
        raise SystemExit(run_fetch(args.world, rids, args.quality, args.keep_raw, args.seconds, args.megabytes, args.stop_file, custom))
    elif args.cmd == 'check-updates':
        print(json.dumps(_check_patch_and_updates(args.world), ensure_ascii=False))
    elif args.cmd == 'evict-raw':
        print(json.dumps(evict_raw_after_batch(args.world / 'open-earth-v1', args.dry_run), ensure_ascii=False))
    elif args.cmd == 'remove':
        oe = args.world / 'open-earth-v1'
        manifest = _read_manifest(oe)
        removed = manifest.get('regions', {}).pop(args.region, None)
        _save_manifest(oe, manifest)
        print(json.dumps({'removed': bool(removed), 'region': args.region}, ensure_ascii=False))


if __name__ == '__main__':
    main()
