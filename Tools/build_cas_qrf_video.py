"""Mix frame-synchronized game audio (Viper-1 UHF radio, AH-64 rotor bed, Hellfire/Hydra/30mm/Mk19/small-arms)
from RIVERFRONT_AUDIO_SYNC & RIVERFRONT_APACHE_ROTOR logs and encode CASQRFShowcase.mp4 with AAC audio.

Run with:
  Intermediate/RiverfrontMortarSound/env/Scripts/python.exe Tools/build_cas_qrf_video.py
"""

from __future__ import annotations

import argparse
import re
import subprocess
from pathlib import Path

import numpy as np
import soundfile as sf

ROOT = Path(__file__).resolve().parents[1]
DEFAULT_CAP_DIR = ROOT / "Saved" / "CASQRFProof"
AUDIO_DIR = ROOT / "Tools" / "RiverfrontAudio"
APACHE_RADIO_DIR = AUDIO_DIR / "ApacheRadio"
DEFAULT_OUT_VIDEO = ROOT / "Saved" / "Videos" / "CASQRFShowcase.mp4"
FFMPEG = ROOT / "Intermediate" / "RiverfrontMedia" / "imageio_ffmpeg" / "binaries" / "ffmpeg-win-x86_64-v9.0.2.exe"

SR = 48_000
SYNC_RE = re.compile(
    r"RIVERFRONT_AUDIO_SYNC\s+frame=(\d+)\s+t=([0-9.]+)\s+cue=([A-Za-z0-9_]+)\s+vol=([0-9.]+)\s+pitch=([0-9.]+)"
)
ROTOR_RE = re.compile(
    r"RIVERFRONT_APACHE_ROTOR\s+t=([0-9.]+)\s+dist=([0-9.]+)\s+alt=([0-9.]+)"
)


def pitch_resample(wav: np.ndarray, pitch: float) -> np.ndarray:
    if abs(pitch - 1.0) < 0.005 or len(wav) < 4:
        return wav
    n_out = max(1, int(round(len(wav) / pitch)))
    x_old = np.linspace(0.0, 1.0, len(wav), endpoint=False)
    x_new = np.linspace(0.0, 1.0, n_out, endpoint=False)
    return np.interp(x_new, x_old, wav).astype(np.float32)


def load_mono_48k(path: Path) -> np.ndarray:
    data, sr_in = sf.read(path, dtype="float32")
    if data.ndim > 1:
        data = data.mean(axis=1)
    if sr_in != SR:
        n_out = int(round(len(data) * SR / sr_in))
        data = np.interp(
            np.linspace(0.0, 1.0, n_out, endpoint=False),
            np.linspace(0.0, 1.0, len(data), endpoint=False),
            data,
        ).astype(np.float32)
    return data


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

    mix = np.zeros(n_total + SR * 2, dtype=np.float32)
    cache: dict[str, np.ndarray] = {}
    events = 0
    radio_events = 0

    text = log_file.read_text(encoding="utf-8", errors="ignore") if log_file.is_file() else ""

    # 1) Distance-modulated AH-64 Apache rotor blade-slap bed while VIPER 1 is airborne
    rotor_path = AUDIO_DIR / "SW_ApacheRotorLoop.wav"
    rotor_pts: list[tuple[float, float]] = []
    for m in ROTOR_RE.finditer(text):
        t = float(m.group(1))
        dist = float(m.group(2))
        # Natural spatial falloff: loud & deep overhead (~0.24), receding gently (~0.06) during wide 220m+ turnaround
        gain = float(np.clip(0.24 / (1.0 + (dist / 42.0) ** 1.35), 0.04, 0.24))
        rotor_pts.append((t, gain))

    if rotor_path.is_file() and rotor_pts:
        rotor_loop = load_mono_48k(rotor_path)
        if len(rotor_loop) > 0:
            env = np.zeros(n_total, dtype=np.float32)
            t_start = rotor_pts[0][0]
            t_end = rotor_pts[-1][0]
            ts = np.array([p[0] for p in rotor_pts], dtype=np.float64)
            gs = np.array([p[1] for p in rotor_pts], dtype=np.float32)
            sample_t = np.arange(n_total, dtype=np.float64) / SR
            mask = (sample_t >= t_start) & (sample_t <= t_end + 0.35)
            env[mask] = np.interp(sample_t[mask], ts, gs).astype(np.float32)
            # Smooth 0.4s fade-in/out on rotor bed edges
            s0 = max(0, int(t_start * SR))
            s1 = min(n_total, int((t_end + 0.35) * SR))
            edge = min(int(0.4 * SR), max(1, (s1 - s0) // 4))
            if s1 > s0 + 2 * edge:
                env[s0 : s0 + edge] *= np.linspace(0.0, 1.0, edge, dtype=np.float32)
                env[s1 - edge : s1] *= np.linspace(1.0, 0.0, edge, dtype=np.float32)
            reps = int(np.ceil(n_total / len(rotor_loop)))
            tiled = np.tile(rotor_loop, reps)[:n_total]
            mix[:n_total] += tiled * env
            print(f"Mixed AH-64 rotor bed across {t_start:.1f}s..{t_end:.1f}s ({len(rotor_pts)} distance samples)", flush=True)

    # 2) Frame-accurate synchronized weapon, explosion, and UHF Viper-1 cockpit radio cues
    for m in SYNC_RE.finditer(text):
        t_sec = (int(m.group(1)) / fps) if args.use_frame_time else float(m.group(2))
        cue = m.group(3)
        vol = float(m.group(4))
        pitch = float(m.group(5))
        wav_path = resolve_cue_wav(cue)
        if wav_path is None:
            continue
        if cue not in cache:
            cache[cue] = load_mono_48k(wav_path)

        seg = pitch_resample(cache[cue], pitch)
        is_radio = cue.startswith("SW_AR_")
        is_heavy = ("AT4" in cue) or ("Apache30mm" in cue) or ("Cookoff" in cue)
        is_flare = "FlarePop" in cue
        is_mk19 = ("MK19" in cue) or ("GrenadeImpact" in cue)
        if is_radio:
            gain = vol * 1.15  # Crisp UHF headset clarity above battlefield explosions
            radio_events += 1
        elif is_heavy:
            gain = vol * 0.72
        elif is_flare:
            gain = vol * 0.68  # Distinct crisp M130 countermeasure flare squib pop & hiss!
        elif is_mk19:
            gain = vol * 0.38  # Keep distant Mk 19 battery supportive, never drowning out Apache!
        else:
            gain = vol * 0.34

        start_sample = int(round(t_sec * SR))
        if start_sample < 0 or start_sample >= len(mix):
            continue
        end_sample = min(len(mix), start_sample + len(seg))
        mix[start_sample:end_sample] += seg[: end_sample - start_sample] * gain
        events += 1

    print(
        f"Mixed {events} synchronized audio events ({radio_events} Viper-1 UHF radio calls) from {len(cache)} unique cues",
        flush=True,
    )

    mix = mix[:n_total].copy()
    fade = min(int(0.35 * SR), len(mix) // 4)
    if fade > 1:
        mix[-fade:] *= np.linspace(1.0, 0.0, fade, dtype=np.float32)

    peak = float(np.max(np.abs(mix))) if len(mix) else 0.0
    if peak > 0.01:
        mix = np.tanh(mix * (1.35 / max(peak, 0.90))) * 0.92

    mix_wav = cap_dir / f"{args.prefix}_mix.wav"
    sf.write(mix_wav, mix.astype(np.float32), SR, subtype="PCM_16")

    out_video.parent.mkdir(parents=True, exist_ok=True)
    cmd = [
        str(FFMPEG),
        "-y",
        "-framerate", str(fps),
        "-i", str(cap_dir / f"{args.prefix}-%04d.png"),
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
    print(f"Encoded video WITH audio: {out_video} ({out_video.stat().st_size / 1e6:.2f} MB)", flush=True)


if __name__ == "__main__":
    main()
