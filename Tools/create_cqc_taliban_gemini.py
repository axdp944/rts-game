"""Generate authentic Pashto/Dari/Persian-accented Taliban CQC voice samples via Gemini 3.8 Flash TTS.

Reads GEMINI_API_KEY from the gitignored root .env file and saves 48 kHz 16-bit mono PCM WAV
files to AudioSamples/CQC/ for audition (not yet integrated into Unreal).

Run with:
  python Tools/create_cqc_taliban_gemini.py
"""

from __future__ import annotations

import base64
import os
import subprocess
from pathlib import Path
from google import genai

ROOT = Path(__file__).resolve().parents[1]
ENV_FILE = ROOT / ".env"
OUT_DIR = ROOT / "AudioSamples" / "CQC"
FFMPEG = ROOT / "Intermediate" / "RiverfrontMedia" / "imageio_ffmpeg" / "binaries" / "ffmpeg-win-x86_64-v9.0.2.exe"
MODEL = "gemini-3.8-flash-tts"


def load_api_key() -> str:
    if ENV_FILE.is_file():
        for line in ENV_FILE.read_text(encoding="utf-8").splitlines():
            line = line.strip()
            if not line or line.startswith("#") or "=" not in line:
                continue
            k, v = line.split("=", 1)
            if k.strip() == "GEMINI_API_KEY":
                val = v.strip().strip('"').strip("'")
                if val:
                    return val
    val = os.environ.get("GEMINI_API_KEY", "").strip()
    if not val:
        raise RuntimeError("GEMINI_API_KEY is empty in .env and environment.")
    return val


def to_48k_mono_pcm(raw_wav: Path, dst_wav: Path) -> None:
    if FFMPEG.is_file():
        subprocess.run(
            [str(FFMPEG), "-y", "-i", str(raw_wav), "-ac", "1", "-ar", "48000", "-c:a", "pcm_s16le", str(dst_wav)],
            check=True,
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
        )
        raw_wav.unlink(missing_ok=True)
    else:
        raw_wav.replace(dst_wav)


def create_persona(client: genai.Client, display_name: str, language_code: str, prompt: str, fallback_voice: str) -> str:
    try:
        created = client.voices.create(
            store=True,
            voice={
                "model": MODEL,
                "type": "prompted",
                "display_name": display_name,
                "gender": "male",
                "language_code": language_code,
                "prompted": {"input": prompt},
            },
        )
        print(f"Designed voice '{display_name}' -> {created.id}", flush=True)
        return created.id
    except Exception as exc:
        print(f"Voice Design fallback for '{display_name}' ({exc}); using built-in voice '{fallback_voice}'", flush=True)
        return fallback_voice


def synthesize(client: genai.Client, voice_id: str, text: str, style: str, out_name: str) -> Path:
    interaction = client.interactions.create(
        model=MODEL,
        input=[{
            "type": "user_input",
            "content": [{
                "type": "text",
                "text": text,
                "annotations": [{
                    "type": "speech_metadata",
                    "style": style,
                }],
            }],
        }],
        response_format={"type": "audio"},
        generation_config={
            "speech_config": [
                {"voice": voice_id},
            ]
        },
    )
    audio = interaction.output_audio
    if not audio or not audio.data:
        raise RuntimeError(f"No audio returned for {out_name} (status={interaction.status})")
    raw_path = OUT_DIR / f"_tmp_{out_name}.wav"
    dst_path = OUT_DIR / f"{out_name}.wav"
    raw_path.write_bytes(base64.b64decode(audio.data))
    to_48k_mono_pcm(raw_path, dst_path)
    print(f"Generated {dst_path.name}: {text}", flush=True)
    return dst_path


def main() -> None:
    OUT_DIR.mkdir(parents=True, exist_ok=True)
    api_key = load_api_key()
    client = genai.Client(api_key=api_key, http_options={"api_version": "v1beta"})

    voice_afghan_en = create_persona(
        client,
        display_name="Afghan Fighter Accented English",
        language_code="en-US",
        prompt=(
            "A 35-year-old Afghan Pashtun mountain fighter with a harsh, raspy, weathered "
            "baritone voice and a very thick, authentic Afghan Pashto and Dari accent when "
            "speaking English, with guttural consonants and rolled Rs, shouting furiously outdoors."
        ),
        fallback_voice="Charon",
    )

    voice_dari_fa = create_persona(
        client,
        display_name="Afghan Dari Persian Fighter",
        language_code="fa-IR",
        prompt=(
            "A 30-year-old Afghan Dari-speaking insurgent fighter with a gritty, rough, "
            "battle-hardened male voice screaming urgently in close-quarters combat outdoors."
        ),
        fallback_voice="Fenrir",
    )

    samples = [
        (
            "Taliban_Gemini_01_AfghanEn_PushIn",
            voice_afghan_en,
            "Kill them! Push in! Show no mercy!",
            "Furious, breathless, shouting at full outdoor volume in close-quarters combat with a thick authentic Afghan Pashto accent, raw anger and grit",
        ),
        (
            "Taliban_Gemini_02_AfghanEn_HoldHim",
            voice_afghan_en,
            "Hold him down! Grab his rifle! Don't let him get up!",
            "Frantic, aggressive, screaming furiously while wrestling in hand-to-hand combat with a heavy Afghan Dari-Pashto accent, strained and breathless",
        ),
        (
            "Taliban_Gemini_03_AfghanEn_Infidel",
            voice_afghan_en,
            "You will die here, infidel! Drop your gun!",
            "Mean, menacing, snarling and shouting in close-quarters combat with a thick authentic Afghan Pashtun accent, harsh raspy voice",
        ),
        (
            "Taliban_Gemini_04_Dari_KillHim",
            voice_dari_fa,
            "بزنید! بکشیدش! نگذارید بلند شود!",
            "Screaming furiously in authentic Afghan Dari during brutal close-quarters hand-to-hand combat, urgent, angry, raspy outdoor battlefield shout",
        ),
        (
            "Taliban_Gemini_05_Dari_BrotherRescue",
            voice_dari_fa,
            "برادر، محکم باش! الان می‌کشمش!",
            "Urgent, fierce, shouting at full volume in Afghan Dari while rushing in to rescue a comrade in close combat, raw adrenaline and rage",
        ),
    ]

    for name, vid, text, style in samples:
        synthesize(client, vid, text, style, name)

    print("All 5 Gemini 3.8 Flash TTS Taliban samples generated in AudioSamples/CQC/", flush=True)


if __name__ == "__main__":
    main()
