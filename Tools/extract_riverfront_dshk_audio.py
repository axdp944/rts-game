"""Archive the supplied DShK firing MP3 and extract two 5-shot burst WAVs for Unreal.

Extracts the two user-marked 5-shot DShK bursts:
  - Clip 1: 1:05-1:08 -> Tools/RiverfrontAudio/SW_DShKBurst01.wav
  - Clip 2: 1:39-1:41 -> Tools/RiverfrontAudio/SW_DShKBurst02.wav

Measures the exact 5-shot onset cadence in each burst, trims cleanly to the first
transient, normalizes to -1.0 dBFS, writes 48 kHz 16-bit mono PCM WAVs, and
updates ReferenceArchive/Riverfront/manifest.csv.
"""

from __future__ import annotations

import argparse
import csv
import hashlib
import json
import shutil
import subprocess
import wave
from pathlib import Path

import imageio_ffmpeg
import numpy as np

ROOT = Path(__file__).resolve().parents[1]
ARCHIVE = ROOT / "ReferenceArchive/Riverfront"
DSHK_AUDIO_ARCHIVE = ARCHIVE / "DShK-M1938/audio-references"
GAME_AUDIO = ROOT / "Tools/RiverfrontAudio"
RATE = 48_000


def decode_mp3_mono_48k(mp3_path: Path) -> np.ndarray:
    ffmpeg = imageio_ffmpeg.get_ffmpeg_exe()
    cmd = [
        ffmpeg,
        "-v", "error",
        "-i", str(mp3_path),
        "-ac", "1",
        "-ar", str(RATE),
        "-f", "f32le",
        "-",
    ]
    raw = subprocess.check_output(cmd)
    return np.frombuffer(raw, dtype=np.float32).copy()


def highpass_1pole(x: np.ndarray, cutoff_hz: float = 38.0) -> np.ndarray:
    rc = 1.0 / (2.0 * np.pi * cutoff_hz)
    dt = 1.0 / RATE
    alpha = rc / (rc + dt)
    y = np.empty_like(x)
    y[0] = x[0]
    for i in range(1, len(x)):
        y[i] = alpha * (y[i - 1] + x[i] - x[i - 1])
    return y


def find_shot_onsets(segment: np.ndarray, min_gap_s: float = 0.065) -> list[float]:
    """Detect the 5 main gunshot transient peaks inside a short burst segment."""
    win = int(0.008 * RATE)
    env = np.convolve(np.abs(segment), np.ones(win) / win, mode="same")
    # Also compute fast onset energy
    peak_val = float(np.max(env))
    if peak_val <= 1e-6:
        return []
    thresh = peak_val * 0.42
    min_gap = int(min_gap_s * RATE)
    peaks: list[int] = []
    i = 0
    n = len(env)
    while i < n:
        if env[i] >= thresh:
            # Find local peak within next 30 ms
            end = min(n, i + int(0.030 * RATE))
            local_idx = i + int(np.argmax(env[i:end]))
            peaks.append(local_idx)
            i = local_idx + min_gap
        else:
            i += 1
    return [p / RATE for p in peaks]


def extract_burst(
    full_audio: np.ndarray,
    start_s: float,
    end_s: float,
    tail_s: float = 1.05,
) -> tuple[np.ndarray, dict]:
    i0 = max(0, int(start_s * RATE))
    i1 = min(len(full_audio), int(end_s * RATE))
    window = full_audio[i0:i1]
    onsets = find_shot_onsets(window)
    if not onsets:
        raise RuntimeError(f"No shot transients detected in {start_s:.2f}..{end_s:.2f}s")

    # Anchor clip start 10 ms before the first shot peak so Unreal plays with zero lag
    first_abs_s = start_s + onsets[0]
    last_abs_s = start_s + onsets[-1]
    clip_start = max(0, int((first_abs_s - 0.012) * RATE))
    clip_end = min(len(full_audio), int((last_abs_s + tail_s) * RATE))
    clip = highpass_1pole(full_audio[clip_start:clip_end], cutoff_hz=38.0)

    # Smooth 6 ms fade-in and 180 ms fade-out
    fin = min(int(0.006 * RATE), len(clip) // 4)
    fout = min(int(0.180 * RATE), len(clip) // 2)
    clip[:fin] *= np.linspace(0.0, 1.0, fin, dtype=np.float32)
    clip[-fout:] *= np.linspace(1.0, 0.0, fout, dtype=np.float32)

    peak = float(np.max(np.abs(clip)))
    if peak > 0:
        clip = clip * (0.90 / peak)

    rel_onsets = [round(start_s + o - (clip_start / RATE), 4) for o in onsets]
    gaps = [round(rel_onsets[k + 1] - rel_onsets[k], 4) for k in range(len(rel_onsets) - 1)]
    meta = {
        "window_s": [start_s, end_s],
        "clip_start_s": round(clip_start / RATE, 3),
        "clip_end_s": round(clip_end / RATE, 3),
        "duration_s": round(len(clip) / RATE, 3),
        "detected_shots": len(rel_onsets),
        "shot_onsets_s": rel_onsets,
        "inter_shot_gaps_s": gaps,
        "mean_gap_s": round(float(np.mean(gaps)), 4) if gaps else 0.0,
    }
    return clip, meta


def write_wav_16bit(path: Path, samples: np.ndarray) -> None:
    pcm = np.clip(np.round(samples * 32767.0), -32768, 32767).astype("<i2")
    with wave.open(str(path), "wb") as wf:
        wf.setparams((1, 2, RATE, 0, "NONE", "not compressed"))
        wf.writeframes(pcm.tobytes())


def update_manifest(entries: list[tuple[Path, str]]) -> None:
    manifest_path = ARCHIVE / "manifest.csv"
    rows = []
    entry_paths = {p.relative_to(ARCHIVE).as_posix() for p, _ in entries}
    if manifest_path.exists():
        with manifest_path.open(newline="", encoding="utf-8-sig") as f:
            rows = [r for r in csv.DictReader(f) if r["archive_path"] not in entry_paths]
    for path, src in entries:
        data = path.read_bytes()
        rows.append(
            {
                "category": "DShK-M1938",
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
    parser = argparse.ArgumentParser()
    parser.add_argument("--source-mp3", type=Path, required=True)
    args = parser.parse_args()

    DSHK_AUDIO_ARCHIVE.mkdir(parents=True, exist_ok=True)
    GAME_AUDIO.mkdir(parents=True, exist_ok=True)

    archived_mp3 = DSHK_AUDIO_ARCHIVE / "dshk-firing-reference-01.mp3"
    if args.source_mp3.resolve() != archived_mp3.resolve():
        shutil.copy2(args.source_mp3, archived_mp3)

    audio = decode_mp3_mono_48k(archived_mp3)
    print(f"Decoded MP3: {len(audio) / RATE:.2f}s @ {RATE} Hz")

    # User-specified 5-shot burst time markers: 1:05-1:08 (65..68.2s) and 1:39-1:41 (99..101.2s)
    specs = [
        ("SW_DShKBurst01", 65.5, 68.2, 0.95, "1:05-1:08"),
        ("SW_DShKBurst02", 99.0, 101.3, 0.95, "1:39-1:41"),
    ]
    report = {}
    manifest_entries = [
        (
            archived_mp3,
            f"User-supplied DShK firing audio attachment ({args.source_mp3.name}); marked bursts at 1:05-1:08 and 1:39-1:41",
        )
    ]

    for name, s0, s1, tail, label in specs:
        clip, meta = extract_burst(audio, s0, s1, tail_s=tail)
        game_wav = GAME_AUDIO / f"{name}.wav"
        arch_wav = DSHK_AUDIO_ARCHIVE / f"{name}.wav"
        write_wav_16bit(game_wav, clip)
        write_wav_16bit(arch_wav, clip)
        report[name] = meta
        manifest_entries.append(
            (
                arch_wav,
                f"Extracted 5-shot DShK burst ({label}) from ReferenceArchive/Riverfront/DShK-M1938/audio-references/dshk-firing-reference-01.mp3 by Tools/extract_riverfront_dshk_audio.py",
            )
        )
        print(f"{name}: {json.dumps(meta)}")

    (DSHK_AUDIO_ARCHIVE / "dshk-burst-analysis.json").write_text(
        json.dumps(report, indent=2) + "\n", encoding="utf-8"
    )
    update_manifest(manifest_entries)
    print("Archived MP3, exported WAVs, and updated manifest.csv.")


if __name__ == "__main__":
    main()
