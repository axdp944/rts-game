"""Synthesize authentic RPG-7 launch/backblast/sustainer and shrapnel impact audio.

Design reference: https://www.youtube.com/watch?v=0G7Scj-qZis (real RPG-7 firing).
No YouTube audio samples are copied; all waveforms are authored procedurally from
RPG-7 acoustic stages:
  1. SW_RPGLaunch01/02.wav (~1.35 s): initial booster charge tube thump/pop,
     venturi backblast roar, and ~90 ms delayed sustainer rocket motor whoosh
     with downward Doppler sweep as the rocket accelerates downrange.
  2. SW_RPGImpact01/02.wav (~1.65 s): sharp HE-frag detonation crack, concussive
     sub-thump, high-frequency shrapnel/fragmentation zip bursts, and rumble tail.

Writes 48 kHz 16-bit mono PCM WAVs to Tools/RiverfrontAudio/ and archives copies
in ReferenceArchive/Riverfront/Taliban-infantry/audio-reviews/ with manifest entries.
"""

from __future__ import annotations

import csv
import hashlib
import wave
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
GAME_AUDIO = ROOT / "Tools/RiverfrontAudio"
ARCHIVE = ROOT / "ReferenceArchive/Riverfront"
RPG_ARCHIVE = ARCHIVE / "Taliban-infantry/audio-reviews"
RATE = 48_000


def lowpass_1pole(x: np.ndarray, cutoff_hz: float) -> np.ndarray:
    rc = 1.0 / (2.0 * np.pi * cutoff_hz)
    dt = 1.0 / RATE
    a = dt / (rc + dt)
    y = np.empty_like(x)
    y[0] = a * x[0]
    for i in range(1, len(x)):
        y[i] = y[i - 1] + a * (x[i] - y[i - 1])
    return y


def highpass_1pole(x: np.ndarray, cutoff_hz: float) -> np.ndarray:
    rc = 1.0 / (2.0 * np.pi * cutoff_hz)
    dt = 1.0 / RATE
    a = rc / (rc + dt)
    y = np.empty_like(x)
    y[0] = x[0]
    for i in range(1, len(x)):
        y[i] = a * (y[i - 1] + x[i] - x[i - 1])
    return y


def bandpass(x: np.ndarray, low_hz: float, high_hz: float) -> np.ndarray:
    return highpass_1pole(lowpass_1pole(x, high_hz), low_hz)


def synthesize_rpg_launch(seed: int) -> np.ndarray:
    rng = np.random.default_rng(seed)
    dur = 1.38
    n = int(round(dur * RATE))
    t = np.arange(n, dtype=np.float64) / RATE
    raw1 = rng.standard_normal(n).astype(np.float32)
    raw2 = rng.standard_normal(n).astype(np.float32)
    raw3 = rng.standard_normal(n).astype(np.float32)

    pvar = rng.uniform(0.95, 1.05)

    # 1) Booster charge ignition pop & hollow 40mm launch tube thump (0.00 - 0.12 s)
    f_tube = 62.0 * pvar + 135.0 * pvar * np.exp(-t * 52.0)
    tube_phase = 2.0 * np.pi * np.cumsum(f_tube) / RATE
    atk = np.minimum(t * 2500.0, 1.0)
    booster_thump = 1.45 * np.sin(tube_phase) * np.exp(-t * 26.0) * atk
    booster_crack = bandpass(raw1, 320.0, 3200.0).astype(np.float64) * 2.1 * np.exp(-t * 42.0) * atk

    # 2) Rear venturi backblast gas rush (peaks ~35 ms, decays over ~320 ms)
    bb_env = np.minimum(t / 0.028, 1.0) * np.exp(-np.maximum(0.0, t - 0.025) * 8.5)
    backblast = bandpass(raw2, 160.0, 2600.0).astype(np.float64) * 1.45 * bb_env

    # 3) Rocket sustainer motor ignition (~85 ms downrange): fierce jet hiss + subtle screech
    t_sus = np.maximum(0.0, t - 0.078)
    sus_gate = (t >= 0.078).astype(np.float64)
    sus_env = sus_gate * np.minimum(t_sus / 0.035, 1.0) * np.exp(-t_sus * 3.1)
    # Two-band rocket exhaust with slight downward Doppler sweep
    jet_hi = bandpass(raw3, 1200.0, 5800.0).astype(np.float64)
    jet_mid = bandpass(raw1, 450.0, 1800.0).astype(np.float64)
    # Crossfade from brighter high-end to darker mid-end as rocket flies away
    doppler_blend = np.exp(-t_sus * 2.6)
    sustainer = (1.35 * jet_hi * doppler_blend + 1.15 * jet_mid * (0.4 + 0.6 * (1.0 - doppler_blend))) * sus_env
    # Subtle propellant nozzle whistle
    f_whistle = (1950.0 * pvar) * (0.72 + 0.28 * np.exp(-t_sus * 3.5))
    whistle = 0.09 * np.sin(2.0 * np.pi * np.cumsum(f_whistle) / RATE) * sus_env

    # 4) Outdoor valley echo tail
    out = booster_thump + booster_crack + backblast + sustainer + whistle
    refl = np.zeros_like(out)
    for d_s, att in ((0.065, 0.20), (0.145, 0.11)):
        d = int(round(d_s * RATE))
        refl[d:] += out[:-d] * att
    mix = (out + lowpass_1pole(refl.astype(np.float32), 1200.0)).astype(np.float32)
    mix = highpass_1pole(mix, 30.0)
    mix = np.tanh(mix * 1.20).astype(np.float32)

    fin = int(0.004 * RATE)
    fout = int(0.180 * RATE)
    mix[:fin] *= np.linspace(0.0, 1.0, fin, dtype=np.float32)
    mix[-fout:] *= np.linspace(1.0, 0.0, fout, dtype=np.float32)
    peak = float(np.max(np.abs(mix)))
    if peak > 0:
        mix *= 0.90 / peak
    return mix


def synthesize_rpg_impact(seed: int) -> np.ndarray:
    rng = np.random.default_rng(seed)
    dur = 1.65
    n = int(round(dur * RATE))
    t = np.arange(n, dtype=np.float64) / RATE
    raw1 = rng.standard_normal(n).astype(np.float32)
    raw2 = rng.standard_normal(n).astype(np.float32)
    pvar = rng.uniform(0.95, 1.05)

    atk = np.minimum(t * 3200.0, 1.0)
    # 1) Sharp HE-frag shockwave crack + deep concussive sub-punch
    f_sub = 34.0 * pvar + 96.0 * pvar * np.exp(-t * 36.0)
    sub = 1.55 * np.sin(2.0 * np.pi * np.cumsum(f_sub) / RATE) * np.exp(-t * 14.0) * atk
    crack = bandpass(raw1, 450.0, 5200.0).astype(np.float64) * 2.5 * np.exp(-t * 58.0) * atk
    boom = bandpass(raw2, 55.0, 520.0).astype(np.float64) * 1.75 * np.exp(-t * 4.4) * np.minimum(t * 90.0, 1.0)

    # 2) Crisp outward shrapnel zip/metallic fragment scatter (12..240 ms)
    shrap = np.zeros(n, dtype=np.float64)
    for _ in range(14):
        s0 = rng.uniform(0.014, 0.21)
        idx = int(round(s0 * RATE))
        slen = min(n - idx, int(round(rng.uniform(0.025, 0.085) * RATE)))
        if slen <= 10:
            continue
        ts = np.arange(slen, dtype=np.float64) / RATE
        f0 = rng.uniform(1600.0, 5400.0)
        f_zip = f0 * np.exp(-ts * rng.uniform(8.0, 22.0))
        env = np.sin(np.pi * ts / (slen / RATE)) * rng.uniform(0.06, 0.16)
        shrap[idx : idx + slen] += np.sin(2.0 * np.pi * np.cumsum(f_zip) / RATE) * env

    # 3) Debris/dirt rain scatter
    debris = bandpass(raw1, 900.0, 4200.0).astype(np.float64) * 0.35 * np.exp(-np.maximum(0.0, t - 0.04) * 5.8)

    out = sub + crack + boom + shrap + debris
    mix = highpass_1pole(out.astype(np.float32), 26.0)
    mix = np.tanh(mix * 1.30).astype(np.float32)

    fin = int(0.003 * RATE)
    fout = int(0.220 * RATE)
    mix[:fin] *= np.linspace(0.0, 1.0, fin, dtype=np.float32)
    mix[-fout:] *= np.linspace(1.0, 0.0, fout, dtype=np.float32)
    peak = float(np.max(np.abs(mix)))
    if peak > 0:
        mix *= 0.90 / peak
    return mix


def write_wav_16bit(path: Path, samples: np.ndarray) -> None:
    pcm = np.clip(np.round(samples * 32767.0), -32768, 32767).astype("<i2")
    with wave.open(str(path), "wb") as wf:
        wf.setparams((1, 2, RATE, 0, "NONE", "not compressed"))
        wf.writeframes(pcm.tobytes())


def update_manifest(entries: list[tuple[Path, str]]) -> None:
    manifest_path = ARCHIVE / "manifest.csv"
    entry_paths = {p.relative_to(ARCHIVE).as_posix() for p, _ in entries}
    rows = []
    if manifest_path.exists():
        with manifest_path.open(newline="", encoding="utf-8-sig") as f:
            rows = [r for r in csv.DictReader(f) if r["archive_path"] not in entry_paths]
    for path, src in entries:
        data = path.read_bytes()
        rows.append(
            {
                "category": "Taliban-infantry",
                "section": path.parent.name,
                "archive_path": path.relative_to(ARCHIVE).as_posix(),
                "original_source": src,
                "bytes": str(len(data)),
                "sha256": hashlib.sha256(data).hexdigest(),
            }
        )
    rows.sort(key=lambda r: (r["category"], r["section"], r["archive_path"]))
    with manifest_path.open("w", newline="", encoding="utf-8") as f:
        w = csv.DictWriter(
            f, fieldnames=["category", "section", "archive_path", "original_source", "bytes", "sha256"]
        )
        w.writeheader()
        w.writerows(rows)


def main() -> None:
    GAME_AUDIO.mkdir(parents=True, exist_ok=True)
    RPG_ARCHIVE.mkdir(parents=True, exist_ok=True)
    items = [
        ("SW_RPGLaunch01", synthesize_rpg_launch(7101), "Synthesized RPG-7 launch (booster pop, venturi backblast, sustainer whoosh) by Tools/create_riverfront_rpg_audio.py; design reference: https://www.youtube.com/watch?v=0G7Scj-qZis"),
        ("SW_RPGLaunch02", synthesize_rpg_launch(7102), "Synthesized alternate RPG-7 launch by Tools/create_riverfront_rpg_audio.py; design reference: https://www.youtube.com/watch?v=0G7Scj-qZis"),
        ("SW_RPGImpact01", synthesize_rpg_impact(7201), "Synthesized RPG-7 HE-frag shrapnel detonation by Tools/create_riverfront_rpg_audio.py"),
        ("SW_RPGImpact02", synthesize_rpg_impact(7202), "Synthesized alternate RPG-7 HE-frag shrapnel detonation by Tools/create_riverfront_rpg_audio.py"),
    ]
    manifest_entries = []
    for name, samples, desc in items:
        write_wav_16bit(GAME_AUDIO / f"{name}.wav", samples)
        arch = RPG_ARCHIVE / f"{name}.wav"
        write_wav_16bit(arch, samples)
        manifest_entries.append((arch, desc))
        print(f"Generated {name}.wav ({len(samples) / RATE:.2f}s)")
    update_manifest(manifest_entries)
    print("RPG audio generation and manifest update complete.")


if __name__ == "__main__":
    main()
