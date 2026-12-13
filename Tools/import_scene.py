"""UE 5.9 editor Python. Import prepared CC0 assets for the WaterLab host."""
from pathlib import Path
import unreal as u

folder = Path(__file__).resolve().parents[1] / "build" / "Haven"
dest = "/Game/WaterLab/Scans"
tools = u.AssetToolsHelpers.get_asset_tools()
meshes = u.get_editor_subsystem(u.StaticMeshEditorSubsystem)
lib = u.EditorAssetLibrary
if not lib.does_directory_exist(dest):
    lib.make_directory(dest)
for path in sorted([*folder.glob("*.jpg"),*folder.glob("*.hdr"),*(folder/"split").glob("*.fbx")]):
    name=path.stem
    print("OW_IMPORT",name)
    asset=lib.load_asset(dest+"/"+name) if lib.does_asset_exist(dest+"/"+name) else None
    if asset: continue
    if not asset:
        task=u.AssetImportTask()
        task.set_editor_properties(dict(automated=True,filename=str(path),destination_path=dest,save=False,replace_existing=False))
        if path.suffix==".fbx":
            options=u.FbxImportUI()
            options.set_editor_properties(dict(import_materials=False,import_textures=False,import_as_skeletal=False,import_mesh=True))
            options.get_editor_property('static_mesh_import_data').set_editor_properties(dict(combine_meshes=True,auto_generate_collision=False,build_nanite=name.startswith(("SM_rock","SM_dead"))))
            task.set_editor_property('options',options)
        tools.import_asset_tasks([task])
        results=task.get_objects()
        if not results: raise RuntimeError(str(path))
        asset=results[0]
    print('OW_RESULT',asset.get_path_name(),asset.get_class().get_name())
    if isinstance(asset,u.StaticMesh):
        settings=meshes.get_nanite_settings(asset)
        if name.startswith(("SM_rock","SM_dead")) and not settings.get_editor_property('enabled'):
            settings.set_editor_property('enabled',True)
            meshes.set_nanite_settings(asset,settings,True)
        print("OW_GEOMETRY",[str(slot.get_editor_property('material_slot_name')) for slot in asset.get_editor_property('static_materials')],asset.get_bounds(),settings.get_editor_property("enabled"))
    elif isinstance(asset,u.Texture2D):
        normal=name.endswith("_N")
        asset.set_editor_property("compression_settings",u.TextureCompressionSettings.TC_NORMALMAP if normal else u.TextureCompressionSettings.TC_DEFAULT)
        asset.set_editor_property("srgb",name.endswith("_D"))
        asset.set_editor_property("never_stream",True)
    elif isinstance(asset,u.TextureCube):
        asset.set_editor_property("max_texture_size",1024)
    else: raise RuntimeError(name)
    if not lib.save_loaded_asset(asset,False): raise RuntimeError("Save "+name)
print("OW_IMPORT_COMPLETE")
