"""Generate 10 authentic Afghan Dari Taliban hit/wounded/death vocal WAVs via Gemini 3.8 Flash TTS.

Strictly loads and verifies locked voice_ids from Tools/RiverfrontAudio/voice_profiles.json.
Never calls voices.create() and never falls back to another voice if a locked ID fails to resolve.
"""

from __future__ import annotations

import array
import base64
import json
import math
import os
import subprocess
import wave
from pathlib import Path
from google import genai

ROOT = Path(__file__).resolve().parents[1]
ENV_FILE = ROOT / ".env"
OUT_DIR = ROOT / "Tools" / "RiverfrontAudio"
PROFILES_FILE = ROOT / "Tools" / "RiverfrontAudio" / "voice_profiles.json"
FFMPEG = ROOT / "Intermediate" / "RiverfrontMedia" / "imageio_ffmpeg" / "binaries" / "ffmpeg-win-x86_64-v9.0.2.exe"
SR = 48_000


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


def trim_and_normalize(raw_wav: Path, dst_wav: Path) -> tuple[float, float]:
    tmp_48k = raw_wav.with_name("_48k_" + raw_wav.name)
    if FFMPEG.is_file():
        subprocess.run(
            [str(FFMPEG), "-y", "-i", str(raw_wav), "-ac", "1", "-ar", str(SR), "-c:a", "pcm_s16le", str(tmp_48k)],
            check=True,
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
        )
        raw_wav.unlink(missing_ok=True)
    else:
        raw_wav.replace(tmp_48k)

    with wave.open(str(tmp_48k), "rb") as wf:
        rate = wf.getframerate()
        nch = wf.getnchannels()
        sampwidth = wf.getsampwidth()
        raw_bytes = wf.readframes(wf.getnframes())
    tmp_48k.unlink(missing_ok=True)
    if sampwidth != 2:
        raise RuntimeError(f"Expected 16-bit PCM for {dst_wav.name}, got sampwidth={sampwidth}")
    pcm = array.array("h")
    pcm.frombytes(raw_bytes)
    if nch > 1:
        mono = [sum(pcm[i + c] for c in range(nch)) / nch for i in range(0, len(pcm), nch)]
    else:
        mono = [float(s) for s in pcm]
    samples = [s / 32768.0 for s in mono]
    thresh = 0.012
    active = [i for i, s in enumerate(samples) if abs(s) > thresh]
    if active:
        pad = int(0.04 * rate)
        start = max(0, active[0] - pad)
        end = min(len(samples), active[-1] + pad + 1)
        samples = samples[start:end]
        fade = min(int(0.01 * rate), len(samples) // 4)
        if fade > 1:
            for i in range(fade):
                g = i / (fade - 1)
                samples[i] *= g
                samples[-1 - i] *= g
    peak = max((abs(s) for s in samples), default=0.0)
    if peak <= 1e-4:
        raise RuntimeError(f"Generated empty/silent audio for {dst_wav.name}")
    gain = min(0.89 / peak, 1.0)
    scaled = [max(-32767, min(32767, int(round(s * gain * 32767.0)))) for s in samples]
    out_pcm = array.array("h", scaled)
    with wave.open(str(dst_wav), "wb") as wf:
        wf.setnchannels(1)
        wf.setsampwidth(2)
        wf.setframerate(rate)
        wf.writeframes(out_pcm.tobytes())
    dur = len(samples) / rate
    mean_sq = sum((s * gain) * (s * gain) for s in samples) / max(1, len(samples))
    db = 20.0 * math.log10(max(math.sqrt(mean_sq), 1e-9))
    return dur, db


def resolve_locked_voices(client: genai.Client) -> tuple[str, dict[str, str]]:
    if not PROFILES_FILE.is_file():
        raise FileNotFoundError(f"Missing locked voice registry: {PROFILES_FILE}")
    profiles = json.loads(PROFILES_FILE.read_text(encoding="utf-8"))
    section = profiles["units"]["taliban_cqc_gemini"]
    model = section["model"]
    resolved: dict[str, str] = {}
    for key in ("dari_screaming", "dari_young", "dari_fighter", "dari_veteran", "dari_heavy"):
        entry = section["voices"].get(key)
        if not entry:
            raise RuntimeError(f"Missing locked voice key taliban_cqc_gemini.voices.{key}")
        vid = (entry.get("voice_id") or "").strip()
        if not vid:
            raise RuntimeError(f"Missing voice_id for taliban_cqc_gemini.voices.{key}")
        client.voices.get(id=vid)
        resolved[key] = vid
        print(f"LOCKED_OK {key} -> {vid}", flush=True)
    return model, resolved


def synthesize(client: genai.Client, model: str, voice_id: str, text: str, style: str, fname: str) -> tuple[float, float]:
    interaction = client.interactions.create(
        model=model,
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
        raise RuntimeError(f"No audio returned for {fname} (status={interaction.status})")
    raw_path = OUT_DIR / f"_tmp_{fname}"
    dst_path = OUT_DIR / fname
    raw_path.write_bytes(base64.b64decode(audio.data))
    return trim_and_normalize(raw_path, dst_path)


def main() -> None:
    OUT_DIR.mkdir(parents=True, exist_ok=True)
    api_key = load_api_key()
    client = genai.Client(api_key=api_key, http_options={"api_version": "v1beta"})
    model, voices = resolve_locked_voices(client)

    lines = [
        ("SW_OpforHitsWounded01.wav", "dari_screaming", "آآآخ! لعنتی! تیر خوردم! کمک!",
         "agonized frantic screaming outdoors after being shot in combat, authentic Afghan Dari, raw pain and panic", 4.5),
        ("SW_OpforHitsWounded02.wav", "dari_young", "آخ! خدایا! زخمی شدم! برادر کمکم کن!",
         "desperate, pained shouting outdoors after being wounded in firefight, Afghan Dari, breathless", 4.5),
        ("SW_OpforHitsWounded03.wav", "dari_fighter", "آآآه! پایم! تیر خوردم! مرا بکشید عقب!",
         "raw pained scream outdoors clutching a leg wound under fire, Afghan Dari", 4.5),
        ("SW_OpforHitsWounded04.wav", "dari_veteran", "لعنت به اینها! زخمی شدم! کمک، کمک!",
         "raspy, furious, pained outdoor shout after taking a rifle hit, Afghan Dari", 4.5),
        ("SW_OpforHitsWounded05.wav", "dari_heavy", "آآآخ! سوختم! برادر، من را تنها نگذار!",
         "heavy gravelly groan turning into urgent pained cry in Afghan Dari outdoors", 4.5),
        ("SW_OpforHitsWounded06.wav", "dari_screaming", "یا الله! افتادم! زخمی شدم! پوشش بده!",
         "urgent frantic shout after dropping wounded under gunfire, Afghan Dari", 4.5),
        ("SW_OpforHitsDeath01.wav", "dari_screaming", "آآآآخ—! اُه...",
         "short sharp agonized fatal scream trailing into a gasp outdoors, raw pain, no music or SFX", 2.8),
        ("SW_OpforHitsDeath02.wav", "dari_heavy", "آغ—! یا الله...",
         "guttural short fatal cry and collapse groan outdoors, Afghan Dari, raw pain", 2.8),
        ("SW_OpforHitsDeath03.wav", "dari_young", "آآآه—! اُخ...",
         "sudden sharp cry of fatal bullet impact outdoors, brief and visceral", 2.8),
        ("SW_OpforHitsDeath04.wav", "dari_veteran", "غااا—! آخ...",
         "rough breathless death cry in combat outdoors, brief", 2.8),
    ]

    import sys
    skip_existing = "--skip-existing" in sys.argv
    for fname, vkey, text, style, max_dur in lines:
        if skip_existing and (OUT_DIR / fname).is_file():
            print(f"SKIP_EXISTING {fname}", flush=True)
            continue
        dur, db = synthesize(client, model, voices[vkey], text, style, fname)
        flag = " [OUTLIER_DUR]" if dur > max_dur else ""
        print(f"OPFOR_OK {fname} voice={vkey} dur={dur:.2f}s rms={db:.1f}dBFS{flag}", flush=True)

    print("All 10 Taliban Dari hit vocal WAVs generated.", flush=True)


if __name__ == "__main__":
    main()
