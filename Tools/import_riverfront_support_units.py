"""Import modular approved support art, preserving materials and crew skinning."""
from pathlib import Path
import runpy
import unreal

ROOT = Path(unreal.Paths.project_dir()).resolve()
SOURCE = ROOT / "SourceAssets/Riverfront/SupportUnits"
DEST = "/Game/Riverfront/SupportUnits"
editor = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()

for path in sorted(SOURCE.glob("*.glb")):
    pipeline = unreal.InterchangeGenericAssetsPipeline()
    pipeline.common_meshes_properties.recompute_normals = False
    pipeline.mesh_pipeline.create_physics_asset = False
    pipeline.mesh_pipeline.combine_static_meshes_behavior = unreal.InterchangeCombineStaticMeshesBehavior.ALL
    stack = unreal.InterchangePipelineStackOverride()
    stack.override_pipelines = [unreal.SoftObjectPath(pipeline.get_path_name())]
    task = unreal.AssetImportTask()
    task.filename = str(path)
    task.destination_path = DEST
    task.destination_name = path.stem
    task.automated = True
    task.replace_existing = True
    task.options = stack
    tools.import_asset_tasks([task])
    cls = unreal.SkeletalMesh if path.stem.startswith("SK_") else unreal.StaticMesh
    meshes = [obj for obj in task.get_objects() if isinstance(obj, cls)]
    if len(meshes) != 1:
        raise RuntimeError(f"Expected one mesh in {path}: {task.get_objects()}")
    mesh = meshes[0]
    if mesh.get_name() != path.stem:
        if not editor.rename_loaded_asset(mesh, f"{DEST}/{path.stem}"):
            raise RuntimeError(f"Could not rename {mesh}")
    slots = list(mesh.get_editor_property("materials" if cls == unreal.SkeletalMesh else "static_materials"))
    for slot in slots:
        material = slot.get_editor_property("material_interface")
        name = str(slot.get_editor_property("material_slot_name"))
        if "Wardrobe" in name:
            slot.set_editor_property("material_interface", editor.load_asset("/Game/Riverfront/Infantry/US/M_USGear"))
        elif material and cls == unreal.SkeletalMesh:
            material.set_editor_property("used_with_skeletal_mesh", True)
            unreal.MaterialEditingLibrary.recompile_material(material)
    mesh.set_editor_property("materials" if cls == unreal.SkeletalMesh else "static_materials", slots)
    unreal.log(f"SUPPORT_IMPORTED {mesh.get_path_name()}")

# Shared translucent smoke and metal case surfaces for the bounded runtime FX pool.
for name, color, translucent in (("M_GunSmoke", (.30,.32,.33,1), True), ("M_GunCase", (.48,.30,.08,1), False)):
    material = editor.load_asset(f"{DEST}/{name}")
    if not material:
        material = tools.create_asset(name, DEST, unreal.Material, unreal.MaterialFactoryNew())
    if translucent:
        material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    unreal.MaterialEditingLibrary.delete_all_material_expressions(material)
    node = unreal.MaterialEditingLibrary.create_material_expression(material, unreal.MaterialExpressionConstant3Vector, -250,0)
    node.set_editor_property("constant", unreal.LinearColor(*color))
    unreal.MaterialEditingLibrary.connect_material_property(node,"",unreal.MaterialProperty.MP_BASE_COLOR)
    if translucent:
        opacity = unreal.MaterialEditingLibrary.create_material_expression(material, unreal.MaterialExpressionScalarParameter, -250,140)
        opacity.set_editor_property("parameter_name", "Opacity")
        opacity.set_editor_property("default_value", .2)
        unreal.MaterialEditingLibrary.connect_material_property(opacity,"",unreal.MaterialProperty.MP_OPACITY)
    unreal.MaterialEditingLibrary.recompile_material(material)
editor.save_directory(DEST, only_if_is_dirty=False, recursive=True)
runpy.run_path(str(ROOT / "Tools/refresh_riverfront_support_materials.py"))
unreal.log("SUPPORT_IMPORT_COMPLETE")
