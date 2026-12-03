"""Synthesize physically grounded AH-64 Apache rotor/turbine loop and M230 30mm bursts.

Acoustic basis:
  - Main rotor: 4 blades @ 285 RPM -> 19.0 Hz blade-pass frequency (BPF) + BVI slap
    and modulated downwash whoosh (exact 76 cycles in 4.00 s for seamless looping).
  - Scissor tail rotor: 4 asymmetric blades (55/125 deg) @ 1350 RPM -> dominant 2x
    pair-pass buzz at 45.0 Hz + phase-shifted harmonics (exact 180 cycles in 4.00 s).
  - Twin GE T700 turboshaft engines: subtle dual-detuned compressor/gearbox whine
    (~1.48 kHz / 2.92 kHz) and broadband exhaust roar.
  - M230 30x113mm Chain Gun: 625 RPM (~0.096 s/round) heavy concussive low-mid
    thump, crisp muzzle bark, mechanical chain-drive clack, and outdoor blast tail
    (design reference: https://www.youtube.com/watch?v=bXyLZ9m1ka4 around 0:27).

Writes 48 kHz 16-bit mono PCM WAVs to Tools/RiverfrontAudio/ and archives copies
in ReferenceArchive/Riverfront/Apache/audio-reviews/ with manifest entries.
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
APACHE_AUDIO_ARCHIVE = ARCHIVE / "Apache/audio-reviews"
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


def make_loopable_noise(n: int, rng: np.random.Generator, low_hz: float, high_hz: float) -> np.ndarray:
    """Create band-limited noise that wraps seamlessly from sample n-1 to sample 0."""
    pad = int(0.35 * RATE)
    raw = rng.standard_normal(n + pad).astype(np.float32)
    flt = bandpass(raw, low_hz, high_hz)
    body = flt[:n].copy()
    tail = flt[n:]
    fade = np.linspace(0.0, 1.0, pad, dtype=np.float32)
    body[:pad] = body[:pad] * fade + tail * (1.0 - fade)
    return body


def synthesize_apache_rotor_loop(duration_s: float = 4.0) -> np.ndarray:
    n = int(round(duration_s * RATE))
    t = np.arange(n, dtype=np.float64) / RATE
    rng = np.random.default_rng(6401)

    # 1) Main rotor: 4 blades @ 285 RPM -> 19.0 Hz BPF (76 exact cycles in 4.0 s)
    # Real helicopter rotor sound is dominated by rhythmic broadband air-chop ("whup-whup-whup")
    # with deep sub-bass pressure pulses rather than harsh tonal buzz.
    bpf = 19.0
    phase_mr = 2.0 * np.pi * bpf * t
    chop = (0.5 * (1.0 + np.cos(phase_mr))) ** 2.4
    slap = np.maximum(0.0, np.cos(phase_mr - 0.14)) ** 6.5

    sub_thump = (
        0.32 * np.sin(phase_mr)
        + 0.16 * np.sin(2.0 * phase_mr + 0.3)
    ).astype(np.float32)

    air_sub = make_loopable_noise(n, rng, 35.0, 165.0)
    air_body = make_loopable_noise(n, rng, 140.0, 580.0)
    air_slap = make_loopable_noise(n, rng, 420.0, 1450.0)
    main_rotor_air = (
        air_sub * (0.45 + 1.65 * chop).astype(np.float32)
        + air_body * (0.28 + 1.35 * chop).astype(np.float32)
        + air_slap * (0.08 + 0.85 * slap).astype(np.float32)
    )

    # 2) Asymmetric 4-blade scissor tail rotor (1350 RPM -> 45 Hz pair flutter in airflow)
    p_tr = 2.0 * np.pi * 22.5 * t
    offset_rad = np.deg2rad(55.0)
    scissor_env = (
        0.5 + 0.30 * np.cos(2.0 * p_tr) + 0.22 * np.cos(2.0 * (p_tr + offset_rad))
    ).astype(np.float32)
    tail_air = make_loopable_noise(n, rng, 550.0, 2400.0) * (0.25 + 0.55 * np.maximum(0.0, scissor_env))
    tail_hum = (0.045 * np.sin(2.0 * p_tr) + 0.025 * np.sin(4.0 * p_tr + offset_rad)).astype(np.float32)

    # 3) Twin GE T700 turboshaft engines: smooth jet exhaust rush + gentle dual-detuned turbine whine
    turbine_rush = make_loopable_noise(n, rng, 260.0, 3400.0) * 0.24
    turbine_whine = (
        0.028 * np.sin(2.0 * np.pi * 1620.0 * t)
        + 0.022 * np.sin(2.0 * np.pi * 1624.5 * t + 0.7)
        + 0.015 * np.sin(2.0 * np.pi * 3240.0 * t + 0.3)
    ).astype(np.float32) * (0.88 + 0.12 * np.sin(2.0 * np.pi * 0.75 * t)).astype(np.float32)

    mix = (
        0.48 * sub_thump
        + 1.65 * main_rotor_air
        + 0.42 * tail_air
        + tail_hum
        + 0.55 * turbine_rush
        + turbine_whine
    )
    mix = highpass_1pole(mix, 24.0)
    mix = lowpass_1pole(mix, 4800.0)
    mix = np.tanh(mix * 1.05).astype(np.float32)
    peak = float(np.max(np.abs(mix)))
    if peak > 0:
        mix *= 0.80 / peak
    return mix


def synthesize_m230_burst(seed: int, rounds: int = 6, beat_s: float = 0.096) -> np.ndarray:
    """Synthesize a 6-round M230 30x113mm chain gun burst (~625 RPM)."""
    rng = np.random.default_rng(seed)
    tail_s = 1.05
    total_s = 0.012 + (rounds - 1) * beat_s + tail_s
    n = int(round(total_s * RATE))
    out = np.zeros(n, dtype=np.float64)

    for k in range(rounds):
        jitter = rng.uniform(-0.0022, 0.0022) if k > 0 else 0.0
        onset = 0.010 + k * beat_s + jitter
        start = int(round(onset * RATE))
        shot_len = min(n - start, int(round(0.85 * RATE)))
        ts = np.arange(shot_len, dtype=np.float64) / RATE

        # Slight per-shot pitch & intensity variation
        pitch_var = rng.uniform(0.96, 1.04)
        gain_var = rng.uniform(0.92, 1.05)

        # 1) Concussive 30mm low-end "THUMP" (fast downward pitch sweep 145 Hz -> 44 Hz)
        f_sweep = 44.0 * pitch_var + 105.0 * pitch_var * np.exp(-ts * 48.0)
        phase = 2.0 * np.pi * np.cumsum(f_sweep) / RATE
        attack = np.minimum(ts * 1800.0, 1.0)
        thump = 1.45 * np.sin(phase) * np.exp(-ts * 21.0) * attack

        # 2) Heavy mid-punch muzzle blast bark (220-1600 Hz noise burst)
        raw_n = rng.standard_normal(shot_len).astype(np.float32)
        bark = bandpass(raw_n, 180.0, 1750.0).astype(np.float64) * 2.2 * np.exp(-ts * 32.0) * attack

        # 3) Crisp high-mid supersonic snap & electric chain-drive bolt clack
        crack = bandpass(raw_n, 1600.0, 5200.0).astype(np.float64) * 1.15 * np.exp(-ts * 95.0) * attack
        clack_env = np.exp(-np.abs(ts - 0.018) * 160.0)
        clack = 0.22 * np.sin(2.0 * np.pi * 2450.0 * pitch_var * ts) * clack_env

        # 4) Outdoor heavy-cannon low-mid boom tail
        tail_noise = bandpass(rng.standard_normal(shot_len).astype(np.float32), 75.0, 620.0).astype(np.float64)
        boom_tail = 0.42 * tail_noise * np.exp(-ts * 5.2) * np.minimum(ts * 80.0, 1.0)

        out[start : start + shot_len] += gain_var * (thump + bark + crack + clack + boom_tail)

    # Subtle distant slap-back reflection across the riverfront valley (+55 ms & +115 ms)
    refl = np.zeros_like(out)
    for delay_s, atten in ((0.058, 0.22), (0.124, 0.12)):
        d = int(round(delay_s * RATE))
        if d < n:
            refl[d:] += out[:-d] * atten
    refl = lowpass_1pole(refl.astype(np.float32), 1100.0).astype(np.float64)
    mix = (out + refl).astype(np.float32)
    mix = highpass_1pole(mix, 30.0)
    mix = np.tanh(mix * 1.25).astype(np.float32)

    # Smooth 5 ms fade-in, 180 ms fade-out
    fin = int(0.005 * RATE)
    fout = int(0.180 * RATE)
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
                "category": "Apache",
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
    APACHE_AUDIO_ARCHIVE.mkdir(parents=True, exist_ok=True)

    outputs = [
        (
            "SW_ApacheRotorLoop",
            synthesize_apache_rotor_loop(4.0),
            "Synthesized AH-64 Apache 4-blade main rotor (19 Hz BPF), asymmetric scissor tail rotor (45 Hz pair rate), and twin T700 turbine loop by Tools/create_riverfront_apache_audio.py",
        ),
        (
            "SW_Apache30mmBurst01",
            synthesize_m230_burst(3001, rounds=6, beat_s=0.096),
            "Synthesized M230 30x113mm chain gun 6-round burst (~625 RPM) by Tools/create_riverfront_apache_audio.py; design reference: https://www.youtube.com/watch?v=bXyLZ9m1ka4 (~0:27)",
        ),
        (
            "SW_Apache30mmBurst02",
            synthesize_m230_burst(3002, rounds=6, beat_s=0.096),
            "Synthesized alternate M230 30x113mm chain gun 6-round burst (~625 RPM) by Tools/create_riverfront_apache_audio.py; design reference: https://www.youtube.com/watch?v=bXyLZ9m1ka4 (~0:27)",
        ),
    ]

    manifest_entries = []
    for name, samples, desc in outputs:
        game_path = GAME_AUDIO / f"{name}.wav"
        arch_path = APACHE_AUDIO_ARCHIVE / f"{name}.wav"
        write_wav_16bit(game_path, samples)
        write_wav_16bit(arch_path, samples)
        manifest_entries.append((arch_path, desc))
        print(f"Generated {name}.wav ({len(samples) / RATE:.2f}s)")

    update_manifest(manifest_entries)
    print("Apache audio generation and manifest update complete.")


if __name__ == "__main__":
    main()
