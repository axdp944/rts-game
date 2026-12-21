"""Generate authentic US Army AH-64 Apache pilot ('Viper-1') cockpit radio voice lines
via Gemini 3.8 Flash TTS, apply aviation UHF/VHF cockpit radio DSP via ffmpeg + pure-Python
PTT click / squelch / cockpit hum (no numpy required), and write 48 kHz 16-bit mono PCM WAV
files to Tools/RiverfrontAudio/ApacheRadio/.

Run with:
  python Tools/create_riverfront_apache_radio.py
"""

from __future__ import annotations

import argparse
import array
import base64
import json
import math
import os
import random
import subprocess
import wave
from pathlib import Path

from google import genai

ROOT = Path(__file__).resolve().parents[1]
ENV_FILE = ROOT / ".env"
OUT_DIR = ROOT / "Tools" / "RiverfrontAudio" / "ApacheRadio"
PROFILES_FILE = ROOT / "Tools" / "RiverfrontAudio" / "voice_profiles.json"
FFMPEG = ROOT / "Intermediate" / "RiverfrontMedia" / "imageio_ffmpeg" / "binaries" / "ffmpeg-win-x86_64-v9.0.2.exe"
MODEL = "gemini-3.8-flash-tts"

LINES = [
    (
        "SW_AR_OnStation",
        "This is Viper-1 on station.",
        "Calm, professional US Army AH-64 Apache pilot speaking clearly into a helmet boom mic over cockpit radio, crisp matter-of-fact aviation cadence",
    ),
    (
        "SW_AR_TargetsSpotted",
        "Viper-1, targets spotted.",
        "Focused, cool-headed US Army Apache attack helicopter pilot reporting visual contact over tactical radio, steady military brevity",
    ),
    (
        "SW_AR_Technical",
        "Viper-1, enemy technical spotted. Engaging.",
        "Confident, sharp US Army Apache pilot calling out a hostile gun truck before rolling into a dive attack, crisp cockpit radio delivery",
    ),
    (
        "SW_AR_Infantry",
        "Viper-1, enemy infantry in the open. Engaging.",
        "Focused, decisive US Army Apache pilot lining up an attack run over helmet radio, steady and authoritative",
    ),
    (
        "SW_AR_Armor",
        "Viper-1, enemy armor spotted. Engaging.",
        "Focused, intense US Army Apache pilot locking onto an enemy armored vehicle for a Hellfire launch, calm controlled cockpit radio voice",
    ),
    (
        "SW_AR_HitStabilizers",
        "Viper-1, we're hit! Stabilizers are damaged. Returning to base.",
        "Urgent, tense US Army helicopter pilot reacting to anti-aircraft fire hitting the aircraft, controlled adrenaline while pulling out of the fight over radio",
    ),
    (
        "SW_AR_HitHydraulics",
        "Viper-1, we're hit! Hydraulic pressure is dropping. Returning to base.",
        "Urgent, strained US Army helicopter pilot reporting battle damage and caution alarms in the cockpit while breaking off over radio, tense but disciplined",
    ),
    (
        "SW_AR_OutOfAmmo",
        "Viper-1, that's all folks. We're out of ammo. Returning to base.",
        "Dry, confident, slightly wry US Army Apache pilot signing off Winchester after emptying ordnance, relaxed crisp cockpit radio delivery",
    ),
    (
        "SW_AR_LowFuel",
        "Viper-1, running low on fuel. Returning to base.",
        "Calm, businesslike US Army Apache pilot calling bingo fuel over tactical radio, clear steady aviation cadence",
    ),
    (
        "SW_AR_KillboxClear",
        "Viper-1, killbox is clear. Climbing out and returning to base.",
        "Calm, professional US Army AH-64 Apache pilot confirming the target area is clear and climbing out for RTB over cockpit radio, crisp matter-of-fact aviation cadence",
    ),
]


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


def process_cockpit_radio(raw_wav: Path, dst_wav: Path, seed: int) -> None:
    """Apply authentic UHF helicopter cockpit radio bandpass/compression + PTT clicks & squelch."""
    filtered = dst_wav.with_name(f"_flt_{dst_wav.name}")
    af = (
        "highpass=f=360,lowpass=f=3200,"
        "equalizer=f=1850:t=q:w=1.3:g=5.5,"
        "acompressor=threshold=-22dB:ratio=4.5:attack=6:release=55:makeup=4dB,"
        "asoftclip=type=tanh:param=1.5,"
        "highpass=f=320,lowpass=f=3250,"
        "alimiter=limit=0.88"
    )
    subprocess.run(
        [str(FFMPEG), "-y", "-i", str(raw_wav), "-af", af, "-ac", "1", "-ar", "48000", "-c:a", "pcm_s16le", str(filtered)],
        check=True,
        stdout=subprocess.DEVNULL,
        stderr=subprocess.DEVNULL,
    )
    raw_wav.unlink(missing_ok=True)

    with wave.open(str(filtered), "rb") as wf:
        rate = wf.getframerate()
        samples = array.array("h")
        samples.frombytes(wf.readframes(wf.getnframes()))
    filtered.unlink(missing_ok=True)

    # Trim dead silence, keep crisp speech envelope
    thresh = 160
    start_i = 0
    for i, s in enumerate(samples):
        if abs(s) > thresh:
            start_i = max(0, i - int(0.035 * rate))
            break
    end_i = len(samples)
    for i in range(len(samples) - 1, -1, -1):
        if abs(samples[i]) > thresh:
            end_i = min(len(samples), i + int(0.065 * rate))
            break
    voice = samples[start_i:end_i] if end_i > start_i else samples

    lead = int(0.055 * rate)
    tail = int(0.095 * rate)
    total = lead + len(voice) + tail
    rng = random.Random(seed)
    out = array.array("h", [0] * total)
    release_t = (lead + len(voice)) / rate
    end_t = (total - 1) / rate
    lp_noise = 0.0
    hp_noise = 0.0

    for i in range(total):
        t = i / rate
        v = (voice[i - lead] / 32768.0) if (lead <= i < lead + len(voice)) else 0.0
        # Simple 1-pole band-limited radio static
        wn = rng.uniform(-1.0, 1.0)
        lp_noise += 0.38 * (wn - lp_noise)
        hp_noise += 0.14 * (lp_noise - hp_noise)
        hiss = lp_noise - hp_noise

        # Subtle AH-64 cockpit background hum + turbine whine
        rotor_mod = 0.5 + 0.5 * math.sin(2.0 * math.pi * 19.2 * t)
        cockpit = 0.011 * rotor_mod * math.sin(2.0 * math.pi * 385.0 * t) + 0.006 * math.sin(2.0 * math.pi * 1920.0 * t)

        # PTT key-in burst & release squelch tail
        noise_env = 0.014 + 0.11 * math.exp(-t / 0.012)
        if t >= release_t:
            dt = t - release_t
            noise_env += 0.16 * math.exp(-dt / 0.025)
        click = 0.14 * math.cos(2.0 * math.pi * 720.0 * t) * math.exp(-t / 0.004)
        if t >= release_t:
            dt = t - release_t
            click += 0.11 * math.cos(2.0 * math.pi * 880.0 * dt) * math.exp(-dt / 0.005)

        val = v + cockpit + hiss * noise_env + click
        fade = min(1.0, t / 0.002, max(0.0, (end_t - t) / 0.010))
        val = max(-0.96, min(0.96, val * fade))
        out[i] = int(round(val * 32767.0))

    with wave.open(str(dst_wav), "wb") as wf:
        wf.setnchannels(1)
        wf.setsampwidth(2)
        wf.setframerate(rate)
        wf.writeframes(out.tobytes())


def load_profiles() -> dict:
    if not PROFILES_FILE.is_file():
        raise FileNotFoundError(f"Missing locked voice registry: {PROFILES_FILE}")
    return json.loads(PROFILES_FILE.read_text(encoding="utf-8"))


def resolve_pilot_voice(client: genai.Client, allow_create_new: bool = False) -> str:
    """Reuse the locked Viper-1 stored voice ID. Never silently create a new voice."""
    profiles = load_profiles()
    profile = profiles["units"]["apache_viper1"]
    locked_id = (profile.get("voice_id") or "").strip()

    if locked_id and not allow_create_new:
        voice = client.voices.get(id=locked_id)
        if not voice:
            raise RuntimeError(f"Locked Viper-1 voice '{locked_id}' could not be retrieved from Gemini API.")
        print(f"Using locked Viper-1 voice -> {locked_id}", flush=True)
        return locked_id

    if not allow_create_new:
        raise RuntimeError(
            "No locked voice_id configured for apache_viper1 in voice_profiles.json. "
            "Pass --create-new-voice only when intentionally creating a replacement persona."
        )

    created = client.voices.create(
        store=True,
        voice={
            "model": profile.get("model", MODEL),
            "type": "prompted",
            "display_name": profile.get("display_name", "US Army Apache Pilot Viper-1"),
            "gender": profile.get("gender", "male"),
            "language_code": profile.get("language_code", "en-US"),
            "prompted": {"input": profile["prompt"]},
        },
    )
    profile["voice_id"] = created.id
    PROFILES_FILE.write_text(json.dumps(profiles, indent=2) + "\n", encoding="utf-8")
    print(f"Created and locked NEW Viper-1 voice -> {created.id}", flush=True)
    return created.id


def synthesize_line(client: genai.Client, voice_id: str, name: str, text: str, style: str, seed: int) -> Path:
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
            "speech_config": [{"voice": voice_id}],
        },
    )
    audio = interaction.output_audio
    if not audio or not audio.data:
        raise RuntimeError(f"No audio returned for {name} (status={interaction.status})")
    raw_path = OUT_DIR / f"_tmp_{name}.wav"
    dst_path = OUT_DIR / f"{name}.wav"
    raw_path.write_bytes(base64.b64decode(audio.data))
    process_cockpit_radio(raw_path, dst_path, seed)
    print(f"Generated {dst_path.name}: {text}", flush=True)
    return dst_path


def main() -> None:
    parser = argparse.ArgumentParser(description="Generate Viper-1 Apache cockpit radio WAVs.")
    parser.add_argument(
        "--only-missing",
        action="store_true",
        help="Skip cues whose WAV already exists in Tools/RiverfrontAudio/ApacheRadio.",
    )
    parser.add_argument(
        "--cues",
        nargs="*",
        help="Optional explicit cue names (e.g., SW_AR_KillboxClear) to regenerate.",
    )
    parser.add_argument(
        "--create-new-voice",
        action="store_true",
        help="Intentionally design and lock a brand-new Viper-1 voice (replaces voice_id in voice_profiles.json).",
    )
    args = parser.parse_args()

    OUT_DIR.mkdir(parents=True, exist_ok=True)
    explicit = set(args.cues) if args.cues else None
    todo = []
    for idx, entry in enumerate(LINES, start=1):
        name = entry[0]
        if explicit is not None and name not in explicit:
            continue
        if explicit is None and args.only_missing and (OUT_DIR / f"{name}.wav").is_file():
            print(f"Skipping existing {name}.wav", flush=True)
            continue
        todo.append((idx, entry))

    if not todo:
        print("No Apache radio WAVs to generate.", flush=True)
        return

    api_key = load_api_key()
    client = genai.Client(api_key=api_key, http_options={"api_version": "v1beta"})
    voice_id = resolve_pilot_voice(client, allow_create_new=args.create_new_voice)
    for idx, (name, text, style) in todo:
        synthesize_line(client, voice_id, name, text, style, seed=4100 + idx * 37)
    print(f"Generated {len(todo)} Viper-1 cockpit radio WAV(s) in {OUT_DIR}", flush=True)


if __name__ == "__main__":
    main()
