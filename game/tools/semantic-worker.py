"""Single local, idle-expiring inference worker. Atomic jobs; no remote endpoint.
Only explicitly submitted local street photos are eligible. UV atlas jobs are evidence
only and require a matching, independently registered street-photo certificate.
"""
import argparse, importlib.util, json, os, pathlib, re, sys, time, hashlib, tempfile
from io import BytesIO
import numpy as np
from PIL import Image

def module(name):
    spec=importlib.util.spec_from_file_location(name,pathlib.Path(__file__).with_name(name+'.py'));m=importlib.util.module_from_spec(spec);spec.loader.exec_module(m);return m
sem=module('semantic-image');uv=module('semantic-uv')
ID=re.compile(r'[a-f0-9]{32}')
def publish(path,data):
    fd,tmp=tempfile.mkstemp(dir=path.parent,prefix='.publish-')
    try:
        with os.fdopen(fd,'wb') as f:f.write(data)
        os.replace(tmp,path)
    finally:
        if os.path.exists(tmp):os.unlink(tmp)
def run_job(root,job,infer):
    if not ID.fullmatch(job.stem) or job.stat().st_size>16*1024*1024:raise ValueError('job identity or size')
    doc=json.loads(job.read_text('utf-8')); p=root/(job.stem+'.image'); data=p.read_bytes() if p.stat().st_size<=32*1024*1024 else b''
    if not data or hashlib.sha256(data).hexdigest()!=doc.get('imageSha256'):raise ValueError('image hash mismatch')
    if doc.get('domain')!='registered-street-photo':raise ValueError('unsupported image domain')
    with Image.open(BytesIO(data)) as raw:
        if raw.width*raw.height>sem.MAX_PIXELS:raise ValueError('image too large')
        image=raw.convert('RGB')
    mask,confidence=infer(image); result=BytesIO()
    np.savez_compressed(result,candidate=mask,confidence=confidence,sourceShape=np.array([image.height,image.width]),imageSha256=doc['imageSha256'],independent=False,driveAuthorized=False)
    if 'mesh' in doc:
        mesh=doc['mesh']
        if mesh.get('textureSha256')!=doc['imageSha256']:raise ValueError('texture identity mismatch')
        candidates=uv.triangle_candidates(mesh['triangleUV'],mask,confidence,mesh['registration'])
        publish(root/(job.stem+'.faces.json'),json.dumps(candidates).encode())
    publish(root/(job.stem+'.npz'),result.getvalue())
    return {'ok':True,'removalAuthorized':False}
def lock_file(root):
    f=open(root/'worker.lock','a+b');f.seek(0,2)
    if not f.tell():f.write(b'0');f.flush()
    f.seek(0)
    try:
        if os.name=='nt':
            import msvcrt;msvcrt.locking(f.fileno(),msvcrt.LK_NBLCK,1)
        else:
            import fcntl;fcntl.flock(f,fcntl.LOCK_EX|fcntl.LOCK_NB)
        return f
    except OSError:f.close();return None
def serve(root,factory,idle=180,once=False):
    root.mkdir(parents=True,exist_ok=True);lock=lock_file(root)
    if lock is None:return False
    try:
        last=time.monotonic();infer=None
        while True:
            jobs=sorted(root.glob('*.job'),key=lambda p:p.stat().st_mtime)
            for job in jobs[:16]:
                if not ID.fullmatch(job.stem):continue
                status=root/(job.stem+'.result.json')
                if status.exists():job.unlink(missing_ok=True);continue
                try:
                    if infer is None:infer=factory()
                    result=run_job(root,job,infer)
                except Exception as e:result={'ok':False,'error':str(e)[:1000]}
                publish(status,json.dumps(result).encode());job.unlink(missing_ok=True);(root/(job.stem+'.image')).unlink(missing_ok=True);last=time.monotonic()
            if once or time.monotonic()-last>=idle:break
            time.sleep(.25)
        return True
    finally:lock.close()
def main():
    p=argparse.ArgumentParser();p.add_argument('queue');p.add_argument('model');p.add_argument('--device',choices=['cpu','cuda','mps'],default='cpu');p.add_argument('--idle',type=int,default=180);a=p.parse_args()
    serve(pathlib.Path(a.queue),lambda:sem.ResidentInference(a.model,a.device),max(10,min(600,a.idle)))
if __name__=='__main__':main()
