"""Import the 9 Viper-1 Apache cockpit radio WAVs into /Game/Riverfront/Audio/ApacheRadio."""

from pathlib import Path
import unreal

DESTINATION = "/Game/Riverfront/Audio/ApacheRadio"
FILES = [
    "SW_AR_OnStation.wav",
    "SW_AR_TargetsSpotted.wav",
    "SW_AR_Technical.wav",
    "SW_AR_Infantry.wav",
    "SW_AR_Armor.wav",
    "SW_AR_HitStabilizers.wav",
    "SW_AR_HitHydraulics.wav",
    "SW_AR_OutOfAmmo.wav",
    "SW_AR_LowFuel.wav",
    "SW_AR_KillboxClear.wav",
]

recordings = Path(__file__).resolve().with_name("RiverfrontAudio") / "ApacheRadio"
for fname in FILES:
    p = recordings / fname
    if not p.is_file():
        raise FileNotFoundError(f"Missing Apache radio file: {p}")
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
    unreal.log(f"RIVERFRONT_APACHE_RADIO_IMPORTED {name} {sound.get_editor_property('duration'):.2f}s")

unreal.EditorAssetLibrary.save_directory(DESTINATION, only_if_is_dirty=False, recursive=True)
unreal.log(f"RIVERFRONT_APACHE_RADIO_DONE count={len(FILES)}")
