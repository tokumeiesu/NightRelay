"""Install a released, exact UE-version Cesium binary, never relabel a plugin.
Binary installation only; Manager may invoke cesium_source.py separately.
"""
import hashlib
import json
import pathlib
import re
import shutil
import stat
import sys
import tempfile
import time
import urllib.request
import zipfile

API = 'https://api.github.com/repos/CesiumGS/cesium-unreal/releases?per_page=20'
MAX_ARCHIVE = 2 * 1024**3
MAX_EXPANDED = 6 * 1024**3


def select_asset(releases, major, minor):
    pattern = re.compile(rf'CesiumForUnreal-{major}{minor}-v\d+\.\d+\.\d+\.zip')
    for release in releases:
        if release.get('draft') or release.get('prerelease'):
            continue
        for asset in release.get('assets', []):
            name = asset.get('name', '')
            url = asset.get('browser_download_url', '')
            digest = asset.get('digest') or ''
            if (pattern.fullmatch(name) and url.startswith('https://github.com/CesiumGS/cesium-unreal/releases/download/')
                    and url.endswith('/' + name) and re.fullmatch(r'sha256:[0-9a-f]{64}', digest)
                    and isinstance(asset.get('size'), int) and 0 < asset['size'] <= MAX_ARCHIVE):
                return asset
    return None


def install_archive(archive, marketplace, major, minor):
    # Stage and validate before making any changes to the engine plugin folder.
    marketplace.mkdir(parents=True, exist_ok=True)
    target = marketplace / 'CesiumForUnreal'
    if target.exists():
        raise RuntimeError('Existing plugin is not overwritten')
    with tempfile.TemporaryDirectory(prefix='.nr-cesium-', dir=marketplace) as temp:
        stage = pathlib.Path(temp)
        with zipfile.ZipFile(archive) as z:
            entries = z.infolist()
            if len(entries) > 200000 or sum(i.file_size for i in entries) > MAX_EXPANDED:
                raise RuntimeError('Cesium archive exceeds extraction budget')
            seen = set()
            for i in entries:
                name = i.filename.rstrip('/')
                p = pathlib.PurePosixPath(name)
                if (not name or p.is_absolute() or '\\' in name or ':' in name or '..' in p.parts
                        or stat.S_ISLNK(i.external_attr >> 16) or name.casefold() in seen):
                    raise RuntimeError('Unsafe Cesium archive member')
                seen.add(name.casefold())
            z.extractall(stage)
        descriptors = list(stage.rglob('CesiumForUnreal.uplugin'))
        if len(descriptors) != 1:
            raise RuntimeError('Expected a single Cesium descriptor')
        descriptor = descriptors[0]
        d = json.loads(descriptor.read_text(encoding='utf-8-sig'))
        if not re.fullmatch(rf'{major}\.{minor}\.\d+', str(d.get('EngineVersion', ''))):
            raise RuntimeError('Cesium archive engine version mismatch')
        if not any(m.get('Name') == 'CesiumRuntime' for m in d.get('Modules', [])):
            raise RuntimeError('CesiumRuntime module missing')
        base = descriptor.parent
        if not any(p.is_file() and p.stat().st_size>0 for p in (base / 'Binaries' / 'Win64').glob('*CesiumRuntime.dll')):
            raise RuntimeError('Windows CesiumRuntime binary missing')
        header = base / 'Source/CesiumRuntime/Public/Cesium3DTileset.h'
        if not header.is_file() or header.stat().st_size == 0:
            raise RuntimeError('Cesium public C++ headers missing')
        base.rename(target)
    return str(target)


def open_url(url):
    return urllib.request.urlopen(urllib.request.Request(url, headers={'User-Agent': 'NightRelay-Cesium-Setup', 'Accept': 'application/vnd.github+json' if url == API else '*/*'}), timeout=35)


def setup(engine, cache):
    version = json.loads((engine / 'Engine/Build/Build.version').read_text(encoding='utf-8-sig'))
    major, minor = int(version['MajorVersion']), int(version['MinorVersion'])
    plugins = engine / 'Engine/Plugins'
    marketplace = plugins / 'Marketplace'
    for base in (plugins, marketplace):
        if (base / 'CesiumForUnreal').exists():
            return {'status': 'existing', 'engine': f'{major}.{minor}', 'note': 'Manager validates existing descriptor; no overwrite'}
    cache.mkdir(parents=True, exist_ok=True)
    state = cache / f'cesium-release-{major}.{minor}.json'
    try:
        prior = json.loads(state.read_text())
        if prior['status'] == 'no-matching-release' and time.time() - prior['checked'] < 86400:
            return prior
    except (OSError, ValueError, KeyError, TypeError):
        pass
    with open_url(API) as response:
        data = response.read(8 * 1024 * 1024 + 1)
    if len(data) > 8 * 1024 * 1024:
        raise RuntimeError('GitHub release metadata too large')
    asset = select_asset(json.loads(data), major, minor)
    if not asset:
        result = {'status': 'no-matching-release', 'engine': f'{major}.{minor}', 'checked': time.time(), 'note': 'No exact-version stable binary with SHA-256 digest; Manager may attempt the separate UE 5.9 source build'}
        state.write_text(json.dumps(result))
        return result
    with tempfile.TemporaryDirectory(prefix='nr-cesium-download-', dir=cache) as temp:
        archive = pathlib.Path(temp) / 'release.zip'
        digest = hashlib.sha256()
        size = 0
        with open_url(asset['browser_download_url']) as response, archive.open('wb') as f:
            while True:
                chunk = response.read(1024 * 1024)
                if not chunk:
                    break
                size += len(chunk)
                if size > asset['size']:
                    raise RuntimeError('Cesium download exceeds expected size')
                digest.update(chunk)
                f.write(chunk)
        if size != asset['size'] or 'sha256:' + digest.hexdigest() != asset['digest']:
            raise RuntimeError('Cesium release size/hash mismatch')
        installed = install_archive(archive, marketplace, major, minor)
    return {'status': 'installed', 'engine': f'{major}.{minor}', 'asset': asset['name'], 'path': installed}


if __name__ == '__main__':
    if len(sys.argv) != 3:
        raise SystemExit('usage: cesium_setup.py ENGINE CACHE')
    try:
        print(json.dumps(setup(pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2]))))
    except Exception as exc:
        print(json.dumps({'status': 'setup-failed', 'note': str(exc)}))
        raise SystemExit(1)
