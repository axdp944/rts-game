"""Import all 20 US & Taliban hit/wounded/medic/death vocal WAVs into /Game/Riverfront/Audio."""

from pathlib import Path
import unreal

DESTINATION = "/Game/Riverfront/Audio"
FILES = [
    *(f"SW_USHitsWounded{i:02d}.wav" for i in range(1, 7)),
    *(f"SW_USHitsDeath{i:02d}.wav" for i in range(1, 5)),
    *(f"SW_OpforHitsWounded{i:02d}.wav" for i in range(1, 7)),
    *(f"SW_OpforHitsDeath{i:02d}.wav" for i in range(1, 5)),
]

recordings = Path(__file__).resolve().with_name("RiverfrontAudio")
for fname in FILES:
    p = recordings / fname
    if not p.is_file():
        raise FileNotFoundError(f"Missing hit vocal audio file: {p}")
    name = p.stem
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", str(p))
    task.set_editor_property("destination_path", DESTINATION)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("save", True)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    sound = unreal.EditorAssetLibrary.load_asset(f"{DESTINATION}/{name}")
    if not isinstance(sound, unreal.SoundWave) or sound.get_editor_property("duration") <= 0.0:
        raise RuntimeError(f"Could not import {name}")
    sound.set_sound_asset_compression_type(unreal.SoundAssetCompressionType.PCM)
    if not unreal.EditorAssetLibrary.save_loaded_asset(sound, False):
        raise RuntimeError(f"Could not save {name}")
    unreal.log(f"RIVERFRONT_HIT_VOCAL_IMPORTED {name} {sound.get_editor_property('duration'):.2f}s")

unreal.EditorAssetLibrary.save_directory(DESTINATION, only_if_is_dirty=False, recursive=True)
unreal.log(f"RIVERFRONT_HIT_VOCAL_IMPORT_DONE count={len(FILES)}")
