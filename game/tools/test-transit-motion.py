import pathlib,sys,importlib.util,tempfile,hashlib,json,datetime as dt
from transit_motion import Evidence,motion,tile
root=pathlib.Path(__file__).resolve().parent
spec=importlib.util.spec_from_file_location('transit',root/'transit-data.py');m=importlib.util.module_from_spec(spec);spec.loader.exec_module(m)
with tempfile.TemporaryDirectory() as temp:
 p=pathlib.Path(temp);center=[130,33];x,y=tile(center);shape=[[130,33],[130.00025,33.00002],[130.0005,33]]
 def write(suffix,doc):
  f=p/f'14-{x}-{y}.json.{suffix}.json';b=json.dumps(doc).encode();f.write_bytes(b);pathlib.Path(str(f)+'.sha256').write_text(hashlib.sha256(b).hexdigest());return f
 write('mobility',{'schema':1,'links':[{'mode':'rail','surfacePreview':True,'shape':shape}]})
 f=write('traffic',{'schema':1,'rulesVersion':2,'edges':[{'previewEligible':True,'forward':{'allowed':True},'backward':{'allowed':False},'shape':shape}]})
 e=Evidence(p,center);assert e.continuous('rail',shape[0],shape[1]);assert e.continuous('bus',shape[0],shape[1]);assert not e.continuous('bus',shape[1],shape[0]);assert not e.matches('rail',[130.01,33]);
 doc={'shapes':{'s':shape},'stops':{'a':{'position':shape[0]},'b':{'position':shape[-1]}}};t={'shape':'s','times':[[1,'a',0,10],[2,'b',40,50]],'stopRules':{'1':[True,False],'2':[False,True]}};a=motion(doc,t,0,m.shape_stops,m.at_offset,e,'rail');assert len(a)==51 and a[0]['pickup'] and not a[0]['dropoff'] and a[10]['position']==a[0]['position'] and not a[11]['stop'] and a[40]['dropoff'];assert a[25]['position'][1]>33;assert not motion(doc,t,0,m.shape_stops,m.at_offset,e,'air');
 f.write_bytes(b'{}');e=Evidence(p,center);assert not e.matches('bus',shape[0]);assert e.matches('rail',shape[0]);
 sys.path.insert(0,str(root.parent/'BuildAssets'));from transit_geometry import models,export
 for model in models().values():assert len(model.v)>20 and all(1<=i<=len(model.v) for face in model.f for i in face)
 assert all(f.stat().st_size>1000 for f in export(p/'obj'))
print('PASS verified transit tracks / one-way road / stop dwell / pickup-dropoff / invalid hash / four OBJ assets')
