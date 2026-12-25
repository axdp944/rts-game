"""Shared Windows A/V mixing, exact-parity MP4 encoding, and contact-sheet QA utilities."""

from __future__ import annotations

import argparse
import re
import shutil
import subprocess
from collections.abc import Sequence
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[1]

_FFMPEG_CANDIDATES = (
    ROOT / "Intermediate" / "RiverfrontMedia" / "imageio_ffmpeg" / "binaries" / "ffmpeg-win-x86_64-v9.0.2.exe",
    ROOT / "Intermediate" / "ApacheArtPython" / "Lib" / "site-packages" / "imageio_ffmpeg" / "binaries" / "ffmpeg-win-x86_64-v9.0.2.exe",
)

AUDIO_SYNC_RE = re.compile(
    r"RIVERFRONT_AUDIO_SYNC\s+frame=(\d+)\s+t=([0-9.]+)\s+cue=([A-Za-z0-9_]+)\s+vol=([0-9.]+)\s+pitch=([0-9.]+)"
)


def find_ffmpeg() -> Path:
    """Resolve the bundled project FFmpeg binary or one on PATH; fail loudly if absent."""
    for cand in _FFMPEG_CANDIDATES:
        if cand.is_file():
            return cand
    found = shutil.which("ffmpeg")
    if found:
        return Path(found)
    raise FileNotFoundError(
        "FFmpeg not found. Checked: " + ", ".join(str(p) for p in _FFMPEG_CANDIDATES) + " and PATH."
    )


def pitch_resample(wav: np.ndarray, pitch: float) -> np.ndarray:
    """Linearly resample a 1D waveform by pitch ratio."""
    if abs(pitch - 1.0) < 0.005 or len(wav) < 4:
        return wav
    n_out = max(1, int(round(len(wav) / pitch)))
    x_old = np.linspace(0.0, 1.0, len(wav), endpoint=False)
    x_new = np.linspace(0.0, 1.0, n_out, endpoint=False)
    return np.interp(x_new, x_old, wav).astype(np.float32)


def load_mono(path: Path, sr: int) -> np.ndarray:
    """Load an audio file as float32 mono resampled to sr Hz."""
    import soundfile as sf

    data, sr_in = sf.read(path, dtype="float32")
    if data.ndim > 1:
        data = data.mean(axis=1)
    if sr_in != sr:
        n_out = max(1, int(round(len(data) * sr / sr_in)))
        data = np.interp(
            np.linspace(0.0, 1.0, n_out, endpoint=False),
            np.linspace(0.0, 1.0, len(data), endpoint=False),
            data,
        ).astype(np.float32)
    return data


def put_audio(mix: np.ndarray, seg: np.ndarray, start_sample: int, gain: float) -> bool:
    """Add seg into mix clamped strictly within [0, len(mix))."""
    if start_sample >= len(mix) or len(seg) == 0:
        return False
    dst_start = max(0, start_sample)
    src_start = dst_start - start_sample
    count = min(len(mix) - dst_start, len(seg) - src_start)
    if count <= 0:
        return False
    mix[dst_start : dst_start + count] += seg[src_start : src_start + count] * gain
    return True


def finalize_audio_mix(
    mix: np.ndarray,
    n_samples: int,
    sr: int,
    *,
    fade_sec: float = 0.25,
    drive: float = 1.35,
    peak_floor: float = 0.85,
    ceiling: float = 0.92,
    require_non_silent: bool = True,
) -> np.ndarray:
    """Fit mix to exact n_samples, apply fade/soft limiter, and assert finite non-clipping audio."""
    if n_samples <= 0:
        raise ValueError(f"n_samples must be positive, got {n_samples}")
    if mix.ndim != 1:
        raise ValueError(f"Expected 1D mono mix, got shape {mix.shape}")

    if len(mix) >= n_samples:
        out = mix[:n_samples].astype(np.float32, copy=True)
    else:
        out = np.zeros(n_samples, dtype=np.float32)
        out[: len(mix)] = mix.astype(np.float32)

    fade = min(int(fade_sec * sr), n_samples // 4)
    if fade > 1:
        out[-fade:] *= np.linspace(1.0, 0.0, fade, dtype=np.float32)

    assert np.isfinite(out).all(), "Audio mix contains NaN or Inf before limiting"
    peak = float(np.max(np.abs(out)))
    if peak > 0.01:
        out = np.tanh(out * (drive / max(peak, peak_floor))) * ceiling

    assert out.shape == (n_samples,), f"Audio length mismatch: {out.shape} != ({n_samples},)"
    assert np.isfinite(out).all(), "Audio mix contains NaN or Inf after limiting"
    final_peak = float(np.max(np.abs(out)))
    assert final_peak <= 1.0, f"Audio mix clips above 1.0: peak={final_peak:.4f}"
    if require_non_silent:
        assert final_peak > 1e-3, f"Audio mix is unexpectedly silent: peak={final_peak:.6f}"
    return out


def encode_image_sequence_mp4(
    frames_pattern: Path,
    wav_path: Path,
    out_video: Path,
    fps: float,
    *,
    crf: int = 18,
    preset: str = "fast",
    ffmpeg: Path | None = None,
) -> None:
    """Encode an image sequence and exact-length WAV into H.264/AAC MP4 without -shortest."""
    ff = ffmpeg if ffmpeg is not None else find_ffmpeg()
    out_video.parent.mkdir(parents=True, exist_ok=True)
    cmd = [
        str(ff),
        "-y",
        "-framerate", str(fps),
        "-i", str(frames_pattern),
        "-i", str(wav_path),
        "-c:v", "libx264",
        "-pix_fmt", "yuv420p",
        "-crf", str(crf),
        "-preset", preset,
        "-c:a", "aac",
        "-b:a", "192k",
        "-movflags", "+faststart",
        str(out_video),
    ]
    subprocess.run(cmd, check=True)


def sample_evenly(paths: Sequence[Path], count: int) -> list[Path]:
    """Select up to count evenly spaced entries including first and last."""
    if count <= 0 or not paths:
        return []
    if len(paths) <= count:
        return list(paths)
    indices = np.linspace(0, len(paths) - 1, count)
    return [paths[int(round(i))] for i in indices]


def _load_rgb_with_luma(path: Path) -> tuple:
    from PIL import Image

    if not path.is_file():
        raise FileNotFoundError(f"Missing image: {path}")
    img = Image.open(path).convert("RGB")
    arr = np.asarray(img, dtype=np.uint8)
    max_luma = float(arr.max())
    mean_luma = float(arr.mean())
    if max_luma <= 1.0:
        raise ValueError(f"Frame is black/blank (max_luma={max_luma:.1f}): {path}")
    return img, mean_luma, max_luma


def make_contact_sheet(
    image_paths: Sequence[Path],
    out_path: Path,
    *,
    cols: int = 4,
    rows: int = 2,
    target_width: int = 1440,
    labels: Sequence[str] | None = None,
) -> dict:
    """Validate non-black images and tile them into one contact-sheet image."""
    from PIL import Image, ImageDraw

    selected = list(image_paths[: cols * rows])
    if not selected:
        raise ValueError("No images provided for contact sheet")
    if labels is not None and len(labels) < len(selected):
        raise ValueError("labels length is shorter than image_paths")

    loaded = [_load_rgb_with_luma(p) for p in selected]
    cell_w = max(64, target_width // cols)
    src_w, src_h = loaded[0][0].size
    cell_h = max(48, int(round(cell_w * (src_h / max(1, src_w)))))

    sheet = Image.new("RGB", (cols * cell_w, rows * cell_h), (16, 18, 22))
    draw = ImageDraw.Draw(sheet)
    for idx, (img, _mean, _max) in enumerate(loaded):
        r, c = divmod(idx, cols)
        resized = img.resize((cell_w, cell_h), Image.Resampling.LANCZOS)
        x, y = c * cell_w, r * cell_h
        sheet.paste(resized, (x, y))
        tag = labels[idx] if labels is not None else selected[idx].name
        draw.rectangle((x + 4, y + 4, x + min(cell_w - 4, 12 + 7 * len(tag)), y + 22), fill=(0, 0, 0))
        draw.text((x + 8, y + 7), tag, fill=(240, 240, 240))

    out_path.parent.mkdir(parents=True, exist_ok=True)
    sheet.save(out_path, quality=92)
    return {
        "count": len(loaded),
        "size": list(sheet.size),
        "min_luma": round(min(m for _, m, _ in loaded), 2),
        "max_luma": round(max(mx for _, _, mx in loaded), 2),
    }


def make_ab_sheet(
    before_paths: Sequence[Path],
    after_paths: Sequence[Path],
    out_path: Path,
    *,
    target_width: int = 1440,
    labels: Sequence[str] | None = None,
) -> dict:
    """Pair matched before/after renders side-by-side into one vertical comparison sheet."""
    from PIL import Image, ImageDraw

    if not before_paths or len(before_paths) != len(after_paths):
        raise ValueError(f"before/after counts must match and be non-empty ({len(before_paths)} vs {len(after_paths)})")
    if labels is not None and len(labels) != len(before_paths):
        raise ValueError("labels length must match before/after pairs")

    pairs = [(_load_rgb_with_luma(b), _load_rgb_with_luma(a)) for b, a in zip(before_paths, after_paths)]
    cell_w = max(64, target_width // 2)
    src_w, src_h = pairs[0][0][0].size
    cell_h = max(48, int(round(cell_w * (src_h / max(1, src_w)))))

    sheet = Image.new("RGB", (2 * cell_w, len(pairs) * cell_h), (16, 18, 22))
    draw = ImageDraw.Draw(sheet)
    for row, ((b_img, _, _), (a_img, _, _)) in enumerate(pairs):
        y = row * cell_h
        name = labels[row] if labels is not None else before_paths[row].stem
        for col, (img, prefix) in enumerate(((b_img, "BEFORE"), (a_img, "AFTER"))):
            x = col * cell_w
            sheet.paste(img.resize((cell_w, cell_h), Image.Resampling.LANCZOS), (x, y))
            tag = f"{prefix}: {name}"
            draw.rectangle((x + 4, y + 4, x + min(cell_w - 4, 12 + 7 * len(tag)), y + 22), fill=(0, 0, 0))
            draw.text((x + 8, y + 7), tag, fill=(240, 240, 240))

    out_path.parent.mkdir(parents=True, exist_ok=True)
    sheet.save(out_path, quality=92)
    lumas = [m for pair in pairs for _, m, _ in pair]
    maxes = [mx for pair in pairs for _, _, mx in pair]
    return {
        "pairs": len(pairs),
        "size": list(sheet.size),
        "min_luma": round(min(lumas), 2),
        "max_luma": round(max(maxes), 2),
    }


def _main() -> None:
    parser = argparse.ArgumentParser(description="Riverfront contact-sheet and A/B comparison helper")
    sub = parser.add_subparsers(dest="cmd", required=True)

    cs = sub.add_parser("contact-sheet", help="Tile images into one contact sheet")
    cs.add_argument("--out", type=Path, required=True)
    cs.add_argument("--cols", type=int, default=4)
    cs.add_argument("--rows", type=int, default=2)
    cs.add_argument("--width", type=int, default=1440)
    cs.add_argument("images", type=Path, nargs="+")

    ab = sub.add_parser("ab-sheet", help="Pair matched before/after images into one sheet")
    ab.add_argument("--before", type=Path, nargs="+", required=True)
    ab.add_argument("--after", type=Path, nargs="+", required=True)
    ab.add_argument("--out", type=Path, required=True)
    ab.add_argument("--width", type=int, default=1440)

    args = parser.parse_args()
    if args.cmd == "contact-sheet":
        stats = make_contact_sheet(args.images, args.out, cols=args.cols, rows=args.rows, target_width=args.width)
    else:
        stats = make_ab_sheet(args.before, args.after, args.out, target_width=args.width)
    print(stats, flush=True)


if __name__ == "__main__":
    _main()
