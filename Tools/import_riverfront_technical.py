"""Import Riverfront Toyota Hilux Technical modular static meshes into Unreal Engine.

Run with:
  UnrealEditor-Cmd.exe ModernCombatRTS.uproject -run=pythonscript -script=Tools/import_riverfront_technical.py
"""

from __future__ import annotations

from pathlib import Path
import unreal

ROOT = Path(unreal.Paths.project_dir()).resolve()
TECH_SOURCE = ROOT / "SourceAssets/Riverfront/Technical"
TECH_DEST = "/Game/Riverfront/Technical"
EDITOR = unreal.EditorAssetLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
GRAPH = unreal.MaterialEditingLibrary

MESH_NAMES = (
    "SM_Technical_Body",
    "SM_Technical_Hood",
    "SM_Technical_DoorL",
    "SM_Technical_DoorR",
    "SM_Technical_Tailgate",
    "SM_Technical_GlassIntact",
    "SM_Technical_GlassBroken",
    "SM_Technical_Wheel",
    "SM_Technical_Strut",
    "SM_Technical_ChassisWreck",
)


def _enable_material_usages(mat) -> None:
    usages = (
        unreal.MaterialUsage.MATUSAGE_NANITE,
        unreal.MaterialUsage.MATUSAGE_INSTANCED_STATIC_MESHES,
    )
    if isinstance(mat, unreal.MaterialInstanceConstant):
        for usage in usages:
            try:
                GRAPH.set_material_usage_override(mat, usage, True, True)
            except Exception:
                pass
        GRAPH.update_material_instance(mat)
    elif isinstance(mat, unreal.Material):
        for usage in usages:
            try:
                GRAPH.set_base_material_usage(mat, usage)
            except Exception:
                pass
        GRAPH.recompile_material(mat)


def import_static_mesh(glb_path: Path, dest_dir: str) -> None:
    if not glb_path.is_file():
        raise FileNotFoundError(f"Missing Technical GLB: {glb_path}")

    pipeline = unreal.InterchangeGenericAssetsPipeline()
    pipeline.common_meshes_properties.recompute_normals = False
    pipeline.mesh_pipeline.create_physics_asset = False
    pipeline.mesh_pipeline.combine_static_meshes_behavior = unreal.InterchangeCombineStaticMeshesBehavior.ALL
    stack = unreal.InterchangePipelineStackOverride()
    stack.override_pipelines = [unreal.SoftObjectPath(pipeline.get_path_name())]

    task = unreal.AssetImportTask()
    task.filename = str(glb_path)
    task.destination_path = dest_dir
    task.destination_name = glb_path.stem
    task.automated = True
    task.replace_existing = True
    task.options = stack
    TOOLS.import_asset_tasks([task])

    matches = [obj for obj in task.get_objects() if isinstance(obj, unreal.StaticMesh)]
    if len(matches) != 1:
        raise RuntimeError(f"{glb_path}: expected 1 StaticMesh, got {task.get_objects()}")
    mesh = matches[0]
    target = f"{dest_dir}/{glb_path.stem}"
    if mesh.get_path_name().split(".")[0] != target:
        if EDITOR.does_asset_exist(target):
            EDITOR.delete_asset(target)
        if not EDITOR.rename_loaded_asset(mesh, target):
            raise RuntimeError(f"Could not rename {mesh.get_path_name()} to {target}")

    if glb_path.stem in ("SM_Technical_GlassIntact", "SM_Technical_GlassBroken"):
        ns = mesh.get_editor_property("nanite_settings")
        if ns is not None:
            ns.enabled = False
            mesh.set_editor_property("nanite_settings", ns)

    for slot in mesh.get_editor_property("static_materials"):
        surface = slot.get_editor_property("material_interface")
        if surface is not None:
            _enable_material_usages(surface)
            EDITOR.save_loaded_asset(surface, False)

    EDITOR.save_loaded_asset(mesh, False)
    bb = mesh.get_bounding_box()
    sz = bb.max - bb.min
    unreal.log(
        f"TECHNICAL_MESH_IMPORTED {mesh.get_path_name()} "
        f"size=({sz.x:.1f}, {sz.y:.1f}, {sz.z:.1f}) cm min=({bb.min.x:.1f},{bb.min.y:.1f},{bb.min.z:.1f}) "
        f"max=({bb.max.x:.1f},{bb.max.y:.1f},{bb.max.z:.1f})"
    )


def main() -> None:
    # Delete stale Revision 1 assets so new Revision 2 livery/badge materials & textures import cleanly!
    if EDITOR.does_directory_exist(TECH_DEST):
        for asset_path in EDITOR.list_assets(TECH_DEST, recursive=True, include_folder=False):
            EDITOR.delete_asset(asset_path)
    else:
        EDITOR.make_directory(TECH_DEST)

    for name in MESH_NAMES:
        import_static_mesh(TECH_SOURCE / f"{name}.glb", TECH_DEST)

    EDITOR.save_directory(TECH_DEST, only_if_is_dirty=False, recursive=True)
    unreal.log("Riverfront Toyota Hilux Technical modular meshes import complete.")


if __name__ == "__main__":
    main()
