"""Mix frame-synchronized game audio (Viper-1 UHF radio, AH-64 rotor bed, Hellfire/Hydra/30mm/Mk19/small-arms)
from RIVERFRONT_AUDIO_SYNC & RIVERFRONT_APACHE_ROTOR logs and encode CASQRFShowcase.mp4 with AAC audio.

Run with:
  Intermediate/RiverfrontMortarSound/env/Scripts/python.exe Tools/build_cas_qrf_video.py
"""

from __future__ import annotations

import argparse
import re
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

DEFAULT_CAP_DIR = ROOT / "Saved" / "CASQRFProof"
AUDIO_DIR = ROOT / "Tools" / "RiverfrontAudio"
APACHE_RADIO_DIR = AUDIO_DIR / "ApacheRadio"
DEFAULT_OUT_VIDEO = ROOT / "Saved" / "Videos" / "CASQRFShowcase.mp4"

SR = 48_000
ROTOR_RE = re.compile(r"RIVERFRONT_APACHE_ROTOR\s+t=([0-9.]+)\s+dist=([0-9.]+)\s+alt=([0-9.]+)")


def resolve_cue_wav(cue: str) -> Path | None:
    for d in (APACHE_RADIO_DIR, AUDIO_DIR):
        p = d / f"{cue}.wav"
        if p.is_file():
            return p
    return None


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--cap-dir", type=Path, default=DEFAULT_CAP_DIR)
    parser.add_argument("--log", type=Path, default=None)
    parser.add_argument("--out", type=Path, default=DEFAULT_OUT_VIDEO)
    parser.add_argument("--fps", type=float, default=10.0)
    parser.add_argument("--prefix", type=str, default="casqrf")
    parser.add_argument("--use-frame-time", action="store_true", help="Place cues at frame/fps instead of raw log t")
    parser.add_argument("--qa-sheet", type=Path, default=None, help="Optional output path for a 4x2 QA contact sheet")
    args = parser.parse_args()

    cap_dir = args.cap_dir
    out_video = args.out
    fps = args.fps
    log_file = args.log or (cap_dir / "cas_qrf_proof.log")

    frames = sorted(cap_dir.glob(f"{args.prefix}-*.png"))
    if not frames:
        raise FileNotFoundError(f"No {args.prefix}-*.png frames found in {cap_dir}")
    total_frames = len(frames)
    duration_sec = total_frames / fps
    n_total = int(round(duration_sec * SR))
    print(f"Found {total_frames} frames ({duration_sec:.2f}s at {fps:.1f} fps) from {cap_dir}", flush=True)

    mix = np.zeros(n_total, dtype=np.float32)
    cache: dict[str, np.ndarray] = {}
    events = 0
    radio_events = 0
    rotor_mixed = False

    text = log_file.read_text(encoding="utf-8", errors="ignore") if log_file.is_file() else ""

    # 1) Distance-modulated AH-64 Apache rotor blade-slap bed while VIPER 1 is airborne
    rotor_path = AUDIO_DIR / "SW_ApacheRotorLoop.wav"
    rotor_pts = [
        (float(m.group(1)), float(np.clip(0.24 / (1.0 + (float(m.group(2)) / 42.0) ** 1.35), 0.04, 0.24)))
        for m in ROTOR_RE.finditer(text)
    ]

    if rotor_path.is_file() and rotor_pts:
        rotor_loop = load_mono(rotor_path, SR)
        if len(rotor_loop) > 0:
            env = np.zeros(n_total, dtype=np.float32)
            t_start = rotor_pts[0][0]
            t_end = rotor_pts[-1][0]
            ts = np.array([p[0] for p in rotor_pts], dtype=np.float64)
            gs = np.array([p[1] for p in rotor_pts], dtype=np.float32)
            sample_t = np.arange(n_total, dtype=np.float64) / SR
            mask = (sample_t >= t_start) & (sample_t <= t_end + 0.35)
            env[mask] = np.interp(sample_t[mask], ts, gs).astype(np.float32)
            s0 = max(0, int(t_start * SR))
            s1 = min(n_total, int((t_end + 0.35) * SR))
            edge = min(int(0.4 * SR), max(1, (s1 - s0) // 4))
            if s1 > s0 + 2 * edge:
                env[s0 : s0 + edge] *= np.linspace(0.0, 1.0, edge, dtype=np.float32)
                env[s1 - edge : s1] *= np.linspace(1.0, 0.0, edge, dtype=np.float32)
            tiled = np.tile(rotor_loop, int(np.ceil(n_total / len(rotor_loop))))[:n_total]
            mix += tiled * env
            rotor_mixed = True
            print(f"Mixed AH-64 rotor bed across {t_start:.1f}s..{t_end:.1f}s ({len(rotor_pts)} distance samples)", flush=True)

    # 2) Frame-accurate synchronized weapon, explosion, and UHF Viper-1 cockpit radio cues
    for m in AUDIO_SYNC_RE.finditer(text):
        t_sec = (int(m.group(1)) / fps) if args.use_frame_time else float(m.group(2))
        cue = m.group(3)
        vol = float(m.group(4))
        pitch = float(m.group(5))
        wav_path = resolve_cue_wav(cue)
        if wav_path is None:
            continue
        if cue not in cache:
            cache[cue] = load_mono(wav_path, SR)

        seg = pitch_resample(cache[cue], pitch)
        is_radio = cue.startswith("SW_AR_")
        if is_radio:
            gain = vol * 1.15
            radio_events += 1
        elif ("AT4" in cue) or ("Apache30mm" in cue) or ("Cookoff" in cue):
            gain = vol * 0.72
        elif "FlarePop" in cue:
            gain = vol * 0.68
        elif ("MK19" in cue) or ("GrenadeImpact" in cue):
            gain = vol * 0.38
        else:
            gain = vol * 0.34

        if put_audio(mix, seg, int(round(t_sec * SR)), gain):
            events += 1

    print(
        f"Mixed {events} synchronized audio events ({radio_events} Viper-1 UHF radio calls) from {len(cache)} unique cues",
        flush=True,
    )

    final_mix = finalize_audio_mix(
        mix,
        n_total,
        SR,
        fade_sec=0.35,
        drive=1.35,
        peak_floor=0.90,
        ceiling=0.92,
        require_non_silent=(events > 0 or rotor_mixed),
    )

    mix_wav = cap_dir / f"{args.prefix}_mix.wav"
    sf.write(mix_wav, final_mix, SR, subtype="PCM_16")
    encode_image_sequence_mp4(cap_dir / f"{args.prefix}-%04d.png", mix_wav, out_video, fps)
    print(f"Encoded video WITH audio: {out_video} ({out_video.stat().st_size / 1e6:.2f} MB)", flush=True)

    if args.qa_sheet is not None:
        stats = make_contact_sheet(sample_evenly(frames, 8), args.qa_sheet)
        print(f"QA sheet: {args.qa_sheet} {stats}", flush=True)


if __name__ == "__main__":
    main()
