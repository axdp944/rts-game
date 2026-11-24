"""Import the simplified CC0 tree mesh for the riverfront demo."""

from pathlib import Path
import unreal

destination = "/Game/Riverfront/Foliage"
mesh_path = f"{destination}/SM_RiverfrontTree"
source = Path(unreal.Paths.project_intermediate_dir()).resolve() / "RiverfrontSources/Tree/SM_RiverfrontTree.glb"
if not unreal.EditorAssetLibrary.does_asset_exist(mesh_path):
    if not source.is_file():
        raise RuntimeError(f"Missing simplified tree model: {source}")
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", str(source))
    task.set_editor_property("destination_path", destination)
    task.set_editor_property("automated", True)
    task.set_editor_property("save", True)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    static_meshes = [obj for obj in task.get_objects() if isinstance(obj, unreal.StaticMesh)]
    if len(static_meshes) != 1:
        raise RuntimeError(f"Expected one tree mesh, imported {len(static_meshes)}")
    mesh = static_meshes[0]
    if mesh.get_path_name().split(".")[0] != mesh_path:
        if not unreal.EditorAssetLibrary.rename_loaded_asset(mesh, mesh_path):
            raise RuntimeError("Could not set the tree mesh's package name")

mesh = unreal.EditorAssetLibrary.load_asset(mesh_path)
editor = unreal.EditorAssetLibrary
library = unreal.MaterialEditingLibrary
usages = (unreal.MaterialUsage.MATUSAGE_INSTANCED_STATIC_MESHES, unreal.MaterialUsage.MATUSAGE_NANITE)
for slot in mesh.get_editor_property("static_materials"):
    material = slot.get_editor_property("material_interface")
    if isinstance(material, unreal.MaterialInstanceConstant):
        for usage in usages:
            library.set_material_usage_override(material, usage, True, True)
        library.update_material_instance(material)
    elif isinstance(material, unreal.Material):
        for usage in usages:
            library.set_base_material_usage(material, usage)
        library.recompile_material(material)
    else:
        raise RuntimeError(f"Unexpected tree material: {material}")
    for usage in usages:
        if not library.has_material_usage(material, usage):
            raise RuntimeError(f"Missing tree material usage: {material.get_name()} {usage}")
    editor.save_loaded_asset(material, False)
unreal.log(f"RIVERFRONT_TREE_READY bounds={mesh.get_bounding_box()}")
