"""Generate 12 radio-processed single-sentence audition clips (6 Forward Observer + 6 Mortar FDC)
using Qwen3-TTS VoiceDesign + authentic tactical handset radio DSP for user voice selection.

Run with:
  Intermediate/RiverfrontMortarSound/env/Scripts/python.exe Tools/create_riverfront_mortar_voice_auditions.py

Outputs 48 kHz 16-bit mono PCM WAVs to:
  ReferenceArchive/Riverfront/MortarRadio/voice-auditions/
"""

from __future__ import annotations

import argparse
import json
import wave
from pathlib import Path

import numpy as np
import torch
from qwen_tts import Qwen3TTSModel
from scipy.signal import iirpeak, lfilter, resample_poly

ROOT = Path(__file__).resolve().parents[1]
OUT_DIR = ROOT / "ReferenceArchive/Riverfront/MortarRadio/voice-auditions"
MODEL_ID = "Qwen/Qwen3-TTS-12Hz-1.7B-VoiceDesign"
TARGET_RATE = 48_000

OBSERVER_LINE = "Steel Rain, this is Viper 6, adjust fire, grid one-eight-four, five-two-nine, over."
FDC_LINE = "Viper 6, this is Steel Rain. Two guns, H E, one round in adjustment, target Alpha Bravo one-zero-zero-one, over."

# Handset DSP profiles: (low_hz, high_hz, presence_hz, drive, noise_floor)
HANDSETS = {
    "observer": (380, 3150, 1780, 1.55, 0.011),
    "fdc":      (300, 3450, 1500, 1.28, 0.006),
}

OBSERVER_CONFIGS = [
    {
        "id": "O1_Gravelly_Veteran_JTAC",
        "label": "O1 — Gravelly Veteran JTAC (34yo low weathered baritone, calm outdoor grit)",
        "seed": 8101,
        "instruct": (
            "34-year-old American male US Army JTAC forward observer with a deep, slightly gravelly, "
            "weathered baritone voice speaking calmly and concisely into a handheld military radio outdoors. "
            "Battle-hardened composure, clipped tactical cadence, crisp digits. "
            "Dry close speech only: no music, no echo, no sound effects."
        ),
    },
    {
        "id": "O2_Crisp_Tactical_FO",
        "label": "O2 — Crisp Tactical FO (27yo sharp mid-baritone, brisk professional brevity)",
        "seed": 8102,
        "instruct": (
            "27-year-old American male US Army forward observer with a clean, firm, focused mid-baritone voice "
            "speaking briskly into a field radio handset under mild combat tension. "
            "Razor-sharp enunciation, disciplined military radio rhythm, confident and direct. "
            "Dry close speech only: no music, no echo, no sound effects."
        ),
    },
    {
        "id": "O3_Young_Field_Scout",
        "label": "O3 — Young Field Scout (23yo lighter tenor-baritone, subtle outdoor breath/urgency)",
        "seed": 8103,
        "instruct": (
            "23-year-old American male US Army recon scout observer with a lighter, sharp mid-high tenor-baritone voice, "
            "slightly out of breath outdoors while calling fire into a handheld tactical radio. "
            "Urgent, alert, fast disciplined phrasing, natural young soldier delivery. "
            "Dry close speech only: no music, no echo, no sound effects."
        ),
    },
    {
        "id": "O4_Deep_Senior_NCO",
        "label": "O4 — Deep Senior NCO (38yo resonant heavy baritone, unhurried authority)",
        "seed": 8104,
        "instruct": (
            "38-year-old American male US Army senior NCO fire support sergeant with a deep, chesty, resonant baritone voice. "
            "Slow, unhurried, rock-steady authority calling coordinates over a tactical radio net, zero panic. "
            "Dry close speech only: no music, no echo, no sound effects."
        ),
    },
    {
        "id": "O5_Southern_JTAC",
        "label": "O5 — Southern Grit JTAC (31yo subtle American Southern drawl, cool combat flat)",
        "seed": 8105,
        "instruct": (
            "31-year-old American male US military JTAC from the American South with a subtle, authentic Southern drawl "
            "and a dry, raspy mid-low baritone voice. Cool, flat, unbothered combat professionalism speaking into a field radio. "
            "Dry close speech only: no music, no echo, no sound effects."
        ),
    },
    {
        "id": "O6_Taut_Marine_FO",
        "label": "O6 — Taut Marine FO (29yo edgy clipped mid-low voice, high combat intensity)",
        "seed": 8106,
        "instruct": (
            "29-year-old American male US Marine forward observer with a tight, edgy, slightly hoarse mid-low voice. "
            "High combat focus, hard clipped consonants, forceful quiet intensity talking closely into a tactical mic. "
            "Dry close speech only: no music, no echo, no sound effects."
        ),
    },
]

FDC_CONFIGS = [
    {
        "id": "F1_Seasoned_FDC_Chief",
        "label": "F1 — Seasoned FDC Chief (36yo low steady baritone, calm mortar pit chief)",
        "seed": 8201,
        "instruct": (
            "36-year-old American male US Army mortar FDC chief with a low, calm, steady baritone voice. "
            "Unhurried, matter-of-fact command-post composure, clear deliberate readback over military radio. "
            "Dry close speech only: no music, no echo, no sound effects."
        ),
    },
    {
        "id": "F2_Sharp_FDC_Specialist",
        "label": "F2 — Sharp FDC Specialist (24yo crisp bright mid-pitch, fast accurate readback)",
        "seed": 8202,
        "instruct": (
            "24-year-old American male US Army fire direction specialist with a crisp, clear, mid-high voice. "
            "Fast, accurate, businesslike radio readback from a plotting board, clean articulation and flat falling endings. "
            "Dry close speech only: no music, no echo, no sound effects."
        ),
    },
    {
        "id": "F3_Raspy_GunLine_Sgt",
        "label": "F3 — Raspy Gun-Line Sergeant (33yo rough outdoor gravel, firm projection)",
        "seed": 8203,
        "instruct": (
            "33-year-old American male US Army mortar section sergeant with a rough, slightly raspy mid-low voice "
            "speaking firmly from beside a mortar pit into a radio handset. Gritty, practical, confident NCO delivery. "
            "Dry close speech only: no music, no echo, no sound effects."
        ),
    },
    {
        "id": "F4_Female_FDC_Operator",
        "label": "F4 — Female FDC Controller (28yo crisp American female, cool technical clarity)",
        "seed": 8204,
        "instruct": (
            "28-year-old American female US Army fire direction center radio operator with a steady, cool, crisp alto voice. "
            "Calm technical precision, dry military radio professionalism, razor-clear pronunciation of numbers and callsigns. "
            "Dry close speech only: no music, no echo, no sound effects."
        ),
    },
    {
        "id": "F5_Midwest_Steady_FDC",
        "label": "F5 — Midwest Steady FDC (30yo neutral grounded baritone, calm technical cadence)",
        "seed": 8205,
        "instruct": (
            "30-year-old American male US Army mortar FDC operator with a grounded, neutral American Midwest mid-baritone voice. "
            "Even, composed, technical radio readback with crisp spacing between elements and no theatrics. "
            "Dry close speech only: no music, no echo, no sound effects."
        ),
    },
    {
        "id": "F6_Deep_Command_FDC",
        "label": "F6 — Deep Command FDC (41yo deep authoritative chest baritone, measured poise)",
        "seed": 8206,
        "instruct": (
            "41-year-old American male senior artillery and mortar FDC controller with a deep, warm, authoritative chest baritone. "
            "Measured, reassuring military command poise, clear low-end weight and crisp radio cadence. "
            "Dry close speech only: no music, no echo, no sound effects."
        ),
    },
]


def bandpass(signal: np.ndarray, rate: int, low: float, high: float) -> np.ndarray:
    taps = np.arange(-96, 97)
    def lowpass(edge: float) -> np.ndarray:
        kernel = np.sinc(2.0 * edge * taps / rate) * np.hamming(len(taps))
        return kernel / kernel.sum()
    return np.convolve(signal, lowpass(high) - lowpass(low), mode="same")


def radioise(dry_f32: np.ndarray, rate: int, role: str, seed: int) -> np.ndarray:
    rng = np.random.default_rng(seed)
    low, high, presence, drive, floor = HANDSETS[role]
    dry = np.asarray(dry_f32, dtype=np.float64)
    if dry.ndim > 1:
        dry = dry.mean(axis=-1)
    peak = float(np.max(np.abs(dry)))
    if not np.isfinite(dry).all() or peak < 1e-3:
        raise ValueError(f"Silent/invalid audio for role={role}")
    dry = dry / peak * 0.90
    active = np.flatnonzero(np.abs(dry) > 0.008)
    if active.size:
        dry = dry[max(0, int(active[0]) - round(0.045 * rate)):min(len(dry), int(active[-1]) + round(0.070 * rate))]

    voice = bandpass(dry, rate, low, high * rng.uniform(0.97, 1.03))
    voice += 0.55 * bandpass(voice, rate, presence - 400, presence + 400)

    # Dynamic close-mic handset compressor
    step = max(1, round(rate * 0.010))
    starts = np.arange(0, len(voice), step)
    rms = np.sqrt(np.add.reduceat(voice ** 2, starts) / np.minimum(step, len(voice) - starts))
    gain = 1.0
    gains = []
    for level in rms:
        target = float(np.clip(0.11 / max(float(level), 0.015), 0.58, 2.5))
        gain += (0.55 if target < gain else 0.065) * (target - gain)
        gains.append(gain)
    axis = np.arange(len(voice))
    voice *= np.interp(axis, starts + step * 0.5, gains)
    voice = 0.78 * np.tanh(drive * 2.25 * voice)
    voice = bandpass(voice, rate, low * 0.85, high)

    lead = round(rate * rng.uniform(0.045, 0.075))
    tail = round(rate * rng.uniform(0.075, 0.130))
    packet = np.pad(voice, (lead, tail))
    t = np.arange(len(packet)) / float(rate)
    end = (len(packet) - 1) / float(rate)
    release = (lead + len(voice)) / float(rate)

    # Tactical radio open-channel hiss + PTT key click + squelch tail
    activity = np.interp(t, (lead + starts + step * 0.5) / float(rate), rms, left=0.0, right=0.0)
    hiss = bandpass(rng.standard_normal(len(t)), rate, 1100, high + 850)
    noise_gain = floor / (1.0 + 15.0 * activity)
    noise_gain += 0.085 * np.exp(-t / 0.012)
    noise_gain += np.where(t >= release, 0.105 * np.exp(-np.maximum(0.0, t - release) / 0.026), 0.0)
    packet += hiss * noise_gain
    packet += 0.11 * np.cos(2.0 * np.pi * 635.0 * t) * np.exp(-t / 0.004)
    packet *= np.clip(np.minimum(t / 0.0015, (end - t) / 0.009), 0.0, 1.0)

    # 8 kHz military voice codec pass + handset speaker cone resonance -> resampled cleanly to TARGET_RATE
    divisor = int(np.gcd(rate, 8000))
    narrow = resample_poly(packet, 8000 // divisor, rate // divisor)
    code = np.sign(narrow) * np.log1p(255.0 * np.abs(narrow)) / np.log(256.0)
    code = np.rint(np.clip(code, -1.0, 1.0) * 127.0) / 127.0
    signal = np.sign(code) * np.expm1(np.abs(code) * np.log(256.0)) / 255.0
    b, a = iirpeak(presence, 2.0, fs=8000)
    cone = 0.78 * signal + 0.45 * lfilter(b, a, signal)
    out = resample_poly(cone, TARGET_RATE // int(np.gcd(TARGET_RATE, 8000)), 8000 // int(np.gcd(TARGET_RATE, 8000)))
    out_peak = float(np.max(np.abs(out))) + 1e-9
    out = (out / out_peak) * 0.90
    return np.rint(np.clip(out, -0.97, 0.97) * 32767.0).astype("<i2")


def write_wav_48k_mono(path: Path, pcm16: np.ndarray) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    with wave.open(str(path), "wb") as wf:
        wf.setparams((1, 2, TARGET_RATE, 0, "NONE", "not compressed"))
        wf.writeframes(pcm16.tobytes())


def analyze_speech_pauses(dry_f32: np.ndarray, rate: int) -> list[tuple[float, float, float]]:
    """Return (seg_start_s, seg_end_s, gap_after_ms) for voiced segments in dry speech."""
    dry = np.asarray(dry_f32, dtype=np.float64)
    if dry.ndim > 1:
        dry = dry.mean(axis=-1)
    peak = float(np.max(np.abs(dry))) + 1e-9
    dry = dry / peak
    win = max(1, round(rate * 0.015))
    rms = np.sqrt(np.convolve(dry ** 2, np.ones(win) / win, mode="same"))
    voiced = rms > 0.032
    # Merge tiny dips (< 45 ms) inside single words/consonants
    min_gap = round(rate * 0.045)
    idx = np.flatnonzero(voiced)
    if idx.size == 0:
        return []
    breaks = np.flatnonzero(np.diff(idx) > min_gap)
    starts = np.r_[idx[0], idx[breaks + 1]]
    ends = np.r_[idx[breaks], idx[-1]]
    out: list[tuple[float, float, float]] = []
    for i, (s, e) in enumerate(zip(starts, ends)):
        if (e - s) < round(rate * 0.04):
            continue
        gap_ms = ((starts[i + 1] - e) * 1000.0 / rate) if i + 1 < len(starts) else 0.0
        out.append((s / rate, e / rate, gap_ms))
    return out


TEMPO_PACING_INSTRUCT = (
    "Natural, steady military radio cadence: brisk and matter-of-fact on callsigns and phrases, "
    "then slow down slightly and evenly on numbers so every single digit in grid coordinates, azimuths, "
    "and target numbers has a crisp slight pause after it (like reading comma-separated digits to a plotter). "
    "Leave one clean beat pause right before keying out 'over' or 'out'."
)

TEMPO_TEST_LINE = (
    "Steel Rain, this is Viper 6, adjust fire. "
    "Grid, one, eight, four... five, two, nine. "
    "Direction, one, six, five, zero. Over."
)


def run_tempo_test(model: Qwen3TTSModel, persona_id: str) -> None:
    cfg = next((c for c in OBSERVER_CONFIGS + FDC_CONFIGS if c["id"] == persona_id), None)
    if cfg is None:
        raise ValueError(f"Unknown persona_id={persona_id}")
    role = "observer" if cfg in OBSERVER_CONFIGS else "fdc"
    instruct = (
        cfg["instruct"]
        .replace("clipped tactical cadence, crisp digits.", TEMPO_PACING_INSTRUCT)
        .replace("speaking calmly and concisely", "speaking calmly and deliberately")
    )
    if TEMPO_PACING_INSTRUCT not in instruct:
        instruct = f"{cfg['instruct']} {TEMPO_PACING_INSTRUCT}"
    torch.manual_seed(cfg["seed"])
    np.random.seed(cfg["seed"])
    wavs, sr = model.generate_voice_design(
        text=TEMPO_TEST_LINE,
        language="English",
        instruct=instruct,
    )
    segs = analyze_speech_pauses(wavs[0], sr)
    pcm = radioise(wavs[0], sr, role, cfg["seed"])
    wav_path = OUT_DIR / f"{cfg['id']}_TempoTest.wav"
    write_wav_48k_mono(wav_path, pcm)
    dur = len(pcm) / float(TARGET_RATE)
    print(f"TEMPO_TEST_OK {wav_path.name} ({role}) dur={dur:.2f}s segments={len(segs)}", flush=True)
    for idx, (s, e, g) in enumerate(segs, 1):
        print(f"  seg {idx:02d}: {s:5.2f}s - {e:5.2f}s  (dur={(e - s)*1000:4.0f}ms, gap_after={g:4.0f}ms)", flush=True)


def main() -> None:
    parser = argparse.ArgumentParser(description="Generate mortar radio voice auditions or single tempo test.")
    parser.add_argument("--tempo-test", type=str, default="", help="Generate a single paced tempo test for persona ID (e.g. O1_Gravelly_Veteran_JTAC).")
    args = parser.parse_args()

    OUT_DIR.mkdir(parents=True, exist_ok=True)
    device = "cuda:0" if torch.cuda.is_available() else "cpu"
    dtype = torch.bfloat16 if device.startswith("cuda") else torch.float32
    print(f"Loading {MODEL_ID} on {device}...", flush=True)
    model = Qwen3TTSModel.from_pretrained(MODEL_ID, device_map=device, dtype=dtype)

    if args.tempo_test:
        run_tempo_test(model, args.tempo_test)
        return

    manifest = {"model": MODEL_ID, "handsets": HANDSETS, "observer": [], "fdc": []}
    jobs = (
        [("observer", OBSERVER_LINE, cfg) for cfg in OBSERVER_CONFIGS]
        + [("fdc", FDC_LINE, cfg) for cfg in FDC_CONFIGS]
    )
    for role, text, cfg in jobs:
        torch.manual_seed(cfg["seed"])
        np.random.seed(cfg["seed"])
        wavs, sr = model.generate_voice_design(
            text=text,
            language="English",
            instruct=cfg["instruct"],
        )
        pcm = radioise(wavs[0], sr, role, cfg["seed"])
        wav_path = OUT_DIR / f"{cfg['id']}.wav"
        write_wav_48k_mono(wav_path, pcm)
        dur = len(pcm) / float(TARGET_RATE)
        manifest[role].append({**cfg, "line": text, "wav": str(wav_path), "duration_s": round(dur, 2)})
        print(f"AUDITION_OK {wav_path.name} ({role}) dur={dur:.2f}s", flush=True)

    (OUT_DIR / "audition_configs.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    print(f"AUDITION_ALL_DONE dir={OUT_DIR}", flush=True)


if __name__ == "__main__":
    main()
