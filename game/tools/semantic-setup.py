"""Install the pinned noncommercial street-scene model on demand, outside source.
No executable model code, pickle weights, or automatic mesh removal.
"""
import argparse, hashlib, json, os, pathlib, subprocess, sys, tempfile, urllib.request, uuid, time, shutil
MODEL='nvidia/segformer-b0-finetuned-cityscapes-512-1024'
REV='e2dbe0ff90e176977d6bc85bb0d946ebfbde8363'
WEIGHT_SHA='3d1e7cbe1334f36c20cc9eea4ab4014539dd0f2ab36b314445120c7a591af437'
FILES={'config.json':65536,'preprocessor_config.json':65536,'model.safetensors':20*1024*1024,'README.md':262144}
def digest(p):return hashlib.sha256(p.read_bytes()).hexdigest()
def fetch(name,limit):
    url=f'https://huggingface.co/{MODEL}/resolve/{REV}/{name}'
    with urllib.request.urlopen(url,timeout=30) as response:
        data=response.read(limit+1)
    if len(data)>limit or not data:raise ValueError('model file size')
    return data
def install(root,download=fetch):
    root=pathlib.Path(root);root.mkdir(parents=True,exist_ok=True)
    for name,limit in FILES.items():
        p=root/name
        if p.is_file() and p.stat().st_size<=limit and (name!='model.safetensors' or digest(p)==WEIGHT_SHA):continue
        b=download(name,limit)
        if not b or len(b)>limit:raise ValueError('model size')
        if name=='model.safetensors' and hashlib.sha256(b).hexdigest()!=WEIGHT_SHA:raise ValueError('model SHA256 mismatch')
        if name.endswith('.json'):json.loads(b)
        fd,tmp=tempfile.mkstemp(dir=root,prefix='.download-')
        try:
            with os.fdopen(fd,'wb') as f:f.write(b)
            os.replace(tmp,p)
        finally:
            if os.path.exists(tmp):os.unlink(tmp)
    if json.loads((root/'config.json').read_text())['model_type']!='segformer':raise ValueError('unexpected model architecture')
    return root

def main():
    p=argparse.ArgumentParser();p.add_argument('sdk');p.add_argument('image',nargs='?');p.add_argument('output',nargs='?');p.add_argument('--device',choices=['cpu','cuda','mps'],default='cpu');p.add_argument('--accept-nc-model',action='store_true');a=p.parse_args()
    if not a.accept_nc_model:raise SystemExit('Review model license before enabling: https://huggingface.co/'+MODEL)
    root=pathlib.Path(a.sdk).resolve();venv=root/'venv';exe=venv/('Scripts/python.exe' if os.name=='nt' else 'bin/python')
    if not exe.exists():subprocess.run([sys.executable,'-m','venv',str(venv)],check=True,timeout=180)
    probe=subprocess.run([str(exe),'-c','import torch, transformers, safetensors, PIL, numpy'],timeout=60)
    if probe.returncode:subprocess.run([str(exe),'-m','pip','install','--disable-pip-version-check','--only-binary=:all:','torch','transformers>=4.45,<5','safetensors','pillow','numpy'],check=True,timeout=1800)
    model=install(root/'model')
    if a.image and a.output:
        queue=root/('queue-'+a.device);queue.mkdir(exist_ok=True);job=uuid.uuid4().hex
        source=pathlib.Path(a.image)
        if source.stat().st_size>32*1024*1024:raise ValueError('image size')
        data=source.read_bytes();(queue/(job+'.image')).write_bytes(data)
        pending=queue/(job+'.tmp');pending.write_text(json.dumps({'domain':'registered-street-photo','imageSha256':hashlib.sha256(data).hexdigest()}));os.replace(pending,queue/(job+'.job'))
        # Each submit can start a contender; the worker takes an OS-level exclusive lock.
        worker=[str(exe),'-B',str(pathlib.Path(__file__).with_name('semantic-worker.py')),str(queue),str(model),'--device',a.device]
        status=queue/(job+'.result.json');deadline=time.monotonic()+300;retry=0
        while not status.exists() and time.monotonic()<deadline:
            if time.monotonic()>=retry:
                options={'creationflags':subprocess.CREATE_NEW_PROCESS_GROUP|subprocess.DETACHED_PROCESS} if os.name=='nt' else {'start_new_session':True}
                with open(queue/'worker.log','ab') as log:subprocess.Popen(worker,stdin=subprocess.DEVNULL,stdout=log,stderr=log,**options)
                retry=time.monotonic()+15
            time.sleep(.25)
        if not status.exists():raise TimeoutError('semantic worker result pending; see '+str(queue/'worker.log'))
        result=json.loads(status.read_text());
        if not result.get('ok'):raise RuntimeError(result.get('error','inference failed'))
        with open(a.output,'xb') as out,open(queue/(job+'.npz'),'rb') as inp:shutil.copyfileobj(inp,out)
        (queue/(job+'.npz')).unlink();status.unlink()
    elif a.image or a.output:raise ValueError('image and output required together')
    print(json.dumps({'model':MODEL,'revision':REV,'weightsVerified':True,'inferred':bool(a.image)}))
if __name__=='__main__':main()
