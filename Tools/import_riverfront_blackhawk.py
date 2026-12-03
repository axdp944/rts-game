"""Import single-mesh modular UH-60 Black Hawk GLB parts into /Game/Riverfront/BlackHawk.

Run with UnrealEditor-Cmd.exe -run=pythonscript -script=Tools/import_riverfront_blackhawk.py
"""

from pathlib import Path
import unreal

destination = "/Game/Riverfront/BlackHawk"
sources = Path(unreal.Paths.project_intermediate_dir()).resolve() / "RiverfrontSources/BlackHawk"
editor = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()

parts = (
    "SM_BlackHawkHull",
    "SM_BlackHawkMainRotor",
    "SM_BlackHawkTailRotor",
    "SM_BlackHawkDoorPort",
    "SM_BlackHawkDoorStarboard",
    "SM_BlackHawkMinigunPort",
    "SM_BlackHawkMinigunStarboard",
)

# Clean old fragmented sub-assets so each part is guaranteed to be a single combined StaticMesh
if editor.does_directory_exist(destination):
    editor.delete_directory(destination)
editor.make_directory(destination)

for name in parts:
    source = sources / f"{name}.glb"
    if not source.is_file():
        raise FileNotFoundError(f"Missing exported Black Hawk part: {source}")
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", str(source))
    task.set_editor_property("destination_path", destination)
    task.set_editor_property("destination_name", name)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("save", True)
    tools.import_asset_tasks([task])

    imported_meshes = [a for a in task.get_objects() if isinstance(a, unreal.StaticMesh)]
    if len(imported_meshes) != 1:
        raise RuntimeError(f"Expected exactly 1 StaticMesh for {name}, got {len(imported_meshes)}: {imported_meshes}")

    mesh = imported_meshes[0]
    package = f"{destination}/{name}"
    if mesh.get_path_name().split(".")[0] != package:
        if editor.does_asset_exist(package):
            editor.delete_asset(package)
        if not editor.rename_loaded_asset(mesh, package):
            raise RuntimeError(f"Could not rename {mesh.get_path_name()} to {package}")
    bounds = mesh.get_bounding_box()
    size = bounds.max - bounds.min
    editor.save_loaded_asset(mesh, False)
    unreal.log(f"Imported {package}: size=({size.x:.1f}, {size.y:.1f}, {size.z:.1f}) cm, materials={mesh.get_num_sections(0)}")

# Save all imported materials/textures in destination
for asset_path in editor.list_assets(destination, recursive=True):
    editor.save_asset(asset_path, only_if_is_dirty=True)

unreal.log("Black Hawk Unreal import complete.")
