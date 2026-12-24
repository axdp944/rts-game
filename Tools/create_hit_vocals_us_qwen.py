"""Generate 10 US Infantry hit/wounded/medic/death vocal WAVs using locked Qwen3-TTS voices.

Loads exact locked voice descriptions from Tools/RiverfrontAudio/voice_profiles.json
and saves 48 kHz 16-bit mono PCM WAV files into Tools/RiverfrontAudio/.

Run with:
  Intermediate/RiverfrontMortarSound/env/Scripts/python.exe Tools/create_hit_vocals_us_qwen.py
"""

from __future__ import annotations

import json
import math
from pathlib import Path
import numpy as np
import soundfile as sf
import torch
from qwen_tts import Qwen3TTSModel

ROOT = Path(__file__).resolve().parents[1]
PROFILES_FILE = ROOT / "Tools" / "RiverfrontAudio" / "voice_profiles.json"
OUT_DIR = ROOT / "Tools" / "RiverfrontAudio"
SR = 48_000


def load_locked_voices() -> tuple[str, dict[str, str]]:
    if not PROFILES_FILE.is_file():
        raise FileNotFoundError(f"Missing locked voice registry: {PROFILES_FILE}")
    data = json.loads(PROFILES_FILE.read_text(encoding="utf-8"))
    cqc = data["units"]["cqc_qwen_voices"]
    chatter = data["units"]["us_infantry_squad_chatter"]
    model = cqc["model"]
    voices: dict[str, str] = {}
    for k in ("VOICE_US_A", "VOICE_US_B", "VOICE_US_C", "VOICE_US_1", "VOICE_US_2"):
        val = (cqc["voices"].get(k) or "").strip()
        if not val:
            raise RuntimeError(f"Missing locked Qwen voice cqc_qwen_voices.{k}")
        voices[k] = val
    for k in ("VOICE_ALPHA", "VOICE_BRAVO", "VOICE_CHARLIE"):
        val = (chatter["voices"].get(k) or "").strip()
        if not val:
            raise RuntimeError(f"Missing locked Qwen voice us_infantry_squad_chatter.{k}")
        voices[k] = val
    return model, voices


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


def rms_dbfs(audio: np.ndarray) -> float:
    if len(audio) == 0:
        return -120.0
    rms = float(np.sqrt(np.mean(np.square(audio, dtype=np.float64))))
    return 20.0 * math.log10(max(rms, 1e-9))


def main() -> None:
    model_name, voices = load_locked_voices()
    OUT_DIR.mkdir(parents=True, exist_ok=True)

    lines = [
        # (filename, voice_key, text, seed, max_new_tokens, max_dur_s)
        ("SW_USHitsWounded01.wav", "VOICE_US_A", "Ahhh! FUCK! I'm hit!", 6101, 110, 4.5),
        ("SW_USHitsWounded02.wav", "VOICE_US_C", "Argh! Shit, shit — I'm hit! Fuck, my leg!", 6102, 130, 4.5),
        ("SW_USHitsWounded03.wav", "VOICE_US_1", "Ahhh! Goddamn it, I'm hit! Medic! MEDIC!", 6103, 130, 4.5),
        ("SW_USHitsWounded04.wav", "VOICE_ALPHA", "Ugh— fuck! Took one! I'm bleeding, get over here!", 6104, 135, 4.5),
        ("SW_USHitsWounded05.wav", "VOICE_US_B", "Ahh! Son of a bitch, I'm hit! Need a medic!", 6105, 130, 4.5),
        ("SW_USHitsWounded06.wav", "VOICE_US_2", "MEDIC! Man down! Get a medic up here, NOW!", 6106, 130, 4.5),
        ("SW_USHitsDeath01.wav", "VOICE_US_A", "AAARGH—! Uhh...", 6201, 75, 2.8),
        ("SW_USHitsDeath02.wav", "VOICE_US_C", "Agh! Fuck— ughh...", 6202, 75, 2.8),
        ("SW_USHitsDeath03.wav", "VOICE_BRAVO", "GAAAH—! Uh...", 6203, 70, 2.8),
        ("SW_USHitsDeath04.wav", "VOICE_CHARLIE", "AAAHH—! Ngh...", 6204, 70, 2.8),
    ]

    device = "cuda:0" if torch.cuda.is_available() else "cpu"
    dtype = torch.float16 if device.startswith("cuda") else torch.float32
    print(f"Loading locked model {model_name} on {device} ({dtype})...", flush=True)
    model = Qwen3TTSModel.from_pretrained(
        model_name, device_map=device, dtype=dtype, attn_implementation="sdpa"
    )

    for fname, vkey, text, seed, max_tokens, max_dur in lines:
        base_instruct = voices[vkey]
        is_death = "Death" in fname
        pain_suffix = (
            " Screaming in sudden fatal bullet-impact agony outdoors, brief visceral cry trailing into a gasp, no music, no static, no SFX."
            if is_death
            else " Screaming in sudden acute gunshot pain outdoors under heavy fire, raw shock and desperate urgency, breathless, no music, no static, no SFX."
        )
        instruct = base_instruct + pain_suffix
        torch.manual_seed(seed)
        if torch.cuda.is_available():
            torch.cuda.manual_seed_all(seed)
        waves, rate = model.generate_voice_design(
            text=text, language="English", instruct=instruct, max_new_tokens=max_tokens
        )
        audio = np.asarray(waves[0], dtype=np.float32)
        if audio.ndim > 1:
            audio = audio.mean(axis=-1)
        audio = trim_silence(audio, rate)
        audio = resample_linear(audio, rate, SR)
        peak = float(np.max(np.abs(audio))) if len(audio) else 0.0
        if peak <= 1e-4:
            raise RuntimeError(f"Generated empty/silent audio for {fname}")
        audio *= min(0.89 / peak, 1.0)
        p = OUT_DIR / fname
        sf.write(p, audio, SR, subtype="PCM_16")
        dur = len(audio) / SR
        db = rms_dbfs(audio)
        flag = " [OUTLIER_DUR]" if dur > max_dur else ""
        print(f"US_OK {fname} voice={vkey} dur={dur:.2f}s rms={db:.1f}dBFS{flag} text={text!r}", flush=True)

    print("All 10 US hit vocal WAVs generated.", flush=True)


if __name__ == "__main__":
    main()
