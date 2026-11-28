"""Import an infantry prop and assign the shared vertex color finish."""

from pathlib import Path

import unreal


def import_prop(name):
    folder = "/Game/Riverfront/Infantry"
    editor = unreal.EditorAssetLibrary
    finish = editor.load_asset(folder + "/Carbines/M_CarbineFinish")
    if not finish:
        raise RuntimeError("The shared carbine finish is missing.")

    source = Path(unreal.Paths.project_intermediate_dir()).resolve() / "RiverfrontSources" / "Infantry" / (name + ".glb")
    if not source.is_file():
        raise FileNotFoundError(source)

    pipeline = unreal.InterchangeGenericAssetsPipeline()
    pipeline.common_meshes_properties.recompute_normals = False
    pipeline.common_meshes_properties.recompute_tangents = False
    pipeline.material_pipeline.import_materials = False
    stack = unreal.InterchangePipelineStackOverride()
    stack.override_pipelines = [unreal.SoftObjectPath(pipeline.get_path_name())]

    task = unreal.AssetImportTask()
    task.filename = str(source)
    task.destination_path = folder
    task.automated = True
    task.replace_existing = True
    task.options = stack
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    meshes = [asset for asset in task.get_objects() if isinstance(asset, unreal.StaticMesh)]
    if len(meshes) != 1:
        raise RuntimeError(f"Expected one mesh from {source}.")
    mesh = meshes[0]
    if mesh.get_name() != name and not editor.rename_loaded_asset(mesh, folder + "/" + name):
        raise RuntimeError(f"Could not name {name}.")
    mesh.set_material(0, finish)
    if not editor.save_loaded_asset(mesh, False):
        raise RuntimeError(f"Could not save {name}.")
    unreal.log("RIVERFRONT_INFANTRY_PROP_IMPORTED " + mesh.get_path_name())
