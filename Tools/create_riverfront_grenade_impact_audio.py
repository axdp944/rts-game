"""Generate the three original Riverfront grenade impact cues and import them in Unreal."""

from array import array
from math import exp, pi, tanh
from pathlib import Path
from random import Random
import wave


RATE = 48_000
CUES = ("SW_GrenadeImpact", "SW_GrenadeImpact02", "SW_GrenadeImpact03")


def filter_step(hz):
    return 1.0 - exp(-2.0 * pi * hz / RATE)


def write_wave(path, samples):
    pcm = array("h", (round(max(-1.0, min(1.0, sample)) * 32767) for sample in samples))
    with wave.open(str(path), "wb") as output:
        output.setparams((1, 2, RATE, 0, "NONE", "not compressed"))
        output.writeframes(pcm.tobytes())


def impact(seed):
    rng = Random(seed)
    length = round(0.96 * RATE)
    dry = [0.0] * length
    low = low_pass = mid = upper = dc = 0.0
    low_step, mid_step, upper_step, dc_step = map(filter_step, (146, 930, 6100, 38))
    pressure_decay = rng.uniform(.017, .024)
    for index in range(round(.27 * RATE)):
        t = index / RATE
        noise = rng.uniform(-1, 1)
        low += low_step * (noise - low)
        low_pass += low_step * (low - low_pass)
        mid += mid_step * (noise - mid)
        upper += upper_step * (noise - upper)
        attack = min(1.0, t / .00023)
        snap = (1.9 * (upper - mid) + .32 * (noise - upper)) * exp(-t / .011)
        mid_body = 1.7 * (mid - low) * exp(-t / .039)
        bottom = 5.3 * low_pass * exp(-t / .069)
        pressure = 2.7 * (exp(-t / pressure_decay) - exp(-t / .0019))
        dc += dc_step * (pressure - dc)
        dry[index] = attack * (snap + mid_body + bottom + pressure - dc)

    result = dry.copy()
    # Darker, quieter early reflections keep the pick of each shot audible.
    for delay, gain, cutoff in ((.071, .34, 2600), (.147, .24, 1680), (.239, .14, 1050)):
        offset = round((delay + rng.uniform(-.008, .008)) * RATE)
        smoothing = filter_step(cutoff)
        weight = filter_step(105)
        echo = rumble = 0.0
        for index, sample in enumerate(dry[:length - offset]):
            echo += smoothing * (sample - echo)
            rumble += weight * (echo - rumble)
            result[index + offset] += gain * (echo - .74 * rumble)

    # A diffuse wash connects the reflections without repeating the transient.
    room = room_low = 0.0
    room_step, room_low_step = map(filter_step, (770, 85))
    for index in range(round(.033 * RATE), length):
        room += room_step * (rng.uniform(-1.0, 1.0) - room)
        room_low += room_low_step * (room - room_low)
        t = index / RATE - .033
        tail = .47 * (1.0 - exp(-t / .029)) * exp(-t / .19) * (room - room_low)
        result[index] += tail

    # Bring up the body and reflections once the sharp onset has passed,
    # while capping the peak for overlapping tails and rifle fire.
    peak = max(abs(sample) for sample in result)
    return [
        .87 * tanh((2.15 + 2.20 * (1.0 - exp(-i / (.026 * RATE)))) * sample / peak)
        * min(1.0, (length - 1 - i) / (.085 * RATE))
        for i, sample in enumerate(result)
    ]


def generate(folder):
    folder.mkdir(parents=True, exist_ok=True)
    paths = []
    for name, seed in zip(CUES, (4811, 9029, 13337)):
        path = folder / f"{name}.wav"
        write_wave(path, impact(seed))
        paths.append(path)
    return paths


def import_impacts(unreal):
    folder = Path(unreal.Paths.project_intermediate_dir()).resolve() / "RiverfrontSources/Audio"
    destination = "/Game/Riverfront/Audio"
    editor = unreal.EditorAssetLibrary
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    for path in generate(folder):
        task = unreal.AssetImportTask()
        task.filename = str(path)
        task.destination_path = destination
        task.automated = True
        task.replace_existing = True
        tools.import_asset_tasks([task])
        sounds = [obj for obj in task.get_objects() if isinstance(obj, unreal.SoundWave)]
        if len(sounds) != 1 or sounds[0].get_editor_property("duration") <= 0:
            raise RuntimeError(f"Could not import {path.stem}")
        sound = sounds[0]
        sound.set_sound_asset_compression_type(unreal.SoundAssetCompressionType.PCM)
        if not editor.save_loaded_asset(sound, False):
            raise RuntimeError(f"Could not save {path.stem}")
        unreal.log(f"RIVERFRONT_IMPACT_AUDIO_IMPORTED {path.stem} {sound.get_editor_property('duration'):.2f}s")


if __name__ == "__main__":
    try:
        import unreal
    except ModuleNotFoundError:
        generate(Path(__file__).resolve().parents[1] / "Intermediate/RiverfrontSources/Audio")
    else:
        import_impacts(unreal)
