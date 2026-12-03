"""Import Riverfront M136 AT4 launcher and 84mm HEAT rocket meshes into Unreal Engine.

Run with:
  UnrealEditor-Cmd.exe ModernCombatRTS.uproject -run=pythonscript -script=Tools/import_riverfront_at4.py
"""

from __future__ import annotations

from pathlib import Path
import unreal

ROOT = Path(unreal.Paths.project_dir()).resolve()
AT4_SOURCE = ROOT / "SourceAssets/Riverfront/AT4"
INFANTRY_DEST = "/Game/Riverfront/Infantry"
EDITOR = unreal.EditorAssetLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
GRAPH = unreal.MaterialEditingLibrary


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
        raise FileNotFoundError(f"Missing AT4 GLB: {glb_path}")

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

    for slot in mesh.get_editor_property("static_materials"):
        surface = slot.get_editor_property("material_interface")
        if surface is not None:
            _enable_material_usages(surface)
            EDITOR.save_loaded_asset(surface, False)

    EDITOR.save_loaded_asset(mesh, False)
    bb = mesh.get_bounding_box()
    sz = bb.max - bb.min
    unreal.log(
        f"AT4_MESH_IMPORTED {mesh.get_path_name()} "
        f"size=({sz.x:.1f}, {sz.y:.1f}, {sz.z:.1f}) cm min=({bb.min.x:.1f},{bb.min.y:.1f},{bb.min.z:.1f}) "
        f"max=({bb.max.x:.1f},{bb.max.y:.1f},{bb.max.z:.1f})"
    )


def main() -> None:
    if not EDITOR.does_directory_exist(INFANTRY_DEST):
        EDITOR.make_directory(INFANTRY_DEST)

    for name in ("SM_US_AT4", "SM_US_AT4_Rocket"):
        import_static_mesh(AT4_SOURCE / f"{name}.glb", INFANTRY_DEST)

    EDITOR.save_directory(INFANTRY_DEST, only_if_is_dirty=False, recursive=True)
    unreal.log("Riverfront M136 AT4 meshes import complete.")


if __name__ == "__main__":
    main()
