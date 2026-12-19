"""Import all real-recorded 48 kHz combat gunfire, explosion, and squad voice audio into Unreal."""

from pathlib import Path
import unreal


DESTINATION = "/Game/Riverfront/Audio"

RECORDED_FILES = [
    # US 5.56 mm M4A1 / M16A1 + fallback rifle
    "SW_RifleShot.wav",
    "SW_M4Shot01.wav",
    "SW_M4Shot02.wav",
    "SW_M4Shot03.wav",
    "SW_M4Shot04.wav",
    # OPFOR 7.62x39 mm AK-47 / AKM
    "SW_AKShot01.wav",
    "SW_AKShot02.wav",
    "SW_AKShot03.wav",
    "SW_AKShot04.wav",
    # US M249 SAW (5.56 mm, 800 RPM bursts)
    "SW_AutomaticRollShort.wav",
    "SW_AutomaticRoll.wav",
    "SW_AutomaticRollLong.wav",
    # OPFOR PKM (7.62x54R, 650 RPM heavy bursts)
    "SW_PKMBurst01.wav",
    "SW_PKMBurst02.wav",
    "SW_PKMBurst03.wav",
    # Heavy 12.7 mm DShK & AH-64 Apache 30 mm (existing real recordings kept intact)
    "SW_DShKBurst01.wav",
    "SW_DShKBurst02.wav",
    "SW_ApacheRotorLoop.wav",
    "SW_Apache30mmBurst01.wav",
    "SW_Apache30mmBurst02.wav",
    # Armored vehicle main cannon
    "SW_ArmorFire.wav",
    # 40 mm M203 / MK 19 launchers & HE / M67 frag detonations
    "SW_GrenadeLaunch.wav",
    "SW_MK19Launch.wav",
    "SW_GrenadeImpact.wav",
    "SW_GrenadeImpact02.wav",
    "SW_GrenadeImpact03.wav",
    # RPG-7 launches & shaped-charge detonations
    "SW_RPGLaunch01.wav",
    "SW_RPGLaunch02.wav",
    "SW_RPGImpact01.wav",
    "SW_RPGImpact02.wav",
    # M136 AT-4 84 mm recoilless launches & heavy anti-armor detonations
    "SW_AT4Launch01.wav",
    "SW_AT4Launch02.wav",
    "SW_AT4Impact01.wav",
    "SW_AT4Impact02.wav",
    # Technical catastrophic fuel/ammo cook-off explosions
    "SW_VehicleCookoff01.wav",
    "SW_VehicleCookoff02.wav",
    # Vehicle engine loops (Humvee 6.2L Detroit Diesel V8 + Technical 4-cyl turbodiesel)
    "SW_HumveeEngineLow.wav",
    "SW_HumveeEngineHigh.wav",
    "SW_TechnicalEngineLow.wav",
    "SW_TechnicalEngineHigh.wav",
    # Close-quarters hand-to-hand vocals (US Infantry + Taliban Allahu Akbar)
    "SW_USMelee01.wav",
    "SW_USMelee02.wav",
    "SW_USMelee03.wav",
    "SW_USMelee04.wav",
    "SW_USMelee05.wav",
    "SW_USMelee06.wav",
    "SW_USMeleeRescue01.wav",
    "SW_USMeleeRescue02.wav",
    "SW_OpforMelee01.wav",
    "SW_OpforMelee02.wav",
    "SW_OpforMelee03.wav",
    "SW_OpforMelee04.wav",
    "SW_OpforMelee05.wav",
    "SW_OpforMelee06.wav",
    "SW_OpforMelee07.wav",
    "SW_OpforMelee08.wav",
    "SW_OpforMelee09.wav",
    # Non-speech close-quarters vocal bursts (grunts, grappling exertion, death cries)
    "SW_MeleeGrunt01.wav",
    "SW_MeleeGrunt02.wav",
    "SW_MeleeGrunt03.wav",
    "SW_MeleeDeath01.wav",
    "SW_MeleeDeath02.wav",
    "SW_MeleeDeath03.wav",
]

recordings = Path(__file__).resolve().with_name("RiverfrontAudio")
source = Path(unreal.Paths.project_intermediate_dir()).resolve() / "RiverfrontSources/Audio"

paths = []
for fname in RECORDED_FILES:
    p = recordings / fname
    if not p.is_file():
        raise FileNotFoundError(f"Missing mastered weapon recording: {p}")
    paths.append(p)

if source.is_dir():
    paths.extend(sorted(source.glob("SW_Squad*.wav")))

for path in paths:
    name = path.stem
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", str(path))
    task.set_editor_property("destination_path", DESTINATION)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("save", True)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    sound = unreal.EditorAssetLibrary.load_asset(f"{DESTINATION}/{name}")
    if not isinstance(sound, unreal.SoundWave) or sound.get_editor_property("duration") <= 0.0:
        raise RuntimeError(f"Could not import {name}")
    sound.set_sound_asset_compression_type(unreal.SoundAssetCompressionType.PCM)
    if name in {
        "SW_ApacheRotorLoop",
        "SW_HumveeEngineLow",
        "SW_HumveeEngineHigh",
        "SW_TechnicalEngineLow",
        "SW_TechnicalEngineHigh",
    }:
        sound.set_editor_property("looping", True)
    if not unreal.EditorAssetLibrary.save_loaded_asset(sound, False):
        raise RuntimeError(f"Could not save weapon recording: {name}")
    unreal.log(f"RIVERFRONT_AUDIO_IMPORTED {name} {sound.get_editor_property('duration'):.2f}s")

unreal.EditorAssetLibrary.save_directory(DESTINATION, only_if_is_dirty=False, recursive=True)
unreal.log(f"RIVERFRONT_AUDIO_ALL_DONE count={len(paths)}")
