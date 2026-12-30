"""Generate distinct US Sniper Spotter voice callouts (range, bearing, wind, mil impact corrections) via Qwen3-TTS.

Run with:
  Intermediate/RiverfrontMortarSound/env/Scripts/python.exe Tools/create_riverfront_spotter_voices_qwen.py

Reads locked voice prompt from Tools/RiverfrontAudio/voice_profiles.json (us_sniper_spotter_qwen)
and writes 48 kHz 16-bit mono PCM WAVs to Tools/RiverfrontAudio/:
  - SW_SpotterRange01..06.wav : Range, bearing/direction, wind speed/direction, mil hold
  - SW_SpotterMiss01..05.wav  : Post-shot splash & mil adjustment ("Over his right shoulder, one mil!", "Two mils high!", ...)
  - SW_SpotterHit01..03.wav   : Post-shot impact confirmations ("Impact! Dead center — he's down!", ...)
"""

from __future__ import annotations

import argparse
import json
from pathlib import Path

import numpy as np
import soundfile as sf
import torch
from qwen_tts import Qwen3TTSModel

ROOT = Path(__file__).resolve().parents[1]
OUTPUT = ROOT / "Tools/RiverfrontAudio"
PROFILES_FILE = OUTPUT / "voice_profiles.json"
TARGET_RATE = 48_000

_SPOTTER_CFG = json.loads(PROFILES_FILE.read_text(encoding="utf-8"))["units"]["us_sniper_spotter_qwen"]
MODEL = _SPOTTER_CFG["model"]
VOICE_SPOTTER = _SPOTTER_CFG["voices"]["VOICE_SPOTTER"]

LINES = [
    # Pre-shot target calls: range, direction/bearing, wind, mil hold
    ("SW_SpotterRange01", "Range four-twenty, bearing zero-three-five. Wind six knots right to left. Hold one mil right.", 7101),
    ("SW_SpotterRange02", "Three-eighty metres, northeast corner. Half-value wind left to right. Hold half a mil left.", 7102),
    ("SW_SpotterRange03", "Four-fifty, bearing two-seven-zero, mover by the wall. Wind eight knots. Dial up point-four.", 7103),
    ("SW_SpotterRange04", "Three-forty metres, twelve o'clock. Light wind two knots. Hold center mass.", 7104),
    ("SW_SpotterRange05", "Range four-hundred, bearing one-one-zero, gunner peeking right. Hold three-quarters mil left.", 7105),
    ("SW_SpotterRange06", "Two-ninety metres, bearing three-one-zero. Dead calm. Hold right on his chest.", 7106),
    ("SW_SpotterRange07", "Five-ten metres, ridge line bearing zero-two-zero. Wind seven knots left to right. Hold one-point-two left.", 7107),
    ("SW_SpotterRange08", "Three-sixty metres, behind the boulder at two o'clock. Light breeze three knots. Hold quarter mil right.", 7108),
    ("SW_SpotterRange09", "Four-eighty, bearing three-four-five, target kneeling by the brush. Full-value wind six knots. Hold one mil.", 7109),
    ("SW_SpotterRange10", "Three-fifteen metres, bearing zero-seven-zero, flanker moving slow. Lead half a mil right.", 7110),
    ("SW_SpotterRange11", "Four-forty metres, compound corner, bearing one-nine-five. Wind died down. Dial elevation only.", 7111),
    ("SW_SpotterRange12", "Two-sixty metres, tree line at ten o'clock. No wind. Dead hold center mass.", 7112),
    # Post-shot miss corrections: splash & mil calls
    ("SW_SpotterMiss01", "Over his right shoulder, one mil! Hold left edge, send again.", 7201),
    ("SW_SpotterMiss02", "Two mils high! Come down point-five and re-engage.", 7202),
    ("SW_SpotterMiss03", "Splash low-left, half a mil! Hold up and right, send it.", 7203),
    ("SW_SpotterMiss04", "Just off his left ear, one mil! Favor right shoulder.", 7204),
    ("SW_SpotterMiss05", "Short, one mil low! Dial up point-three, take him.", 7205),
    ("SW_SpotterMiss06", "Dirt kicked right behind him, half a mil high. Hold belt buckle.", 7206),
    ("SW_SpotterMiss07", "Wind pushed it left, point-eight mils! Hold full mil right, send again.", 7207),
    ("SW_SpotterMiss08", "Clipped the rock in front of him! Come up half a mil, clear the lip.", 7208),
    ("SW_SpotterMiss09", "Wide right, one-point-five mils! Correct left and follow up.", 7209),
    ("SW_SpotterMiss10", "Just past his helmet! Quarter mil down, he's still exposed.", 7210),
    # Post-shot hit confirmations
    ("SW_SpotterHit01", "Impact! Dead center, he's down. Scanning left.", 7301),
    ("SW_SpotterHit02", "Good hit! Right through the chest. Target neutralized.", 7302),
    ("SW_SpotterHit03", "Impact, upper torso! He dropped. Shifting glass.", 7303),
    ("SW_SpotterHit04", "Solid impact! He's out of the fight. Looking for number two.", 7304),
    ("SW_SpotterHit05", "Hit! Dropped right behind the brush. Good shot.", 7305),
    ("SW_SpotterHit06", "Direct hit, center mass! Target's down, tracking movement right.", 7306),
]


def resample_linear(audio: np.ndarray, src_rate: int, dst_rate: int) -> np.ndarray:
    if src_rate == dst_rate or len(audio) == 0:
        return audio
    n_out = int(round(len(audio) * dst_rate / src_rate))
    x_old = np.linspace(0.0, 1.0, len(audio), endpoint=False)
    x_new = np.linspace(0.0, 1.0, n_out, endpoint=False)
    return np.interp(x_new, x_old, audio).astype(np.float32)


def trim_silence(audio: np.ndarray, rate: int, thresh: float = 0.012) -> np.ndarray:
    idx = np.where(np.abs(audio) > thresh)[0]
    if len(idx) == 0:
        return audio
    pad = int(0.04 * rate)
    start = max(0, int(idx[0]) - pad)
    end = min(len(audio), int(idx[-1]) + pad)
    trimmed = audio[start:end].copy()
    fade = min(int(0.01 * rate), len(trimmed) // 4)
    if fade > 1:
        ramp = np.linspace(0.0, 1.0, fade, dtype=np.float32)
        trimmed[:fade] *= ramp
        trimmed[-fade:] *= ramp[::-1]
    return trimmed


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--only-missing", action="store_true")
    args = parser.parse_args()

    OUTPUT.mkdir(parents=True, exist_ok=True)
    todo = [row for row in LINES if not (args.only_missing and (OUTPUT / f"{row[0]}.wav").is_file())]
    if not todo:
        print("All spotter voice WAVs already present.", flush=True)
        return

    device = "cuda:0" if torch.cuda.is_available() else "cpu"
    dtype = torch.bfloat16 if device.startswith("cuda") else torch.float32
    print(f"Loading {MODEL} on {device} ({len(todo)} cues)...", flush=True)
    model = Qwen3TTSModel.from_pretrained(MODEL, device_map=device, dtype=dtype)

    for cue_name, text, seed in todo:
        torch.manual_seed(seed)
        np.random.seed(seed)
        wavs, sr = model.generate_voice_design(
            text=text,
            language="English",
            instruct=VOICE_SPOTTER,
        )
        audio = np.asarray(wavs[0], dtype=np.float32)
        if audio.ndim > 1:
            audio = audio.mean(axis=-1)
        audio = trim_silence(audio, sr)
        audio = resample_linear(audio, sr, TARGET_RATE)
        peak = float(np.max(np.abs(audio))) if len(audio) else 0.0
        if peak > 1e-6:
            audio = (audio / peak) * 0.85
        out_path = OUTPUT / f"{cue_name}.wav"
        sf.write(str(out_path), audio, TARGET_RATE, subtype="PCM_16")
        print(f"SPOTTER_VOICE_OK {out_path.name} dur={len(audio)/TARGET_RATE:.2f}s", flush=True)


if __name__ == "__main__":
    main()
