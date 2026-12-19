"""Mix frame-synchronized game audio from RIVERFRONT_AUDIO_SYNC logs and encode CloseCombatHighlight.mp4.

Run with:
  Intermediate/RiverfrontMortarSound/env/Scripts/python.exe Tools/build_cqc_highlight_video.py
"""

from __future__ import annotations

import argparse
import re
import subprocess
from pathlib import Path
import numpy as np
import soundfile as sf

ROOT = Path(__file__).resolve().parents[1]
DEFAULT_CAP_DIR = ROOT / "Saved" / "CQCCapture"
AUDIO_DIR = ROOT / "Tools" / "RiverfrontAudio"
DEFAULT_OUT_VIDEO = ROOT / "Saved" / "Videos" / "CloseCombatHighlight.mp4"
FFMPEG = ROOT / "Intermediate" / "RiverfrontMedia" / "imageio_ffmpeg" / "binaries" / "ffmpeg-win-x86_64-v9.0.2.exe"

FPS = 20.0
SR = 48_000
SYNC_RE = re.compile(
    r"RIVERFRONT_AUDIO_SYNC\s+frame=(\d+)\s+t=([0-9.]+)\s+cue=([A-Za-z0-9_]+)\s+vol=([0-9.]+)\s+pitch=([0-9.]+)"
)


def pitch_resample(wav: np.ndarray, pitch: float) -> np.ndarray:
    if abs(pitch - 1.0) < 0.005 or len(wav) < 4:
        return wav
    n_out = max(1, int(round(len(wav) / pitch)))
    x_old = np.linspace(0.0, 1.0, len(wav), endpoint=False)
    x_new = np.linspace(0.0, 1.0, n_out, endpoint=False)
    return np.interp(x_new, x_old, wav).astype(np.float32)


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--cap-dir", type=Path, default=DEFAULT_CAP_DIR)
    parser.add_argument("--log", type=Path, default=None)
    parser.add_argument("--out", type=Path, default=DEFAULT_OUT_VIDEO)
    args = parser.parse_args()

    cap_dir = args.cap_dir
    out_video = args.out
    log_file = args.log
    if log_file is None:
        for cand in [cap_dir / "cqc_showcase.log", cap_dir / "cqc_capture.log", cap_dir / "rescue_proof.log"]:
            if cand.is_file():
                log_file = cand
                break

    frames = sorted(cap_dir.glob("cqc-*.png"))
    if not frames:
        raise FileNotFoundError(f"No cqc-*.png frames found in {cap_dir}")
    total_frames = len(frames)
    duration_sec = total_frames / FPS
    print(f"Found {total_frames} frames ({duration_sec:.2f}s at {FPS:.0f} fps) from {cap_dir}", flush=True)

    mix = np.zeros(int(np.ceil((duration_sec + 1.5) * SR)), dtype=np.float32)
    cache: dict[str, np.ndarray] = {}
    events = 0

    if log_file and log_file.is_file():
        print(f"Reading sync log: {log_file}", flush=True)
        text = log_file.read_text(encoding="utf-8", errors="ignore")
        for m in SYNC_RE.finditer(text):
            frame_idx = int(m.group(1))
            cue = m.group(3)
            vol = float(m.group(4))
            pitch = float(m.group(5))
            wav_path = AUDIO_DIR / f"{cue}.wav"
            if not wav_path.is_file():
                continue
            if cue not in cache:
                data, sr_in = sf.read(wav_path, dtype="float32")
                if data.ndim > 1:
                    data = data.mean(axis=1)
                if sr_in != SR:
                    n_out = int(round(len(data) * SR / sr_in))
                    data = np.interp(
                        np.linspace(0.0, 1.0, n_out, endpoint=False),
                        np.linspace(0.0, 1.0, len(data), endpoint=False),
                        data,
                    ).astype(np.float32)
                cache[cue] = data

            seg = pitch_resample(cache[cue], pitch)
            # Slightly boost vocals & bass drop relative to rapid small-arms fire for crisp cinema mix
            is_vocal = ("Melee" in cue) and ("Shot" not in cue)
            gain = vol * (0.95 if is_vocal else 0.58)
            start_sample = int(round((frame_idx / FPS) * SR))
            if start_sample >= len(mix):
                continue
            end_sample = min(len(mix), start_sample + len(seg))
            mix[start_sample:end_sample] += seg[: end_sample - start_sample] * gain
            events += 1

    print(f"Mixed {events} synchronized audio events from {len(cache)} unique cues", flush=True)
    # Trim mix to exact video duration with gentle 250ms fade-out
    mix = mix[: int(round(duration_sec * SR))].copy()
    fade = min(int(0.25 * SR), len(mix) // 4)
    if fade > 1:
        mix[-fade:] *= np.linspace(1.0, 0.0, fade, dtype=np.float32)

    # Soft cinema limiter so gunshots + screaming voices stay punchy without clipping
    peak = float(np.max(np.abs(mix))) if len(mix) else 0.0
    if peak > 0.01:
        mix = np.tanh(mix * (1.35 / max(peak, 0.85))) * 0.92

    mix_wav = cap_dir / "cqc_mix.wav"
    sf.write(mix_wav, mix.astype(np.float32), SR, subtype="PCM_16")

    out_video.parent.mkdir(parents=True, exist_ok=True)
    cmd = [
        str(FFMPEG),
        "-y",
        "-framerate", str(FPS),
        "-i", str(cap_dir / "cqc-%04d.png"),
        "-i", str(mix_wav),
        "-c:v", "libx264",
        "-pix_fmt", "yuv420p",
        "-crf", "18",
        "-preset", "fast",
        "-c:a", "aac",
        "-b:a", "192k",
        "-shortest",
        "-movflags", "+faststart",
        str(out_video),
    ]
    subprocess.run(cmd, check=True)
    print(f"Encoded highlight video: {out_video} ({out_video.stat().st_size / 1e6:.2f} MB)", flush=True)


if __name__ == "__main__":
    main()
