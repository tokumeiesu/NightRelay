"""UE Editor optional automatic import of original game vehicle meshes."""
import os,sys,tempfile
from pathlib import Path
import unreal
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
from transit_geometry import export

def import_transit():
    root='/Game/NightRelayGenerated'
    with tempfile.TemporaryDirectory() as tmp:
        for filename in export(tmp):
            task=unreal.AssetImportTask();task.filename=str(filename);task.destination_path=root;task.destination_name=filename.stem;task.automated=True;task.replace_existing=True;task.save=True
            unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
            mesh=unreal.EditorAssetLibrary.load_asset(root+'/'+filename.stem)
            if not isinstance(mesh,unreal.StaticMesh):raise RuntimeError('Schematic mesh unavailable: '+filename.stem)
            if filename.stem.startswith('SM_NR'):
                options=mesh.get_editor_property('nanite_settings')
                options.set_editor_property('enabled',False)
                mesh.set_editor_property('nanite_settings',options)
                # Mesh and material staging projects are intentionally separate.
                if hasattr(mesh,'get_bounding_box'):
                    bounds=mesh.get_bounding_box()
                    dims=[getattr(bounds.max,k)-getattr(bounds.min,k) for k in ('x','y','z')]
                    unreal.log('NightRelay landscape import '+filename.stem+' dimensions '+str(dims))
                    if 'Trunk' in filename.stem and dims[2]<max(dims[0],dims[1])*.95:raise RuntimeError('Non-upright foliage: '+filename.stem)
                    if 'Growth' in filename.stem and dims[2]>min(dims[0],dims[1])*.55:raise RuntimeError('Non-upright crop: '+filename.stem)
            if not unreal.EditorAssetLibrary.save_loaded_asset(mesh,False):raise RuntimeError('Schematic mesh save failed: '+filename.stem)

def prepare_foliage_hism(mesh):
    import hashlib
    root='/Game/NightRelayGenerated/'
    local_dir=root+'FoliageMaterialBases/'
    assets=unreal.EditorAssetLibrary
    settings=mesh.get_editor_property('nanite_settings')
    settings.set_editor_property('enabled',False)
    mesh.set_editor_property('nanite_settings',settings)
    prepared={}
    def localize(material, ancestors=()):
        if not isinstance(material,(unreal.Material,unreal.MaterialInstanceConstant)):
            raise RuntimeError('Unsupported foliage material: '+str(material))
        path=material.get_path_name()
        if path in ancestors or len(ancestors)>16:
            raise RuntimeError('Invalid foliage material inheritance: '+path)
        if path in prepared:
            return prepared[path]
        local=material
        if not path.startswith(root):
            kind='MI_' if isinstance(material,unreal.MaterialInstanceConstant) else 'M_'
            dest=local_dir+kind+'Foliage_'+hashlib.sha256(path.encode()).hexdigest()[:16]
            local=assets.load_asset(dest) if assets.does_asset_exist(dest) else assets.duplicate_asset(path,dest)
            if local is None or not local.get_path_name().startswith(local_dir) or type(local)!=type(material):
                raise RuntimeError('Could not create project-local foliage material: '+path)
            unreal.log('NightRelay foliage localized '+path+' -> '+local.get_path_name())
        if isinstance(local,unreal.MaterialInstanceConstant):
            old_parent=material.get_editor_property('parent')
            parent=localize(old_parent,ancestors+(path,))
            if local.get_editor_property('parent')!=parent:
                unreal.MaterialEditingLibrary.set_material_instance_parent(local,parent)
            if local.get_editor_property('parent')!=parent:
                raise RuntimeError('Could not bind project-local foliage parent: '+path)
        else:
            local.set_editor_property('used_with_instanced_static_meshes',True)
            if not local.get_editor_property('used_with_instanced_static_meshes'):
                raise RuntimeError('HISM usage was not retained: '+path)
        if not local.get_path_name().startswith(root) or not assets.save_loaded_asset(local,False):
            raise RuntimeError('Could not save project-local foliage material: '+path)
        prepared[path]=local
        return local
    slots=list(mesh.get_editor_property('static_materials'))
    for slot in slots:
        material=slot.get_editor_property('material_interface')
        slot.set_editor_property('material_interface',localize(material))
    if not slots:
        raise RuntimeError('Foliage mesh is missing material slots: '+mesh.get_path_name())
    mesh.set_editor_property('static_materials',slots)
    if any(not slot.get_editor_property('material_interface').get_path_name().startswith(root)
           for slot in mesh.get_editor_property('static_materials')):
        raise RuntimeError('Foliage mesh still refers to shared surface material')
    if not assets.save_loaded_asset(mesh,False):
        raise RuntimeError('Failed to save foliage mesh: '+mesh.get_path_name())
    print('NR_FOLIAGE_HISM_OK',mesh.get_path_name(),len(prepared))


def import_foliage():
    source=Path(__file__).with_name('Foliage')
    if not source.is_dir():
        return
    permitted={'SM_NRMappedJacaranda','SM_NRStreetBroadleaf','SM_NRStreetNeedleleaf',
               'SM_NRForestBroadleaf','SM_NRForestNeedleleaf','SM_NRForestMixed'}
    for filename in sorted(source.glob('*.glb')):
        if filename.stem not in permitted or filename.stat().st_size>64_000_000:
            raise RuntimeError('Unexpected foliage source: '+filename.name)
        stage='/Game/NightRelayGenerated/Foliage/'+filename.stem
        task=unreal.AssetImportTask()
        task.filename=str(filename)
        task.destination_path=stage
        task.automated=True
        task.replace_existing=True
        task.save=True
        unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
        meshes=[o for o in task.get_objects() if isinstance(o,unreal.StaticMesh)]
        if not meshes:
            entries=unreal.EditorAssetLibrary.list_assets(stage,recursive=True,include_folder=False)
            meshes=[a for e in entries if isinstance((a:=unreal.EditorAssetLibrary.load_asset(e)),unreal.StaticMesh)]
        if len(meshes)!=1:
            raise RuntimeError('Expected one source mesh: '+filename.name)
        mesh=meshes[0]
        path='/Game/NightRelayGenerated/'+filename.stem
        if unreal.EditorAssetLibrary.does_asset_exist(path):
            unreal.EditorAssetLibrary.delete_asset(path)
        if not unreal.EditorAssetLibrary.rename_asset(mesh.get_path_name(),path):
            raise RuntimeError('Foliage mesh install failed: '+filename.name)
        if not unreal.EditorAssetLibrary.save_loaded_asset(mesh,False):
            raise RuntimeError('Foliage mesh save failed: '+filename.name)
        prepare_foliage_hism(mesh)
        unreal.log('NightRelay approved foliage '+filename.stem+' at '+path)

if __name__ == '__main__':
    import_transit()
    import_foliage()
    marker=os.environ['NIGHTRELAY_TRANSIT_MARKER']
    with open(marker,'w',encoding='utf-8') as f:f.write('transit-assets-ok')
    print('NIGHTRELAY_TRANSIT_ASSETS_OK')

