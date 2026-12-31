import importlib.util,pathlib,numpy as np
s=importlib.util.spec_from_file_location('semantic_image',pathlib.Path(__file__).with_name('semantic-image.py'));m=importlib.util.module_from_spec(s);s.loader.exec_module(m)
a=np.array([[[0,8],[0,0]],[[8,0],[.1,0]]],dtype=np.float32);mask,confidence=m.candidate_mask(a,{0:'road',1:'car'});assert mask.tolist()==[[True,False],[False,False]]
original=np.zeros((2,2,3),dtype=np.uint8);reference=np.full_like(original,127);road=np.ones((2,2),dtype=bool);protected=np.zeros_like(road);cert={'independent':True,'sameSurface':True,'rightsConfirmed':True,'maxErrorPixels':.3};out,selected=m.recover_texture(original,reference,mask,road,protected,cert);assert selected.sum()==1 and out[0,0,0]==127 and original.sum()==0
protected[0,0]=True;assert not m.recover_texture(original,reference,mask,road,protected,cert)[1].any()
for bad in ({**cert,'independent':False},{**cert,'maxErrorPixels':1}):
    try:m.recover_texture(original,reference,mask,road,protected,bad);assert False
    except ValueError:pass
print('PASS semantic candidate / independently observed texture recovery / protected pixels / immutable originals')
