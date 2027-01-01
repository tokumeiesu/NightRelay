import importlib.util,pathlib,tempfile,hashlib,json,numpy as np
root=pathlib.Path(__file__).parent
def load(n):
 s=importlib.util.spec_from_file_location(n,root/(n+'.py'));m=importlib.util.module_from_spec(s);s.loader.exec_module(m);return m
u=load('semantic-uv');s=load('semantic-setup');uv=[[[.1,.1],[.7,.1],[.1,.7]],[[.8,.8],[1.2,.8],[.8,.9]]];mask=np.ones((32,32),bool);confidence=np.ones((32,32));reg={'sameTexture':True,'texCoord':0,'transform':'identity','imageDomain':'registered-street-photo'};assert u.triangle_candidates(uv,mask,confidence,reg)['candidateFaces']==[0]
mask[3,3]=False;assert not u.triangle_candidates(uv,mask,confidence,reg)['candidateFaces']
try:u.triangle_candidates(uv,mask,confidence,{**reg,'imageDomain':'unknown-atlas'});assert False
except ValueError:pass
with tempfile.TemporaryDirectory() as tmp:
 p=pathlib.Path(tmp);b=b'test weight fixture';s.WEIGHT_SHA=hashlib.sha256(b).hexdigest();calls=[]
 def dl(name,limit):calls.append(name);return b if name=='model.safetensors' else b'{"model_type":"segformer"}' if name.endswith('.json') else b'model card'
 assert s.install(p,dl)==p;assert len(calls)==4;s.install(p,dl);assert len(calls)==4;(p/'model.safetensors').write_bytes(b'bad');s.install(p,dl);assert len(calls)==5
 (p/'model.safetensors').unlink()
 try:s.install(p,lambda n,l:b'wrong');assert False
 except ValueError:pass
 assert not (p/'model.safetensors').exists()
print('PASS UV candidates, out-of-domain rejection, model install reuse and SHA rejection (fixture)')
