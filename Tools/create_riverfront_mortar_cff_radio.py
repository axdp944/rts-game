"""Generate 10 complete 6-element Call-for-Fire (CFF) mortar radio dialogues (Viper 6 <-> Steel Rain)
using the 4 locked Qwen3-TTS VoiceDesign personas in Tools/RiverfrontAudio/voice_profiles.json
and authentic military handset radio DSP. Also writes Source/ModernCombatRTS/RiverfrontMortarRadioLines.inl.

Run with:
  Intermediate/RiverfrontMortarSound/env/Scripts/python.exe Tools/create_riverfront_mortar_cff_radio.py

Outputs 48 kHz 16-bit mono PCM WAVs to:
  Intermediate/RiverfrontMortarSound/cff_wavs/
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import wave
from dataclasses import dataclass
from pathlib import Path

import numpy as np
import torch
from qwen_tts import Qwen3TTSModel
from scipy.signal import iirpeak, lfilter, resample_poly

ROOT = Path(__file__).resolve().parents[1]
PROFILES_PATH = ROOT / "Tools/RiverfrontAudio/voice_profiles.json"
OUT_WAV_DIR = ROOT / "Intermediate/RiverfrontMortarSound/cff_wavs"
INL_PATH = ROOT / "Source/ModernCombatRTS/RiverfrontMortarRadioLines.inl"
TARGET_RATE = 48_000

DIGIT_WORDS = {
    "0": "zero", "1": "one", "2": "two", "3": "three", "4": "four",
    "5": "five", "6": "six", "7": "seven", "8": "eight", "9": "nine",
}
PHONETIC = {
    "A": "Alpha", "B": "Bravo", "C": "Charlie", "D": "Delta",
    "E": "Echo", "F": "Foxtrot", "G": "Golf", "H": "Hotel",
}


def spell_digits(digits: str) -> str:
    """Comma-separate every spoken digit for measured military radio tempo."""
    return ", ".join(DIGIT_WORDS[ch] for ch in digits)


def spell_grid(easting: str, northing: str) -> str:
    return f"Grid, {spell_digits(easting)}... {spell_digits(northing)}"


def spell_target(prefix: str, digits: str) -> str:
    letters = " ".join(PHONETIC[ch] for ch in prefix)
    return f"{letters}, {spell_digits(digits)}"


@dataclass(frozen=True, slots=True)
class MissionSpec:
    index: int
    obs_voice: str
    fdc_voice: str
    easting: str
    northing: str
    desc: str
    direction: str
    target_prefix: str
    target_num: str
    adjust_caption: str
    adjust_spoken: str
    eom_caption: str
    eom_spoken: str


# 10 realistic 6-element grid Call-for-Fire missions across the 4 approved locked voices
MISSIONS: tuple[MissionSpec, ...] = (
    MissionSpec(
        1, "O1_Gravelly_Veteran_JTAC", "F6_Deep_Command_FDC",
        "184", "529",
        "Infantry squad in the open, digging in.", "1650",
        "AB", "1001",
        "Right 50, add 100, fire for effect",
        "Right, five, zero... add, one, zero, zero, fire for effect",
        "End of mission, target neutralized, estimate 6 casualties",
        "End of mission, target neutralized, estimate six casualties",
    ),
    MissionSpec(
        2, "O4_Deep_Senior_NCO", "F6_Deep_Command_FDC",
        "247", "613",
        "Enemy fighters behind stone wall, firing south.", "2140",
        "AB", "1002",
        "Left 50, drop 50, fire for effect",
        "Left, five, zero... drop, five, zero, fire for effect",
        "End of mission, enemy suppressed, remaining fighters withdrawing",
        "End of mission, enemy suppressed, remaining fighters withdrawing",
    ),
    MissionSpec(
        3, "O1_Gravelly_Veteran_JTAC", "O5_Southern_JTAC",
        "319", "482",
        "Armed pickup truck in tree line, heavy machine gun active.", "0820",
        "AB", "1003",
        "Drop 100, right 50, fire for effect",
        "Drop, one, zero, zero... right, five, zero, fire for effect",
        "End of mission, technical destroyed, secondary explosions observed",
        "End of mission, technical destroyed, secondary explosions observed",
    ),
    MissionSpec(
        4, "O4_Deep_Senior_NCO", "O5_Southern_JTAC",
        "162", "705",
        "Enemy RPG team in brush along the creek bed.", "3180",
        "AB", "1004",
        "Add 50, left 50, fire for effect",
        "Add, five, zero... left, five, zero, fire for effect",
        "End of mission, RPG team neutralized, estimate 4 casualties",
        "End of mission, R P G team neutralized, estimate four casualties",
    ),
    MissionSpec(
        5, "O1_Gravelly_Veteran_JTAC", "F6_Deep_Command_FDC",
        "408", "391",
        "Insurgent fire team occupying mud compound courtyard.", "1290",
        "AB", "1005",
        "Right 100, drop 50, fire for effect",
        "Right, one, zero, zero... drop, five, zero, fire for effect",
        "End of mission, compound suppressed, movement ceased",
        "End of mission, compound suppressed, movement ceased",
    ),
    MissionSpec(
        6, "O4_Deep_Senior_NCO", "F6_Deep_Command_FDC",
        "295", "548",
        "Enemy machine gun nest on high ground overlooking the road.", "2740",
        "AB", "1006",
        "Left 50, add 100, fire for effect",
        "Left, five, zero... add, one, zero, zero, fire for effect",
        "End of mission, machine gun silenced, estimate 3 casualties",
        "End of mission, machine gun silenced, estimate three casualties",
    ),
    MissionSpec(
        7, "O1_Gravelly_Veteran_JTAC", "O5_Southern_JTAC",
        "513", "624",
        "Dismounted platoon moving through the orchard.", "0450",
        "AB", "1007",
        "Add 100, right 50, fire for effect",
        "Add, one, zero, zero... right, five, zero, fire for effect",
        "End of mission, platoon dispersed, estimate 8 casualties",
        "End of mission, platoon dispersed, estimate eight casualties",
    ),
    MissionSpec(
        8, "O4_Deep_Senior_NCO", "O5_Southern_JTAC",
        "376", "289",
        "Enemy sniper team on rocky ridge, engaging friendly squad.", "1930",
        "AB", "1008",
        "Drop 50, left 50, fire for effect",
        "Drop, five, zero... left, five, zero, fire for effect",
        "End of mission, ridge cleared, no further sniper fire",
        "End of mission, ridge cleared, no further sniper fire",
    ),
    MissionSpec(
        9, "O1_Gravelly_Veteran_JTAC", "F6_Deep_Command_FDC",
        "228", "467",
        "Ambush element entrenched near the river crossing.", "3410",
        "AB", "1009",
        "Right 50, add 50, fire for effect",
        "Right, five, zero... add, five, zero, fire for effect",
        "End of mission, crossing clear, estimate 5 casualties",
        "End of mission, crossing clear, estimate five casualties",
    ),
    MissionSpec(
        10, "O4_Deep_Senior_NCO", "O5_Southern_JTAC",
        "461", "538",
        "Enemy mortar crew setting up behind the village.", "1120",
        "AB", "1010",
        "Left 100, add 50, fire for effect",
        "Left, one, zero, zero... add, five, zero, fire for effect",
        "End of mission, enemy mortar destroyed, target neutralized",
        "End of mission, enemy mortar destroyed, target neutralized",
    ),
)

OBS_VOICES = ("O1_Gravelly_Veteran_JTAC", "O4_Deep_Senior_NCO")
FDC_VOICES = ("F6_Deep_Command_FDC", "O5_Southern_JTAC")


@dataclass(frozen=True, slots=True)
class RadioCue:
    asset: str
    mission_idx: int  # 0..9 for mission-specific, -1 for shared Shot/Splash/Cancel
    voice_id: str
    role: str  # "observer" or "fdc"
    callsign: str  # "VIPER 6" or "STEEL RAIN"
    event: str  # C++ EMortarRadioEvent enumerator name
    caption: str
    spoken: str


def build_cues() -> list[RadioCue]:
    cues: list[RadioCue] = []
    for m in MISSIONS:
        tag = f"M{m.index:02d}"
        idx0 = m.index - 1
        grid_cap = f"Grid {m.easting} {m.northing}"
        grid_spk = spell_grid(m.easting, m.northing)
        dir_spk = spell_digits(m.direction)
        tgt_cap = f"{m.target_prefix}{m.target_num}"
        tgt_spk = spell_target(m.target_prefix, m.target_num)
        cues.extend([
            # 1. Identification & Warning Order
            RadioCue(
                f"SW_CFF_{tag}_01_Obs_ID", idx0, m.obs_voice, "observer", "VIPER 6", "ObsID",
                "Steel Rain, this is Viper 6, adjust fire, over.",
                "Steel Rain, this is Viper 6, adjust fire. Over.",
            ),
            RadioCue(
                f"SW_CFF_{tag}_02_Fdc_ID", idx0, m.fdc_voice, "fdc", "STEEL RAIN", "FdcID",
                "Viper 6, this is Steel Rain, adjust fire, out.",
                "Viper 6, this is Steel Rain, adjust fire. Out.",
            ),
            # 2. Target Location (Grid)
            RadioCue(
                f"SW_CFF_{tag}_03_Obs_Grid", idx0, m.obs_voice, "observer", "VIPER 6", "ObsGrid",
                f"{grid_cap}, over.",
                f"{grid_spk}. Over.",
            ),
            RadioCue(
                f"SW_CFF_{tag}_04_Fdc_Grid", idx0, m.fdc_voice, "fdc", "STEEL RAIN", "FdcGrid",
                f"{grid_cap}, out.",
                f"{grid_spk}. Out.",
            ),
            # 3. Target Description, Method of Engagement & Direction (mils)
            RadioCue(
                f"SW_CFF_{tag}_05_Obs_Desc", idx0, m.obs_voice, "observer", "VIPER 6", "ObsDesc",
                f"{m.desc} Direction {m.direction}, over.",
                f"{m.desc} Direction, {dir_spk}. Over.",
            ),
            RadioCue(
                f"SW_CFF_{tag}_06_Fdc_Desc", idx0, m.fdc_voice, "fdc", "STEEL RAIN", "FdcDesc",
                f"{m.desc} Direction {m.direction}, out.",
                f"{m.desc} Direction, {dir_spk}. Out.",
            ),
            # 4a. Message to Observer (MTO)
            RadioCue(
                f"SW_CFF_{tag}_07_Fdc_MTO", idx0, m.fdc_voice, "fdc", "STEEL RAIN", "FdcMTO",
                f"Viper 6, this is Steel Rain. Two guns, HE, 1 round in adjustment, target number {tgt_cap}, over.",
                f"Viper 6, this is Steel Rain. Two guns, H E, one round in adjustment, target number {tgt_spk}. Over.",
            ),
            RadioCue(
                f"SW_CFF_{tag}_08_Obs_MTO", idx0, m.obs_voice, "observer", "VIPER 6", "ObsMTO",
                f"Two guns, HE, 1 round, target {tgt_cap}, out.",
                f"Two guns, H E, one round, target {tgt_spk}. Out.",
            ),
            # 5a. Adjustment & Fire for Effect
            RadioCue(
                f"SW_CFF_{tag}_09_Obs_Adjust", idx0, m.obs_voice, "observer", "VIPER 6", "ObsAdjust",
                f"{m.adjust_caption}, over.",
                f"{m.adjust_spoken}. Over.",
            ),
            RadioCue(
                f"SW_CFF_{tag}_10_Fdc_Adjust", idx0, m.fdc_voice, "fdc", "STEEL RAIN", "FdcAdjust",
                f"{m.adjust_caption}, out.",
                f"{m.adjust_spoken}. Out.",
            ),
            # 6. End of Mission
            RadioCue(
                f"SW_CFF_{tag}_11_Obs_EOM", idx0, m.obs_voice, "observer", "VIPER 6", "ObsEOM",
                f"{m.eom_caption}, over.",
                f"{m.eom_spoken}. Over.",
            ),
            RadioCue(
                f"SW_CFF_{tag}_12_Fdc_EOM", idx0, m.fdc_voice, "fdc", "STEEL RAIN", "FdcEOM",
                f"{m.eom_caption}, out.",
                f"{m.eom_spoken}. Out.",
            ),
        ])

    # Shared persona-matched procedural cues (Shot / Splash / Cancel)
    for vid in FDC_VOICES:
        short = vid.split("_", 1)[0]
        cues.extend([
            RadioCue(f"SW_CFF_Shot_Fdc_{short}", -1, vid, "fdc", "STEEL RAIN", "FdcShot", "Shot, over.", "Shot. Over."),
            RadioCue(f"SW_CFF_Splash_Fdc_{short}", -1, vid, "fdc", "STEEL RAIN", "FdcSplash", "Splash, over.", "Splash. Over."),
            RadioCue(f"SW_CFF_Cancel_Fdc_{short}", -1, vid, "fdc", "STEEL RAIN", "Cancel",
                     "Check fire, check fire, end of mission, out.", "Check fire, check fire, end of mission. Out."),
        ])
    for vid in OBS_VOICES:
        short = vid.split("_", 1)[0]
        cues.extend([
            RadioCue(f"SW_CFF_Shot_Obs_{short}", -1, vid, "observer", "VIPER 6", "ObsShot", "Shot, out.", "Shot. Out."),
            RadioCue(f"SW_CFF_Splash_Obs_{short}", -1, vid, "observer", "VIPER 6", "ObsSplash", "Splash, out.", "Splash. Out."),
        ])
    return cues


def bandpass(signal: np.ndarray, rate: int, low: float, high: float) -> np.ndarray:
    taps = np.arange(-96, 97)
    def lowpass(edge: float) -> np.ndarray:
        kernel = np.sinc(2.0 * edge * taps / rate) * np.hamming(len(taps))
        return kernel / kernel.sum()
    return np.convolve(signal, lowpass(high) - lowpass(low), mode="same")


def radioise(dry_f32: np.ndarray, rate: int, handset: tuple[float, ...], seed: int) -> np.ndarray:
    rng = np.random.default_rng(seed)
    low, high, presence, drive, floor = handset
    dry = np.asarray(dry_f32, dtype=np.float64)
    if dry.ndim > 1:
        dry = dry.mean(axis=-1)
    peak = float(np.max(np.abs(dry)))
    if not np.isfinite(dry).all() or peak < 1e-3:
        raise ValueError(f"Silent/invalid TTS waveform (peak={peak})")
    dry = dry / peak * 0.90
    active = np.flatnonzero(np.abs(dry) > 0.008)
    if active.size:
        dry = dry[max(0, int(active[0]) - round(0.040 * rate)):min(len(dry), int(active[-1]) + round(0.065 * rate))]

    voice = bandpass(dry, rate, low, high * rng.uniform(0.97, 1.03))
    voice += 0.55 * bandpass(voice, rate, presence - 400.0, presence + 400.0)

    step = max(1, round(rate * 0.010))
    starts = np.arange(0, len(voice), step)
    rms = np.sqrt(np.add.reduceat(voice ** 2, starts) / np.minimum(step, len(voice) - starts))
    gain = 1.0
    gains = []
    for level in rms:
        target = float(np.clip(0.11 / max(float(level), 0.015), 0.58, 2.5))
        gain += (0.55 if target < gain else 0.065) * (target - gain)
        gains.append(gain)
    voice *= np.interp(np.arange(len(voice)), starts + step * 0.5, gains)
    voice = 0.78 * np.tanh(drive * 2.25 * voice)
    voice = bandpass(voice, rate, low * 0.85, high)

    lead = round(rate * rng.uniform(0.042, 0.068))
    tail = round(rate * rng.uniform(0.070, 0.115))
    packet = np.pad(voice, (lead, tail))
    t = np.arange(len(packet)) / float(rate)
    end = (len(packet) - 1) / float(rate)
    release = (lead + len(voice)) / float(rate)

    activity = np.interp(t, (lead + starts + step * 0.5) / float(rate), rms, left=0.0, right=0.0)
    hiss = bandpass(rng.standard_normal(len(t)), rate, 1100.0, high + 850.0)
    noise_gain = floor / (1.0 + 15.0 * activity)
    noise_gain += 0.085 * np.exp(-t / 0.012)
    noise_gain += np.where(t >= release, 0.105 * np.exp(-np.maximum(0.0, t - release) / 0.026), 0.0)
    packet += hiss * noise_gain
    packet += 0.11 * np.cos(2.0 * np.pi * 635.0 * t) * np.exp(-t / 0.004)
    packet *= np.clip(np.minimum(t / 0.0015, (end - t) / 0.009), 0.0, 1.0)

    divisor = int(np.gcd(rate, 8000))
    narrow = resample_poly(packet, 8000 // divisor, rate // divisor)
    code = np.sign(narrow) * np.log1p(255.0 * np.abs(narrow)) / np.log(256.0)
    code = np.rint(np.clip(code, -1.0, 1.0) * 127.0) / 127.0
    signal = np.sign(code) * np.expm1(np.abs(code) * np.log(256.0)) / 255.0
    b, a = iirpeak(presence, 2.0, fs=8000)
    cone = 0.78 * signal + 0.45 * lfilter(b, a, signal)
    out = resample_poly(cone, TARGET_RATE // int(np.gcd(TARGET_RATE, 8000)), 8000 // int(np.gcd(TARGET_RATE, 8000)))
    out = (out / (float(np.max(np.abs(out))) + 1e-9)) * 0.90
    return np.rint(np.clip(out, -0.97, 0.97) * 32767.0).astype("<i2")


def write_wav_atomic(path: Path, pcm16: np.ndarray) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    tmp = path.with_suffix(".tmp.wav")
    with wave.open(str(tmp), "wb") as wf:
        wf.setparams((1, 2, TARGET_RATE, 0, "NONE", "not compressed"))
        wf.writeframes(pcm16.tobytes())
    os.replace(tmp, path)


def is_valid_wav(path: Path) -> bool:
    if not path.is_file() or path.stat().st_size < 4000:
        return False
    try:
        with wave.open(str(path), "rb") as wf:
            return wf.getnchannels() == 1 and wf.getsampwidth() == 2 and wf.getframerate() == TARGET_RATE and wf.getnframes() > 4800
    except Exception:
        return False


def escape_cpp(s: str) -> str:
    return s.replace("\\", "\\\\").replace('"', '\\"')


def emit_inl(cues: list[RadioCue]) -> None:
    lines = [
        "// Generated by Tools/create_riverfront_mortar_cff_radio.py.",
        "// 10 complete 6-element Call-for-Fire radio dialogues (Viper 6 <-> Steel Rain).",
    ]
    obs_voice_idx = {v: i for i, v in enumerate(OBS_VOICES)}
    fdc_voice_idx = {v: i for i, v in enumerate(FDC_VOICES)}
    for c in cues:
        vslot = obs_voice_idx[c.voice_id] if c.role == "observer" else fdc_voice_idx[c.voice_id]
        lines.append(
            f'    {{{c.mission_idx}, {vslot}, TEXT("{c.callsign}"), EMortarRadioEvent::{c.event}, '
            f'TEXT("{c.asset}"), TEXT("{escape_cpp(c.caption)}")}},'
        )
    # Also emit mission -> (obs_voice_slot, fdc_voice_slot) table? Kept in C++ directly from ObsID/FdcID takes!
    tmp = INL_PATH.with_suffix(".tmp.inl")
    tmp.write_text("\n".join(lines) + "\n", encoding="utf-8")
    os.replace(tmp, INL_PATH)
    print(f"EMITTED_INL {INL_PATH} count={len(cues)}", flush=True)


def cue_seed(base_seed: int, asset: str) -> int:
    digest = hashlib.sha256(asset.encode("utf-8")).digest()
    return base_seed + (int.from_bytes(digest[:4], "little") % 50000)


def main() -> None:
    parser = argparse.ArgumentParser(description="Generate 10 6-element mortar Call-for-Fire radio dialogues.")
    parser.add_argument("--batch-size", type=int, default=8, help="GPU inference batch size (default 8).")
    parser.add_argument("--force", action="store_true", help="Regenerate existing valid WAVs.")
    parser.add_argument("--inl-only", action="store_true", help="Only regenerate RiverfrontMortarRadioLines.inl.")
    args = parser.parse_args()

    profiles = json.loads(PROFILES_PATH.read_text(encoding="utf-8"))
    cff = profiles["units"].get("us_mortar_cff_radio")
    if not cff:
        raise RuntimeError("Missing locked us_mortar_cff_radio block in voice_profiles.json")
    voices = cff["voices"]
    handsets = {k: tuple(float(x) for x in v) for k, v in cff["handsets_dsp"].items()}

    cues = build_cues()
    emit_inl(cues)
    if args.inl_only:
        return

    OUT_WAV_DIR.mkdir(parents=True, exist_ok=True)
    pending = [c for c in cues if args.force or not is_valid_wav(OUT_WAV_DIR / f"{c.asset}.wav")]
    if not pending:
        print(f"CFF_ALL_CACHED total={len(cues)} dir={OUT_WAV_DIR}", flush=True)
        return

    # Sort by text length so GPU batches have minimal padding overhead.
    pending.sort(key=lambda c: len(c.spoken))

    device = "cuda:0" if torch.cuda.is_available() else "cpu"
    dtype = torch.bfloat16 if device.startswith("cuda") else torch.float32
    model_id = cff["model"]
    print(f"Loading {model_id} on {device} for {len(pending)}/{len(cues)} CFF clips (batch_size={args.batch_size})...", flush=True)
    model = Qwen3TTSModel.from_pretrained(model_id, device_map=device, dtype=dtype)

    done = len(cues) - len(pending)
    bs = max(1, args.batch_size)
    for start in range(0, len(pending), bs):
        batch = pending[start:start + bs]
        seed = cue_seed(int(voices[batch[0].voice_id]["seed"]), batch[0].asset)
        torch.manual_seed(seed)
        np.random.seed(seed)
        texts = [c.spoken for c in batch]
        instructs = [voices[c.voice_id]["instruct"] for c in batch]
        langs = ["English"] * len(batch)
        wavs, sr = model.generate_voice_design(text=texts, language=langs, instruct=instructs)
        for c, raw in zip(batch, wavs):
            pcm = radioise(raw, sr, handsets[c.role], cue_seed(int(voices[c.voice_id]["seed"]), c.asset))
            out_path = OUT_WAV_DIR / f"{c.asset}.wav"
            write_wav_atomic(out_path, pcm)
            done += 1
            dur = len(pcm) / float(TARGET_RATE)
            print(f"CFF_OK [{done:3d}/{len(cues)}] {out_path.name} ({c.voice_id}) dur={dur:.2f}s", flush=True)

    print(f"CFF_ALL_DONE total={len(cues)} dir={OUT_WAV_DIR}", flush=True)


if __name__ == "__main__":
    main()
