"""Prepare only absent local assets. Invoked by Manager's normal launch path."""
from pathlib import Path
import contextlib,hashlib,os,runpy,sys,subprocess,urllib.request,importlib.util

here=Path(__file__).resolve().parent
os.environ.update(OPENBLAS_NUM_THREADS='1',OMP_NUM_THREADS='1',MKL_NUM_THREADS='1')
if os.environ.get('NIGHTRELAY_OPEN_LIBS'):
    sys.path.insert(0,os.environ['NIGHTRELAY_OPEN_LIBS'])
if sys.argv[1]=='--convert':
    script=sys.argv[2]
    if script not in ('gnm_studio','living_flora','living_people'):raise ValueError('converter')
    sys.argv=[str(here/(script+'.py')),*sys.argv[3:]]
    runpy.run_path(sys.argv[0],run_name='__main__')
    raise SystemExit
base=Path(sys.argv[1]);downloads=Path(sys.argv[2]);sources=base/'sources-v1'
offline=os.environ.get('NIGHTRELAY_OFFLINE')=='1'
people,flora,studio=(base/n for n in ('people','flora','studio-v1'))
root='https://google.github.io/GNM/'
tables={
    'gnm_body_data.js':(root+'body/assets/model/gnm_body_data.js','34e16a846e3aa5ed3ea1dce156a1cedd27ea0ef09a991142304697ccffea2691'),
    'gnm_data.js':(root+'head/assets/model/gnm_data.js','b4da249dd546f381c66595eab3e0a78eafd26ccd93b77caedbede0df56c064bc'),
    'edgeflow_body_4k.png':(root+'body/assets/model/edgeflow_body_4k.png','f2971f0e0ebff1b13a7ada7322c2e81753bb8fa242606346a0ccdb3df602deef'),
    'gnm_head_v3.npz':('https://huggingface.co/google/gnm-v3/resolve/main/v3_0/gnm_head.npz','2c2a86cfcc511bc636af4f1b5467b36c78fc0af36f9d65f72e28bb69ae62159d')}
def source(name,local):
    sources.mkdir(exist_ok=True)
    dest=sources/name
    url,digest=tables[name]
    for file in [dest,*local]:
        if file.is_file() and file.stat().st_size<72000000 and hashlib.sha256(file.read_bytes()).hexdigest()==digest:
            if file==dest:return dest
            temp=dest.with_suffix('.incoming')
            temp.write_bytes(file.read_bytes())
            temp.replace(dest)
            return dest
    if offline:raise FileNotFoundError(name)
    with urllib.request.urlopen(url,timeout=45) as response:
        buf=response.read(72000000)
    if hashlib.sha256(buf).hexdigest()!=digest:raise ValueError('Source version changed: '+name)
    temp=dest.with_suffix('.incoming')
    temp.write_bytes(buf)
    temp.replace(dest)
    return dest

def process(tool,*paths):
    packages={'numpy':'numpy>=1.26,<3','scipy':'scipy>=1.12,<2','PIL':'pillow>=10,<13'}
    if tool!='gnm_studio':packages.update(fast_simplification='fast-simplification>=0.1.10,<0.3')
    if tool=='living_flora':packages.update(olefile='olefile')
    if tool=='living_people':packages.update(ufbx='ufbx==0.0.13')
    missing=[spec for key,spec in packages.items() if importlib.util.find_spec(key) is None]
    if missing:
        if offline:raise ImportError(', '.join(missing))
        subprocess.run([sys.executable,'-I','-B','-m','pip','--isolated','install',
                        '--disable-pip-version-check','--only-binary=:all:','--retries','1',*missing],check=True)
        importlib.invalidate_caches()
    subprocess.run([sys.executable,'-I','-B',str(Path(__file__).resolve()),'--convert',tool,*map(str,paths)],check=True)

def includes(folder,names):
    return all((folder/n).is_file() and (folder/n).stat().st_size>0 for n in names)
def cast(folder,extra=''):
    return includes(folder,(f'{i:03d}.{ext}{extra}' for i in range(111) for ext in ('nra','nrl')))
def studio_ready():
    return includes(studio,['people.atlas','body.nrg','head.nrg','head.weave','body.weave','bridge.nrg','sources.txt']) and cast(studio,'g')
def garden_ready():
    return includes(flora,(f'{k:02d}-{v}-{l}.nrf' for k in range(15) for v in range(2) for l in range(3)))
def folder(name,marker):
    first=downloads/name
    return next((p for p in (first,first/name) if (p/marker).exists()),None)
def adapt():
    gnm=folder('GNM-main','gnm/shape/data/semantic_sampler')
    rb=folder('Microsoft-Rocketbox-master','Assets/Avatars')
    if not cast(people):
        if not gnm or not rb:
            print('Waiting for local Rocketbox and GNM sources.',flush=True)
            return
        head=source('gnm_head_v3.npz',[downloads/'gnm_head_v3.npz',gnm/'gnm_head.npz'])
        process('living_people',rb,gnm,head,base)
    if not studio_ready() and cast(people):
        for name in ('gnm_body_data.js','gnm_data.js','edgeflow_body_4k.png'):
            part='head' if name=='gnm_data.js' else 'body'
            source(name,[gnm/'docs'/part/'assets'/'model'/name] if gnm else [])
        process('gnm_studio',sources,people,studio)
def garden():
    if not garden_ready() and (downloads/'植物').is_dir():
        process('living_flora',downloads/'植物',base)

def main():
    import msvcrt
    base.mkdir(exist_ok=True,parents=True)
    with (base/'prepare.lock').open('ab+') as handle:
        handle.seek(0)
        try:msvcrt.locking(handle.fileno(),msvcrt.LK_NBLCK,1)
        except OSError:return
        errors=[]
        for func in (adapt,garden):
            try:func()
            except Exception as exc:errors.append(str(exc))
        if errors:raise RuntimeError('\n'.join(errors))
if __name__=='__main__':main()
