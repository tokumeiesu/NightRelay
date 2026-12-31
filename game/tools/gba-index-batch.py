import sys, hashlib
from pathlib import Path
from importlib.util import spec_from_file_location,module_from_spec
spec=spec_from_file_location('worker',Path(__file__).with_name('gba-index-worker.py'));m=module_from_spec(spec);spec.loader.exec_module(m)
source,output=map(Path,sys.argv[1:3])
for p in sorted(source.rglob('*.geojson')):
    h=p.with_suffix('.json')
    if h.is_file():m.index(p,h,output/(hashlib.sha256(str(p.relative_to(source)).encode()).hexdigest()[:24]+'.sqlite'))
