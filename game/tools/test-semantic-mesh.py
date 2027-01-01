import importlib.util, pathlib, copy
s=importlib.util.spec_from_file_location('semantic',pathlib.Path(__file__).with_name('semantic-mesh.py'));m=importlib.util.module_from_spec(s);s.loader.exec_module(m)
d={'vertices':[[0,0,0],[4,0,0],[0,4,0],[1,1,1],[2,1,1],[1,2,1]],'triangles':[[0,1,2],[3,4,5]],'faceObjects':[None,'car'],'objects':{'car':{'label':'transient_vehicle','confidence':.99,'independent':True,'roadConfirmed':True,'protected':False,'ground':[0]}}}
before=copy.deepcopy(d);assert m.filter_collision(d)['removedFaces']==[1];assert d==before
for key,value in [('label','wall'),('confidence',.9),('independent',False),('protected',True),('ground',[])]:
    x=copy.deepcopy(d);x['objects']['car'][key]=value;assert not m.filter_collision(x)['removedFaces']
x=copy.deepcopy(d);x['vertices'][5]=[6,6,1];assert not m.filter_collision(x)['removedFaces'];print('PASS semantic evidence / protected objects / ground coverage / immutable source')
