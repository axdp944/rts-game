"""Recreate the selected M224 audition 03 voices without touching the originals."""
from __future__ import annotations

import hashlib
import json
import subprocess
import sys
from pathlib import Path

import numpy as np
import soundfile as sf
import torch
from qwen_tts import Qwen3TTSModel


ROOT = Path(__file__).resolve().parents[1]
ARCHIVE = ROOT / "ReferenceArchive/Riverfront/M224-light-mortar/audio-reviews"
ORIGINAL = ARCHIVE / "voice-approach-audition-03-dry-voice"
OUTPUT = ARCHIVE / "voice-approach-audition-03-recreation-01"
PROFILE = ORIGINAL / "radio_profile.json"
MODEL = "Qwen/Qwen3-TTS-12Hz-1.7B-VoiceDesign"
MODEL_REVISION = "5ecdb67327fd37bb2e042aab12ff7391903235d3"
MODEL_PATH = (
    Path.home()
    / ".cache/huggingface/hub/models--Qwen--Qwen3-TTS-12Hz-1.7B-VoiceDesign"
    / "snapshots"
    / MODEL_REVISION
)
SCRIPT = "Steel Rain, Viper One. Adjust fire, polar. Grid four eight two, nine one five. Enemy squad in the open. Over."
DSP = {
    "low_cut_hz": 332,
    "high_cut_hz": 2600,
    "threshold_dbfs": -25,
    "ratio": 6.0,
    "makeup_db": 6.0,
    "overdrive": 1.4,
    "static_dbfs": -45,
    "transmission_gap_s": 0.9,
    "crunch_rate_hz": 8000,
    "bit_depth": 8,
    "output_rate_hz": 24000,
    "seed": 411,
    "static_source": "radio_fx.py synthesized bed; no --noise argument",
}
VARIANTS = {
    "baseline_qwen_voice_design": {
        "instruction": "A male American infantry squad leader in his late 30s, speaking into a handheld field radio outdoors. Low-mid pitch with a naturally rough, slightly breathy edge and plain regional US accent. He is focused and urgent but controlled, not theatrical: clipped conversational phrases, quick onset, firm consonants, uneven natural pacing, a small breath before the grid, and a decisive falling cadence. Sound like a tired soldier communicating to another soldier, never a polished announcer or audiobook narrator. Generate clean dry speech only; no radio filtering, static, beeps, or background sounds.",
        # Recovered from the original audition 01 generator in Intermediate, not guessed.
        "seed": 8011,
        "original_dry": "../voice-approach-audition-01/qwen_voice_design_dry.wav",
        "original_radio": "baseline_qwen_voice_design_radio.wav",
    },
    "close_dry": {
        "instruction": "A male American infantry forward observer speaking naturally into a close handheld radio microphone. Low-mid pitch, lightly rough voice, controlled and direct. Use compact conversational phrases, clear number groups, brief natural pauses, and a small rise in urgency on the target report. Keep the voice close and dry, with no room sound, no reverberation, no echo, no radio filtering, no static, and no added sound effects. Do not sound like an announcer.",
        "seed": 8111,
        "original_dry": "close_dry_dry.wav",
        "original_radio": "close_dry_radio.wav",
    },
    "clipped_urgent": {
        "instruction": "A male American infantry squad leader giving a concise field radio report. Low-mid, slightly gritty natural voice; start each transmission promptly, speak in clipped but connected phrases, put a tiny pause before the grid, and make the target description more urgent without shouting. Let the pitch and pace vary naturally. Close-mic dry speech only: no room ambience, no reverb, no echo, no radio filter, static, beeps, or music. Avoid polished narration.",
        "seed": 8112,
        "original_dry": "clipped_urgent_dry.wav",
        "original_radio": "clipped_urgent_radio.wav",
    },
}


def sha256(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def generate(model: Qwen3TTSModel, name: str, spec: dict) -> Path:
    torch.manual_seed(spec["seed"])
    waves, rate = model.generate_voice_design(
        text=SCRIPT,
        language="English",
        instruct=spec["instruction"],
        max_new_tokens=180,
    )
    audio = np.asarray(waves[0], dtype=np.float32)
    peak = float(np.max(np.abs(audio))) if len(audio) else 0.0
    if peak > 0:
        audio *= min(0.92 / peak, 1.0)
    path = OUTPUT / f"{name}_recreated_dry.wav"
    sf.write(path, audio, rate, subtype="PCM_16")
    return path


def compare_audio(a_path: Path, b_path: Path) -> dict:
    a, ar = sf.read(a_path, dtype="float32", always_2d=True)
    b, br = sf.read(b_path, dtype="float32", always_2d=True)
    result = {
        "original": a_path.name,
        "recreated": b_path.name,
        "original_sha256": sha256(a_path),
        "recreated_sha256": sha256(b_path),
        "same_sha256": sha256(a_path) == sha256(b_path),
        "original_rate_hz": ar,
        "recreated_rate_hz": br,
        "original_samples": int(len(a)),
        "recreated_samples": int(len(b)),
    }
    if ar == br and a.shape == b.shape:
        delta = a - b
        result["waveform_rmse"] = float(np.sqrt(np.mean(delta * delta)))
        result["waveform_max_abs_delta"] = float(np.max(np.abs(delta)))
        if np.std(a) and np.std(b):
            result["waveform_correlation"] = float(np.corrcoef(a[:, 0], b[:, 0])[0, 1])
    return result


def main() -> None:
    if OUTPUT.exists():
        raise SystemExit(f"Refusing to overwrite existing recreation folder: {OUTPUT}")
    if not MODEL_PATH.exists():
        raise SystemExit(f"Pinned local model snapshot is missing: {MODEL_PATH}")
    OUTPUT.mkdir(parents=True)
    print(f"Loading pinned local model snapshot {MODEL_REVISION}", flush=True)
    model = Qwen3TTSModel.from_pretrained(
        str(MODEL_PATH), device_map="cuda:0", dtype=torch.float16, attn_implementation="sdpa"
    )

    comparisons = {}
    for name, spec in VARIANTS.items():
        dry = generate(model, name, spec)
        radio = OUTPUT / f"{name}_recreated_radio.wav"
        command = [
            sys.executable,
            str(ROOT / "radio_fx.py"),
            "process",
            "--input", str(dry),
            "--profile", str(PROFILE),
            "--output", str(radio),
            "--low-cut", str(DSP["low_cut_hz"]),
            "--high-cut", str(DSP["high_cut_hz"]),
            "--threshold", str(DSP["threshold_dbfs"]),
            "--ratio", str(DSP["ratio"]),
            "--makeup", str(DSP["makeup_db"]),
            "--overdrive", str(DSP["overdrive"]),
            "--static-dbfs", str(DSP["static_dbfs"]),
            "--transmission-gap", str(DSP["transmission_gap_s"]),
            "--crunch-rate", str(DSP["crunch_rate_hz"]),
            "--bit-depth", str(DSP["bit_depth"]),
            "--output-rate", str(DSP["output_rate_hz"]),
            "--seed", str(DSP["seed"]),
        ]
        subprocess.run(command, cwd=ROOT, check=True)
        comparisons[name] = {
            "dry": compare_audio(ORIGINAL / spec["original_dry"], dry),
            "radio": compare_audio(ORIGINAL / spec["original_radio"], radio),
            "dry_recreated_sha256": sha256(dry),
            "radio_recreated_sha256": sha256(radio),
        }
        print(f"Rendered {name}: {dry.name}, {radio.name}", flush=True)

    # Free Qwen weights before loading the local CLAP judge onto the GPU.
    del model
    torch.cuda.empty_cache()
    local_judge = {}
    for name, spec in VARIANTS.items():
        eval_path = OUTPUT / f"{name}_eval.json"
        command = [
            sys.executable,
            str(ROOT / "radio_fx.py"),
            "evaluate",
            "--reference", str(ORIGINAL / spec["original_radio"]),
            "--output", str(OUTPUT / f"{name}_recreated_radio.wav"),
            "--report", str(eval_path),
            "--clap-device", "cuda",
        ]
        subprocess.run(command, cwd=ROOT, check=True)
        eval_report = json.loads(eval_path.read_text(encoding="utf-8"))
        judge = eval_report["perceptual_judge"]
        local_judge[name] = {
            "reference": Path(eval_report["reference_path"]).name,
            "model": judge["model"],
            "reference_audio_embedding_cosine": judge["reference_audio_embedding_cosine"],
            "radio_texture_score_0_to_100": judge["radio_texture_score_0_to_100"],
            "urgency_prosody_score_0_to_100": eval_report["urgency_prosody"]["score_0_to_100"],
            "combined_proxy_score_0_to_100": eval_report["perceptual_score"],
            "caveat": judge["caveat"],
        }

    try:
        import importlib.metadata as metadata
        qwen_version = metadata.version("qwen-tts")
        torch_version = torch.__version__
    except Exception:
        qwen_version, torch_version = "unknown", torch.__version__
    report = {
        "model": MODEL,
        "model_revision": MODEL_REVISION,
        "qwen_tts_package": qwen_version,
        "torch": torch_version,
        "gpu": torch.cuda.get_device_name(0),
        "script": SCRIPT,
        "inference": {"device": "cuda:0", "dtype": "float16", "attention": "sdpa", "max_new_tokens": 180, "normalization_peak": 0.92},
        "dsp": DSP,
        "comparisons_to_originals": comparisons,
        "local_judge": local_judge,
        "note": "Recreated files are separate from and do not overwrite audition 03. Waveform metrics and local CLAP/acoustic/prosody scores are similarity proxies, not human listening judgments.",
    }
    (OUTPUT / "recreation.json").write_text(json.dumps(report, indent=2), encoding="utf-8")
    print(f"Recreation metadata: {OUTPUT / 'recreation.json'}", flush=True)


if __name__ == "__main__":
    main()
