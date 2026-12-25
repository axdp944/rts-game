"""Mix frame-synchronized game audio from RIVERFRONT_AUDIO_SYNC logs and encode CloseCombatHighlight.mp4.

Run with:
  Intermediate/RiverfrontMortarSound/env/Scripts/python.exe Tools/build_cqc_highlight_video.py
"""

from __future__ import annotations

import argparse
import sys
from pathlib import Path

import numpy as np
import soundfile as sf

sys.path.insert(0, str(Path(__file__).resolve().parent))
from riverfront_media import (
    AUDIO_SYNC_RE,
    ROOT,
    encode_image_sequence_mp4,
    finalize_audio_mix,
    load_mono,
    make_contact_sheet,
    pitch_resample,
    put_audio,
    sample_evenly,
)

DEFAULT_CAP_DIR = ROOT / "Saved" / "CQCCapture"
AUDIO_DIR = ROOT / "Tools" / "RiverfrontAudio"
DEFAULT_OUT_VIDEO = ROOT / "Saved" / "Videos" / "CloseCombatHighlight.mp4"

FPS = 20.0
SR = 48_000


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--cap-dir", type=Path, default=DEFAULT_CAP_DIR)
    parser.add_argument("--log", type=Path, default=None)
    parser.add_argument("--out", type=Path, default=DEFAULT_OUT_VIDEO)
    parser.add_argument("--qa-sheet", type=Path, default=None, help="Optional output path for a 4x2 QA contact sheet")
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
    n_samples = int(round(duration_sec * SR))
    print(f"Found {total_frames} frames ({duration_sec:.2f}s at {FPS:.0f} fps) from {cap_dir}", flush=True)

    mix = np.zeros(n_samples, dtype=np.float32)
    cache: dict[str, np.ndarray] = {}
    events = 0

    if log_file and log_file.is_file():
        print(f"Reading sync log: {log_file}", flush=True)
        text = log_file.read_text(encoding="utf-8", errors="ignore")
        for m in AUDIO_SYNC_RE.finditer(text):
            frame_idx = int(m.group(1))
            cue = m.group(3)
            vol = float(m.group(4))
            pitch = float(m.group(5))
            wav_path = AUDIO_DIR / f"{cue}.wav"
            if not wav_path.is_file():
                continue
            if cue not in cache:
                cache[cue] = load_mono(wav_path, SR)

            seg = pitch_resample(cache[cue], pitch)
            is_vocal = ("Melee" in cue) and ("Shot" not in cue)
            gain = vol * (0.95 if is_vocal else 0.58)
            start_sample = int(round((frame_idx / FPS) * SR))
            if put_audio(mix, seg, start_sample, gain):
                events += 1

    print(f"Mixed {events} synchronized audio events from {len(cache)} unique cues", flush=True)
    final_mix = finalize_audio_mix(
        mix, n_samples, SR, fade_sec=0.25, drive=1.35, peak_floor=0.85, ceiling=0.92, require_non_silent=(events > 0)
    )

    mix_wav = cap_dir / "cqc_mix.wav"
    sf.write(mix_wav, final_mix, SR, subtype="PCM_16")
    encode_image_sequence_mp4(cap_dir / "cqc-%04d.png", mix_wav, out_video, FPS)
    print(f"Encoded highlight video: {out_video} ({out_video.stat().st_size / 1e6:.2f} MB)", flush=True)

    if args.qa_sheet is not None:
        stats = make_contact_sheet(sample_evenly(frames, 8), args.qa_sheet)
        print(f"QA sheet: {args.qa_sheet} {stats}", flush=True)


if __name__ == "__main__":
    main()
