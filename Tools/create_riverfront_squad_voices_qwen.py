"""Generate realistic US Army infantry squad chatter using Qwen3-TTS VoiceDesign.

Replaces the temporary Windows SAPI (Microsoft David/Mark) voices with two
distinct, gritty, outdoor-projected American infantry team leaders. Writes
48 kHz 16-bit mono PCM WAV files directly to Intermediate/RiverfrontSources/Audio/
so Tools/create_riverfront_weapon_audio.py imports them into /Game/Riverfront/Audio.

Run with:
  Intermediate/RiverfrontMortarSound/env/Scripts/python.exe Tools/create_riverfront_squad_voices_qwen.py
"""

from __future__ import annotations

from pathlib import Path
import numpy as np
import soundfile as sf
import torch
from qwen_tts import Qwen3TTSModel

ROOT = Path(__file__).resolve().parents[1]
OUTPUT = ROOT / "Intermediate/RiverfrontSources/Audio"
ARCHIVE = ROOT / "ReferenceArchive/Riverfront/Shared-weapon-audio/squad-chatter-qwen"
MODEL = "Qwen/Qwen3-TTS-12Hz-1.7B-VoiceDesign"
TARGET_RATE = 48_000

VOICE_ALPHA = (
    "28-year-old American male US Army infantry squad leader with a low-mid, "
    "slightly raspy, weathered voice shouting urgently outdoors during a firefight. "
    "Projected, taut, breathless combat energy, clipped military cadence, natural "
    "grit and strain. Close dry speech only: no music, no room reverb, no static, "
    "no sound effects. Never sound like a studio announcer or narrator."
)

VOICE_BRAVO = (
    "23-year-old American male US Army infantry team leader with a firm mid-pitch, "
    "focused, slightly rough voice calling out sharply across a yard under fire. "
    "Fast, direct, high-adrenaline tactical callout, crisp consonants, natural "
    "unpolished soldier delivery. Close dry speech only: no reverb, no echo, no "
    "static, no sound effects. Not an announcer."
)

LINES = [
    ("SW_SquadCall01", "Suppressing! Keep your heads down!", VOICE_ALPHA, 9101),
    ("SW_SquadReply01", "Got 'em pinned! Moving up!", VOICE_BRAVO, 9102),
    ("SW_SquadCall02", "Contact front! Watch that left corner!", VOICE_BRAVO, 9103),
    ("SW_SquadReply02", "Eyes on! Putting rounds on 'em!", VOICE_ALPHA, 9104),
    ("SW_SquadCall03", "Bravo, you good over there?", VOICE_ALPHA, 9105),
    ("SW_SquadReply03", "Yeah, we're solid! Still up!", VOICE_BRAVO, 9106),
    ("SW_SquadCall04", "Reloading! Cover me!", VOICE_BRAVO, 9107),
    ("SW_SquadReply04", "Got you covered! Go!", VOICE_ALPHA, 9108),
    ("SW_SquadCall05", "Shift fire right! Behind the wall!", VOICE_ALPHA, 9109),
    ("SW_SquadReply05", "Copy, shifting right!", VOICE_BRAVO, 9110),
    ("SW_SquadCall06", "Keep that SAW talking!", VOICE_BRAVO, 9111),
    ("SW_SquadReply06", "Roger, pouring it on!", VOICE_ALPHA, 9112),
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
    # Gentle 10 ms fade in/out to avoid clicks
    fade = min(int(0.01 * rate), len(trimmed) // 4)
    if fade > 1:
        ramp = np.linspace(0.0, 1.0, fade, dtype=np.float32)
        trimmed[:fade] *= ramp
        trimmed[-fade:] *= ramp[::-1]
    return trimmed


def main():
    OUTPUT.mkdir(parents=True, exist_ok=True)
    ARCHIVE.mkdir(parents=True, exist_ok=True)

    device = "cuda:0" if torch.cuda.is_available() else "cpu"
    dtype = torch.float16 if device.startswith("cuda") else torch.float32
    print(f"Loading {MODEL} on {device} ({dtype})...", flush=True)
    model = Qwen3TTSModel.from_pretrained(
        MODEL, device_map=device, dtype=dtype, attn_implementation="sdpa"
    )

    for name, text, instruct, seed in LINES:
        torch.manual_seed(seed)
        if torch.cuda.is_available():
            torch.cuda.manual_seed_all(seed)
        waves, rate = model.generate_voice_design(
            text=text, language="English", instruct=instruct, max_new_tokens=140
        )
        audio = np.asarray(waves[0], dtype=np.float32)
        audio = trim_silence(audio, rate)
        audio = resample_linear(audio, rate, TARGET_RATE)
        peak = float(np.max(np.abs(audio))) if len(audio) else 0.0
        if peak > 0.0:
            audio *= min(0.88 / peak, 1.0)
        out_path = OUTPUT / f"{name}.wav"
        sf.write(out_path, audio, TARGET_RATE, subtype="PCM_16")
        sf.write(ARCHIVE / f"{name}.wav", audio, TARGET_RATE, subtype="PCM_16")
        print(f"Generated {name}.wav ({len(audio) / TARGET_RATE:.2f}s): {text}", flush=True)

    print("All 12 infantry squad chatter cues generated.", flush=True)


if __name__ == "__main__":
    main()
