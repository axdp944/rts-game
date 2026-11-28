"""Generate short, dry Qwen VoiceDesign variants for M224 radio auditions."""

from __future__ import annotations

import json
from pathlib import Path

import numpy as np
import soundfile as sf
import torch
from qwen_tts import Qwen3TTSModel


ROOT = Path(__file__).resolve().parents[1]
OUTPUT = ROOT / "ReferenceArchive/Riverfront/M224-light-mortar/audio-reviews/voice-approach-audition-03-dry-voice"
MODEL = "Qwen/Qwen3-TTS-12Hz-1.7B-VoiceDesign"
SCRIPT = "Steel Rain, Viper One. Adjust fire, polar. Grid four eight two, nine one five. Enemy squad in the open. Over."

VARIANTS = {
    "close_dry": (
        "A male American infantry forward observer speaking naturally into a close handheld radio microphone. "
        "Low-mid pitch, lightly rough voice, controlled and direct. Use compact conversational phrases, clear number groups, "
        "brief natural pauses, and a small rise in urgency on the target report. Keep the voice close and dry, with no room sound, "
        "no reverberation, no echo, no radio filtering, no static, and no added sound effects. Do not sound like an announcer."
    ),
    "clipped_urgent": (
        "A male American infantry squad leader giving a concise field radio report. Low-mid, slightly gritty natural voice; "
        "start each transmission promptly, speak in clipped but connected phrases, put a tiny pause before the grid, and make "
        "the target description more urgent without shouting. Let the pitch and pace vary naturally. Close-mic dry speech only: "
        "no room ambience, no reverb, no echo, no radio filter, static, beeps, or music. Avoid polished narration."
    ),
    "measured_authoritative": (
        "A male American infantry forward observer on a field radio, calm under pressure and matter-of-fact. Lower register with "
        "a restrained grain, natural breath, and firm consonants. Deliver the callsign and grid in measured groups, then tighten "
        "the pace slightly for the target. Use human timing rather than a metronome. The recording is close and completely dry: "
        "no room reflections, reverberation, echo, radio effects, static, or background sounds. Never sound theatrical."
    ),
}


def main() -> None:
    OUTPUT.mkdir(parents=True, exist_ok=True)
    model = Qwen3TTSModel.from_pretrained(
        MODEL,
        device_map="cuda:0",
        dtype=torch.float16,
        attn_implementation="sdpa",
    )
    metadata = {"model": MODEL, "script": SCRIPT, "seed_base": 8110, "variants": {}}
    for index, (name, instruction) in enumerate(VARIANTS.items(), start=1):
        torch.manual_seed(8110 + index)
        waves, rate = model.generate_voice_design(
            text=SCRIPT,
            language="English",
            instruct=instruction,
            max_new_tokens=180,
        )
        audio = np.asarray(waves[0], dtype=np.float32)
        peak = float(np.max(np.abs(audio))) if len(audio) else 0.0
        if peak > 0:
            audio *= min(0.92 / peak, 1.0)
        path = OUTPUT / f"{name}_dry.wav"
        sf.write(path, audio, rate, subtype="PCM_16")
        metadata["variants"][name] = {
            "instruction": instruction,
            "seed": 8110 + index,
            "audio_file": path.name,
            "duration_seconds": round(len(audio) / rate, 3),
            "sample_rate_hz": rate,
        }
        print(f"{path.name}: {len(audio) / rate:.2f}s at {rate} Hz", flush=True)
    (OUTPUT / "generation.json").write_text(json.dumps(metadata, indent=2), encoding="utf-8")


if __name__ == "__main__":
    main()
