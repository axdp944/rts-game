"""Import recorded rifle and automatic fire, synthesized effects, and optional squad voices."""

from array import array
from math import exp, pi, sin, tanh
from pathlib import Path
from random import Random
import wave

import unreal


RATE = 48_000
DESTINATION = "/Game/Riverfront/Audio"


def make_sound(path, seconds, shots, tone):
    rng = Random(sum(map(ord, tone)))
    samples = [0.0] * round(seconds * RATE)
    bassy = tone in ("armor", "launch", "mounted_launch", "impact")
    for onset, gain in shots:
        start = round(onset * RATE)
        filtered = 0.0
        for i in range(len(samples) - start):
            t = i / RATE
            noise = rng.uniform(-1.0, 1.0)
            filtered += (noise - filtered) * (0.10 if bassy else 0.24)
            attack = min(t * 4000.0, 1.0)
            if tone in ("launch", "impact"):
                frequency, decay = (120.0, 44.0) if tone == "launch" else (61.0, 12.0)
                crack = 0.35 * noise * exp(-t * 105.0)
                body = (1.14 * sin(2 * pi * (frequency * t - 17.0 * t * t)) + 1.28 * filtered) * exp(-t * decay)
                tail = 0.22 * filtered * exp(-t * 7.2)
            elif tone == "mounted_launch":
                crack = 0.74 * (noise - filtered) * exp(-t * 151.0)
                body = (0.68 * sin(2 * pi * (99.0 * t - 34.0 * t * t)) + 1.33 * filtered) * exp(-t * 29.0)
                tail = 0.16 * filtered * exp(-t * 10.8)
            elif tone == "armor":
                crack = 0.62 * noise * exp(-t * 105.0)
                body = (1.12 * sin(2 * pi * (74.0 * t - 22.0 * t * t)) + 1.55 * filtered) * exp(-t * 13.0)
                tail = 0.20 * filtered * exp(-t * 5.5)
            else:
                crack = 1.20 * (noise - filtered * 0.45) * exp(-t * 167.0)
                body = (0.48 * sin(2 * pi * 192.0 * t) + 0.90 * filtered) * exp(-t * 41.0)
                tail = 0.12 * filtered * exp(-t * 15.0)
            samples[start + i] += gain * attack * (crack + body + tail)

    pcm = array("h", (
        round(29_000 * tanh(sample) * min(1.0, (len(samples) - 1 - i) / (RATE * 0.04)))
        for i, sample in enumerate(samples)
    ))
    with wave.open(str(path), "wb") as output:
        output.setparams((1, 2, RATE, 0, "NONE", "not compressed"))
        output.writeframes(pcm.tobytes())


source = Path(unreal.Paths.project_intermediate_dir()).resolve() / "RiverfrontSources/Audio"
source.mkdir(parents=True, exist_ok=True)
recordings = Path(__file__).resolve().with_name("RiverfrontAudio")
automatic_bursts = [recordings / f"SW_AutomaticRoll{suffix}.wav" for suffix in ("Short", "", "Long")]
carbine_shots = [recordings / f"SW_M4Shot{index:02}.wav" for index in range(1, 4)]
recorded_sounds = automatic_bursts + carbine_shots
for path in recorded_sounds:
    if not path.is_file():
        raise FileNotFoundError(f"Missing weapon recording: {path}")

weapons = (
    ("SW_RifleShot", 0.23, ((0.0, 0.98),), "rifle"),
    ("SW_GrenadeLaunch", 0.29, ((0.0, 0.88),), "launch"),
    ("SW_MK19Launch", 0.32, ((0.0, 1.05),), "mounted_launch"),
    ("SW_GrenadeImpact", 0.63, ((0.0, 1.11), (0.11, 0.17), (0.20, 0.08)), "impact"),
    ("SW_ArmorFire", 0.70, ((0.0, 1.2), (0.093, 0.12), (0.17, 0.06)), "armor"),
)
for name, duration, shots, tone in weapons:
    make_sound(source / f"{name}.wav", duration, shots, tone)

paths = [source / f"{name}.wav" for name, *_ in weapons]
paths.extend(recorded_sounds)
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
    if path in recorded_sounds:
        sound.set_sound_asset_compression_type(unreal.SoundAssetCompressionType.PCM)
        if not unreal.EditorAssetLibrary.save_loaded_asset(sound, False):
            raise RuntimeError(f"Could not save weapon recording: {name}")
    unreal.log(f"RIVERFRONT_AUDIO_IMPORTED {name} {sound.get_editor_property('duration'):.2f}s")
