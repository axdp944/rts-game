"""Generate expanded CQC voice samples (4 Afghan-accented Taliban + 5 angry/urgent US Infantry).

Saves 48 kHz 16-bit mono PCM WAV files into AudioSamples/CQC/ for audition.

Run with:
  Intermediate/RiverfrontMortarSound/env/Scripts/python.exe Tools/create_cqc_voice_expansion.py
"""

from __future__ import annotations

from pathlib import Path
import numpy as np
import soundfile as sf
import torch
from qwen_tts import Qwen3TTSModel

ROOT = Path(__file__).resolve().parents[1]
OUT_DIR = ROOT / "AudioSamples" / "CQC"
MODEL = "Qwen/Qwen3-TTS-12Hz-1.7B-VoiceDesign"
SR = 48_000


VOICE_US_A = (
    "26-year-old American male US Army infantryman with a raw, strained, raspy voice "
    "screaming furiously and viciously in brutal hand-to-hand combat. Extreme urgency, "
    "rage, mean aggressive snarling, breathless outdoor shouting with vocal grit. "
    "Dry close speech only: no music, no echo, no radio static, no sound effects."
)

VOICE_US_B = (
    "31-year-old American male US Marine sergeant with a deep, gravelly, intimidating voice "
    "bellowing in fury during close-quarters combat. Mean, relentless, high-adrenaline "
    "battlefield rage, barking commands at full outdoor volume. Dry close speech only: "
    "no music, no studio reverb, no static, no sound effects."
)

VOICE_US_C = (
    "24-year-old American male US infantry rifleman with a tense, sharp, gritty mid-pitch "
    "voice yelling aggressively with panic and fury while fighting for his life up close. "
    "Fast, mean, breathless combat roar. Dry close speech only: no music, no echo, "
    "no static, no sound effects."
)

VOICE_AFGHAN_A = (
    "36-year-old Afghan Pashtun male mountain fighter speaking English with a thick, heavy "
    "Pashto-Afghan accent, harsh rolled Rs, guttural consonants, and a weathered raspy baritone. "
    "Screaming with fierce anger and battlefield fury outdoors during close combat. "
    "Dry close speech only: no music, no echo, no radio static, no sound effects."
)

VOICE_AFGHAN_B = (
    "27-year-old Afghan male insurgent speaking English with a strong, thick Afghan Dari-Pashto "
    "accent and a rough, strained, intense voice. Snarling and shouting furiously in a brutal "
    "close-quarters fight, desperate and vicious outdoor yelling. Dry close speech only: "
    "no music, no reverb, no static, no sound effects."
)

LINES = [
    # 4 Afghan-accented Taliban CQC voices
    ("Taliban_03_Afghan_PushIn", "Kill them! Push in! Show no mercy! Aargh!", VOICE_AFGHAN_A, 5201),
    ("Taliban_04_Afghan_CutHim", "Hold him down! Cut his throat! Don't let him get up!", VOICE_AFGHAN_B, 5202),
    ("Taliban_05_Afghan_Infidel", "You will die here, infidel! Drop your gun!", VOICE_AFGHAN_A, 5203),
    ("Taliban_06_Afghan_Rescue", "Brother, hold on! I will kill this dog!", VOICE_AFGHAN_B, 5204),
    # 5 urgent, angry, mean US Infantry CQC voices
    ("US_Infantry_03_EatThis", "Fuck you, you piece of shit! Eat this!", VOICE_US_A, 5101),
    ("US_Infantry_04_KnifeHim", "Grab him! Put a knife in his fucking neck!", VOICE_US_B, 5102),
    ("US_Infantry_05_BreakJaw", "Stay down, motherfucker! Break his fucking jaw!", VOICE_US_C, 5103),
    ("US_Infantry_06_RescueSidearm", "Move! Get off my guy! Drawing sidearm — die, bastard!", VOICE_US_B, 5104),
    ("US_Infantry_07_CheckSix", "Yeah, choke on it, asshole! Check your six — more coming!", VOICE_US_A, 5105),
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
    OUT_DIR.mkdir(parents=True, exist_ok=True)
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
        audio = resample_linear(audio, rate, SR)
        peak = float(np.max(np.abs(audio))) if len(audio) else 0.0
        if peak > 0.0:
            audio *= min(0.90 / peak, 1.0)
        p = OUT_DIR / f"{name}.wav"
        sf.write(p, audio, SR, subtype="PCM_16")
        print(f"Generated {p.name} ({len(audio) / SR:.2f}s): {text}", flush=True)

    print("All 9 expanded CQC voice samples generated.", flush=True)


if __name__ == "__main__":
    main()
