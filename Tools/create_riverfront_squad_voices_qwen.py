"""Generate realistic US Army infantry squad chatter using Qwen3-TTS VoiceDesign.

Replaces the temporary Windows SAPI (Microsoft David/Mark) voices with two
distinct, gritty, outdoor-projected American infantry team leaders. Writes
48 kHz 16-bit mono PCM WAV files directly to Intermediate/RiverfrontSources/Audio/
so Tools/create_riverfront_weapon_audio.py imports them into /Game/Riverfront/Audio.

Run with:
  Intermediate/RiverfrontMortarSound/env/Scripts/python.exe Tools/create_riverfront_squad_voices_qwen.py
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
OUTPUT = ROOT / "Intermediate/RiverfrontSources/Audio"
ARCHIVE = ROOT / "ReferenceArchive/Riverfront/Shared-weapon-audio/squad-chatter-qwen"
PROFILES_FILE = ROOT / "Tools/RiverfrontAudio/voice_profiles.json"
MODEL = "Qwen/Qwen3-TTS-12Hz-1.7B-VoiceDesign"
TARGET_RATE = 48_000

_SQUAD_VOICES = json.loads(PROFILES_FILE.read_text(encoding="utf-8"))["units"]["us_infantry_squad_chatter"]["voices"]
VOICE_ALPHA = _SQUAD_VOICES["VOICE_ALPHA"]
VOICE_BRAVO = _SQUAD_VOICES["VOICE_BRAVO"]
VOICE_CHARLIE = _SQUAD_VOICES["VOICE_CHARLIE"]

LINES = [
    ("SW_SquadRefusal", "Negative! We're pinned down! Need covering fire!", VOICE_ALPHA, 9421),
    ("SW_SquadDetected", "They've spotted us! Take cover!", VOICE_ALPHA, 9422),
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
    # Pair 07 (HealthyOnly)
    ("SW_SquadCall07", "Alpha, status check — everybody up?", VOICE_BRAVO, 9113),
    ("SW_SquadReply07", "All green over here! Keep pressing!", VOICE_ALPHA, 9114),
    # Pairs 08-13 (General tactical firefight)
    ("SW_SquadCall08", "Watch the right flank! They're trying to wrap us!", VOICE_ALPHA, 9115),
    ("SW_SquadReply08", "On it! Cutting 'em off!", VOICE_CHARLIE, 9116),
    ("SW_SquadCall09", "Frag out! Watch your front!", VOICE_CHARLIE, 9117),
    ("SW_SquadReply09", "Covering you! Hit 'em!", VOICE_BRAVO, 9118),
    ("SW_SquadCall10", "Shooter on the high ground! Twelve o'clock!", VOICE_BRAVO, 9119),
    ("SW_SquadReply10", "I see him! Lighting him up!", VOICE_ALPHA, 9120),
    ("SW_SquadCall11", "Put rounds on that treeline! Don't let 'em move!", VOICE_ALPHA, 9121),
    ("SW_SquadReply11", "Sending it! Keeping their heads down!", VOICE_CHARLIE, 9122),
    ("SW_SquadCall12", "Changing mags! Watch my lane!", VOICE_CHARLIE, 9123),
    ("SW_SquadReply12", "I got your sector! Reload!", VOICE_BRAVO, 9124),
    ("SW_SquadCall13", "Popping smoke! Screen our movement!", VOICE_ALPHA, 9125),
    ("SW_SquadReply13", "Copy! Shifting on your mark!", VOICE_BRAVO, 9126),
    # Pairs 14-18 (UnderPressure / Taking Casualties)
    ("SW_SquadCall14", "Bravo, talk to me — how bad is it?!", VOICE_ALPHA, 9127),
    ("SW_SquadReply14", "We're getting chewed up over here! Need more fire!", VOICE_BRAVO, 9128),
    ("SW_SquadCall15", "Taking heavy fire! Stay down!", VOICE_CHARLIE, 9129),
    ("SW_SquadReply15", "We're pinned! Somebody suppress that position!", VOICE_ALPHA, 9130),
    ("SW_SquadCall16", "We got guys hit! Hold that line!", VOICE_ALPHA, 9131),
    ("SW_SquadReply16", "Copy! Covering you — don't let 'em push through!", VOICE_BRAVO, 9132),
    ("SW_SquadCall17", "They're dialing us in! Tighten up!", VOICE_BRAVO, 9133),
    ("SW_SquadReply17", "Returning fire! Keep 'em off our wounded!", VOICE_CHARLIE, 9134),
    ("SW_SquadCall18", "We're losing guys! Pour everything you got on 'em!", VOICE_ALPHA, 9135),
    ("SW_SquadReply18", "Roger! Laying it down!", VOICE_CHARLIE, 9136),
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
    parser = argparse.ArgumentParser(description="Generate US infantry squad chatter WAV cues.")
    parser.add_argument(
        "--only-missing",
        action="store_true",
        help="Skip cues whose WAV already exists in Intermediate/RiverfrontSources/Audio.",
    )
    parser.add_argument(
        "--cues",
        nargs="*",
        help="Optional explicit cue names (e.g., SW_SquadCall09) to regenerate.",
    )
    args = parser.parse_args()

    OUTPUT.mkdir(parents=True, exist_ok=True)
    ARCHIVE.mkdir(parents=True, exist_ok=True)

    explicit = set(args.cues) if args.cues else None
    todo = []
    for entry in LINES:
        name = entry[0]
        if explicit is not None and name not in explicit:
            continue
        if explicit is None and args.only_missing and (OUTPUT / f"{name}.wav").is_file():
            print(f"Skipping existing {name}.wav", flush=True)
            continue
        todo.append(entry)

    if not todo:
        print("No squad chatter cues to generate.", flush=True)
        return

    device = "cuda:0" if torch.cuda.is_available() else "cpu"
    dtype = torch.float16 if device.startswith("cuda") else torch.float32
    print(f"Loading {MODEL} on {device} ({dtype}) for {len(todo)} cues...", flush=True)
    model = Qwen3TTSModel.from_pretrained(
        MODEL, device_map=device, dtype=dtype, attn_implementation="sdpa"
    )

    for name, text, instruct, seed in todo:
        torch.manual_seed(seed)
        if torch.cuda.is_available():
            torch.cuda.manual_seed_all(seed)
        waves, rate = model.generate_voice_design(
            text=text, language="English", instruct=instruct, max_new_tokens=160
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

    print(f"Done: generated {len(todo)} infantry squad chatter cues.", flush=True)


if __name__ == "__main__":
    main()
