"""Bounded LRU cache manager for open-earth-v1/downloads only.

Never touches imports/, tiles/, models/, relief/, overview/, jobs/,
SaveGames/, or any file holding an active .claim lock or recent mtime/access.
"""
from __future__ import annotations
import argparse
import json
import os
import time
from pathlib import Path

DEFAULT_MAX_GB = 16.0
LOW_WATER_RATIO = 0.85
ACTIVE_PROTECT_S = 600
PENDING_MAX_AGE_S = 7 * 86400
ABSENT_MAX_AGE_S = 14 * 86400
SWEEP_INTERVAL_S = 900
SIDECAR_SUFFIXES = ('.entity', '.claim', '.pending', '.resume', '.absent')


def _read_json(path: Path) -> dict:
    try:
        if path.stat().st_size < 4096:
            data = json.loads(path.read_bytes())
            return data if isinstance(data, dict) else {}
    except (OSError, ValueError):
        pass
    return {}


def _write_atomic(path: Path, data: dict) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    tmp = path.with_name(f'{path.name}.{os.getpid()}.{os.urandom(4).hex()}.tmp')
    try:
        tmp.write_bytes(json.dumps(data, separators=(',', ':')).encode('utf-8'))
        os.replace(tmp, path)
    finally:
        if tmp.exists():
            try:
                tmp.unlink()
            except OSError:
                pass


def _is_sidecar(name: str) -> bool:
    return any(name.endswith(sfx) for sfx in SIDECAR_SUFFIXES) or '.claim.old-' in name


def _base_claim_exists(path: Path) -> bool:
    return path.with_name(path.name + '.claim').exists()


def _max_bytes_from_env() -> int:
    raw = os.environ.get('NIGHTRELAY_CACHE_MAX_GB', '').strip()
    try:
        gb = float(raw) if raw else DEFAULT_MAX_GB
    except ValueError:
        gb = DEFAULT_MAX_GB
    gb = max(1.0, min(200.0, gb))
    return int(gb * (1 << 30))


def _try_lock(lock_path: Path):
    lock_path.parent.mkdir(parents=True, exist_ok=True)
    fp = lock_path.open('a+b')
    try:
        fp.seek(0)
        if os.name == 'nt':
            import msvcrt
            msvcrt.locking(fp.fileno(), msvcrt.LK_NBLCK, 1)
        else:
            import fcntl
            fcntl.flock(fp.fileno(), fcntl.LOCK_EX | fcntl.LOCK_NB)
        return fp
    except OSError:
        fp.close()
        return None


def _unlock(fp) -> None:
    if fp is None:
        return
    try:
        fp.seek(0)
        if os.name == 'nt':
            import msvcrt
            msvcrt.locking(fp.fileno(), msvcrt.LK_UNLCK, 1)
        else:
            import fcntl
            fcntl.flock(fp.fileno(), fcntl.LOCK_UN)
    except OSError:
        pass
    finally:
        fp.close()


def prune_downloads(
    oe_folder: Path | str,
    max_bytes: int | None = None,
    force: bool = False,
    dry_run: bool = False,
    now: float | None = None,
) -> dict:
    """Enforce an LRU byte cap on <oe_folder>/downloads."""
    root = Path(oe_folder) / 'downloads'
    if not root.is_dir():
        return {'status': 'missing', 'totalBytes': 0, 'evictedFiles': 0, 'evictedBytes': 0}

    ts = time.time() if now is None else float(now)
    cap = _max_bytes_from_env() if max_bytes is None else max(1, int(max_bytes))
    state_path = root / '.lru-state.json'

    if not force and not dry_run:
        prev = _read_json(state_path)
        if ts - float(prev.get('lastRun', 0) or 0) < SWEEP_INTERVAL_S:
            return {'status': 'throttled', 'totalBytes': int(prev.get('afterBytes', 0) or 0),
                    'evictedFiles': 0, 'evictedBytes': 0}

    lock_fp = None if dry_run else _try_lock(root / '.gates' / 'lru.lock')
    if not dry_run and lock_fp is None:
        return {'status': 'busy', 'totalBytes': 0, 'evictedFiles': 0, 'evictedBytes': 0}

    try:
        stale_removed = 0
        stale_bytes = 0
        entries: list[tuple[float, int, int, Path]] = []
        total_bytes = 0

        for src_dir in sorted(root.iterdir()):
            if not src_dir.is_dir() or src_dir.name == '.gates':
                continue
            for entry in list(src_dir.iterdir()):
                if not entry.is_file() or entry.is_symlink():
                    continue
                name = entry.name
                try:
                    st = entry.stat()
                except OSError:
                    continue

                if name.endswith(('.pending', '.resume')):
                    base_name = name.rsplit('.', 1)[0]
                    base = entry.with_name(base_name)
                    if ts - st.st_mtime >= PENDING_MAX_AGE_S and not _base_claim_exists(base):
                        stale_removed += 1
                        stale_bytes += st.st_size
                        if not dry_run:
                            try:
                                entry.unlink(missing_ok=True)
                            except OSError:
                                pass
                    continue

                if name.endswith('.absent'):
                    if ts - st.st_mtime >= ABSENT_MAX_AGE_S:
                        stale_removed += 1
                        stale_bytes += st.st_size
                        if not dry_run:
                            try:
                                entry.unlink(missing_ok=True)
                            except OSError:
                                pass
                    continue

                if _is_sidecar(name):
                    continue

                total_bytes += st.st_size
                if _base_claim_exists(entry):
                    continue

                ent_meta = _read_json(entry.with_name(name + '.entity'))
                checked = float(ent_meta.get('checked', 0) or 0)
                lru_time = max(st.st_mtime, st.st_atime, checked)
                if ts - lru_time < ACTIVE_PROTECT_S:
                    continue

                # Prefer evicting large raw data before tiny spatial indexes (.zipindex.json)
                is_index = 1 if name.endswith('.zipindex.json') else 0
                entries.append((lru_time, is_index, st.st_size, entry))

        target_bytes = int(cap * LOW_WATER_RATIO)
        evicted_files = 0
        evicted_bytes = 0
        after_bytes = total_bytes

        if total_bytes > cap:
            # Evict non-index items first, strictly oldest LRU timestamp first.
            entries.sort(key=lambda item: (item[1], item[0], -item[2]))
            for lru_time, _, sz, path in entries:
                if after_bytes <= target_bytes:
                    break
                if _base_claim_exists(path):
                    continue
                if dry_run:
                    after_bytes -= sz
                    evicted_bytes += sz
                    evicted_files += 1
                else:
                    try:
                        path.unlink()
                    except OSError:
                        continue
                    after_bytes -= sz
                    evicted_bytes += sz
                    evicted_files += 1
                    for sfx in ('.entity', '.pending', '.resume'):
                        try:
                            path.with_name(path.name + sfx).unlink(missing_ok=True)
                        except OSError:
                            pass

        summary = {
            'status': 'dry-run' if dry_run else 'ok',
            'lastRun': int(ts),
            'capBytes': cap,
            'targetBytes': target_bytes,
            'beforeBytes': total_bytes,
            'afterBytes': after_bytes,
            'evictedFiles': evicted_files,
            'evictedBytes': evicted_bytes,
            'staleRemoved': stale_removed,
            'staleBytes': stale_bytes,
        }
        if not dry_run:
            _write_atomic(state_path, summary)
        return summary
    finally:
        _unlock(lock_fp)


def main() -> None:
    parser = argparse.ArgumentParser(description='Bounded LRU cache cleaner for NightRelay open-earth-v1/downloads')
    parser.add_argument('world', type=Path, help='World directory containing open-earth-v1/downloads')
    parser.add_argument('--max-gb', type=float, default=None, help='Cap in GiB (default: NIGHTRELAY_CACHE_MAX_GB or 16)')
    parser.add_argument('--force', action='store_true', help='Ignore 15-minute sweep throttle')
    parser.add_argument('--dry-run', action='store_true', help='Report without deleting files')
    args = parser.parse_args()
    cap = None if args.max_gb is None else int(max(1.0, min(200.0, args.max_gb)) * (1 << 30))
    oe = args.world / 'open-earth-v1' if (args.world / 'open-earth-v1').is_dir() else args.world
    print(json.dumps(prune_downloads(oe, max_bytes=cap, force=args.force, dry_run=args.dry_run), ensure_ascii=True))


if __name__ == '__main__':
    main()
