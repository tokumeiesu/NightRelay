import importlib.util,pathlib,tempfile,hashlib,json,uuid,numpy as np
from PIL import Image
p=pathlib.Path(__file__).with_name('semantic-worker.py');s=importlib.util.spec_from_file_location('worker',p);m=importlib.util.module_from_spec(s);s.loader.exec_module(m)
with tempfile.TemporaryDirectory() as temp:
 r=pathlib.Path(temp);calls=[];jobs=[]
 def factory():
  calls.append(1);return lambda im:(np.ones((32,32),bool),np.ones((32,32),np.float32))
 for i in range(3):
  k=uuid.uuid4().hex;jobs.append(k);img=r/(k+'.image');Image.new('RGB',(64,64)).save(img,format='PNG');h=hashlib.sha256(img.read_bytes()).hexdigest();d={'domain':'registered-street-photo','imageSha256':h,'mesh':{'textureSha256':h,'triangleUV':[[[.1,.1],[.8,.1],[.1,.8]]],'registration':{'sameTexture':True,'texCoord':0,'transform':'identity','imageDomain':'registered-street-photo'}}};
  if i==2:d['domain']='unknown-atlas'
  (r/(k+'.job')).write_text(json.dumps(d))
 assert m.serve(r,factory,once=True) and len(calls)==1
 for k in jobs[:2]:assert json.loads((r/(k+'.result.json')).read_text())['ok'] and json.loads((r/(k+'.faces.json')).read_text())['candidateFaces']==[0]
 assert not json.loads((r/(jobs[2]+'.result.json')).read_text())['ok']
 lock=m.lock_file(r);assert lock and not m.serve(r,factory,once=True);lock.close()
print('PASS resident reuse, registered texture UV, out-of-domain refusal, worker exclusion')
