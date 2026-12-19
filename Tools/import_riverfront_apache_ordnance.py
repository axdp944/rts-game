"""Import AGM-114 Hellfire, Hydra-70 rocket meshes & IR flare dispenser audio into Unreal Engine.

Run with:
  UnrealEditor-Cmd.exe ModernCombatRTS.uproject -run=pythonscript -script=Tools/import_riverfront_apache_ordnance.py
"""

from __future__ import annotations

from pathlib import Path
import unreal

ROOT = Path(unreal.Paths.project_dir()).resolve()
ORDNANCE_SRC = ROOT / "SourceAssets/Riverfront/ApacheOrdnance"
AUDIO_SRC = ROOT / "Tools/RiverfrontAudio"
MESH_DEST = "/Game/Riverfront/SupportUnits"
AUDIO_DEST = "/Game/Riverfront/Audio"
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
        raise FileNotFoundError(f"Missing ordnance GLB: {glb_path}")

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
    unreal.log(f"APACHE_ORDNANCE_IMPORTED {mesh.get_path_name()} size=({sz.x:.1f}, {sz.y:.1f}, {sz.z:.1f}) cm")


def import_wav(wav_path: Path, dest_dir: str) -> None:
    if not wav_path.is_file():
        raise FileNotFoundError(f"Missing flare WAV: {wav_path}")
    task = unreal.AssetImportTask()
    task.filename = str(wav_path)
    task.destination_path = dest_dir
    task.destination_name = wav_path.stem
    task.automated = True
    task.replace_existing = True
    task.save = True
    TOOLS.import_asset_tasks([task])
    target = f"{dest_dir}/{wav_path.stem}"
    if EDITOR.does_asset_exist(target):
        EDITOR.save_asset(target, only_if_is_dirty=False)
        unreal.log(f"FLARE_AUDIO_IMPORTED {target}")


def main() -> None:
    if not EDITOR.does_directory_exist(MESH_DEST):
        EDITOR.make_directory(MESH_DEST)
    if not EDITOR.does_directory_exist(AUDIO_DEST):
        EDITOR.make_directory(AUDIO_DEST)

    for glb_name in ("SM_AGM114_Hellfire.glb", "SM_Hydra70_Rocket.glb"):
        import_static_mesh(ORDNANCE_SRC / glb_name, MESH_DEST)

    for wav_name in ("SW_FlarePop01.wav", "SW_FlarePop02.wav"):
        import_wav(AUDIO_SRC / wav_name, AUDIO_DEST)


if __name__ == "__main__":
    main()
