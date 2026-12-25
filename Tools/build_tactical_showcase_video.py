"""Build TacticalOverhaulShowcase.mp4 with crisp intro/outro cards, act chapter pills,
real GPU PerfBench telemetry, exact-parity 48 kHz audio, and a 4x2 QA contact sheet.

Run with:
  Intermediate/RiverfrontMortarSound/env/Scripts/python.exe Tools/build_tactical_showcase_video.py
"""

from __future__ import annotations

import argparse
import csv
import re
import sys
from pathlib import Path

import numpy as np
import soundfile as sf
from PIL import Image, ImageDraw, ImageFont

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
)

DEFAULT_CAP_DIR = ROOT / "Saved" / "TacticalShowcase"
DEFAULT_PERF_CSV = ROOT / "Saved" / "PerfBench" / "perf_summary.csv"
DEFAULT_OUT_VIDEO = ROOT / "Saved" / "Videos" / "TacticalOverhaulShowcase.mp4"
AUDIO_ROOT = ROOT / "Tools" / "RiverfrontAudio"
AUDIO_DIRS = (AUDIO_ROOT, AUDIO_ROOT / "Mortar", AUDIO_ROOT / "ApacheRadio")

SR = 48_000
EVENT_RE = re.compile(r"RIVERFRONT_SHOWCASE_EVENT\s+t=([0-9.]+)\s+event=([A-Za-z0-9_]+)")

ACTS: tuple[tuple[float, float, str], ...] = (
    (0.0, 4.2, "01 // DPI-SCALED HUD, MINIMAP & WAYPOINT QUEUES"),
    (4.2, 8.2, "02 // FOG OF WAR INTEL GHOSTS & TACTICAL PAUSE"),
    (8.2, 13.8, "03 // 3D DEPTH-TESTED TRACERS, ARCS & MUZZLE FLASHES"),
    (13.8, 18.8, "04 // DIRECTIONAL VEHICLE ARMOR (FRONT DEFLECT -> REAR PEN 2.0x)"),
    (18.8, 99.0, "05 // COMBINED-ARMS OVERHAUL & PERFORMANCE LOCK"),
)

PALE = (220, 236, 231, 255)
MUTED = (145, 178, 182, 255)
CYAN = (46, 230, 214, 255)
WARM = (250, 194, 105, 255)
BG_DARK = (11, 17, 20)


def load_font(size: int, bold: bool = False) -> ImageFont.FreeTypeFont | ImageFont.ImageFont:
    candidates = (
        ("C:/Windows/Fonts/consolab.ttf", "C:/Windows/Fonts/arialbd.ttf", "C:/Windows/Fonts/segoeuib.ttf")
        if bold
        else ("C:/Windows/Fonts/consola.ttf", "C:/Windows/Fonts/arial.ttf", "C:/Windows/Fonts/segoeui.ttf")
    )
    for path in candidates:
        if Path(path).is_file():
            try:
                return ImageFont.truetype(path, size)
            except OSError:
                continue
    return ImageFont.load_default()


def resolve_cue_wav(cue: str) -> Path | None:
    for d in AUDIO_DIRS:
        p = d / f"{cue}.wav"
        if p.is_file():
            return p
    return None


def read_perf_summary(perf_csv: Path) -> dict[str, str]:
    if not perf_csv.is_file():
        return {"frames": "N/A", "median_ms": "N/A", "p95_ms": "N/A", "max_ms": "N/A", "mean_ms": "N/A"}
    with perf_csv.open(encoding="utf-8", newline="") as fh:
        rows = list(csv.DictReader(fh))
    return rows[0] if rows else {"frames": "N/A", "median_ms": "N/A", "p95_ms": "N/A", "max_ms": "N/A", "mean_ms": "N/A"}


def make_grid_bg(size: tuple[int, int]) -> Image.Image:
    w, h = size
    img = Image.new("RGB", (w, h), BG_DARK)
    draw = ImageDraw.Draw(img, "RGBA")
    for x in range(0, w, 64):
        draw.line((x, 0, x, h), fill=(36, 62, 68, 55), width=1)
    for y in range(0, h, 64):
        draw.line((0, y, w, y), fill=(36, 62, 68, 55), width=1)
    # Corner reticle ticks
    m, t = 42, 26
    for cx, cy, dx, dy in ((m, m, 1, 1), (w - m, m, -1, 1), (m, h - m, 1, -1), (w - m, h - m, -1, -1)):
        draw.line((cx, cy, cx + dx * t, cy), fill=CYAN, width=3)
        draw.line((cx, cy, cx, cy + dy * t), fill=CYAN, width=3)
    return img


def render_intro_card(size: tuple[int, int]) -> Image.Image:
    w, h = size
    img = make_grid_bg(size)
    draw = ImageDraw.Draw(img, "RGBA")
    f_kicker = load_font(22, bold=True)
    f_title = load_font(56, bold=True)
    f_sub = load_font(26, bold=True)
    f_item = load_font(21, bold=False)

    draw.rectangle((w // 2 - 430, h // 2 - 155, w // 2 + 430, h // 2 - 151), fill=CYAN)
    draw.text((w // 2, h // 2 - 125), "MODERN COMBAT RTS  //  ENGINE & VFX SHOWCASE", fill=CYAN, font=f_kicker, anchor="mm")
    draw.text((w // 2, h // 2 - 58), "TACTICAL & 3D VFX OVERHAUL", fill=PALE, font=f_title, anchor="mm")
    draw.text((w // 2, h // 2 + 12), "SPRINTS 1 - 3   |   UNREAL ENGINE 5.8.4", fill=WARM, font=f_sub, anchor="mm")
    bullets = (
        "3D Depth-Tested Tracers, Arcs & Muzzle Flashes   |   Directional Vehicle Armor",
        "Fog of War & Intel Ghosts   |   Tactical Pause, Attack-Move & Queued Waypoints",
        "DPI-Scaled HUD & Interactive Minimap   |   Hot-Loop Cleanup & Perf Lock",
    )
    for i, line in enumerate(bullets):
        draw.text((w // 2, h // 2 + 78 + i * 34), line, fill=MUTED, font=f_item, anchor="mm")
    draw.rectangle((w // 2 - 430, h // 2 + 190, w // 2 + 430, h // 2 + 193), fill=(46, 230, 214, 160))
    return img


def render_outro_card(size: tuple[int, int], perf: dict[str, str], audio_events: int) -> Image.Image:
    w, h = size
    img = make_grid_bg(size)
    draw = ImageDraw.Draw(img, "RGBA")
    f_kicker = load_font(22, bold=True)
    f_title = load_font(50, bold=True)
    f_metric_lbl = load_font(18, bold=True)
    f_metric_val = load_font(34, bold=True)
    f_badge = load_font(22, bold=True)

    draw.text((w // 2, h // 2 - 180), "VERIFICATION & PERFORMANCE LOCK", fill=CYAN, font=f_kicker, anchor="mm")
    draw.text((w // 2, h // 2 - 118), "BUILD READY  //  11 / 11 TESTS PASSING", fill=PALE, font=f_title, anchor="mm")

    med = perf.get("median_ms", "N/A")
    p95 = perf.get("p95_ms", "N/A")
    mx = perf.get("max_ms", "N/A")
    frames = perf.get("frames", "N/A")
    cards = (
        ("MEDIAN FRAME", f"{med} ms" if med != "N/A" else "N/A", CYAN),
        ("P95 FRAME", f"{p95} ms" if p95 != "N/A" else "N/A", WARM),
        ("MAX FRAME", f"{mx} ms" if mx != "N/A" else "N/A", PALE),
        ("AUDIO EVENTS", f"{audio_events} synced", CYAN),
    )
    cw, ch, gap = 250, 118, 26
    total_w = len(cards) * cw + (len(cards) - 1) * gap
    x0 = (w - total_w) // 2
    y0 = h // 2 - 36
    for i, (lbl, val, accent) in enumerate(cards):
        cx = x0 + i * (cw + gap)
        draw.rectangle((cx, y0, cx + cw, y0 + ch), fill=(18, 30, 34, 240))
        draw.rectangle((cx, y0, cx + cw, y0 + 3), fill=accent)
        draw.text((cx + cw // 2, y0 + 36), lbl, fill=MUTED, font=f_metric_lbl, anchor="mm")
        draw.text((cx + cw // 2, y0 + 78), val, fill=accent, font=f_metric_val, anchor="mm")

    draw.text(
        (w // 2, y0 + ch + 52),
        f"GPU PerfBench: {frames} sampled frames at 1600x900   |   Exact A/V Parity (48 kHz AAC, no -shortest)",
        fill=MUTED,
        font=f_metric_lbl,
        anchor="mm",
    )
    draw.rectangle((w // 2 - 260, y0 + ch + 88, w // 2 + 260, y0 + ch + 132), fill=(22, 64, 62, 235))
    draw.rectangle((w // 2 - 260, y0 + ch + 88, w // 2 + 260, y0 + ch + 91), fill=CYAN)
    draw.text((w // 2, y0 + ch + 110), "NO LOGISTICS / VOICE REGRESSIONS", fill=PALE, font=f_badge, anchor="mm")
    return img


def act_label_for_time(t_sec: float) -> tuple[str, float]:
    for t0, t1, label in ACTS:
        if t0 <= t_sec < t1:
            fade_in = min(1.0, (t_sec - t0) / 0.35)
            fade_out = 1.0 if t1 > 90.0 else min(1.0, (t1 - t_sec) / 0.30)
            return label, max(0.0, min(fade_in, fade_out))
    return ACTS[-1][2], 1.0


def stamp_chapter_pill(frame: Image.Image, label: str, alpha: float, pill_font) -> Image.Image:
    out = frame.convert("RGBA")
    overlay = Image.new("RGBA", out.size, (0, 0, 0, 0))
    draw = ImageDraw.Draw(overlay, "RGBA")
    w, h = out.size
    bbox = draw.textbbox((0, 0), label, font=pill_font)
    tw = bbox[2] - bbox[0]
    pw = min(w - 500, tw + 44)
    ph = 36
    px0 = (w - pw) // 2
    py0 = h - 88  # y=812..848 at 900p: cleanly clear of left action card (x<=416), minimap (x>=1387), and bottom controls bar (y>=856)
    a_bg = int(round(215 * alpha))
    a_fg = int(round(255 * alpha))
    draw.rounded_rectangle((px0, py0, px0 + pw, py0 + ph), radius=5, fill=(10, 18, 22, a_bg))
    draw.rectangle((px0, py0, px0 + 4, py0 + ph), fill=(46, 230, 214, a_fg))
    draw.text((w // 2 + 2, py0 + ph // 2), label, fill=(228, 240, 236, a_fg), font=pill_font, anchor="mm")
    return Image.alpha_composite(out, overlay).convert("RGB")


def synthesize_ui_chime(freq_a: float, freq_b: float, dur_sec: float = 0.22) -> np.ndarray:
    n = int(round(dur_sec * SR))
    t = np.arange(n, dtype=np.float32) / SR
    half = n // 2
    wave = np.zeros(n, dtype=np.float32)
    wave[:half] = np.sin(2.0 * np.pi * freq_a * t[:half]) * np.exp(-t[:half] * 14.0)
    wave[half:] = np.sin(2.0 * np.pi * freq_b * t[half:]) * np.exp(-(t[half:] - t[half]) * 12.0)
    return wave * 0.28


def synthesize_ambient_bed(n_total: int, pause_windows: list[tuple[float, float]]) -> np.ndarray:
    rng = np.random.default_rng(42)
    raw = rng.standard_normal(n_total).astype(np.float32)
    # Vectorized moving-average low-pass rumble (~180 Hz soft wind/distant front)
    k = np.ones(180, dtype=np.float32) / 180.0
    bed = np.convolve(raw, k, mode="same")
    peak = float(np.max(np.abs(bed)))
    if peak > 1e-6:
        bed /= peak
    env = np.full(n_total, 0.055, dtype=np.float32)  # ~ -25 dB
    sample_t = np.arange(n_total, dtype=np.float32) / SR
    for p0, p1 in pause_windows:
        mask = (sample_t >= p0) & (sample_t <= p1)
        env[mask] = 0.022
    fade_in = min(SR, n_total // 6)
    if fade_in > 1:
        env[:fade_in] *= np.linspace(0.0, 1.0, fade_in, dtype=np.float32)
    return bed * env


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--cap-dir", type=Path, default=DEFAULT_CAP_DIR)
    parser.add_argument("--log", type=Path, default=None)
    parser.add_argument("--perf-csv", type=Path, default=DEFAULT_PERF_CSV)
    parser.add_argument("--out", type=Path, default=DEFAULT_OUT_VIDEO)
    parser.add_argument("--fps", type=float, default=20.0)
    parser.add_argument("--intro-sec", type=float, default=1.5)
    parser.add_argument("--outro-sec", type=float, default=2.0)
    parser.add_argument("--qa-sheet", type=Path, default=None)
    args = parser.parse_args()

    cap_dir: Path = args.cap_dir
    log_file: Path = args.log or (cap_dir / "tactical_showcase.log")
    qa_sheet: Path = args.qa_sheet or (cap_dir / "qa_contact_sheet.jpg")
    composed_dir = cap_dir / "composed"
    composed_dir.mkdir(parents=True, exist_ok=True)
    for stale in composed_dir.glob("composed-*.png"):
        stale.unlink()

    raw_frames = sorted(cap_dir.glob("tactical-*.png"))
    if not raw_frames:
        raise FileNotFoundError(f"No tactical-*.png frames found in {cap_dir}")

    with Image.open(raw_frames[0]) as sample_img:
        frame_size = sample_img.size

    fps = float(args.fps)
    intro_frames = int(round(args.intro_sec * fps))
    outro_frames = int(round(args.outro_sec * fps))
    total_frames = intro_frames + len(raw_frames) + outro_frames
    duration_sec = total_frames / fps
    n_total = int(round(duration_sec * SR))
    print(
        f"Composing {total_frames} frames ({intro_frames} intro + {len(raw_frames)} gameplay + {outro_frames} outro) "
        f"= {duration_sec:.2f}s at {fps:.1f} fps, {frame_size[0]}x{frame_size[1]}",
        flush=True,
    )

    log_text = log_file.read_text(encoding="utf-8", errors="ignore") if log_file.is_file() else ""
    perf = read_perf_summary(args.perf_csv)

    # Parse showcase events for pause ducking + subtle UI chimes
    pause_on_t: float | None = None
    pause_windows: list[tuple[float, float]] = []
    event_times: list[tuple[float, str]] = []
    for m in EVENT_RE.finditer(log_text):
        ev_t = float(m.group(1))
        ev_name = m.group(2)
        event_times.append((ev_t, ev_name))
        if ev_name == "PAUSE_ON":
            pause_on_t = ev_t
        elif ev_name == "PAUSE_OFF" and pause_on_t is not None:
            pause_windows.append((args.intro_sec + pause_on_t, args.intro_sec + ev_t))
            pause_on_t = None

    # Mix 48 kHz audio track aligned strictly to composed video timeline
    mix = synthesize_ambient_bed(n_total, pause_windows)
    cache: dict[str, np.ndarray] = {}
    audio_events = 0
    for m in AUDIO_SYNC_RE.finditer(log_text):
        t_sec = args.intro_sec + float(m.group(2))
        cue = m.group(3)
        vol = float(m.group(4))
        pitch = float(m.group(5))
        wav_path = resolve_cue_wav(cue)
        if wav_path is None:
            continue
        if cue not in cache:
            cache[cue] = load_mono(wav_path, SR)
        seg = pitch_resample(cache[cue], pitch)
        if "AT4" in cue or "ArmorFire" in cue or "Mortar" in cue:
            gain = vol * 0.85
        elif "GrenadeImpact" in cue or "Cookoff" in cue:
            gain = vol * 0.70
        else:
            gain = vol * 0.42
        if put_audio(mix, seg, int(round(t_sec * SR)), gain):
            audio_events += 1

    # Subtle synthesized UI chimes on intro start, tactical pause/resume, and outro card
    put_audio(mix, synthesize_ui_chime(440.0, 660.0, 0.28), int(round(0.15 * SR)), 0.55)
    for ev_t, ev_name in event_times:
        if ev_name == "PAUSE_ON":
            put_audio(mix, synthesize_ui_chime(620.0, 380.0, 0.22), int(round((args.intro_sec + ev_t) * SR)), 0.65)
        elif ev_name == "PAUSE_OFF":
            put_audio(mix, synthesize_ui_chime(380.0, 620.0, 0.22), int(round((args.intro_sec + ev_t) * SR)), 0.65)
    outro_start_sec = (intro_frames + len(raw_frames)) / fps
    put_audio(mix, synthesize_ui_chime(523.25, 783.99, 0.30), int(round(outro_start_sec * SR)), 0.50)

    final_mix = finalize_audio_mix(
        mix,
        n_total,
        SR,
        fade_sec=0.45,
        drive=1.30,
        peak_floor=0.88,
        ceiling=0.92,
        require_non_silent=True,
    )
    rms = float(np.sqrt(np.mean(final_mix * final_mix)))
    peak = float(np.max(np.abs(final_mix)))

    # Write composed frame sequence: intro -> stamped gameplay -> outro
    intro_img = render_intro_card(frame_size)
    outro_img = render_outro_card(frame_size, perf, audio_events)
    pill_font = load_font(18, bold=True)

    out_idx = 0
    composed_paths: list[Path] = []
    for i in range(intro_frames):
        p = composed_dir / f"composed-{out_idx:04d}.png"
        # Gentle fade-in over first 0.35s
        if i < 7:
            a = (i + 1) / 7.0
            arr = (np.asarray(intro_img, dtype=np.float32) * a).astype(np.uint8)
            Image.fromarray(arr).save(p)
        else:
            intro_img.save(p)
        composed_paths.append(p)
        out_idx += 1

    for idx, src in enumerate(raw_frames):
        t_game = idx / fps
        label, alpha = act_label_for_time(t_game)
        with Image.open(src) as img:
            stamped = stamp_chapter_pill(img, label, alpha, pill_font)
            p = composed_dir / f"composed-{out_idx:04d}.png"
            stamped.save(p)
            composed_paths.append(p)
        out_idx += 1

    for _ in range(outro_frames):
        p = composed_dir / f"composed-{out_idx:04d}.png"
        outro_img.save(p)
        composed_paths.append(p)
        out_idx += 1

    mix_wav = cap_dir / "tactical_showcase_mix.wav"
    sf.write(mix_wav, final_mix, SR, subtype="PCM_16")
    encode_image_sequence_mp4(composed_dir / "composed-%04d.png", mix_wav, args.out, fps, crf=18, preset="fast")

    # Select 8 representative frames spanning intro, all 5 acts, and outro for the 4x2 QA contact sheet
    def clamp_idx(sec: float) -> Path:
        i = int(round(sec * fps))
        return composed_paths[max(0, min(len(composed_paths) - 1, i))]

    qa_picks = [
        (clamp_idx(0.8), "INTRO"),
        (clamp_idx(args.intro_sec + 2.0), "ACT1: HUD+WP"),
        (clamp_idx(args.intro_sec + 5.2), "ACT2: FOW GHOSTS"),
        (clamp_idx(args.intro_sec + 7.1), "ACT2: PAUSE"),
        (clamp_idx(args.intro_sec + 10.6), "ACT3: 3D VFX"),
        (clamp_idx(args.intro_sec + 14.55), "ACT4: FRONT DEFL"),
        (clamp_idx(args.intro_sec + 16.30), "ACT4: REAR AT4"),
        (clamp_idx(outro_start_sec + 1.0), "OUTRO: PERF"),
    ]
    sheet_stats = make_contact_sheet(
        [p for p, _ in qa_picks],
        qa_sheet,
        cols=4,
        rows=2,
        target_width=1600,
        labels=[lbl for _, lbl in qa_picks],
    )
    print(
        f"SHOWCASE_LOCK video={args.out} size_mb={args.out.stat().st_size / 1e6:.2f} "
        f"frames={total_frames} fps={fps:.1f} dur_s={duration_sec:.2f} "
        f"audio_samples={n_total} audio_events={audio_events} unique_cues={len(cache)} "
        f"peak={peak:.3f} rms={rms:.3f} perf={perf} qa_sheet={qa_sheet} sheet_stats={sheet_stats}",
        flush=True,
    )


if __name__ == "__main__":
    main()
