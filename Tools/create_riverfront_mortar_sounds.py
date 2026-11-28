"""Cut the field recording and build separate launch and impact cues for Riverfront."""
import argparse
from pathlib import Path

import numpy as np
from scipy.io import wavfile
from scipy.signal import butter, sosfilt

ROOT = Path(__file__).resolve().parents[1]
OUTPUT = ROOT / "Intermediate/RiverfrontSources/Mortar"
# Close microphone transients in Attabi's V1/3 Mortar Range B-Roll, in source seconds.
LAUNCHES = (136.669, 144.634, 151.855)
# Separate downrange transients in Paul Criner's Explosion B-Roll.
BLASTS = (74.831, 84.584, 134.973)


def cut(audio, rate, peak, duration):
    # Locate the leading edge around the energy peak. Leave a little air before it.
    start = round((peak - .085) * rate)
    nearby = abs(audio[start:round((peak + .01) * rate)])
    onset = start + np.flatnonzero(nearby > .18 * nearby.max())[0]
    start = onset - round(.006 * rate)
    clip = audio[start:start + round(rate * duration)].copy()
    t = np.arange(len(clip)) / rate
    clip *= np.clip(t / .003, 0, 1) * np.clip((duration - t) / .13, 0, 1)
    return clip


def read_mono(path):
    rate, raw = wavfile.read(path)
    if raw.ndim != 1 or raw.dtype != np.int16:
        raise ValueError("Supply the mono PCM16 soundtrack.")
    return rate, raw.astype(float) / 32768.


def render(launch_path, impact_path):
    rate, audio = read_mono(launch_path)
    impact_rate, blasts = read_mono(impact_path)
    if impact_rate != rate:
        raise ValueError("Decode both soundtracks at the same sample rate.")
    OUTPUT.mkdir(parents=True, exist_ok=True)
    for take, (launch, blast) in enumerate(zip(LAUNCHES, BLASTS), 1):
        close = cut(audio, rate, launch, .78)
        t = np.maximum(0, np.arange(len(close)) / rate - .008)
        # A struck-metal overtone blooms just after the crack and dies before the echo.
        ring = (.15 * np.sin(2*np.pi*(735 + take*19)*t) +
                .095 * np.sin(2*np.pi*(1840 + take*31)*t)) * (1 - np.exp(-t/.004)) * np.exp(-t/.105)
        launch_mix = close + ring
        snap = cut(blasts, rate, blast, 1.32)
        # Stretch the recorded body's complex tail and soften the later reflections.
        long = np.interp(np.arange(round(len(snap)*1.22))/1.22, np.arange(len(snap)), snap)
        body = sosfilt(butter(3, 530, fs=rate, output="sos"), long)
        air = sosfilt(butter(2, 2400, fs=rate, output="sos"), long)
        mix = np.zeros(len(long) + round(.58*rate))
        mix[:len(snap)] += .93 * snap
        mix[:len(body)] += .82 * body
        for delay, gain in ((.085,.35), (.24 + take*.013,.22), (.48,.13)):
            at = round(rate * delay)
            mix[at:at + len(air)] += gain * air
        for name, samples in (("Launch", launch_mix), ("Impact", mix)):
            samples = sosfilt(butter(2, 32, btype="highpass", fs=rate, output="sos"), samples)
            wavfile.write(OUTPUT / f"SW_Mortar{name}{take:02d}.wav", rate,
                          np.rint(samples * (29600 / max(abs(samples)))).astype("<i2"))


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("launch_soundtrack", type=Path)
    parser.add_argument("impact_soundtrack", type=Path)
    args = parser.parse_args()
    render(args.launch_soundtrack, args.impact_soundtrack)
