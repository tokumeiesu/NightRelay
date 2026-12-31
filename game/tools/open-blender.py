"""Run with Blender --background scene.blend --python open-blender.py -- out.jsonl meta.json
Uses an existing BlenderGIS or Blosm georeferenced scene. No scene scripts, API
keys, rendered imagery or remote assets are executed or acquired here."""
import bpy,sys,json,math
from pathlib import Path
from mathutils import Matrix
args=sys.argv[sys.argv.index('--')+1:]
out,side=map(Path,args[:2])
scene=bpy.context.scene
if all(name in scene for name in ['SRID','crs x','crs y']):
    crs=str(scene['SRID']);crs='EPSG:'+crs if crs.isdigit() else crs
    origin=[float(scene['crs x']),float(scene['crs y']),float(scene.get('crs z',0))]
    scale=float(scene.get('scale',1))
elif 'lat' in scene and 'lon' in scene:
    lat,lon=float(scene['lat']),float(scene['lon'])
    if not -85<lat<85 or not -180<=lon<=180:raise ValueError('scene origin')
    crs=f'+proj=tmerc +lat_0={lat} +lon_0={lon} +R=6378137 +k=1 +x_0=0 +y_0=0 +units=m +no_defs +type=crs'
    origin=[0.,0.,float(scene.get('altitude',0))];scale=1.
else:raise ValueError('BlenderGIS SRID and scene origin or Blosm lat/lon required')
rot=Matrix.Rotation(math.radians(-float(scene.get('heading',0))),4,'Z')
graph=bpy.context.evaluated_depsgraph_get()
def category(obj):
    custom=obj.get('nightrelay_role')
    if custom in ('Building','Road','Railway','Bridge','TINRelief','CityFurniture','PlantCover','WaterBody','Tunnel'):return custom
    key=' '.join([obj.name]+[c.name for c in obj.users_collection]).lower()
    for choices,kind in [(('rail','track'),'Railway'),(('bridge','brid_'),'Bridge'),(('tunnel',),'Tunnel'),
        (('terrain','elevation','relief','dtm','dem_'),'TINRelief'),(('highway','road','street'),'Road'),
        (('hedge','tree','vegetation','forest'),'PlantCover'),(('water','river','lake'),'WaterBody'),
        (('furniture','light pole','signpost'),'CityFurniture')]:
        if any(c in key for c in choices):return kind
    return 'Building'
with out.open('x',encoding='utf8') as fp:
    def emit(obj):fp.write(json.dumps(obj,ensure_ascii=False,allow_nan=False,separators=(',',':'))+'\n')
    emit(dict(type='CityJSON',version='2.0',CityObjects={},vertices=[]))
    for i,instance in enumerate(graph.object_instances):
        obj=instance.object
        if obj.type!='MESH' or obj.hide_render:continue
        mesh=obj.to_mesh()
        try:
            if not mesh.polygons:continue
            mat=rot@instance.matrix_world
            # Split large terrain meshes. A roof shell remains a single feature.
            kind=category(obj)
            limit=30000 if kind=='TINRelief' else max(1,len(mesh.polygons))
            for k in range(0,len(mesh.polygons),limit):
                indices={};verts=[];faces=[]
                for j in range(k,min(len(mesh.polygons),k+limit)):
                    poly=mesh.polygons[j];ring=[]
                    for index in poly.vertices:
                        if index not in indices:
                            pos=mat@mesh.vertices[index].co
                            indices[index]=len(verts);verts.append([round(float(pos[a])*scale+origin[a],5) for a in range(3)])
                        ring.append(indices[index])
                    if len(ring)>=3:faces.append([ring])
                uid=f'{i}-{k}-{obj.name}'
                props={str(key):obj[key] for key in ('building','building:levels','name','roof:shape','height','class') if key in obj and isinstance(obj[key],(str,int,float))}
                geometry=[dict(type='MultiSurface',lod=str(obj.get('lod',args[2] if len(args)>2 else 1)),boundaries=faces)]
                emit(dict(type='CityJSONFeature',id=uid,vertices=verts,CityObjects={uid:dict(type=kind,attributes=props,geometry=geometry)}))
        finally:obj.to_mesh_clear()
side.write_text(json.dumps(dict(crs=crs)),encoding='utf8')
