"""Import the six skinned bodies and five exterior props into the Unreal project."""
from pathlib import Path

import unreal

DEST = "/Game/Riverfront/Infantry/OPFOR"
ROOT = Path(unreal.Paths.project_dir()).resolve()
SOURCE = ROOT / "SourceAssets/Riverfront/TalibanInfantry/Squad"
EDITOR = unreal.EditorAssetLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()


def import_mesh(path, cls):
    pipeline = unreal.InterchangeGenericAssetsPipeline()
    pipeline.common_meshes_properties.recompute_normals = False
    pipeline.mesh_pipeline.create_physics_asset = False
    pipeline.mesh_pipeline.combine_static_meshes_behavior = unreal.InterchangeCombineStaticMeshesBehavior.ALL
    stack = unreal.InterchangePipelineStackOverride()
    stack.override_pipelines = [unreal.SoftObjectPath(pipeline.get_path_name())]
    task = unreal.AssetImportTask()
    task.filename = str(path)
    task.destination_path = DEST
    task.automated = True
    task.replace_existing = True
    task.options = stack
    TOOLS.import_asset_tasks([task])
    matches = [obj for obj in task.get_objects() if isinstance(obj, cls)]
    if len(matches) != 1:
        raise RuntimeError(f"{path}: expected one {cls}, got {task.get_objects()}")
    mesh = matches[0]
    if mesh.get_name() != path.stem and not EDITOR.rename_loaded_asset(mesh, f"{DEST}/{path.stem}"):
        raise RuntimeError(f"Could not rename {mesh}")
    if cls == unreal.SkeletalMesh:
        wardrobe = EDITOR.load_asset("/Game/Riverfront/Infantry/US/M_USGear")
        slots = list(mesh.get_editor_property("materials"))
        names = [str(slot.get_editor_property("material_slot_name")) for slot in slots]
        wardrobe_index = next(index for index,name in enumerate(names) if name.endswith("Wardrobe"))
        slots[wardrobe_index].set_editor_property("material_interface", wardrobe)
        mesh.set_editor_property("materials", slots)
        for index, slot in enumerate(slots):
            if index != wardrobe_index:
                surface = slot.get_editor_property("material_interface")
                surface.set_editor_property("used_with_skeletal_mesh", True)
                unreal.MaterialEditingLibrary.recompile_material(surface)
        unreal.log(f"OPFOR_SKELETAL_SLOTS {mesh.get_name()} {names}")
    else:
        for slot in mesh.get_editor_property("static_materials"):
            surface = slot.get_editor_property("material_interface")
            if not surface.get_editor_property("used_with_nanite"):
                surface.set_editor_property("used_with_nanite", True)
                unreal.MaterialEditingLibrary.recompile_material(surface)
    unreal.log(f"OPFOR_IMPORTED {mesh.get_path_name()} {mesh.get_bounds()}")


for number in range(1,7):
    import_mesh(SOURCE/"Runtime"/f"SK_OPFOR_{number:02}.glb", unreal.SkeletalMesh)
for kind in ("AK47","PKM","SVD","RPG","RPGPack"):
    import_mesh(SOURCE/f"SM_OPFOR_{kind}.glb", unreal.StaticMesh)
if not EDITOR.save_directory(DEST, only_if_is_dirty=False, recursive=True):
    raise RuntimeError("Could not save OPFOR assets")
