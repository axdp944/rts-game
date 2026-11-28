"""Import just the Riverfront mortar radio and mortar effects Sound Waves."""

from pathlib import Path

import unreal


source = Path(unreal.Paths.project_intermediate_dir()).resolve() / "RiverfrontSources"
assets = unreal.AssetToolsHelpers.get_asset_tools()
tasks = []
for folder, pattern, expected in (("MortarRadio", "SW_MR_*.wav", 57), ("Mortar", "SW_Mortar*.wav", 9)):
    paths = sorted((source / folder).glob(pattern))
    if len(paths) != expected:
        raise RuntimeError(f"Expected {expected} cues in {folder}, found {len(paths)}")
    for path in paths:
        task = unreal.AssetImportTask()
        task.filename = str(path)
        task.destination_path = f"/Game/Riverfront/Audio/{folder}"
        task.automated = True
        task.replace_existing = True
        task.save = True
        tasks.append(task)
assets.import_asset_tasks(tasks)
for task in tasks:
    if not any(isinstance(asset, unreal.SoundWave) and asset.get_editor_property("duration") > 0 for asset in task.get_objects()):
        raise RuntimeError(f"Radio clip did not import: {task.filename}")
unreal.log(f"RIVERFRONT_MORTAR_RADIO_IMPORTED count={len(tasks)}")
