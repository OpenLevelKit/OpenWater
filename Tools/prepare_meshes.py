"""Blender 5.3 batch script. Isolate and center individual Poly Haven scans."""
from pathlib import Path
import bpy
from mathutils import Vector

root = Path(__file__).resolve().parents[1] / "build" / "Haven"
out = root / "split"
out.mkdir(exist_ok=True)
for path in sorted(root.glob("*.fbx")):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.wm.fbx_import(filepath=str(path))
    meshes = sorted((m for m in bpy.context.scene.objects if m.type == "MESH"),key=lambda m:m.name)
    if path.stem=="dead_tree_trunk_02": meshes=meshes[:1]
    if path.stem=="pine_sapling_small": meshes=meshes[:2]
    for index, mesh in enumerate(meshes):
        bpy.ops.object.select_all(action='DESELECT')
        mesh.select_set(True)
        bpy.context.view_layer.objects.active = mesh
        if path.stem!="pine_sapling_small": mesh.data.materials.clear()
        mesh.name = f"SM_{path.stem}_{index}"
        mesh.data.name = mesh.name
        bpy.ops.object.origin_set(type='ORIGIN_GEOMETRY', center='BOUNDS')
        mesh.location = Vector((0,0,0))
        bpy.ops.object.transform_apply(location=True,rotation=True,scale=True)
        bpy.ops.export_scene.fbx(filepath=str(out / (mesh.name + ".fbx")),use_selection=True,
            object_types={'MESH'},bake_anim=False,add_leaf_bones=False,mesh_smooth_type='FACE',use_triangles=True)
