"""Generate the 7 crisp locked F6_Deep_Command_FDC radio WAVs for streamlined Redleg & Steel Rain fire missions.

Reuses the EXACT locked F6_Deep_Command_FDC voice prompt and FDC handset DSP from
Tools/RiverfrontAudio/voice_profiles.json (zero voices.create() calls).

Outputs 24 kHz 16-bit mono PCM WAVs to Intermediate/RiverfrontArtyQuickRadio/,
ready to import into /Game/Riverfront/Audio/MortarRadio/ via Tools/riverfront_ue_import.py.
"""

from __future__ import annotations

import json
import sys
import wave
from pathlib import Path

import numpy as np
import torch
from qwen_tts import Qwen3TTSModel

TOOLS_DIR = Path(__file__).resolve().parent
if str(TOOLS_DIR) not in sys.path:
    sys.path.insert(0, str(TOOLS_DIR))

from riverfront_radio_tts import PLAYBACK_RATE, PROFILES_PATH, StreamingRadioHandset  # noqa: E402

ROOT = TOOLS_DIR.parent
OUT_DIR = ROOT / "Intermediate/RiverfrontArtyQuickRadio"

CLIPS: tuple[tuple[str, str, int], ...] = (
    ("SW_Arty_Redleg_CopyHE.wav", "Redleg, copy. H E, fire for effect.", 8501),
    ("SW_Arty_SteelRain_CopyHE.wav", "Steel Rain, copy. H E, fire for effect.", 8502),
    ("SW_Arty_Redleg_FFE.wav", "Redleg, copy. Fire for effect, shot. Out.", 8503),
    ("SW_Arty_SteelRain_FFE.wav", "Steel Rain, copy. Fire for effect, shot. Out.", 8504),
    ("SW_Arty_Redleg_Adjust.wav", "Redleg, copy correction. Adjusting fire, shot. Out.", 8505),
    ("SW_Arty_SteelRain_Adjust.wav", "Steel Rain, copy correction. Adjusting fire, shot. Out.", 8506),
    ("SW_Arty_CannotComply.wav", "Cannot comply.", 8507),
)


def main() -> None:
    OUT_DIR.mkdir(parents=True, exist_ok=True)
    data = json.loads(PROFILES_PATH.read_text(encoding="utf-8"))
    cff = data["units"]["us_mortar_cff_radio"]
    f6_instruct = cff["voices"]["F6_Deep_Command_FDC"]["instruct"]
    hs_fdc = tuple(float(x) for x in cff["handsets_dsp"]["fdc"])

    print(f"[ARTY-RADIO] Loading Qwen/Qwen3-TTS-12Hz-1.7B-VoiceDesign to render {len(CLIPS)} locked F6 clips...", flush=True)
    model = Qwen3TTSModel.from_pretrained(
        "Qwen/Qwen3-TTS-12Hz-1.7B-VoiceDesign",
        device_map="cuda:0",
        dtype=torch.float16,
    )
    texts = [c[1] for c in CLIPS]
    instructs = [f6_instruct] * len(CLIPS)
    wavs, sr = model.generate_voice_design(text=texts, language=["English"] * len(CLIPS), instruct=instructs)

    for (fname, text, seed), raw in zip(CLIPS, wavs):
        handset = StreamingRadioHandset(hs_fdc, seed=seed, rate=PLAYBACK_RATE)
        pcm = np.concatenate([
            handset.key_in_packet(),
            handset.process_chunk(np.asarray(raw, dtype=np.float32), src_rate=int(sr)),
            handset.key_out_packet(),
        ])
        out_path = OUT_DIR / fname
        with wave.open(str(out_path), "wb") as wf:
            wf.setnchannels(1)
            wf.setsampwidth(2)
            wf.setframerate(PLAYBACK_RATE)
            wf.writeframes(pcm.tobytes())
        dur = len(pcm) / float(PLAYBACK_RATE)
        print(f"[ARTY-RADIO] {fname} ({dur:.2f}s) -> {text!r}", flush=True)
    print(f"[ARTY-RADIO] DONE -> {OUT_DIR}", flush=True)


if __name__ == "__main__":
    main()
