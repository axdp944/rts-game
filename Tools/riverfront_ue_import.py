"""Shared Unreal Python commandlet helpers for importing static meshes and audio."""

from __future__ import annotations

from collections.abc import Iterable
from pathlib import Path

import unreal

EDITOR = unreal.EditorAssetLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
GRAPH = unreal.MaterialEditingLibrary

_DEFAULT_MATERIAL_USAGES = (
    unreal.MaterialUsage.MATUSAGE_NANITE,
    unreal.MaterialUsage.MATUSAGE_INSTANCED_STATIC_MESHES,
)


def enable_material_usages(mat, usages=_DEFAULT_MATERIAL_USAGES) -> None:
    """Enable Nanite/ISM material usages and warn loudly on unsupported overrides."""
    if isinstance(mat, unreal.MaterialInstanceConstant):
        for usage in usages:
            try:
                GRAPH.set_material_usage_override(mat, usage, True, True)
            except Exception as exc:
                unreal.log_warning(f"Usage override {usage} skipped for {mat.get_path_name()}: {exc}")
        GRAPH.update_material_instance(mat)
    elif isinstance(mat, unreal.Material):
        for usage in usages:
            try:
                GRAPH.set_base_material_usage(mat, usage)
            except Exception as exc:
                unreal.log_warning(f"Base material usage {usage} skipped for {mat.get_path_name()}: {exc}")
        GRAPH.recompile_material(mat)


def import_static_mesh(
    glb_path: Path,
    dest_dir: str,
    *,
    disable_nanite: bool = False,
    log_tag: str = "MESH_IMPORTED",
    log_precision: int = 1,
    log_bounds: bool = False,
) -> unreal.StaticMesh:
    """Import one combined GLB StaticMesh, update material usages, save, and log bounds."""
    if not glb_path.is_file():
        raise FileNotFoundError(f"Missing GLB: {glb_path}")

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

    if disable_nanite:
        ns = mesh.get_editor_property("nanite_settings")
        if ns is not None:
            ns.enabled = False
            mesh.set_editor_property("nanite_settings", ns)

    for slot in mesh.get_editor_property("static_materials"):
        surface = slot.get_editor_property("material_interface")
        if surface is not None:
            enable_material_usages(surface)
            EDITOR.save_loaded_asset(surface, False)

    if not EDITOR.save_loaded_asset(mesh, False):
        raise RuntimeError(f"Could not save {mesh.get_path_name()}")

    bb = mesh.get_bounding_box()
    sz = bb.max - bb.min
    p = log_precision
    msg = f"{log_tag} {mesh.get_path_name()} size=({sz.x:.{p}f}, {sz.y:.{p}f}, {sz.z:.{p}f}) cm"
    if log_bounds:
        msg += f" min=({bb.min.x:.{p}f},{bb.min.y:.{p}f},{bb.min.z:.{p}f}) max=({bb.max.x:.{p}f},{bb.max.y:.{p}f},{bb.max.z:.{p}f})"
    unreal.log(msg)
    return mesh


def import_wav_files(
    src_dir: Path,
    filenames: Iterable[str],
    dest_dir: str,
    *,
    pcm: bool = True,
    log_tag: str = "AUDIO_IMPORTED",
    save_dir: bool = True,
    set_destination_name: bool = False,
) -> list[str]:
    """Import WAV files as verified SoundWaves, optionally forcing uncompressed PCM."""
    if not EDITOR.does_directory_exist(dest_dir):
        EDITOR.make_directory(dest_dir)

    imported: list[str] = []
    for fname in filenames:
        wav_path = src_dir / fname
        if not wav_path.is_file():
            raise FileNotFoundError(f"Missing WAV: {wav_path}")
        name = wav_path.stem
        task = unreal.AssetImportTask()
        task.set_editor_property("filename", str(wav_path))
        task.set_editor_property("destination_path", dest_dir)
        if set_destination_name:
            task.set_editor_property("destination_name", name)
        task.set_editor_property("automated", True)
        task.set_editor_property("replace_existing", True)
        task.set_editor_property("save", True)
        TOOLS.import_asset_tasks([task])

        asset_path = f"{dest_dir}/{name}"
        sound = EDITOR.load_asset(asset_path)
        if not isinstance(sound, unreal.SoundWave) or sound.get_editor_property("duration") <= 0.0:
            raise RuntimeError(f"Could not import valid SoundWave {name} from {wav_path}")
        if pcm:
            sound.set_sound_asset_compression_type(unreal.SoundAssetCompressionType.PCM)
        if not EDITOR.save_loaded_asset(sound, False):
            raise RuntimeError(f"Could not save {asset_path}")
        dur = float(sound.get_editor_property("duration"))
        unreal.log(f"{log_tag} {name} {dur:.2f}s")
        imported.append(asset_path)

    if save_dir:
        EDITOR.save_directory(dest_dir, only_if_is_dirty=False, recursive=True)
    return imported
